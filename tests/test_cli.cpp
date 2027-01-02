// Automated tests for faded-balancer headless CLI:
//   1. Version & controls JSON (including backends metadata)
//   2. Faded magenta DPX (LE & BE) -> balanced neutral DPX + .cube LUT
//   3. Dark under-exposed DPX -> highlight-safe & shadow-safe luma lift
//   4. Healthy balanced DPX -> fail-closed (left untouched)
//   5. Multi-bit-depth DPX round-trip (8, 10 Method A/B, 12, 16-bit, RGB & RGBA)
//   6. OpenEXR float32/half round-trip preserving negative & super-white values + DPX<->EXR conversion
//   7. GPU (OpenCL/CUDA/Metal when available) vs CPU pixel parity across balance, luma-prep,
//      manual grading, exact-source-luma, pick-neutral, and reference-still
//   8. Safety & exit codes (refuse writing into input folder -> exit 2, unavailable backend -> exit 3)
#include "FadedBalancerDPX.h"
#include "FadedBalancerDensitySolver.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#ifndef _WIN32
#include <sys/wait.h>
#endif

namespace fs = std::filesystem;

static int failures = 0;
static void check(bool ok, const char *what) {
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\n", what);
    failures++;
  }
}

static int runCmd(const std::string &cmd) {
#ifdef _WIN32
  // cmd.exe has no /dev/null and drops the outermost pair of quotes.
  std::string win = cmd;
  for (size_t at; (at = win.find("/dev/null")) != std::string::npos;) win.replace(at, 9, "NUL");
  return std::system(("\"" + win + "\"").c_str());
#else
  int rc = std::system(cmd.c_str());
  if (WIFEXITED(rc)) return WEXITSTATUS(rc);
  return rc;
#endif
}

static bool writeSyntheticSeq(const fs::path &dir, int nFrames, int w, int h,
                              bool fadedMagenta, bool darkUnderexposed, bool bigEndian,
                              uint8_t bitDepth = 10, uint16_t packing = 1, int channels = 3) {
  fs::create_directories(dir);
  const float colours[6][3] = {
      {0.75f, 0.45f, 0.30f}, {0.30f, 0.55f, 0.25f}, {0.25f, 0.35f, 0.70f},
      {0.80f, 0.70f, 0.35f}, {0.55f, 0.25f, 0.45f}, {0.35f, 0.60f, 0.65f}};
  for (int f = 1; f <= nFrames; ++f) {
    fbio::Image img;
    img.width = w;
    img.height = h;
    img.channels = channels;
    img.format = fbio::Format::DPX;
    img.dpx.bigEndian = bigEndian;
    img.dpx.bitDepth = bitDepth;
    img.dpx.packing = packing;
    img.rgba.assign(static_cast<size_t>(w) * h * 4, 1.0f);

    unsigned seed = 100u + static_cast<unsigned>(f);
    auto rnd = [&]() {
      seed = seed * 1664525u + 1013904223u;
      return (seed >> 8) / 16777216.0f;
    };

    for (int y = 0; y < h; ++y) {
      float ramp = 0.05f + 0.85f * (static_cast<float>(y) / static_cast<float>(h - 1));
      for (int x = 0; x < w; ++x) {
        float r, g, b;
        if ((x / 16) % 2 == 0) {
          r = g = b = ramp;
        } else {
          const float *c = colours[((x / 16) + (y / 16)) % 6];
          float k = 0.35f + 0.60f * ramp;
          r = c[0] * k;
          g = c[1] * k;
          b = c[2] * k;
        }
        if (darkUnderexposed) {
          r = std::pow(r, 2.4f) * 0.45f;
          g = std::pow(g, 2.4f) * 0.45f;
          b = std::pow(b, 2.4f) * 0.45f;
        }
        if (fadedMagenta) {
          auto fadeCh = [](float v, float scale, float base) {
            float d = fbdensity::intensityToDensity(v);
            float fd = 0.12f + base + scale * (d - 0.12f);
            return fbdensity::densityToIntensity(fd);
          };
          r = fadeCh(r, 0.38f, -0.05f);
          b = fadeCh(b, 0.72f, -0.02f);
        }
        r = std::max(0.0f, std::min(1.0f, r + (rnd() - 0.5f) * 0.004f));
        g = std::max(0.0f, std::min(1.0f, g + (rnd() - 0.5f) * 0.004f));
        b = std::max(0.0f, std::min(1.0f, b + (rnd() - 0.5f) * 0.004f));
        size_t idx = (static_cast<size_t>(y) * w + x) * 4;
        img.rgba[idx + 0] = r;
        img.rgba[idx + 1] = g;
        img.rgba[idx + 2] = b;
        img.rgba[idx + 3] = (channels == 4) ? (0.5f + 0.5f * ramp) : 1.0f;
      }
    }
    char name[64];
    std::snprintf(name, sizeof(name), "shot.%04d.dpx", f);
    std::string err;
    if (!fbio::writeDPX((dir / name).string(), img, err)) {
      std::fprintf(stderr, "writeDPX failed: %s\n", err.c_str());
      return false;
    }
  }
  return true;
}

static std::string readText(const fs::path &p) {
  std::ifstream f(p);
  return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

static float maxRgbDiff(const fbio::Image &a, const fbio::Image &b) {
  if (a.width != b.width || a.height != b.height || a.rgba.size() != b.rgba.size()) return 999.0f;
  float mx = 0.0f;
  for (size_t i = 0; i < a.rgba.size(); ++i) {
    mx = std::max(mx, std::abs(a.rgba[i] - b.rgba[i]));
  }
  return mx;
}

int main(int argc, char **argv) {
  if (argc < 2) {
    std::fprintf(stderr, "Usage: test_cli <path-to-faded-balancer>\n");
    return 2;
  }
  const std::string cli = argv[1];
  const fs::path tmp = fs::temp_directory_path() / "faded_balancer_cli_test";
  std::error_code ec;
  fs::remove_all(tmp, ec);
  fs::create_directories(tmp, ec);

  // 1. Controls & version
  check(runCmd("\"" + cli + "\" version > /dev/null") == 0, "cli version");
  const fs::path ctrlJson = tmp / "controls.json";
  check(runCmd("\"" + cli + "\" controls > \"" + ctrlJson.string() + "\"") == 0, "cli controls");
  const std::string ctrlText = readText(ctrlJson);
  check(ctrlText.find("\"backend\"") != std::string::npos, "controls exposes backend");
  check(ctrlText.find("\"pick_neutral\"") != std::string::npos, "controls exposes pick_neutral");
  check(ctrlText.find("\"reference_still\"") != std::string::npos, "controls exposes reference_still");
  // The GPU backends that work here, in the order "auto" tries them.
  std::vector<std::string> gpus;
  const size_t listAt = ctrlText.find("\"available\":");
  check(listAt != std::string::npos, "controls lists available backends");
  const std::string available =
      listAt == std::string::npos ? "" : ctrlText.substr(listAt, ctrlText.find(']', listAt) - listAt);
  for (const char *name : {"metal", "cuda", "opencl"})
    if (available.find("\"" + std::string(name) + "\"") != std::string::npos) gpus.push_back(name);

  // 2. Faded magenta DPX (little-endian) -> balanced + .cube
  const fs::path fadedIn = tmp / "faded_in";
  const fs::path fadedOutCpu = tmp / "faded_out_cpu";
  const fs::path fadedJsonCpu = tmp / "faded_summary_cpu.json";
  const fs::path fadedCube = tmp / "faded.cube";
  check(writeSyntheticSeq(fadedIn, 3, 192, 144, true, false, false), "write faded DPX");
  std::string cmd = "\"" + cli + "\" render --backend cpu --input \"" + fadedIn.string() +
                    "\" --output \"" + fadedOutCpu.string() + "\" --frames 1-3 --summary \"" +
                    fadedJsonCpu.string() + "\" --export-cube \"" + fadedCube.string() + "\" --quiet";
  check(runCmd(cmd) == 0, "render faded DPX (CPU)");
  std::string js = readText(fadedJsonCpu);
  check(js.find("\"fade_detected\": true") != std::string::npos, "faded magenta detected");
  check(js.find("\"selected\": \"cpu\"") != std::string::npos, "CPU backend reported");
  check(fs::exists(fadedOutCpu / "shot.0001.dpx") && fs::exists(fadedOutCpu / "shot.0003.dpx"), "faded DPX written");
  check(fs::exists(fadedCube) && fs::file_size(fadedCube) > 100000, "cube LUT written");

  fbio::Image in1, outCpu1;
  std::string err;
  check(fbio::readDPX((fadedIn / "shot.0001.dpx").string(), in1, err), "read faded in");
  check(fbio::readDPX((fadedOutCpu / "shot.0001.dpx").string(), outCpu1, err), "read faded out CPU");
  size_t midIdx = (static_cast<size_t>(72) * 192 + 8) * 4;
  float castBefore = std::abs(in1.rgba[midIdx] - in1.rgba[midIdx + 1]);
  float castAfter = std::abs(outCpu1.rgba[midIdx] - outCpu1.rgba[midIdx + 1]);
  check(castAfter < castBefore * 0.35f, "magenta cast greatly reduced on neutral midtone");

  // 3. GPU (auto / OpenCL) vs CPU parity on faded DPX (direct 10-bit GPU path)
  const fs::path fadedOutAuto = tmp / "faded_out_auto";
  const fs::path fadedJsonAuto = tmp / "faded_summary_auto.json";
  cmd = "\"" + cli + "\" render --backend auto --input \"" + fadedIn.string() +
        "\" --output \"" + fadedOutAuto.string() + "\" --frames 1-3 --summary \"" +
        fadedJsonAuto.string() + "\" --quiet";
  check(runCmd(cmd) == 0, "render faded DPX (auto backend)");
  js = readText(fadedJsonAuto);
  fbio::Image outAuto1;
  check(fbio::readDPX((fadedOutAuto / "shot.0001.dpx").string(), outAuto1, err), "read faded out auto");
  float diffAuto = maxRgbDiff(outCpu1, outAuto1);
  check(diffAuto <= (1.01f / 1023.0f), "auto (GPU) vs CPU parity <= 1 DPX10 code");
  const std::string expected = gpus.empty() ? "cpu" : gpus.front();
  check(js.find("\"selected\": \"" + expected + "\"") != std::string::npos, "auto selected the first available GPU");
  for (const std::string &gpu : gpus) {
    const fs::path out = tmp / ("faded_out_" + gpu);
    const fs::path json = tmp / ("faded_summary_" + gpu + ".json");
    cmd = "\"" + cli + "\" render --backend " + gpu + " --input \"" + fadedIn.string() + "\" --output \"" +
          out.string() + "\" --frames 1-3 --summary \"" + json.string() + "\" --quiet";
    check(runCmd(cmd) == 0, ("render faded DPX (" + gpu + ")").c_str());
    js = readText(json);
    check(js.find("\"selected\": \"" + gpu + "\"") != std::string::npos, (gpu + " backend reported").c_str());
    if (gpu == "opencl")
      check(js.find("\"direct_dpx10_gpu\": true") != std::string::npos, "OpenCL used direct 10-bit DPX GPU path");
    fbio::Image gpuOut;
    check(fbio::readDPX((out / "shot.0001.dpx").string(), gpuOut, err), "read faded out GPU");
    const float diff = maxRgbDiff(outCpu1, gpuOut);
    check(diff <= (1.01f / 1023.0f), (gpu + " vs CPU parity <= 1 DPX10 code").c_str());
    std::printf("  [%s vs CPU DPX10 max diff: %.6f]\n", gpu.c_str(), diff);
  }

  // 4. Dark under-exposed DPX (big-endian) -> highlight-safe & shadow-safe luma prep + GPU/CPU parity
  const fs::path darkIn = tmp / "dark_in";
  const fs::path darkOutCpu = tmp / "dark_out_cpu";
  const fs::path darkOutAuto = tmp / "dark_out_auto";
  const fs::path darkJson = tmp / "dark_summary.json";
  check(writeSyntheticSeq(darkIn, 2, 192, 144, false, true, true), "write dark DPX");
  cmd = "\"" + cli + "\" render --backend cpu --input \"" + darkIn.string() + "\" --output \"" +
        darkOutCpu.string() + "\" --frames 1-2 --exposure 0.15 --gamma 1.05 --summary \"" +
        darkJson.string() + "\" --quiet";
  check(runCmd(cmd) == 0, "render dark DPX (CPU)");
  js = readText(darkJson);
  check(js.find("\"active\": true") != std::string::npos, "dark luma prep activated");
  cmd = "\"" + cli + "\" render --backend auto --input \"" + darkIn.string() + "\" --output \"" +
        darkOutAuto.string() + "\" --frames 1-2 --exposure 0.15 --gamma 1.05 --quiet > /dev/null";
  check(runCmd(cmd) == 0, "render dark DPX (auto)");
  fbio::Image dIn, dOutCpu, dOutAuto;
  check(fbio::readDPX((darkIn / "shot.0001.dpx").string(), dIn, err), "read dark in");
  check(fbio::readDPX((darkOutCpu / "shot.0001.dpx").string(), dOutCpu, err), "read dark out CPU");
  check(fbio::readDPX((darkOutAuto / "shot.0001.dpx").string(), dOutAuto, err), "read dark out auto");
  float midBefore = dIn.rgba[midIdx + 1];
  float midAfter = dOutCpu.rgba[midIdx + 1];
  float hiAfter = dOutCpu.rgba[(static_cast<size_t>(140) * 192 + 8) * 4 + 1];
  check(midAfter > midBefore * 1.4f, "dark midtone lifted cleanly");
  check(hiAfter < 0.98f, "highlights preserved without clipping");
  float diffDark = maxRgbDiff(dOutCpu, dOutAuto);
  check(diffDark <= (1.01f / 1023.0f), "dark luma-prep + manual GPU vs CPU parity <= 1 DPX10 code");

  // 5. Already-balanced DPX -> fail-closed
  const fs::path okIn = tmp / "ok_in";
  const fs::path okJson = tmp / "ok_summary.json";
  check(writeSyntheticSeq(okIn, 2, 192, 144, false, false, true), "write balanced DPX");
  cmd = "\"" + cli + "\" analyze --input \"" + okIn.string() + "\" --frames 1-2 --summary \"" +
        okJson.string() + "\" --quiet";
  check(runCmd(cmd) == 0, "analyze balanced DPX");
  js = readText(okJson);
  check(js.find("\"already_balanced\": true") != std::string::npos, "healthy print fails closed");
  check(js.find("\"active\": false") != std::string::npos, "healthy luma stays untouched");

  // 6. Pick neutral + Reference still matching (GPU vs CPU parity)
  const fs::path refOutCpu = tmp / "ref_out_cpu";
  const fs::path refOutAuto = tmp / "ref_out_auto";
  const fs::path refJson = tmp / "ref_summary.json";
  cmd = "\"" + cli + "\" render --backend cpu --input \"" + fadedIn.string() + "\" --output \"" +
        refOutCpu.string() + "\" --frames 1 --pick-neutral 0.04,0.50 --reference-still \"" +
        (okIn / "shot.0001.dpx").string() + "\" --reference-strength 0.8 --exact-source-luma on --summary \"" +
        refJson.string() + "\" --quiet";
  check(runCmd(cmd) == 0, "render pick-neutral + reference-still (CPU)");
  js = readText(refJson);
  check(js.find("\"pick_neutral_used\": true") != std::string::npos, "pick_neutral_used recorded");
  check(js.find("\"active\": true") != std::string::npos, "reference_match active recorded");
  cmd = "\"" + cli + "\" render --backend auto --input \"" + fadedIn.string() + "\" --output \"" +
        refOutAuto.string() + "\" --frames 1 --pick-neutral 0.04,0.50 --reference-still \"" +
        (okIn / "shot.0001.dpx").string() + "\" --reference-strength 0.8 --exact-source-luma on --quiet > /dev/null";
  check(runCmd(cmd) == 0, "render pick-neutral + reference-still (auto)");
  fbio::Image rCpu, rAuto;
  check(fbio::readDPX((refOutCpu / "shot.0001.dpx").string(), rCpu, err), "read ref out CPU");
  check(fbio::readDPX((refOutAuto / "shot.0001.dpx").string(), rAuto, err), "read ref out auto");
  float diffRef = maxRgbDiff(rCpu, rAuto);
  check(diffRef <= (1.01f / 1023.0f), "pick-neutral + reference-still GPU vs CPU parity <= 1 DPX10 code");

  // 7. Multi-bit-depth DPX round-trip (8, 10 Method B, 10 RGBA, 12 Method A, 16-bit RGBA)
  struct DpxCase { const char *name; uint8_t bits; uint16_t pack; int ch; bool be; };
  const DpxCase cases[] = {
      {"dpx8_rgb", 8, 0, 3, true},
      {"dpx10_methB_le", 10, 2, 3, false},
      {"dpx10_rgba_be", 10, 1, 4, true},
      {"dpx12_methA_be", 12, 1, 3, true},
      {"dpx16_rgba_le", 16, 0, 4, false},
  };
  for (const auto &c : cases) {
    fs::path cin = tmp / (std::string(c.name) + "_in");
    fs::path cout = tmp / (std::string(c.name) + "_out");
    check(writeSyntheticSeq(cin, 1, 96, 64, true, false, c.be, c.bits, c.pack, c.ch), c.name);
    cmd = "\"" + cli + "\" render --backend auto --input \"" + cin.string() + "\" --output \"" +
          cout.string() + "\" --quiet > /dev/null";
    check(runCmd(cmd) == 0, c.name);
    fbio::Image oimg;
    check(fbio::readDPX((cout / "shot.0001.dpx").string(), oimg, err), "read multi-depth output");
    check(oimg.dpx.bitDepth == c.bits && oimg.channels == c.ch && oimg.dpx.bigEndian == c.be,
          "preserved DPX bitDepth/channels/endianness");
  }

#ifdef FB_CLI_WITH_OPENEXR
  // 8. OpenEXR float32 unbounded (negatives + super-whites) + GPU vs CPU float parity + format conversion
  {
    const fs::path exrIn = tmp / "exr_in";
    fs::create_directories(exrIn);
    fbio::Image exrImg;
    exrImg.width = 64;
    exrImg.height = 48;
    exrImg.channels = 4;
    exrImg.format = fbio::Format::EXR;
    exrImg.exr.isFloat = true;
    exrImg.rgba.resize(size_t(64) * 48 * 4);
    for (int y = 0; y < 48; ++y) {
      for (int x = 0; x < 64; ++x) {
        size_t i = (size_t(y) * 64 + x) * 4;
        exrImg.rgba[i + 0] = -0.12f + 2.60f * (float(x) / 63.0f);
        exrImg.rgba[i + 1] = -0.12f + 2.60f * (float(x) / 63.0f);
        exrImg.rgba[i + 2] = -0.12f + 2.60f * (float(x) / 63.0f);
        exrImg.rgba[i + 3] = 0.75f;
      }
    }
    check(fbio::writeEXR((exrIn / "clip.0001.exr").string(), exrImg, err, "float", "zip"), "write float32 EXR");

    const fs::path exrOutCpu = tmp / "exr_out_cpu";
    const fs::path exrOutAuto = tmp / "exr_out_auto";
    cmd = "\"" + cli + "\" render --backend cpu --balance-mode off --luma-prep off --exposure 0.25 --input \"" +
          exrIn.string() + "\" --output \"" + exrOutCpu.string() + "\" --quiet > /dev/null";
    check(runCmd(cmd) == 0, "render float32 EXR (CPU)");
    cmd = "\"" + cli + "\" render --backend auto --balance-mode off --luma-prep off --exposure 0.25 --input \"" +
          exrIn.string() + "\" --output \"" + exrOutAuto.string() + "\" --quiet > /dev/null";
    check(runCmd(cmd) == 0, "render float32 EXR (auto)");

    fbio::Image eCpu, eAuto;
    check(fbio::readEXR((exrOutCpu / "clip.0001.exr").string(), eCpu, err), "read float32 EXR CPU");
    check(fbio::readEXR((exrOutAuto / "clip.0001.exr").string(), eAuto, err), "read float32 EXR auto");
    check(eCpu.exr.isFloat, "EXR preserved float32 pixel type");
    check(eCpu.rgba[0] < -0.10f, "EXR preserved negative values without clamping");
    check(eCpu.rgba[(63) * 4] > 2.50f, "EXR preserved super-white values without clamping");
    check(std::abs(eCpu.rgba[3] - 0.75f) < 1e-5f, "EXR preserved alpha channel");
    float exrDiff = maxRgbDiff(eCpu, eAuto);
    check(exrDiff < 1e-4f, "EXR GPU vs CPU float parity < 1e-4");

    // DPX -> EXR conversion via --output-format exr
    const fs::path dpxToExr = tmp / "dpx_to_exr";
    cmd = "\"" + cli + "\" render --backend auto --input \"" + fadedIn.string() + "\" --output \"" +
          dpxToExr.string() + "\" --frames 1 --output-format exr --exr-pixel-type half --quiet > /dev/null";
    check(runCmd(cmd) == 0, "convert DPX -> half EXR");
    fbio::Image conv;
    check(fbio::readEXR((dpxToExr / "shot.0001.exr").string(), conv, err), "read converted EXR");
    check(!conv.exr.isFloat, "converted EXR honored --exr-pixel-type half");
  }
#endif

  // 8b. Every plug-in stage from the command line: each group must change the
  // picture, and every available GPU backend must agree with the CPU reference.
  {
    const fs::path baseOut = tmp / "stage_base";
    cmd = "\"" + cli + "\" render --backend cpu --input \"" + fadedIn.string() + "\" --output \"" +
          baseOut.string() + "\" --frames 1 --quiet > /dev/null";
    check(runCmd(cmd) == 0, "render stage baseline (CPU)");
    fbio::Image baseImg;
    check(fbio::readDPX((baseOut / "shot.0001.dpx").string(), baseImg, err), "read stage baseline");
    struct StageCase { const char *name; const char *args; };
    const StageCase stageCases[] = {
        {"tone_trims", "--tone-mids 4,-2 --tone-shadows -3,1"},
        {"dye_recovery", "--dye-recovery 0.6"},
        {"endpoints_given", "--neutral-black 0.03,0.02,0.025 --neutral-white 0.9,0.88,0.91"},
        {"legacy_curve", "--tone-curve off --density-gain 1.1,1.0,1.3 --density-crosstalk 0.2"},
        {"two_point", "--workflow-mode manual --recovery-target auto --recovery-dark 0.10,0.05,0.06 --recovery-bright 0.9,0.7,0.75"},
        {"global_channel", "--global-offset 0.02 --global-gamma 1.1 --fade-correction 0.35 --red-gamma 0.8 --blue-lift -0.03 --preserve-luminance on"},
        {"mixer", "--red-from-green 0.2 --blue-from-red -0.15 --mix-shadows 0.4 --donor-luminance 1.2"},
        {"minmax_replace", "--blue-darken-with green --red-lighten-with green --replace-blue green"},
        {"remove", "--remove-channel red"},
        {"preset", "--preset heavy_red_crush --red-gain 2.0"},
        {"view_split", "--view split --split-position 0.4"},
        {"view_recoverability", "--view recoverability"},
        {"view_chroma_diff", "--view chroma_diff"},
        {"view_evidence", "--view evidence --dye-health 0.6,0.9,0.8"},
        {"log_preview", "--log-preview on"},
        {"match_colour", "--match-colour 0.5,0.5:skin_light --protect-colour 0.04,0.5"},
        {"match_coverage", "--match-colour 0.5,0.5:skin_light --view match_coverage"},
    };
    for (const auto &c : stageCases) {
      const fs::path oCpu = tmp / (std::string("stage_") + c.name + "_cpu");
      const fs::path oAuto = tmp / (std::string("stage_") + c.name + "_auto");
      cmd = "\"" + cli + "\" render --backend cpu --input \"" + fadedIn.string() + "\" --output \"" +
            oCpu.string() + "\" --frames 1 " + c.args + " --quiet > /dev/null";
      check(runCmd(cmd) == 0, c.name);
      cmd = "\"" + cli + "\" render --backend auto --input \"" + fadedIn.string() + "\" --output \"" +
            oAuto.string() + "\" --frames 1 " + c.args + " --quiet > /dev/null";
      check(runCmd(cmd) == 0, c.name);
      fbio::Image a, b;
      check(fbio::readDPX((oCpu / "shot.0001.dpx").string(), a, err), c.name);
      check(fbio::readDPX((oAuto / "shot.0001.dpx").string(), b, err), c.name);
      if (maxRgbDiff(a, baseImg) <= (0.5f / 1023.0f)) {
        std::fprintf(stderr, "FAIL: %s left the picture unchanged\n", c.name);
        failures++;
      }
      if (maxRgbDiff(a, b) > (1.01f / 1023.0f)) {
        std::fprintf(stderr, "FAIL: %s GPU vs CPU parity > 1 DPX10 code\n", c.name);
        failures++;
      }
    }

    // A saved balance gives the same picture when loaded, from a file or as text.
    const fs::path balFile = tmp / "balance.txt";
    const fs::path saveOut = tmp / "bal_save";
    const fs::path loadOut = tmp / "bal_load";
    cmd = "\"" + cli + "\" render --backend cpu --input \"" + fadedIn.string() + "\" --output \"" +
          saveOut.string() + "\" --frames 1 --tone-mids 3,0 --save-balance \"" + balFile.string() +
          "\" --quiet > /dev/null";
    check(runCmd(cmd) == 0, "render with --save-balance");
    const std::string balText = readText(balFile);
    check(balText.rfind("FB-B1 ", 0) == 0, "saved balance is FB-B1 text");
    cmd = "\"" + cli + "\" render --backend cpu --input \"" + fadedIn.string() + "\" --output \"" +
          loadOut.string() + "\" --frames 1 --load-balance \"" + balFile.string() + "\" --quiet > /dev/null";
    check(runCmd(cmd) == 0, "render with --load-balance");
    fbio::Image sv, ld;
    check(fbio::readDPX((saveOut / "shot.0001.dpx").string(), sv, err), "read saved-balance render");
    check(fbio::readDPX((loadOut / "shot.0001.dpx").string(), ld, err), "read loaded-balance render");
    check(maxRgbDiff(sv, ld) == 0.0f, "loaded balance reproduces the saved render exactly");

    // Values outside a control's range, contradictions and a recovery that
    // would change nothing are refused with exit 2.
    const char *refused[] = {
        "--global-gain 9", "--tone-mids 3", "--recovery-target red", "--view nope",
        "--tone-curve off --tone-mids 1,1", "--balance-mode off --tone-mids 1,1",
        "--match-colour 0.5,0.5:nosuch",
        "--recovery-target red --recovery-dark 0.5,0.5,0.5 --recovery-bright 0.4,0.4,0.4"};
    for (const char *args : refused) {
      cmd = "\"" + cli + "\" render --backend cpu --input \"" + fadedIn.string() + "\" --output \"" +
            (tmp / "refused").string() + "\" --frames 1 " + args + " --quiet > /dev/null 2>&1";
      check(runCmd(cmd) == 2, args);
    }
    cmd = "\"" + cli + "\" guide > /dev/null";
    check(runCmd(cmd) == 0, "guide command");
  }

  // 9. Safety & exit codes
  cmd = "\"" + cli + "\" render --input \"" + fadedIn.string() + "\" --output \"" +
        fadedIn.string() + "\" --quiet 2>/dev/null";
  check(runCmd(cmd) == 2, "refuses writing into input folder (exit 2)");
#ifndef __APPLE__
  cmd = "\"" + cli + "\" render --backend metal --input \"" + fadedIn.string() + "\" --output \"" +
        (tmp / "metal_fail").string() + "\" --quiet 2>/dev/null";
  check(runCmd(cmd) == 3, "unavailable explicit backend exits 3");
#endif

  fs::remove_all(tmp, ec);
  if (failures == 0) {
    std::printf("PASS: all faded-balancer CLI tests passed\n");
    return 0;
  }
  std::fprintf(stderr, "FAILED: %d failure(s)\n", failures);
  return 1;
}

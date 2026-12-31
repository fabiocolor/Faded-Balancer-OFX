// Automated tests for faded-balancer headless CLI:
//   1. DPX 10-bit Method A round-trip I/O (both big-endian and little-endian)
//   2. Faded magenta DPX sequence -> balanced neutral DPX sequence + .cube LUT
//   3. Dark under-exposed DPX sequence -> highlight-safe & shadow-safe luma lift
//   4. Healthy balanced DPX sequence -> fail-closed (left untouched)
#include "FadedBalancerDPX.h"
#include "FadedBalancerDensitySolver.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

static int failures = 0;
static void check(bool ok, const char *what) {
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\n", what);
    failures++;
  }
}

static bool writeSyntheticSeq(const fs::path &dir, int nFrames, int w, int h,
                              bool fadedMagenta, bool darkUnderexposed, bool bigEndian) {
  fs::create_directories(dir);
  const float colours[6][3] = {
      {0.75f, 0.45f, 0.30f}, {0.30f, 0.55f, 0.25f}, {0.25f, 0.35f, 0.70f},
      {0.80f, 0.70f, 0.35f}, {0.55f, 0.25f, 0.45f}, {0.35f, 0.60f, 0.65f}};
  for (int f = 1; f <= nFrames; ++f) {
    fbio::Image img;
    img.width = w;
    img.height = h;
    img.channels = 3;
    img.format = fbio::Format::DPX;
    img.dpx.bigEndian = bigEndian;
    img.dpx.bitDepth = 10;
    img.dpx.packing = 1;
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
          // Compress into a dark under-exposed signal while keeping small bright highlights
          r = std::pow(r, 2.4f) * 0.45f;
          g = std::pow(g, 2.4f) * 0.45f;
          b = std::pow(b, 2.4f) * 0.45f;
        }
        if (fadedMagenta) {
          // Cyan dye loss: R density compressed + base stain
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
        img.rgba[idx + 3] = 1.0f;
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
  check(std::system(("\"" + cli + "\" version > /dev/null").c_str()) == 0, "cli version");
  check(std::system(("\"" + cli + "\" controls > /dev/null").c_str()) == 0, "cli controls");

  // 2. Faded magenta DPX (little-endian) -> balanced + .cube
  const fs::path fadedIn = tmp / "faded_in";
  const fs::path fadedOut = tmp / "faded_out";
  const fs::path fadedJson = tmp / "faded_summary.json";
  const fs::path fadedCube = tmp / "faded.cube";
  check(writeSyntheticSeq(fadedIn, 3, 192, 144, true, false, false), "write faded DPX");
  std::string cmd = "\"" + cli + "\" render --input \"" + fadedIn.string() + "\" --output \"" +
                    fadedOut.string() + "\" --frames 1-3 --summary \"" + fadedJson.string() +
                    "\" --export-cube \"" + fadedCube.string() + "\" --quiet";
  check(std::system(cmd.c_str()) == 0, "render faded DPX");
  std::string js = readText(fadedJson);
  check(js.find("\"fade_detected\": true") != std::string::npos, "faded magenta detected");
  check(fs::exists(fadedOut / "shot.0001.dpx") && fs::exists(fadedOut / "shot.0003.dpx"), "faded DPX written");
  check(fs::exists(fadedCube) && fs::file_size(fadedCube) > 100000, "cube LUT written");

  // Verify neutral ramp actually came back neutral!
  fbio::Image in1, out1;
  std::string err;
  check(fbio::readDPX((fadedIn / "shot.0001.dpx").string(), in1, err), "read faded in");
  check(fbio::readDPX((fadedOut / "shot.0001.dpx").string(), out1, err), "read faded out");
  size_t midIdx = (static_cast<size_t>(72) * 192 + 8) * 4;
  float castBefore = std::abs(in1.rgba[midIdx] - in1.rgba[midIdx + 1]);
  float castAfter = std::abs(out1.rgba[midIdx] - out1.rgba[midIdx + 1]);
  check(castAfter < castBefore * 0.35f, "magenta cast greatly reduced on neutral midtone");

  // 3. Dark under-exposed DPX (big-endian) -> highlight-safe & shadow-safe luma prep
  const fs::path darkIn = tmp / "dark_in";
  const fs::path darkOut = tmp / "dark_out";
  const fs::path darkJson = tmp / "dark_summary.json";
  check(writeSyntheticSeq(darkIn, 2, 192, 144, false, true, true), "write dark DPX");
  cmd = "\"" + cli + "\" render --input \"" + darkIn.string() + "\" --output \"" +
        darkOut.string() + "\" --frames 1-2 --summary \"" + darkJson.string() + "\" --quiet";
  check(std::system(cmd.c_str()) == 0, "render dark DPX");
  js = readText(darkJson);
  check(js.find("\"active\": true") != std::string::npos, "dark luma prep activated");
  fbio::Image dIn, dOut;
  check(fbio::readDPX((darkIn / "shot.0001.dpx").string(), dIn, err), "read dark in");
  check(fbio::readDPX((darkOut / "shot.0001.dpx").string(), dOut, err), "read dark out");
  float midBefore = dIn.rgba[midIdx + 1];
  float midAfter = dOut.rgba[midIdx + 1];
  float hiAfter = dOut.rgba[(static_cast<size_t>(140) * 192 + 8) * 4 + 1];
  check(midAfter > midBefore * 1.4f, "dark midtone lifted cleanly");
  check(hiAfter < 0.96f, "highlights preserved without clipping");

  // 4. Already-balanced DPX -> fail-closed (fade_detected: false, luma untouched)
  const fs::path okIn = tmp / "ok_in";
  const fs::path okJson = tmp / "ok_summary.json";
  check(writeSyntheticSeq(okIn, 2, 192, 144, false, false, true), "write balanced DPX");
  cmd = "\"" + cli + "\" analyze --input \"" + okIn.string() + "\" --frames 1-2 --summary \"" +
        okJson.string() + "\" --quiet";
  check(std::system(cmd.c_str()) == 0, "analyze balanced DPX");
  js = readText(okJson);
  check(js.find("\"already_balanced\": true") != std::string::npos, "healthy print fails closed");
  check(js.find("\"active\": false") != std::string::npos, "healthy luma stays untouched");

  fs::remove_all(tmp, ec);
  if (failures == 0) {
    std::printf("PASS: all faded-balancer CLI tests passed\n");
    return 0;
  }
  std::fprintf(stderr, "FAILED: %d failure(s)\n", failures);
  return 1;
}

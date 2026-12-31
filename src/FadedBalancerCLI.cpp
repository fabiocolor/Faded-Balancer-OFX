// Faded Balancer Pro — Headless CLI (1.9.1)
//
// Signal-path preparation for archival film restoration:
//   1. Exact Faded Balancer Pro optical-density channel balance (FadedBalancerDensitySolver.h)
//      + Neutral Black & White endpoints (fails closed on already-balanced prints)
//   2. Optional highlight- & shadow-safe Luma Signal Conditioning (lifts under-exposed /
//      crushed midtones into a healthy working envelope for downstream filters without
//      clipping highlights or crushing blacks)
//   3. Optional manual exposure / lift / gamma / gain controls + 33x33x33 .cube LUT export
//
// Solves once per shot so the transform is 100% temporally constant (zero introduced flicker).

#include "FadedBalancerDPX.h"
#include "FadedBalancerDensitySolver.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <mutex>
#include <regex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
using namespace fbdensity;

static constexpr const char *kCliVersion = "1.9.1";
static constexpr const char *kToolName = "faded-balancer-headless";

struct FrameEntry {
  int number = 0;
  std::string path;
  std::string filename;
};

struct Region {
  bool enabled = false;
  int x = 0, y = 0, w = 0, h = 0;
};

struct LumaStats {
  double q01 = 0.0, q05 = 0.0, q50 = 0.0, q95 = 0.0, q99 = 0.0;
  double meanR = 0.0, meanG = 0.0, meanB = 0.0;
  double clippedHighPct = 0.0;
  double crushedLowPct = 0.0;
};

struct LumaPrepCurve {
  bool active = false;
  float powerGamma = 1.0f;  // y' = y^powerGamma (powerGamma < 1 lifts midtones without clipping 1.0 or crushing 0.0)
  float exposureStops = 0.0f;
  float manualGamma = 1.0f;
  float manualLift = 0.0f;
  float manualGain = 1.0f;
  std::string note = "Luma in healthy working range; untouched";
};

struct Options {
  std::string command;  // version | controls | analyze | render
  std::string input;
  std::string output;
  std::string framesSpec;
  std::string shotRangeSpec;
  std::string summaryJson;
  std::string exportCube;
  Region region;

  std::string balanceMode = "auto";        // auto | off
  std::string workflowMode = "restore";    // restore | ml_prebalance | manual
  std::string archetype = "auto";          // auto | eastman_pink | magenta_cyan | two_strip
  float strength = 1.0f;
  float neutrality = 1.0f;
  float shadowGuard = 0.5f;
  float chromaLimit = 3.0f;
  bool neutralEndpoints = true;

  std::string lumaPrep = "auto";           // auto | off
  float targetMidtone = 0.34f;
  float maxHighlight = 0.92f;

  float exposure = 0.0f;
  float lift = 0.0f;
  float gamma = 1.0f;
  float gain = 1.0f;

  int sampleFrames = 9;
  int threads = 0;
  bool dryRun = false;
  bool quiet = false;
};

static std::string jsonEscape(const std::string &s) {
  std::ostringstream o;
  for (unsigned char c : s) {
    switch (c) {
      case '"': o << "\\\""; break;
      case '\\': o << "\\\\"; break;
      case '\b': o << "\\b"; break;
      case '\f': o << "\\f"; break;
      case '\n': o << "\\n"; break;
      case '\r': o << "\\r"; break;
      case '\t': o << "\\t"; break;
      default:
        if (c < 0x20) {
          o << "\\u" << std::hex << std::setw(4) << std::setfill('0') << int(c) << std::dec;
        } else {
          o << static_cast<char>(c);
        }
    }
  }
  return o.str();
}

static bool parseBoolFlag(const std::string &v, bool &out) {
  std::string lo = v;
  for (char &c : lo) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  if (lo == "on" || lo == "true" || lo == "1" || lo == "yes") { out = true; return true; }
  if (lo == "off" || lo == "false" || lo == "0" || lo == "no") { out = false; return true; }
  return false;
}

static bool parseFrameSpec(const std::string &spec, std::vector<std::pair<int, int>> &ranges) {
  if (spec.empty()) return true;
  std::stringstream ss(spec);
  std::string tok;
  while (std::getline(ss, tok, ',')) {
    if (tok.empty()) continue;
    auto dash = tok.find('-');
    try {
      if (dash == std::string::npos) {
        int n = std::stoi(tok);
        ranges.push_back({n, n});
      } else {
        int a = std::stoi(tok.substr(0, dash));
        int b = std::stoi(tok.substr(dash + 1));
        if (b < a) std::swap(a, b);
        ranges.push_back({a, b});
      }
    } catch (...) {
      return false;
    }
  }
  return !ranges.empty();
}

static bool frameInRanges(int n, const std::vector<std::pair<int, int>> &ranges) {
  if (ranges.empty()) return true;
  for (const auto &r : ranges) {
    if (n >= r.first && n <= r.second) return true;
  }
  return false;
}

static bool extractFrameNumber(const std::string &filename, int &numOut) {
  auto dot = filename.rfind('.');
  std::string stem = (dot == std::string::npos) ? filename : filename.substr(0, dot);
  int i = static_cast<int>(stem.size()) - 1;
  while (i >= 0 && std::isdigit(static_cast<unsigned char>(stem[i]))) --i;
  int start = i + 1;
  if (start >= static_cast<int>(stem.size())) return false;
  try {
    numOut = std::stoi(stem.substr(start));
    return true;
  } catch (...) {
    return false;
  }
}

static bool collectFrames(const std::string &inputPath, std::vector<FrameEntry> &frames, std::string &err) {
  std::error_code ec;
  if (!fs::exists(inputPath, ec)) {
    err = "Input path does not exist: " + inputPath;
    return false;
  }
  if (fs::is_regular_file(inputPath, ec)) {
    fs::path p(inputPath);
    int n = 0;
    extractFrameNumber(p.filename().string(), n);
    frames.push_back({n, p.string(), p.filename().string()});
    return true;
  }
  if (!fs::is_directory(inputPath, ec)) {
    err = "Input path is neither a file nor a directory: " + inputPath;
    return false;
  }
  for (const auto &entry : fs::directory_iterator(inputPath, ec)) {
    if (!entry.is_regular_file()) continue;
    std::string name = entry.path().filename().string();
    std::string ext = fbio::lowerExt(name);
    if (ext != ".dpx"
#ifdef FB_CLI_WITH_OPENEXR
        && ext != ".exr"
#endif
    ) continue;
    int num = 0;
    if (!extractFrameNumber(name, num)) continue;
    frames.push_back({num, entry.path().string(), name});
  }
  std::sort(frames.begin(), frames.end(),
            [](const FrameEntry &a, const FrameEntry &b) { return a.number < b.number; });
  if (frames.empty()) {
    err = "No supported DPX/EXR frames found in: " + inputPath;
    return false;
  }
  return true;
}

static bool parseRegion(const std::string &spec, Region &r) {
  std::stringstream ss(spec);
  std::string tok;
  int vals[4];
  int idx = 0;
  while (std::getline(ss, tok, ',') && idx < 4) {
    try {
      vals[idx++] = std::stoi(tok);
    } catch (...) {
      return false;
    }
  }
  if (idx != 4 || vals[2] <= 0 || vals[3] <= 0) return false;
  r.enabled = true;
  r.x = vals[0];
  r.y = vals[1];
  r.w = vals[2];
  r.h = vals[3];
  return true;
}

static inline float signedPow(float v, float p) {
  if (!std::isfinite(v)) return 0.0f;
  if (v >= 0.0f) return std::pow(v, p);
  return -std::pow(-v, p);
}

static inline void applyLumaAndManual(const LumaPrepCurve &lp, float &r, float &g, float &b) {
  if (lp.active && std::abs(lp.powerGamma - 1.0f) > 1e-4f) {
    const float y = std::max(0.0f, 0.2126f * r + 0.7152f * g + 0.0722f * b);
    if (y > 1e-6f && y < 1.0f) {
      const float yNew = std::pow(y, lp.powerGamma);
      // Cap deep-black boost gently so sensor-floor noise never explodes
      const float scale = std::min(4.0f, yNew / y);
      r *= scale;
      g *= scale;
      b *= scale;
    }
  }
  if (std::abs(lp.exposureStops) > 1e-5f) {
    const float mult = std::pow(2.0f, lp.exposureStops);
    r *= mult;
    g *= mult;
    b *= mult;
  }
  if (std::abs(lp.manualLift) > 1e-5f || std::abs(lp.manualGain - 1.0f) > 1e-5f) {
    r = r * lp.manualGain + lp.manualLift * (1.0f - r);
    g = g * lp.manualGain + lp.manualLift * (1.0f - g);
    b = b * lp.manualGain + lp.manualLift * (1.0f - b);
  }
  if (std::abs(lp.manualGamma - 1.0f) > 1e-5f) {
    const float invG = 1.0f / std::max(0.2f, lp.manualGamma);
    r = signedPow(r, invG);
    g = signedPow(g, invG);
    b = signedPow(b, invG);
  }
}

static LumaStats measureSamples(const std::vector<Sample> &samples,
                                const UnfadeSettings *balance,
                                const LumaPrepCurve *lumaPrep) {
  LumaStats st;
  if (samples.empty()) return st;
  std::vector<float> ys;
  ys.reserve(samples.size());
  double sR = 0.0, sG = 0.0, sB = 0.0;
  size_t clipHi = 0, crushLo = 0;
  for (const auto &sp : samples) {
    float r = sp.r, g = sp.g, b = sp.b;
    if (balance) applyBalance(*balance, r, g, b);
    if (lumaPrep) applyLumaAndManual(*lumaPrep, r, g, b);
    if (!std::isfinite(r) || !std::isfinite(g) || !std::isfinite(b)) continue;
    float y = 0.2126f * r + 0.7152f * g + 0.0722f * b;
    ys.push_back(y);
    sR += r;
    sG += g;
    sB += b;
    if (std::max(r, std::max(g, b)) >= 0.995f) clipHi++;
    if (std::min(r, std::min(g, b)) <= 0.002f) crushLo++;
  }
  if (ys.empty()) return st;
  st.q01 = quantileOf(ys, 0.01);
  st.q05 = quantileOf(ys, 0.05);
  st.q50 = quantileOf(ys, 0.50);
  st.q95 = quantileOf(ys, 0.95);
  st.q99 = quantileOf(ys, 0.99);
  const double invN = 1.0 / static_cast<double>(ys.size());
  st.meanR = sR * invN;
  st.meanG = sG * invN;
  st.meanB = sB * invN;
  st.clippedHighPct = 100.0 * static_cast<double>(clipHi) * invN;
  st.crushedLowPct = 100.0 * static_cast<double>(crushLo) * invN;
  return st;
}

static LumaPrepCurve solveLumaPrep(const LumaStats &postBalance, const Options &opt) {
  LumaPrepCurve lp;
  lp.exposureStops = opt.exposure;
  lp.manualGamma = opt.gamma;
  lp.manualLift = opt.lift;
  lp.manualGain = opt.gain;

  if (opt.lumaPrep == "off") {
    lp.note = "Auto luma prep disabled";
    return lp;
  }

  // Only lift automatically when signal midtone is genuinely dark/low (< 0.22)
  // AND highlights still have headroom (< 0.85) so filters get clean working signal
  // without clipping highlights or crushing shadows.
  const double q50 = postBalance.q50;
  const double q99 = postBalance.q99;
  const double target = std::max(0.20, std::min(0.55, static_cast<double>(opt.targetMidtone)));
  const double hiCap = std::max(0.80, std::min(0.96, static_cast<double>(opt.maxHighlight)));

  if (q50 > 0.008 && q50 < 0.22 && q99 < 0.85) {
    double gTarget = std::log(target) / std::log(q50);
    double gHeadroom = 0.48;
    if (q99 > 0.05 && q99 < hiCap) {
      gHeadroom = std::log(hiCap) / std::log(q99);
    }
    double gFinal = std::max(0.48, std::max(gHeadroom, std::min(1.0, gTarget)));
    if (gFinal < 0.96) {
      lp.active = true;
      lp.powerGamma = static_cast<float>(gFinal);
      std::ostringstream oss;
      oss << std::fixed << std::setprecision(3)
          << "Dark signal detected (median luma " << q50 << ", q99 " << q99
          << "): applied highlight-safe midtone lift (power gamma " << gFinal
          << ", q99 cap <= " << hiCap << ")";
      lp.note = oss.str();
      return lp;
    }
  }
  std::ostringstream oss;
  oss << std::fixed << std::setprecision(3)
      << "Luma working range already healthy (median " << q50 << ", q99 " << q99 << "); untouched";
  lp.note = oss.str();
  return lp;
}

static bool writeCubeLUT(const std::string &path,
                         const UnfadeSettings &bal,
                         const LumaPrepCurve &lp,
                         std::string &err) {
  std::error_code ec;
  fs::path cp(path);
  if (cp.has_parent_path()) fs::create_directories(cp.parent_path(), ec);
  std::ofstream out(path, std::ios::trunc);
  if (!out) {
    err = "Cannot open .cube file for writing: " + path;
    return false;
  }
  constexpr int N = 33;
  out << "# Generated by Faded Balancer Pro CLI " << kCliVersion << "\n";
  out << "TITLE \"Faded Balancer Pro Signal Prep\"\n";
  out << "LUT_3D_SIZE " << N << "\n";
  out << "DOMAIN_MIN 0.0 0.0 0.0\n";
  out << "DOMAIN_MAX 1.0 1.0 1.0\n";
  out << std::fixed << std::setprecision(6);
  for (int bi = 0; bi < N; ++bi) {
    for (int gi = 0; gi < N; ++gi) {
      for (int ri = 0; ri < N; ++ri) {
        float r = static_cast<float>(ri) / static_cast<float>(N - 1);
        float g = static_cast<float>(gi) / static_cast<float>(N - 1);
        float b = static_cast<float>(bi) / static_cast<float>(N - 1);
        applyBalance(bal, r, g, b);
        applyLumaAndManual(lp, r, g, b);
        r = std::max(0.0f, std::min(1.0f, r));
        g = std::max(0.0f, std::min(1.0f, g));
        b = std::max(0.0f, std::min(1.0f, b));
        out << r << " " << g << " " << b << "\n";
      }
    }
  }
  return out.good();
}

static void printControlsJson() {
  std::cout << R"({
  "tool": "faded-balancer-headless",
  "version": "1.9.1",
  "commands": ["version", "controls", "analyze", "render"],
  "controls": {
    "balance_mode": {"type": "choice", "choices": ["auto", "off"], "default": "auto", "description": "Optical-density dye-fade auto balance (fails closed on balanced prints)."},
    "workflow_mode": {"type": "choice", "choices": ["restore", "ml_prebalance", "manual"], "default": "restore", "description": "restore = full optical density balance; ml_prebalance = conservative signal prep with lower gain cap; manual = bypass auto balance."},
    "archetype": {"type": "choice", "choices": ["auto", "eastman_pink", "magenta_cyan", "two_strip"], "default": "auto", "description": "Optional fade archetype override when forcing a known stock."},
    "strength": {"type": "float", "min": 0.0, "max": 1.0, "default": 1.0, "description": "Overall balance blend strength."},
    "neutrality": {"type": "float", "min": 0.0, "max": 1.0, "default": 1.0, "description": "Cast neutrality at solved luminance."},
    "shadow_guard": {"type": "float", "min": 0.0, "max": 1.0, "default": 0.5, "description": "Shadow noise and neutral-black guard."},
    "chroma_limit": {"type": "float", "min": 0.0, "max": 8.0, "default": 3.0, "description": "Maximum colour stretch limit (0 = off)."},
    "neutral_endpoints": {"type": "bool", "default": true, "description": "Apply Neutral Black & White endpoint lock after density balance."},
    "luma_prep": {"type": "choice", "choices": ["auto", "off"], "default": "auto", "description": "Highlight- and shadow-safe midtone lift when scan median luma is too dark (<0.22) for downstream restoration filters."},
    "target_midtone": {"type": "float", "min": 0.20, "max": 0.55, "default": 0.34, "description": "Target working median luminance when luma_prep activates."},
    "exposure": {"type": "float", "min": -3.0, "max": 3.0, "default": 0.0, "description": "Manual exposure offset in stops."},
    "lift": {"type": "float", "min": -0.5, "max": 0.5, "default": 0.0, "description": "Manual shadow lift."},
    "gamma": {"type": "float", "min": 0.4, "max": 2.5, "default": 1.0, "description": "Manual midtone gamma."},
    "gain": {"type": "float", "min": 0.2, "max": 4.0, "default": 1.0, "description": "Manual highlight gain."}
  }
}
)";
}

static void printHelp() {
  std::cout << "Faded Balancer Pro CLI " << kCliVersion << "\n"
            << "Usage:\n"
            << "  faded-balancer version\n"
            << "  faded-balancer controls\n"
            << "  faded-balancer analyze --input <dir|file> [options]\n"
            << "  faded-balancer render  --input <dir|file> --output <dir|file> [options]\n\n"
            << "Options:\n"
            << "  --frames <A-B[,C-D]>          Target frames to render/analyze\n"
            << "  --shot-range <A-B>            Shot range used for shot-constant solving\n"
            << "  --region <x,y,w,h>            Active picture area in pixels (skip overscan)\n"
            << "  --balance-mode auto|off       Optical-density auto balance (default: auto)\n"
            << "  --workflow-mode restore|ml_prebalance|manual (default: restore)\n"
            << "  --archetype auto|eastman_pink|magenta_cyan|two_strip (default: auto)\n"
            << "  --strength <0..1>             Balance strength (default: 1.0)\n"
            << "  --neutrality <0..1>           Neutrality strength (default: 1.0)\n"
            << "  --shadow-guard <0..1>         Shadow noise guard (default: 0.5)\n"
            << "  --chroma-limit <0..8>         Chroma stretch limit (default: 3.0)\n"
            << "  --neutral-endpoints on|off    Neutral Black & White lock (default: on)\n"
            << "  --luma-prep auto|off          Highlight/shadow-safe dark-scan lift (default: auto)\n"
            << "  --target-midtone <0.20..0.55> Working midtone target (default: 0.34)\n"
            << "  --exposure <-3..3>            Manual exposure in stops (default: 0)\n"
            << "  --lift <-0.5..0.5>            Manual lift (default: 0)\n"
            << "  --gamma <0.4..2.5>            Manual gamma (default: 1)\n"
            << "  --gain <0.2..4.0>             Manual gain (default: 1)\n"
            << "  --export-cube <path.cube>     Export 33x33x33 3D LUT\n"
            << "  --summary <path.json>         Write JSON summary report\n"
            << "  --threads <N>                 Worker thread count (default: auto)\n"
            << "  --dry-run                     Solve & validate without writing frames\n"
            << "  --quiet                       Suppress progress output\n";
}

static bool parseArgs(int argc, char **argv, Options &opt, std::string &err) {
  if (argc < 2) {
    printHelp();
    return false;
  }
  std::string cmd = argv[1];
  if (cmd == "--version" || cmd == "-v" || cmd == "version") {
    opt.command = "version";
    return true;
  }
  if (cmd == "--help" || cmd == "-h" || cmd == "help") {
    printHelp();
    std::exit(0);
  }
  if (cmd == "controls") {
    opt.command = "controls";
    return true;
  }
  if (cmd != "analyze" && cmd != "render") {
    err = "Unknown command: " + cmd + " (expected version, controls, analyze, or render)";
    return false;
  }
  opt.command = cmd;

  auto needVal = [&](int &i, const std::string &flag) -> std::string {
    if (i + 1 >= argc) {
      err = "Missing value for " + flag;
      return "";
    }
    return argv[++i];
  };

  for (int i = 2; i < argc; ++i) {
    std::string a = argv[i];
    if (a == "--input" || a == "-i") { opt.input = needVal(i, a); if (!err.empty()) return false; }
    else if (a == "--output" || a == "-o") { opt.output = needVal(i, a); if (!err.empty()) return false; }
    else if (a == "--frames") { opt.framesSpec = needVal(i, a); if (!err.empty()) return false; }
    else if (a == "--shot-range") { opt.shotRangeSpec = needVal(i, a); if (!err.empty()) return false; }
    else if (a == "--summary") { opt.summaryJson = needVal(i, a); if (!err.empty()) return false; }
    else if (a == "--export-cube") { opt.exportCube = needVal(i, a); if (!err.empty()) return false; }
    else if (a == "--region") {
      std::string v = needVal(i, a);
      if (!err.empty() || !parseRegion(v, opt.region)) { err = "Invalid --region (expected x,y,w,h): " + v; return false; }
    }
    else if (a == "--balance-mode") { opt.balanceMode = needVal(i, a); if (!err.empty()) return false; }
    else if (a == "--workflow-mode") { opt.workflowMode = needVal(i, a); if (!err.empty()) return false; }
    else if (a == "--archetype") { opt.archetype = needVal(i, a); if (!err.empty()) return false; }
    else if (a == "--strength") { opt.strength = std::stof(needVal(i, a)); if (!err.empty()) return false; }
    else if (a == "--neutrality") { opt.neutrality = std::stof(needVal(i, a)); if (!err.empty()) return false; }
    else if (a == "--shadow-guard") { opt.shadowGuard = std::stof(needVal(i, a)); if (!err.empty()) return false; }
    else if (a == "--chroma-limit") { opt.chromaLimit = std::stof(needVal(i, a)); if (!err.empty()) return false; }
    else if (a == "--neutral-endpoints") {
      std::string v = needVal(i, a);
      if (!err.empty() || !parseBoolFlag(v, opt.neutralEndpoints)) { err = "Invalid --neutral-endpoints: " + v; return false; }
    }
    else if (a == "--luma-prep") { opt.lumaPrep = needVal(i, a); if (!err.empty()) return false; }
    else if (a == "--target-midtone") { opt.targetMidtone = std::stof(needVal(i, a)); if (!err.empty()) return false; }
    else if (a == "--exposure") { opt.exposure = std::stof(needVal(i, a)); if (!err.empty()) return false; }
    else if (a == "--lift") { opt.lift = std::stof(needVal(i, a)); if (!err.empty()) return false; }
    else if (a == "--gamma") { opt.gamma = std::stof(needVal(i, a)); if (!err.empty()) return false; }
    else if (a == "--gain") { opt.gain = std::stof(needVal(i, a)); if (!err.empty()) return false; }
    else if (a == "--sample-frames") { opt.sampleFrames = std::max(1, std::stoi(needVal(i, a))); if (!err.empty()) return false; }
    else if (a == "--threads") { opt.threads = std::max(1, std::stoi(needVal(i, a))); if (!err.empty()) return false; }
    else if (a == "--dry-run") { opt.dryRun = true; }
    else if (a == "--quiet" || a == "-q") { opt.quiet = true; }
    else if (a == "--help" || a == "-h") { printHelp(); std::exit(0); }
    else { err = "Unknown argument: " + a; return false; }
  }

  if (opt.input.empty()) { err = "--input is required"; return false; }
  if (opt.command == "render" && opt.output.empty()) { err = "--output is required for render"; return false; }
  if (opt.balanceMode != "auto" && opt.balanceMode != "off") { err = "Invalid --balance-mode"; return false; }
  if (opt.workflowMode != "restore" && opt.workflowMode != "ml_prebalance" && opt.workflowMode != "manual") {
    err = "Invalid --workflow-mode";
    return false;
  }
  if (opt.archetype != "auto" && opt.archetype != "eastman_pink" && opt.archetype != "magenta_cyan" &&
      opt.archetype != "two_strip") {
    err = "Invalid --archetype";
    return false;
  }
  if (opt.lumaPrep != "auto" && opt.lumaPrep != "off") { err = "Invalid --luma-prep"; return false; }
  return true;
}

static std::string statsToJson(const LumaStats &s) {
  std::ostringstream o;
  o << std::fixed << std::setprecision(4)
    << "{\"q01\":" << s.q01
    << ",\"q05\":" << s.q05
    << ",\"q50\":" << s.q50
    << ",\"q95\":" << s.q95
    << ",\"q99\":" << s.q99
    << ",\"mean_rgb\":[" << s.meanR << "," << s.meanG << "," << s.meanB << "]"
    << ",\"clipped_high_pct\":" << std::setprecision(3) << s.clippedHighPct
    << ",\"crushed_low_pct\":" << s.crushedLowPct << "}";
  return o.str();
}

int main(int argc, char **argv) {
  Options opt;
  std::string err;
  if (!parseArgs(argc, argv, opt, err)) {
    if (!err.empty()) std::cerr << "Error: " << err << "\n";
    return 2;
  }
  if (opt.command == "version") {
    std::cout << kToolName << " " << kCliVersion << " (Faded Balancer Pro headless CLI)\n";
    return 0;
  }
  if (opt.command == "controls") {
    printControlsJson();
    return 0;
  }

  auto tStart = std::chrono::steady_clock::now();

  std::vector<FrameEntry> allFrames;
  if (!collectFrames(opt.input, allFrames, err)) {
    std::cerr << "Error: " << err << "\n";
    return 2;
  }

  std::vector<std::pair<int, int>> targetRanges, shotRanges;
  if (!parseFrameSpec(opt.framesSpec, targetRanges)) {
    std::cerr << "Error: Invalid --frames specification: " << opt.framesSpec << "\n";
    return 2;
  }
  if (!parseFrameSpec(opt.shotRangeSpec, shotRanges)) {
    std::cerr << "Error: Invalid --shot-range specification: " << opt.shotRangeSpec << "\n";
    return 2;
  }

  std::vector<FrameEntry> targetFrames, solvePool;
  for (const auto &fe : allFrames) {
    if (frameInRanges(fe.number, targetRanges)) targetFrames.push_back(fe);
    if (shotRanges.empty() ? frameInRanges(fe.number, targetRanges) : frameInRanges(fe.number, shotRanges)) {
      solvePool.push_back(fe);
    }
  }
  if (targetFrames.empty()) {
    std::cerr << "Error: No frames matched --frames range.\n";
    return 2;
  }
  if (solvePool.empty()) solvePool = targetFrames;

  // Pick evenly spaced representative frames across the shot for shot-constant solving
  std::vector<FrameEntry> sampledList;
  const int nSample = std::min<int>(opt.sampleFrames, static_cast<int>(solvePool.size()));
  if (nSample == 1) {
    sampledList.push_back(solvePool[solvePool.size() / 2]);
  } else {
    for (int i = 0; i < nSample; ++i) {
      size_t idx = static_cast<size_t>(std::llround(
          static_cast<double>(i) * static_cast<double>(solvePool.size() - 1) / static_cast<double>(nSample - 1)));
      sampledList.push_back(solvePool[idx]);
    }
  }

  std::vector<Sample> samples;
  NoiseAccumulator noise;
  const size_t perFrameBudget = std::max<size_t>(8000, 90000 / static_cast<size_t>(std::max(1, nSample)));
  int imgWidth = 0, imgHeight = 0;

  for (const auto &fe : sampledList) {
    fbio::Image img;
    if (!fbio::readImage(fe.path, img, err)) {
      std::cerr << "Error: " << err << "\n";
      return 1;
    }
    imgWidth = img.width;
    imgHeight = img.height;
    int x1 = 0, y1 = 0, x2 = img.width, y2 = img.height;
    if (opt.region.enabled) {
      x1 = std::max(0, std::min(img.width - 1, opt.region.x));
      y1 = std::max(0, std::min(img.height - 1, opt.region.y));
      x2 = std::max(x1 + 1, std::min(img.width, opt.region.x + opt.region.w));
      y2 = std::max(y1 + 1, std::min(img.height, opt.region.y + opt.region.h));
    }
    auto reader = [&](int x, int y, float px[4]) -> bool {
      if (x < 0 || y < 0 || x >= img.width || y >= img.height) return false;
      size_t idx = (static_cast<size_t>(y) * img.width + x) * 4;
      px[0] = img.rgba[idx + 0];
      px[1] = img.rgba[idx + 1];
      px[2] = img.rgba[idx + 2];
      px[3] = img.rgba[idx + 3];
      return true;
    };
    gatherFrameSamples(reader, x1, y1, x2, y2, img.channels == 4, perFrameBudget, samples, noise);
  }

  LumaStats beforeStats = measureSamples(samples, nullptr, nullptr);

  int wfInt = (opt.workflowMode == "ml_prebalance") ? 1 : (opt.workflowMode == "manual" ? 2 : 0);
  int archInt = (opt.archetype == "eastman_pink") ? 1
              : (opt.archetype == "magenta_cyan" ? 2 : (opt.archetype == "two_strip" ? 3 : 0));

  SolverResult solved;
  UnfadeSettings settings;
  settings.workflowMode = (opt.balanceMode == "off") ? 2 : wfInt;
  settings.strength = std::max(0.0f, std::min(1.0f, opt.strength));
  settings.neutrality = std::max(0.0f, std::min(1.0f, opt.neutrality));
  settings.guard = std::max(0.0f, std::min(1.0f, opt.shadowGuard));

  if (opt.balanceMode == "auto" && wfInt != 2) {
    SolverInputs sin;
    sin.workflowMode = wfInt;
    sin.archetype = archInt;
    sin.shadowGuard = opt.shadowGuard;
    sin.recovery = 1.0;
    sin.framesSampled = static_cast<int>(sampledList.size());
    sin.toneCurve = true;
    sin.chromaLimit = opt.chromaLimit;

    solved = solveOpticalDensity(samples, noise, sin);
    if (solved.detected) {
      for (int c = 0; c < 3; ++c) {
        settings.base[c] = static_cast<float>(solved.baseOffset[c]);
        settings.gain[c] = static_cast<float>(solved.dyeGain[c]);
        settings.gamma[c] = static_cast<float>(solved.midGamma[c]);
        settings.anchor[c] = static_cast<float>(solved.anchorDensity[c]);
      }
      settings.crosstalk = static_cast<float>(solved.crosstalk);
      settings.tone = solved.tone;
      if (opt.neutralEndpoints) {
        solved.endpoints = solveNeutralEndpoints(samples, settings);
        settings.endpoints = solved.endpoints.endpoints;
      }
    }
  } else {
    solved.statusMessage = (opt.balanceMode == "off") ? "Auto balance bypassed (--balance-mode off)" : "Manual mode";
    solved.healthMessage = "Bypassed";
  }

  LumaStats postBalanceStats = measureSamples(samples, &settings, nullptr);
  LumaPrepCurve lumaPrep = solveLumaPrep(postBalanceStats, opt);
  LumaStats afterStats = measureSamples(samples, &settings, &lumaPrep);

  if (!opt.exportCube.empty() && !opt.dryRun) {
    if (!writeCubeLUT(opt.exportCube, settings, lumaPrep, err)) {
      std::cerr << "Error: " << err << "\n";
      return 1;
    }
  }

  size_t framesRendered = 0;
  if (opt.command == "render") {
    bool singleFileOut = (targetFrames.size() == 1 && !fbio::lowerExt(opt.output).empty());
    if (!opt.dryRun) {
      std::error_code ec;
      if (singleFileOut) {
        fs::path outP(opt.output);
        if (outP.has_parent_path()) fs::create_directories(outP.parent_path(), ec);
      } else {
        fs::create_directories(opt.output, ec);
      }
      if (ec) {
        std::cerr << "Error: Cannot create output directory: " << ec.message() << "\n";
        return 1;
      }

      const int hwThreads = static_cast<int>(std::max(1u, std::thread::hardware_concurrency()));
      const int nThreads = opt.threads > 0 ? opt.threads : std::min(hwThreads, static_cast<int>(targetFrames.size()));
      std::atomic<size_t> nextIdx{0};
      std::atomic<bool> failed{false};
      std::mutex errMu;
      std::string workerErr;

      auto worker = [&]() {
        while (!failed.load()) {
          size_t idx = nextIdx.fetch_add(1);
          if (idx >= targetFrames.size()) break;
          const FrameEntry &fe = targetFrames[idx];
          fbio::Image img;
          std::string lerr;
          if (!fbio::readImage(fe.path, img, lerr)) {
            std::lock_guard<std::mutex> lk(errMu);
            if (!failed.exchange(true)) workerErr = lerr;
            break;
          }
          const size_t nPix = static_cast<size_t>(img.width) * img.height;
          for (size_t p = 0; p < nPix; ++p) {
            float r = img.rgba[p * 4 + 0];
            float g = img.rgba[p * 4 + 1];
            float b = img.rgba[p * 4 + 2];
            applyBalance(settings, r, g, b);
            applyLumaAndManual(lumaPrep, r, g, b);
            img.rgba[p * 4 + 0] = r;
            img.rgba[p * 4 + 1] = g;
            img.rgba[p * 4 + 2] = b;
          }
          std::string outPath = singleFileOut ? opt.output : (fs::path(opt.output) / fe.filename).string();
          if (!fbio::writeImage(outPath, img, lerr)) {
            std::lock_guard<std::mutex> lk(errMu);
            if (!failed.exchange(true)) workerErr = lerr;
            break;
          }
        }
      };

      std::vector<std::thread> pool;
      for (int t = 0; t < nThreads; ++t) pool.emplace_back(worker);
      for (auto &th : pool) th.join();

      if (failed.load()) {
        std::cerr << "Error: " << workerErr << "\n";
        return 1;
      }
      framesRendered = targetFrames.size();
    }
  }

  double elapsedSec = std::chrono::duration<double>(std::chrono::steady_clock::now() - tStart).count();

  std::ostringstream js;
  js << std::fixed << std::setprecision(4)
     << "{\n"
     << "  \"ok\": true,\n"
     << "  \"tool\": \"" << kToolName << "\",\n"
     << "  \"version\": \"" << kCliVersion << "\",\n"
     << "  \"command\": \"" << opt.command << "\",\n"
     << "  \"dry_run\": " << (opt.dryRun ? "true" : "false") << ",\n"
     << "  \"width\": " << imgWidth << ",\n"
     << "  \"height\": " << imgHeight << ",\n"
     << "  \"frames_total\": " << targetFrames.size() << ",\n"
     << "  \"frames_rendered\": " << framesRendered << ",\n"
     << "  \"frames_sampled\": " << sampledList.size() << ",\n"
     << "  \"seconds\": " << std::setprecision(3) << elapsedSec << ",\n"
     << "  \"balance\": {\n"
     << "    \"mode\": \"" << opt.balanceMode << "\",\n"
     << "    \"workflow_mode\": \"" << opt.workflowMode << "\",\n"
     << "    \"fade_detected\": " << (solved.detected ? "true" : "false") << ",\n"
     << "    \"already_balanced\": " << (solved.alreadyBalanced ? "true" : "false") << ",\n"
     << "    \"confidence\": " << std::setprecision(3) << solved.confidence << ",\n"
     << "    \"dye_health_rgb\": [" << solved.dyeHealth[0] << ", " << solved.dyeHealth[1] << ", " << solved.dyeHealth[2] << "],\n"
     << "    \"neutral_endpoints_active\": " << (settings.endpoints.on ? "true" : "false") << ",\n"
     << "    \"neutral_endpoints_note\": \"" << jsonEscape(solved.endpoints.note) << "\",\n"
     << "    \"status\": \"" << jsonEscape(solved.statusMessage) << "\",\n"
     << "    \"health\": \"" << jsonEscape(solved.healthMessage) << "\"\n"
     << "  },\n"
     << "  \"luma_prep\": {\n"
     << "    \"mode\": \"" << opt.lumaPrep << "\",\n"
     << "    \"active\": " << (lumaPrep.active ? "true" : "false") << ",\n"
     << "    \"power_gamma\": " << std::setprecision(4) << lumaPrep.powerGamma << ",\n"
     << "    \"note\": \"" << jsonEscape(lumaPrep.note) << "\"\n"
     << "  },\n"
     << "  \"signal_before\": " << statsToJson(beforeStats) << ",\n"
     << "  \"signal_after_balance\": " << statsToJson(postBalanceStats) << ",\n"
     << "  \"signal_after\": " << statsToJson(afterStats) << "\n"
     << "}\n";

  const std::string jsonText = js.str();
  if (!opt.summaryJson.empty()) {
    std::error_code ec;
    fs::path sp(opt.summaryJson);
    if (sp.has_parent_path()) fs::create_directories(sp.parent_path(), ec);
    std::ofstream sf(opt.summaryJson, std::ios::trunc);
    if (!sf) {
      std::cerr << "Error: Cannot write summary JSON: " << opt.summaryJson << "\n";
      return 1;
    }
    sf << jsonText;
  }

  if (!opt.quiet || opt.summaryJson.empty()) {
    std::cout << jsonText;
  }
  return 0;
}

// Faded Balancer Pro — Headless CLI (1.11.0)
//
// Signal-path preparation & restoration for archival film scans:
//   1. Exact Faded Balancer Pro optical-density channel balance (FadedBalancerDensitySolver.h)
//      + Neutral Black & White endpoints (fails closed on already-balanced prints)
//      + Optional Pick Neutral anchor (--pick-neutral) & Reference Still match (--reference-still)
//   2. Optional highlight- & shadow-safe Luma Signal Conditioning (lifts under-exposed /
//      crushed midtones into a healthy working envelope for downstream filters without
//      clipping highlights or crushing blacks)
//   3. Optional manual exposure / lift / gamma / gain controls + 33x33x33 .cube LUT export
//   4. GPU-accelerated execution sharing the OFX plugin's own kernels (OpenCL / CUDA / Metal)
//      with automatic GPU->CPU fallback and pipelined read -> process -> write I/O.
//
// Solves once per shot so the transform is 100% temporally constant (zero introduced flicker).
// Exit status: 0 success, 1 render/IO failure, 2 invalid arguments/refused output, 3 backend unavailable.

#include "FadedBalancerCLI_Controls.h"
#include "FadedBalancerCLI_GPU.h"
#include "FadedBalancerDPX.h"
#include "FadedBalancerDensitySolver.h"
#include "FadedBalancerFS.h"
#include "FadedBalancerReferenceSampling.h"
#include "FadedBalancerShotGrade.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

using namespace fbdensity;

static constexpr const char *kCliVersion = "1.11.0";
static constexpr const char *kToolName = "faded-balancer-headless";
static constexpr int kExitOk = 0;
static constexpr int kExitFailed = 1;
static constexpr int kExitUsage = 2;
static constexpr int kExitNoEngine = 3;

struct FrameEntry {
  int number = 0;
  std::string path;
  std::string filename;
};

struct Region {
  bool enabled = false;
  int x = 0, y = 0, w = 0, h = 0;
};

struct NeutralPick {
  bool enabled = false;
  double x = 0.5;
  double y = 0.5;
};

struct LumaStats {
  double q01 = 0.0, q05 = 0.0, q50 = 0.0, q95 = 0.0, q99 = 0.0;
  double meanR = 0.0, meanG = 0.0, meanB = 0.0;
  double clippedHighPct = 0.0;
  double crushedLowPct = 0.0;
};

struct LumaPrepCurve {
  bool active = false;
  float powerGamma = 1.0f;
  float exposureStops = 0.0f;
  float manualGamma = 1.0f;
  float manualLift = 0.0f;
  float manualGain = 1.0f;
  std::string note = "Luma in healthy working range; untouched";
};

struct Options {
  std::string command;  // version | controls | guide | analyze | render
  std::string input;
  std::string output;
  std::string framesSpec;
  std::string shotRangeSpec;
  std::string summaryJson;
  std::string exportCube;
  Region region;
  NeutralPick pickNeutral;
  NeutralPick pickNeutral2;
  NeutralPick recoveryDarkPick;
  NeutralPick recoveryBrightPick;

  // Every plug-in stage (see FadedBalancerCLI_Controls.h) and which of its
  // controls the command line gave.
  fbcli::ExtOptions ext;
  std::set<std::string> given;
  std::vector<std::string> matchSpecs;    // --match-colour SRC:TARGET[:strength[:range[:tone]]]
  std::vector<std::string> protectSpecs;  // --protect-colour SRC[:range[:tone]]
  std::string saveBalance, loadBalance;   // FB-B1 text, as the plug-in's Copy Shot Balance
  std::string saveMatch, loadMatch;       // FB-M1 text, as the plug-in's Copy Shot Match

  std::string backend = "auto";            // auto | opencl | cuda | metal | cpu
  std::string outputFormat = "same";       // same | dpx | exr
  int dpxBitDepth = 0;                     // 0 = preserve (else 8, 10, 12, 16)
  std::string exrPixelType = "same";       // same | half | float
  std::string exrCompression = "same";     // same | none | zips | zip | piz

  std::string balanceMode = "auto";        // auto | off
  std::string workflowMode = "restore";    // restore | ml_prebalance | manual
  std::string archetype = "auto";          // auto | eastman_pink | magenta_cyan | two_strip
  float strength = 1.0f;
  float neutrality = 1.0f;
  float shadowGuard = 0.5f;
  float chromaLimit = 3.0f;
  bool neutralEndpoints = true;
  bool exactSourceLuma = false;

  std::string referenceStill;
  float referenceStrength = 1.0f;
  std::string referenceEncoding = "display";  // display | linear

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

static std::string lowerStr(std::string s) {
  for (char &c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

static bool parseBoolFlag(const std::string &v, bool &out) {
  std::string lo = lowerStr(v);
  if (lo == "on" || lo == "true" || lo == "1" || lo == "yes") { out = true; return true; }
  if (lo == "off" || lo == "false" || lo == "0" || lo == "no") { out = false; return true; }
  return false;
}

static bool parseFloatStrict(const std::string &s, float &out) {
  try {
    size_t used = 0;
    float v = std::stof(s, &used);
    if (used == s.size() && std::isfinite(v)) { out = v; return true; }
  } catch (...) {}
  return false;
}

static bool parseIntStrict(const std::string &s, int &out) {
  try {
    size_t used = 0;
    int v = std::stoi(s, &used);
    if (used == s.size()) { out = v; return true; }
  } catch (...) {}
  return false;
}

static bool parseFrameSpec(const std::string &spec, std::vector<std::pair<int, int>> &ranges) {
  if (spec.empty()) return true;
  std::stringstream ss(spec);
  std::string tok;
  while (std::getline(ss, tok, ',')) {
    if (tok.empty()) continue;
    auto dash = tok.find('-', 1);
    int a = 0, b = 0;
    if (dash == std::string::npos) {
      if (!parseIntStrict(tok, a)) return false;
      ranges.push_back({a, a});
    } else {
      if (!parseIntStrict(tok.substr(0, dash), a) || !parseIntStrict(tok.substr(dash + 1), b))
        return false;
      if (b < a) std::swap(a, b);
      ranges.push_back({a, b});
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

static bool isSupportedExt(const std::string &ext) {
  if (ext == ".dpx") return true;
#ifdef FB_CLI_WITH_OPENEXR
  if (ext == ".exr") return true;
#endif
  return false;
}

static bool extractFrameNumber(const std::string &filename, int &numOut,
                               std::string *prefixOut = nullptr,
                               std::string *suffixOut = nullptr,
                               int *padOut = nullptr) {
  auto dot = filename.rfind('.');
  std::string stem = (dot == std::string::npos) ? filename : filename.substr(0, dot);
  int i = static_cast<int>(stem.size()) - 1;
  while (i >= 0 && std::isdigit(static_cast<unsigned char>(stem[i]))) --i;
  int start = i + 1;
  if (start >= static_cast<int>(stem.size())) return false;
  std::string digits = stem.substr(static_cast<size_t>(start));
  if (digits.size() > 9) return false;
  try {
    numOut = std::stoi(digits);
    if (prefixOut) *prefixOut = stem.substr(0, static_cast<size_t>(start));
    if (suffixOut) *suffixOut = (dot == std::string::npos) ? "" : filename.substr(dot);
    if (padOut) *padOut = static_cast<int>(digits.size());
    return true;
  } catch (...) {
    return false;
  }
}

static bool collectFrames(const std::string &inputPath, std::vector<FrameEntry> &frames,
                          std::string &inputDirOut, std::string &err) {
  frames.clear();
  // Pattern support: NAME.####.dpx or NAME.%07d.dpx
  std::string baseName = fbfs::filename(inputPath);
  const size_t pctPos = baseName.find('%');
  const size_t hashPos = baseName.find('#');
  if (!fbfs::exists(inputPath) && (pctPos != std::string::npos || hashPos != std::string::npos)) {
    std::string dir = fbfs::parentPath(inputPath);
    if (dir.empty()) dir = ".";
    if (!fbfs::isDirectory(dir)) {
      err = "Input directory does not exist: " + dir;
      return false;
    }
    std::string patPrefix, patSuffix;
    int patPad = 1;
    if (pctPos != std::string::npos) {
      size_t end = pctPos + 1;
      if (end < baseName.size() && baseName[end] == '0') ++end;
      int pad = 0;
      while (end < baseName.size() && std::isdigit(static_cast<unsigned char>(baseName[end]))) {
        pad = pad * 10 + (baseName[end++] - '0');
      }
      if (end >= baseName.size() || baseName[end] != 'd') {
        err = "Invalid frame pattern (expected NAME.%0Nd.ext or NAME.####.ext): " + inputPath;
        return false;
      }
      patPrefix = baseName.substr(0, pctPos);
      patSuffix = baseName.substr(end + 1);
      patPad = std::max(1, pad);
    } else {
      size_t end = hashPos;
      while (end < baseName.size() && baseName[end] == '#') ++end;
      patPrefix = baseName.substr(0, hashPos);
      patSuffix = baseName.substr(end);
      patPad = static_cast<int>(end - hashPos);
    }
    if (!isSupportedExt(fbio::lowerExt(patSuffix))) {
      err = "Unsupported pattern extension: " + patSuffix;
      return false;
    }
    std::vector<std::string> names;
    if (!fbfs::listRegularFiles(dir, names, err)) return false;
    for (const auto &name : names) {
      int num = 0, pad = 0;
      std::string pre, suf;
      if (!extractFrameNumber(name, num, &pre, &suf, &pad)) continue;
      if (pre == patPrefix && lowerStr(suf) == lowerStr(patSuffix) &&
          (pad == patPad || (patPad == 1 && pad >= 1))) {
        frames.push_back({num, fbfs::joinPath(dir, name), name});
      }
    }
    std::sort(frames.begin(), frames.end(),
              [](const FrameEntry &a, const FrameEntry &b) { return a.number < b.number; });
    inputDirOut = dir;
    if (frames.empty()) {
      err = "No frames matched pattern: " + inputPath;
      return false;
    }
    return true;
  }

  if (!fbfs::exists(inputPath)) {
    err = "Input path does not exist: " + inputPath;
    return false;
  }
  if (fbfs::isRegularFile(inputPath)) {
    int n = 0;
    extractFrameNumber(baseName, n);
    frames.push_back({n, inputPath, baseName});
    std::string p = fbfs::parentPath(inputPath);
    inputDirOut = p.empty() ? "." : p;
    return true;
  }
  if (!fbfs::isDirectory(inputPath)) {
    err = "Input path is neither a file nor a directory: " + inputPath;
    return false;
  }
  std::vector<std::string> names;
  if (!fbfs::listRegularFiles(inputPath, names, err)) return false;
  for (const auto &name : names) {
    if (name.empty() || name[0] == '.') continue;
    if (!isSupportedExt(fbio::lowerExt(name))) continue;
    int num = 0;
    if (!extractFrameNumber(name, num)) continue;
    frames.push_back({num, fbfs::joinPath(inputPath, name), name});
  }
  std::sort(frames.begin(), frames.end(),
            [](const FrameEntry &a, const FrameEntry &b) { return a.number < b.number; });
  inputDirOut = inputPath;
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
    if (!parseIntStrict(tok, vals[idx++])) return false;
  }
  if (idx != 4 || vals[2] <= 0 || vals[3] <= 0) return false;
  r.enabled = true;
  r.x = vals[0];
  r.y = vals[1];
  r.w = vals[2];
  r.h = vals[3];
  return true;
}

static bool parsePickNeutral(const std::string &spec, NeutralPick &p) {
  auto comma = spec.find(',');
  if (comma == std::string::npos) return false;
  float x = 0.0f, y = 0.0f;
  if (!parseFloatStrict(spec.substr(0, comma), x) ||
      !parseFloatStrict(spec.substr(comma + 1), y))
    return false;
  if (x < 0.0f || y < 0.0f) return false;
  p.enabled = true;
  p.x = x;
  p.y = y;
  return true;
}

static inline float signedPow(float v, float p) {
  if (!std::isfinite(v) || !std::isfinite(p) || std::abs(p - 1.0f) <= 1e-7f) return v;
  float mag = std::pow(std::abs(v), p);
  if (!std::isfinite(mag)) return v;
  return v < 0.0f ? -mag : mag;
}

static fbcli::CliLumaPrepParams toGpuLumaParams(const LumaPrepCurve &lp) {
  fbcli::CliLumaPrepParams g{};
  g.active = (lp.active && std::abs(lp.powerGamma - 1.0f) > 1e-4f) ? 1 : 0;
  g.powerGamma = lp.powerGamma;
  g.hasExposure = (std::abs(lp.exposureStops) > 1e-5f) ? 1 : 0;
  g.exposureMult = g.hasExposure ? std::pow(2.0f, lp.exposureStops) : 1.0f;
  g.hasLiftGain = (std::abs(lp.manualLift) > 1e-5f || std::abs(lp.manualGain - 1.0f) > 1e-5f) ? 1 : 0;
  g.manualLift = lp.manualLift;
  g.manualGain = lp.manualGain;
  g.hasManualGamma = (std::abs(lp.manualGamma - 1.0f) > 1e-5f) ? 1 : 0;
  g.manualInvGamma = g.hasManualGamma ? (1.0f / std::max(0.2f, lp.manualGamma)) : 1.0f;
  return g;
}

static inline void applyLumaAndManual(const LumaPrepCurve &lp, float &r, float &g, float &b) {
  if (lp.active && std::abs(lp.powerGamma - 1.0f) > 1e-4f) {
    const float y = std::max(0.0f, 0.2126f * r + 0.7152f * g + 0.0722f * b);
    if (y > 1e-6f && y < 1.0f) {
      const float yNew = std::pow(y, lp.powerGamma);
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

// Everything one pixel goes through, in the plug-in's stage order, then the
// command line's own luma conditioning. Null members are skipped.
struct PixelCtx {
  const UnfadeSettings *settings = nullptr;
  const ReferenceMatch *refMatch = nullptr;
  bool exactSourceLuma = false;
  const LumaPrepCurve *lumaPrep = nullptr;
  const fbcli::CliKernelParams *kernel = nullptr;
  fbcli::StageFlags flags;
};

static inline bool matchDoesAnything(const ReferenceMatch &m) {
  return m.coverage || (m.mix > 0.0f && (m.count > 0 || m.palette > 0.0f));
}

static inline void applyFullPixelCpu(const PixelCtx &c, float &r, float &g, float &b,
                                     int localX = 0, int fullWidth = 1) {
  const float origR = r, origG = g, origB = b;
  const float origY = 0.2126f * origR + 0.7152f * origG + 0.0722f * origB;

  if (c.settings) applyBalance(*c.settings, r, g, b);
  const float keyR = r, keyG = g, keyB = b;

  if (c.kernel && c.flags.any()) fbcli::applyOfxStagesCpu(*c.kernel, c.flags, r, g, b);

  if (c.exactSourceLuma && c.settings) {
    const float curY = 0.2126f * r + 0.7152f * g + 0.0722f * b;
    const float dY = origY - curY;
    if (std::isfinite(dY)) { r += dY; g += dY; b += dY; }
  }
  if (c.refMatch && matchDoesAnything(*c.refMatch)) {
    MatchPixel m = applyReferenceMatch(c.refMatch, origR, origB, origY, keyR, keyG, keyB, r, g, b);
    r = m.r; g = m.g; b = m.b;
  }
  if (c.kernel && c.flags.view)
    fbcli::stage::inspection(*c.kernel, r, g, b, origR, origG, origB, localX, fullWidth);
  if (c.kernel && c.flags.logPreview) {
    r = fbcli::stage::logPreview(r);
    g = fbcli::stage::logPreview(g);
    b = fbcli::stage::logPreview(b);
  }
  if (c.lumaPrep) applyLumaAndManual(*c.lumaPrep, r, g, b);
}

static LumaStats measureSamples(const std::vector<Sample> &samples, const PixelCtx &ctx) {
  LumaStats st;
  if (samples.empty()) return st;
  std::vector<float> ys;
  ys.reserve(samples.size());
  double sR = 0.0, sG = 0.0, sB = 0.0;
  size_t clipHi = 0, crushLo = 0;
  for (const auto &sp : samples) {
    float r = sp.r, g = sp.g, b = sp.b;
    applyFullPixelCpu(ctx, r, g, b);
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

static bool writeCubeLUT(const std::string &path, const PixelCtx &ctx, std::string &err) {
  std::string parent = fbfs::parentPath(path);
  if (!parent.empty() && !fbfs::createDirectories(parent)) {
    err = "Cannot create directory for .cube file: " + parent;
    return false;
  }
  constexpr int N = 33;
  std::ostringstream out;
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
        applyFullPixelCpu(ctx, r, g, b);
        r = std::max(0.0f, std::min(1.0f, r));
        g = std::max(0.0f, std::min(1.0f, g));
        b = std::max(0.0f, std::min(1.0f, b));
        out << r << " " << g << " " << b << "\n";
      }
    }
  }
  const std::string payload = out.str();
  return fbio::writeFileAtomic(path, payload.data(), payload.size(), nullptr, 0, nullptr, 0, err);
}

static std::string strArrayJson(const std::vector<std::string> &v) {
  std::ostringstream o;
  o << "[";
  for (size_t i = 0; i < v.size(); ++i) {
    if (i) o << ", ";
    o << "\"" << jsonEscape(v[i]) << "\"";
  }
  o << "]";
  return o.str();
}


// Instructions for an agent driving this tool: printed by `faded-balancer guide`
// and carried in the `controls` JSON, so they always match the binary.
static const char *const kAgentGuide[] = {
    "# Faded Balancer for agents",
    "",
    "Purpose: signal preparation. Bring a faded or unbalanced film scan to a neutral, healthy",
    "signal before stabilising, deflicker, cleaning or a model. One solve per shot: the transform",
    "is constant over the shot and adds no flicker. The source folder is never written to.",
    "",
    "Work as the plug-in is worked: automatic first, then correct what is wrong.",
    "",
    "1. Solve on the picture, not the scan. Give --region x,y,w,h (the picture without",
    "   perforations, frame lines or soundtrack). A solve over the whole scan is pulled by the",
    "   borders and leaves a cast.",
    "2. Measure with defaults: faded-balancer analyze --input DIR --region X,Y,W,H --summary s.json",
    "   Read balance.status, balance.fade_detected, balance.already_balanced and signal_after:",
    "   mean_rgb with equal channels is neutral; clipped_high_pct and crushed_low_pct should not",
    "   rise. analyze writes no pictures and takes about a second.",
    "3. Render with the same options: render --output NEW_DIR. Look at the frames.",
    "4. Correct one thing at a time and render into a new folder:",
    "   - a cast over the whole picture: --pick-neutral x,y on something that should be grey;",
    "     a second grey at another brightness with --pick-neutral-2; or --neutral-rgb r,g,b.",
    "   - a cast only in part of the range: --tone-shadows, --tone-mids, --tone-highlights,",
    "     --tone-white, --tone-black as warm,magenta in density x 100 (start with 2 to 5;",
    "     positive is warmer / more magenta, negative cooler / greener). Added to the solve.",
    "   - balance too strong or too weak: --strength, --dye-recovery, --neutrality.",
    "   - noisy shadows turning to colour: raise --shadow-guard.",
    "   - colours stretched too far: lower --chroma-limit.",
    "   - tinted black or white: --neutral-black / --neutral-white r,g,b measured on the result.",
    "   - brightness must stay as scanned: --exact-source-luma on.",
    "   - skin or a known material wrong after balance: --match-colour x,y:skin_light (or another",
    "     target from controls.match_colour.targets, or r,g,b). --protect-colour x,y holds a colour.",
    "   - a graded reference of the same picture exists: --reference-still FILE.",
    "   - one colour record lost its range: --recovery-target auto with --recovery-dark-pick and",
    "     --recovery-bright-pick; destroyed outright: --replace-red green (and so on).",
    "   - flat and washed out after balance: --fade-correction 0.2 to 0.5.",
    "   - global, per-channel and mixer stages are for what the automatic balance cannot solve.",
    "     Use them last. --preset gives a manual starting point that options then override.",
    "5. Check before trusting it: --view split (before | after), --view recoverability,",
    "   --view chroma_diff, --view evidence, --view match_coverage, --log-preview on.",
    "   Views are for looking, never for delivery; render them to their own folder.",
    "6. Keep shots of one reel consistent: --save-balance FILE on a good shot, --load-balance FILE",
    "   on the others (same text as the plug-in's Copy Shot Balance, and as balance.balance_text",
    "   in the summary). Trims and the later stages still apply on top. --save-match and",
    "   --load-match do the same for a reference-still match.",
    "",
    "Workflow modes: restore (default) is the full balance. ml_prebalance is conservative with",
    "capped gain, for feeding a model, and does not aim at a neutral picture. manual switches",
    "the automatic balance off and leaves only the manual stages.",
    "",
    "Every control: faded-balancer controls (JSON with type, range, default, the plug-in",
    "parameter it mirrors and its stage). A value outside its range is refused, never clamped.",
    "The summary echoes every setting used, the solved values and the stages that acted.",
    "",
    "Exit status: 0 ok, 1 render or file failure, 2 invalid arguments, 3 requested backend",
    "unavailable.",
};

static const char *const kStageOrder[] = {
    "auto_balance: optical-density balance, then neutral black & white",
    "two_point_recovery",
    "global",
    "fade_correction",
    "per_channel (with optional preserve_luminance)",
    "channel_mixer",
    "darken_lighten",
    "replace_channel",
    "remove_channel",
    "exact_source_luma",
    "reference_match: colour matches and reference still",
    "diagnostics: view, log_preview",
    "luma_prep, then exposure / lift / gamma / gain (command line only; skipped for a diagnostic view)",
};

static std::string matchTargetKey(const char *name) {
  // "Skin: light (ColorChecker)" -> skin_light, "Other: blue sky (...)" -> blue_sky
  std::string n = name;
  const auto paren = n.find(" (");
  if (paren != std::string::npos) n = n.substr(0, paren);
  if (n.rfind("Other: ", 0) == 0) n = n.substr(7);
  std::string out;
  for (char ch : n) {
    if (std::isalnum(static_cast<unsigned char>(ch))) out += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    else if (!out.empty() && out.back() != '_') out += '_';
  }
  while (!out.empty() && out.back() == '_') out.pop_back();
  return out;
}

static std::vector<std::string> matchTargetKeys() {
  std::vector<std::string> v;
  for (const auto &m : fbmatch::memoryColours()) v.push_back(matchTargetKey(m.name));
  return v;
}

static void printControlsJson() {
  const auto supported = fbcli::supportedBackendsForPlatform();
  const auto available = fbcli::probeAvailableBackends();
  std::vector<std::string> backendChoices = {"auto"};
  for (const auto &b : supported) backendChoices.push_back(b);

  std::cout << "{\n"
            << "  \"tool\": \"" << kToolName << "\",\n"
            << "  \"version\": \"" << kCliVersion << "\",\n"
            << "  \"commands\": [\"version\", \"controls\", \"guide\", \"analyze\", \"render\"],\n"
            << "  \"backends\": {\n"
            << "    \"supported\": " << strArrayJson(supported) << ",\n"
            << "    \"available\": " << strArrayJson(available) << "\n"
            << "  },\n"
            << "  \"controls\": {\n"
            << "    \"backend\": {\"type\": \"choice\", \"choices\": " << strArrayJson(backendChoices) << ", \"default\": \"auto\", \"description\": \"Execution backend. auto picks Metal/CUDA/OpenCL GPU when available with automatic CPU fallback.\"},\n"
            << "    \"output_format\": {\"type\": \"choice\", \"choices\": [\"same\", \"dpx\", \"exr\"], \"default\": \"same\", \"description\": \"Output image format. same preserves input format; exr keeps unbounded float values without clipping.\"},\n"
            << "    \"dpx_bit_depth\": {\"type\": \"choice\", \"choices\": [\"same\", \"8\", \"10\", \"12\", \"16\"], \"default\": \"same\", \"description\": \"Optional DPX output bit depth override.\"},\n"
            << "    \"exr_pixel_type\": {\"type\": \"choice\", \"choices\": [\"same\", \"half\", \"float\"], \"default\": \"same\", \"description\": \"OpenEXR channel type (default preserves input; float from DPX).\"},\n"
            << "    \"exr_compression\": {\"type\": \"choice\", \"choices\": [\"same\", \"none\", \"zips\", \"zip\", \"piz\"], \"default\": \"same\", \"description\": \"OpenEXR compression mode.\"},\n"
            << "    \"balance_mode\": {\"type\": \"choice\", \"choices\": [\"auto\", \"off\"], \"default\": \"auto\", \"description\": \"Optical-density dye-fade auto balance (fails closed on balanced prints).\"},\n"
            << "    \"workflow_mode\": {\"type\": \"choice\", \"choices\": [\"restore\", \"ml_prebalance\", \"manual\"], \"default\": \"restore\", \"description\": \"restore = full optical density balance; ml_prebalance = conservative signal prep with lower gain cap; manual = bypass auto balance.\"},\n"
            << "    \"archetype\": {\"type\": \"choice\", \"choices\": [\"auto\", \"eastman_pink\", \"magenta_cyan\", \"two_strip\"], \"default\": \"auto\", \"description\": \"Optional fade archetype override when forcing a known stock.\"},\n"
            << "    \"strength\": {\"type\": \"float\", \"min\": 0.0, \"max\": 1.0, \"default\": 1.0, \"description\": \"Overall balance blend strength.\"},\n"
            << "    \"neutrality\": {\"type\": \"float\", \"min\": 0.0, \"max\": 1.0, \"default\": 1.0, \"description\": \"Cast neutrality at solved luminance.\"},\n"
            << "    \"shadow_guard\": {\"type\": \"float\", \"min\": 0.0, \"max\": 1.0, \"default\": 0.5, \"description\": \"Shadow noise and neutral-black guard.\"},\n"
            << "    \"chroma_limit\": {\"type\": \"float\", \"min\": 0.0, \"max\": 8.0, \"default\": 3.0, \"description\": \"Maximum colour stretch limit (0 = off).\"},\n"
            << "    \"neutral_endpoints\": {\"type\": \"bool\", \"default\": true, \"description\": \"Apply Neutral Black & White endpoint lock after density balance.\"},\n"
            << "    \"exact_source_luma\": {\"type\": \"bool\", \"default\": false, \"description\": \"Lock post-balance luminance strictly to source Rec.709 Y.\"},\n"
            << "    \"pick_neutral\": {\"type\": \"point\", \"default\": null, \"description\": \"Optional x,y (0..1 normalized or pixels) of a known neutral grey to anchor Auto Balance.\"},\n"
            << "    \"reference_still\": {\"type\": \"path\", \"default\": null, \"description\": \"Optional PNG/JPEG/DPX/EXR reference still for OFX Match Whole Frame colour calibration.\"},\n"
            << "    \"reference_strength\": {\"type\": \"float\", \"min\": 0.0, \"max\": 1.0, \"default\": 1.0, \"description\": \"Whole-frame reference match strength.\"},\n"
            << "    \"reference_encoding\": {\"type\": \"choice\", \"choices\": [\"display\", \"linear\"], \"default\": \"display\", \"description\": \"Reference still encoding (linear linearizes sRGB PNG/JPEG stills).\"},\n"
            << "    \"luma_prep\": {\"type\": \"choice\", \"choices\": [\"auto\", \"off\"], \"default\": \"auto\", \"description\": \"Highlight- and shadow-safe midtone lift when scan median luma is too dark (<0.22) for downstream restoration filters.\"},\n"
            << "    \"target_midtone\": {\"type\": \"float\", \"min\": 0.20, \"max\": 0.55, \"default\": 0.34, \"description\": \"Target working median luminance when luma_prep activates.\"},\n"
            << "    \"max_highlight\": {\"type\": \"float\", \"min\": 0.80, \"max\": 0.96, \"default\": 0.92, \"description\": \"Maximum q99 highlight ceiling when luma_prep lifts dark scans.\"},\n"
            << "    \"exposure\": {\"type\": \"float\", \"min\": -3.0, \"max\": 3.0, \"default\": 0.0, \"description\": \"Manual exposure offset in stops.\"},\n"
            << "    \"lift\": {\"type\": \"float\", \"min\": -0.5, \"max\": 0.5, \"default\": 0.0, \"description\": \"Manual shadow lift.\"},\n"
            << "    \"gamma\": {\"type\": \"float\", \"min\": 0.4, \"max\": 2.5, \"default\": 1.0, \"description\": \"Manual midtone gamma.\"},\n"
            << "    \"gain\": {\"type\": \"float\", \"min\": 0.2, \"max\": 4.0, \"default\": 1.0, \"description\": \"Manual highlight gain.\"}";
  {
    fbcli::ExtOptions defaults;
    for (const auto &c : fbcli::buildRegistry(defaults)) {
      std::cout << ",\n    \"" << c.key << "\": {\"type\": \"";
      if (c.kind == fbcli::kCtlBool) std::cout << "bool\"";
      else if (c.kind == fbcli::kCtlChoice) std::cout << "choice\", \"choices\": " << strArrayJson(c.choices);
      else std::cout << (c.n == 1 ? "float" : (c.n == 2 ? "pair" : "rgb")) << "\", \"min\": "
                     << fbcli::fmtNum(c.lo) << ", \"max\": " << fbcli::fmtNum(c.hi);
      std::cout << ", \"default\": " << fbcli::ctlValueJson(c)
                << ", \"ofx_id\": \"" << c.ofxId << "\", \"stage\": \"" << c.stage
                << "\", \"description\": \"" << jsonEscape(c.desc) << "\"}";
    }
  }
  std::cout << ",\n"
            << "    \"pick_neutral_2\": {\"type\": \"point\", \"default\": null, \"ofx_id\": \"neutralPick2\", \"stage\": \"auto_balance\", \"description\": \"Second neutral grey x,y at another brightness (0..1 normalized or pixels).\"},\n"
            << "    \"recovery_dark_pick\": {\"type\": \"point\", \"default\": null, \"ofx_id\": \"rangeRecoveryDark\", \"stage\": \"two_point_recovery\", \"description\": \"Dark neutral x,y sampled on the middle frame after balance, the values this stage receives.\"},\n"
            << "    \"recovery_bright_pick\": {\"type\": \"point\", \"default\": null, \"ofx_id\": \"rangeRecoveryBright\", \"stage\": \"two_point_recovery\", \"description\": \"Bright neutral x,y sampled on the middle frame after balance.\"},\n"
            << "    \"match_colour\": {\"type\": \"list\", \"max_items\": 4, \"default\": [], \"ofx_id\": \"matchPatch1..4\", \"stage\": \"reference_match\", \"format\": \"SOURCE:TARGET[:strength[:range[:tone]]]\", \"targets\": " << strArrayJson(matchTargetKeys()) << ", \"description\": \"Match One Colour, repeatable (at most 4 with protect_colour). SOURCE is x,y on the middle frame (0..1 or pixels) or the balanced colour r,g,b. TARGET is a named target or r,g,b. strength 0..1 (1), range 0.02..0.5 (0.12, or the target's own), tone 0.1..3 (0.7). Only chroma moves; luminance is kept.\"},\n"
            << "    \"protect_colour\": {\"type\": \"list\", \"max_items\": 4, \"default\": [], \"ofx_id\": \"matchPatch1..4\", \"stage\": \"reference_match\", \"format\": \"SOURCE[:range[:tone]]\", \"description\": \"Hold a colour so the matches and the reference still do not move it.\"},\n"
            << "    \"save_balance\": {\"type\": \"path\", \"default\": null, \"ofx_id\": \"copyShotBalance\", \"stage\": \"auto_balance\", \"description\": \"Write the balance in effect as FB-B1 text (the plug-in's Copy Shot Balance).\"},\n"
            << "    \"load_balance\": {\"type\": \"path\", \"default\": null, \"ofx_id\": \"shotBalance\", \"stage\": \"auto_balance\", \"description\": \"Use a saved balance (file, or the FB-B1 text itself) instead of solving. Trims and overrides still apply.\"},\n"
            << "    \"save_match\": {\"type\": \"path\", \"default\": null, \"ofx_id\": \"copyShotMatch\", \"stage\": \"reference_match\", \"description\": \"Write the reference-still fit as FB-M1 text (the plug-in's Copy Shot Match).\"},\n"
            << "    \"load_match\": {\"type\": \"path\", \"default\": null, \"ofx_id\": \"shotMatch\", \"stage\": \"reference_match\", \"description\": \"Use a saved reference-still fit (file, or the FB-M1 text itself) instead of a still.\"}\n"
            << "  },\n"
            << "  \"stage_order\": [";
  for (size_t k = 0; k < sizeof(kStageOrder) / sizeof(kStageOrder[0]); ++k)
    std::cout << (k ? ", " : "") << "\"" << jsonEscape(kStageOrder[k]) << "\"";
  std::cout << "],\n  \"guide\": [";
  for (size_t k = 0; k < sizeof(kAgentGuide) / sizeof(kAgentGuide[0]); ++k)
    std::cout << (k ? ", " : "") << "\"" << jsonEscape(kAgentGuide[k]) << "\"";
  std::cout << "]\n}\n";
}

static void printGuide() {
  for (const char *line : kAgentGuide) std::cout << line << "\n";
  std::cout << "\nStage order:\n";
  int n = 1;
  for (const char *line : kStageOrder) std::cout << "  " << n++ << ". " << line << "\n";
}

static void printHelp() {
  std::cout << "Faded Balancer Pro CLI " << kCliVersion << "\n"
            << "Usage:\n"
            << "  faded-balancer version\n"
            << "  faded-balancer controls\n"
            << "  faded-balancer guide                   How an agent should work with this tool\n"
            << "  faded-balancer analyze --input <dir|file|pattern> [options]\n"
            << "  faded-balancer render  --input <dir|file|pattern> --output <dir|file> [options]\n\n"
            << "Options:\n"
            << "  --backend auto|opencl|cuda|metal|cpu   GPU/CPU execution backend (default: auto)\n"
            << "  --frames <A-B[,C-D]>                   Target frames to render/analyze\n"
            << "  --shot-range <A-B>                     Shot range used for shot-constant solving\n"
            << "  --region <x,y,w,h>                     Active picture area in pixels (skip overscan)\n"
            << "  --output-format same|dpx|exr           Output image format (default: same)\n"
            << "  --dpx-bit-depth 8|10|12|16             Override DPX output bit depth\n"
            << "  --exr-pixel-type same|half|float       EXR channel pixel type (default: same)\n"
            << "  --exr-compression same|none|zips|zip|piz  EXR compression (default: same)\n"
            << "  --balance-mode auto|off                Optical-density auto balance (default: auto)\n"
            << "  --workflow-mode restore|ml_prebalance|manual  (default: restore)\n"
            << "  --archetype auto|eastman_pink|magenta_cyan|two_strip  (default: auto)\n"
            << "  --strength <0..1>                      Balance strength (default: 1.0)\n"
            << "  --neutrality <0..1>                    Neutrality strength (default: 1.0)\n"
            << "  --shadow-guard <0..1>                  Shadow noise guard (default: 0.5)\n"
            << "  --chroma-limit <0..8>                  Chroma stretch limit (default: 3.0)\n"
            << "  --neutral-endpoints on|off             Neutral Black & White lock (default: on)\n"
            << "  --exact-source-luma on|off             Lock post-balance Rec.709 Y (default: off)\n"
            << "  --pick-neutral <x,y>                   Sample neutral grey anchor (0..1 or pixels)\n"
            << "  --reference-still <path>               PNG/JPEG/DPX/EXR reference still for Match Whole Frame\n"
            << "  --reference-strength <0..1>            Reference match strength (default: 1.0)\n"
            << "  --reference-encoding display|linear    Reference still encoding (default: display)\n"
            << "  --luma-prep auto|off                   Highlight/shadow-safe dark-scan lift (default: auto)\n"
            << "  --target-midtone <0.20..0.55>          Working midtone target (default: 0.34)\n"
            << "  --max-highlight <0.80..0.96>           Highlight ceiling for luma-prep (default: 0.92)\n"
            << "  --exposure <-3..3>                     Manual exposure in stops (default: 0)\n"
            << "  --lift <-0.5..0.5>                     Manual lift (default: 0)\n"
            << "  --gamma <0.4..2.5>                     Manual gamma (default: 1)\n"
            << "  --gain <0.2..4.0>                      Manual gain (default: 1)\n"
            << "  --sample-frames <N>                    Representative frames to sample (default: 9)\n"
            << "  --export-cube <path.cube>              Export 33x33x33 3D LUT\n"
            << "  --summary <path.json>                  Write JSON summary report\n"
            << "  --threads <N>                          Worker thread count (default: auto)\n"
            << "  --dry-run                              Solve & validate without writing frames\n"
            << "  --quiet, -q                            Suppress progress output\n\n"
            << "Plug-in stages (same units, ranges and order as the OFX plug-in; see `controls`):\n"
            << "  --pick-neutral-2 <x,y>                 Second neutral grey at another brightness\n"
            << "  --recovery-dark-pick <x,y>             Dark neutral for two-point recovery\n"
            << "  --recovery-bright-pick <x,y>           Bright neutral for two-point recovery\n"
            << "  --match-colour <src:target[:strength[:range[:tone]]]>  Match One Colour (repeatable)\n"
            << "  --protect-colour <src[:range[:tone]]>  Hold a colour (repeatable)\n"
            << "  --save-balance <file>, --load-balance <file|text>   Reuse a balance across shots\n"
            << "  --save-match <file>, --load-match <file|text>       Reuse a reference-still fit\n";
  {
    fbcli::ExtOptions defaults;
    for (const auto &c : fbcli::buildRegistry(defaults)) {
      std::string left = "  " + c.flag() + " " + fbcli::ctlUsage(c);
      if (left.size() < 41) left.resize(41, ' ');
      else left += "  ";
      const auto stop = c.desc.find(". ");
      std::cout << left << (stop == std::string::npos ? c.desc : c.desc.substr(0, stop + 1)) << "\n";
    }
  }
  std::cout << "\nExit status: 0 ok, 1 render/IO failure, 2 invalid arguments, 3 requested backend unavailable.\n";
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
  if (cmd == "controls" || cmd == "guide") {
    opt.command = cmd;
    return true;
  }
  if (cmd != "analyze" && cmd != "render") {
    err = "Unknown command: " + cmd + " (expected version, controls, guide, analyze, or render)";
    return false;
  }
  opt.command = cmd;
  const std::vector<fbcli::Ctl> registry = fbcli::buildRegistry(opt.ext);

  auto needVal = [&](int &i, const std::string &flag, const std::string &inlineVal) -> std::string {
    if (!inlineVal.empty()) return inlineVal;
    if (i + 1 >= argc) {
      err = "Missing value for " + flag;
      return "";
    }
    return argv[++i];
  };

  for (int i = 2; i < argc; ++i) {
    std::string a = argv[i];
    std::string inlineVal;
    if (a.rfind("--", 0) == 0) {
      auto eq = a.find('=');
      if (eq != std::string::npos) {
        inlineVal = a.substr(eq + 1);
        a = a.substr(0, eq);
      }
    }
    auto parseF = [&](float &dst) -> bool {
      std::string v = needVal(i, a, inlineVal);
      if (!err.empty()) return false;
      if (!parseFloatStrict(v, dst)) { err = "Invalid float for " + a + ": " + v; return false; }
      return true;
    };
    auto parseI = [&](int &dst) -> bool {
      std::string v = needVal(i, a, inlineVal);
      if (!err.empty()) return false;
      if (!parseIntStrict(v, dst)) { err = "Invalid integer for " + a + ": " + v; return false; }
      return true;
    };

    if (a == "--input" || a == "-i") { opt.input = needVal(i, a, inlineVal); if (!err.empty()) return false; }
    else if (a == "--output" || a == "-o") { opt.output = needVal(i, a, inlineVal); if (!err.empty()) return false; }
    else if (a == "--frames" || a == "-f") { opt.framesSpec = needVal(i, a, inlineVal); if (!err.empty()) return false; }
    else if (a == "--shot-range") { opt.shotRangeSpec = needVal(i, a, inlineVal); if (!err.empty()) return false; }
    else if (a == "--summary") { opt.summaryJson = needVal(i, a, inlineVal); if (!err.empty()) return false; }
    else if (a == "--export-cube") { opt.exportCube = needVal(i, a, inlineVal); if (!err.empty()) return false; }
    else if (a == "--backend") { opt.backend = lowerStr(needVal(i, a, inlineVal)); if (!err.empty()) return false; }
    else if (a == "--output-format") { opt.outputFormat = lowerStr(needVal(i, a, inlineVal)); if (!err.empty()) return false; }
    else if (a == "--dpx-bit-depth") { if (!parseI(opt.dpxBitDepth)) return false; }
    else if (a == "--exr-pixel-type") { opt.exrPixelType = lowerStr(needVal(i, a, inlineVal)); if (!err.empty()) return false; }
    else if (a == "--exr-compression") { opt.exrCompression = lowerStr(needVal(i, a, inlineVal)); if (!err.empty()) return false; }
    else if (a == "--region") {
      std::string v = needVal(i, a, inlineVal);
      if (!err.empty() || !parseRegion(v, opt.region)) { err = "Invalid --region (expected x,y,w,h): " + v; return false; }
    }
    else if (a == "--pick-neutral") {
      std::string v = needVal(i, a, inlineVal);
      if (!err.empty() || !parsePickNeutral(v, opt.pickNeutral)) { err = "Invalid --pick-neutral (expected x,y): " + v; return false; }
    }
    else if (a == "--pick-neutral-2" || a == "--recovery-dark-pick" || a == "--recovery-bright-pick") {
      std::string v = needVal(i, a, inlineVal);
      NeutralPick &dst = (a == "--pick-neutral-2") ? opt.pickNeutral2
                       : (a == "--recovery-dark-pick" ? opt.recoveryDarkPick : opt.recoveryBrightPick);
      if (!err.empty() || !parsePickNeutral(v, dst)) { err = "Invalid " + a + " (expected x,y): " + v; return false; }
    }
    else if (a == "--match-colour" || a == "--match-color") {
      opt.matchSpecs.push_back(needVal(i, a, inlineVal)); if (!err.empty()) return false;
    }
    else if (a == "--protect-colour" || a == "--protect-color") {
      opt.protectSpecs.push_back(needVal(i, a, inlineVal)); if (!err.empty()) return false;
    }
    else if (a == "--save-balance") { opt.saveBalance = needVal(i, a, inlineVal); if (!err.empty()) return false; }
    else if (a == "--load-balance") { opt.loadBalance = needVal(i, a, inlineVal); if (!err.empty()) return false; }
    else if (a == "--save-match") { opt.saveMatch = needVal(i, a, inlineVal); if (!err.empty()) return false; }
    else if (a == "--load-match") { opt.loadMatch = needVal(i, a, inlineVal); if (!err.empty()) return false; }
    else if (a == "--reference-still") { opt.referenceStill = needVal(i, a, inlineVal); if (!err.empty()) return false; }
    else if (a == "--reference-strength") { if (!parseF(opt.referenceStrength)) return false; }
    else if (a == "--reference-encoding") { opt.referenceEncoding = lowerStr(needVal(i, a, inlineVal)); if (!err.empty()) return false; }
    else if (a == "--balance-mode") { opt.balanceMode = lowerStr(needVal(i, a, inlineVal)); if (!err.empty()) return false; }
    else if (a == "--workflow-mode") { opt.workflowMode = lowerStr(needVal(i, a, inlineVal)); if (!err.empty()) return false; }
    else if (a == "--archetype") { opt.archetype = lowerStr(needVal(i, a, inlineVal)); if (!err.empty()) return false; }
    else if (a == "--strength") { if (!parseF(opt.strength)) return false; }
    else if (a == "--neutrality") { if (!parseF(opt.neutrality)) return false; }
    else if (a == "--shadow-guard") { if (!parseF(opt.shadowGuard)) return false; }
    else if (a == "--chroma-limit") { if (!parseF(opt.chromaLimit)) return false; }
    else if (a == "--neutral-endpoints") {
      std::string v = needVal(i, a, inlineVal);
      if (!err.empty() || !parseBoolFlag(v, opt.neutralEndpoints)) { err = "Invalid --neutral-endpoints: " + v; return false; }
    }
    else if (a == "--exact-source-luma") {
      std::string v = needVal(i, a, inlineVal);
      if (!err.empty() || !parseBoolFlag(v, opt.exactSourceLuma)) { err = "Invalid --exact-source-luma: " + v; return false; }
    }
    else if (a == "--luma-prep") { opt.lumaPrep = lowerStr(needVal(i, a, inlineVal)); if (!err.empty()) return false; }
    else if (a == "--target-midtone") { if (!parseF(opt.targetMidtone)) return false; }
    else if (a == "--max-highlight") { if (!parseF(opt.maxHighlight)) return false; }
    else if (a == "--exposure") { if (!parseF(opt.exposure)) return false; }
    else if (a == "--lift") { if (!parseF(opt.lift)) return false; }
    else if (a == "--gamma") { if (!parseF(opt.gamma)) return false; }
    else if (a == "--gain") { if (!parseF(opt.gain)) return false; }
    else if (a == "--sample-frames") { if (!parseI(opt.sampleFrames)) return false; opt.sampleFrames = std::max(1, opt.sampleFrames); }
    else if (a == "--threads") { if (!parseI(opt.threads)) return false; opt.threads = std::max(1, opt.threads); }
    else if (a == "--dry-run") { opt.dryRun = true; }
    else if (a == "--quiet" || a == "-q") { opt.quiet = true; }
    else if (a == "--help" || a == "-h") { printHelp(); std::exit(0); }
    else {
      const fbcli::Ctl *found = nullptr;
      for (const auto &c : registry) {
        if (a == c.flag()) { found = &c; break; }
      }
      if (!found) { err = "Unknown argument: " + a; return false; }
      std::string v = needVal(i, a, inlineVal);
      if (!err.empty()) return false;
      if (!fbcli::parseCtl(*found, v, err)) return false;
      opt.given.insert(found->key);
    }
  }
  // The plug-in's own names for the two archetypes the command line renamed.
  if (opt.archetype == "yellowed_vinegar") opt.archetype = "magenta_cyan";
  if (opt.archetype == "cyan_green_cast") opt.archetype = "two_strip";

  if (opt.input.empty()) { err = "--input is required"; return false; }
  if (opt.command == "render" && opt.output.empty()) { err = "--output is required for render"; return false; }
  if (opt.backend != "auto" && opt.backend != "opencl" && opt.backend != "cuda" &&
      opt.backend != "metal" && opt.backend != "cpu") {
    err = "Invalid --backend (expected auto, opencl, cuda, metal, or cpu): " + opt.backend;
    return false;
  }
  if (opt.outputFormat != "same" && opt.outputFormat != "dpx" && opt.outputFormat != "exr") {
    err = "Invalid --output-format (expected same, dpx, or exr): " + opt.outputFormat;
    return false;
  }
#ifndef FB_CLI_WITH_OPENEXR
  if (opt.outputFormat == "exr") {
    err = "OpenEXR output requested but binary was built without OpenEXR support";
    return false;
  }
#endif
  if (opt.dpxBitDepth != 0 && opt.dpxBitDepth != 8 && opt.dpxBitDepth != 10 &&
      opt.dpxBitDepth != 12 && opt.dpxBitDepth != 16) {
    err = "Invalid --dpx-bit-depth (expected 8, 10, 12, or 16)";
    return false;
  }
  if (opt.exrPixelType != "same" && opt.exrPixelType != "half" && opt.exrPixelType != "float") {
    err = "Invalid --exr-pixel-type (expected same, half, or float)";
    return false;
  }
  if (opt.exrCompression != "same" && opt.exrCompression != "none" &&
      opt.exrCompression != "zips" && opt.exrCompression != "zip" && opt.exrCompression != "piz") {
    err = "Invalid --exr-compression (expected same, none, zips, zip, or piz)";
    return false;
  }
  if (opt.balanceMode != "auto" && opt.balanceMode != "off") { err = "Invalid --balance-mode"; return false; }
  if (opt.workflowMode != "restore" && opt.workflowMode != "ml_prebalance" && opt.workflowMode != "manual") {
    err = "Invalid --workflow-mode";
    return false;
  }
  if (opt.archetype != "auto" && opt.archetype != "eastman_pink" && opt.archetype != "magenta_cyan" &&
      opt.archetype != "two_strip") {
    err = "Invalid --archetype (expected auto, eastman_pink, magenta_cyan or two_strip; the plug-in's yellowed_vinegar and cyan_green_cast are accepted)";
    return false;
  }
  if (opt.lumaPrep != "auto" && opt.lumaPrep != "off") { err = "Invalid --luma-prep"; return false; }
  if (opt.referenceEncoding != "display" && opt.referenceEncoding != "linear") {
    err = "Invalid --reference-encoding (expected display or linear)";
    return false;
  }

  // Contradictions are refused rather than silently ignored.
  auto gave = [&](const char *k) { return opt.given.count(k) > 0; };
  const bool balanceOn = (opt.balanceMode == "auto" && opt.workflowMode != "manual");
  const bool toneTrim = gave("tone_white") || gave("tone_highlights") || gave("tone_mids") ||
                        gave("tone_shadows") || gave("tone_black") || gave("tone_endpoints");
  const char *balanceOnly[] = {"neutral_rgb", "neutral_rgb_2", "neutral_black", "neutral_white",
                               "density_base", "density_gain", "density_gamma", "density_anchor",
                               "density_crosstalk", "dye_recovery"};
  if (!balanceOn) {
    for (const char *k : balanceOnly) {
      if (gave(k)) { err = std::string("--") + k + " needs the automatic balance (--balance-mode auto, --workflow-mode restore or ml_prebalance)"; return false; }
    }
    if (toneTrim || opt.pickNeutral.enabled || opt.pickNeutral2.enabled || !opt.loadBalance.empty()) {
      err = "Neutral picks, tone trims and --load-balance need the automatic balance (--balance-mode auto, --workflow-mode restore or ml_prebalance)";
      return false;
    }
  }
  if (toneTrim && !opt.ext.toneCurve) { err = "Tone trims need the tone curve: remove --tone-curve off"; return false; }
  if (opt.pickNeutral.enabled && gave("neutral_rgb")) { err = "Give --pick-neutral or --neutral-rgb, not both"; return false; }
  if (opt.pickNeutral2.enabled && gave("neutral_rgb_2")) { err = "Give --pick-neutral-2 or --neutral-rgb-2, not both"; return false; }
  if (opt.recoveryDarkPick.enabled && gave("recovery_dark")) { err = "Give --recovery-dark-pick or --recovery-dark, not both"; return false; }
  if (opt.recoveryBrightPick.enabled && gave("recovery_bright")) { err = "Give --recovery-bright-pick or --recovery-bright, not both"; return false; }
  if (opt.ext.rangeMode != 0 && !gave("recovery_dark") && !opt.recoveryDarkPick.enabled) {
    err = "--recovery-target needs a dark neutral: --recovery-dark-pick x,y or --recovery-dark r,g,b";
    return false;
  }
  if (opt.matchSpecs.size() + opt.protectSpecs.size() > 4) {
    err = "At most 4 --match-colour and --protect-colour together";
    return false;
  }
  if (!opt.loadMatch.empty() && !opt.referenceStill.empty()) { err = "Give --reference-still or --load-match, not both"; return false; }
  if (!opt.saveMatch.empty() && opt.referenceStill.empty()) { err = "--save-match needs --reference-still"; return false; }
  fbcli::applyPreset(opt.ext, opt.given);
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

// Bounded thread-safe queue for pipelined read -> GPU process -> write.
template <typename T>
class BoundedQueue {
 public:
  explicit BoundedQueue(size_t cap) : cap_(std::max<size_t>(1, cap)) {}

  bool push(T item) {
    std::unique_lock<std::mutex> lk(mu_);
    cvNotFull_.wait(lk, [&]() { return closed_ || q_.size() < cap_; });
    if (closed_) return false;
    q_.push_back(std::move(item));
    cvNotEmpty_.notify_one();
    return true;
  }

  bool pop(T &out) {
    std::unique_lock<std::mutex> lk(mu_);
    cvNotEmpty_.wait(lk, [&]() { return closed_ || !q_.empty(); });
    if (q_.empty()) return false;
    out = std::move(q_.front());
    q_.pop_front();
    cvNotFull_.notify_one();
    return true;
  }

  void close() {
    std::lock_guard<std::mutex> lk(mu_);
    closed_ = true;
    cvNotEmpty_.notify_all();
    cvNotFull_.notify_all();
  }

 private:
  size_t cap_;
  std::mutex mu_;
  std::condition_variable cvNotEmpty_;
  std::condition_variable cvNotFull_;
  std::deque<T> q_;
  bool closed_ = false;
};

static std::string outputPathForFrame(const FrameEntry &fe, const Options &opt, bool singleFileOut) {
  if (singleFileOut) return opt.output;
  std::string name = fe.filename;
  if (opt.outputFormat != "same") {
    std::string targetExt = (opt.outputFormat == "exr") ? ".exr" : ".dpx";
    std::string curExt = fbio::lowerExt(name);
    if (curExt != targetExt) {
      auto dot = name.rfind('.');
      name = (dot == std::string::npos ? name : name.substr(0, dot)) + targetExt;
    }
  }
  return fbfs::joinPath(opt.output, name);
}

static bool canUseDirectDpx10(const fbio::DpxRawFrame &raw, const Options &opt,
                              const std::string &outPath) {
  if (fbio::lowerExt(outPath) != ".dpx") return false;
  if (opt.dpxBitDepth != 0 && opt.dpxBitDepth != 10) return false;
  return raw.channels == 3 && raw.meta.bitDepth == 10 &&
         (raw.meta.packing == 1 || raw.meta.packing == 2) &&
         raw.meta.eolPadding == 0;
}

int main(int argc, char **argv) {
  Options opt;
  std::string err;
  if (!parseArgs(argc, argv, opt, err)) {
    if (!err.empty()) std::cerr << "Error: " << err << "\n";
    return kExitUsage;
  }
  if (opt.command == "version") {
    std::cout << kToolName << " " << kCliVersion << " (Faded Balancer Pro headless CLI)\n";
    return kExitOk;
  }
  if (opt.command == "controls") {
    printControlsJson();
    return kExitOk;
  }
  if (opt.command == "guide") {
    printGuide();
    return kExitOk;
  }

  auto tStart = std::chrono::steady_clock::now();

  std::vector<FrameEntry> allFrames;
  std::string inputDir;
  if (!collectFrames(opt.input, allFrames, inputDir, err)) {
    std::cerr << "Error: " << err << "\n";
    return kExitUsage;
  }

  std::vector<std::pair<int, int>> targetRanges, shotRanges;
  if (!parseFrameSpec(opt.framesSpec, targetRanges)) {
    std::cerr << "Error: Invalid --frames specification: " << opt.framesSpec << "\n";
    return kExitUsage;
  }
  if (!parseFrameSpec(opt.shotRangeSpec, shotRanges)) {
    std::cerr << "Error: Invalid --shot-range specification: " << opt.shotRangeSpec << "\n";
    return kExitUsage;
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
    return kExitUsage;
  }
  if (solvePool.empty()) solvePool = targetFrames;

  // Validate output directory safety (never write into the input folder or overwrite an input file).
  bool singleFileOut = (targetFrames.size() == 1 && isSupportedExt(fbio::lowerExt(opt.output)));
  if (opt.command == "render") {
    std::string outCheckDir = singleFileOut ? fbfs::parentPath(opt.output) : opt.output;
    if (outCheckDir.empty()) outCheckDir = ".";
    if (!singleFileOut && fbfs::isSameOrInside(outCheckDir, inputDir)) {
      std::cerr << "Error: Refusing to write output inside the input folder: " << opt.output << "\n";
      return kExitUsage;
    }
    if (singleFileOut && fbfs::canonicalPath(opt.output) == fbfs::canonicalPath(targetFrames[0].path)) {
      std::cerr << "Error: Refusing to overwrite input file in place: " << opt.output << "\n";
      return kExitUsage;
    }
  }

  // Fast-fail if user explicitly requested a backend not compiled for this platform.
  fbcli::BackendInfo backendInfo;
  backendInfo.requested = opt.backend;
  std::unique_ptr<fbcli::GpuProcessor> gpu;
  std::string gpuInitErr;
  std::thread gpuInitThread;
  const bool wantGpu = (opt.command == "render" && !opt.dryRun && opt.backend != "cpu");
  if (wantGpu) {
    if (opt.backend != "auto") {
      const auto supported = fbcli::supportedBackendsForPlatform();
      if (std::find(supported.begin(), supported.end(), opt.backend) == supported.end()) {
        std::cerr << "Error: Backend '" << opt.backend << "' is not supported on this platform/build.\n";
        return kExitNoEngine;
      }
    }
    // Overlap GPU context/kernel initialization with shot analysis so init latency is hidden.
    gpuInitThread = std::thread([&]() {
      gpu = fbcli::createGpuProcessor(opt.backend, backendInfo, gpuInitErr);
    });
  } else {
    backendInfo.selected = (opt.command == "render" && !opt.dryRun) ? "cpu"
                         : ((opt.backend == "auto") ? "auto" : opt.backend);
    backendInfo.device = (opt.command == "analyze" || opt.dryRun) ? "analysis-only" : "CPU";
  }

  const int hwThreads = static_cast<int>(std::max(1u, std::thread::hardware_concurrency()));
  const int nThreads = opt.threads > 0 ? opt.threads : hwThreads;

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

  // Parallel sparse sample gathering (for DPX: reads raw file and decodes ONLY sampled coords!)
  auto tAnalyze0 = std::chrono::steady_clock::now();
  const size_t perFrameBudget = std::max<size_t>(8000, 90000 / static_cast<size_t>(std::max(1, nSample)));
  std::vector<std::vector<Sample>> perFrameSamples(sampledList.size());
  std::vector<NoiseAccumulator> perFrameNoise(sampledList.size());
  std::vector<int> frameWidths(sampledList.size(), 0);
  std::vector<int> frameHeights(sampledList.size(), 0);
  std::atomic<size_t> nextSampleIdx{0};
  std::atomic<bool> sampleFailed{false};
  std::mutex sampleErrMu;
  std::string sampleErr;

  // Middle sampled frame may also be needed for --pick-neutral or --reference-still.
  const size_t midSampleIdx = sampledList.size() / 2;
  fbio::Image midImage;
  const bool needMidImage = opt.pickNeutral.enabled || opt.pickNeutral2.enabled ||
                            opt.recoveryDarkPick.enabled || opt.recoveryBrightPick.enabled ||
                            !opt.matchSpecs.empty() || !opt.protectSpecs.empty() ||
                            !opt.referenceStill.empty();

  auto sampleWorker = [&]() {
    while (!sampleFailed.load()) {
      size_t idx = nextSampleIdx.fetch_add(1);
      if (idx >= sampledList.size()) break;
      const FrameEntry &fe = sampledList[idx];
      std::string lerr;
      const bool isDpx = (fbio::lowerExt(fe.path) == ".dpx");
      if (isDpx && !(needMidImage && idx == midSampleIdx)) {
        fbio::DpxRawFrame raw;
        if (!fbio::readDPXRaw(fe.path, raw, lerr)) {
          std::lock_guard<std::mutex> lk(sampleErrMu);
          if (!sampleFailed.exchange(true)) sampleErr = lerr;
          break;
        }
        frameWidths[idx] = raw.width;
        frameHeights[idx] = raw.height;
        int x1 = 0, y1 = 0, x2 = raw.width, y2 = raw.height;
        if (opt.region.enabled) {
          x1 = std::max(0, std::min(raw.width - 1, opt.region.x));
          y1 = std::max(0, std::min(raw.height - 1, opt.region.y));
          x2 = std::max(x1 + 1, std::min(raw.width, opt.region.x + opt.region.w));
          y2 = std::max(y1 + 1, std::min(raw.height, opt.region.y + opt.region.h));
        }
        auto reader = [&](int x, int y, float px[4]) -> bool {
          return fbio::sampleDPXRawPixel(raw, x, y, px);
        };
        gatherFrameSamples(reader, x1, y1, x2, y2, raw.channels == 4, perFrameBudget,
                           perFrameSamples[idx], perFrameNoise[idx]);
      } else {
        fbio::Image img;
        if (!fbio::readImage(fe.path, img, lerr)) {
          std::lock_guard<std::mutex> lk(sampleErrMu);
          if (!sampleFailed.exchange(true)) sampleErr = lerr;
          break;
        }
        frameWidths[idx] = img.width;
        frameHeights[idx] = img.height;
        int x1 = 0, y1 = 0, x2 = img.width, y2 = img.height;
        if (opt.region.enabled) {
          x1 = std::max(0, std::min(img.width - 1, opt.region.x));
          y1 = std::max(0, std::min(img.height - 1, opt.region.y));
          x2 = std::max(x1 + 1, std::min(img.width, opt.region.x + opt.region.w));
          y2 = std::max(y1 + 1, std::min(img.height, opt.region.y + opt.region.h));
        }
        auto reader = [&](int x, int y, float px[4]) -> bool {
          if (x < 0 || y < 0 || x >= img.width || y >= img.height) return false;
          size_t off = (static_cast<size_t>(y) * static_cast<size_t>(img.width) + static_cast<size_t>(x)) * 4;
          px[0] = img.rgba[off + 0];
          px[1] = img.rgba[off + 1];
          px[2] = img.rgba[off + 2];
          px[3] = img.rgba[off + 3];
          return true;
        };
        gatherFrameSamples(reader, x1, y1, x2, y2, img.channels == 4, perFrameBudget,
                           perFrameSamples[idx], perFrameNoise[idx]);
        if (needMidImage && idx == midSampleIdx) {
          midImage = std::move(img);
        }
      }
    }
  };

  {
    int sampleThreads = std::min(nThreads, static_cast<int>(sampledList.size()));
    std::vector<std::thread> spool;
    for (int t = 0; t < sampleThreads; ++t) spool.emplace_back(sampleWorker);
    for (auto &th : spool) th.join();
  }
  if (sampleFailed.load()) {
    if (gpuInitThread.joinable()) gpuInitThread.join();
    std::cerr << "Error: " << sampleErr << "\n";
    return kExitFailed;
  }

  int imgWidth = frameWidths.empty() ? 0 : frameWidths[0];
  int imgHeight = frameHeights.empty() ? 0 : frameHeights[0];
  std::vector<Sample> samples;
  NoiseAccumulator noise;
  size_t totalSampleCount = 0;
  for (const auto &v : perFrameSamples) totalSampleCount += v.size();
  samples.reserve(totalSampleCount);
  for (size_t i = 0; i < sampledList.size(); ++i) {
    samples.insert(samples.end(), perFrameSamples[i].begin(), perFrameSamples[i].end());
    for (int c = 0; c < 3; ++c) noise.sum[c] += perFrameNoise[i].sum[c];
    noise.count += perFrameNoise[i].count;
  }

  LumaStats beforeStats = measureSamples(samples, PixelCtx{});

  int wfInt = (opt.workflowMode == "ml_prebalance") ? 1 : (opt.workflowMode == "manual" ? 2 : 0);
  int archInt = (opt.archetype == "eastman_pink") ? 1
              : (opt.archetype == "magenta_cyan" ? 2 : (opt.archetype == "two_strip" ? 3 : 0));

  auto bail = [&](int code) {
    if (gpuInitThread.joinable()) gpuInitThread.join();
    return code;
  };
  auto gave = [&](const char *k) { return opt.given.count(k) > 0; };
  auto readMid = [&](int x, int y, fbmatch::RGB &rgb) -> bool {
    if (x < 0 || y < 0 || x >= midImage.width || y >= midImage.height) return false;
    size_t off = (static_cast<size_t>(y) * static_cast<size_t>(midImage.width) + static_cast<size_t>(x)) * 4;
    if (!(midImage.rgba[off + 3] > 0.01f)) return false;
    rgb = {midImage.rgba[off + 0], midImage.rgba[off + 1], midImage.rgba[off + 2]};
    return std::isfinite(rgb[0]) && std::isfinite(rgb[1]) && std::isfinite(rgb[2]);
  };
  // Samples a small patch of the middle frame (mirrors OFX pickNeutralAtPosition).
  // Returns an exit status; kExitOk when `out` holds the source colour.
  auto samplePoint = [&](const NeutralPick &pick, const std::string &flag, bool needLit,
                         fbmatch::RGB &out) -> int {
    try {
      const bool normalized = (pick.x <= 1.0 && pick.y <= 1.0);
      const double nx = normalized ? pick.x : (pick.x / std::max(1, midImage.width));
      const double ny = normalized ? pick.y : (pick.y / std::max(1, midImage.height));
      if (nx < 0.0 || nx > 1.0 || ny < 0.0 || ny > 1.0) {
        std::cerr << "Error: " << flag << " coordinates fall outside image bounds\n";
        return kExitUsage;
      }
      out = fbmatch::samplePatch(midImage.width, midImage.height, nx, ny, readMid);
      if (needLit && std::min({out[0], out[1], out[2]}) <= 1e-5f) {
        std::cerr << "Error: " << flag << " sampled a dark/clipped pixel; choose a lighter neutral\n";
        return kExitUsage;
      }
      return kExitOk;
    } catch (const std::exception &e) {
      std::cerr << "Error: " << flag << " failed: " << e.what() << "\n";
      return kExitUsage;
    }
  };

  // Neutral picks 1 and 2: a sampled point, or the source colour itself.
  bool hasPickNeutral = false, hasPick2 = false;
  fbmatch::RGB pickedNeutralRgb = {0.0f, 0.0f, 0.0f};
  fbmatch::RGB picked2Rgb = {0.0f, 0.0f, 0.0f};
  if (opt.pickNeutral.enabled) {
    if (int rc = samplePoint(opt.pickNeutral, "--pick-neutral", true, pickedNeutralRgb)) return bail(rc);
    hasPickNeutral = true;
  } else if (gave("neutral_rgb")) {
    pickedNeutralRgb = {opt.ext.neutralRgb[0], opt.ext.neutralRgb[1], opt.ext.neutralRgb[2]};
    hasPickNeutral = true;
  }
  if (opt.pickNeutral2.enabled) {
    if (int rc = samplePoint(opt.pickNeutral2, "--pick-neutral-2", true, picked2Rgb)) return bail(rc);
    hasPick2 = true;
  } else if (gave("neutral_rgb_2")) {
    picked2Rgb = {opt.ext.neutralRgb2[0], opt.ext.neutralRgb2[1], opt.ext.neutralRgb2[2]};
    hasPick2 = true;
  }
  if ((hasPickNeutral && std::min({pickedNeutralRgb[0], pickedNeutralRgb[1], pickedNeutralRgb[2]}) <= 1e-5f) ||
      (hasPick2 && std::min({picked2Rgb[0], picked2Rgb[1], picked2Rgb[2]}) <= 1e-5f)) {
    std::cerr << "Error: a neutral colour needs every channel above zero\n";
    return bail(kExitUsage);
  }

  // Reads a saved grade: the text itself, or a file that holds it.
  auto gradeText = [&](const std::string &arg, const char *tag) -> std::string {
    if (arg.rfind(tag, 0) == 0) return arg;
    std::ifstream in(arg, std::ios::binary);
    if (!in) throw std::runtime_error("Cannot read " + arg);
    std::ostringstream buf;
    buf << in.rdbuf();
    std::string text = buf.str();
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) text.pop_back();
    return text;
  };

  SolverResult solved;
  UnfadeSettings settings;
  settings.workflowMode = (opt.balanceMode == "off") ? 2 : wfInt;
  settings.strength = std::max(0.0f, std::min(1.0f, opt.strength));
  settings.neutrality = std::max(0.0f, std::min(1.0f, opt.neutrality));
  settings.guard = std::max(0.0f, std::min(1.0f, opt.shadowGuard));
  settings.recovery = opt.ext.dyeRecovery;
  const bool balanceOn = (opt.balanceMode == "auto" && wfInt != 2);
  std::string balanceSource = balanceOn ? "solved" : "off";

  if (balanceOn && !opt.loadBalance.empty()) {
    // A saved balance replaces the solve (the plug-in's paste of Copy Shot Balance).
    try {
      const fbshot::Balance loaded = fbshot::readBalance(gradeText(opt.loadBalance, "FB-B1"));
      const UnfadeSettings &d = loaded.density;
      bool endpointsSet = false;
      for (int c = 0; c < 3; ++c) {
        settings.base[c] = d.base[c];
        settings.gain[c] = d.gain[c];
        settings.gamma[c] = d.gamma[c];
        settings.anchor[c] = d.anchor[c];
        solved.dyeHealth[c] = loaded.health[c];
        if (std::abs(d.endpoints.black[c]) > 1e-6f || std::abs(d.endpoints.white[c] - 1.0f) > 1e-6f)
          endpointsSet = true;
      }
      settings.crosstalk = d.crosstalk;
      settings.tone = d.tone;
      settings.tone.limit = opt.chromaLimit;
      if (opt.neutralEndpoints && endpointsSet) {
        settings.endpoints = d.endpoints;
        settings.endpoints.on = 1;
      }
      solved.detected = !isIdentity(settings);
      solved.statusMessage = "Balance loaded, not solved on this shot";
      solved.healthMessage = "Loaded";
      solved.endpoints.note = settings.endpoints.on ? "Neutral Black & White: loaded" : "Neutral Black & White: off";
      balanceSource = "loaded";
    } catch (const std::exception &e) {
      std::cerr << "Error: --load-balance failed: " << e.what() << "\n";
      return bail(kExitUsage);
    }
  } else if (balanceOn) {
    SolverInputs sin;
    sin.workflowMode = wfInt;
    sin.archetype = archInt;
    sin.shadowGuard = opt.shadowGuard;
    sin.recovery = opt.ext.dyeRecovery;
    sin.framesSampled = static_cast<int>(sampledList.size());
    sin.toneCurve = opt.ext.toneCurve;
    sin.chromaLimit = opt.chromaLimit;
    if (hasPickNeutral) {
      sin.hasNeutralHint = true;
      sin.neutralHint[0] = pickedNeutralRgb[0];
      sin.neutralHint[1] = pickedNeutralRgb[1];
      sin.neutralHint[2] = pickedNeutralRgb[2];
    }
    if (hasPick2) {
      sin.hasPick2 = true;
      sin.pick2[0] = picked2Rgb[0];
      sin.pick2[1] = picked2Rgb[1];
      sin.pick2[2] = picked2Rgb[2];
    }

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
      if (opt.neutralEndpoints && !gave("neutral_black") && !gave("neutral_white")) {
        solved.endpoints = solveNeutralEndpoints(samples, settings);
        settings.endpoints = solved.endpoints.endpoints;
      }
    }
  } else {
    solved.statusMessage = (opt.balanceMode == "off") ? "Auto balance bypassed (--balance-mode off)" : "Manual mode";
    solved.healthMessage = "Bypassed";
  }

  // Corrections on top of the solve, as the plug-in's sliders after Auto Balance.
  bool balanceEdited = false;
  if (balanceOn) {
    const struct { const char *key; float *dst; const float *src; } rgbOverrides[] = {
        {"density_base", settings.base, opt.ext.densityBase},
        {"density_gain", settings.gain, opt.ext.densityGain},
        {"density_gamma", settings.gamma, opt.ext.densityGamma},
        {"density_anchor", settings.anchor, opt.ext.densityAnchor}};
    for (const auto &o : rgbOverrides) {
      if (!gave(o.key)) continue;
      for (int c = 0; c < 3; ++c) o.dst[c] = o.src[c];
      balanceEdited = true;
    }
    if (gave("density_crosstalk")) { settings.crosstalk = opt.ext.densityCrosstalk; balanceEdited = true; }
    static const char *const kToneKeys[5] = {"tone_white", "tone_highlights", "tone_mids", "tone_shadows", "tone_black"};
    bool toneTrim = gave("tone_endpoints");
    for (const char *k : kToneKeys) toneTrim = toneTrim || gave(k);
    if (toneTrim) {
      // Editing the balance by hand turns the tone curve on (as in the plug-in).
      if (!settings.tone.on) {
        const ToneBalance fresh = {1, intensityToDensity(opt.ext.toneEndpoints[0]),
                                   intensityToDensity(opt.ext.toneEndpoints[1]), opt.chromaLimit,
                                   {0.0f, 0.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f}};
        settings.tone = fresh;
      } else if (gave("tone_endpoints")) {
        settings.tone.white = intensityToDensity(opt.ext.toneEndpoints[0]);
        settings.tone.black = intensityToDensity(opt.ext.toneEndpoints[1]);
      }
      for (int j = 0; j < 5; ++j) {
        settings.tone.warm[j] += opt.ext.toneRows[j][0];
        settings.tone.tint[j] += opt.ext.toneRows[j][1];
      }
      balanceEdited = true;
    }
    if (gave("neutral_black") || gave("neutral_white")) {
      settings.endpoints.on = 1;
      for (int c = 0; c < 3; ++c) {
        settings.endpoints.black[c] = opt.ext.neutralBlack[c];
        settings.endpoints.white[c] = opt.ext.neutralWhite[c];
      }
      solved.endpoints.note = "Neutral Black & White: given on the command line";
      balanceEdited = true;
    }
    if (balanceEdited) balanceSource += "+edited";
  }
  if (gave("dye_health")) {
    for (int c = 0; c < 3; ++c) solved.dyeHealth[c] = opt.ext.dyeHealth[c];
  }
  const fbshot::Balance balanceInEffect = [&]() {
    fbshot::Balance b;
    b.density = settings;
    for (int c = 0; c < 3; ++c) b.health[c] = static_cast<float>(std::max(0.0, std::min(1.0, solved.dyeHealth[c])));
    return b;
  }();
  const std::string balanceText = fbshot::encode(balanceInEffect);
  if (!opt.saveBalance.empty() && !opt.dryRun) {
    const std::string bp = fbfs::parentPath(opt.saveBalance);
    if (!bp.empty()) fbfs::createDirectories(bp);
    const std::string payload = balanceText + "\n";
    if (!fbio::writeFileAtomic(opt.saveBalance, payload.data(), payload.size(), nullptr, 0, nullptr, 0, err)) {
      std::cerr << "Error: Cannot write --save-balance: " << err << "\n";
      return bail(kExitFailed);
    }
  }

  // Two-point recovery picks are sampled after balance: the values the stage receives.
  {
    const struct { const NeutralPick *pick; const char *flag; float *dst; } recoveryPicks[] = {
        {&opt.recoveryDarkPick, "--recovery-dark-pick", opt.ext.rangeDark},
        {&opt.recoveryBrightPick, "--recovery-bright-pick", opt.ext.rangeBright}};
    for (const auto &rp : recoveryPicks) {
      if (!rp.pick->enabled) continue;
      fbmatch::RGB raw;
      if (int rc = samplePoint(*rp.pick, rp.flag, false, raw)) return bail(rc);
      applyBalance(settings, raw[0], raw[1], raw[2]);
      for (int c = 0; c < 3; ++c) rp.dst[c] = raw[c];
    }
  }

  // Optional --reference-still Match Whole Frame (mirrors OFX Match a Reference Still)
  ReferenceMatch refMatch{};
  bool refMatchActive = false;
  bool refMatchAligned = false;
  int refMatchSectors = 0;
  std::string refMatchNote = "Off";
  if (!opt.referenceStill.empty()) {
    try {
      const bool linearize = (opt.referenceEncoding == "linear");
      auto readSrc = [&](int x, int y, fbmatch::RGB &rgb) -> bool {
        if (x < 0 || y < 0 || x >= midImage.width || y >= midImage.height) return false;
        size_t off = (static_cast<size_t>(y) * static_cast<size_t>(midImage.width) + static_cast<size_t>(x)) * 4;
        if (!(midImage.rgba[off + 3] > 0.01f)) return false;
        rgb = {midImage.rgba[off + 0], midImage.rgba[off + 1], midImage.rgba[off + 2]};
        return std::isfinite(rgb[0]) && std::isfinite(rgb[1]) && std::isfinite(rgb[2]);
      };

      const std::string refExt = fbio::lowerExt(opt.referenceStill);
      fbmatch::WholeFrameFit fit{};
      if (isSupportedExt(refExt)) {
        fbio::Image refImg;
        if (!fbio::readImage(opt.referenceStill, refImg, err)) {
          if (gpuInitThread.joinable()) gpuInitThread.join();
          std::cerr << "Error: Cannot read --reference-still: " << err << "\n";
          return kExitFailed;
        }
        auto readRef = [&](int x, int y, fbmatch::RGB &rgb) -> bool {
          if (x < 0 || y < 0 || x >= refImg.width || y >= refImg.height) return false;
          size_t off = (static_cast<size_t>(y) * static_cast<size_t>(refImg.width) + static_cast<size_t>(x)) * 4;
          if (!(refImg.rgba[off + 3] > 0.01f)) return false;
          rgb = {refImg.rgba[off + 0], refImg.rgba[off + 1], refImg.rgba[off + 2]};
          return std::isfinite(rgb[0]) && std::isfinite(rgb[1]) && std::isfinite(rgb[2]);
        };
        fit = fbmatch::fitWholeFrame(midImage.width, midImage.height, readSrc, settings,
                                     refImg.width, refImg.height, readRef);
      } else {
        fbmatch::Still still(opt.referenceStill);
        auto readRef = [&](int x, int y, fbmatch::RGB &rgb) -> bool {
          return still.read(x, y, linearize, rgb);
        };
        fit = fbmatch::fitWholeFrame(midImage.width, midImage.height, readSrc, settings,
                                     still.width, still.height, readRef);
      }

      const float rStrength = std::max(0.0f, std::min(1.0f, opt.referenceStrength));
      refMatch.mix = opt.ext.matchMix;
      refMatch.palette = rStrength;
      if (!opt.saveMatch.empty() && !opt.dryRun) {
        const std::string mp = fbfs::parentPath(opt.saveMatch);
        if (!mp.empty()) fbfs::createDirectories(mp);
        const std::string payload = fbshot::encode(fit) + "\n";
        std::string werr;
        if (!fbio::writeFileAtomic(opt.saveMatch, payload.data(), payload.size(), nullptr, 0, nullptr, 0, werr))
          throw std::runtime_error("cannot write --save-match: " + werr);
      }
      refMatch.scaleRed = fit.gains[0];
      refMatch.scaleBlue = fit.gains[1];
      refMatch.offsetRed = fit.shifts[0];
      refMatch.offsetBlue = fit.shifts[1];
      if (fit.hue.valid) {
        refMatch.hueOn = 1;
        for (int s = 0; s < 12; ++s) {
          refMatch.hueRot[s] = fit.hue.rot[s];
          refMatch.hueSat[s] = fit.hue.sat[s];
        }
        refMatchAligned = fit.hue.aligned;
        refMatchSectors = fit.hue.matchedSectors;
        refMatchNote = std::string(fit.hue.aligned ? "Aligned 12-sector hue/sat match (" : "Gamut 12-sector hue/sat match (") +
                       std::to_string(fit.hue.matchedSectors) + "/12 sectors)";
      } else {
        refMatchNote = "Palette-level chroma match (hue sectors below threshold)";
      }
      refMatchActive = (rStrength > 1e-5f);
    } catch (const std::exception &e) {
      if (gpuInitThread.joinable()) gpuInitThread.join();
      std::cerr << "Error: --reference-still failed: " << e.what() << "\n";
      return kExitFailed;
    }
  }
  if (!opt.loadMatch.empty()) {
    try {
      fbshot::readMatch(gradeText(opt.loadMatch, "FB-M1"), refMatch);
      const float rStrength = std::max(0.0f, std::min(1.0f, opt.referenceStrength));
      refMatch.mix = opt.ext.matchMix;
      refMatch.palette = rStrength;
      refMatchActive = (rStrength > 1e-5f);
      refMatchNote = "Loaded reference-still fit";
    } catch (const std::exception &e) {
      std::cerr << "Error: --load-match failed: " << e.what() << "\n";
      return bail(kExitUsage);
    }
  }

  // Match One Colour / Protect colour (mirrors fbmatch::PatchControls::settings).
  int matchPatchCount = 0, protectPatchCount = 0;
  if (!opt.matchSpecs.empty() || !opt.protectSpecs.empty()) {
    auto splitOn = [](const std::string &text, char sep) {
      std::vector<std::string> parts;
      std::stringstream ss(text);
      std::string tok;
      while (std::getline(ss, tok, sep)) parts.push_back(tok);
      return parts;
    };
    auto numbers = [&](const std::string &text, std::vector<float> &out) {
      out.clear();
      for (const auto &tok : splitOn(text, ',')) {
        float v = 0.0f;
        if (!parseFloatStrict(tok, v)) return false;
        out.push_back(v);
      }
      return !out.empty();
    };
    auto sourceKey = [&](const std::string &spec, const std::string &flag, fbmatch::Key &key) -> int {
      std::vector<float> v;
      if (!numbers(spec, v) || (v.size() != 2 && v.size() != 3)) {
        std::cerr << "Error: Invalid " << flag << " source (expected x,y or the balanced colour r,g,b): " << spec << "\n";
        return kExitUsage;
      }
      if (v.size() == 2) {
        NeutralPick pk;
        pk.enabled = true; pk.x = v[0]; pk.y = v[1];
        fbmatch::RGB raw;
        if (int rc = samplePoint(pk, flag, false, raw)) return rc;
        key = fbmatch::matchKey(raw, settings);
      } else {
        key = fbmatch::targetKey({v[0], v[1], v[2]});
      }
      return kExitOk;
    };
    auto optional = [&](const std::vector<std::string> &parts, size_t idx, float def, float lo, float hi,
                        const std::string &flag, float &out) -> bool {
      out = def;
      if (idx >= parts.size() || parts[idx].empty()) return true;
      if (!parseFloatStrict(parts[idx], out) || out < lo || out > hi) {
        std::cerr << "Error: Invalid value in " << flag << " (expected " << lo << ".." << hi << "): " << parts[idx] << "\n";
        return false;
      }
      return true;
    };
    const std::vector<std::string> targetKeys = matchTargetKeys();
    const bool linearize = (opt.referenceEncoding == "linear");
    float widthSum = 0.0f;
    int widthCount = 0;
    for (const auto &spec : opt.matchSpecs) {
      const auto parts = splitOn(spec, ':');
      if (parts.size() < 2 || parts.size() > 5) {
        std::cerr << "Error: Invalid --match-colour (expected SOURCE:TARGET[:strength[:range[:tone]]]): " << spec << "\n";
        return bail(kExitUsage);
      }
      fbmatch::Key from{};
      if (int rc = sourceKey(parts[0], "--match-colour", from)) return bail(rc);
      fbmatch::RGB target{};
      float defRange = 0.12f;
      const auto it = std::find(targetKeys.begin(), targetKeys.end(), lowerStr(parts[1]));
      std::vector<float> tv;
      if (it != targetKeys.end()) {
        const int idx = static_cast<int>(it - targetKeys.begin());
        target = fbmatch::memoryColour(idx, linearize);
        defRange = fbmatch::memoryColours()[static_cast<size_t>(idx)].range;
      } else if (numbers(parts[1], tv) && tv.size() == 3) {
        target = {tv[0], tv[1], tv[2]};
      } else {
        std::cerr << "Error: Invalid --match-colour target (expected r,g,b or one of:";
        for (const auto &k : targetKeys) std::cerr << " " << k;
        std::cerr << "): " << parts[1] << "\n";
        return bail(kExitUsage);
      }
      float strength, width, tone;
      if (!optional(parts, 2, 1.0f, 0.0f, 1.0f, "--match-colour", strength) ||
          !optional(parts, 3, defRange, 0.02f, 0.5f, "--match-colour", width) ||
          !optional(parts, 4, 0.7f, 0.1f, 3.0f, "--match-colour", tone))
        return bail(kExitUsage);
      const fbmatch::Key to = fbmatch::targetKey(target);
      refMatch.patches[refMatch.count++] = {from.red, from.blue, from.luma, to.red - from.red,
                                            to.blue - from.blue, .5f / (width * width),
                                            .5f / (tone * tone), strength, 0};
      widthSum += width;
      widthCount++;
      matchPatchCount++;
    }
    for (const auto &spec : opt.protectSpecs) {
      const auto parts = splitOn(spec, ':');
      if (parts.empty() || parts.size() > 3) {
        std::cerr << "Error: Invalid --protect-colour (expected SOURCE[:range[:tone]]): " << spec << "\n";
        return bail(kExitUsage);
      }
      fbmatch::Key from{};
      if (int rc = sourceKey(parts[0], "--protect-colour", from)) return bail(rc);
      float width, tone;
      if (!optional(parts, 1, 0.12f, 0.02f, 0.5f, "--protect-colour", width) ||
          !optional(parts, 2, 0.7f, 0.1f, 3.0f, "--protect-colour", tone))
        return bail(kExitUsage);
      refMatch.patches[refMatch.count++] = {from.red, from.blue, from.luma, 0.0f, 0.0f,
                                            .5f / (width * width), .5f / (tone * tone), 1.0f, 1};
      protectPatchCount++;
    }
    // Keep anchors: scene colours nobody picked hold their balanced colour, so
    // each match stays on its own material. Anchors on a matched patch are dropped.
    const float keepWidth = widthCount ? widthSum / static_cast<float>(widthCount) : .12f;
    refMatch.keepInvTwoVariance = .5f / (keepWidth * keepWidth);
    if (widthCount && opt.ext.matchKeepOthers) {
      try {
        const auto keepColours = fbmatch::sampleKeepColours(midImage.width, midImage.height, readMid, settings);
        for (size_t i = 0; i < keepColours.size() && refMatch.keepCount < 8; ++i) {
          const fbmatch::Key k = fbmatch::matchKey(keepColours[i], settings);
          bool nearPatch = false;
          for (int j = 0; j < refMatch.count; ++j) {
            const auto &pt = refMatch.patches[j];
            if (pt.protect) continue;
            const float dr = (k.red - pt.red) / keepWidth;
            const float db = (k.blue - pt.blue) / keepWidth;
            const float dy = (k.luma - pt.luma) / .35f;
            if (dr * dr + db * db + dy * dy < 1.0f) nearPatch = true;
          }
          if (!nearPatch && std::isfinite(k.red) && std::isfinite(k.blue))
            refMatch.keep[refMatch.keepCount++] = {k.red, k.blue, k.luma};
        }
      } catch (const std::exception &e) {
        std::cerr << "Error: sampling keep colours failed: " << e.what() << "\n";
        return bail(kExitFailed);
      }
    }
    refMatch.mix = opt.ext.matchMix;
  }
  if (opt.ext.view == 8) refMatch.coverage = 1;  // match_coverage
  midImage.rgba.clear();
  midImage.rgba.shrink_to_fit();

  // The same parameters drive the GPU kernels and the CPU reference.
  fbcli::CliKernelParams kernelParams =
      fbcli::buildKernelParams(settings, refMatch, opt.exactSourceLuma, solved.dyeHealth);
  fbcli::fillManualStages(kernelParams, opt.ext);
  const fbcli::StageFlags stageFlags = fbcli::stageFlags(kernelParams);
  int recoveryChannel = -1;
  {
    const std::string problem = fbcli::stage::rangeRecoveryProblem(kernelParams, &recoveryChannel);
    if (!problem.empty()) {
      std::cerr << "Error: two-point recovery would change nothing: " << problem << "\n";
      return bail(kExitUsage);
    }
  }
  const bool diagnosticView = stageFlags.view || stageFlags.logPreview || refMatch.coverage != 0;

  // Signal statistics describe the picture, never a diagnostic view.
  ReferenceMatch statMatch = refMatch;
  statMatch.coverage = 0;
  PixelCtx statCtx;
  statCtx.settings = &settings;
  statCtx.refMatch = &statMatch;
  statCtx.exactSourceLuma = opt.exactSourceLuma;
  statCtx.kernel = &kernelParams;
  statCtx.flags = stageFlags;
  statCtx.flags.view = false;
  statCtx.flags.logPreview = false;

  LumaStats postBalanceStats = measureSamples(samples, statCtx);
  LumaPrepCurve lumaPrep;
  if (diagnosticView) {
    lumaPrep.note = "Skipped for a diagnostic view";
  } else {
    lumaPrep = solveLumaPrep(postBalanceStats, opt);
  }
  PixelCtx statCtxAfter = statCtx;
  statCtxAfter.lumaPrep = &lumaPrep;
  LumaStats afterStats = measureSamples(samples, statCtxAfter);
  PixelCtx renderCtx = statCtxAfter;
  renderCtx.refMatch = &refMatch;
  renderCtx.flags = stageFlags;
  double analyzeSec = std::chrono::duration<double>(std::chrono::steady_clock::now() - tAnalyze0).count();

  if (gpuInitThread.joinable()) gpuInitThread.join();
  if (wantGpu) {
    if (!gpu && opt.backend != "auto") {
      std::cerr << "Error: Backend '" << opt.backend << "' unavailable: " << gpuInitErr << "\n";
      return kExitNoEngine;
    }
    if (!opt.quiet) {
      std::cerr << "[faded-balancer] backend=" << backendInfo.selected
                << " device=\"" << backendInfo.device << "\"";
      if (backendInfo.fallback) std::cerr << " (fallback: " << backendInfo.fallbackReason << ")";
      if (backendInfo.cacheHit) std::cerr << " [cache hit]";
      std::cerr << "\n";
    }
  }

  if (!opt.exportCube.empty() && !opt.dryRun) {
    if (!writeCubeLUT(opt.exportCube, statCtxAfter, err)) {
      std::cerr << "Error: " << err << "\n";
      return kExitFailed;
    }
  }

  size_t framesRendered = 0;
  double readSecSum = 0.0, procSecSum = 0.0, writeSecSum = 0.0;
  fbio::QuantStats totalQuant{};
  bool directDpx10Used = false;

  if (opt.command == "render" && !opt.dryRun) {
    std::string dirToCreate = singleFileOut ? fbfs::parentPath(opt.output) : opt.output;
    if (!dirToCreate.empty() && !fbfs::createDirectories(dirToCreate)) {
      std::cerr << "Error: Cannot create output directory: " << dirToCreate << "\n";
      return kExitFailed;
    }

    const fbcli::CliKernelParams &gpuParams = kernelParams;
    const fbcli::CliLumaPrepParams gpuLuma = toGpuLumaParams(lumaPrep);

    if (gpu) {
      // Pipelined GPU execution:
      //   Reader pool (2-4 threads) -> bounded queue -> GPU worker -> bounded queue -> Writer pool (2-4 threads)
      struct FramePacket {
        size_t index = 0;
        std::string outPath;
        bool isDirectDpx10 = false;
        fbio::DpxRawFrame rawDpx;
        fbio::Image image;
      };

      const int ioThreads = std::max(1, std::min(4, nThreads / 2));
      const size_t queueDepth = static_cast<size_t>(std::max(3, std::min(6, ioThreads + 2)));
      BoundedQueue<FramePacket> readQ(queueDepth);
      BoundedQueue<FramePacket> writeQ(queueDepth);

      std::atomic<size_t> nextRead{0};
      std::atomic<bool> failed{false};
      std::mutex errMu, statMu;
      std::string workerErr;
      auto failWith = [&](const std::string &msg) {
        std::lock_guard<std::mutex> lk(errMu);
        if (!failed.exchange(true)) workerErr = msg;
        readQ.close();
        writeQ.close();
      };

      // Stage 1: Readers
      std::atomic<int> activeReaders{ioThreads};
      auto readerFn = [&]() {
        while (!failed.load()) {
          size_t idx = nextRead.fetch_add(1);
          if (idx >= targetFrames.size()) break;
          const FrameEntry &fe = targetFrames[idx];
          FramePacket pkt;
          pkt.index = idx;
          pkt.outPath = outputPathForFrame(fe, opt, singleFileOut);
          std::string lerr;
          auto t0 = std::chrono::steady_clock::now();
          if (gpu->supportsDirectDpx10() && fbio::lowerExt(fe.path) == ".dpx") {
            if (!fbio::readDPXRaw(fe.path, pkt.rawDpx, lerr)) { failWith(lerr); break; }
            if (canUseDirectDpx10(pkt.rawDpx, opt, pkt.outPath)) {
              pkt.isDirectDpx10 = true;
            } else {
              if (!fbio::decodeDPXRawToImage(pkt.rawDpx, pkt.image, lerr)) { failWith(lerr); break; }
              pkt.rawDpx.fileBytes.clear();
              pkt.rawDpx.fileBytes.shrink_to_fit();
            }
          } else {
            if (!fbio::readImage(fe.path, pkt.image, lerr)) { failWith(lerr); break; }
          }
          double dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
          { std::lock_guard<std::mutex> lk(statMu); readSecSum += dt; }
          if (!readQ.push(std::move(pkt))) break;
        }
        if (activeReaders.fetch_sub(1) == 1) readQ.close();
      };

      // Stage 2: GPU Processor
      auto gpuFn = [&]() {
        FramePacket pkt;
        while (!failed.load() && readQ.pop(pkt)) {
          auto t0 = std::chrono::steady_clock::now();
          std::string lerr;
          fbio::QuantStats qs{};
          bool ok = false;
          if (pkt.isDirectDpx10) {
            directDpx10Used = true;
            uint8_t *px = pkt.rawDpx.fileBytes.data() + pkt.rawDpx.meta.dataOffset;
            ok = gpu->processDpx10Rgb(pkt.rawDpx.width, pkt.rawDpx.height, px, px,
                                      pkt.rawDpx.meta.packing, pkt.rawDpx.meta.bigEndian,
                                      gpuParams, gpuLuma, &qs, lerr);
          } else {
            ok = gpu->processRgbaFloat(pkt.image.width, pkt.image.height,
                                       pkt.image.rgba.data(), pkt.image.rgba.data(),
                                       gpuParams, gpuLuma, lerr);
          }
          double dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
          {
            std::lock_guard<std::mutex> lk(statMu);
            procSecSum += dt;
            totalQuant.clippedLow += qs.clippedLow;
            totalQuant.clippedHigh += qs.clippedHigh;
          }
          if (!ok) { failWith(lerr); break; }
          if (!writeQ.push(std::move(pkt))) break;
        }
        writeQ.close();
      };

      // Stage 3: Writers
      auto writerFn = [&]() {
        FramePacket pkt;
        while (!failed.load() && writeQ.pop(pkt)) {
          auto t0 = std::chrono::steady_clock::now();
          std::string lerr;
          fbio::QuantStats qs{};
          bool ok = false;
          if (pkt.isDirectDpx10) {
            ok = fbio::writeDPXRaw(pkt.outPath, pkt.rawDpx, lerr);
          } else {
            ok = fbio::writeImage(pkt.outPath, pkt.image, lerr, opt.dpxBitDepth,
                                  opt.exrPixelType, opt.exrCompression, &qs);
          }
          double dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
          {
            std::lock_guard<std::mutex> lk(statMu);
            writeSecSum += dt;
            totalQuant.clippedLow += qs.clippedLow;
            totalQuant.clippedHigh += qs.clippedHigh;
          }
          if (!ok) { failWith(lerr); break; }
        }
      };

      std::vector<std::thread> readers, writers;
      for (int t = 0; t < ioThreads; ++t) readers.emplace_back(readerFn);
      std::thread gpuThread(gpuFn);
      for (int t = 0; t < ioThreads; ++t) writers.emplace_back(writerFn);
      for (auto &th : readers) th.join();
      gpuThread.join();
      for (auto &th : writers) th.join();

      if (failed.load()) {
        std::cerr << "Error: " << workerErr << "\n";
        return kExitFailed;
      }
      framesRendered = targetFrames.size();
    } else {
      // Multi-threaded CPU fallback path (exact same math & stage order).
      const int cpuWorkers = std::min(nThreads, static_cast<int>(targetFrames.size()));
      std::atomic<size_t> nextIdx{0};
      std::atomic<bool> failed{false};
      std::mutex errMu, statMu;
      std::string workerErr;

      auto worker = [&]() {
        while (!failed.load()) {
          size_t idx = nextIdx.fetch_add(1);
          if (idx >= targetFrames.size()) break;
          const FrameEntry &fe = targetFrames[idx];
          fbio::Image img;
          std::string lerr;
          auto t0 = std::chrono::steady_clock::now();
          if (!fbio::readImage(fe.path, img, lerr)) {
            std::lock_guard<std::mutex> lk(errMu);
            if (!failed.exchange(true)) workerErr = lerr;
            break;
          }
          auto t1 = std::chrono::steady_clock::now();
          const size_t nPix = static_cast<size_t>(img.width) * static_cast<size_t>(img.height);
          float *px = img.rgba.data();
          const size_t rowWidth = static_cast<size_t>(std::max(1, img.width));
          const bool needX = renderCtx.flags.view;
          for (size_t p = 0; p < nPix; ++p) {
            float r = px[p * 4 + 0];
            float g = px[p * 4 + 1];
            float b = px[p * 4 + 2];
            applyFullPixelCpu(renderCtx, r, g, b, needX ? static_cast<int>(p % rowWidth) : 0,
                              img.width);
            px[p * 4 + 0] = r;
            px[p * 4 + 1] = g;
            px[p * 4 + 2] = b;
          }
          auto t2 = std::chrono::steady_clock::now();
          std::string outPath = outputPathForFrame(fe, opt, singleFileOut);
          fbio::QuantStats qs{};
          if (!fbio::writeImage(outPath, img, lerr, opt.dpxBitDepth,
                                opt.exrPixelType, opt.exrCompression, &qs)) {
            std::lock_guard<std::mutex> lk(errMu);
            if (!failed.exchange(true)) workerErr = lerr;
            break;
          }
          auto t3 = std::chrono::steady_clock::now();
          std::lock_guard<std::mutex> lk(statMu);
          readSecSum += std::chrono::duration<double>(t1 - t0).count();
          procSecSum += std::chrono::duration<double>(t2 - t1).count();
          writeSecSum += std::chrono::duration<double>(t3 - t2).count();
          totalQuant.clippedLow += qs.clippedLow;
          totalQuant.clippedHigh += qs.clippedHigh;
        }
      };

      std::vector<std::thread> pool;
      for (int t = 0; t < cpuWorkers; ++t) pool.emplace_back(worker);
      for (auto &th : pool) th.join();

      if (failed.load()) {
        std::cerr << "Error: " << workerErr << "\n";
        return kExitFailed;
      }
      framesRendered = targetFrames.size();
    }
  }

  double elapsedSec = std::chrono::duration<double>(std::chrono::steady_clock::now() - tStart).count();
  double fps = (framesRendered > 0 && elapsedSec > 1e-6)
                   ? (static_cast<double>(framesRendered) / elapsedSec)
                   : 0.0;

  // The balance in effect and every plug-in stage setting, for reading back and adjusting.
  std::string solvedJson, settingsJson;
  {
    using fbcli::fmtNum;
    auto arr = [&](const float *v, int n) {
      std::string o = "[";
      for (int k = 0; k < n; ++k) o += (k ? ", " : "") + fmtNum(v[k]);
      return o + "]";
    };
    std::string rows = "[";
    static const char *const kRowNames[5] = {"white", "highlights", "mids", "shadows", "black"};
    for (int j = 0; j < 5; ++j)
      rows += std::string(j ? ", " : "") + "{\"tone\": \"" + kRowNames[j] + "\", \"warm\": " +
              fmtNum(settings.tone.warm[j]) + ", \"magenta\": " + fmtNum(settings.tone.tint[j]) + "}";
    rows += "]";
    solvedJson = std::string("{\"tone_curve\": {\"on\": ") + (settings.tone.on ? "true" : "false") +
                 ", \"white_level\": " + fmtNum(densityToIntensity(settings.tone.white)) +
                 ", \"black_level\": " + fmtNum(densityToIntensity(settings.tone.black)) +
                 ", \"rows\": " + rows + "}, \"density\": {\"base\": " + arr(settings.base, 3) +
                 ", \"gain\": " + arr(settings.gain, 3) + ", \"gamma\": " + arr(settings.gamma, 3) +
                 ", \"anchor\": " + arr(settings.anchor, 3) + ", \"crosstalk\": " + fmtNum(settings.crosstalk) +
                 "}, \"neutral_endpoints\": {\"on\": " + (settings.endpoints.on ? "true" : "false") +
                 ", \"black\": " + arr(settings.endpoints.black, 3) + ", \"white\": " +
                 arr(settings.endpoints.white, 3) + "}}";
    settingsJson = "{";
    bool first = true;
    for (const auto &c : fbcli::buildRegistry(opt.ext)) {
      settingsJson += std::string(first ? "" : ", ") + "\"" + c.key + "\": " + fbcli::ctlValueJson(c);
      first = false;
    }
    settingsJson += "}";
  }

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
     << "  \"backend\": {\n"
     << "    \"requested\": \"" << jsonEscape(backendInfo.requested) << "\",\n"
     << "    \"selected\": \"" << jsonEscape(backendInfo.selected) << "\",\n"
     << "    \"device\": \"" << jsonEscape(backendInfo.device) << "\",\n"
     << "    \"platform\": \"" << jsonEscape(backendInfo.platform) << "\",\n"
     << "    \"fallback\": " << (backendInfo.fallback ? "true" : "false") << ",\n"
     << "    \"fallback_reason\": \"" << jsonEscape(backendInfo.fallbackReason) << "\",\n"
     << "    \"cache_hit\": " << (backendInfo.cacheHit ? "true" : "false") << ",\n"
     << "    \"direct_dpx10_gpu\": " << (directDpx10Used ? "true" : "false") << "\n"
     << "  },\n"
     << "  \"output_format\": \"" << jsonEscape(opt.outputFormat) << "\",\n"
     << "  \"timings\": {\n"
     << "    \"backend_init_seconds\": " << std::setprecision(3) << backendInfo.initSeconds << ",\n"
     << "    \"analyze_seconds\": " << analyzeSec << ",\n"
     << "    \"read_seconds\": " << readSecSum << ",\n"
     << "    \"process_seconds\": " << procSecSum << ",\n"
     << "    \"write_seconds\": " << writeSecSum << ",\n"
     << "    \"total_seconds\": " << elapsedSec << ",\n"
     << "    \"fps\": " << std::setprecision(2) << fps << "\n"
     << "  },\n"
     << "  \"quantization\": {\n"
     << "    \"clipped_low\": " << totalQuant.clippedLow << ",\n"
     << "    \"clipped_high\": " << totalQuant.clippedHigh << "\n"
     << "  },\n"
     << "  \"balance\": {\n"
     << "    \"mode\": \"" << opt.balanceMode << "\",\n"
     << "    \"workflow_mode\": \"" << opt.workflowMode << "\",\n"
     << "    \"fade_detected\": " << (solved.detected ? "true" : "false") << ",\n"
     << "    \"already_balanced\": " << (solved.alreadyBalanced ? "true" : "false") << ",\n"
     << "    \"confidence\": " << std::setprecision(3) << solved.confidence << ",\n"
     << "    \"dye_health_rgb\": [" << solved.dyeHealth[0] << ", " << solved.dyeHealth[1] << ", " << solved.dyeHealth[2] << "],\n"
     << "    \"neutral_endpoints_active\": " << (settings.endpoints.on ? "true" : "false") << ",\n"
     << "    \"neutral_endpoints_note\": \"" << jsonEscape(solved.endpoints.note) << "\",\n"
     << "    \"pick_neutral_used\": " << (hasPickNeutral ? "true" : "false") << ",\n"
     << "    \"pick_neutral_2_used\": " << (hasPick2 ? "true" : "false") << ",\n"
     << "    \"source\": \"" << balanceSource << "\",\n"
     << "    \"balance_text\": \"" << jsonEscape(balanceText) << "\",\n"
     << "    \"exact_source_luma\": " << (opt.exactSourceLuma ? "true" : "false") << ",\n"
     << "    \"status\": \"" << jsonEscape(solved.statusMessage) << "\",\n"
     << "    \"health\": \"" << jsonEscape(solved.healthMessage) << "\"\n"
     << "  },\n"
     << "  \"reference_match\": {\n"
     << "    \"active\": " << (refMatchActive ? "true" : "false") << ",\n"
     << "    \"still\": \"" << jsonEscape(opt.referenceStill) << "\",\n"
     << "    \"aligned\": " << (refMatchAligned ? "true" : "false") << ",\n"
     << "    \"matched_sectors\": " << refMatchSectors << ",\n"
     << "    \"note\": \"" << jsonEscape(refMatchNote) << "\"\n"
     << "  },\n"
     << "  \"luma_prep\": {\n"
     << "    \"mode\": \"" << opt.lumaPrep << "\",\n"
     << "    \"active\": " << (lumaPrep.active ? "true" : "false") << ",\n"
     << "    \"power_gamma\": " << std::setprecision(4) << lumaPrep.powerGamma << ",\n"
     << "    \"note\": \"" << jsonEscape(lumaPrep.note) << "\"\n"
     << "  },\n"
     << "  \"solved\": " << solvedJson << ",\n"
     << "  \"match\": {\"colour_patches\": " << matchPatchCount << ", \"protect_patches\": " << protectPatchCount
     << ", \"keep_anchors\": " << refMatch.keepCount << "},\n"
     << "  \"two_point_recovery\": {\"active\": " << (stageFlags.range ? "true" : "false")
     << ", \"channel\": \"" << (recoveryChannel == 0 ? "red" : (recoveryChannel == 1 ? "green" : (recoveryChannel == 2 ? "blue" : "none")))
     << "\"},\n"
     << "  \"manual_stages_active\": " << strArrayJson(fbcli::activeStageNames(stageFlags)) << ",\n"
     << "  \"view\": \"" << fbcli::viewChoices()[static_cast<size_t>(opt.ext.view)] << "\",\n"
     << "  \"diagnostic_output\": " << (diagnosticView ? "true" : "false") << ",\n"
     << "  \"settings\": " << settingsJson << ",\n"
     << "  \"signal_before\": " << statsToJson(beforeStats) << ",\n"
     << "  \"signal_after_balance\": " << statsToJson(postBalanceStats) << ",\n"
     << "  \"signal_after\": " << statsToJson(afterStats) << "\n"
     << "}\n";

  const std::string jsonText = js.str();
  if (!opt.summaryJson.empty()) {
    std::string sp = fbfs::parentPath(opt.summaryJson);
    if (!sp.empty()) fbfs::createDirectories(sp);
    if (!fbio::writeFileAtomic(opt.summaryJson, jsonText.data(), jsonText.size(),
                               nullptr, 0, nullptr, 0, err)) {
      std::cerr << "Error: Cannot write summary JSON: " << err << "\n";
      return kExitFailed;
    }
  }
  std::cout << jsonText;
  return kExitOk;
}

// Project-owned text values for OFX hosts that retain operator edits but discard
// parameter changes made by analysis buttons. Both formats are versioned.
#pragma once

#include "FadedBalancerDensitySolver.h"
#include "FadedBalancerReferenceSampling.h"
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>
#include <stdexcept>

namespace fbshot {

void copyGrade(const std::string &grade);

inline std::ostringstream writer(const char *version) {
  std::ostringstream os;
  os.imbue(std::locale::classic());
  os << version << std::setprecision(std::numeric_limits<float>::max_digits10);
  return os;
}

class Reader {
  std::istringstream stream;
public:
  Reader(const std::string &s, const char *version) : stream(s.substr(0, 4096)) {
    stream.imbue(std::locale::classic());
    std::string tag;
    if (s.size() > 4096 || !(stream >> tag) || tag != version)
      throw std::runtime_error("Paste the complete grade copied by the corresponding button.");
  }
  float number(float lo, float hi) {
    float v;
    if (!(stream >> v) || !std::isfinite(v) || v < lo || v > hi)
      throw std::runtime_error("Incomplete or invalid shot grade.");
    return v;
  }
  void finish() {
    stream >> std::ws;
    if (!stream.eof()) throw std::runtime_error("Unexpected text after the shot grade.");
  }
};

// DIAMANT 15 serializes legacy RGB controls as type placeholders. When
// reloaded it can return (0,0,0) for gain or gamma, which both have a
// strictly positive legal range and an identity default of (1,1,1).
inline void restoreMissingDensityMultipliers(fbdensity::UnfadeSettings &s) {
  for (float *rgb : {s.gain, s.gamma}) {
    if (rgb[0] == 0.f && rgb[1] == 0.f && rgb[2] == 0.f)
      std::fill_n(rgb, 3, 1.f);
  }
}

struct Balance {
  fbdensity::UnfadeSettings density;
  float health[3] = {1, 1, 1};
};

inline Balance fromSolve(const fbdensity::SolverResult &r) {
  Balance out;
  auto &s = out.density;
  if (r.detected && r.tone.on) s.tone = r.tone;
  for (int c = 0; c < 3; ++c) {
    if (r.detected && !r.tone.on) {
      s.base[c] = float(r.baseOffset[c]);
      s.gain[c] = float(r.dyeGain[c]);
      s.gamma[c] = float(r.midGamma[c]);
    }
    if (r.detected) s.anchor[c] = float(r.anchorDensity[c]);
    out.health[c] = float(r.dyeHealth[c]);
    s.endpoints.black[c] = r.endpoints.endpoints.black[c];
    s.endpoints.white[c] = r.endpoints.endpoints.white[c];
  }
  if (r.detected && !r.tone.on) s.crosstalk = float(r.crosstalk);
  return out;
}

inline std::string encode(const Balance &b) {
  auto os = writer("FB-B1");
  const auto &s = b.density;
  os << ' ' << s.tone.on << ' ' << s.tone.white << ' ' << s.tone.black;
  for (int i = 0; i < 5; ++i) os << ' ' << s.tone.warm[i] << ' ' << s.tone.tint[i];
  for (int c = 0; c < 3; ++c)
    os << ' ' << s.base[c] << ' ' << s.gain[c] << ' ' << s.gamma[c] << ' ' << s.anchor[c]
       << ' ' << s.endpoints.black[c] << ' ' << s.endpoints.white[c] << ' ' << b.health[c];
  os << ' ' << s.crosstalk;
  return os.str();
}

inline Balance readBalance(const std::string &text) {
  Reader rd(text, "FB-B1");
  Balance b;
  auto &s = b.density;
  const float on = rd.number(0, 1);
  if (on != 0 && on != 1) throw std::runtime_error("Invalid tone selection in shot grade.");
  s.tone.on = int(on);
  s.tone.white = rd.number(-100, 100);
  s.tone.black = rd.number(-100, 100);
  for (int i = 0; i < 5; ++i) {
    s.tone.warm[i] = rd.number(-10000, 10000);
    s.tone.tint[i] = rd.number(-10000, 10000);
  }
  for (int c = 0; c < 3; ++c) {
    s.base[c] = rd.number(-100, 100);
    s.gain[c] = rd.number(.001f, 100);
    s.gamma[c] = rd.number(.001f, 100);
    s.anchor[c] = rd.number(-100, 100);
    s.endpoints.black[c] = rd.number(-65536, 65536);
    s.endpoints.white[c] = rd.number(-65536, 65536);
    b.health[c] = rd.number(0, 1);
  }
  s.crosstalk = rd.number(-10, 10);
  rd.finish();
  return b;
}

inline std::string encode(const fbmatch::WholeFrameFit &fit) {
  auto os = writer("FB-M1");
  os << ' ' << fit.gains[0] << ' ' << fit.gains[1] << ' ' << fit.shifts[0] << ' ' << fit.shifts[1];
  // Use the same rounded calibration as the ordinary OFX saved parameter.
  os << ' ' << (fit.hue.valid ? fbmatch::formatHueCalibration(fit.hue) : "-");
  return os.str();
}

inline void readMatch(const std::string &text, ReferenceMatch &out) {
  if (text.size() > 4096) throw std::runtime_error("Invalid shot match length.");
  const auto sep = text.rfind(' ');
  if (sep == std::string::npos) throw std::runtime_error("Incomplete shot match.");
  Reader rd(text.substr(0, sep), "FB-M1");
  out.scaleRed = rd.number(.66f, 1.51f);
  out.scaleBlue = rd.number(.66f, 1.51f);
  out.offsetRed = rd.number(-100, 100);
  out.offsetBlue = rd.number(-100, 100);
  rd.finish();
  const auto curve = text.substr(sep + 1);
  out.hueOn = curve != "-";
  if (out.hueOn && !fbmatch::parseHueCalibration(curve, out.hueRot, out.hueSat, true))
    throw std::runtime_error("Incomplete hue curve in shot match.");
}
} // namespace fbshot

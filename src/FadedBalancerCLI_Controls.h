// Faded Balancer Pro CLI - every plug-in stage as a command-line control.
//
// One table (registry) drives argument parsing, `--help`, the `controls` JSON
// and the settings echoed in the run summary, so they cannot drift apart.
// Values use the plug-in's own units, ranges and choice order; each entry names
// the OFX parameter it mirrors.
//
// applyOfxStagesCpu() is the CPU reference for the stages the plug-in runs
// between balance and matching. It follows FadedBalancerUnifiedProcessor::
// multiThreadProcessImages statement for statement; the GPU backends run the
// plug-in's own kernels with the same CliKernelParams.
#ifndef FADED_BALANCER_CLI_CONTROLS_H
#define FADED_BALANCER_CLI_CONTROLS_H

#include "FadedBalancerCLI_GPU.h"
#include "FadedBalancerDensitySolver.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace fbcli {

// Values in plug-in units. Defaults are the plug-in's defaults (identity).
struct ExtOptions {
  // Auto balance
  float dyeRecovery = 1.0f;
  bool toneCurve = true;
  float neutralRgb[3] = {0.0f, 0.0f, 0.0f};
  float neutralRgb2[3] = {0.0f, 0.0f, 0.0f};
  float neutralBlack[3] = {0.0f, 0.0f, 0.0f};
  float neutralWhite[3] = {1.0f, 1.0f, 1.0f};
  float toneRows[5][2] = {{0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}};  // white..black
  float toneEndpoints[2] = {1.0f, 0.01f};
  float densityBase[3] = {0.0f, 0.0f, 0.0f};
  float densityGain[3] = {1.0f, 1.0f, 1.0f};
  float densityGamma[3] = {1.0f, 1.0f, 1.0f};
  float densityAnchor[3] = {0.15f, 0.15f, 0.15f};
  float densityCrosstalk = 0.0f;
  float dyeHealth[3] = {1.0f, 1.0f, 1.0f};
  // Two-point recovery
  int rangeMode = 0, rangeReference = 0;
  float rangeDark[3] = {0.0f, 0.0f, 0.0f};
  float rangeBright[3] = {1.0f, 1.0f, 1.0f};
  float rangeStrength = 1.0f, rangeMaxGain = 4.0f;
  // Global, fade, per-channel
  float globalOffset = 0.0f, globalLift = 0.0f, globalGamma = 1.0f, globalGain = 1.0f;
  float fadeCorrection = 0.0f;
  float redOffset = 0.0f, redLift = 0.0f, redGamma = 1.0f, redGain = 1.0f;
  float greenOffset = 0.0f, greenLift = 0.0f, greenGamma = 1.0f, greenGain = 1.0f;
  float blueOffset = 0.0f, blueLift = 0.0f, blueGamma = 1.0f, blueGain = 1.0f;
  bool preserveLuminance = false;
  // Channel mixing
  float redFromGreen = 0.0f, redFromBlue = 0.0f, greenFromRed = 0.0f;
  float greenFromBlue = 0.0f, blueFromRed = 0.0f, blueFromGreen = 0.0f;
  float mixShadows = 1.0f, mixHighlights = 1.0f, donorLuminance = 1.0f;
  int redDarkenWith = 0, redLightenWith = 0, greenDarkenWith = 0;
  int greenLightenWith = 0, blueDarkenWith = 0, blueLightenWith = 0;
  int replaceRed = 0, replaceGreen = 0, replaceBlue = 0;
  int removeChannel = 0;
  // Presets
  int preset = 0;
  bool presetTonalOnly = false;
  // Diagnostics
  int view = 0;
  float splitPosition = 0.5f;
  bool logPreview = false;
  // Matching
  float matchMix = 1.0f;
  bool matchKeepOthers = true;
};

enum CtlKind { kCtlFloat, kCtlChoice, kCtlBool };

struct Ctl {
  std::string key;     // "global_offset": flag --global-offset, controls key
  std::string ofxId;   // plug-in parameter it mirrors ("" = command line only)
  std::string stage;
  CtlKind kind = kCtlFloat;
  int n = 1;           // float components (1, 2 or 3)
  double lo = 0.0, hi = 0.0;
  float *f = nullptr;
  int *i = nullptr;
  bool *b = nullptr;
  std::vector<std::string> choices;
  std::string desc;

  std::string flag() const {
    std::string s = "--" + key;
    std::replace(s.begin(), s.end(), '_', '-');
    return s;
  }
};

// The view names in plug-in order, then the matching coverage matte.
inline const std::vector<std::string> &viewChoices() {
  static const std::vector<std::string> v = {
      "normal", "red", "green", "blue", "split", "recoverability",
      "chroma_diff", "evidence", "match_coverage"};
  return v;
}

inline const std::vector<std::string> &presetChoices() {
  static const std::vector<std::string> v = {
      "none", "red_compress_mid", "balanced_aggregate", "red_compress_hi_lift",
      "red_comp_blue_tweak", "heavy_red_crush", "mild_corrective",
      "neutral_red_mid_tweak", "strong_red_compress", "neg_offset_blue_cut",
      "highlight_lift_blue_shadow"};
  return v;
}

inline std::vector<Ctl> buildRegistry(ExtOptions &e) {
  std::vector<Ctl> r;
  auto F = [&](const char *key, const char *id, const char *stage, float *p, int n,
               double lo, double hi, const char *desc) {
    Ctl c;
    c.key = key; c.ofxId = id; c.stage = stage; c.kind = kCtlFloat;
    c.n = n; c.lo = lo; c.hi = hi; c.f = p; c.desc = desc;
    r.push_back(c);
  };
  auto C = [&](const char *key, const char *id, const char *stage, int *p,
               std::vector<std::string> choices, const char *desc) {
    Ctl c;
    c.key = key; c.ofxId = id; c.stage = stage; c.kind = kCtlChoice;
    c.i = p; c.choices = std::move(choices); c.desc = desc;
    r.push_back(c);
  };
  auto B = [&](const char *key, const char *id, const char *stage, bool *p,
               const char *desc) {
    Ctl c;
    c.key = key; c.ofxId = id; c.stage = stage; c.kind = kCtlBool;
    c.b = p; c.desc = desc;
    r.push_back(c);
  };

  // --- Auto balance -------------------------------------------------------
  F("dye_recovery", "dyeRecoveryAmount", "auto_balance", &e.dyeRecovery, 1, 0.0, 1.5,
    "Dye / Color Recovery: how far the solved per-channel density gain is applied. 1 = as solved, below 1 = gentler, up to 1.5 = stronger.");
  B("tone_curve", "toneBalanceOn", "auto_balance", &e.toneCurve,
    "Solve the five-tone balance curve (default). off solves the legacy base/gain/curvature curve only; the plug-in uses off for Pre-Balance for ML.");
  F("neutral_rgb", "neutralHint", "auto_balance", e.neutralRgb, 3, 0.0, 16.0,
    "Neutral pick 1 as a source colour r,g,b (what --pick-neutral samples). Forces a solve that makes this colour neutral.");
  F("neutral_rgb_2", "neutralPick2", "auto_balance", e.neutralRgb2, 3, 0.0, 16.0,
    "Neutral pick 2 as a source colour r,g,b: a second neutral at another brightness pins the curve at two tones.");
  F("neutral_black", "neutralBlack", "auto_balance", e.neutralBlack, 3, -1.0, 1.0,
    "Measured black of the balanced picture r,g,b. Given with or without --neutral-white it replaces the automatic Neutral Black & White measurement.");
  F("neutral_white", "neutralWhite", "auto_balance", e.neutralWhite, 3, 0.0, 65504.0,
    "Measured white of the balanced picture r,g,b (see --neutral-black).");
  F("tone_white", "toneWhite", "auto_balance", e.toneRows[0], 2, -400.0, 400.0,
    "Trim added to the solved balance at the white: warm(+)/cool(-), magenta(+)/green(-), in density x 100. Turns the tone curve on.");
  F("tone_highlights", "toneHighlights", "auto_balance", e.toneRows[1], 2, -400.0, 400.0,
    "Trim added to the solved balance in the highlights: warm,magenta in density x 100.");
  F("tone_mids", "toneMids", "auto_balance", e.toneRows[2], 2, -400.0, 400.0,
    "Trim added to the solved balance in the midtones: warm,magenta in density x 100.");
  F("tone_shadows", "toneShadows", "auto_balance", e.toneRows[3], 2, -400.0, 400.0,
    "Trim added to the solved balance in the shadows: warm,magenta in density x 100.");
  F("tone_black", "toneBlack", "auto_balance", e.toneRows[4], 2, -400.0, 400.0,
    "Trim added to the solved balance at the black: warm,magenta in density x 100.");
  F("tone_endpoints", "toneEndpoints", "auto_balance", e.toneEndpoints, 2, 1e-4, 65504.0,
    "Source green level of the shot's white and black (white,black) between which the five tones sit. Replaces the solved levels.");
  F("density_base", "densityBaseOffset", "auto_balance", e.densityBase, 3, -3.0, 3.0,
    "Legacy curve: base stain offset r,g,b in density. Replaces the solved value; acts when the tone curve is off.");
  F("density_gain", "densityDyeGain", "auto_balance", e.densityGain, 3, 0.25, 6.0,
    "Legacy curve: dye recovery gain r,g,b. Replaces the solved value; acts when the tone curve is off.");
  F("density_gamma", "densityMidGamma", "auto_balance", e.densityGamma, 3, 0.4, 2.5,
    "Legacy curve: midtone curvature r,g,b. Replaces the solved value; acts when the tone curve is off.");
  F("density_anchor", "densityAnchor", "auto_balance", e.densityAnchor, 3, -1.0, 3.0,
    "Legacy curve: highlight density anchor r,g,b. Replaces the solved value.");
  F("density_crosstalk", "densityCrosstalk", "auto_balance", &e.densityCrosstalk, 1, 0.0, 1.0,
    "Legacy curve: dye crosstalk unmix. Replaces the solved value; acts when the tone curve is off.");
  F("dye_health", "dyeHealthEstimate", "diagnostics", e.dyeHealth, 3, 0.0, 1.0,
    "Surviving dye health r,g,b used by the recoverability and evidence views. Replaces the solved estimate.");

  // --- Two-point recovery ---------------------------------------------------
  C("recovery_target", "rangeRecoveryMode", "two_point_recovery", &e.rangeMode,
    {"off", "auto", "red", "green", "blue"},
    "Single-channel two-point recovery: which channel is rebuilt from the others. auto picks the channel that lost the most range.");
  C("recovery_reference", "rangeRecoveryReference", "two_point_recovery", &e.rangeReference,
    {"average", "red", "green", "blue"},
    "Channel the recovered one is matched to: the average of the other two, or one channel.");
  F("recovery_dark", "rangeRecoveryDark", "two_point_recovery", e.rangeDark, 3, -16.0, 64.0,
    "Step 1: a dark neutral as r,g,b (or sample it with --recovery-dark-pick x,y).");
  F("recovery_bright", "rangeRecoveryBright", "two_point_recovery", e.rangeBright, 3, -16.0, 64.0,
    "Step 2: a bright neutral as r,g,b (or sample it with --recovery-bright-pick x,y). Without it only the offset is corrected.");
  F("recovery_strength", "rangeRecoveryStrength", "two_point_recovery", &e.rangeStrength, 1, 0.0, 1.0,
    "Blend of the two-point recovery.");
  F("recovery_max_gain", "rangeRecoveryMaxGain", "two_point_recovery", &e.rangeMaxGain, 1, 1.0, 8.0,
    "Largest gain the two-point recovery may apply to the weak channel.");

  // --- Global, fade correction, per channel ---------------------------------
  F("global_offset", "globalOffset", "global", &e.globalOffset, 1, -0.5, 0.5, "Global offset added to all channels.");
  F("global_lift", "globalShadows", "global", &e.globalLift, 1, -0.5, 0.5, "Global lift added to all channels.");
  F("global_gamma", "globalMidtones", "global", &e.globalGamma, 1, 0.1, 3.0, "Global gamma (value ^ 1/gamma).");
  F("global_gain", "globalHighlights", "global", &e.globalGain, 1, 0.1, 3.0, "Global gain multiplier.");
  F("fade_correction", "fadeCorrection", "fade_correction", &e.fadeCorrection, 1, 0.0, 1.0,
    "Contrast and saturation restoration for a flat, washed-out print.");
  const char *names[3] = {"red", "green", "blue"};
  float *chan[3][4] = {{&e.redOffset, &e.redLift, &e.redGamma, &e.redGain},
                       {&e.greenOffset, &e.greenLift, &e.greenGamma, &e.greenGain},
                       {&e.blueOffset, &e.blueLift, &e.blueGamma, &e.blueGain}};
  static const char *kParts[4] = {"offset", "lift", "gamma", "gain"};
  static const char *kIds[4] = {"Offset", "Shadows", "Midtones", "Highlights"};
  for (int c = 0; c < 3; ++c) {
    for (int k = 0; k < 4; ++k) {
      const std::string key = std::string(names[c]) + "_" + kParts[k];
      const std::string id = std::string(names[c]) + kIds[k];
      const std::string desc = std::string(names[c]) + " channel " + kParts[k] + ".";
      const bool additive = k < 2;
      F(key.c_str(), id.c_str(), "per_channel", chan[c][k], 1, additive ? -0.5 : 0.1,
        additive ? 0.5 : 3.0, desc.c_str());
    }
  }
  B("preserve_luminance", "preserveLuminance", "per_channel", &e.preserveLuminance,
    "Keep the luminance the picture had before the per-channel stage.");

  // --- Channel mixing ---------------------------------------------------------
  F("red_from_green", "redOutGreenIn", "channel_mixer", &e.redFromGreen, 1, -2.0, 2.0, "Amount of green added to red.");
  F("red_from_blue", "redOutBlueIn", "channel_mixer", &e.redFromBlue, 1, -2.0, 2.0, "Amount of blue added to red.");
  F("green_from_red", "greenOutRedIn", "channel_mixer", &e.greenFromRed, 1, -2.0, 2.0, "Amount of red added to green.");
  F("green_from_blue", "greenOutBlueIn", "channel_mixer", &e.greenFromBlue, 1, -2.0, 2.0, "Amount of blue added to green.");
  F("blue_from_red", "blueOutRedIn", "channel_mixer", &e.blueFromRed, 1, -2.0, 2.0, "Amount of red added to blue.");
  F("blue_from_green", "blueOutGreenIn", "channel_mixer", &e.blueFromGreen, 1, -2.0, 2.0, "Amount of green added to blue.");
  F("mix_shadows", "mixingShadowsStrength", "channel_mixer", &e.mixShadows, 1, 0.0, 1.0,
    "How strongly the mixer, darken/lighten stages act in the shadows.");
  F("mix_highlights", "mixingHighlightsStrength", "channel_mixer", &e.mixHighlights, 1, 0.0, 1.0,
    "How strongly the mixer, darken/lighten stages act in the highlights.");
  F("donor_luminance", "donorLuminanceAdjust", "channel_mixer", &e.donorLuminance, 1, 0.1, 3.0,
    "Level of the donor channel before it is mixed in.");
  C("red_darken_with", "redDarkenWith", "darken_lighten", &e.redDarkenWith, {"none", "green", "blue"}, "Red = min(red, donor).");
  C("red_lighten_with", "redLightenWith", "darken_lighten", &e.redLightenWith, {"none", "green", "blue"}, "Red = max(red, donor).");
  C("green_darken_with", "greenDarkenWith", "darken_lighten", &e.greenDarkenWith, {"none", "red", "blue"}, "Green = min(green, donor).");
  C("green_lighten_with", "greenLightenWith", "darken_lighten", &e.greenLightenWith, {"none", "red", "blue"}, "Green = max(green, donor).");
  C("blue_darken_with", "blueDarkenWith", "darken_lighten", &e.blueDarkenWith, {"none", "red", "green"}, "Blue = min(blue, donor).");
  C("blue_lighten_with", "blueLightenWith", "darken_lighten", &e.blueLightenWith, {"none", "red", "green"}, "Blue = max(blue, donor).");
  C("replace_red", "copyRedSource", "replace_channel", &e.replaceRed, {"none", "green", "blue"}, "Replace a destroyed red record with another channel.");
  C("replace_green", "copyGreenSource", "replace_channel", &e.replaceGreen, {"none", "red", "blue"}, "Replace a destroyed green record with another channel.");
  C("replace_blue", "copyBlueSource", "replace_channel", &e.replaceBlue, {"none", "red", "green"}, "Replace a destroyed blue record with another channel.");
  C("remove_channel", "channelRemovalMode", "remove_channel", &e.removeChannel,
    {"none", "red", "green", "blue", "all"}, "Set a channel to zero.");

  // --- Presets ------------------------------------------------------------------
  C("preset", "presetMode", "preset", &e.preset, presetChoices(),
    "Built-in manual starting point (global and per-channel values). Applied first; any option given on the command line then overrides it.");
  B("preset_tonal_only", "presetTonalOnly", "preset", &e.presetTonalOnly,
    "Apply only the tonal part of a preset (no blue darken-with).");

  // --- Matching -----------------------------------------------------------------
  F("match_mix", "referenceMix", "reference_match", &e.matchMix, 1, 0.0, 1.0,
    "Overall mix of the colour matches and the reference still match.");
  B("match_keep_others", "matchKeepOthers", "reference_match", &e.matchKeepOthers,
    "Sample up to eight other scene colours as anchors so a colour match stays on its own material.");

  // --- Diagnostics --------------------------------------------------------------
  C("view", "channelIsolation", "diagnostics", &e.view, viewChoices(),
    "Diagnostic picture instead of the result: one channel, before/after split, recoverability map, chroma difference x5, surviving-evidence matte, or the coverage of the colour matches. Never deliver a diagnostic view; luma prep and manual exposure are skipped.");
  F("split_position", "splitWipePos", "diagnostics", &e.splitPosition, 1, 0.0, 1.0,
    "Position of the before/after split (0 = left edge, 1 = right edge).");
  B("log_preview", "outputToCineon", "diagnostics", &e.logPreview,
    "Diagnostic log preview (value / (1 + value)) to look into over-range values. Not a Cineon conversion; never deliver it.");
  return r;
}

inline std::string fmtNum(double v) {
  std::ostringstream o;
  o.precision(6);
  o << v;
  return o.str();
}

inline std::string ctlValueJson(const Ctl &c) {
  if (c.kind == kCtlBool) return *c.b ? "true" : "false";
  if (c.kind == kCtlChoice) return "\"" + c.choices[static_cast<size_t>(*c.i)] + "\"";
  if (c.n == 1) return fmtNum(c.f[0]);
  std::string s = "[";
  for (int k = 0; k < c.n; ++k) s += (k ? ", " : "") + fmtNum(c.f[k]);
  return s + "]";
}

inline std::string ctlUsage(const Ctl &c) {
  if (c.kind == kCtlBool) return "on|off";
  if (c.kind == kCtlChoice) {
    std::string s;
    for (size_t k = 0; k < c.choices.size(); ++k) s += (k ? "|" : "") + c.choices[k];
    return s;
  }
  const std::string range = "<" + fmtNum(c.lo) + ".." + fmtNum(c.hi) + ">";
  if (c.n == 1) return range;
  return std::string(c.n == 2 ? "<a,b>" : "<r,g,b>") + " each " + range;
}

// Strict: a value outside the plug-in's range is an error, never clamped.
inline bool parseCtl(const Ctl &c, const std::string &value, std::string &err) {
  auto lower = [](std::string s) {
    for (char &ch : s) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return s;
  };
  const std::string lo = lower(value);
  if (c.kind == kCtlBool) {
    if (lo == "on" || lo == "true" || lo == "1" || lo == "yes") { *c.b = true; return true; }
    if (lo == "off" || lo == "false" || lo == "0" || lo == "no") { *c.b = false; return true; }
    err = "Invalid " + c.flag() + " (expected on or off): " + value;
    return false;
  }
  if (c.kind == kCtlChoice) {
    for (size_t k = 0; k < c.choices.size(); ++k) {
      if (c.choices[k] == lo) { *c.i = static_cast<int>(k); return true; }
    }
    err = "Invalid " + c.flag() + " (expected " + ctlUsage(c) + "): " + value;
    return false;
  }
  std::vector<float> vals;
  std::stringstream ss(value);
  std::string tok;
  while (std::getline(ss, tok, ',')) {
    try {
      size_t used = 0;
      const float v = std::stof(tok, &used);
      if (used != tok.size() || !std::isfinite(v)) throw 1;
      vals.push_back(v);
    } catch (...) {
      err = "Invalid number for " + c.flag() + ": " + value;
      return false;
    }
  }
  if (static_cast<int>(vals.size()) != c.n) {
    err = "Invalid " + c.flag() + " (expected " + ctlUsage(c) + "): " + value;
    return false;
  }
  for (float v : vals) {
    if (v < c.lo - 1e-9 || v > c.hi + 1e-9) {
      err = "Out of range for " + c.flag() + " (expected " + ctlUsage(c) + "): " + value;
      return false;
    }
  }
  for (int k = 0; k < c.n; ++k) c.f[k] = vals[static_cast<size_t>(k)];
  return true;
}

// Built-in presets, as FadedBalancerUnified::applyBuiltInPreset sets them.
// Only values the command line did not give are written.
inline void applyPreset(ExtOptions &e, const std::set<std::string> &given) {
  if (e.preset <= 0) return;
  auto set = [&](const char *key, float &dst, float v) {
    if (!given.count(key)) dst = v;
  };
  auto darken = [&]() {
    if (!e.presetTonalOnly && !given.count("blue_darken_with")) e.blueDarkenWith = 2;
  };
  switch (e.preset) {
    case 1:
      set("global_offset", e.globalOffset, 0.090f); set("global_gain", e.globalGain, 0.920f);
      set("red_gamma", e.redGamma, 0.437f); set("red_gain", e.redGain, 1.426f); darken(); break;
    case 2:
      set("global_offset", e.globalOffset, 0.035f);
      set("red_gamma", e.redGamma, 0.325f); set("red_gain", e.redGain, 1.269f); darken(); break;
    case 3:
      set("global_offset", e.globalOffset, 0.043f); set("global_gain", e.globalGain, 1.112f);
      set("red_gamma", e.redGamma, 0.212f); set("red_gain", e.redGain, 1.269f); darken(); break;
    case 4:
      set("global_gain", e.globalGain, 1.089f);
      set("red_gamma", e.redGamma, 0.280f); set("red_gain", e.redGain, 1.224f);
      set("blue_lift", e.blueLift, -0.050f); break;
    case 5:
      set("global_offset", e.globalOffset, 0.074f); set("global_gain", e.globalGain, 0.887f);
      set("red_offset", e.redOffset, -0.229f); set("red_lift", e.redLift, -0.500f);
      set("red_gamma", e.redGamma, 1.471f); set("red_gain", e.redGain, 3.000f);
      set("green_gain", e.greenGain, 0.954f); darken(); break;
    case 6:
      set("global_offset", e.globalOffset, 0.097f); set("global_gain", e.globalGain, 0.842f);
      set("red_gamma", e.redGamma, 0.325f); set("red_gain", e.redGain, 1.000f);
      set("blue_gain", e.blueGain, 1.067f); darken(); break;
    case 7:
      set("global_offset", e.globalOffset, -0.043f);
      set("red_gamma", e.redGamma, 0.617f); set("red_gain", e.redGain, 1.224f); break;
    case 8:
      set("global_offset", e.globalOffset, 0.120f); set("global_gain", e.globalGain, 0.864f);
      set("red_lift", e.redLift, 0.004f);
      set("red_gamma", e.redGamma, 0.235f); set("red_gain", e.redGain, 1.426f); darken(); break;
    case 9:
      set("global_offset", e.globalOffset, -0.167f); set("global_gain", e.globalGain, 1.067f);
      set("red_gamma", e.redGamma, 0.235f); set("red_gain", e.redGain, 1.629f);
      set("blue_lift", e.blueLift, -0.260f); set("blue_gain", e.blueGain, 1.179f); darken(); break;
    case 10:
      set("global_offset", e.globalOffset, 0.035f); set("global_gain", e.globalGain, 1.200f);
      set("blue_lift", e.blueLift, -0.080f); set("blue_gain", e.blueGain, 1.060f); darken(); break;
    default: break;
  }
}

// Copies the manual stages into the kernel parameters the GPU backends and
// the CPU reference below both read.
inline void fillManualStages(CliKernelParams &p, const ExtOptions &e) {
  p.rangeRecoveryMode = e.rangeMode;
  p.rangeRecoveryReference = e.rangeReference;
  p.rangeRecoveryDarkR = e.rangeDark[0]; p.rangeRecoveryDarkG = e.rangeDark[1]; p.rangeRecoveryDarkB = e.rangeDark[2];
  p.rangeRecoveryBrightR = e.rangeBright[0]; p.rangeRecoveryBrightG = e.rangeBright[1]; p.rangeRecoveryBrightB = e.rangeBright[2];
  p.rangeRecoveryStrength = e.rangeStrength;
  p.rangeRecoveryMaxGain = e.rangeMaxGain;
  p.fadeCorrection = e.fadeCorrection;
  p.globalOffset = e.globalOffset; p.globalShadows = e.globalLift;
  p.globalMidtones = e.globalGamma; p.globalHighlights = e.globalGain;
  p.redOffset = e.redOffset; p.redShadows = e.redLift; p.redMidtones = e.redGamma; p.redHighlights = e.redGain;
  p.greenOffset = e.greenOffset; p.greenShadows = e.greenLift; p.greenMidtones = e.greenGamma; p.greenHighlights = e.greenGain;
  p.blueOffset = e.blueOffset; p.blueShadows = e.blueLift; p.blueMidtones = e.blueGamma; p.blueHighlights = e.blueGain;
  p.preserveLuminance = e.preserveLuminance ? 1 : 0;
  p.redOutGreenIn = e.redFromGreen; p.redOutBlueIn = e.redFromBlue;
  p.greenOutRedIn = e.greenFromRed; p.greenOutBlueIn = e.greenFromBlue;
  p.blueOutRedIn = e.blueFromRed; p.blueOutGreenIn = e.blueFromGreen;
  p.redDarkenWith = e.redDarkenWith; p.redLightenWith = e.redLightenWith;
  p.greenDarkenWith = e.greenDarkenWith; p.greenLightenWith = e.greenLightenWith;
  p.blueDarkenWith = e.blueDarkenWith; p.blueLightenWith = e.blueLightenWith;
  p.copyRedSource = e.replaceRed; p.copyGreenSource = e.replaceGreen; p.copyBlueSource = e.replaceBlue;
  p.channelRemovalMode = e.removeChannel;
  p.channelIsolation = (e.view >= 1 && e.view <= 7) ? e.view : 0;
  p.mixingShadowsStrength = e.mixShadows;
  p.mixingHighlightsStrength = e.mixHighlights;
  p.donorLuminanceAdjust = e.donorLuminance;
  p.outputToCineon = e.logPreview ? 1 : 0;
  p.splitWipePos = e.splitPosition;
}

// Which manual stages do anything. A stage left at its default is skipped on
// the CPU so an automatic-only render keeps its exact earlier values.
struct StageFlags {
  bool range = false, global = false, fade = false, channel = false;
  bool mixer = false, minmax = false, replace = false, removal = false;
  bool view = false, logPreview = false;
  bool any() const {
    return range || global || fade || channel || mixer || minmax || replace ||
           removal || view || logPreview;
  }
};

inline StageFlags stageFlags(const CliKernelParams &p) {
  auto off = [](float v, float id) { return std::abs(v - id) <= 1e-9f; };
  StageFlags f;
  f.range = p.rangeRecoveryMode != 0;
  f.global = !(off(p.globalOffset, 0) && off(p.globalShadows, 0) && off(p.globalMidtones, 1) &&
               off(p.globalHighlights, 1));
  f.fade = p.fadeCorrection > 0.0f;
  f.channel = !(off(p.redOffset, 0) && off(p.redShadows, 0) && off(p.redMidtones, 1) && off(p.redHighlights, 1) &&
                off(p.greenOffset, 0) && off(p.greenShadows, 0) && off(p.greenMidtones, 1) && off(p.greenHighlights, 1) &&
                off(p.blueOffset, 0) && off(p.blueShadows, 0) && off(p.blueMidtones, 1) && off(p.blueHighlights, 1));
  f.mixer = !(off(p.redOutGreenIn, 0) && off(p.redOutBlueIn, 0) && off(p.greenOutRedIn, 0) &&
              off(p.greenOutBlueIn, 0) && off(p.blueOutRedIn, 0) && off(p.blueOutGreenIn, 0));
  f.minmax = p.redDarkenWith || p.redLightenWith || p.greenDarkenWith || p.greenLightenWith ||
             p.blueDarkenWith || p.blueLightenWith;
  f.replace = p.copyRedSource || p.copyGreenSource || p.copyBlueSource;
  f.removal = p.channelRemovalMode != 0;
  f.view = p.channelIsolation != 0;
  f.logPreview = p.outputToCineon != 0;
  return f;
}

inline std::vector<std::string> activeStageNames(const StageFlags &f) {
  std::vector<std::string> out;
  if (f.range) out.push_back("two_point_recovery");
  if (f.global) out.push_back("global");
  if (f.fade) out.push_back("fade_correction");
  if (f.channel) out.push_back("per_channel");
  if (f.mixer) out.push_back("channel_mixer");
  if (f.minmax) out.push_back("darken_lighten");
  if (f.replace) out.push_back("replace_channel");
  if (f.removal) out.push_back("remove_channel");
  return out;
}

namespace stage {

inline float signedPow(float value, float exponent) {
  if (!std::isfinite(value) || !std::isfinite(exponent) || std::abs(exponent - 1.0f) <= 1e-7f)
    return value;
  float magnitude = std::pow(std::abs(value), exponent);
  if (!std::isfinite(magnitude)) return value;
  return value < 0.0f ? -magnitude : magnitude;
}

inline float channelValue(float r, float g, float b, int channel) {
  return channel == 0 ? r : (channel == 1 ? g : b);
}

inline float referenceValue(const CliKernelParams &p, float r, float g, float b, int channel) {
  int explicitChannel = p.rangeRecoveryReference - 1;
  if (explicitChannel >= 0 && explicitChannel <= 2 && explicitChannel != channel)
    return channelValue(r, g, b, explicitChannel);
  if (channel == 0) return 0.5f * (g + b);
  if (channel == 1) return 0.5f * (r + b);
  return 0.5f * (r + g);
}

inline int targetChannel(const CliKernelParams &p, bool brightReady) {
  if (p.rangeRecoveryMode >= 2 && p.rangeRecoveryMode <= 4) return p.rangeRecoveryMode - 2;
  if (p.rangeRecoveryMode != 1) return -1;
  float scores[3] = {0.0f, 0.0f, 0.0f};
  const float dark[3] = {p.rangeRecoveryDarkR, p.rangeRecoveryDarkG, p.rangeRecoveryDarkB};
  const float bright[3] = {p.rangeRecoveryBrightR, p.rangeRecoveryBrightG, p.rangeRecoveryBrightB};
  for (int channel = 0; channel < 3; ++channel) {
    int peerA = channel == 0 ? 1 : 0;
    int peerB = channel == 2 ? 1 : 2;
    if (channel == 1) peerB = 2;
    if (!brightReady) {
      float peerMin = std::min(dark[peerA], dark[peerB]);
      float peerMax = std::max(dark[peerA], dark[peerB]);
      scores[channel] = std::max(0.0f, std::max(peerMin - dark[channel], dark[channel] - peerMax));
      continue;
    }
    float span[3] = {bright[0] - dark[0], bright[1] - dark[1], bright[2] - dark[2]};
    float referenceSpan = referenceValue(p, bright[0], bright[1], bright[2], channel) -
                          referenceValue(p, dark[0], dark[1], dark[2], channel);
    if (span[channel] <= 1e-6f || referenceSpan <= 1e-6f) continue;
    float spanMargin = (std::min(span[peerA], span[peerB]) - span[channel]) / referenceSpan;
    float darkMargin = (std::min(dark[peerA], dark[peerB]) - dark[channel]) / referenceSpan;
    float brightMargin = (std::min(bright[peerA], bright[peerB]) - bright[channel]) / referenceSpan;
    scores[channel] = std::max(0.0f, std::max(spanMargin, std::min(darkMargin, brightMargin)));
  }
  const float threshold = 0.02f;
  const float margin = 1e-6f;
  for (int channel = 0; channel < 3; ++channel) {
    if (scores[channel] > threshold && scores[channel] > scores[(channel + 1) % 3] + margin &&
        scores[channel] > scores[(channel + 2) % 3] + margin)
      return channel;
  }
  return -1;
}

inline void rangeRecovery(const CliKernelParams &p, float &r, float &g, float &b) {
  if (p.rangeRecoveryMode == 0 || p.rangeRecoveryStrength <= 0.0f ||
      !std::isfinite(p.rangeRecoveryStrength) || !std::isfinite(p.rangeRecoveryMaxGain))
    return;
  const float dark[3] = {p.rangeRecoveryDarkR, p.rangeRecoveryDarkG, p.rangeRecoveryDarkB};
  const float bright[3] = {p.rangeRecoveryBrightR, p.rangeRecoveryBrightG, p.rangeRecoveryBrightB};
  for (int i = 0; i < 3; ++i) {
    if (!std::isfinite(dark[i]) || !std::isfinite(bright[i])) return;
  }
  float darkDistance = std::max(std::abs(dark[0]), std::max(std::abs(dark[1]), std::abs(dark[2])));
  if (darkDistance <= 1e-6f) return;
  float brightDistance = std::max(std::abs(bright[0] - 1.0f),
      std::max(std::abs(bright[1] - 1.0f), std::abs(bright[2] - 1.0f)));
  bool brightReady = brightDistance > 1e-6f;
  if (brightReady && (bright[0] <= dark[0] + 1e-6f || bright[1] <= dark[1] + 1e-6f ||
                      bright[2] <= dark[2] + 1e-6f))
    return;
  int channel = targetChannel(p, brightReady);
  if (channel < 0) return;
  float input = channelValue(r, g, b, channel);
  float targetBlack = dark[channel];
  float referenceBlack = referenceValue(p, dark[0], dark[1], dark[2], channel);
  float darkOffset = referenceBlack - targetBlack;
  float mapped = input + darkOffset;
  if (brightReady) {
    float targetWhite = bright[channel];
    float referenceWhite = referenceValue(p, bright[0], bright[1], bright[2], channel);
    float targetSpan = targetWhite + darkOffset - referenceBlack;
    float referenceSpan = referenceWhite - referenceBlack;
    if (targetSpan <= 1e-6f || referenceSpan <= 1e-6f) return;
    float rawGain = referenceSpan / targetSpan;
    if (!std::isfinite(rawGain) || rawGain <= 0.0f) return;
    float gain = std::min(rawGain, std::max(1.0f, std::min(p.rangeRecoveryMaxGain, 8.0f)));
    mapped = referenceBlack + (mapped - referenceBlack) * gain;
  }
  float strength = std::max(0.0f, std::min(p.rangeRecoveryStrength, 1.0f));
  float output = input + strength * (mapped - input);
  if (!std::isfinite(output) && std::isfinite(input)) return;
  if (channel == 0) r = output;
  else if (channel == 1) g = output;
  else b = output;
}

// Why the two-point recovery would do nothing with these values; empty when
// it will act. The stage itself stays silent (as in the plug-in), so the
// command line refuses instead of rendering an unchanged picture.
inline std::string rangeRecoveryProblem(const CliKernelParams &p, int *channelOut = nullptr) {
  if (p.rangeRecoveryMode == 0) return "";
  const float dark[3] = {p.rangeRecoveryDarkR, p.rangeRecoveryDarkG, p.rangeRecoveryDarkB};
  const float bright[3] = {p.rangeRecoveryBrightR, p.rangeRecoveryBrightG, p.rangeRecoveryBrightB};
  if (p.rangeRecoveryStrength <= 0.0f) return "recovery strength is 0";
  if (std::max(std::abs(dark[0]), std::max(std::abs(dark[1]), std::abs(dark[2]))) <= 1e-6f)
    return "the dark neutral is black (0,0,0); pick a dark grey that still has signal";
  const bool brightReady = std::max(std::abs(bright[0] - 1.0f),
      std::max(std::abs(bright[1] - 1.0f), std::abs(bright[2] - 1.0f))) > 1e-6f;
  if (brightReady && (bright[0] <= dark[0] + 1e-6f || bright[1] <= dark[1] + 1e-6f ||
                      bright[2] <= dark[2] + 1e-6f))
    return "the bright neutral must be brighter than the dark neutral in every channel";
  const int channel = targetChannel(p, brightReady);
  if (channel < 0)
    return "auto found no single channel that lost range between these neutrals; name one with --recovery-target red|green|blue";
  if (channelOut) *channelOut = channel;
  if (brightReady) {
    const float referenceBlack = referenceValue(p, dark[0], dark[1], dark[2], channel);
    const float darkOffset = referenceBlack - dark[channel];
    const float targetSpan = bright[channel] + darkOffset - referenceBlack;
    const float referenceSpan = referenceValue(p, bright[0], bright[1], bright[2], channel) - referenceBlack;
    if (targetSpan <= 1e-6f || referenceSpan <= 1e-6f)
      return "the neutrals give no usable range in the reference channel";
  }
  return "";
}

inline void lggo(float &r, float &g, float &b, float oR, float oG, float oB, float sR,
                 float sG, float sB, float mR, float mG, float mB, float hR, float hG, float hB) {
  r += oR; g += oG; b += oB;
  r += sR; g += sG; b += sB;
  r = signedPow(r, 1.0f / mR);
  g = signedPow(g, 1.0f / mG);
  b = signedPow(b, 1.0f / mB);
  r *= hR; g *= hG; b *= hB;
}

inline void fadeCorrection(float &r, float &g, float &b, float fade) {
  if (!(fade > 0.0f) || !std::isfinite(fade)) return;
  float amount = std::max(0.0f, std::min(fade, 1.0f));
  float luma = r * 0.2126f + g * 0.7152f + b * 0.0722f;
  float boundedLuma = std::max(0.0f, std::min(luma, 1.0f));
  float boundedContrast = boundedLuma * boundedLuma * (3.0f - 2.0f * boundedLuma);
  float finalLuma = luma + (boundedContrast - boundedLuma) * amount;
  float satScale = 1.0f + amount * amount;
  float newR = luma + (r - luma) * satScale;
  float newG = luma + (g - luma) * satScale;
  float newB = luma + (b - luma) * satScale;
  float newLuma = newR * 0.2126f + newG * 0.7152f + newB * 0.0722f;
  if (std::abs(newLuma) > 1e-9f) {
    float lumaScale = finalLuma / newLuma;
    r = newR * lumaScale;
    g = newG * lumaScale;
    b = newB * lumaScale;
  }
}

inline float tonalMask(const CliKernelParams &p, float r, float g, float b) {
  float luma = r * 0.2126f + g * 0.7152f + b * 0.0722f;
  float bounded = std::max(0.0f, std::min(luma, 1.0f));
  float highlight = bounded * bounded;
  return std::max(0.0f, std::min(1.0f, (1.0f - highlight) * p.mixingShadowsStrength +
                                           highlight * p.mixingHighlightsStrength));
}

inline float logPreview(float value) {
  if (std::isnan(value) || value <= 0.0f) return 0.0f;
  if (std::isinf(value)) return 1.0f;
  return 1.0f - 1.0f / (1.0f + value);
}

inline void inspection(const CliKernelParams &p, float &r, float &g, float &b, float origR,
                       float origG, float origB, int localX, int fullWidth) {
  using fbdensity::effectiveDensityGain;
  using fbdensity::smoothstep01;
  const int mode = p.channelIsolation;
  if (mode == 1) {
    g = b = r;
  } else if (mode == 2) {
    r = b = g;
  } else if (mode == 3) {
    r = g = b;
  } else if (mode == 4) {
    float pos = std::max(0.0f, std::min(p.splitWipePos, 1.0f));
    int splitX = static_cast<int>(pos * static_cast<float>(fullWidth));
    if (std::abs(localX - splitX) <= 1) {
      r = g = b = 0.85f;
    } else if (localX < splitX) {
      r = origR; g = origG; b = origB;
    }
  } else if (mode == 5 || mode == 7) {
    float origLuma = origR * 0.2126f + origG * 0.7152f + origB * 0.0722f;
    float lumaRel = smoothstep01(0.01f, 0.14f, std::max(0.0f, origLuma));
    float maxChan = std::max(origR, std::max(origG, origB));
    float clipRel = 1.0f - smoothstep01(0.95f, 1.05f, maxChan);
    float minHealth = std::max(0.0f, std::min(1.0f, std::min(p.dyeHealthR, std::min(p.dyeHealthG, p.dyeHealthB))));
    float rec = std::max(0.0f, std::min(p.dyeRecoveryAmount, 1.5f));
    float guard = std::max(0.0f, std::min(p.shadowNoiseGuard, 1.0f));
    float gR = effectiveDensityGain(p.densityGainR, rec, guard, p.workflowMode);
    float gG = effectiveDensityGain(p.densityGainG, rec, guard, p.workflowMode);
    float gB = effectiveDensityGain(p.densityGainB, rec, guard, p.workflowMode);
    float maxEffGain = std::max(gR, std::max(gG, gB));
    float gainRel = std::max(0.15f, std::min(1.0f, 1.0f / std::max(1.0f, 0.5f * (maxEffGain + 1.0f))));
    float rgSpread = std::abs(origR - origG) / std::max(0.08f, std::abs(origLuma));
    float evidence = std::max(0.0f, std::min(1.0f,
        lumaRel * clipRel * (0.55f * minHealth + 0.45f * gainRel) *
        (0.75f + 0.25f * std::min(1.0f, rgSpread * 2.5f))));
    if (mode == 7) {
      r = g = b = evidence;
    } else {
      float hR, hG, hB;
      if (lumaRel < 0.25f) {
        hR = 0.12f; hG = 0.24f; hB = 0.65f;
      } else if (clipRel < 0.25f) {
        hR = 0.95f; hG = 0.25f; hB = 0.85f;
      } else if (evidence < 0.40f) {
        float t = evidence / 0.40f;
        hR = 0.88f; hG = 0.18f + 0.50f * t; hB = 0.18f - 0.04f * t;
      } else if (evidence < 0.72f) {
        float t = (evidence - 0.40f) / 0.32f;
        hR = 0.92f - 0.78f * t; hG = 0.68f + 0.10f * t; hB = 0.14f + 0.34f * t;
      } else {
        hR = 0.14f; hG = 0.78f; hB = 0.48f;
      }
      float baseLuma = std::max(0.0f, std::min(origLuma, 1.0f));
      r = baseLuma * 0.35f + hR * 0.65f;
      g = baseLuma * 0.35f + hG * 0.65f;
      b = baseLuma * 0.35f + hB * 0.65f;
    }
  } else if (mode == 6) {
    float origLuma = origR * 0.2126f + origG * 0.7152f + origB * 0.0722f;
    float curLuma = r * 0.2126f + g * 0.7152f + b * 0.0722f;
    r = 0.5f + ((r - curLuma) - (origR - origLuma)) * 5.0f;
    g = 0.5f + ((g - curLuma) - (origG - origLuma)) * 5.0f;
    b = 0.5f + ((b - curLuma) - (origB - origLuma)) * 5.0f;
  }
}

}  // namespace stage

// Stages between balance and the exact-luminance / matching stages, in the
// plug-in's order: two-point recovery, global, fade correction, per channel
// (optional preserve luminance), matrix mixer, darken/lighten, replace, remove.
inline void applyOfxStagesCpu(const CliKernelParams &p, const StageFlags &f,
                              float &r, float &g, float &b) {
  if (f.range) stage::rangeRecovery(p, r, g, b);
  if (f.global)
    stage::lggo(r, g, b, p.globalOffset, p.globalOffset, p.globalOffset,
                p.globalShadows, p.globalShadows, p.globalShadows,
                p.globalMidtones, p.globalMidtones, p.globalMidtones,
                p.globalHighlights, p.globalHighlights, p.globalHighlights);
  if (f.fade) stage::fadeCorrection(r, g, b, p.fadeCorrection);
  if (f.channel) {
    const float preChannelLuma = r * 0.2126f + g * 0.7152f + b * 0.0722f;
    stage::lggo(r, g, b, p.redOffset, p.greenOffset, p.blueOffset,
                p.redShadows, p.greenShadows, p.blueShadows,
                p.redMidtones, p.greenMidtones, p.blueMidtones,
                p.redHighlights, p.greenHighlights, p.blueHighlights);
    if (p.preserveLuminance) {
      float luma = r * 0.2126f + g * 0.7152f + b * 0.0722f;
      if (std::abs(luma) > 1e-9f) {
        float scale = preChannelLuma / luma;
        r *= scale; g *= scale; b *= scale;
      }
    }
  }
  if (f.mixer) {
    const float mask = stage::tonalMask(p, r, g, b);
    float newR = r + (g * p.redOutGreenIn + b * p.redOutBlueIn) * p.donorLuminanceAdjust;
    float newG = g + (r * p.greenOutRedIn + b * p.greenOutBlueIn) * p.donorLuminanceAdjust;
    float newB = b + (r * p.blueOutRedIn + g * p.blueOutGreenIn) * p.donorLuminanceAdjust;
    r += (newR - r) * mask;
    g += (newG - g) * mask;
    b += (newB - b) * mask;
  }
  if (f.minmax) {
    const float mask = stage::tonalMask(p, r, g, b);
    const float origR = r, origG = g, origB = b;
    float mixR = r, mixG = g, mixB = b;
    const float donorR = r * p.donorLuminanceAdjust;
    const float donorG = g * p.donorLuminanceAdjust;
    const float donorB = b * p.donorLuminanceAdjust;
    if (p.redDarkenWith == 1) mixR = std::min(mixR, donorG);
    else if (p.redDarkenWith == 2) mixR = std::min(mixR, donorB);
    if (p.redLightenWith == 1) mixR = std::max(mixR, donorG);
    else if (p.redLightenWith == 2) mixR = std::max(mixR, donorB);
    if (p.greenDarkenWith == 1) mixG = std::min(mixG, donorR);
    else if (p.greenDarkenWith == 2) mixG = std::min(mixG, donorB);
    if (p.greenLightenWith == 1) mixG = std::max(mixG, donorR);
    else if (p.greenLightenWith == 2) mixG = std::max(mixG, donorB);
    if (p.blueDarkenWith == 1) mixB = std::min(mixB, donorR);
    else if (p.blueDarkenWith == 2) mixB = std::min(mixB, donorG);
    if (p.blueLightenWith == 1) mixB = std::max(mixB, donorR);
    else if (p.blueLightenWith == 2) mixB = std::max(mixB, donorG);
    r = origR * (1.0f - mask) + mixR * mask;
    g = origG * (1.0f - mask) + mixG * mask;
    b = origB * (1.0f - mask) + mixB * mask;
  }
  if (f.replace) {
    float nr = r, ng = g, nb = b;
    if (p.copyRedSource == 1) nr = g;
    else if (p.copyRedSource == 2) nr = b;
    if (p.copyGreenSource == 1) ng = r;
    else if (p.copyGreenSource == 2) ng = b;
    if (p.copyBlueSource == 1) nb = r;
    else if (p.copyBlueSource == 2) nb = g;
    r = nr; g = ng; b = nb;
  }
  if (f.removal) {
    if (p.channelRemovalMode == 1 || p.channelRemovalMode == 4) r = 0.0f;
    if (p.channelRemovalMode == 2 || p.channelRemovalMode == 4) g = 0.0f;
    if (p.channelRemovalMode == 3 || p.channelRemovalMode == 4) b = 0.0f;
  }
}

}  // namespace fbcli

#endif  // FADED_BALANCER_CLI_CONTROLS_H

// Faded Balancer Pro - optical-density auto-unfade core.
//
// Host-neutral code shared by the OFX plug-in and the offline verification
// harness: the CPU density stage, the per-frame sample gatherer and the
// three-point (white / mid / black) neutral-spine solver. The GPU kernels in
// this folder mirror applyDensityUnfade() and densityCurve() exactly.
#ifndef FADED_BALANCER_DENSITY_SOLVER_H
#define FADED_BALANCER_DENSITY_SOLVER_H

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <sstream>
#include <string>
#include <vector>

#include "FadedBalancerMatch.h"

namespace fbdensity {

// Density units spanned by the normalized midtone curve. Fixed so the kernels
// need no extra parameter; the solver pins white, mid and black exactly for
// any real span by solving gain and curvature together.
constexpr float kCurveSpan = 1.0f;

// Regularization weight on log(curvature) in the ladder fit.
constexpr double kCurvaturePrior = 0.01;

inline float intensityToDensity(float value) {
  const float eps = 1e-4f;
  const float invLn10 = 0.4342944819f;
  if (!std::isfinite(value)) return 0.0f;
  if (value > eps) return -std::log10(value);
  return 4.0f - (value - eps) * (invLn10 / eps);
}

inline float densityToIntensity(float density) {
  const float eps = 1e-4f;
  const float ln10 = 2.302585093f;
  if (!std::isfinite(density)) return 0.0f;
  if (density < 4.0f) {
    float val = std::pow(10.0f, -density);
    return std::isfinite(val) ? val : 0.0f;
  }
  return eps - (density - 4.0f) * (eps * ln10);
}

inline float smoothstep01(float edge0, float edge1, float x) {
  float span = edge1 - edge0;
  if (span <= 1e-7f) return x >= edge1 ? 1.0f : 0.0f;
  float t = std::max(0.0f, std::min((x - edge0) / span, 1.0f));
  return t * t * (3.0f - 2.0f * t);
}

// Midtone curvature on normalized density u (0 = white anchor, 1 = one
// kCurveSpan denser). Schlick bias curve: endpoints fixed, value at u = 0.5 is
// 0.5^gamma, finite slopes at both ends, linear (monotone) extension outside
// [0, 1] so super-whites, negatives and deep blacks pass through unclipped.
// gamma = 1 is the identity.
inline float densityCurve(float u, float gamma) {
  if (!std::isfinite(u)) return u;
  float gm = std::max(0.4f, std::min(gamma, 2.5f));
  if (std::abs(gm - 1.0f) <= 1e-6f) return u;
  float k1 = std::pow(2.0f, gm) - 1.0f;  // = k + 1, always > 0
  float k = k1 - 1.0f;
  if (u < 0.0f) return u / k1;
  if (u > 1.0f) return 1.0f + (u - 1.0f) * k1;
  return u / (k * (1.0f - u) + 1.0f);
}

inline float effectiveDensityGain(float solvedGain, float dyeRecoveryAmount,
                                  float shadowNoiseGuard, int workflowMode) {
  float g = std::isfinite(solvedGain) ? std::max(0.25f, solvedGain) : 1.0f;
  float rec = std::max(0.0f, std::min(dyeRecoveryAmount, 1.5f));
  float scaled = 1.0f + (g - 1.0f) * rec;
  float guard = std::max(0.0f, std::min(shadowNoiseGuard, 1.0f));
  float maxCap = 6.0f - 3.8f * guard;
  if (workflowMode == 1) maxCap = std::min(maxCap, 2.2f);
  return std::max(0.25f, std::min(scaled, maxCap));
}

struct UnfadeSettings {
  int workflowMode = 0;
  float strength = 1.0f;
  float neutrality = 1.0f;
  float recovery = 1.0f;
  float guard = 0.5f;
  float base[3] = {0.0f, 0.0f, 0.0f};
  float gain[3] = {1.0f, 1.0f, 1.0f};
  float gamma[3] = {1.0f, 1.0f, 1.0f};
  float anchor[3] = {0.15f, 0.15f, 0.15f};
  float crosstalk = 0.0f;
  // Tone balance curve (Auto Balance default). When on, it replaces the
  // legacy base / gain / curvature / crosstalk curve above, which stays for
  // projects saved before it existed.
  ToneBalance tone = {0, 0.0f, 2.0f, 3.0f, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f},
                      {0.0f, 0.0f, 0.0f, 0.0f, 0.0f}};
  // Neutral Black & White, applied after the density stage (balance first).
  NeutralEndpoints endpoints = {0, {0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f}};
};

inline bool isIdentity(const UnfadeSettings &s) {
  if (s.tone.on) return false;
  for (int c = 0; c < 3; ++c) {
    if (std::abs(s.base[c]) > 1e-6f || std::abs(s.gain[c] - 1.0f) > 1e-6f ||
        std::abs(s.gamma[c] - 1.0f) > 1e-6f)
      return false;
  }
  return std::abs(s.crosstalk) <= 1e-6f;
}

inline void unmixCrosstalk(const float d1[3], float k, float d2[3]) {
  d2[0] = d1[0];
  d2[1] = d1[1];
  d2[2] = d1[2];
  if (k > 1e-6f) {
    d2[0] = (d1[0] - k * (0.30f * d1[1] + 0.05f * d1[2])) / (1.0f - k * 0.35f);
    d2[1] = (d1[1] - k * (0.45f * d1[0] + 0.25f * d1[2])) / (1.0f - k * 0.70f);
    d2[2] = (d1[2] - k * (0.10f * d1[0] + 0.65f * d1[1])) / (1.0f - k * 0.75f);
  }
}

inline float crosstalkStrength(float crosstalk, float recovery) {
  float rec = std::max(0.0f, std::min(recovery, 1.5f));
  return std::max(0.0f, std::min(crosstalk, 1.0f)) * std::min(rec, 1.25f) * 0.12f;
}

// The optical-density auto-unfade stage (CPU reference for every backend).
inline void applyDensityUnfade(const UnfadeSettings &s, float &r, float &g,
                               float &b) {
  if (s.workflowMode == 2) return;
  if (!std::isfinite(s.strength)) return;
  float strength = std::max(0.0f, std::min(s.strength, 1.0f));
  if (strength <= 1e-6f) return;
  if (isIdentity(s)) return;

  float neutrality = std::max(0.0f, std::min(s.neutrality, 1.0f));
  float rec = std::max(0.0f, std::min(s.recovery, 1.5f));
  float guard = std::max(0.0f, std::min(s.guard, 1.0f));

  float t[3];
  if (s.tone.on) {
    const MatchPixel d = applyToneBalance(&s.tone, intensityToDensity(r),
                                          intensityToDensity(g),
                                          intensityToDensity(b));
    t[0] = densityToIntensity(d.r);
    t[1] = densityToIntensity(d.g);
    t[2] = densityToIntensity(d.b);
  } else {
    float d1[3] = {intensityToDensity(r) - s.base[0],
                   intensityToDensity(g) - s.base[1],
                   intensityToDensity(b) - s.base[2]};
    float d2[3];
    unmixCrosstalk(d1, crosstalkStrength(s.crosstalk, rec), d2);
    for (int c = 0; c < 3; ++c) {
      float gc = effectiveDensityGain(s.gain[c], rec, guard, s.workflowMode);
      if (s.workflowMode == 1 && c == 2) gc = std::min(gc, 1.85f);
      float gm = std::max(0.4f, std::min(s.gamma[c], 2.5f));
      float u = (d2[c] - s.anchor[c]) * gc / kCurveSpan;
      float d3 = s.anchor[c] + kCurveSpan * densityCurve(u, gm);
      t[c] = densityToIntensity(d3);
    }
  }

  float origLuma = r * 0.2126f + g * 0.7152f + b * 0.0722f;

  if (s.workflowMode == 1) {
    float rgSrc = r - g;
    float rgOut = t[0] - t[1];
    float litWeight = smoothstep01(0.06f, 0.20f, origLuma);
    if (litWeight > 0.0f && std::abs(rgSrc) > 0.04f && (rgSrc * rgOut < 0.0f)) {
      float deltaRG = -0.5f * rgOut * litWeight;
      t[0] += 0.5f * deltaRG;
      t[1] -= 0.5f * deltaRG;
    }
  }

  // Shadow & noise guard: near black, pull the corrected colour toward its
  // own luminance so the faded-channel grain and any leftover veil vanish and
  // blacks stay clean instead of falling back to the stained source.
  float floorThreshold = 0.015f + 0.105f * guard;
  float shadowWeight = smoothstep01(0.0f, floorThreshold, std::max(0.0f, origLuma));
  float desat = std::min(1.0f, 2.0f * guard) * (1.0f - shadowWeight);
  if (desat > 0.0f) {
    float tY = t[0] * 0.2126f + t[1] * 0.7152f + t[2] * 0.0722f;
    for (int c = 0; c < 3; ++c) t[c] += (tY - t[c]) * desat;
  }

  // Blend the cast correction at the solved luminance. Interpolating the
  // fitted base independently of the gain can blow out highlights.
  if (neutrality < 1.0f) {
    float shiftY = .2126f*t[0] + .7152f*t[1] + .0722f*t[2] - origLuma;
    float source[3] = {r, g, b};
    for (int c=0; c<3; ++c)
      t[c] += (1.0f-neutrality) * (source[c] + shiftY - t[c]);
  }
  float outR = r + (t[0] - r) * strength;
  float outG = g + (t[1] - g) * strength;
  float outB = b + (t[2] - b) * strength;
  if (!std::isfinite(outR) || !std::isfinite(outG) || !std::isfinite(outB))
    return;
  r = outR;
  g = outG;
  b = outB;
}

// The full balance stage the kernels run before targeted matching: density
// unfade, then Neutral Black & White.
inline void applyBalance(const UnfadeSettings &s, float &r, float &g,
                         float &b) {
  applyDensityUnfade(s, r, g, b);
  const MatchPixel p = applyNeutralEndpoints(&s.endpoints, r, g, b);
  r = p.r;
  g = p.g;
  b = p.b;
}

// ---------------------------------------------------------------------------
// Sample gathering
// ---------------------------------------------------------------------------

struct Sample {
  float r, g, b;
  float dR, dG, dB;
};

struct NoiseAccumulator {
  double sum[3] = {0.0, 0.0, 0.0};
  size_t count = 0;
};

// Samples one frame inside its detected active picture box. `read(x, y, px)`
// fills px[4] (RGBA, alpha 1 for RGB) and returns false for unreadable pixels.
template <class ReadPixel>
inline bool gatherFrameSamples(ReadPixel read, int x1, int y1, int x2, int y2,
                               bool hasAlpha, size_t budget,
                               std::vector<Sample> &samples,
                               NoiseAccumulator &noise) {
  const int width = x2 - x1;
  const int height = y2 - y1;
  if (width <= 0 || height <= 0) return false;

  auto lumaAt = [&](int x, int y, double &lum) -> bool {
    float px[4];
    if (!read(x, y, px)) return false;
    lum = px[0] * 0.2126 + px[1] * 0.7152 + px[2] * 0.0722;
    return std::isfinite(lum);
  };

  // Active picture box: skip letterbox / pillarbox bars and lifted-base gate
  // borders so they cannot skew the density quantiles. Use a two-pass crop
  // (outer pillarboxes first, then letterboxes inside the active X span, then
  // refine both) so a 4:3 scan with faded film-base letterbox bars placed in a
  // 16:9 pillarboxed timeline does not fail row variance on the pillarbox step.
  const int baseMarginX = (width >= 128) ? static_cast<int>(width * 0.04) : 0;
  const int baseMarginY = (height >= 128) ? static_cast<int>(height * 0.04) : 0;
  int xStart = baseMarginX, xEnd = width - baseMarginX;
  int yStart = baseMarginY, yEnd = height - baseMarginY;
  if (width >= 128 && height >= 128) {
    const int maxCropY = static_cast<int>(height * 0.28);
    const int maxCropX = static_cast<int>(width * 0.28);
    auto isBorderLine = [&](bool row, int at, int spanStart, int spanEnd) -> bool {
      double sum = 0.0, sum2 = 0.0;
      int cnt = 0;
      const int span = std::max(1, spanEnd - spanStart);
      if (row) {
        const int xs = std::max(1, span / 64);
        for (int x = x1 + spanStart; x < x1 + spanEnd; x += xs) {
          double lum;
          if (!lumaAt(x, at, lum)) continue;
          sum += lum; sum2 += lum * lum; cnt++;
        }
      } else {
        const int ys = std::max(1, span / 64);
        for (int y = y1 + spanStart; y < y1 + spanEnd; y += ys) {
          double lum;
          if (!lumaAt(at, y, lum)) continue;
          sum += lum; sum2 += lum * lum; cnt++;
        }
      }
      if (cnt < 8) return true;
      double mean = sum / cnt;
      double var = std::max(0.0, sum2 / cnt - mean * mean);
      return (mean < 0.025) || (var < 0.0005 && mean < 0.16);
    };
    for (int pass = 0; pass < 2; ++pass) {
      while (xStart < maxCropX && isBorderLine(false, x1 + xStart, yStart, yEnd)) xStart += 4;
      while (width - xEnd < maxCropX && isBorderLine(false, x1 + xEnd - 1, yStart, yEnd)) xEnd -= 4;
      while (yStart < maxCropY && isBorderLine(true, y1 + yStart, xStart, xEnd)) yStart += 4;
      while (height - yEnd < maxCropY && isBorderLine(true, y1 + yEnd - 1, xStart, xEnd)) yEnd -= 4;
    }
    xStart = std::min(xStart + std::max(2, width / 50), width / 3);
    xEnd = std::max(xEnd - std::max(2, width / 50), (2 * width) / 3);
    yStart = std::min(yStart + std::max(2, height / 50), height / 3);
    yEnd = std::max(yEnd - std::max(2, height / 50), (2 * height) / 3);
  }
  xStart += x1; xEnd += x1; yStart += y1; yEnd += y1;
  const double area = static_cast<double>(std::max(1, xEnd - xStart)) *
                      static_cast<double>(std::max(1, yEnd - yStart));
  const int step = std::max(1, static_cast<int>(
      std::ceil(std::sqrt(area / static_cast<double>(std::max<size_t>(1, budget))))));

  for (int y = yStart; y < yEnd; y += step) {
    for (int x = xStart; x < xEnd; x += step) {
      float px[4];
      if (!read(x, y, px)) continue;
      if (!std::isfinite(px[0]) || !std::isfinite(px[1]) || !std::isfinite(px[2]))
        continue;
      if (hasAlpha && (!std::isfinite(px[3]) || px[3] <= 1e-4f)) continue;
      const float maxC = std::max(px[0], std::max(px[1], px[2]));
      const float minC = std::min(px[0], std::min(px[1], px[2]));
      const float pxLuma = px[0] * 0.2126f + px[1] * 0.7152f + px[2] * 0.0722f;
      // Skip near-black, white-clipped, and single-channel zero-clipped pixels
      // (a zero-clipped channel hits -log10(eps) ~= 4.0 and corrupts density
      // spans on saturated shadows or overscan film borders).
      if (maxC <= 0.025f || pxLuma <= 0.020f || minC <= 0.002f || minC >= 0.990f)
        continue;

      Sample sp;
      sp.r = px[0]; sp.g = px[1]; sp.b = px[2];
      sp.dR = intensityToDensity(px[0]);
      sp.dG = intensityToDensity(px[1]);
      sp.dB = intensityToDensity(px[2]);
      samples.push_back(sp);

      if (x + 1 < xEnd && maxC > 0.05f && maxC < 0.90f) {
        float npx[4];
        if (read(x + 1, y, npx) && std::isfinite(npx[0]) &&
            std::isfinite(npx[1]) && std::isfinite(npx[2])) {
          float gDiff = std::abs(npx[1] - px[1]);
          if (gDiff < 0.025f) {
            noise.sum[0] += std::abs(npx[0] - px[0]);
            noise.sum[1] += gDiff;
            noise.sum[2] += std::abs(npx[2] - px[2]);
            noise.count++;
          }
        }
      }
    }
  }
  return true;
}

// ---------------------------------------------------------------------------
// Solver
// ---------------------------------------------------------------------------

struct SolverInputs {
  int workflowMode = 0;   // 0 Restore, 1 Pre-Balance for ML, 2 Manual
  int archetype = 0;      // 0 Auto, 1 Eastman pink, 2 Magenta-cyan, 3 Two-strip
  double shadowGuard = 0.5;
  double recovery = 1.0;  // current Dye / Color Recovery (crosstalk strength)
  bool hasNeutralHint = false;            // Neutral pick 1 (source colour)
  double neutralHint[3] = {0.0, 0.0, 0.0};
  bool hasPick2 = false;                  // Neutral pick 2 (source colour)
  double pick2[3] = {0.0, 0.0, 0.0};
  int framesSampled = 0;
  // Tone balance curve (default). False solves the legacy curve only.
  bool toneCurve = true;
  float chromaLimit = 3.0f;               // colour stretch limit, 0 = off
};

struct EndpointSolution {
  NeutralEndpoints endpoints = {0, {0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f}};
  bool blackTrusted = false;
  bool whiteTrusted = false;
  std::string note = "Neutral Black & White: not measured";
};

struct SolverResult {
  bool detected = false;
  bool alreadyBalanced = false;
  bool oneColorScene = false;
  bool oppositeCastGuarded = false;
  int framesSampled = 0;
  int anchorChannel = 1;
  double baseOffset[3] = {0.0, 0.0, 0.0};
  double dyeGain[3] = {1.0, 1.0, 1.0};
  double midGamma[3] = {1.0, 1.0, 1.0};
  double anchorDensity[3] = {0.15, 0.15, 0.15};
  double crosstalk = 0.0;
  double dyeHealth[3] = {1.0, 1.0, 1.0};
  double confidence = 0.0;
  size_t neutralSamples = 0;
  std::string statusMessage = "Analysis could not read the current frame";
  std::string healthMessage = "Not analyzed";
  EndpointSolution endpoints;
  // Tone balance solution (on when the tone curve was solved).
  ToneBalance tone = {0, 0.0f, 2.0f, 3.0f, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f},
                      {0.0f, 0.0f, 0.0f, 0.0f, 0.0f}};
};

inline float quantileOf(std::vector<float> &vals, double q) {
  if (vals.empty()) return 0.0f;
  size_t idx = static_cast<size_t>(
      std::max(0.0, std::min(1.0, q)) * static_cast<double>(vals.size() - 1));
  std::nth_element(vals.begin(), vals.begin() + idx, vals.end());
  return vals[idx];
}

// ---------------------------------------------------------------------------
// Tone balance helpers (shared with the plug-in and the tests)
// ---------------------------------------------------------------------------

constexpr int kToneCount = 5;
constexpr float kToneScale = 100.0f;      // slider units per density unit
constexpr float kToneMinSlope = 0.15f;
constexpr float kToneMaxSlope = 12.0f;
constexpr double kPickSigma = 0.3;        // pick reach in green density

// Neutral red (k = 0) or blue (k = 1) density offset from green at tone j.
inline float toneOffset(const ToneBalance &t, int k, int j) {
  return (t.tint[j] + (k == 0 ? t.warm[j] : -t.warm[j])) / kToneScale;
}

// Inverse of the slider mapping: warm = (oR - oB) / 2, tint = (oR + oB) / 2.
inline void setToneOffsets(ToneBalance &t, int j, float oR, float oB) {
  t.warm[j] = 0.5f * (oR - oB) * kToneScale;
  t.tint[j] = 0.5f * (oR + oB) * kToneScale;
}

inline float toneLevel(const ToneBalance &t, int j) {
  return t.white + (t.black - t.white) * 0.25f * static_cast<float>(j);
}

// Knot positions exactly as the kernel builds them (slope clamp included).
inline void toneKnots(const ToneBalance &t, int k, float y[kToneCount],
                      float x[kToneCount]) {
  for (int j = 0; j < kToneCount; ++j) {
    y[j] = toneLevel(t, j);
    x[j] = y[j] + toneOffset(t, k, j);
  }
  for (int j = 1; j < kToneCount; ++j) {
    float dy = y[j] - y[j - 1];
    x[j] = std::max(x[j - 1] + dy / kToneMaxSlope,
                    std::min(x[j], x[j - 1] + dy / kToneMinSlope));
  }
}

// Store the effective knots back so the sliders show what the kernel does.
inline void normalizeTone(ToneBalance &t) {
  if (!(t.black - t.white > 1e-3f)) return;
  float y[kToneCount], xr[kToneCount], xb[kToneCount];
  toneKnots(t, 0, y, xr);
  toneKnots(t, 1, y, xb);
  for (int j = 0; j < kToneCount; ++j) setToneOffsets(t, j, xr[j] - y[j], xb[j] - y[j]);
}

// Channel density a neutral has at green density v (the curve's inverse).
inline float toneNeutralAt(const ToneBalance &t, int k, float v) {
  float y[kToneCount], x[kToneCount];
  toneKnots(t, k, y, x);
  // Beyond the measured white and black the curve runs parallel to green.
  if (v <= y[0]) return x[0] + (v - y[0]);
  if (v >= y[kToneCount - 1]) return x[kToneCount - 1] + (v - y[kToneCount - 1]);
  int j = 1;
  while (j < kToneCount - 1 && v > y[j]) ++j;
  float sl = (y[j] - y[j - 1]) / std::max(1e-5f, x[j] - x[j - 1]);
  return x[j - 1] + (v - y[j - 1]) / sl;
}

// Five evenly spaced tones between the ladder's white (row 0) and black (row
// n - 1), read off the measured neutral ladder with green as the axis. Green
// is the identity, so whatever tone curve the anchor dye implied is not kept.
// On low-key night shots whose brightest measured neutral sits deep in the
// midtones (g[0] > 0.20) with a faded dye below green, extrapolating parallel
// to green below g[0] predicts negative density and crushes sparse highlights
// green; extend the bright end down toward specular white along the measured
// positive dye slope so highlights stay neutral.
//
// `clearest` (optional) is each record's clearest density in the analysed
// frames (a low quantile). A faded record can bottom out above green's
// clearest density (red that never gets clearer than its stained base). The
// extension must not predict a neutral clearer than any pixel in the frame
// reaches in that record, or the print's own near-white (titles, practicals,
// skies) is pushed away from neutral. When the slope would overshoot, the
// white knot moves to green's clearest density and takes the record's
// clearest density there, so the clearest part of the print stays neutral.
inline ToneBalance toneFromLadder(const double ladder[][3], int n,
                                  const double *clearest = nullptr) {
  ToneBalance t = {1, 0.0f, 2.0f, 3.0f, {0, 0, 0, 0, 0}, {0, 0, 0, 0, 0}};
  std::vector<double> g(n);
  std::vector<double> lr(n), lb(n);
  for (int i = 0; i < n; ++i) {
    g[i] = i ? std::max(ladder[i][1], g[i - 1] + 1e-3) : ladder[0][1];
    lr[i] = ladder[i][0];
    lb[i] = ladder[i][2];
  }
  if (n >= 2 && g[0] > 0.20 &&
      (lr[0] < g[0] - 0.06 || lb[0] < g[0] - 0.06)) {
    const double gExt = 0.05;
    const double gSpan = std::max(0.10, g[n - 1] - g[0]);
    const double sR = std::max(0.15, std::min(1.0, (lr[n - 1] - lr[0]) / gSpan));
    const double sB = std::max(0.15, std::min(1.0, (lb[n - 1] - lb[0]) / gSpan));
    double rExt = std::max(0.0, lr[0] - sR * (g[0] - gExt));
    double bExt = std::max(0.0, lb[0] - sB * (g[0] - gExt));
    if (lr[0] < g[0]) rExt = std::min(rExt, gExt);
    if (lb[0] < g[0]) bExt = std::min(bExt, gExt);
    double gKnot = gExt;
    if (clearest && std::isfinite(clearest[0]) && std::isfinite(clearest[1]) &&
        std::isfinite(clearest[2]) && clearest[1] < g[0] - 0.02) {
      const double gW = std::max(gExt, clearest[1]);
      const double u = (gW - gExt) / std::max(1e-6, g[0] - gExt);
      const double rW = rExt + u * (lr[0] - rExt);
      const double bW = bExt + u * (lb[0] - bExt);
      const bool rOver = rW < clearest[0] - 0.005 && clearest[0] < lr[0];
      const bool bOver = bW < clearest[2] - 0.005 && clearest[2] < lb[0];
      if (rOver || bOver) {
        gKnot = gW;
        rExt = rOver ? clearest[0] : rW;
        bExt = bOver ? clearest[2] : bW;
      }
    }
    g.insert(g.begin(), gKnot);
    lr.insert(lr.begin(), rExt);
    lb.insert(lb.begin(), bExt);
  }
  const int m = static_cast<int>(g.size());
  t.white = static_cast<float>(g[0]);
  t.black = static_cast<float>(g[m - 1]);
  for (int j = 0; j < kToneCount; ++j) {
    double y = g[0] + (g[m - 1] - g[0]) * j / 4.0;
    int i = 1;
    while (i < m - 1 && y > g[i]) ++i;
    double u = (y - g[i - 1]) / std::max(1e-6, g[i] - g[i - 1]);
    double xr = lr[i - 1] + u * (lr[i] - lr[i - 1]);
    double xb = lb[i - 1] + u * (lb[i] - lb[i - 1]);
    setToneOffsets(t, j, static_cast<float>(xr - y), static_cast<float>(xb - y));
  }
  normalizeTone(t);
  return t;
}

// Neutral picks: bend each curve locally so every picked source colour lands
// exactly on neutral. Tones far from a pick (Gaussian, kPickSigma in green
// density) barely move.
inline void pinTonePicks(ToneBalance &t, const double picks[][3], int count) {
  if (count <= 0 || !(t.black - t.white > 1e-3f)) return;
  for (int it = 0; it < 12; ++it) {
    for (int p = 0; p < count; ++p) {
      float h[3];
      for (int c = 0; c < 3; ++c) h[c] = intensityToDensity(static_cast<float>(picks[p][c]));
      double w[kToneCount];
      for (int j = 0; j < kToneCount; ++j) {
        double z = (toneLevel(t, j) - h[1]) / kPickSigma;
        w[j] = std::exp(-0.5 * z * z);
      }
      float delta[2];
      for (int k = 0; k < 2; ++k) delta[k] = h[k == 0 ? 0 : 2] - toneNeutralAt(t, k, h[1]);
      for (int j = 0; j < kToneCount; ++j)
        setToneOffsets(t, j, toneOffset(t, 0, j) + delta[0] * float(w[j]) * 0.7f,
                       toneOffset(t, 1, j) + delta[1] * float(w[j]) * 0.7f);
      normalizeTone(t);
    }
  }
}

// How differently two balance solutions render the same samples: the largest
// per-band median CIELAB a*b* distance (shadows L 3-30, mids 30-65, highs
// 65-99). Pixel values are treated as sRGB-encoded display values, which is
// how the threshold was calibrated against graded references.
inline float labFromEncoded(float v) {
  v = std::max(0.0f, std::min(v, 1.0f));
  return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f);
}
inline void encodedToLab(float r, float g, float b, float lab[3]) {
  float R = labFromEncoded(r), G = labFromEncoded(g), B = labFromEncoded(b);
  float X = (0.4124f * R + 0.3576f * G + 0.1805f * B) / 0.95047f;
  float Y = 0.2126f * R + 0.7152f * G + 0.0722f * B;
  float Z = (0.0193f * R + 0.1192f * G + 0.9505f * B) / 1.08883f;
  auto f = [](float v) { return v > 0.008856f ? std::cbrt(v) : 7.787f * v + 16.0f / 116.0f; };
  float fx = f(X), fy = f(Y), fz = f(Z);
  lab[0] = 116.0f * fy - 16.0f;
  lab[1] = 500.0f * (fx - fy);
  lab[2] = 200.0f * (fy - fz);
}
inline float solutionDisagreement(const std::vector<Sample> &samples,
                                  const UnfadeSettings &a,
                                  const UnfadeSettings &b) {
  std::vector<float> band[3];
  const size_t stride = std::max<size_t>(1, samples.size() / 6000);
  for (size_t i = 0; i < samples.size(); i += stride) {
    float ra = samples[i].r, ga = samples[i].g, ba = samples[i].b;
    float rb = ra, gb = ga, bb = ba;
    applyBalance(a, ra, ga, ba);
    applyBalance(b, rb, gb, bb);
    if (std::max(ra, std::max(ga, ba)) > 1.2f || std::max(rb, std::max(gb, bb)) > 1.2f) continue;
    float la[3], lb[3];
    encodedToLab(ra, ga, ba, la);
    encodedToLab(rb, gb, bb, lb);
    float L = 0.5f * (la[0] + lb[0]);
    int k = L > 3.0f && L < 30.0f ? 0 : (L >= 30.0f && L < 65.0f ? 1 : (L >= 65.0f && L < 99.0f ? 2 : -1));
    if (k < 0) continue;
    band[k].push_back(std::hypot(la[1] - lb[1], la[2] - lb[2]));
  }
  float worst = 0.0f;
  for (auto &v : band)
    if (v.size() >= 100) worst = std::max(worst, quantileOf(v, 0.5));
  return worst;
}

// Fit one channel's gain and midtone curvature so its neutral-spine tone
// ladder (density above the aligned white, x) lands on the anchor dye's
// ladder (y). Weighted least squares in density over the whole ladder keeps
// white, mids and black neutral together instead of pinning three points and
// letting the tones between them drift.
inline void fitGainAndCurve(const double *x, const double *y, const double *w,
                            int n, double gainCap, double &gainOut,
                            double &gammaOut) {
  gainOut = 1.0;
  gammaOut = 1.0;
  const double N = kCurveSpan;
  auto cost = [&](double gn, double gm) {
    double e = 0.0;
    for (int i = 0; i < n; ++i) {
      double v = N * densityCurve(static_cast<float>(gn * x[i] / N),
                                  static_cast<float>(gm)) - y[i];
      e += w[i] * v * v;
    }
    // Curvature prior: a nearly-lost dye record cannot be trusted to dictate
    // an extreme bend, so strong curvature has to be earned by the data.
    const double lg = std::log(gm);
    return e + kCurvaturePrior * lg * lg;
  };
  const double gLo = std::log(0.55), gHi = std::log(std::max(0.56, gainCap));
  const double mLo = std::log(0.4), mHi = std::log(2.5);
  double bestG = 1.0, bestM = 1.0, best = cost(1.0, 1.0);
  const int gs = 80, ms = 80;
  for (int i = 0; i <= gs; ++i) {
    double gn = std::exp(gLo + (gHi - gLo) * i / gs);
    for (int j = 0; j <= ms; ++j) {
      double gm = std::exp(mLo + (mHi - mLo) * j / ms);
      double e = cost(gn, gm);
      if (e < best) { best = e; bestG = gn; bestM = gm; }
    }
  }
  // Local refinement in log space.
  double dg = (gHi - gLo) / gs, dm = (mHi - mLo) / ms;
  for (int pass = 0; pass < 4; ++pass) {
    double cg = std::log(bestG), cm = std::log(bestM);
    for (int i = -4; i <= 4; ++i) {
      for (int j = -4; j <= 4; ++j) {
        double lg = std::max(gLo, std::min(gHi, cg + dg * i / 4.0));
        double lm = std::max(mLo, std::min(mHi, cm + dm * j / 4.0));
        double e = cost(std::exp(lg), std::exp(lm));
        if (e < best) { best = e; bestG = std::exp(lg); bestM = std::exp(lm); }
      }
    }
    dg /= 4.0;
    dm /= 4.0;
  }
  gainOut = bestG;
  gammaOut = bestM;
}

inline SolverResult solveOpticalDensity(std::vector<Sample> &samples,
                                        const NoiseAccumulator &noise,
                                        const SolverInputs &in) {
  SolverResult result;
  result.framesSampled = in.framesSampled;
  if (samples.size() < 256) {
    result.statusMessage = "Not enough usable non-black pixels for density analysis";
    result.healthMessage = "Insufficient samples";
    return result;
  }
  const int workflowMode = in.workflowMode;
  const int archetype = in.archetype;
  // Any neutral pick forces a solve past the fail-closed guards.
  const bool hasNeutralHint = in.hasNeutralHint || in.hasPick2;
  const bool toneCurve = in.toneCurve;
  double picks[2][3];
  int pickCount = 0;
  if (in.hasNeutralHint) {
    for (int c = 0; c < 3; ++c) picks[pickCount][c] = in.neutralHint[c];
    pickCount++;
  }
  if (in.hasPick2) {
    for (int c = 0; c < 3; ++c) picks[pickCount][c] = in.pick2[c];
    pickCount++;
  }

  // Cast-invariant standardization per channel: z = (D - median) / scale.
  // Using max(IQR, 0.526 * (q90 - q10)) keeps affine dye-fading scale ratios
  // intact on moderate plateaus. On strongly skewed dark-dominant or
  // bright-dominant frames (>68% of the density span on one side of the
  // median, e.g. night exteriors with practical lights or dark interiors with
  // bright shirts/windows), switch the spine and ladder to range-normalized
  // coordinates (D - q01) / (q99 - q01) and equal-tone slices so 1-15% real
  // highlights are not drowned by 85-95% shadow pixels.
  float medD[3], iqrD[3], q01D[3], q99D[3], rangeD[3];
  for (int c = 0; c < 3; ++c) {
    std::vector<float> col;
    col.reserve(samples.size());
    for (const auto &s : samples) col.push_back(c == 0 ? s.dR : (c == 1 ? s.dG : s.dB));
    float q01 = quantileOf(col, 0.01);
    float q10 = quantileOf(col, 0.10);
    float q25 = quantileOf(col, 0.25);
    float q50 = quantileOf(col, 0.50);
    float q75 = quantileOf(col, 0.75);
    float q90 = quantileOf(col, 0.90);
    float q99 = quantileOf(col, 0.99);
    q01D[c] = q01;
    q99D[c] = q99;
    rangeD[c] = std::max(0.05f, q99 - q01);
    medD[c] = q50;
    iqrD[c] = std::max(0.03f, std::max(q75 - q25, 0.526f * (q90 - q10)));
  }
  const float gSpan99 = q99D[1] - q01D[1];
  const float gSkew = (gSpan99 > 0.05f) ? (medD[1] - q01D[1]) / gSpan99 : 0.5f;
  const bool skewedTone = (gSpan99 >= 0.30f) && (gSkew > 0.68f || gSkew < 0.32f);

  // Neutral spine: pixels whose standardized densities agree on all three
  // records. Affine dye fading cancels out on achromatic surfaces.
  struct SpineSample { float tone; float dR, dG, dB; };
  std::vector<SpineSample> spine;
  spine.reserve(samples.size() / 2);
  size_t lowChromaSpreadCount = 0;
  std::vector<float> rgAll, ybAll;
  rgAll.reserve(samples.size());
  ybAll.reserve(samples.size());
  for (const auto &s : samples) {
    float zR, zG, zB, zSpread;
    if (skewedTone) {
      zR = (s.dR - q01D[0]) / rangeD[0];
      zG = (s.dG - q01D[1]) / rangeD[1];
      zB = (s.dB - q01D[2]) / rangeD[2];
      zSpread = std::max(zR, std::max(zG, zB)) - std::min(zR, std::min(zG, zB));
      if (zSpread <= 0.14f) spine.push_back({(zR + zG + zB) / 3.0f, s.dR, s.dG, s.dB});
      if (zSpread <= 0.19f) lowChromaSpreadCount++;
    } else {
      zR = (s.dR - medD[0]) / iqrD[0];
      zG = (s.dG - medD[1]) / iqrD[1];
      zB = (s.dB - medD[2]) / iqrD[2];
      zSpread = std::max(zR, std::max(zG, zB)) - std::min(zR, std::min(zG, zB));
      if (zSpread <= 0.40f) spine.push_back({(zR + zG + zB) / 3.0f, s.dR, s.dG, s.dB});
      if (zSpread <= 0.55f) lowChromaSpreadCount++;
    }
    float luma = std::max(0.08f, s.r * 0.2126f + s.g * 0.7152f + s.b * 0.0722f);
    rgAll.push_back((s.r - s.g) / luma);
    ybAll.push_back((0.5f * (s.r + s.g) - s.b) / luma);
  }

  // One-colour-scene guard. Use max(IQR, 0.526*(q90-q10)) so a bright sky or
  // dark ground covering 60-80% of the frame does not hide the foreground's
  // colour diversity.
  const float rgQ10 = quantileOf(rgAll, 0.10);
  const float rgQ25 = quantileOf(rgAll, 0.25);
  const float rgQ50 = quantileOf(rgAll, 0.50);
  const float rgQ75 = quantileOf(rgAll, 0.75);
  const float rgQ90 = quantileOf(rgAll, 0.90);
  const float ybQ10 = quantileOf(ybAll, 0.10);
  const float ybQ25 = quantileOf(ybAll, 0.25);
  const float ybQ50 = quantileOf(ybAll, 0.50);
  const float ybQ75 = quantileOf(ybAll, 0.75);
  const float ybQ90 = quantileOf(ybAll, 0.90);
  const double hueDiversity =
      static_cast<double>(std::max(rgQ75 - rgQ25, 0.526f * (rgQ90 - rgQ10))) +
      static_cast<double>(std::max(ybQ75 - ybQ25, 0.526f * (ybQ90 - ybQ10)));
  const double rawCastMag = std::hypot(static_cast<double>(rgQ50), static_cast<double>(ybQ50));
  if (!hasNeutralHint && hueDiversity < 0.09 && rawCastMag > 0.14 &&
      static_cast<double>(lowChromaSpreadCount) / static_cast<double>(samples.size()) > 0.82) {
    result.oneColorScene = true;
  }

  if (spine.size() < 128) {
    spine.clear();
    for (const auto &s : samples) {
      float zR = skewedTone ? (s.dR - q01D[0]) / rangeD[0] : (s.dR - medD[0]) / iqrD[0];
      float zG = skewedTone ? (s.dG - q01D[1]) / rangeD[1] : (s.dG - medD[1]) / iqrD[1];
      float zB = skewedTone ? (s.dB - q01D[2]) / rangeD[2] : (s.dB - medD[2]) / iqrD[2];
      spine.push_back({(zR + zG + zB) / 3.0f, s.dR, s.dG, s.dB});
    }
  }
  std::sort(spine.begin(), spine.end(),
            [](const SpineSample &a, const SpineSample &b) { return a.tone < b.tone; });

  auto spineBand = [&](double loFrac, double hiFrac, double outD[3]) {
    size_t b = static_cast<size_t>(loFrac * static_cast<double>(spine.size()));
    size_t e = std::max(b + 1, static_cast<size_t>(hiFrac * static_cast<double>(spine.size())));
    e = std::min(e, spine.size());
    b = std::min(b, e - 1);
    std::vector<float> ch[3];
    for (int c = 0; c < 3; ++c) ch[c].reserve(e - b);
    for (size_t i = b; i < e; ++i) {
      ch[0].push_back(spine[i].dR);
      ch[1].push_back(spine[i].dG);
      ch[2].push_back(spine[i].dB);
    }
    for (int c = 0; c < 3; ++c) outD[c] = quantileOf(ch[c], 0.50);
  };

  auto spineAtTone = [&](float tc, float halfW, double outD[3]) {
    auto itLo = std::lower_bound(spine.begin(), spine.end(), tc - halfW,
                                 [](const SpineSample &a, float v) { return a.tone < v; });
    auto itHi = std::upper_bound(spine.begin(), spine.end(), tc + halfW,
                                 [](float v, const SpineSample &a) { return v < a.tone; });
    size_t b = static_cast<size_t>(itLo - spine.begin());
    size_t e = static_cast<size_t>(itHi - spine.begin());
    if (e - b < 8) {
      size_t mid = static_cast<size_t>(
          std::lower_bound(spine.begin(), spine.end(), tc,
                           [](const SpineSample &a, float v) { return a.tone < v; }) -
          spine.begin());
      b = mid > 8 ? mid - 8 : 0;
      e = std::min(spine.size(), b + 16);
      if (e > b && e - b < 16 && e == spine.size()) b = e > 16 ? e - 16 : 0;
    }
    std::vector<float> ch[3];
    for (int c = 0; c < 3; ++c) ch[c].reserve(e - b);
    for (size_t i = b; i < e; ++i) {
      ch[0].push_back(spine[i].dR);
      ch[1].push_back(spine[i].dG);
      ch[2].push_back(spine[i].dB);
    }
    for (int c = 0; c < 3; ++c) outD[c] = quantileOf(ch[c], 0.50);
  };

  // Solve ladder: true white, nine interior tones and true black of the
  // neutral spine.
  static constexpr int kLadder = 11;  // static: MSVC treats lambda-captured locals as non-constant
  const double ladderLo[kLadder] = {0.01, 0.075, 0.175, 0.275, 0.375, 0.475,
                                    0.575, 0.675, 0.775, 0.875, 0.95};
  const double ladderHi[kLadder] = {0.05, 0.125, 0.225, 0.325, 0.425, 0.525,
                                    0.625, 0.725, 0.825, 0.925, 0.99};
  // White is pinned by the base offset; mid and black dominate the fit, the
  // interior tones keep the curve from drifting between them.
  const double ladderW[kLadder] = {0.0, 0.5, 0.5, 0.5, 0.5, 10.0,
                                   0.5, 0.5, 0.5, 0.5, 4.0};
  double ladder[kLadder][3];
  double dBright[3], dCMid[3], dDark[3];
  if (skewedTone && spine.size() >= 32) {
    const float tLo = spine[static_cast<size_t>(0.002 * static_cast<double>(spine.size() - 1))].tone;
    const float tHi = spine[static_cast<size_t>(0.995 * static_cast<double>(spine.size() - 1))].tone;
    const float hw = std::max(0.03f, (tHi - tLo) / 14.0f);
    for (int i = 0; i < kLadder; ++i)
      spineAtTone(tLo + (tHi - tLo) * (static_cast<float>(i) / static_cast<float>(kLadder - 1)),
                  hw, ladder[i]);
    for (int c = 0; c < 3; ++c) {
      dBright[c] = ladder[1][c];
      dCMid[c] = ladder[5][c];
      dDark[c] = ladder[9][c];
    }
  } else {
    for (int i = 0; i < kLadder; ++i) spineBand(ladderLo[i], ladderHi[i], ladder[i]);
    // Wider classification bands (anchor choice, health and fail-closed tests).
    spineBand(0.08, 0.22, dBright);
    spineBand(0.42, 0.58, dCMid);
    spineBand(0.78, 0.92, dDark);
  }
  const double *dWhite = ladder[0];

  double span[3];
  for (int c = 0; c < 3; ++c) span[c] = std::max(0.05, dDark[c] - dBright[c]);
  // On frames dominated (>75%) by a uniform sky, wall, or dark ground, the
  // 8-22% and 78-92% rank bands can both fall inside the background plateau
  // even when real subject detail spans the 2-8% and 92-98% tails.
  double maxCoreSpan = std::max(span[0], std::max(span[1], span[2]));
  if (maxCoreSpan < 0.20) {
    double dBrightWide[3], dDarkWide[3];
    spineBand(0.02, 0.08, dBrightWide);
    spineBand(0.92, 0.98, dDarkWide);
    double wideSpan[3];
    for (int c = 0; c < 3; ++c) wideSpan[c] = std::max(0.05, dDarkWide[c] - dBrightWide[c]);
    double maxWideSpan = std::max(wideSpan[0], std::max(wideSpan[1], wideSpan[2]));
    if (maxWideSpan >= 0.22) {
      for (int c = 0; c < 3; ++c) {
        dBright[c] = dBrightWide[c];
        dDark[c] = dDarkWide[c];
        span[c] = wideSpan[c];
        dCMid[c] = 0.5 * (dBrightWide[c] + dDarkWide[c]);
      }
    }
  }

  // Anchor: healthiest surviving dye. Magenta (G) is the most stable record,
  // so prefer it when it is close to the widest span.
  int anchor = 1;
  if (archetype == 1) {
    anchor = (span[1] >= 0.72 * std::max(span[0], span[2])) ? 1
             : (span[0] >= span[2] ? 0 : 2);
  } else if (archetype == 2) {
    anchor = (span[1] >= 0.82 * span[0]) ? 1 : 0;
  } else if (archetype == 3) {
    anchor = (span[1] >= 0.82 * std::max(span[0], span[2])) ? 1
             : (span[0] >= span[2] ? 0 : 2);
  } else {
    // Auto: the magenta record is the reference unless it has truly
    // collapsed. Low-key and one-hued shots make raw spans unreliable, and
    // anchoring on the yellow record there swings faces neon green.
    double maxSpan = std::max(span[0], std::max(span[1], span[2]));
    if (span[1] >= 0.45 * maxSpan) anchor = 1;
    else if (span[2] >= 0.85 * maxSpan) anchor = 2;
    else {
      anchor = 0;
      if (span[1] > span[anchor]) anchor = 1;
      if (span[2] > span[anchor]) anchor = 2;
    }
  }
  result.anchorChannel = anchor;
  const double refSpan = span[anchor];
  const double refBright = dBright[anchor];
  const double refMid = dCMid[anchor];

  // Per-channel noise relative to the anchor.
  double snrFactor[3] = {1.0, 1.0, 1.0};
  if (noise.count >= 64) {
    double meanNoise[3];
    for (int c = 0; c < 3; ++c)
      meanNoise[c] = std::max(1e-4, noise.sum[c] / static_cast<double>(noise.count));
    const double refNoise = std::max(0.002, meanNoise[anchor]);
    for (int c = 0; c < 3; ++c) {
      double noiseRatio = meanNoise[c] / refNoise;
      snrFactor[c] = std::max(0.35, std::min(1.0, 1.35 / std::max(1.0, noiseRatio)));
    }
  }
  for (int c = 0; c < 3; ++c)
    result.dyeHealth[c] = std::max(0.05, std::min(1.0, (span[c] / refSpan) * snrFactor[c]));

  // Low-key warm-skin / balanced-shadow guard.
  const double darkNeutralSpread =
      std::max(dDark[0], std::max(dDark[1], dDark[2])) -
      std::min(dDark[0], std::min(dDark[1], dDark[2]));
  const double maxSpanAll = std::max(span[0], std::max(span[1], span[2]));
  const bool warmHighlightsOnly =
      !hasNeutralHint && archetype == 0 && maxSpanAll >= 0.30 &&
      (darkNeutralSpread < 0.14) &&
      (std::abs(dBright[1] - dBright[2]) < 0.08) && (dBright[0] < dBright[1]) &&
      (std::abs(rgQ50) < 0.22) && (std::abs(ybQ50) < 0.18);

  double maxBaseDiff = 0.0, maxLogGain = 0.0, maxMidDiff = 0.0;
  for (int c = 0; c < 3; ++c) {
    maxBaseDiff = std::max(maxBaseDiff, std::abs(dBright[c] - refBright));
    maxLogGain = std::max(maxLogGain, std::abs(std::log(refSpan / span[c])));
    maxMidDiff = std::max(maxMidDiff, std::abs(dCMid[c] - refMid));
  }
  if (warmHighlightsOnly ||
      (!hasNeutralHint && maxBaseDiff < 0.04 && maxLogGain < 0.07 && maxMidDiff < 0.04)) {
    result.alreadyBalanced = true;
    result.detected = false;
    result.neutralSamples = spine.size();
    std::ostringstream st;
    st << "Frame appears already balanced (" << result.framesSampled
       << (result.framesSampled == 1 ? " frame)" : " frames)");
    result.statusMessage = st.str();
    result.healthMessage = "Cyan(R) 95%+ | Magenta(G) 95%+ | Yellow(B) 95%+ | Balanced";
    return result;
  }

  // Healthy-print guard: when every dye record keeps most of the anchor's
  // range and the true white carries no stain, there is no fade to undo.
  // Well-preserved prints (dye transfer, Kodachrome, healthy Eastman) and
  // deliberately graded scenes would otherwise be pulled toward neutral.
  {
    double minHealth = std::min(result.dyeHealth[0],
                                std::min(result.dyeHealth[1], result.dyeHealth[2]));
    double maxStain = 0.0;
    for (int c = 0; c < 3; ++c)
      maxStain = std::max(maxStain, std::abs(dWhite[c] - dWhite[anchor]));
    if (!hasNeutralHint && archetype == 0 && minHealth >= 0.85 && maxStain < 0.05) {
      result.alreadyBalanced = true;
      result.detected = false;
      result.neutralSamples = spine.size();
      std::ostringstream st;
      st << "No dye fade detected: all dye records healthy, no base stain ("
         << result.framesSampled << (result.framesSampled == 1 ? " frame)" : " frames)")
         << " - pick an archetype or Neutral Hint to force";
      result.statusMessage = st.str();
      std::ostringstream health;
      health << "Cyan(R) " << static_cast<int>(std::round(result.dyeHealth[0] * 100.0)) << "% | "
             << "Magenta(G) " << static_cast<int>(std::round(result.dyeHealth[1] * 100.0)) << "% | "
             << "Yellow(B) " << static_cast<int>(std::round(result.dyeHealth[2] * 100.0))
             << "% | Left untouched";
      result.healthMessage = health.str();
      return result;
    }
  }

  // Implausible-fade guard: the magenta dye (G record) is the most stable in
  // chromogenic prints, so a frame whose red record is the healthiest and
  // whose magenta record looks weakest is red-dominant lighting or a
  // deliberate look (sunsets, practicals), not a fade. Fail closed in Auto;
  // an explicit archetype or a Neutral Hint still forces a solve.
  if (!hasNeutralHint && archetype == 0 && span[0] >= span[2] &&
      span[1] < 0.80 * span[0]) {
    result.detected = false;
    result.neutralSamples = spine.size();
    std::ostringstream st;
    st << "Not a dye fade: red-dominant lighting, magenta record weaker than cyan ("
       << result.framesSampled << (result.framesSampled == 1 ? " frame)" : " frames)")
       << " - pick an archetype or Neutral Hint to force";
    result.statusMessage = st.str();
    std::ostringstream health;
    health << "Cyan(R) " << static_cast<int>(std::round(result.dyeHealth[0] * 100.0)) << "% | "
           << "Magenta(G) " << static_cast<int>(std::round(result.dyeHealth[1] * 100.0)) << "% | "
           << "Yellow(B) " << static_cast<int>(std::round(result.dyeHealth[2] * 100.0))
           << "% | Left untouched";
    result.healthMessage = health.str();
    return result;
  }

  // Flat frames (title cards on a white ground, logos, near-black shots)
  // carry too little tonal range to fit dye gain or curvature. A bright flat
  // frame still has a trustworthy white, so only the stain base is removed;
  // a dark flat frame fails closed.
  if (!hasNeutralHint && maxSpanAll < 0.15) {
    result.neutralSamples = spine.size();
    std::ostringstream st;
    if (std::min(dWhite[0], std::min(dWhite[1], dWhite[2])) < 0.35) {
      for (int c = 0; c < 3; ++c) {
        result.baseOffset[c] = dWhite[c] - dWhite[anchor];
        result.dyeGain[c] = 1.0;
        result.midGamma[c] = 1.0;
        result.anchorDensity[c] = dWhite[anchor];
      }
      result.crosstalk = 0.0;
      if (toneCurve) {
        // Base-only correction as a tone balance: constant offsets.
        result.tone.on = 1;
        result.tone.white = static_cast<float>(dWhite[1]);
        result.tone.black = static_cast<float>(dWhite[1] + 1.0);
        result.tone.limit = in.chromaLimit;
        for (int j = 0; j < kToneCount; ++j)
          setToneOffsets(result.tone, j, static_cast<float>(dWhite[0] - dWhite[1]),
                         static_cast<float>(dWhite[2] - dWhite[1]));
        pinTonePicks(result.tone, picks, pickCount);
      }
      result.detected = true;
      result.confidence = 0.5;
      st << "White-point unfade only: flat frame (" << result.framesSampled
         << (result.framesSampled == 1 ? " frame)" : " frames)")
         << " - analyze a fuller frame of the shot for dye recovery";
    } else {
      st << "Too little tonal range to solve (" << result.framesSampled
         << (result.framesSampled == 1 ? " frame)" : " frames)")
         << " - analyze a fuller frame of the shot";
    }
    result.statusMessage = st.str();
    result.healthMessage = "Not enough tonal range for dye health";
    return result;
  }

  // Crosstalk prior (archetype guided).
  double worstHealth = std::min(result.dyeHealth[0],
                                std::min(result.dyeHealth[1], result.dyeHealth[2]));
  if (archetype == 1) {
    result.crosstalk = std::max(0.15, std::min(0.65, (1.0 - worstHealth) * 0.9));
  } else if (archetype == 2 || archetype == 3) {
    result.crosstalk = std::max(0.0, std::min(0.45, (1.0 - worstHealth) * 0.6));
  } else {
    result.crosstalk = (workflowMode == 1)
        ? std::max(0.0, std::min(0.25, (1.0 - worstHealth) * 0.4))
        : std::max(0.0, std::min(0.50, (1.0 - worstHealth) * 0.7));
  }

  // The tone curve maps every neutral tone directly, so no dye unmixing.
  if (toneCurve) result.crosstalk = 0.0;

  const double snrGainCeiling = (workflowMode == 1)
      ? 2.2
      : (5.2 - 2.6 * std::max(0.0, std::min(in.shadowGuard, 1.0)));

  // Neutral Hint replaces the solved white alignment with the picked colour.
  for (int c = 0; c < 3; ++c) result.baseOffset[c] = dWhite[c] - dWhite[anchor];
  if (hasNeutralHint) {
    double hD[3];
    for (int c = 0; c < 3; ++c)
      hD[c] = intensityToDensity(static_cast<float>(picks[0][c]));
    for (int c = 0; c < 3; ++c) result.baseOffset[c] = hD[c] - hD[anchor];
  }

  // Ladder solve, done on the same white-aligned, crosstalk-unmixed
  // densities the kernel computes, so every tone of the neutral spine lands
  // on the anchor dye.
  auto solveCurves = [&]() {
    const float kx = crosstalkStrength(static_cast<float>(result.crosstalk),
                                       static_cast<float>(in.recovery));
    float un[kLadder][3];
    for (int i = 0; i < kLadder; ++i) {
      float d1[3];
      for (int c = 0; c < 3; ++c)
        d1[c] = static_cast<float>(ladder[i][c] - result.baseOffset[c]);
      unmixCrosstalk(d1, kx, un[i]);
    }
    const double A2 = un[0][anchor];
    double y[kLadder];
    for (int i = 0; i < kLadder; ++i) y[i] = un[i][anchor] - A2;
    for (int c = 0; c < 3; ++c) {
      result.anchorDensity[c] = A2;
      if (c == anchor) {
        result.dyeGain[c] = 1.0;
        result.midGamma[c] = 1.0;
        continue;
      }
      double chanCap = (workflowMode == 1)
          ? std::max(1.55, snrGainCeiling * (0.65 + 0.35 * snrFactor[c]))
          : std::max(1.25, snrGainCeiling * (0.65 + 0.35 * snrFactor[c]));
      if (workflowMode == 1 && c == 2) chanCap = std::min(chanCap, 1.85);
      // A channel whose highlights are denser than the anchor's (cool
      // moonlit scenes) must not be stretched hard on top of the offset.
      if (result.baseOffset[c] > 0.08) chanCap = std::min(chanCap, 1.45);
      double x[kLadder];
      for (int i = 0; i < kLadder; ++i) x[i] = un[i][c] - A2;
      // Robust fit: tones with no real neutral in them (deep shadows of a
      // coloured set, saturated highlights) show up as outliers against an
      // evenly weighted fit and are dropped before the final weighted fit;
      // what the black end cannot reach is left to the shadow guard.
      double w[kLadder];
      for (int i = 0; i < kLadder; ++i) w[i] = (i == 0) ? 0.0 : 1.0;
      double gn = 1.0, gm = 1.0;
      for (int round = 0; round < 3; ++round) {
        fitGainAndCurve(x, y, w, kLadder, chanCap, gn, gm);
        double res[kLadder], sorted[kLadder];
        int used = 0;
        for (int i = 1; i < kLadder; ++i) {
          res[i] = std::abs(kCurveSpan * densityCurve(static_cast<float>(gn * x[i] / kCurveSpan),
                                                      static_cast<float>(gm)) - y[i]);
          if (w[i] > 0.0) sorted[used++] = res[i];
        }
        if (used < 4) break;
        std::sort(sorted, sorted + used);
        const double limit = std::max(0.05, 2.5 * sorted[used / 2]);
        bool changed = false;
        for (int i = 1; i < kLadder; ++i) {
          if (w[i] > 0.0 && res[i] > limit) { w[i] = 0.0; changed = true; }
        }
        if (!changed) break;
      }
      for (int i = 1; i < kLadder; ++i) if (w[i] > 0.0) w[i] = ladderW[i];
      fitGainAndCurve(x, y, w, kLadder, chanCap, gn, gm);
      result.dyeGain[c] = gn;
      result.midGamma[c] = gm;
    }
  };
  solveCurves();

  UnfadeSettings sim;
  sim.workflowMode = workflowMode;
  sim.recovery = static_cast<float>(in.recovery);
  sim.guard = static_cast<float>(in.shadowGuard);
  auto loadSim = [&]() {
    for (int c = 0; c < 3; ++c) {
      sim.base[c] = static_cast<float>(result.baseOffset[c]);
      sim.gain[c] = static_cast<float>(result.dyeGain[c]);
      sim.gamma[c] = static_cast<float>(result.midGamma[c]);
      sim.anchor[c] = static_cast<float>(result.anchorDensity[c]);
    }
    sim.crosstalk = static_cast<float>(result.crosstalk);
    sim.tone = result.tone;
  };

  // Iterative grey-pixel refinement. The z-score spine is deliberately loose
  // and on warm or one-hued scenes it is close to "every pixel", which turns
  // the solve into grey-world and pushes warm walls and skin cyan. Each pass
  // applies the current solution, keeps only the samples that come out
  // nearly achromatic within each tone slice, and re-solves the ladder from
  // their source densities, converging on the scene's real neutrals.
  // With the tone curve the refinement also runs under neutral picks; the
  // picks are pinned afterwards.
  if (!hasNeutralHint || toneCurve) {
    struct GreyCandidate { float tone, chroma; size_t index; };
    const size_t gstride = std::max<size_t>(1, samples.size() / 40000);
    for (int pass = 0; pass < 3; ++pass) {
      loadSim();
      UnfadeSettings probe = sim;
      probe.guard = 0.0f;  // judge chroma before the shadow desaturation
      std::vector<GreyCandidate> cand;
      cand.reserve(samples.size() / gstride + 1);
      for (size_t i = 0; i < samples.size(); i += gstride) {
        float r = samples[i].r, g = samples[i].g, b = samples[i].b;
        applyDensityUnfade(probe, r, g, b);
        if (!(r > 1e-3f && g > 1e-3f && b > 1e-3f)) continue;
        float dr = intensityToDensity(r), dg = intensityToDensity(g),
              db = intensityToDensity(b);
        float chroma = std::hypot(dr - dg, 0.5f * (dr + dg) - db);
        cand.push_back({(dr + dg + db) / 3.0f, chroma, i});
      }
      if (cand.size() < 512) break;
      std::sort(cand.begin(), cand.end(),
                [](const GreyCandidate &a, const GreyCandidate &b) { return a.tone < b.tone; });
      std::vector<GreyCandidate> keep;
      const int slices = 20;
      if (skewedTone) {
        const float cLo = cand[static_cast<size_t>(0.002 * static_cast<double>(cand.size() - 1))].tone;
        const float cHi = cand[static_cast<size_t>(0.995 * static_cast<double>(cand.size() - 1))].tone;
        const float cSpan = std::max(0.05f, cHi - cLo);
        for (int sl = 0; sl < slices; ++sl) {
          float lo = cLo + cSpan * static_cast<float>(sl) / static_cast<float>(slices);
          float hi = cLo + cSpan * static_cast<float>(sl + 1) / static_cast<float>(slices);
          size_t b0 = static_cast<size_t>(
              std::lower_bound(cand.begin(), cand.end(), lo,
                               [](const GreyCandidate &a, float v) { return a.tone < v; }) -
              cand.begin());
          size_t b1 = static_cast<size_t>(
              std::upper_bound(cand.begin(), cand.end(), hi,
                               [](float v, const GreyCandidate &a) { return v < a.tone; }) -
              cand.begin());
          if (b1 <= b0) continue;
          size_t take = std::max<size_t>(1, (b1 - b0) / 4);
          std::nth_element(cand.begin() + b0, cand.begin() + b0 + take - 1, cand.begin() + b1,
                           [](const GreyCandidate &a, const GreyCandidate &b) { return a.chroma < b.chroma; });
          keep.insert(keep.end(), cand.begin() + b0, cand.begin() + b0 + take);
        }
      } else {
        for (int sl = 0; sl < slices; ++sl) {
          size_t b0 = cand.size() * sl / slices, b1 = cand.size() * (sl + 1) / slices;
          if (b1 <= b0) continue;
          size_t take = std::max<size_t>(1, (b1 - b0) / 4);
          std::nth_element(cand.begin() + b0, cand.begin() + b0 + take - 1, cand.begin() + b1,
                           [](const GreyCandidate &a, const GreyCandidate &b) { return a.chroma < b.chroma; });
          keep.insert(keep.end(), cand.begin() + b0, cand.begin() + b0 + take);
        }
      }
      // Tone slices with no real neutral in them (deep shadows of a coloured
      // set, saturated highlights) must not lend their least-coloured pixel
      // to the ladder: drop candidates far above the typical grey chroma.
      {
        std::vector<float> kc;
        kc.reserve(keep.size());
        for (const auto &k : keep) kc.push_back(k.chroma);
        const float limit = std::max(0.06f, 2.5f * quantileOf(kc, 0.50));
        keep.erase(std::remove_if(keep.begin(), keep.end(),
                                  [limit](const GreyCandidate &k) { return k.chroma > limit; }),
                   keep.end());
      }
      if (keep.size() < 128) break;
      std::sort(keep.begin(), keep.end(),
                [](const GreyCandidate &a, const GreyCandidate &b) { return a.tone < b.tone; });
      if (skewedTone) {
        const float kLo = keep[static_cast<size_t>(0.002 * static_cast<double>(keep.size() - 1))].tone;
        const float kHi = keep[static_cast<size_t>(0.995 * static_cast<double>(keep.size() - 1))].tone;
        const float khw = std::max(0.03f, (kHi - kLo) / 14.0f);
        for (int li = 0; li < kLadder; ++li) {
          float tc = kLo + (kHi - kLo) * (static_cast<float>(li) / static_cast<float>(kLadder - 1));
          size_t b0 = static_cast<size_t>(
              std::lower_bound(keep.begin(), keep.end(), tc - khw,
                               [](const GreyCandidate &a, float v) { return a.tone < v; }) -
              keep.begin());
          size_t b1 = static_cast<size_t>(
              std::upper_bound(keep.begin(), keep.end(), tc + khw,
                               [](float v, const GreyCandidate &a) { return v < a.tone; }) -
              keep.begin());
          if (b1 - b0 < 8) {
            size_t mid = static_cast<size_t>(
                std::lower_bound(keep.begin(), keep.end(), tc,
                                 [](const GreyCandidate &a, float v) { return a.tone < v; }) -
                keep.begin());
            b0 = mid > 8 ? mid - 8 : 0;
            b1 = std::min(keep.size(), b0 + 16);
            if (b1 > b0 && b1 - b0 < 16 && b1 == keep.size()) b0 = b1 > 16 ? b1 - 16 : 0;
          }
          std::vector<float> ch[3];
          for (size_t k = b0; k < b1; ++k) {
            const Sample &sp = samples[keep[k].index];
            ch[0].push_back(sp.dR);
            ch[1].push_back(sp.dG);
            ch[2].push_back(sp.dB);
          }
          for (int c = 0; c < 3; ++c) ladder[li][c] = quantileOf(ch[c], 0.50);
        }
      } else {
        for (int li = 0; li < kLadder; ++li) {
          size_t b0 = static_cast<size_t>(ladderLo[li] * keep.size());
          size_t b1 = std::min(keep.size(), std::max(b0 + 1, static_cast<size_t>(ladderHi[li] * keep.size())));
          b0 = std::min(b0, b1 - 1);
          std::vector<float> ch[3];
          for (size_t k = b0; k < b1; ++k) {
            const Sample &sp = samples[keep[k].index];
            ch[0].push_back(sp.dR);
            ch[1].push_back(sp.dG);
            ch[2].push_back(sp.dB);
          }
          for (int c = 0; c < 3; ++c) ladder[li][c] = quantileOf(ch[c], 0.50);
        }
      }
      for (int c = 0; c < 3; ++c) result.baseOffset[c] = ladder[0][c] - ladder[0][anchor];
      solveCurves();
    }
  }
  // Post-refinement healthy-print / midtone-subject guard: after grey-pixel
  // refinement has converged, verify that at least one non-anchor channel
  // exhibits either real dye contrast divergence (growing toward black rather
  // than a midtone-only portrait/wall belly that collapses back to neutral at
  // white and black) or a consistent same-sign base stain across white and
  // black. Balanced prints with warm faces or coloured walls fail closed here.
  if (!hasNeutralHint && archetype == 0) {
    bool hasRealFadeOrStain = false;
    for (int c = 0; c < 3; ++c) {
      if (c == anchor) continue;
      const double oW = ladder[0][c] - ladder[0][anchor];
      const double oM = ladder[kLadder / 2][c] - ladder[kLadder / 2][anchor];
      const double oB = ladder[kLadder - 1][c] - ladder[kLadder - 1][anchor];
      const double absLogG = std::abs(std::log(std::max(0.25, result.dyeGain[c])));
      const bool dyeSlopeFade =
          (absLogG >= 0.18 && std::abs(oB - oW) >= 0.10 &&
           std::abs(oB) >= 0.60 * std::abs(oM)) ||
          (std::abs(oB) >= 0.14 && std::abs(oB - oW) >= 0.10 &&
           std::abs(oB) >= 0.70 * std::abs(oM));
      const bool uniformBaseStain =
          std::abs(oW) >= 0.07 && std::abs(oB) >= 0.07 && (oW * oB > 0.0) &&
          std::abs(oM) <= 1.65 * std::max(std::abs(oW), std::abs(oB));
      if (dyeSlopeFade || uniformBaseStain) {
        hasRealFadeOrStain = true;
        break;
      }
    }
    if (!hasRealFadeOrStain) {
      for (int c = 0; c < 3; ++c) {
        result.baseOffset[c] = 0.0;
        result.dyeGain[c] = 1.0;
        result.midGamma[c] = 1.0;
      }
      result.crosstalk = 0.0;
      result.tone.on = 0;
      result.alreadyBalanced = true;
      result.detected = false;
      result.neutralSamples = spine.size();
      std::ostringstream st;
      st << "No dye fade detected: all dye records healthy, no base stain ("
         << result.framesSampled << (result.framesSampled == 1 ? " frame)" : " frames)")
         << " - pick an archetype or Neutral Hint to force";
      result.statusMessage = st.str();
      std::ostringstream health;
      health << "Cyan(R) " << static_cast<int>(std::round(result.dyeHealth[0] * 100.0)) << "% | "
             << "Magenta(G) " << static_cast<int>(std::round(result.dyeHealth[1] * 100.0)) << "% | "
             << "Yellow(B) " << static_cast<int>(std::round(result.dyeHealth[2] * 100.0))
             << "% | Left untouched";
      result.healthMessage = health.str();
      return result;
    }
  }

  if (result.oneColorScene) {
    for (int c = 0; c < 3; ++c) {
      result.baseOffset[c] *= 0.45;
      result.dyeGain[c] = 1.0 + (result.dyeGain[c] - 1.0) * 0.45;
      result.midGamma[c] = 1.0 + (result.midGamma[c] - 1.0) * 0.45;
    }
  }
  // Tone balance from the refined neutral ladder (built only after the grey
  // refinement, so the selection cannot lock onto its own curve).
  if (toneCurve) {
    // Clearest density each record reaches (0.3% quantile, so isolated
    // dust or hot pixels cannot set it).
    double clearest[3];
    {
      std::vector<float> ch;
      ch.reserve(samples.size());
      for (int c = 0; c < 3; ++c) {
        ch.clear();
        for (const auto &sp : samples) ch.push_back(c == 0 ? sp.dR : (c == 1 ? sp.dG : sp.dB));
        clearest[c] = quantileOf(ch, 0.003);
      }
    }
    result.tone = toneFromLadder(ladder, kLadder, samples.empty() ? nullptr : clearest);
    result.tone.limit = in.chromaLimit;
    if (result.oneColorScene)
      for (int j = 0; j < kToneCount; ++j)
        setToneOffsets(result.tone, j, 0.45f * toneOffset(result.tone, 0, j),
                       0.45f * toneOffset(result.tone, 1, j));
  }

  // Overshoot verification: simulate the real kernel on lit pixels. A faded
  // print is expected to swing past its stained source colour, so only a
  // result whose cast is stronger than the source cast is damped.
  std::vector<float> srcRg, srcYb;
  const size_t stride = std::max<size_t>(1, samples.size() / 8192);
  for (size_t i = 0; i < samples.size(); i += stride) {
    const auto &s = samples[i];
    float luma = s.r * 0.2126f + s.g * 0.7152f + s.b * 0.0722f;
    if (luma < 0.08f) continue;
    srcRg.push_back((s.r - s.g) / luma);
    srcYb.push_back((0.5f * (s.r + s.g) - s.b) / luma);
  }
  const double refSrcRg = srcRg.size() >= 64 ? quantileOf(srcRg, 0.50) : rgQ50;
  const double refSrcYb = srcYb.size() >= 64 ? quantileOf(srcYb, 0.50) : ybQ50;
  for (int iter = 0; iter < 6; ++iter) {
    loadSim();
    std::vector<float> rgOut, ybOut;
    for (size_t i = 0; i < samples.size(); i += stride) {
      const auto &s = samples[i];
      float srcLuma = s.r * 0.2126f + s.g * 0.7152f + s.b * 0.0722f;
      if (srcLuma < 0.08f) continue;
      float r = s.r, g = s.g, b = s.b;
      applyDensityUnfade(sim, r, g, b);
      float luma = std::max(0.08f, r * 0.2126f + g * 0.7152f + b * 0.0722f);
      rgOut.push_back((r - g) / luma);
      ybOut.push_back((0.5f * (r + g) - b) / luma);
    }
    double postRg = rgOut.empty() ? 0.0 : quantileOf(rgOut, 0.50);
    double postYb = ybOut.empty() ? 0.0 : quantileOf(ybOut, 0.50);
    const bool rgOver = std::abs(postRg) > 0.15 && std::abs(postRg) > std::abs(refSrcRg);
    const bool ybOver = std::abs(postYb) > 0.15 && std::abs(postYb) > std::abs(refSrcYb);
    if (!rgOver && !ybOver) break;
    result.oppositeCastGuarded = true;
    if (result.tone.on) {
      for (int j = 0; j < kToneCount; ++j)
        setToneOffsets(result.tone, j,
                       toneOffset(result.tone, 0, j) * (rgOver ? 0.65f : 1.0f),
                       toneOffset(result.tone, 1, j) * (ybOver ? 0.65f : 1.0f));
      continue;
    }
    result.crosstalk *= 0.65;
    for (int c = 0; c < 3; ++c) {
      if ((c < 2 && rgOver) || (c == 2 && ybOver)) {
        result.baseOffset[c] *= 0.65;
        result.dyeGain[c] = 1.0 + (result.dyeGain[c] - 1.0) * 0.65;
        result.midGamma[c] = 1.0 + (result.midGamma[c] - 1.0) * 0.65;
      }
    }
  }

  if (result.tone.on) {
    pinTonePicks(result.tone, picks, pickCount);
    normalizeTone(result.tone);
  }

  result.detected = true;
  result.neutralSamples = spine.size();
  result.confidence = std::max(0.25, std::min(1.0,
      0.45 + 0.35 * std::min(1.0, (maxBaseDiff + maxLogGain) * 1.4) +
      (result.framesSampled > 1 ? 0.15 : 0.0) -
      (result.oneColorScene ? 0.25 : 0.0)));

  int fadedChannels = 0;
  for (int c = 0; c < 3; ++c) {
    if (result.dyeHealth[c] < 0.85 || std::abs(result.baseOffset[c]) > 0.05)
      fadedChannels++;
  }
  std::ostringstream status;
  status << (workflowMode == 1 ? "ML Pre-Balance" : "Density Unfade")
         << " (" << result.framesSampled
         << (result.framesSampled == 1 ? " frame, " : " frames, ")
         << fadedChannels << "ch fade) - "
         << static_cast<int>(std::round(result.confidence * 100.0)) << "% conf";
  if (pickCount) status << " [" << pickCount << (pickCount == 1 ? " neutral pick]" : " neutral picks]");
  result.statusMessage = status.str();

  std::ostringstream health;
  health << "Cyan(R) " << static_cast<int>(std::round(result.dyeHealth[0] * 100.0)) << "% | "
         << "Magenta(G) " << static_cast<int>(std::round(result.dyeHealth[1] * 100.0)) << "% | "
         << "Yellow(B) " << static_cast<int>(std::round(result.dyeHealth[2] * 100.0)) << "%";
  if (workflowMode == 1) health << " | ML-Safe";
  if (result.oppositeCastGuarded) health << " | Cast-Guarded";
  if (result.oneColorScene) health << " | One-Color Guard";
  result.healthMessage = health.str();
  return result;
}

// ---------------------------------------------------------------------------
// Neutral Black & White (balance first)
// ---------------------------------------------------------------------------

// Measures black and white on the density-balanced frame (luma-ranked bands
// of the active-picture samples) and maps both to neutral grey at their own
// luminance. Fails closed per endpoint: a "white" that is clearly coloured
// (a lit wall, a close-up with no white in it) or a black whose channels sit
// too far apart is not trusted. An untrusted white is pinned at 1.0, so only
// the black is balanced; with neither trusted the stage stays off.
inline EndpointSolution solveNeutralEndpoints(const std::vector<Sample> &samples,
                                              UnfadeSettings settings) {
  EndpointSolution out;
  settings.endpoints.on = 0;
  if (samples.size() < 2000) {
    out.note = "Neutral Black & White: too few samples, left off";
    return out;
  }
  struct Px { float y, c[3]; };
  std::vector<Px> px;
  px.reserve(samples.size());
  for (const Sample &sp : samples) {
    float r = sp.r, g = sp.g, b = sp.b;
    applyDensityUnfade(settings, r, g, b);
    const float y = 0.2126f * r + 0.7152f * g + 0.0722f * b;
    if (std::isfinite(y) && std::isfinite(r) && std::isfinite(g) &&
        std::isfinite(b))
      px.push_back({y, {r, g, b}});
  }
  if (px.size() < 2000) {
    out.note = "Neutral Black & White: too few samples, left off";
    return out;
  }
  std::sort(px.begin(), px.end(),
            [](const Px &a, const Px &b) { return a.y < b.y; });
  auto band = [&](double lo, double hi, float c[3], float &y) {
    const size_t n = px.size();
    const size_t i0 = static_cast<size_t>(lo * (n - 1));
    const size_t i1 = std::max(i0 + 1, static_cast<size_t>(hi * (n - 1)));
    double sum[3] = {0, 0, 0};
    for (size_t i = i0; i < i1; ++i)
      for (int k = 0; k < 3; ++k) sum[k] += px[i].c[k];
    for (int k = 0; k < 3; ++k) c[k] = float(sum[k] / double(i1 - i0));
    y = 0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2];
  };
  float black[3], white[3], yb, yw;
  band(0.005, 0.025, black, yb);
  band(0.975, 0.995, white, yw);

  // Black: trusted unless a channel sits far from the black's luminance,
  // which means a coloured dark object rather than a cast.
  float blackSpread = 0.0f;
  for (int k = 0; k < 3; ++k)
    blackSpread = std::max(blackSpread, std::abs(black[k] - yb));
  out.blackTrusted = yb < 0.35f && blackSpread <= 0.12f;
  if (!out.blackTrusted) {
    for (float &v : black) v = 0.0f;
    yb = 0.0f;
  }

  // White: trusted only when it is already close to neutral and well above
  // the black, and the per-channel gain stays modest.
  auto lr = [](float v) { return std::log(std::max(v, 1e-4f)); };
  const float wr = lr(white[0]) - lr(white[1]);
  const float wb = lr(white[2]) - lr(white[1]);
  bool whiteOk = yw > 0.25f && yw - yb > 0.15f &&
                 std::sqrt(wr * wr + wb * wb) <= 0.15f;
  for (int k = 0; whiteOk && k < 3; ++k) {
    const float span = white[k] - black[k];
    const float slope = span > 1e-4f ? (yw - yb) / span : 0.0f;
    whiteOk = slope >= 0.67f && slope <= 1.5f;
  }
  out.whiteTrusted = whiteOk;
  if (!whiteOk)
    for (float &v : white) v = 1.0f;

  if (!out.blackTrusted && !out.whiteTrusted) {
    out.note = "Neutral Black & White: no trustworthy black or white, left off";
    return out;
  }
  out.endpoints.on = 1;
  for (int k = 0; k < 3; ++k) {
    out.endpoints.black[k] = black[k];
    out.endpoints.white[k] = white[k];
  }
  out.note = out.whiteTrusted
                 ? (out.blackTrusted ? "Neutral Black & White: black and white balanced"
                                     : "Neutral Black & White: white balanced (black not trusted)")
                 : "Neutral Black & White: black balanced (no neutral white in frame)";
  return out;
}

}  // namespace fbdensity

#endif  // FADED_BALANCER_DENSITY_SOLVER_H

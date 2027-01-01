/*
 FadedBalancerOpenCL.cl
 Faded Balancer PRO - OpenCL Kernel (v1.10.0)
 Copyright (c) 2024 Fabio Color. All rights reserved.

 OpenCL implementation for cross-platform GPU acceleration
 Compatible with: AMD GPUs, Intel GPUs, and other OpenCL 1.2+ devices
*/

#define FB_INLINE static inline
#define FB_ADDRESS __constant
#define FB_EXP exp
#define FB_LOG log
#define FB_SQRT sqrt
#define FB_ATAN2 atan2
#define FB_COS cos
#define FB_SIN sin
#define FB_FLOOR floor
#define FB_MATCH_CODE(...) __VA_ARGS__
#include "FadedBalancerMatch.inc"
#undef FB_MATCH_CODE

// Parameter struct matching CPU/Metal/CUDA implementations
typedef struct {
  int rangeRecoveryMode;
  int rangeRecoveryReference;
  float rangeRecoveryDarkR, rangeRecoveryDarkG, rangeRecoveryDarkB;
  float rangeRecoveryBrightR, rangeRecoveryBrightG, rangeRecoveryBrightB;
  float rangeRecoveryStrength, rangeRecoveryMaxGain;
  float fadeCorrection;
  float globalOffset, globalShadows, globalMidtones, globalHighlights;
  float redOffset, redShadows, redMidtones, redHighlights;
  float greenOffset, greenShadows, greenMidtones, greenHighlights;
  float blueOffset, blueShadows, blueMidtones, blueHighlights;
  int preset;
  int preserveLuminance;
  float redOutGreenIn, redOutBlueIn, greenOutRedIn;
  float greenOutBlueIn, blueOutRedIn, blueOutGreenIn;
  int redDarkenWith, redLightenWith, greenDarkenWith, greenLightenWith;
  int blueDarkenWith, blueLightenWith;
  int copyRedSource, copyGreenSource, copyBlueSource;
  int channelRemovalMode;
  int channelIsolation;
  float mixingShadowsStrength, mixingHighlightsStrength, donorLuminanceAdjust;
  int outputToCineon;
  float gain;
  // v1.8 Optical-Density Auto-Unfade, Guardrails & Diagnostics
  int workflowMode;
  int exactSourceLuma;
  float autoUnfadeStrength;
  float castNeutrality;
  float dyeRecoveryAmount;
  float shadowNoiseGuard;
  float densityBaseR, densityBaseG, densityBaseB;
  float densityGainR, densityGainG, densityGainB;
  float densityGammaR, densityGammaG, densityGammaB;
  float densityAnchorR, densityAnchorG, densityAnchorB;
  float densityCrosstalk;
  float dyeHealthR, dyeHealthG, dyeHealthB;
  float splitWipePos;
  NeutralEndpoints balance;
  ToneBalance tone;
  ReferenceMatch reference;
} FadedBalancerParams;

// Device functions
static inline float safeSignedPow(float value, float exponent) {
  if (!isfinite(value) || !isfinite(exponent) || fabs(exponent - 1.0f) <= 1e-7f)
    return value;
  float magnitude = pow(fabs(value), exponent);
  if (!isfinite(magnitude)) return value;
  return value < 0.0f ? -magnitude : magnitude;
}

static inline float intensityToDensity(float value) {
  const float eps = 1e-4f;
  const float invLn10 = 0.4342944819f;
  if (!isfinite(value)) return 0.0f;
  if (value > eps) return -log10(value);
  return 4.0f - (value - eps) * (invLn10 / eps);
}

static inline float densityToIntensity(float density) {
  const float eps = 1e-4f;
  const float ln10 = 2.302585093f;
  if (!isfinite(density)) return 0.0f;
  if (density < 4.0f) {
    float val = pow(10.0f, -density);
    return isfinite(val) ? val : 0.0f;
  }
  return eps - (density - 4.0f) * (eps * ln10);
}

static inline float smoothstep01(float edge0, float edge1, float x) {
  float span = edge1 - edge0;
  if (span <= 1e-7f) return x >= edge1 ? 1.0f : 0.0f;
  float t = clamp((x - edge0) / span, 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}


// Midtone curvature on normalized density (mirrors fbdensity::densityCurve):
// Schlick bias, endpoints fixed, linear extension outside [0, 1].
static inline float densityCurve(float u, float gamma) {
  if (!isfinite(u)) return u;
  float gm = fmin(fmax(gamma, 0.4f), 2.5f);
  if (fabs(gm - 1.0f) <= 1e-6f) return u;
  float k1 = pow(2.0f, gm) - 1.0f;
  float k = k1 - 1.0f;
  if (u < 0.0f) return u / k1;
  if (u > 1.0f) return 1.0f + (u - 1.0f) * k1;
  return u / (k * (1.0f - u) + 1.0f);
}

static inline float effectiveDensityGain(float solvedGain, float dyeRecoveryAmount,
                                  float shadowNoiseGuard, int workflowMode) {
  float g = isfinite(solvedGain) ? fmax(0.25f, solvedGain) : 1.0f;
  float rec = clamp(dyeRecoveryAmount, 0.0f, 1.5f);
  float scaled = 1.0f + (g - 1.0f) * rec;
  float guard = clamp(shadowNoiseGuard, 0.0f, 1.0f);
  float maxCap = 6.0f - 3.8f * guard;
  if (workflowMode == 1) maxCap = fmin(maxCap, 2.2f);
  return clamp(scaled, 0.25f, maxCap);
}

static inline float3 applyDensityUnfade(float3 rgb,
                                 __constant const FadedBalancerParams *params) {
  if (params->workflowMode == 2) return rgb;
  if (!isfinite(params->autoUnfadeStrength)) return rgb;
  float strength = clamp(params->autoUnfadeStrength, 0.0f, 1.0f);
  if (strength <= 1e-6f) return rgb;

  int isIdentityDensity =
      fabs(params->densityBaseR) <= 1e-6f &&
      fabs(params->densityBaseG) <= 1e-6f &&
      fabs(params->densityBaseB) <= 1e-6f &&
      fabs(params->densityGainR - 1.0f) <= 1e-6f &&
      fabs(params->densityGainG - 1.0f) <= 1e-6f &&
      fabs(params->densityGainB - 1.0f) <= 1e-6f &&
      fabs(params->densityGammaR - 1.0f) <= 1e-6f &&
      fabs(params->densityGammaG - 1.0f) <= 1e-6f &&
      fabs(params->densityGammaB - 1.0f) <= 1e-6f &&
      fabs(params->densityCrosstalk) <= 1e-6f;
  // The tone balance curve (Auto Balance default) replaces the legacy curve.
  const int toneOn = params->tone.on != 0;
  if (isIdentityDensity && !toneOn) return rgb;

  float neutrality = clamp(params->castNeutrality, 0.0f, 1.0f);
  float rec = clamp(params->dyeRecoveryAmount, 0.0f, 1.5f);
  float guard = clamp(params->shadowNoiseGuard, 0.0f, 1.0f);

  float tR, tG, tB;
  if (toneOn) {
    MatchPixel td = applyToneBalance(&params->tone, intensityToDensity(rgb.x),
        intensityToDensity(rgb.y), intensityToDensity(rgb.z));
    tR = densityToIntensity(td.r);
    tG = densityToIntensity(td.g);
    tB = densityToIntensity(td.b);
  } else {
    float3 d = (float3)(intensityToDensity(rgb.x),
                        intensityToDensity(rgb.y),
                        intensityToDensity(rgb.z));

    float3 d1 = (float3)(d.x - params->densityBaseR,
                         d.y - params->densityBaseG,
                         d.z - params->densityBaseB);

    float k = clamp(params->densityCrosstalk, 0.0f, 1.0f) *
              fmin(rec, 1.25f) * 0.12f;
    float3 d2 = d1;
    if (k > 1e-6f) {
      d2.x = (d1.x - k * (0.30f * d1.y + 0.05f * d1.z)) / (1.0f - k * 0.35f);
      d2.y = (d1.y - k * (0.45f * d1.x + 0.25f * d1.z)) / (1.0f - k * 0.70f);
      d2.z = (d1.z - k * (0.10f * d1.x + 0.65f * d1.y)) / (1.0f - k * 0.75f);
    }

    float gR = effectiveDensityGain(params->densityGainR, rec, guard, params->workflowMode);
    float gG = effectiveDensityGain(params->densityGainG, rec, guard, params->workflowMode);
    float gB = effectiveDensityGain(params->densityGainB, rec, guard, params->workflowMode);
    if (params->workflowMode == 1) {
      gB = fmin(gB, 1.85f);
    }

    // Fixed curve span: kCurveSpan in FadedBalancerDensitySolver.h.
    const float curveSpan = 1.0f;
    float gmR = fmin(fmax(params->densityGammaR, 0.4f), 2.5f);
    float gmG = fmin(fmax(params->densityGammaG, 0.4f), 2.5f);
    float gmB = fmin(fmax(params->densityGammaB, 0.4f), 2.5f);
    float d3R = params->densityAnchorR + curveSpan * densityCurve((d2.x - params->densityAnchorR) * gR / curveSpan, gmR);
    float d3G = params->densityAnchorG + curveSpan * densityCurve((d2.y - params->densityAnchorG) * gG / curveSpan, gmG);
    float d3B = params->densityAnchorB + curveSpan * densityCurve((d2.z - params->densityAnchorB) * gB / curveSpan, gmB);

    tR = densityToIntensity(d3R);
    tG = densityToIntensity(d3G);
    tB = densityToIntensity(d3B);
  }

  float origLuma = rgb.x * 0.2126f + rgb.y * 0.7152f + rgb.z * 0.0722f;

  // Pre-Balance for ML: protect reliable surviving Red-Green separation from sign flip
  if (params->workflowMode == 1) {
    float rgSrc = rgb.x - rgb.y;
    float rgOut = tR - tG;
    float litWeight = smoothstep01(0.06f, 0.20f, origLuma);
    if (litWeight > 0.0f && fabs(rgSrc) > 0.04f && (rgSrc * rgOut < 0.0f)) {
      float deltaRG = -0.5f * rgOut * litWeight;
      tR += 0.5f * deltaRG;
      tG -= 0.5f * deltaRG;
    }
  }

  // Shadow & noise guard: near black, pull the corrected colour toward its
  // own luminance so faded-channel grain and leftover veils vanish.
  float floorThreshold = 0.015f + 0.105f * guard;
  float shadowWeight = smoothstep01(0.0f, floorThreshold, fmax(0.0f, origLuma));
  float desat = fmin(1.0f, 2.0f * guard) * (1.0f - shadowWeight);
  if (desat > 0.0f) {
    float tY = tR * 0.2126f + tG * 0.7152f + tB * 0.0722f;
    tR += (tY - tR) * desat;
    tG += (tY - tG) * desat;
    tB += (tY - tB) * desat;
  }

  if (neutrality < 1.0f) {
    float shiftY = .2126f*tR + .7152f*tG + .0722f*tB - origLuma;
    tR += (1.0f-neutrality) * (rgb.x + shiftY - tR);
    tG += (1.0f-neutrality) * (rgb.y + shiftY - tG);
    tB += (1.0f-neutrality) * (rgb.z + shiftY - tB);
  }
  float3 result = (float3)(rgb.x + (tR - rgb.x) * strength,
                           rgb.y + (tG - rgb.y) * strength,
                           rgb.z + (tB - rgb.z) * strength);
  if (!all(isfinite(result))) return rgb;
  return result;
}

static inline float recoveryChannelValue(float3 value, int channel) {
  return channel == 0 ? value.x : (channel == 1 ? value.y : value.z);
}

static inline float recoveryReferenceValue(float3 value, int channel, int reference) {
  int explicitChannel = reference - 1;
  if (explicitChannel >= 0 && explicitChannel <= 2 && explicitChannel != channel)
    return recoveryChannelValue(value, explicitChannel);
  if (channel == 0) return 0.5f * (value.y + value.z);
  if (channel == 1) return 0.5f * (value.x + value.z);
  return 0.5f * (value.x + value.y);
}

static inline int recoveryTargetChannel(float3 darkSample, float3 brightSample,
                                 int mode, int reference, int brightReady) {
  if (mode >= 2 && mode <= 4) return mode - 2;
  if (mode != 1) return -1;
  float dark[3] = {darkSample.x, darkSample.y, darkSample.z};
  float bright[3] = {brightSample.x, brightSample.y, brightSample.z};
  float scores[3] = {0.0f, 0.0f, 0.0f};
  for (int channel = 0; channel < 3; ++channel) {
    int peerA = channel == 0 ? 1 : 0;
    int peerB = channel == 2 ? 1 : 2;
    if (channel == 1) peerB = 2;
    if (!brightReady) {
      float peerMin = fmin(dark[peerA], dark[peerB]);
      float peerMax = fmax(dark[peerA], dark[peerB]);
      scores[channel] = fmax(0.0f,
          fmax(peerMin - dark[channel], dark[channel] - peerMax));
    } else {
      float spans[3] = {bright[0] - dark[0], bright[1] - dark[1],
                        bright[2] - dark[2]};
      float referenceSpan = recoveryReferenceValue(brightSample, channel, reference) -
                            recoveryReferenceValue(darkSample, channel, reference);
      if (spans[channel] <= 1e-6f || referenceSpan <= 1e-6f) continue;
      float spanMargin = (fmin(spans[peerA], spans[peerB]) - spans[channel]) /
                         referenceSpan;
      float darkMargin = (fmin(dark[peerA], dark[peerB]) - dark[channel]) /
                         referenceSpan;
      float brightMargin = (fmin(bright[peerA], bright[peerB]) - bright[channel]) /
                           referenceSpan;
      scores[channel] = fmax(0.0f, fmax(spanMargin,
                                       fmin(darkMargin, brightMargin)));
    }
  }
  for (int channel = 0; channel < 3; ++channel) {
    if (scores[channel] > 0.02f &&
        scores[channel] > scores[(channel + 1) % 3] + 1e-6f &&
        scores[channel] > scores[(channel + 2) % 3] + 1e-6f)
      return channel;
  }
  return -1;
}

static inline float3 applyRangeRecovery(float3 color,
                                 __constant const FadedBalancerParams *params) {
  if (params->rangeRecoveryMode == 0 || params->rangeRecoveryStrength <= 0.0f ||
      !isfinite(params->rangeRecoveryStrength) ||
      !isfinite(params->rangeRecoveryMaxGain)) return color;
  float3 darkSample = (float3)(params->rangeRecoveryDarkR,
      params->rangeRecoveryDarkG, params->rangeRecoveryDarkB);
  float3 brightSample = (float3)(params->rangeRecoveryBrightR,
      params->rangeRecoveryBrightG, params->rangeRecoveryBrightB);
  if (!all(isfinite(darkSample)) || !all(isfinite(brightSample))) return color;
  float darkDistance = fmax(fabs(darkSample.x),
      fmax(fabs(darkSample.y), fabs(darkSample.z)));
  if (darkDistance <= 1e-6f) return color;
  float brightDistance = fmax(fabs(brightSample.x - 1.0f),
      fmax(fabs(brightSample.y - 1.0f), fabs(brightSample.z - 1.0f)));
  int brightReady = brightDistance > 1e-6f;
  if (brightReady && (brightSample.x <= darkSample.x + 1e-6f ||
      brightSample.y <= darkSample.y + 1e-6f ||
      brightSample.z <= darkSample.z + 1e-6f)) return color;
  int channel = recoveryTargetChannel(darkSample, brightSample,
      params->rangeRecoveryMode, params->rangeRecoveryReference, brightReady);
  if (channel < 0) return color;
  float input = recoveryChannelValue(color, channel);
  float referenceBlack = recoveryReferenceValue(
      darkSample, channel, params->rangeRecoveryReference);
  float darkOffset = referenceBlack - recoveryChannelValue(darkSample, channel);
  float mapped = input + darkOffset;
  if (brightReady) {
    float referenceWhite = recoveryReferenceValue(
        brightSample, channel, params->rangeRecoveryReference);
    float targetSpan = recoveryChannelValue(brightSample, channel) +
                       darkOffset - referenceBlack;
    float referenceSpan = referenceWhite - referenceBlack;
    if (targetSpan <= 1e-6f || referenceSpan <= 1e-6f) return color;
    float rawGain = referenceSpan / targetSpan;
    if (!isfinite(rawGain) || rawGain <= 0.0f) return color;
    float gain = fmin(rawGain, fmax(1.0f,
        fmin(params->rangeRecoveryMaxGain, 8.0f)));
    mapped = referenceBlack + (mapped - referenceBlack) * gain;
  }
  float strength = clamp(params->rangeRecoveryStrength, 0.0f, 1.0f);
  float output = input + strength * (mapped - input);
  if (!isfinite(output) && isfinite(input)) return color;
  if (channel == 0) color.x = output;
  else if (channel == 1) color.y = output;
  else color.z = output;
  return color;
}

static inline float3 applyLGGO(float3 rgb, float3 offset, float3 shadows,
                        float3 midtones, float3 highlights) {
  rgb += offset;
  rgb += shadows;
  rgb.x = safeSignedPow(rgb.x, 1.0f / midtones.x);
  rgb.y = safeSignedPow(rgb.y, 1.0f / midtones.y);
  rgb.z = safeSignedPow(rgb.z, 1.0f / midtones.z);
  rgb *= highlights;
  return rgb;
}

static inline float3 applyFadeCorrection(float3 rgb, float fadeCorrection) {
  if (fadeCorrection <= 0.0f || !isfinite(fadeCorrection))
    return rgb;

  float amount = clamp(fadeCorrection, 0.0f, 1.0f);
  float luma = rgb.x * 0.2126f + rgb.y * 0.7152f + rgb.z * 0.0722f;
  float boundedLuma = clamp(luma, 0.0f, 1.0f);
  float contrastedLuma = boundedLuma * boundedLuma * (3.0f - 2.0f * boundedLuma);
  float finalLuma = luma + (contrastedLuma - boundedLuma) * amount;

  float satScale = 1.0f + amount * amount;
  float3 lumaVec = (float3)(luma, luma, luma);
  float3 newRgb = lumaVec + (rgb - lumaVec) * satScale;

  float newLuma = newRgb.x * 0.2126f + newRgb.y * 0.7152f + newRgb.z * 0.0722f;
  if (fabs(newLuma) > 1e-9f) {
    float lumaScale = finalLuma / newLuma;
    rgb = newRgb * lumaScale;
  }
  return rgb;
}

static inline float3 applyChannelMixer(float3 rgb, float redOutGreenIn, float redOutBlueIn,
                                float greenOutRedIn, float greenOutBlueIn,
                                float blueOutRedIn, float blueOutGreenIn,
                                float donorLuminance, float mask) {
  float3 newRgb;
  newRgb.x = rgb.x + (rgb.y * redOutGreenIn + rgb.z * redOutBlueIn) * donorLuminance;
  newRgb.y = rgb.y + (rgb.x * greenOutRedIn + rgb.z * greenOutBlueIn) * donorLuminance;
  newRgb.z = rgb.z + (rgb.x * blueOutRedIn + rgb.y * blueOutGreenIn) * donorLuminance;
  return rgb + (newRgb - rgb) * mask;
}

static inline float mixingTonalMask(float3 rgb, float shadowStrength,
                             float highlightStrength) {
  float luma = rgb.x * 0.2126f + rgb.y * 0.7152f + rgb.z * 0.0722f;
  float bounded = clamp(luma, 0.0f, 1.0f);
  float highlightMask = bounded * bounded;
  return clamp((1.0f - highlightMask) * shadowStrength +
               highlightMask * highlightStrength, 0.0f, 1.0f);
}

static inline float3 applyEnhancedMixing(
    float3 rgb, int redDarkenWith, int redLightenWith, int greenDarkenWith,
    int greenLightenWith, int blueDarkenWith, int blueLightenWith,
    float shadowStrength, float highlightStrength, float donorLuminance) {
  float mixingMask = mixingTonalMask(rgb, shadowStrength, highlightStrength);

  float3 originalRGB = rgb;
  float3 mixedRGB = rgb;
  float3 adjustedDonors = rgb * donorLuminance;

  if (redDarkenWith == 1)
    mixedRGB.x = fmin(mixedRGB.x, adjustedDonors.y);
  else if (redDarkenWith == 2)
    mixedRGB.x = fmin(mixedRGB.x, adjustedDonors.z);

  if (redLightenWith == 1)
    mixedRGB.x = fmax(mixedRGB.x, adjustedDonors.y);
  else if (redLightenWith == 2)
    mixedRGB.x = fmax(mixedRGB.x, adjustedDonors.z);

  if (greenDarkenWith == 1)
    mixedRGB.y = fmin(mixedRGB.y, adjustedDonors.x);
  else if (greenDarkenWith == 2)
    mixedRGB.y = fmin(mixedRGB.y, adjustedDonors.z);

  if (greenLightenWith == 1)
    mixedRGB.y = fmax(mixedRGB.y, adjustedDonors.x);
  else if (greenLightenWith == 2)
    mixedRGB.y = fmax(mixedRGB.y, adjustedDonors.z);

  if (blueDarkenWith == 1)
    mixedRGB.z = fmin(mixedRGB.z, adjustedDonors.x);
  else if (blueDarkenWith == 2)
    mixedRGB.z = fmin(mixedRGB.z, adjustedDonors.y);

  if (blueLightenWith == 1)
    mixedRGB.z = fmax(mixedRGB.z, adjustedDonors.x);
  else if (blueLightenWith == 2)
    mixedRGB.z = fmax(mixedRGB.z, adjustedDonors.y);

  float3 result;
  result.x = originalRGB.x * (1.0f - mixingMask) + mixedRGB.x * mixingMask;
  result.y = originalRGB.y * (1.0f - mixingMask) + mixedRGB.y * mixingMask;
  result.z = originalRGB.z * (1.0f - mixingMask) + mixedRGB.z * mixingMask;

  return result;
}

static inline float3 applyChannelReplacement(float3 rgb, int copyRedSource,
                                      int copyGreenSource,
                                      int copyBlueSource) {
  float3 result = rgb;
  if (copyRedSource == 1) result.x = rgb.y;
  else if (copyRedSource == 2) result.x = rgb.z;
  if (copyGreenSource == 1) result.y = rgb.x;
  else if (copyGreenSource == 2) result.y = rgb.z;
  if (copyBlueSource == 1) result.z = rgb.x;
  else if (copyBlueSource == 2) result.z = rgb.y;
  return result;
}

static inline float3 applyChannelRemoval(float3 rgb, int channelRemovalMode) {
  if (channelRemovalMode == 1)
    rgb.x = 0.0f;
  else if (channelRemovalMode == 2)
    rgb.y = 0.0f;
  else if (channelRemovalMode == 3)
    rgb.z = 0.0f;
  else if (channelRemovalMode == 4) {
    rgb.x = rgb.y = rgb.z = 0.0f;
  }
  return rgb;
}

static inline float3 applyExactSourceLuma(float3 rgb, float origLuma, int exactSourceLuma) {
  if (exactSourceLuma == 0) return rgb;
  float curLuma = rgb.x * 0.2126f + rgb.y * 0.7152f + rgb.z * 0.0722f;
  float deltaY = origLuma - curLuma;
  if (!isfinite(deltaY)) return rgb;
  return (float3)(rgb.x + deltaY, rgb.y + deltaY, rgb.z + deltaY);
}

static inline float3 applyChannelIsolation(float3 rgb, float3 origRgb, int x, int width,
                                    __constant const FadedBalancerParams *params) {
  int isolationMode = params->channelIsolation;
  if (isolationMode == 1)
    return (float3)(rgb.x, rgb.x, rgb.x);
  if (isolationMode == 2)
    return (float3)(rgb.y, rgb.y, rgb.y);
  if (isolationMode == 3)
    return (float3)(rgb.z, rgb.z, rgb.z);
  if (isolationMode == 4) {
    float pos = clamp(params->splitWipePos, 0.0f, 1.0f);
    int splitX = (int)(pos * (float)width);
    if (abs(x - splitX) <= 1) return (float3)(0.85f, 0.85f, 0.85f);
    return (x < splitX) ? origRgb : rgb;
  }
  if (isolationMode == 5 || isolationMode == 7) {
    float origLuma = origRgb.x * 0.2126f + origRgb.y * 0.7152f + origRgb.z * 0.0722f;
    float lumaRel = smoothstep01(0.01f, 0.14f, fmax(0.0f, origLuma));
    float maxChan = fmax(origRgb.x, fmax(origRgb.y, origRgb.z));
    float clipRel = 1.0f - smoothstep01(0.95f, 1.05f, maxChan);
    float minHealth = clamp(
        fmin(params->dyeHealthR, fmin(params->dyeHealthG, params->dyeHealthB)),
        0.0f, 1.0f);
    float rec = clamp(params->dyeRecoveryAmount, 0.0f, 1.5f);
    float guard = clamp(params->shadowNoiseGuard, 0.0f, 1.0f);
    float gR = effectiveDensityGain(params->densityGainR, rec, guard, params->workflowMode);
    float gG = effectiveDensityGain(params->densityGainG, rec, guard, params->workflowMode);
    float gB = effectiveDensityGain(params->densityGainB, rec, guard, params->workflowMode);
    float maxEffGain = fmax(gR, fmax(gG, gB));
    float gainRel = clamp(1.0f / fmax(1.0f, 0.5f * (maxEffGain + 1.0f)), 0.15f, 1.0f);
    float rgSpread = fabs(origRgb.x - origRgb.y) / fmax(0.08f, fabs(origLuma));
    float evidence = clamp(
        lumaRel * clipRel * (0.55f * minHealth + 0.45f * gainRel) *
        (0.75f + 0.25f * fmin(1.0f, rgSpread * 2.5f)),
        0.0f, 1.0f);
    if (isolationMode == 7) {
      return (float3)(evidence, evidence, evidence);
    }
    float3 heat;
    if (lumaRel < 0.25f) {
      heat = (float3)(0.12f, 0.24f, 0.65f);
    } else if (clipRel < 0.25f) {
      heat = (float3)(0.95f, 0.25f, 0.85f);
    } else if (evidence < 0.40f) {
      float t = evidence / 0.40f;
      heat = (float3)(0.88f, 0.18f + 0.50f * t, 0.18f - 0.04f * t);
    } else if (evidence < 0.72f) {
      float t = (evidence - 0.40f) / 0.32f;
      heat = (float3)(0.92f - 0.78f * t, 0.68f + 0.10f * t, 0.14f + 0.34f * t);
    } else {
      heat = (float3)(0.14f, 0.78f, 0.48f);
    }
    float baseLuma = clamp(origLuma, 0.0f, 1.0f);
    return (float3)(baseLuma, baseLuma, baseLuma) * 0.35f + heat * 0.65f;
  }
  if (isolationMode == 6) {
    float origLuma = origRgb.x * 0.2126f + origRgb.y * 0.7152f + origRgb.z * 0.0722f;
    float curLuma = rgb.x * 0.2126f + rgb.y * 0.7152f + rgb.z * 0.0722f;
    float3 dChroma = (rgb - (float3)(curLuma, curLuma, curLuma)) -
                     (origRgb - (float3)(origLuma, origLuma, origLuma));
    return (float3)(0.5f, 0.5f, 0.5f) + dChroma * 5.0f;
  }
  return rgb;
}

static inline float diagnosticLogPreview(float value) {
  if (isnan(value) || value <= 0.0f) return 0.0f;
  if (isinf(value)) return 1.0f;
  return 1.0f - 1.0f / (1.0f + value);
}

static inline float3 diagnosticLogPreviewRGB(float3 value) {
  return (float3)(diagnosticLogPreview(value.x), diagnosticLogPreview(value.y),
                  diagnosticLogPreview(value.z));
}

typedef struct {
  float globalOffset, globalHighlights;
  float redOffset, redShadows, redMidtones, redHighlights;
  float greenHighlights;
  float blueShadows, blueHighlights;
  int blueDarkenWith;
} PresetOverrides;

static inline void applyPreset(int preset, __private PresetOverrides *po) {
  if (preset == 0)
    return;

  switch (preset) {
  case 1:
    po->globalOffset = 0.090f;
    po->globalHighlights = 0.920f;
    po->redMidtones = 0.437f;
    po->redHighlights = 1.426f;
    po->blueDarkenWith = 2;
    break;
  case 2:
    po->globalOffset = 0.035f;
    po->redMidtones = 0.325f;
    po->redHighlights = 1.269f;
    po->blueDarkenWith = 2;
    break;
  case 3:
    po->globalOffset = 0.043f;
    po->globalHighlights = 1.112f;
    po->redMidtones = 0.212f;
    po->redHighlights = 1.269f;
    po->blueDarkenWith = 2;
    break;
  case 4:
    po->globalHighlights = 1.089f;
    po->redMidtones = 0.280f;
    po->redHighlights = 1.224f;
    po->blueShadows = -0.050f;
    break;
  case 5:
    po->globalOffset = 0.074f;
    po->globalHighlights = 0.887f;
    po->redOffset = -0.229f;
    po->redShadows = -0.500f;
    po->redMidtones = 1.471f;
    po->redHighlights = 3.000f;
    po->greenHighlights = 0.954f;
    po->blueDarkenWith = 2;
    break;
  case 6:
    po->globalOffset = 0.097f;
    po->globalHighlights = 0.842f;
    po->redMidtones = 0.325f;
    po->redHighlights = 1.000f;
    po->blueHighlights = 1.067f;
    po->blueDarkenWith = 2;
    break;
  case 7:
    po->globalOffset = -0.043f;
    po->redMidtones = 0.617f;
    po->redHighlights = 1.224f;
    break;
  case 8:
    po->globalOffset = 0.120f;
    po->globalHighlights = 0.864f;
    po->redShadows = 0.004f;
    po->redMidtones = 0.235f;
    po->redHighlights = 1.426f;
    po->blueDarkenWith = 2;
    break;
  case 9:
    po->globalOffset = -0.167f;
    po->globalHighlights = 1.067f;
    po->redMidtones = 0.235f;
    po->redHighlights = 1.629f;
    po->blueShadows = -0.260f;
    po->blueHighlights = 1.179f;
    po->blueDarkenWith = 2;
    break;
  case 10:
    po->globalOffset = 0.035f;
    po->globalHighlights = 1.200f;
    po->blueShadows = -0.080f;
    po->blueHighlights = 1.060f;
    po->blueDarkenWith = 2;
    break;
  }
}

__kernel void FadedBalancerKernel(
    __global const float *restrict p_Input,
    __global float *restrict p_Output,
    const int p_Width,
    const int p_Height,
    __constant FadedBalancerParams *params) {

  const int x = get_global_id(0);
  const int y = get_global_id(1);

  if ((x >= p_Width) || (y >= p_Height))
    return;

  const int index = ((y * p_Width) + x) * 4;

  // Load pixel
  float3 origRgb = (float3)(p_Input[index], p_Input[index + 1], p_Input[index + 2]);
  float alpha = p_Input[index + 3];
  float origLuma = origRgb.x * 0.2126f + origRgb.y * 0.7152f + origRgb.z * 0.0722f;
  float3 rgb = origRgb;

  // Apply preset overrides in registers only (avoids spilling the full constant struct)
  PresetOverrides po;
  po.globalOffset = params->globalOffset;
  po.globalHighlights = params->globalHighlights;
  po.redOffset = params->redOffset;
  po.redShadows = params->redShadows;
  po.redMidtones = params->redMidtones;
  po.redHighlights = params->redHighlights;
  po.greenHighlights = params->greenHighlights;
  po.blueShadows = params->blueShadows;
  po.blueHighlights = params->blueHighlights;
  po.blueDarkenWith = params->blueDarkenWith;
  if (params->preset != 0) {
    applyPreset(params->preset, &po);
  }

  // Stage 0a: Optical-density multi-channel unfade + guardrails
  rgb = applyDensityUnfade(rgb, params);
  MatchPixel balanced = applyNeutralEndpoints(&params->balance, rgb.x, rgb.y, rgb.z);
  rgb = (float3)(balanced.r, balanced.g, balanced.b);
  float3 matchKey = rgb;

  // Stage 0b: Progressive two-point channel recovery
  rgb = applyRangeRecovery(rgb, params);

  // 1. Global adjustments
  float3 globalOffset = (float3)(po.globalOffset, po.globalOffset, po.globalOffset);
  float3 globalShadows = (float3)(params->globalShadows, params->globalShadows, params->globalShadows);
  float3 globalMidtones = (float3)(params->globalMidtones, params->globalMidtones, params->globalMidtones);
  float3 globalHighlights = (float3)(po.globalHighlights, po.globalHighlights, po.globalHighlights);

  rgb = applyLGGO(rgb, globalOffset, globalShadows, globalMidtones, globalHighlights);

  // 2. Fade correction
  rgb = applyFadeCorrection(rgb, params->fadeCorrection);

  float preChannelLuma = rgb.x * 0.2126f + rgb.y * 0.7152f + rgb.z * 0.0722f;

  // 3. Per-channel processing
  rgb = applyLGGO(
      rgb,
      (float3)(po.redOffset, params->greenOffset, params->blueOffset),
      (float3)(po.redShadows, params->greenShadows, po.blueShadows),
      (float3)(po.redMidtones, params->greenMidtones, params->blueMidtones),
      (float3)(po.redHighlights, po.greenHighlights, po.blueHighlights));

  // 4. Luminance preservation (optional)
  if (params->preserveLuminance) {
    float postChannelLuma = rgb.x * 0.2126f + rgb.y * 0.7152f + rgb.z * 0.0722f;
    if (fabs(postChannelLuma) > 1e-9f) {
      float lumaScale = preChannelLuma / postChannelLuma;
      rgb *= lumaScale;
    }
  }

  float mixingMask = mixingTonalMask(rgb, params->mixingShadowsStrength,
                                     params->mixingHighlightsStrength);

  // 5. Channel Mixer
  rgb = applyChannelMixer(rgb, params->redOutGreenIn, params->redOutBlueIn,
                          params->greenOutRedIn, params->greenOutBlueIn,
                          params->blueOutRedIn, params->blueOutGreenIn,
                          params->donorLuminanceAdjust, mixingMask);

  // 6. Enhanced Channel Mixing
  int blueDarkenWith_l = params->blueDarkenWith;
  if (params->preset >= 1 && params->preset <= 10) {
    blueDarkenWith_l = po.blueDarkenWith;
  }

  rgb = applyEnhancedMixing(
      rgb, params->redDarkenWith, params->redLightenWith, params->greenDarkenWith,
      params->greenLightenWith, blueDarkenWith_l, params->blueLightenWith,
      params->mixingShadowsStrength, params->mixingHighlightsStrength,
      params->donorLuminanceAdjust);

  // 7. Channel replacement
  rgb = applyChannelReplacement(rgb, params->copyRedSource,
                                params->copyGreenSource,
                                params->copyBlueSource);

  // 8. Channel removal
  rgb = applyChannelRemoval(rgb, params->channelRemovalMode);

  // 8b. Exact Source-Luminance Contract (optional)
  rgb = applyExactSourceLuma(rgb, origLuma, params->exactSourceLuma);
  MatchPixel matched = applyReferenceMatch(&params->reference, origRgb.x, origRgb.z, origLuma, matchKey.x, matchKey.y, matchKey.z, rgb.x, rgb.y, rgb.z);
  rgb = (float3)(matched.r, matched.g, matched.b);

  // 9. Channel Isolation & v1.8 Diagnostic Inspection Modes
  rgb = applyChannelIsolation(rgb, origRgb, x, p_Width, params);

  // 10. Optional diagnostic log preview
  if (params->outputToCineon) {
    rgb = diagnosticLogPreviewRGB(rgb);
  }

  // Write output
  p_Output[index] = rgb.x;
  p_Output[index + 1] = rgb.y;
  p_Output[index + 2] = rgb.z;
  p_Output[index + 3] = alpha;
}

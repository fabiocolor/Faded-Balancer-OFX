#ifndef FADED_BALANCER_METAL_KERNEL_H
#define FADED_BALANCER_METAL_KERNEL_H

#if defined(WITH_METAL) && defined(__APPLE__)

static const char *kernelSourceMetal = R"METAL(
#include <metal_stdlib>
using namespace metal;
#define FB_INLINE inline
#define FB_ADDRESS constant
#define FB_EXP exp
#define FB_LOG log
#define FB_SQRT sqrt
#define FB_ATAN2 atan2
#define FB_COS cos
#define FB_SIN sin
#define FB_FLOOR floor
)METAL"
#define FB_MATCH_CODE(...) #__VA_ARGS__
#include "FadedBalancerMatch.inc"
#undef FB_MATCH_CODE
R"METAL(

struct FadedBalancerParams {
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
};

float safeSignedPow(float value, float exponent) {
    if (!isfinite(value) || !isfinite(exponent) || abs(exponent - 1.0f) <= 1e-7f)
        return value;
    float magnitude = pow(abs(value), exponent);
    if (!isfinite(magnitude)) return value;
    return value < 0.0f ? -magnitude : magnitude;
}

float intensityToDensity(float value) {
    const float eps = 1e-4f;
    const float invLn10 = 0.4342944819f;
    if (!isfinite(value)) return 0.0f;
    if (value > eps) return -log10(value);
    return 4.0f - (value - eps) * (invLn10 / eps);
}

float densityToIntensity(float density) {
    const float eps = 1e-4f;
    const float ln10 = 2.302585093f;
    if (!isfinite(density)) return 0.0f;
    if (density < 4.0f) {
        float val = pow(10.0f, -density);
        return isfinite(val) ? val : 0.0f;
    }
    return eps - (density - 4.0f) * (eps * ln10);
}

float smoothstep01(float edge0, float edge1, float x) {
    float span = edge1 - edge0;
    if (span <= 1e-7f) return x >= edge1 ? 1.0f : 0.0f;
    float t = clamp((x - edge0) / span, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}


// Midtone curvature on normalized density (mirrors fbdensity::densityCurve):
// Schlick bias, endpoints fixed, linear extension outside [0, 1].
float densityCurve(float u, float gamma) {
  if (!isfinite(u)) return u;
  float gm = min(max(gamma, 0.4f), 2.5f);
  if (abs(gm - 1.0f) <= 1e-6f) return u;
  float k1 = pow(2.0f, gm) - 1.0f;
  float k = k1 - 1.0f;
  if (u < 0.0f) return u / k1;
  if (u > 1.0f) return 1.0f + (u - 1.0f) * k1;
  return u / (k * (1.0f - u) + 1.0f);
}

float effectiveDensityGain(float solvedGain, float dyeRecoveryAmount,
                           float shadowNoiseGuard, int workflowMode) {
    float g = isfinite(solvedGain) ? max(0.25f, solvedGain) : 1.0f;
    float rec = clamp(dyeRecoveryAmount, 0.0f, 1.5f);
    float scaled = 1.0f + (g - 1.0f) * rec;
    float guard = clamp(shadowNoiseGuard, 0.0f, 1.0f);
    float maxCap = 6.0f - 3.8f * guard;
    if (workflowMode == 1) maxCap = min(maxCap, 2.2f);
    return clamp(scaled, 0.25f, maxCap);
}

float3 applyDensityUnfade(float3 rgb, constant FadedBalancerParams &params) {
    if (params.workflowMode == 2) return rgb;
    if (!isfinite(params.autoUnfadeStrength)) return rgb;
    float strength = clamp(params.autoUnfadeStrength, 0.0f, 1.0f);
    if (strength <= 1e-6f) return rgb;

    bool isIdentityDensity =
        abs(params.densityBaseR) <= 1e-6f &&
        abs(params.densityBaseG) <= 1e-6f &&
        abs(params.densityBaseB) <= 1e-6f &&
        abs(params.densityGainR - 1.0f) <= 1e-6f &&
        abs(params.densityGainG - 1.0f) <= 1e-6f &&
        abs(params.densityGainB - 1.0f) <= 1e-6f &&
        abs(params.densityGammaR - 1.0f) <= 1e-6f &&
        abs(params.densityGammaG - 1.0f) <= 1e-6f &&
        abs(params.densityGammaB - 1.0f) <= 1e-6f &&
        abs(params.densityCrosstalk) <= 1e-6f;
    // The tone balance curve (Auto Balance default) replaces the legacy curve.
    const int toneOn = params.tone.on != 0;
    if (isIdentityDensity && !toneOn) return rgb;

    float neutrality = clamp(params.castNeutrality, 0.0f, 1.0f);
    float rec = clamp(params.dyeRecoveryAmount, 0.0f, 1.5f);
    float guard = clamp(params.shadowNoiseGuard, 0.0f, 1.0f);

    float tR, tG, tB;
    if (toneOn) {
      MatchPixel td = applyToneBalance(&params.tone, intensityToDensity(rgb.r),
          intensityToDensity(rgb.g), intensityToDensity(rgb.b));
      tR = densityToIntensity(td.r);
      tG = densityToIntensity(td.g);
      tB = densityToIntensity(td.b);
    } else {
      float3 d = float3(intensityToDensity(rgb.r),
                        intensityToDensity(rgb.g),
                        intensityToDensity(rgb.b));

      float3 d1 = float3(d.r - params.densityBaseR,
                         d.g - params.densityBaseG,
                         d.b - params.densityBaseB);

      float k = clamp(params.densityCrosstalk, 0.0f, 1.0f) *
                min(rec, 1.25f) * 0.12f;
      float3 d2 = d1;
      if (k > 1e-6f) {
          d2.r = (d1.r - k * (0.30f * d1.g + 0.05f * d1.b)) / (1.0f - k * 0.35f);
          d2.g = (d1.g - k * (0.45f * d1.r + 0.25f * d1.b)) / (1.0f - k * 0.70f);
          d2.b = (d1.b - k * (0.10f * d1.r + 0.65f * d1.g)) / (1.0f - k * 0.75f);
      }

      float gR = effectiveDensityGain(params.densityGainR, rec, guard, params.workflowMode);
      float gG = effectiveDensityGain(params.densityGainG, rec, guard, params.workflowMode);
      float gB = effectiveDensityGain(params.densityGainB, rec, guard, params.workflowMode);
      if (params.workflowMode == 1) {
          gB = min(gB, 1.85f);
      }

      // Fixed curve span: kCurveSpan in FadedBalancerDensitySolver.h.
      const float curveSpan = 1.0f;
      float gmR = min(max(params.densityGammaR, 0.4f), 2.5f);
      float gmG = min(max(params.densityGammaG, 0.4f), 2.5f);
      float gmB = min(max(params.densityGammaB, 0.4f), 2.5f);
      float d3R = params.densityAnchorR + curveSpan * densityCurve((d2.r - params.densityAnchorR) * gR / curveSpan, gmR);
      float d3G = params.densityAnchorG + curveSpan * densityCurve((d2.g - params.densityAnchorG) * gG / curveSpan, gmG);
      float d3B = params.densityAnchorB + curveSpan * densityCurve((d2.b - params.densityAnchorB) * gB / curveSpan, gmB);

      tR = densityToIntensity(d3R);
      tG = densityToIntensity(d3G);
      tB = densityToIntensity(d3B);
    }

    float origLuma = dot(rgb, float3(0.2126f, 0.7152f, 0.0722f));

    // Pre-Balance for ML: protect reliable surviving Red-Green separation from sign flip
    if (params.workflowMode == 1) {
        float rgSrc = rgb.r - rgb.g;
        float rgOut = tR - tG;
        float litWeight = smoothstep01(0.06f, 0.20f, origLuma);
        if (litWeight > 0.0f && abs(rgSrc) > 0.04f && (rgSrc * rgOut < 0.0f)) {
            float deltaRG = -0.5f * rgOut * litWeight;
            tR += 0.5f * deltaRG;
            tG -= 0.5f * deltaRG;
        }
    }

    // Shadow & noise guard: near black, pull the corrected colour toward its
    // own luminance so faded-channel grain and leftover veils vanish.
    float floorThreshold = 0.015f + 0.105f * guard;
    float shadowWeight = smoothstep01(0.0f, floorThreshold, max(0.0f, origLuma));
    float desat = min(1.0f, 2.0f * guard) * (1.0f - shadowWeight);
    if (desat > 0.0f) {
        float tY = tR * 0.2126f + tG * 0.7152f + tB * 0.0722f;
        tR += (tY - tR) * desat;
        tG += (tY - tG) * desat;
        tB += (tY - tB) * desat;
    }

  if (neutrality < 1.0f) {
    float shiftY = .2126f*tR + .7152f*tG + .0722f*tB - origLuma;
    tR += (1.0f-neutrality) * (rgb.r + shiftY - tR);
    tG += (1.0f-neutrality) * (rgb.g + shiftY - tG);
    tB += (1.0f-neutrality) * (rgb.b + shiftY - tB);
  }
    float3 result = float3(rgb.r + (tR - rgb.r) * strength,
                           rgb.g + (tG - rgb.g) * strength,
                           rgb.b + (tB - rgb.b) * strength);
    if (!all(isfinite(result))) return rgb;
    return result;
}

float recoveryChannelValue(float3 value, int channel) {
    return channel == 0 ? value.r : (channel == 1 ? value.g : value.b);
}

float recoveryReferenceValue(float3 value, int channel, int reference) {
    int explicitChannel = reference - 1;
    if (explicitChannel >= 0 && explicitChannel <= 2 && explicitChannel != channel)
        return recoveryChannelValue(value, explicitChannel);
    if (channel == 0) return 0.5f * (value.g + value.b);
    if (channel == 1) return 0.5f * (value.r + value.b);
    return 0.5f * (value.r + value.g);
}

int recoveryTargetChannel(float3 darkSample, float3 brightSample,
                          int mode, int reference, bool brightReady) {
    if (mode >= 2 && mode <= 4) return mode - 2;
    if (mode != 1) return -1;
    float dark[3] = {darkSample.r, darkSample.g, darkSample.b};
    float bright[3] = {brightSample.r, brightSample.g, brightSample.b};
    float scores[3] = {0.0f, 0.0f, 0.0f};
    for (int channel = 0; channel < 3; ++channel) {
        int peerA = channel == 0 ? 1 : 0;
        int peerB = channel == 2 ? 1 : 2;
        if (channel == 1) peerB = 2;
        if (!brightReady) {
            float peerMin = min(dark[peerA], dark[peerB]);
            float peerMax = max(dark[peerA], dark[peerB]);
            scores[channel] = max(0.0f,
                max(peerMin - dark[channel], dark[channel] - peerMax));
        } else {
            float spans[3] = {bright[0] - dark[0], bright[1] - dark[1],
                              bright[2] - dark[2]};
            float referenceSpan = recoveryReferenceValue(brightSample, channel, reference) -
                                  recoveryReferenceValue(darkSample, channel, reference);
            if (spans[channel] <= 1e-6f || referenceSpan <= 1e-6f) continue;
            float spanMargin = (min(spans[peerA], spans[peerB]) - spans[channel]) /
                               referenceSpan;
            float darkMargin = (min(dark[peerA], dark[peerB]) - dark[channel]) /
                               referenceSpan;
            float brightMargin = (min(bright[peerA], bright[peerB]) - bright[channel]) /
                                 referenceSpan;
            scores[channel] = max(0.0f,
                max(spanMargin, min(darkMargin, brightMargin)));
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

float3 applyRangeRecovery(float3 color, constant FadedBalancerParams &params) {
    if (params.rangeRecoveryMode == 0 || params.rangeRecoveryStrength <= 0.0f ||
        !isfinite(params.rangeRecoveryStrength) ||
        !isfinite(params.rangeRecoveryMaxGain)) return color;
    float3 darkSample = float3(params.rangeRecoveryDarkR,
        params.rangeRecoveryDarkG, params.rangeRecoveryDarkB);
    float3 brightSample = float3(params.rangeRecoveryBrightR,
        params.rangeRecoveryBrightG, params.rangeRecoveryBrightB);
    if (!all(isfinite(darkSample)) || !all(isfinite(brightSample))) return color;
    float darkDistance = max(abs(darkSample.r),
        max(abs(darkSample.g), abs(darkSample.b)));
    if (darkDistance <= 1e-6f) return color;
    float brightDistance = max(abs(brightSample.r - 1.0f),
        max(abs(brightSample.g - 1.0f), abs(brightSample.b - 1.0f)));
    bool brightReady = brightDistance > 1e-6f;
    if (brightReady && (brightSample.r <= darkSample.r + 1e-6f ||
        brightSample.g <= darkSample.g + 1e-6f ||
        brightSample.b <= darkSample.b + 1e-6f)) return color;
    int channel = recoveryTargetChannel(darkSample, brightSample,
        params.rangeRecoveryMode, params.rangeRecoveryReference, brightReady);
    if (channel < 0) return color;
    float input = recoveryChannelValue(color, channel);
    float referenceBlack = recoveryReferenceValue(
        darkSample, channel, params.rangeRecoveryReference);
    float darkOffset = referenceBlack - recoveryChannelValue(darkSample, channel);
    float mapped = input + darkOffset;
    if (brightReady) {
        float referenceWhite = recoveryReferenceValue(
            brightSample, channel, params.rangeRecoveryReference);
        float targetSpan = recoveryChannelValue(brightSample, channel) +
                           darkOffset - referenceBlack;
        float referenceSpan = referenceWhite - referenceBlack;
        if (targetSpan <= 1e-6f || referenceSpan <= 1e-6f) return color;
        float rawGain = referenceSpan / targetSpan;
        if (!isfinite(rawGain) || rawGain <= 0.0f) return color;
        float gain = min(rawGain, max(1.0f,
            min(params.rangeRecoveryMaxGain, 8.0f)));
        mapped = referenceBlack + (mapped - referenceBlack) * gain;
    }
    float strength = clamp(params.rangeRecoveryStrength, 0.0f, 1.0f);
    float output = input + strength * (mapped - input);
    if (!isfinite(output) && isfinite(input)) return color;
    if (channel == 0) color.r = output;
    else if (channel == 1) color.g = output;
    else color.b = output;
    return color;
}

float3 applyLGGO(float3 rgb, float3 offset, float3 lift,
                 float3 gamma, float3 gain) {
    rgb += offset;
    rgb += lift;
    rgb.r = safeSignedPow(rgb.r, 1.0f / gamma.r);
    rgb.g = safeSignedPow(rgb.g, 1.0f / gamma.g);
    rgb.b = safeSignedPow(rgb.b, 1.0f / gamma.b);
    return rgb * gain;
}

float3 applyFadeCorrection(float3 rgb, float fadeCorrection) {
    if (fadeCorrection <= 0.0f || !isfinite(fadeCorrection)) return rgb;
    float amount = clamp(fadeCorrection, 0.0f, 1.0f);
    float luma = dot(rgb, float3(0.2126f, 0.7152f, 0.0722f));
    float boundedLuma = clamp(luma, 0.0f, 1.0f);
    float contrasted = boundedLuma * boundedLuma * (3.0f - 2.0f * boundedLuma);
    float finalLuma = mix(luma, luma + contrasted - boundedLuma, amount);
    float3 adjusted = float3(luma) + (rgb - float3(luma)) *
                      (1.0f + amount * amount);
    float newLuma = dot(adjusted, float3(0.2126f, 0.7152f, 0.0722f));
    if (abs(newLuma) > 1e-9f) adjusted *= finalLuma / newLuma;
    return adjusted;
}

float mixingTonalMask(float3 rgb, float shadowStrength, float highlightStrength) {
    float luma = dot(rgb, float3(0.2126f, 0.7152f, 0.0722f));
    float bounded = clamp(luma, 0.0f, 1.0f);
    float highlightMask = bounded * bounded;
    return clamp((1.0f - highlightMask) * shadowStrength +
                 highlightMask * highlightStrength, 0.0f, 1.0f);
}

float3 applyChannelMixer(float3 rgb, constant FadedBalancerParams &params,
                         float mask) {
    float3 candidate;
    candidate.r = rgb.r + (rgb.g * params.redOutGreenIn +
                           rgb.b * params.redOutBlueIn) * params.donorLuminanceAdjust;
    candidate.g = rgb.g + (rgb.r * params.greenOutRedIn +
                           rgb.b * params.greenOutBlueIn) * params.donorLuminanceAdjust;
    candidate.b = rgb.b + (rgb.r * params.blueOutRedIn +
                           rgb.g * params.blueOutGreenIn) * params.donorLuminanceAdjust;
    return mix(rgb, candidate, mask);
}

float3 applyEnhancedMixing(float3 rgb, constant FadedBalancerParams &params) {
    float mask = mixingTonalMask(rgb, params.mixingShadowsStrength,
                                 params.mixingHighlightsStrength);
    float3 candidate = rgb;
    float3 donors = rgb * params.donorLuminanceAdjust;
    if (params.redDarkenWith == 1) candidate.r = min(candidate.r, donors.g);
    else if (params.redDarkenWith == 2) candidate.r = min(candidate.r, donors.b);
    if (params.redLightenWith == 1) candidate.r = max(candidate.r, donors.g);
    else if (params.redLightenWith == 2) candidate.r = max(candidate.r, donors.b);
    if (params.greenDarkenWith == 1) candidate.g = min(candidate.g, donors.r);
    else if (params.greenDarkenWith == 2) candidate.g = min(candidate.g, donors.b);
    if (params.greenLightenWith == 1) candidate.g = max(candidate.g, donors.r);
    else if (params.greenLightenWith == 2) candidate.g = max(candidate.g, donors.b);
    if (params.blueDarkenWith == 1) candidate.b = min(candidate.b, donors.r);
    else if (params.blueDarkenWith == 2) candidate.b = min(candidate.b, donors.g);
    if (params.blueLightenWith == 1) candidate.b = max(candidate.b, donors.r);
    else if (params.blueLightenWith == 2) candidate.b = max(candidate.b, donors.g);
    return mix(rgb, candidate, mask);
}

float3 applyReplacement(float3 rgb, constant FadedBalancerParams &params) {
    float3 result = rgb;
    if (params.copyRedSource == 1) result.r = rgb.g;
    else if (params.copyRedSource == 2) result.r = rgb.b;
    if (params.copyGreenSource == 1) result.g = rgb.r;
    else if (params.copyGreenSource == 2) result.g = rgb.b;
    if (params.copyBlueSource == 1) result.b = rgb.r;
    else if (params.copyBlueSource == 2) result.b = rgb.g;
    return result;
}

float3 applyExactSourceLuma(float3 rgb, float origLuma, int exactSourceLuma) {
    if (exactSourceLuma == 0) return rgb;
    float curLuma = dot(rgb, float3(0.2126f, 0.7152f, 0.0722f));
    float deltaY = origLuma - curLuma;
    if (!isfinite(deltaY)) return rgb;
    return rgb + float3(deltaY);
}

float diagnosticLogPreview(float value) {
    if (isnan(value) || value <= 0.0f) return 0.0f;
    if (isinf(value)) return 1.0f;
    return 1.0f - 1.0f / (1.0f + value);
}

kernel void FadedBalancerKernel(
    constant int &width [[buffer(11)]],
    constant int &height [[buffer(12)]],
    constant FadedBalancerParams &params [[buffer(13)]],
    const device float *input [[buffer(0)]],
    device float *output [[buffer(8)]],
    uint2 id [[thread_position_in_grid]]) {
    if (id.x >= uint(width) || id.y >= uint(height)) return;
    int index = (int(id.y) * width + int(id.x)) * 4;
    float3 origRgb = float3(input[index], input[index + 1], input[index + 2]);
    float alpha = input[index + 3];
    float origLuma = dot(origRgb, float3(0.2126f, 0.7152f, 0.0722f));
    float3 rgb = origRgb;

    rgb = applyDensityUnfade(rgb, params);
    MatchPixel balanced = applyNeutralEndpoints(&params.balance, rgb.r, rgb.g, rgb.b);
    rgb = float3(balanced.r, balanced.g, balanced.b);
    float3 matchKey = rgb;
    rgb = applyRangeRecovery(rgb, params);
    rgb = applyLGGO(rgb, float3(params.globalOffset),
        float3(params.globalShadows), float3(params.globalMidtones),
        float3(params.globalHighlights));
    rgb = applyFadeCorrection(rgb, params.fadeCorrection);
    float preChannelLuma = dot(rgb, float3(0.2126f, 0.7152f, 0.0722f));
    rgb = applyLGGO(rgb,
        float3(params.redOffset, params.greenOffset, params.blueOffset),
        float3(params.redShadows, params.greenShadows, params.blueShadows),
        float3(params.redMidtones, params.greenMidtones, params.blueMidtones),
        float3(params.redHighlights, params.greenHighlights, params.blueHighlights));
    if (params.preserveLuminance != 0) {
        float postChannelLuma = dot(rgb, float3(0.2126f, 0.7152f, 0.0722f));
        if (abs(postChannelLuma) > 1e-9f) rgb *= preChannelLuma / postChannelLuma;
    }
    float matrixMask = mixingTonalMask(rgb, params.mixingShadowsStrength,
                                       params.mixingHighlightsStrength);
    rgb = applyChannelMixer(rgb, params, matrixMask);
    rgb = applyEnhancedMixing(rgb, params);
    rgb = applyReplacement(rgb, params);
    if (params.channelRemovalMode == 1 || params.channelRemovalMode == 4) rgb.r = 0.0f;
    if (params.channelRemovalMode == 2 || params.channelRemovalMode == 4) rgb.g = 0.0f;
    if (params.channelRemovalMode == 3 || params.channelRemovalMode == 4) rgb.b = 0.0f;
    rgb = applyExactSourceLuma(rgb, origLuma, params.exactSourceLuma);
  MatchPixel matched = applyReferenceMatch(&params.reference, origRgb.r, origRgb.b, origLuma, matchKey.r, matchKey.g, matchKey.b, rgb.r, rgb.g, rgb.b);
  rgb = float3(matched.r, matched.g, matched.b);
    if (params.channelIsolation == 1) rgb = float3(rgb.r);
    else if (params.channelIsolation == 2) rgb = float3(rgb.g);
    else if (params.channelIsolation == 3) rgb = float3(rgb.b);
    else if (params.channelIsolation == 4) {
        float pos = clamp(params.splitWipePos, 0.0f, 1.0f);
        int splitX = int(pos * float(width));
        int px = int(id.x);
        if (abs(px - splitX) <= 1) rgb = float3(0.85f);
        else rgb = (px < splitX) ? origRgb : rgb;
    } else if (params.channelIsolation == 5 || params.channelIsolation == 7) {
        float lumaRel = smoothstep01(0.01f, 0.14f, max(0.0f, origLuma));
        float maxChan = max(origRgb.r, max(origRgb.g, origRgb.b));
        float clipRel = 1.0f - smoothstep01(0.95f, 1.05f, maxChan);
        float minHealth = clamp(
            min(params.dyeHealthR, min(params.dyeHealthG, params.dyeHealthB)),
            0.0f, 1.0f);
        float rec = clamp(params.dyeRecoveryAmount, 0.0f, 1.5f);
        float guard = clamp(params.shadowNoiseGuard, 0.0f, 1.0f);
        float gR = effectiveDensityGain(params.densityGainR, rec, guard, params.workflowMode);
        float gG = effectiveDensityGain(params.densityGainG, rec, guard, params.workflowMode);
        float gB = effectiveDensityGain(params.densityGainB, rec, guard, params.workflowMode);
        float maxEffGain = max(gR, max(gG, gB));
        float gainRel = clamp(1.0f / max(1.0f, 0.5f * (maxEffGain + 1.0f)), 0.15f, 1.0f);
        float rgSpread = abs(origRgb.r - origRgb.g) / max(0.08f, abs(origLuma));
        float evidence = clamp(
            lumaRel * clipRel * (0.55f * minHealth + 0.45f * gainRel) *
            (0.75f + 0.25f * min(1.0f, rgSpread * 2.5f)),
            0.0f, 1.0f);
        if (params.channelIsolation == 7) {
            rgb = float3(evidence);
        } else {
            float3 heat;
            if (lumaRel < 0.25f) {
                heat = float3(0.12f, 0.24f, 0.65f);
            } else if (clipRel < 0.25f) {
                heat = float3(0.95f, 0.25f, 0.85f);
            } else if (evidence < 0.40f) {
                float t = evidence / 0.40f;
                heat = float3(0.88f, 0.18f + 0.50f * t, 0.18f - 0.04f * t);
            } else if (evidence < 0.72f) {
                float t = (evidence - 0.40f) / 0.32f;
                heat = float3(0.92f - 0.78f * t, 0.68f + 0.10f * t, 0.14f + 0.34f * t);
            } else {
                heat = float3(0.14f, 0.78f, 0.48f);
            }
            float baseLuma = clamp(origLuma, 0.0f, 1.0f);
            rgb = float3(baseLuma) * 0.35f + heat * 0.65f;
        }
    } else if (params.channelIsolation == 6) {
        float curLuma = dot(rgb, float3(0.2126f, 0.7152f, 0.0722f));
        float3 dChroma = (rgb - float3(curLuma)) - (origRgb - float3(origLuma));
        rgb = float3(0.5f) + dChroma * 5.0f;
    }
    if (params.outputToCineon != 0) {
        rgb = float3(diagnosticLogPreview(rgb.r),
                     diagnosticLogPreview(rgb.g),
                     diagnosticLogPreview(rgb.b));
    }
    output[index] = rgb.r;
    output[index + 1] = rgb.g;
    output[index + 2] = rgb.b;
    output[index + 3] = alpha;
}
)METAL";

#endif
#endif

/*
 FadedBalancerOpenCL.cl
 Faded Balancer PRO - OpenCL Kernel
 Copyright (c) 2024 Fabio Color. All rights reserved.

 OpenCL implementation for cross-platform GPU acceleration
 Compatible with: AMD GPUs, Intel GPUs, and other OpenCL 1.2+ devices
*/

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
  int preserveLuminance; // Using int instead of bool for better OpenCL compatibility
  float redOutGreenIn, redOutBlueIn, greenOutRedIn;
  float greenOutBlueIn, blueOutRedIn, blueOutGreenIn;
  int redDarkenWith, redLightenWith, greenDarkenWith, greenLightenWith;
  int blueDarkenWith, blueLightenWith;
  int copyRedSource, copyGreenSource, copyBlueSource;
  int channelRemovalMode;
  int channelIsolation;
  float mixingShadowsStrength, mixingHighlightsStrength, donorLuminanceAdjust;
  int outputToCineon; // Using int instead of bool for better OpenCL compatibility
  float gain;
} FadedBalancerParams;

// Device functions
inline float safeSignedPow(float value, float exponent) {
  if (!isfinite(value) || !isfinite(exponent) || fabs(exponent - 1.0f) <= 1e-7f)
    return value;
  float magnitude = pow(fabs(value), exponent);
  if (!isfinite(magnitude)) return value;
  return value < 0.0f ? -magnitude : magnitude;
}

inline float recoveryChannelValue(float3 value, int channel) {
  return channel == 0 ? value.x : (channel == 1 ? value.y : value.z);
}

inline float recoveryReferenceValue(float3 value, int channel, int reference) {
  int explicitChannel = reference - 1;
  if (explicitChannel >= 0 && explicitChannel <= 2 && explicitChannel != channel)
    return recoveryChannelValue(value, explicitChannel);
  if (channel == 0) return 0.5f * (value.y + value.z);
  if (channel == 1) return 0.5f * (value.x + value.z);
  return 0.5f * (value.x + value.y);
}

inline int recoveryTargetChannel(float3 darkSample, float3 brightSample,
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

inline float3 applyRangeRecovery(float3 color,
                                 __private const FadedBalancerParams *params) {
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

inline float3 applyLGGO(float3 rgb, float3 offset, float3 shadows,
                        float3 midtones, float3 highlights) {
  rgb += offset;
  rgb += shadows;
  rgb.x = safeSignedPow(rgb.x, 1.0f / midtones.x);
  rgb.y = safeSignedPow(rgb.y, 1.0f / midtones.y);
  rgb.z = safeSignedPow(rgb.z, 1.0f / midtones.z);
  rgb *= highlights;
  return rgb;
}

inline float3 applyFadeCorrection(float3 rgb, float fadeCorrection) {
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

inline float3 applyChannelMixer(float3 rgb, float redOutGreenIn, float redOutBlueIn,
                                float greenOutRedIn, float greenOutBlueIn,
                                float blueOutRedIn, float blueOutGreenIn,
                                float donorLuminance, float mask) {
  float3 newRgb;
  newRgb.x = rgb.x + (rgb.y * redOutGreenIn + rgb.z * redOutBlueIn) * donorLuminance;
  newRgb.y = rgb.y + (rgb.x * greenOutRedIn + rgb.z * greenOutBlueIn) * donorLuminance;
  newRgb.z = rgb.z + (rgb.x * blueOutRedIn + rgb.y * blueOutGreenIn) * donorLuminance;
  return rgb + (newRgb - rgb) * mask;
}

inline float mixingTonalMask(float3 rgb, float shadowStrength,
                             float highlightStrength) {
  float luma = rgb.x * 0.2126f + rgb.y * 0.7152f + rgb.z * 0.0722f;
  float bounded = clamp(luma, 0.0f, 1.0f);
  float highlightMask = bounded * bounded;
  return clamp((1.0f - highlightMask) * shadowStrength +
               highlightMask * highlightStrength, 0.0f, 1.0f);
}

inline float3 applyEnhancedMixing(
    float3 rgb, int redDarkenWith, int redLightenWith, int greenDarkenWith,
    int greenLightenWith, int blueDarkenWith, int blueLightenWith,
    float shadowStrength, float highlightStrength, float donorLuminance) {
  float mixingMask = mixingTonalMask(rgb, shadowStrength, highlightStrength);

  float3 originalRGB = rgb;
  float3 mixedRGB = rgb;
  float3 adjustedDonors = rgb * donorLuminance;

  // Red
  if (redDarkenWith == 1)
    mixedRGB.x = fmin(mixedRGB.x, adjustedDonors.y); // Green
  else if (redDarkenWith == 2)
    mixedRGB.x = fmin(mixedRGB.x, adjustedDonors.z); // Blue

  if (redLightenWith == 1)
    mixedRGB.x = fmax(mixedRGB.x, adjustedDonors.y);
  else if (redLightenWith == 2)
    mixedRGB.x = fmax(mixedRGB.x, adjustedDonors.z);

  // Green
  if (greenDarkenWith == 1)
    mixedRGB.y = fmin(mixedRGB.y, adjustedDonors.x); // Red
  else if (greenDarkenWith == 2)
    mixedRGB.y = fmin(mixedRGB.y, adjustedDonors.z); // Blue

  if (greenLightenWith == 1)
    mixedRGB.y = fmax(mixedRGB.y, adjustedDonors.x);
  else if (greenLightenWith == 2)
    mixedRGB.y = fmax(mixedRGB.y, adjustedDonors.z);

  // Blue
  if (blueDarkenWith == 1)
    mixedRGB.z = fmin(mixedRGB.z, adjustedDonors.x); // Red
  else if (blueDarkenWith == 2)
    mixedRGB.z = fmin(mixedRGB.z, adjustedDonors.y); // Green

  if (blueLightenWith == 1)
    mixedRGB.z = fmax(mixedRGB.z, adjustedDonors.x);
  else if (blueLightenWith == 2)
    mixedRGB.z = fmax(mixedRGB.z, adjustedDonors.y);

  // Mix based on mask
  // mix(x, y, a) = x * (1-a) + y * a
  float3 result;
  result.x = originalRGB.x * (1.0f - mixingMask) + mixedRGB.x * mixingMask;
  result.y = originalRGB.y * (1.0f - mixingMask) + mixedRGB.y * mixingMask;
  result.z = originalRGB.z * (1.0f - mixingMask) + mixedRGB.z * mixingMask;

  return result;
}

inline float3 applyChannelReplacement(float3 rgb, int copyRedSource,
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

inline float3 applyChannelRemoval(float3 rgb, int channelRemovalMode) {
  if (channelRemovalMode == 1)
    rgb.x = 0.0f; // Remove red
  else if (channelRemovalMode == 2)
    rgb.y = 0.0f; // Remove green
  else if (channelRemovalMode == 3)
    rgb.z = 0.0f;                     // Remove blue
  else if (channelRemovalMode == 4) { // Remove all
    rgb.x = rgb.y = rgb.z = 0.0f;
  }
  return rgb;
}

inline float3 applyChannelIsolation(float3 rgb, int isolationMode) {
  if (isolationMode == 1)
    return (float3)(rgb.x, rgb.x, rgb.x); // Isolate red
  if (isolationMode == 2)
    return (float3)(rgb.y, rgb.y, rgb.y); // Isolate green
  if (isolationMode == 3)
    return (float3)(rgb.z, rgb.z, rgb.z); // Isolate blue
  return rgb;
}

inline float diagnosticLogPreview(float value) {
  if (isnan(value) || value <= 0.0f) return 0.0f;
  if (isinf(value)) return 1.0f;
  return 1.0f - 1.0f / (1.0f + value);
}

inline float3 diagnosticLogPreviewRGB(float3 value) {
  return (float3)(diagnosticLogPreview(value.x), diagnosticLogPreview(value.y),
                  diagnosticLogPreview(value.z));
}

inline void applyPreset(int preset, __private FadedBalancerParams *params) {
  if (preset == 0)
    return;

  switch (preset) {
  case 1: // Red Compress Mid
    params->globalOffset = 0.090f;
    params->globalHighlights = 0.920f;
    params->redMidtones = 0.437f;
    params->redHighlights = 1.426f;
    params->blueDarkenWith = 2;
    break;
  case 2: // Balanced Aggregate
    params->globalOffset = 0.035f;
    params->redMidtones = 0.325f;
    params->redHighlights = 1.269f;
    params->blueDarkenWith = 2;
    break;
  case 3: // Red Compress Hi Lift
    params->globalOffset = 0.043f;
    params->globalHighlights = 1.112f;
    params->redMidtones = 0.212f;
    params->redHighlights = 1.269f;
    params->blueDarkenWith = 2;
    break;
  case 4: // Red Comp Blue Tweak
    params->globalHighlights = 1.089f;
    params->redMidtones = 0.280f;
    params->redHighlights = 1.224f;
    params->blueShadows = -0.050f;
    break;
  case 5: // Heavy Red Crush
    params->globalOffset = 0.074f;
    params->globalHighlights = 0.887f;
    params->redOffset = -0.229f;
    params->redShadows = -0.500f;
    params->redMidtones = 1.471f;
    params->redHighlights = 3.000f;
    params->greenHighlights = 0.954f;
    params->blueDarkenWith = 2;
    break;
  case 6: // Mild Corrective
    params->globalOffset = 0.097f;
    params->globalHighlights = 0.842f;
    params->redMidtones = 0.325f;
    params->redHighlights = 1.000f;
    params->blueHighlights = 1.067f;
    params->blueDarkenWith = 2;
    break;
  case 7: // Neutral Red Mid Tweak
    params->globalOffset = -0.043f;
    params->redMidtones = 0.617f;
    params->redHighlights = 1.224f;
    break;
  case 8: // Strong Red Compress
    params->globalOffset = 0.120f;
    params->globalHighlights = 0.864f;
    params->redShadows = 0.004f;
    params->redMidtones = 0.235f;
    params->redHighlights = 1.426f;
    params->blueDarkenWith = 2;
    break;
  case 9: // Neg Offset Blue Cut
    params->globalOffset = -0.167f;
    params->globalHighlights = 1.067f;
    params->redMidtones = 0.235f;
    params->redHighlights = 1.629f;
    params->blueShadows = -0.260f;
    params->blueHighlights = 1.179f;
    params->blueDarkenWith = 2;
    break;
  case 10: // Highlight Lift Blue Shadow
    params->globalOffset = 0.035f;
    params->globalHighlights = 1.200f;
    params->blueShadows = -0.080f;
    params->blueHighlights = 1.060f;
    params->blueDarkenWith = 2;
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
  float3 rgb = (float3)(p_Input[index], p_Input[index + 1], p_Input[index + 2]);
  float alpha = p_Input[index + 3];

  // Apply preset (non-destructive local modification)
  FadedBalancerParams localParams = *params;
  applyPreset(localParams.preset, &localParams);
  rgb = applyRangeRecovery(rgb, &localParams);

  // === v1.7.0 PROCESSING PIPELINE ===

  // 1. Global adjustments
  float3 globalOffset = (float3)(localParams.globalOffset, localParams.globalOffset, localParams.globalOffset);
  float3 globalShadows = (float3)(localParams.globalShadows, localParams.globalShadows, localParams.globalShadows);
  float3 globalMidtones = (float3)(localParams.globalMidtones, localParams.globalMidtones, localParams.globalMidtones);
  float3 globalHighlights = (float3)(localParams.globalHighlights, localParams.globalHighlights, localParams.globalHighlights);

  rgb = applyLGGO(rgb, globalOffset, globalShadows, globalMidtones, globalHighlights);

  // 2. Fade correction
  rgb = applyFadeCorrection(rgb, localParams.fadeCorrection);

  float preChannelLuma = rgb.x * 0.2126f + rgb.y * 0.7152f + rgb.z * 0.0722f;

  // 3. Per-channel processing
  rgb = applyLGGO(
      rgb,
      (float3)(localParams.redOffset, localParams.greenOffset, localParams.blueOffset),
      (float3)(localParams.redShadows, localParams.greenShadows, localParams.blueShadows),
      (float3)(localParams.redMidtones, localParams.greenMidtones, localParams.blueMidtones),
      (float3)(localParams.redHighlights, localParams.greenHighlights, localParams.blueHighlights));

  // 4. Luminance preservation (optional)
  if (localParams.preserveLuminance) {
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

  // 6. Enhanced Channel Mixing (using local preset modified blueDarkenWith if applicable)
  int blueDarkenWith_l = params->blueDarkenWith;
  if (localParams.preset >= 1 && localParams.preset <= 10) {
    blueDarkenWith_l = localParams.blueDarkenWith;
  }

  rgb = applyEnhancedMixing(
      rgb, params->redDarkenWith, params->redLightenWith, params->greenDarkenWith,
      params->greenLightenWith, blueDarkenWith_l, params->blueLightenWith,
      params->mixingShadowsStrength, params->mixingHighlightsStrength,
      params->donorLuminanceAdjust);

  // 7. Channel replacement
  rgb = applyChannelReplacement(rgb, localParams.copyRedSource,
                                localParams.copyGreenSource,
                                localParams.copyBlueSource);

  // 8. Channel removal
  rgb = applyChannelRemoval(rgb, localParams.channelRemovalMode);

  // 9. Channel Isolation
  rgb = applyChannelIsolation(rgb, localParams.channelIsolation);

  // 10. Optional diagnostic log preview
  if (localParams.outputToCineon) {
    rgb = diagnosticLogPreviewRGB(rgb);
  }

  // Write output
  p_Output[index] = rgb.x;
  p_Output[index + 1] = rgb.y;
  p_Output[index + 2] = rgb.z;
  p_Output[index + 3] = alpha;
}

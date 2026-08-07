/*
 FadedBalancerCUDA.cu
 Faded Balancer PRO - CUDA Kernel
 Copyright (c) 2024 Fabio Color. All rights reserved.
*/

#include <cuda_runtime.h>
#include "FadedBalancerCUDA.h"
#include <device_launch_parameters.h>
#include <math.h>

// Parameter struct matching CPU/Metal (conceptually, passed as args or struct)
// To keep parity with Metal implementation which passes struct by value or
// constant buffer, we'll use a struct for the device functions.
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
  bool preserveLuminance;
  float redOutGreenIn, redOutBlueIn, greenOutRedIn;
  float greenOutBlueIn, blueOutRedIn, blueOutGreenIn;
  int redDarkenWith, redLightenWith, greenDarkenWith, greenLightenWith;
  int blueDarkenWith, blueLightenWith;
  int copyRedSource, copyGreenSource, copyBlueSource;
  int channelRemovalMode;
  int channelIsolation;
  float mixingShadowsStrength, mixingHighlightsStrength, donorLuminanceAdjust;
  bool outputToCineon;
  float gain;
};

// Device functions
__device__ inline float safeSignedPow(float value, float exponent) {
  if (!isfinite(value) || !isfinite(exponent) || fabsf(exponent - 1.0f) <= 1e-7f)
    return value;
  float magnitude = powf(fabsf(value), exponent);
  if (!isfinite(magnitude)) return value;
  return value < 0.0f ? -magnitude : magnitude;
}

__device__ inline float3 make_float3(float s) { return make_float3(s, s, s); }

__device__ inline float3 operator+(float3 a, float3 b) {
  return make_float3(a.x + b.x, a.y + b.y, a.z + b.z);
}
__device__ inline void operator+=(float3 &a, float3 b) {
  a.x += b.x;
  a.y += b.y;
  a.z += b.z;
}
__device__ inline float3 operator-(float3 a, float3 b) {
  return make_float3(a.x - b.x, a.y - b.y, a.z - b.z);
}
__device__ inline float3 operator*(float3 a, float3 b) {
  return make_float3(a.x * b.x, a.y * b.y, a.z * b.z);
}
__device__ inline float3 operator*(float3 a, float s) {
  return make_float3(a.x * s, a.y * s, a.z * s);
}
__device__ inline void operator*=(float3 &a, float3 b) {
  a.x *= b.x;
  a.y *= b.y;
  a.z *= b.z;
}
__device__ inline void operator*=(float3 &a, float s) {
  a.x *= s;
  a.y *= s;
  a.z *= s;
}

__device__ inline float recoveryChannelValue(float3 value, int channel) {
  return channel == 0 ? value.x : (channel == 1 ? value.y : value.z);
}

__device__ inline float recoveryReferenceValue(float3 value, int channel,
                                                int reference) {
  int explicitChannel = reference - 1;
  if (explicitChannel >= 0 && explicitChannel <= 2 && explicitChannel != channel)
    return recoveryChannelValue(value, explicitChannel);
  if (channel == 0) return 0.5f * (value.y + value.z);
  if (channel == 1) return 0.5f * (value.x + value.z);
  return 0.5f * (value.x + value.y);
}

__device__ inline bool sampleFinite(float3 value) {
  return isfinite(value.x) && isfinite(value.y) && isfinite(value.z);
}

__device__ inline int recoveryTargetChannel(float3 darkSample,
                                             float3 brightSample,
                                             int mode, int reference,
                                             bool brightReady) {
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
      float peerMin = fminf(dark[peerA], dark[peerB]);
      float peerMax = fmaxf(dark[peerA], dark[peerB]);
      scores[channel] = fmaxf(0.0f,
          fmaxf(peerMin - dark[channel], dark[channel] - peerMax));
    } else {
      float spans[3] = {bright[0] - dark[0], bright[1] - dark[1],
                        bright[2] - dark[2]};
      float referenceSpan = recoveryReferenceValue(brightSample, channel, reference) -
                            recoveryReferenceValue(darkSample, channel, reference);
      if (spans[channel] <= 1e-6f || referenceSpan <= 1e-6f) continue;
      float spanMargin = (fminf(spans[peerA], spans[peerB]) - spans[channel]) /
                         referenceSpan;
      float darkMargin = (fminf(dark[peerA], dark[peerB]) - dark[channel]) /
                         referenceSpan;
      float brightMargin = (fminf(bright[peerA], bright[peerB]) - bright[channel]) /
                           referenceSpan;
      scores[channel] = fmaxf(0.0f, fmaxf(spanMargin,
                                         fminf(darkMargin, brightMargin)));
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

__device__ inline float3 applyRangeRecovery(float3 color,
                                             const FadedBalancerParams &params) {
  if (params.rangeRecoveryMode == 0 || params.rangeRecoveryStrength <= 0.0f ||
      !isfinite(params.rangeRecoveryStrength) ||
      !isfinite(params.rangeRecoveryMaxGain)) return color;
  float3 darkSample = make_float3(params.rangeRecoveryDarkR,
      params.rangeRecoveryDarkG, params.rangeRecoveryDarkB);
  float3 brightSample = make_float3(params.rangeRecoveryBrightR,
      params.rangeRecoveryBrightG, params.rangeRecoveryBrightB);
  if (!sampleFinite(darkSample) || !sampleFinite(brightSample)) return color;
  float darkDistance = fmaxf(fabsf(darkSample.x),
      fmaxf(fabsf(darkSample.y), fabsf(darkSample.z)));
  if (darkDistance <= 1e-6f) return color;
  float brightDistance = fmaxf(fabsf(brightSample.x - 1.0f),
      fmaxf(fabsf(brightSample.y - 1.0f), fabsf(brightSample.z - 1.0f)));
  bool brightReady = brightDistance > 1e-6f;
  if (brightReady && (brightSample.x <= darkSample.x + 1e-6f ||
      brightSample.y <= darkSample.y + 1e-6f ||
      brightSample.z <= darkSample.z + 1e-6f)) return color;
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
    float gain = fminf(rawGain, fmaxf(1.0f,
        fminf(params.rangeRecoveryMaxGain, 8.0f)));
    mapped = referenceBlack + (mapped - referenceBlack) * gain;
  }
  float strength = fmaxf(0.0f, fminf(params.rangeRecoveryStrength, 1.0f));
  float output = input + strength * (mapped - input);
  if (!isfinite(output) && isfinite(input)) return color;
  if (channel == 0) color.x = output;
  else if (channel == 1) color.y = output;
  else color.z = output;
  return color;
}

__device__ inline float3 applyLGGO(float3 rgb, float3 offset, float3 shadows,
                                   float3 midtones, float3 highlights) {
  rgb += offset;
  rgb += shadows;
  rgb.x = safeSignedPow(rgb.x, 1.0f / midtones.x);
  rgb.y = safeSignedPow(rgb.y, 1.0f / midtones.y);
  rgb.z = safeSignedPow(rgb.z, 1.0f / midtones.z);
  rgb *= highlights;
  return rgb;
}

__device__ inline float3 applyFadeCorrection(float3 rgb, float fadeCorrection) {
  if (fadeCorrection <= 0.0f || !isfinite(fadeCorrection))
    return rgb;

  float amount = fmaxf(0.0f, fminf(fadeCorrection, 1.0f));
  float luma = rgb.x * 0.2126f + rgb.y * 0.7152f + rgb.z * 0.0722f;
  float boundedLuma = fmaxf(0.0f, fminf(luma, 1.0f));
  float contrastedLuma = boundedLuma * boundedLuma * (3.0f - 2.0f * boundedLuma);
  float finalLuma = luma + (contrastedLuma - boundedLuma) * amount;

  float satScale = 1.0f + amount * amount;
  float3 newRgb = make_float3(luma) + (rgb - make_float3(luma)) * satScale;

  float newLuma = newRgb.x * 0.2126f + newRgb.y * 0.7152f + newRgb.z * 0.0722f;
  if (fabsf(newLuma) > 1e-9f) {
    float lumaScale = finalLuma / newLuma;
    rgb = newRgb * lumaScale;
  }
  return rgb;
}

__device__ inline float3
applyChannelMixer(float3 rgb, float redOutGreenIn, float redOutBlueIn,
                  float greenOutRedIn, float greenOutBlueIn, float blueOutRedIn,
                  float blueOutGreenIn, float donorLuminance, float mask) {
  float3 newRgb;
  newRgb.x = rgb.x + (rgb.y * redOutGreenIn + rgb.z * redOutBlueIn) * donorLuminance;
  newRgb.y = rgb.y + (rgb.x * greenOutRedIn + rgb.z * greenOutBlueIn) * donorLuminance;
  newRgb.z = rgb.z + (rgb.x * blueOutRedIn + rgb.y * blueOutGreenIn) * donorLuminance;
  return rgb + (newRgb - rgb) * mask;
}

__device__ inline float mixingTonalMask(float3 rgb, float shadowStrength,
                                        float highlightStrength) {
  float luma = rgb.x * 0.2126f + rgb.y * 0.7152f + rgb.z * 0.0722f;
  float bounded = fmaxf(0.0f, fminf(luma, 1.0f));
  float highlightMask = bounded * bounded;
  float mask = (1.0f - highlightMask) * shadowStrength +
               highlightMask * highlightStrength;
  return fmaxf(0.0f, fminf(mask, 1.0f));
}

__device__ inline float3 applyEnhancedMixing(
    float3 rgb, int redDarkenWith, int redLightenWith, int greenDarkenWith,
    int greenLightenWith, int blueDarkenWith, int blueLightenWith,
    float shadowStrength, float highlightStrength, float donorLuminance) {
  float mixingMask = mixingTonalMask(rgb, shadowStrength, highlightStrength);

  float3 originalRGB = rgb;
  float3 mixedRGB = rgb;
  float3 adjustedDonors = rgb * donorLuminance;

  // Red
  if (redDarkenWith == 1)
    mixedRGB.x = fminf(mixedRGB.x, adjustedDonors.y); // Green
  else if (redDarkenWith == 2)
    mixedRGB.x = fminf(mixedRGB.x, adjustedDonors.z); // Blue

  if (redLightenWith == 1)
    mixedRGB.x = fmaxf(mixedRGB.x, adjustedDonors.y);
  else if (redLightenWith == 2)
    mixedRGB.x = fmaxf(mixedRGB.x, adjustedDonors.z);

  // Green
  if (greenDarkenWith == 1)
    mixedRGB.y = fminf(mixedRGB.y, adjustedDonors.x); // Red
  else if (greenDarkenWith == 2)
    mixedRGB.y = fminf(mixedRGB.y, adjustedDonors.z); // Blue

  if (greenLightenWith == 1)
    mixedRGB.y = fmaxf(mixedRGB.y, adjustedDonors.x);
  else if (greenLightenWith == 2)
    mixedRGB.y = fmaxf(mixedRGB.y, adjustedDonors.z);

  // Blue
  if (blueDarkenWith == 1)
    mixedRGB.z = fminf(mixedRGB.z, adjustedDonors.x); // Red
  else if (blueDarkenWith == 2)
    mixedRGB.z = fminf(mixedRGB.z, adjustedDonors.y); // Green

  if (blueLightenWith == 1)
    mixedRGB.z = fmaxf(mixedRGB.z, adjustedDonors.x);
  else if (blueLightenWith == 2)
    mixedRGB.z = fmaxf(mixedRGB.z, adjustedDonors.y);

  // Mix based on mask
  // mix(x, y, a) = x * (1-a) + y * a
  float3 result;
  result.x = originalRGB.x * (1.0f - mixingMask) + mixedRGB.x * mixingMask;
  result.y = originalRGB.y * (1.0f - mixingMask) + mixedRGB.y * mixingMask;
  result.z = originalRGB.z * (1.0f - mixingMask) + mixedRGB.z * mixingMask;

  return result;
}

__device__ inline float3 applyChannelReplacement(float3 rgb, int copyRedSource,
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

__device__ inline float3 applyChannelRemoval(float3 rgb,
                                             int channelRemovalMode) {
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

__device__ inline float3 applyChannelIsolation(float3 rgb, int isolationMode) {
  if (isolationMode == 1)
    return make_float3(rgb.x); // Isolate red
  if (isolationMode == 2)
    return make_float3(rgb.y); // Isolate green
  if (isolationMode == 3)
    return make_float3(rgb.z); // Isolate blue
  return rgb;
}

__device__ inline float diagnosticLogPreview(float value) {
  if (isnan(value) || value <= 0.0f) return 0.0f;
  if (isinf(value)) return 1.0f;
  return 1.0f - 1.0f / (1.0f + value);
}

__device__ inline float3 diagnosticLogPreviewRGB(float3 value) {
  return make_float3(diagnosticLogPreview(value.x), diagnosticLogPreview(value.y),
                     diagnosticLogPreview(value.z));
}

__device__ void applyPreset(int preset, FadedBalancerParams &params) {
  if (preset == 0)
    return;

  switch (preset) {
  case 1: // Red Compress Mid
    params.globalOffset = 0.090f;
    params.globalHighlights = 0.920f;
    params.redMidtones = 0.437f;
    params.redHighlights = 1.426f;
    params.blueDarkenWith = 2;
    break;
  case 2: // Balanced Aggregate
    params.globalOffset = 0.035f;
    params.redMidtones = 0.325f;
    params.redHighlights = 1.269f;
    params.blueDarkenWith = 2;
    break;
  case 3: // Red Compress Hi Lift
    params.globalOffset = 0.043f;
    params.globalHighlights = 1.112f;
    params.redMidtones = 0.212f;
    params.redHighlights = 1.269f;
    params.blueDarkenWith = 2;
    break;
  case 4: // Red Comp Blue Tweak
    params.globalHighlights = 1.089f;
    params.redMidtones = 0.280f;
    params.redHighlights = 1.224f;
    params.blueShadows = -0.050f;
    break;
  case 5: // Heavy Red Crush
    params.globalOffset = 0.074f;
    params.globalHighlights = 0.887f;
    params.redOffset = -0.229f;
    params.redShadows = -0.500f;
    params.redMidtones = 1.471f;
    params.redHighlights = 3.000f;
    params.greenHighlights = 0.954f;
    params.blueDarkenWith = 2;
    break;
  case 6: // Mild Corrective
    params.globalOffset = 0.097f;
    params.globalHighlights = 0.842f;
    params.redMidtones = 0.325f;
    params.redHighlights = 1.000f;
    params.blueHighlights = 1.067f;
    params.blueDarkenWith = 2;
    break;
  case 7: // Neutral Red Mid Tweak
    params.globalOffset = -0.043f;
    params.redMidtones = 0.617f;
    params.redHighlights = 1.224f;
    break;
  case 8: // Strong Red Compress
    params.globalOffset = 0.120f;
    params.globalHighlights = 0.864f;
    params.redShadows = 0.004f;
    params.redMidtones = 0.235f;
    params.redHighlights = 1.426f;
    params.blueDarkenWith = 2;
    break;
  case 9: // Neg Offset Blue Cut
    params.globalOffset = -0.167f;
    params.globalHighlights = 1.067f;
    params.redMidtones = 0.235f;
    params.redHighlights = 1.629f;
    params.blueShadows = -0.260f;
    params.blueHighlights = 1.179f;
    params.blueDarkenWith = 2;
    break;
  case 10: // Highlight Lift Blue Shadow
    params.globalOffset = 0.035f;
    params.globalHighlights = 1.200f;
    params.blueShadows = -0.080f;
    params.blueHighlights = 1.060f;
    params.blueDarkenWith = 2;
    break;
  }
}

__global__ void FadedBalancerKernel(const float *__restrict__ p_Input,
                                    float *__restrict__ p_Output, int p_Width,
                                    int p_Height, FadedBalancerParams params) {
  const int x = blockIdx.x * blockDim.x + threadIdx.x;
  const int y = blockIdx.y * blockDim.y + threadIdx.y;

  if ((x >= p_Width) || (y >= p_Height))
    return;

  const int index = ((y * p_Width) + x) * 4;

  // Load pixel
  float3 rgb =
      make_float3(p_Input[index], p_Input[index + 1], p_Input[index + 2]);
  float alpha = p_Input[index + 3];

  // Apply preset (non-destructive local modification)
  FadedBalancerParams localParams = params;
  applyPreset(localParams.preset, localParams);

  rgb = applyRangeRecovery(rgb, localParams);

  // === v1.7.0 PROCESSING PIPELINE ===

  // 1. Global adjustments
  float3 globalOffset = make_float3(localParams.globalOffset);
  float3 globalShadows = make_float3(localParams.globalShadows);
  float3 globalMidtones = make_float3(localParams.globalMidtones);
  float3 globalHighlights = make_float3(localParams.globalHighlights);

  rgb = applyLGGO(rgb, globalOffset, globalShadows, globalMidtones,
                  globalHighlights);

  // 2. Fade correction
  rgb = applyFadeCorrection(rgb, localParams.fadeCorrection);

  float preChannelLuma = rgb.x * 0.2126f + rgb.y * 0.7152f + rgb.z * 0.0722f;

  // 3. Per-channel processing
  rgb = applyLGGO(
      rgb,
      make_float3(localParams.redOffset, localParams.greenOffset,
                  localParams.blueOffset),
      make_float3(localParams.redShadows, localParams.greenShadows,
                  localParams.blueShadows),
      make_float3(localParams.redMidtones, localParams.greenMidtones,
                  localParams.blueMidtones),
      make_float3(localParams.redHighlights, localParams.greenHighlights,
                  localParams.blueHighlights));

  // 4. Luminance preservation (optional)
  if (localParams.preserveLuminance) {
    float postChannelLuma = rgb.x * 0.2126f + rgb.y * 0.7152f + rgb.z * 0.0722f;
    if (fabsf(postChannelLuma) > 1e-9f) {
      float lumaScale = preChannelLuma / postChannelLuma;
      rgb *= lumaScale;
    }
  }

  float mixingMask = mixingTonalMask(rgb, params.mixingShadowsStrength,
                                     params.mixingHighlightsStrength);

  // 5. Channel Mixer
  rgb = applyChannelMixer(rgb, params.redOutGreenIn, params.redOutBlueIn,
                          params.greenOutRedIn, params.greenOutBlueIn,
                          params.blueOutRedIn, params.blueOutGreenIn,
                          params.donorLuminanceAdjust, mixingMask);

  // 6. Enhanced Channel Mixing (using local preset modified blueDarkenWith if
  // applicable)
  int blueDarkenWith_l = params.blueDarkenWith;
  if (localParams.preset >= 1 && localParams.preset <= 10) {
    blueDarkenWith_l = localParams.blueDarkenWith;
  }

  rgb = applyEnhancedMixing(
      rgb, params.redDarkenWith, params.redLightenWith, params.greenDarkenWith,
      params.greenLightenWith, blueDarkenWith_l, params.blueLightenWith,
      params.mixingShadowsStrength, params.mixingHighlightsStrength,
      params.donorLuminanceAdjust);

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

extern "C" cudaError_t
RunCUDAKernel(void *p_Stream, int p_Width, int p_Height, float fadeCorrection,
              int rangeRecoveryMode, int rangeRecoveryReference,
              float rangeRecoveryDarkR, float rangeRecoveryDarkG,
              float rangeRecoveryDarkB, float rangeRecoveryBrightR,
              float rangeRecoveryBrightG, float rangeRecoveryBrightB,
              float rangeRecoveryStrength, float rangeRecoveryMaxGain,
              float globalOffset, float globalShadows, float globalMidtones,
              float globalHighlights, float redOffset, float redShadows,
              float redMidtones, float redHighlights, float greenOffset,
              float greenShadows, float greenMidtones, float greenHighlights,
              float blueOffset, float blueShadows, float blueMidtones,
              float blueHighlights, int preset, bool preserveLuminance,
              float redOutGreenIn, float redOutBlueIn, float greenOutRedIn,
              float greenOutBlueIn, float blueOutRedIn, float blueOutGreenIn,
              int redDarkenWith, int redLightenWith, int greenDarkenWith,
              int greenLightenWith, int blueDarkenWith, int blueLightenWith,
              float mixingShadowsStrength, float mixingHighlightsStrength,
              float donorLuminanceAdjust, int copyRedSource,
              int copyGreenSource, int copyBlueSource, int channelRemovalMode,
              int channelIsolation, bool outputToCineon, float gain,
              const float *p_Input, float *p_Output) {
  // Collect args into struct
  FadedBalancerParams params;
  params.rangeRecoveryMode = rangeRecoveryMode;
  params.rangeRecoveryReference = rangeRecoveryReference;
  params.rangeRecoveryDarkR = rangeRecoveryDarkR;
  params.rangeRecoveryDarkG = rangeRecoveryDarkG;
  params.rangeRecoveryDarkB = rangeRecoveryDarkB;
  params.rangeRecoveryBrightR = rangeRecoveryBrightR;
  params.rangeRecoveryBrightG = rangeRecoveryBrightG;
  params.rangeRecoveryBrightB = rangeRecoveryBrightB;
  params.rangeRecoveryStrength = rangeRecoveryStrength;
  params.rangeRecoveryMaxGain = rangeRecoveryMaxGain;
  params.fadeCorrection = fadeCorrection;
  params.globalOffset = globalOffset;
  params.globalShadows = globalShadows;
  params.globalMidtones = globalMidtones;
  params.globalHighlights = globalHighlights;
  params.redOffset = redOffset;
  params.redShadows = redShadows;
  params.redMidtones = redMidtones;
  params.redHighlights = redHighlights;
  params.greenOffset = greenOffset;
  params.greenShadows = greenShadows;
  params.greenMidtones = greenMidtones;
  params.greenHighlights = greenHighlights;
  params.blueOffset = blueOffset;
  params.blueShadows = blueShadows;
  params.blueMidtones = blueMidtones;
  params.blueHighlights = blueHighlights;
  params.preset = preset;
  params.preserveLuminance = preserveLuminance;
  params.redOutGreenIn = redOutGreenIn;
  params.redOutBlueIn = redOutBlueIn;
  params.greenOutRedIn = greenOutRedIn;
  params.greenOutBlueIn = greenOutBlueIn;
  params.blueOutRedIn = blueOutRedIn;
  params.blueOutGreenIn = blueOutGreenIn;
  params.redDarkenWith = redDarkenWith;
  params.redLightenWith = redLightenWith;
  params.greenDarkenWith = greenDarkenWith;
  params.greenLightenWith = greenLightenWith;
  params.blueDarkenWith = blueDarkenWith;
  params.blueLightenWith = blueLightenWith;
  params.mixingShadowsStrength = mixingShadowsStrength;
  params.mixingHighlightsStrength = mixingHighlightsStrength;
  params.donorLuminanceAdjust = donorLuminanceAdjust;
  params.copyRedSource = copyRedSource;
  params.copyGreenSource = copyGreenSource;
  params.copyBlueSource = copyBlueSource;
  params.channelRemovalMode = channelRemovalMode;
  params.channelIsolation = channelIsolation;
  params.outputToCineon = outputToCineon;
  params.gain = gain;

  dim3 threads(16, 16);
  dim3 blocks((p_Width + threads.x - 1) / threads.x,
              (p_Height + threads.y - 1) / threads.y);

  cudaStream_t stream = (cudaStream_t)p_Stream;
  // If stream is null, it uses default stream (0) which is fine but synchronous
  // WRT host unless configured otherwise.

  FadedBalancerKernel<<<blocks, threads, 0, stream>>>(
      p_Input, p_Output, p_Width, p_Height, params);

  // Standard OpenFX: Do not synchronize here if using host stream.
  // If stream was NULL (legacy), implicit sync might happen or we might need to
  // sync if we were doing copy. Since we are doing zero copy on host pointers
  // (which are device pointers), the host owns completion on its stream.
  return cudaPeekAtLastError();
}

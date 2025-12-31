/*
 FadedBalancerOpenCL.cl
 Faded Balancer PRO - OpenCL Kernel
 Copyright (c) 2024 Fabio Color. All rights reserved.

 OpenCL implementation for cross-platform GPU acceleration
 Compatible with: AMD GPUs, Intel GPUs, and other OpenCL 1.2+ devices
*/

// Parameter struct matching CPU/Metal/CUDA implementations
typedef struct {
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
inline float safe_pow(float x, float y) {
  return pow(fmax(x, 1e-9f), y);
}

inline float3 applyLGGO(float3 rgb, float3 offset, float3 shadows,
                        float3 midtones, float3 highlights) {
  rgb += offset;
  rgb += shadows;
  rgb.x = safe_pow(rgb.x, 1.0f / midtones.x);
  rgb.y = safe_pow(rgb.y, 1.0f / midtones.y);
  rgb.z = safe_pow(rgb.z, 1.0f / midtones.z);
  rgb *= highlights;
  return rgb;
}

inline float3 applyFadeCorrection(float3 rgb, float fadeCorrection) {
  if (fadeCorrection <= 0.0f)
    return rgb;

  float luma = rgb.x * 0.2126f + rgb.y * 0.7152f + rgb.z * 0.0722f;
  float contrastedLuma = luma * luma * (3.0f - 2.0f * luma);
  float finalLuma = luma + (contrastedLuma - luma) * fadeCorrection;

  float satScale = 1.0f + fadeCorrection;
  float3 lumaVec = (float3)(luma, luma, luma);
  float3 newRgb = lumaVec + (rgb - lumaVec) * satScale;

  float newLuma = newRgb.x * 0.2126f + newRgb.y * 0.7152f + newRgb.z * 0.0722f;
  if (newLuma > 1e-9f) {
    float lumaScale = finalLuma / newLuma;
    rgb = newRgb * lumaScale;
  }
  return rgb;
}

inline float3 applyChannelMixer(float3 rgb, float redOutGreenIn, float redOutBlueIn,
                                float greenOutRedIn, float greenOutBlueIn,
                                float blueOutRedIn, float blueOutGreenIn) {
  float3 newRgb;
  newRgb.x = rgb.x * 1.0f + rgb.y * redOutGreenIn + rgb.z * redOutBlueIn;
  newRgb.y = rgb.x * greenOutRedIn + rgb.y * 1.0f + rgb.z * greenOutBlueIn;
  newRgb.z = rgb.x * blueOutRedIn + rgb.y * blueOutGreenIn + rgb.z * 1.0f;
  return newRgb;
}

inline float3 applyEnhancedMixing(
    float3 rgb, int redDarkenWith, int redLightenWith, int greenDarkenWith,
    int greenLightenWith, int blueDarkenWith, int blueLightenWith,
    float shadowStrength, float highlightStrength, float donorLuminance) {
  float luma = rgb.x * 0.2126f + rgb.y * 0.7152f + rgb.z * 0.0722f;
  float shadowMask = (1.0f - luma * luma) * shadowStrength;
  float highlightMask = (luma * luma) * highlightStrength;
  float mixingMask = fmax(0.0f, fmin(shadowMask + highlightMask, 1.0f));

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
  if (copyRedSource == 1)
    rgb.x = rgb.y; // Red from green
  else if (copyRedSource == 2)
    rgb.x = rgb.z; // Red from blue

  if (copyGreenSource == 1)
    rgb.y = rgb.x; // Green from red
  else if (copyGreenSource == 2)
    rgb.y = rgb.z; // Green from blue

  if (copyBlueSource == 1)
    rgb.z = rgb.x; // Blue from red
  else if (copyBlueSource == 2)
    rgb.z = rgb.y; // Blue from green

  return rgb;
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

inline float linearToCineon(float linear) {
  if (linear <= 0.0f)
    return 0.0f;
  float mapped =
      (1023.0f * (0.30102999566f * log10(linear * 0.9f) + 0.66666666667f)) /
      1023.0f;
  return fmax(0.0f, fmin(mapped, 1.0f));
}

inline float3 linearToCineonRGB(float3 linear) {
  return (float3)(linearToCineon(linear.x), linearToCineon(linear.y),
                  linearToCineon(linear.z));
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

  // Store original luminance for optional preservation
  float preChannelLuma = rgb.x * 0.2126f + rgb.y * 0.7152f + rgb.z * 0.0722f;

  // === v1.6.0 PROCESSING PIPELINE ===

  // 1. Global adjustments
  float3 globalOffset = (float3)(localParams.globalOffset, localParams.globalOffset, localParams.globalOffset);
  float3 globalShadows = (float3)(localParams.globalShadows, localParams.globalShadows, localParams.globalShadows);
  float3 globalMidtones = (float3)(localParams.globalMidtones, localParams.globalMidtones, localParams.globalMidtones);
  float3 globalHighlights = (float3)(localParams.globalHighlights, localParams.globalHighlights, localParams.globalHighlights);

  rgb = applyLGGO(rgb, globalOffset, globalShadows, globalMidtones, globalHighlights);

  // 2. Fade correction
  rgb = applyFadeCorrection(rgb, localParams.fadeCorrection);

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
    if (postChannelLuma > 1e-9f) {
      float lumaScale = preChannelLuma / postChannelLuma;
      rgb *= lumaScale;
    }
  }

  // 5. Channel Mixer
  rgb = applyChannelMixer(rgb, params->redOutGreenIn, params->redOutBlueIn,
                          params->greenOutRedIn, params->greenOutBlueIn,
                          params->blueOutRedIn, params->blueOutGreenIn);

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

  // 10. Optional Cineon log output
  if (localParams.outputToCineon) {
    rgb = linearToCineonRGB(rgb);
  }

  // Clamp to valid range
  rgb.x = fmax(0.0f, fmin(rgb.x, 4.0f));
  rgb.y = fmax(0.0f, fmin(rgb.y, 4.0f));
  rgb.z = fmax(0.0f, fmin(rgb.z, 4.0f));

  // Write output
  p_Output[index] = rgb.x;
  p_Output[index + 1] = rgb.y;
  p_Output[index + 2] = rgb.z;
  p_Output[index + 3] = alpha;
}

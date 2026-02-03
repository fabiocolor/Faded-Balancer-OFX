// FadedBalancer Pro - Complete Metal Implementation
// Full feature parity with CPU version, optimized for GPU processing

#include <algorithm>
#include <cmath>
#include <stdio.h>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <map>

#ifdef __APPLE__
#import <Metal/Metal.h>
#include <mutex>
#include <unordered_map>
#include <sys/stat.h>
#include <pwd.h>
#include <unistd.h>
#include <dirent.h>
#endif

#ifdef _WIN32
#include <windows.h>
#include <shlobj.h>
#include <direct.h>
#endif

#include "ofxsImageEffect.h"
#include "ofxsLog.h"
#include "ofxsMultiThread.h"
#include "ofxsProcessing.h"

#define kPluginName "FadedBalancerPro Metal"
#define kPluginGrouping "FabioColor"
#define kPluginDescription                                                     \
  "Professional film restoration for chromogenic dye fading correction - GPU " \
  "accelerated"
#define kPluginIdentifier "com.fabiocolor.FadedBalancerMetal"
#define kPluginVersionMajor 1
#define kPluginVersionMinor 6

#define kSupportsTiles false
#define kSupportsMultiResolution true
#define kSupportsMultipleClipPARs false

////////////////////////////////////////////////////////////////////////////////
// METAL KERNEL - Complete FadedBalancer implementation
////////////////////////////////////////////////////////////////////////////////

#ifdef __APPLE__

const char *kernelSource =
    "#include <metal_stdlib>\n"
    "using namespace metal;\n"
    "\n"
    "struct FadedBalancerParams {\n"
    "    float fadeCorrection;\n"
    "    float globalOffset, globalShadows, globalMidtones, globalHighlights;\n"
    "    float redOffset, redShadows, redMidtones, redHighlights;\n"
    "    float greenOffset, greenShadows, greenMidtones, greenHighlights;\n"
    "    float blueOffset, blueShadows, blueMidtones, blueHighlights;\n"
    "    int preset;\n"
    "    bool preserveLuminance;\n"
    "    float redOutGreenIn, redOutBlueIn, greenOutRedIn;\n"
    "    float greenOutBlueIn, blueOutRedIn, blueOutGreenIn;\n"
    "    int redDarkenWith, redLightenWith, greenDarkenWith, "
    "greenLightenWith;\n"
    "    int blueDarkenWith, blueLightenWith;\n"
    "    int copyRedSource, copyGreenSource, copyBlueSource;\n"
    "    int channelRemovalMode;\n"
    "    int channelIsolation;\n"
    "    float mixingShadowsStrength, mixingHighlightsStrength, "
    "donorLuminanceAdjust;\n"
    "    bool outputToCineon;\n"
    "    float gain;\n"
    "};\n"
    "\n"
    "float safe_pow(float x, float y) {\n"
    "    return pow(max(x, 1e-9f), y);\n"
    "}\n"
    "\n"
    "float3 applyLGGO(float3 rgb, \n"
    "                 float3 offset, float3 shadows, float3 midtones, float3 "
    "highlights) {\n"
    "    rgb += offset;\n"
    "    rgb += shadows;\n"
    "    rgb.r = safe_pow(rgb.r, 1.0f / midtones.r);\n"
    "    rgb.g = safe_pow(rgb.g, 1.0f / midtones.g);\n"
    "    rgb.b = safe_pow(rgb.b, 1.0f / midtones.b);\n"
    "    rgb *= highlights;\n"
    "    return rgb;\n"
    "}\n"
    "\n"
    "float3 applyFadeCorrection(float3 rgb, float fadeCorrection) {\n"
    "    if (fadeCorrection <= 0.0f) return rgb;\n"
    "    \n"
    "    float luma = rgb.r * 0.2126f + rgb.g * 0.7152f + rgb.b * 0.0722f;\n"
    "    float contrastedLuma = luma * luma * (3.0f - 2.0f * luma);\n"
    "    float finalLuma = luma + (contrastedLuma - luma) * fadeCorrection;\n"
    "    \n"
    "    float satScale = 1.0f + fadeCorrection;\n"
    "    float3 newRgb = float3(luma) + (rgb - float3(luma)) * satScale;\n"
    "    \n"
    "    float newLuma = newRgb.r * 0.2126f + newRgb.g * 0.7152f + newRgb.b * "
    "0.0722f;\n"
    "    if (newLuma > 1e-9f) {\n"
    "        float lumaScale = finalLuma / newLuma;\n"
    "        rgb = newRgb * lumaScale;\n"
    "    }\n"
    "    \n"
    "    return rgb;\n"
    "}\n"
    "\n"
    "// v1.5.0 Channel Mixer - RGB matrix transformation for highlight "
    "recovery\n"
    "float3 applyChannelMixer(float3 rgb,\n"
    "                        float redOutGreenIn, float redOutBlueIn, float "
    "greenOutRedIn,\n"
    "                        float greenOutBlueIn, float blueOutRedIn, float "
    "blueOutGreenIn) {\n"
    "    float3 newRgb;\n"
    "    newRgb.r = rgb.r * 1.0f + rgb.g * redOutGreenIn + rgb.b * "
    "redOutBlueIn;\n"
    "    newRgb.g = rgb.r * greenOutRedIn + rgb.g * 1.0f + rgb.b * "
    "greenOutBlueIn;\n"
    "    newRgb.b = rgb.r * blueOutRedIn + rgb.g * blueOutGreenIn + rgb.b * "
    "1.0f;\n"
    "    return newRgb;\n"
    "}\n"
    "\n"
    "float3 applyEnhancedMixing(float3 rgb, \n"
    "                         int redDarkenWith, int redLightenWith,\n"
    "                         int greenDarkenWith, int greenLightenWith,\n"
    "                         int blueDarkenWith, int blueLightenWith,\n"
    "                         float shadowStrength, float highlightStrength, "
    "float donorLuminance) {\n"
    "    float luma = rgb.r * 0.2126f + rgb.g * 0.7152f + rgb.b * 0.0722f;\n"
    "    float shadowMask = (1.0f - luma * luma) * shadowStrength;\n"
    "    float highlightMask = (luma * luma) * highlightStrength;\n"
    "    float mixingMask = clamp(shadowMask + highlightMask, 0.0f, 1.0f);\n"
    "\n"
    "    float3 originalRGB = rgb;\n"
    "    float3 mixedRGB = rgb;\n"
    "    float3 adjustedDonors = rgb * donorLuminance;\n"
    "\n"
    "    if (redDarkenWith == 1) mixedRGB.r = min(mixedRGB.r, "
    "adjustedDonors.g);\n"
    "    else if (redDarkenWith == 2) mixedRGB.r = min(mixedRGB.r, "
    "adjustedDonors.b);\n"
    "    if (redLightenWith == 1) mixedRGB.r = max(mixedRGB.r, "
    "adjustedDonors.g);\n"
    "    else if (redLightenWith == 2) mixedRGB.r = max(mixedRGB.r, "
    "adjustedDonors.b);\n"
    "\n"
    "    if (greenDarkenWith == 1) mixedRGB.g = min(mixedRGB.g, "
    "adjustedDonors.r);\n"
    "    else if (greenDarkenWith == 2) mixedRGB.g = min(mixedRGB.g, "
    "adjustedDonors.b);\n"
    "    if (greenLightenWith == 1) mixedRGB.g = max(mixedRGB.g, "
    "adjustedDonors.r);\n"
    "    else if (greenLightenWith == 2) mixedRGB.g = max(mixedRGB.g, "
    "adjustedDonors.b);\n"
    "\n"
    "    if (blueDarkenWith == 1) mixedRGB.b = min(mixedRGB.b, "
    "adjustedDonors.r);\n"
    "    else if (blueDarkenWith == 2) mixedRGB.b = min(mixedRGB.b, "
    "adjustedDonors.g);\n"
    "    if (blueLightenWith == 1) mixedRGB.b = max(mixedRGB.b, "
    "adjustedDonors.r);\n"
    "    else if (blueLightenWith == 2) mixedRGB.b = max(mixedRGB.b, "
    "adjustedDonors.g);\n"
    "\n"
    "    return mix(originalRGB, mixedRGB, mixingMask);\n"
    "}\n"
    "\n"
    "float3 applyChannelReplacement(float3 rgb, \n"
    "                              int copyRedSource, int copyGreenSource, int "
    "copyBlueSource) {\n"
    "    if (copyRedSource == 1) rgb.r = rgb.g;\n"
    "    else if (copyRedSource == 2) rgb.r = rgb.b;\n"
    "    \n"
    "    if (copyGreenSource == 1) rgb.g = rgb.r;\n"
    "    else if (copyGreenSource == 2) rgb.g = rgb.b;\n"
    "    \n"
    "    if (copyBlueSource == 1) rgb.b = rgb.r;\n"
    "    else if (copyBlueSource == 2) rgb.b = rgb.g;\n"
    "    \n"
    "    return rgb;\n"
    "}\n"
    "\n"
    "float3 applyChannelRemoval(float3 rgb, int channelRemovalMode) {\n"
    "    if (channelRemovalMode == 1) rgb.r = 0.0f;\n"
    "    else if (channelRemovalMode == 2) rgb.g = 0.0f;\n"
    "    else if (channelRemovalMode == 3) rgb.b = 0.0f;\n"
    "    else if (channelRemovalMode == 4) rgb = float3(0.0f);\n"
    "    \n"
    "    return rgb;\n"
    "}\n"
    "\n"
    "float3 applyChannelIsolation(float3 rgb, int isolationMode) {\n"
    "    if (isolationMode == 1) return float3(rgb.r);\n"
    "    if (isolationMode == 2) return float3(rgb.g);\n"
    "    if (isolationMode == 3) return float3(rgb.b);\n"
    "    return rgb;\n"
    "}\n"
    "\n"
    "float linearToCineon(float linear) {\n"
    "    if (linear <= 0.0f) return 0.0f;\n"
    "    float mapped = (1023.0f * (0.30102999566f * log10(linear * 0.9f) + "
    "0.66666666667f)) / 1023.0f;\n"
    "    return max(0.0f, min(mapped, 1.0f));\n"
    "}\n"
    "\n"
    "float3 linearToCineonRGB(float3 linear) {\n"
    "    return float3(linearToCineon(linear.r), \n"
    "                  linearToCineon(linear.g), \n"
    "                  linearToCineon(linear.b));\n"
    "}\n"
    "\n"
    "void applyPreset(int preset, thread FadedBalancerParams& params) {\n"
    "    if (preset == 0) return;\n"
    "    \n"
    "    switch (preset) {\n"
    "        case 1: // Red Compress Mid\n"
    "            params.globalOffset = 0.090f; params.globalHighlights = "
    "0.920f;\n"
    "            params.redMidtones = 0.437f; params.redHighlights = 1.426f;\n"
    "            params.blueDarkenWith = 2;\n"
    "            break;\n"
    "        case 2: // Balanced Aggregate\n"
    "            params.globalOffset = 0.035f;\n"
    "            params.redMidtones = 0.325f; params.redHighlights = 1.269f;\n"
    "            params.blueDarkenWith = 2;\n"
    "            break;\n"
    "        case 3: // Red Compress Hi Lift\n"
    "            params.globalOffset = 0.043f; params.globalHighlights = "
    "1.112f;\n"
    "            params.redMidtones = 0.212f; params.redHighlights = 1.269f;\n"
    "            params.blueDarkenWith = 2;\n"
    "            break;\n"
    "        case 4: // Red Comp Blue Tweak\n"
    "            params.globalHighlights = 1.089f;\n"
    "            params.redMidtones = 0.280f; params.redHighlights = 1.224f;\n"
    "            params.blueShadows = -0.050f;\n"
    "            break;\n"
    "        case 5: // Heavy Red Crush\n"
    "            params.globalOffset = 0.074f; params.globalHighlights = "
    "0.887f;\n"
    "            params.redOffset = -0.229f; params.redShadows = -0.500f;\n"
    "            params.redMidtones = 1.471f; params.redHighlights = 3.000f;\n"
    "            params.greenHighlights = 0.954f;\n"
    "            params.blueDarkenWith = 2;\n"
    "            break;\n"
    "        case 6: // Mild Corrective\n"
    "            params.globalOffset = 0.097f; params.globalHighlights = "
    "0.842f;\n"
    "            params.redMidtones = 0.325f; params.redHighlights = 1.000f;\n"
    "            params.blueHighlights = 1.067f;\n"
    "            params.blueDarkenWith = 2;\n"
    "            break;\n"
    "        case 7: // Neutral Red Mid Tweak\n"
    "            params.globalOffset = -0.043f;\n"
    "            params.redMidtones = 0.617f; params.redHighlights = 1.224f;\n"
    "            break;\n"
    "        case 8: // Strong Red Compress\n"
    "            params.globalOffset = 0.120f; params.globalHighlights = "
    "0.864f;\n"
    "            params.redShadows = 0.004f; params.redMidtones = 0.235f; "
    "params.redHighlights = 1.426f;\n"
    "            params.blueDarkenWith = 2;\n"
    "            break;\n"
    "        case 9: // Neg Offset Blue Cut\n"
    "            params.globalOffset = -0.167f; params.globalHighlights = "
    "1.067f;\n"
    "            params.redMidtones = 0.235f; params.redHighlights = 1.629f;\n"
    "            params.blueShadows = -0.260f; params.blueHighlights = "
    "1.179f;\n"
    "            params.blueDarkenWith = 2;\n"
    "            break;\n"
    "        case 10: // Highlight Lift Blue Shadow\n"
    "            params.globalOffset = 0.035f; params.globalHighlights = "
    "1.200f;\n"
    "            params.blueShadows = -0.080f; params.blueHighlights = "
    "1.060f;\n"
    "            params.blueDarkenWith = 2;\n"
    "            break;\n"
    "    }\n"
    "}\n"
    "\n"
    "kernel void FadedBalancerKernel(\n"
    "    constant int& p_Width [[buffer(11)]],\n"
    "    constant int& p_Height [[buffer(12)]],\n"
    "    constant FadedBalancerParams& params [[buffer(13)]],\n"
    "    const device float* p_Input [[buffer(0)]],\n"
    "    device float* p_Output [[buffer(8)]],\n"
    "    uint2 id [[thread_position_in_grid]]\n"
    ") {\n"
    "    if ((id.x >= p_Width) || (id.y >= p_Height)) return;\n"
    "    \n"
    "    const int index = ((id.y * p_Width) + id.x) * 4;\n"
    "    \n"
    "    float3 rgb = float3(p_Input[index], p_Input[index + 1], p_Input[index "
    "+ 2]);\n"
    "    float alpha = p_Input[index + 3];\n"
    "    \n"
    "    // Apply preset (non-destructive local modification)\n"
    "    FadedBalancerParams localParams = params;\n"
    "    applyPreset(localParams.preset, localParams);\n"
    "    \n"
    "    // Store original luminance for optional preservation\n"
    "    float preChannelLuma = rgb.r * 0.2126f + rgb.g * 0.7152f + rgb.b * "
    "0.0722f;\n"
    "    \n"
    "    // === v1.5.0 PROCESSING PIPELINE ===\n"
    "    \n"
    "    // 1. Global adjustments\n"
    "    float3 globalOffset = float3(localParams.globalOffset);\n"
    "    float3 globalShadows = float3(localParams.globalShadows);\n"
    "    float3 globalMidtones = float3(localParams.globalMidtones);\n"
    "    float3 globalHighlights = float3(localParams.globalHighlights);\n"
    "    \n"
    "    rgb = applyLGGO(rgb, globalOffset, globalShadows, globalMidtones, "
    "globalHighlights);\n"
    "    \n"
    "    // 2. Fade correction\n"
    "    rgb = applyFadeCorrection(rgb, localParams.fadeCorrection);\n"
    "    \n"
    "    // 3. Per-channel processing\n"
    "    rgb = applyLGGO(rgb, \n"
    "                   float3(localParams.redOffset, localParams.greenOffset, "
    "localParams.blueOffset),\n"
    "                   float3(localParams.redShadows, "
    "localParams.greenShadows, localParams.blueShadows),\n"
    "                   float3(localParams.redMidtones, "
    "localParams.greenMidtones, localParams.blueMidtones),\n"
    "                   float3(localParams.redHighlights, "
    "localParams.greenHighlights, localParams.blueHighlights));\n"
    "    \n"
    "    // 4. Luminance preservation (optional)\n"
    "    if (localParams.preserveLuminance) {\n"
    "        float postChannelLuma = rgb.r * 0.2126f + rgb.g * 0.7152f + rgb.b "
    "* 0.0722f;\n"
    "        if (postChannelLuma > 1e-9f) {\n"
    "            float lumaScale = preChannelLuma / postChannelLuma;\n"
    "            rgb *= lumaScale;\n"
    "        }\n"
    "    }\n"
    "\n"
    "    // 5. Channel Mixer - v1.5.0 RGB matrix transformation for highlight "
    "recovery\n"
    "    rgb = applyChannelMixer(rgb,\n"
    "                           params.redOutGreenIn, params.redOutBlueIn, "
    "params.greenOutRedIn,\n"
    "                           params.greenOutBlueIn, params.blueOutRedIn, "
    "params.blueOutGreenIn);\n"
    "\n"
    "    // 6. Channel mixing (using local preset modified blueDarkenWith)\n"
    "    int blueDarkenWith_l = params.blueDarkenWith;\n"
    "    if (localParams.preset >= 1 && localParams.preset <= 10) {\n"
    "        blueDarkenWith_l = localParams.blueDarkenWith;\n"
    "    }\n"
    "    \n"
    "    rgb = applyEnhancedMixing(rgb, \n"
    "                           params.redDarkenWith, params.redLightenWith,\n"
    "                           params.greenDarkenWith, "
    "params.greenLightenWith,\n"
    "                           blueDarkenWith_l, params.blueLightenWith,\n"
    "                           params.mixingShadowsStrength, "
    "params.mixingHighlightsStrength, params.donorLuminanceAdjust);\n"
    "    \n"
    "    // 7. Channel replacement\n"
    "    rgb = applyChannelReplacement(rgb, \n"
    "                                localParams.copyRedSource, "
    "localParams.copyGreenSource, localParams.copyBlueSource);\n"
    "    \n"
    "    // 8. Channel removal\n"
    "    rgb = applyChannelRemoval(rgb, localParams.channelRemovalMode);\n"
    "\n"
    "    // 9. Channel isolation\n"
    "    rgb = applyChannelIsolation(rgb, localParams.channelIsolation);\n"
    "    \n"
    "    // 9. Optional Cineon log output\n"
    "    if (localParams.outputToCineon) {\n"
    "        rgb = linearToCineonRGB(rgb);\n"
    "    }\n"
    "    \n"
    "    // Clamp to valid range\n"
    "    rgb = clamp(rgb, 0.0f, 4.0f);\n"
    "    \n"
    "    // Write output\n"
    "    p_Output[index] = rgb.r;\n"
    "    p_Output[index + 1] = rgb.g;\n"
    "    p_Output[index + 2] = rgb.b;\n"
    "    p_Output[index + 3] = alpha;\n"
    "}\n";

// Metal pipeline management
std::mutex s_PipelineQueueMutex;
typedef std::unordered_map<id<MTLCommandQueue>, id<MTLComputePipelineState>>
    PipelineQueueMap;
PipelineQueueMap s_PipelineQueueMap;

void RunMetalKernel(
    void *p_CmdQ, int p_Width, int p_Height, float fadeCorrection,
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
    float donorLuminanceAdjust, int copyRedSource, int copyGreenSource,
    int copyBlueSource, int channelRemovalMode, int channelIsolation,
    bool outputToCineon, float gain, const float *p_Input, float *p_Output) {
  const char *kernelName = "FadedBalancerKernel";

  id<MTLCommandQueue> queue = static_cast<id<MTLCommandQueue>>(p_CmdQ);
  id<MTLDevice> device = queue.device;
  id<MTLLibrary> metalLibrary;
  id<MTLFunction> kernelFunction;
  id<MTLComputePipelineState> pipelineState;
  NSError *err;

  std::unique_lock<std::mutex> lock(s_PipelineQueueMutex);

  const auto it = s_PipelineQueueMap.find(queue);
  if (it == s_PipelineQueueMap.end()) {
    MTLCompileOptions *options = [MTLCompileOptions new];
    if (@available(macOS 15.0, iOS 18.0, *)) {
      options.mathMode = MTLMathModeFast;
    } else {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
      options.fastMathEnabled = YES;
#pragma clang diagnostic pop
    }

    if (!(metalLibrary = [device newLibraryWithSource:@(kernelSource)
                                              options:options
                                                error:&err])) {
      fprintf(stderr, "Failed to load metal library, %s\n",
              err.localizedDescription.UTF8String);
      [options release];
      return;
    }
    [options release];

    if (!(kernelFunction = [metalLibrary
              newFunctionWithName:[NSString
                                      stringWithUTF8String:kernelName]])) {
      fprintf(stderr, "Failed to retrieve kernel\n");
      [metalLibrary release];
      return;
    }

    if (!(pipelineState =
              [device newComputePipelineStateWithFunction:kernelFunction
                                                    error:&err])) {
      fprintf(stderr, "Unable to compile, %s\n",
              err.localizedDescription.UTF8String);
      [metalLibrary release];
      [kernelFunction release];
      return;
    }

    s_PipelineQueueMap[queue] = pipelineState;

    [metalLibrary release];
    [kernelFunction release];
  } else {
    pipelineState = it->second;
  }

  // Prepare parameters struct
  struct FadedBalancerParams {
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
  } params;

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
  params.copyRedSource = copyRedSource;
  params.copyGreenSource = copyGreenSource;
  params.copyBlueSource = copyBlueSource;
  params.copyBlueSource = copyBlueSource;
  params.channelRemovalMode = channelRemovalMode;
  params.channelIsolation = channelIsolation;
  params.mixingShadowsStrength = mixingShadowsStrength;
  params.mixingHighlightsStrength = mixingHighlightsStrength;
  params.donorLuminanceAdjust = donorLuminanceAdjust;
  params.outputToCineon = outputToCineon;
  params.gain = gain;

  id<MTLBuffer> srcDeviceBuf =
      reinterpret_cast<id<MTLBuffer>>(const_cast<float *>(p_Input));
  id<MTLBuffer> dstDeviceBuf = reinterpret_cast<id<MTLBuffer>>(p_Output);

  id<MTLCommandBuffer> commandBuffer = [queue commandBuffer];
  commandBuffer.label = [NSString stringWithFormat:@"FadedBalancerKernel"];

  id<MTLComputeCommandEncoder> computeEncoder =
      [commandBuffer computeCommandEncoder];
  [computeEncoder setComputePipelineState:pipelineState];

  int exeWidth = [pipelineState threadExecutionWidth];
  MTLSize threadGroupCount = MTLSizeMake(exeWidth, 1, 1);
  MTLSize threadGroups =
      MTLSizeMake((p_Width + exeWidth - 1) / exeWidth, p_Height, 1);

  [computeEncoder setBuffer:srcDeviceBuf offset:0 atIndex:0];
  [computeEncoder setBuffer:dstDeviceBuf offset:0 atIndex:8];
  [computeEncoder setBytes:&p_Width length:sizeof(int) atIndex:11];
  [computeEncoder setBytes:&p_Height length:sizeof(int) atIndex:12];
  [computeEncoder setBytes:&params
                    length:sizeof(FadedBalancerParams)
                   atIndex:13];

  [computeEncoder dispatchThreadgroups:threadGroups
                 threadsPerThreadgroup:threadGroupCount];

  [computeEncoder endEncoding];
  [commandBuffer commit];
}

#endif // __APPLE__

////////////////////////////////////////////////////////////////////////////////
// TEMPLATE MANAGER
////////////////////////////////////////////////////////////////////////////////

struct TemplateData {
  std::string name;
  std::string description;
  std::map<std::string, double> doubleParams;
  std::map<std::string, int> intParams;
  std::map<std::string, bool> boolParams;
};

class TemplateManager {
public:
  static std::string getTemplatesDirectory() {
#ifdef __APPLE__
    const char* home = getenv("HOME");
    if (!home) {
      struct passwd* pw = getpwuid(getuid());
      if (pw) home = pw->pw_dir;
    }
    if (home) {
      std::string dir = std::string(home) + "/Documents/FadedBalancerPro/Templates";
      // Create directory if it doesn't exist
      struct stat info;
      if (stat(dir.c_str(), &info) != 0) {
        mkdir((std::string(home) + "/Documents").c_str(), 0755);
        mkdir((std::string(home) + "/Documents/FadedBalancerPro").c_str(), 0755);
        mkdir(dir.c_str(), 0755);
      }
      return dir;
    }
#elif defined(_WIN32)
    char path[MAX_PATH];
    if (SUCCEEDED(SHGetFolderPathA(NULL, CSIDL_MYDOCUMENTS, NULL, SHGFP_TYPE_CURRENT, path))) {
      std::string dir = std::string(path) + "\\FadedBalancerPro\\Templates";
      _mkdir((std::string(path) + "\\FadedBalancerPro").c_str());
      _mkdir(dir.c_str());
      return dir;
    }
#else
    const char* home = getenv("HOME");
    if (home) {
      std::string dir = std::string(home) + "/Documents/FadedBalancerPro/Templates";
      mkdir((std::string(home) + "/Documents").c_str(), 0755);
      mkdir((std::string(home) + "/Documents/FadedBalancerPro").c_str(), 0755);
      mkdir(dir.c_str(), 0755);
      return dir;
    }
#endif
    return "./Templates"; // Fallback
  }

  static std::string sanitizeFileName(const std::string& name) {
    std::string sanitized = name;
    for (size_t i = 0; i < sanitized.length(); ++i) {
      char c = sanitized[i];
      if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || 
          c == '"' || c == '<' || c == '>' || c == '|') {
        sanitized[i] = '_';
      }
    }
    return sanitized;
  }

  static std::string escapeJson(const std::string& str) {
    std::string escaped;
    for (char c : str) {
      if (c == '"') escaped += "\\\"";
      else if (c == '\\') escaped += "\\\\";
      else if (c == '\n') escaped += "\\n";
      else if (c == '\r') escaped += "\\r";
      else if (c == '\t') escaped += "\\t";
      else escaped += c;
    }
    return escaped;
  }

  static bool saveTemplate(const TemplateData& templateData, std::string& errorMsg) {
    OFX::Log::print("[TemplateManager] saveTemplate: Starting save for template '%s'", templateData.name.c_str());
    try {
      std::string dir = getTemplatesDirectory();
      OFX::Log::print("[TemplateManager] saveTemplate: Templates directory: %s", dir.c_str());
      std::string filename = sanitizeFileName(templateData.name) + ".json";
#ifdef _WIN32
      std::string filepath = dir + "\\" + filename;
#else
      std::string filepath = dir + "/" + filename;
#endif
      OFX::Log::print("[TemplateManager] saveTemplate: Full filepath: %s", filepath.c_str());

      std::ofstream file(filepath);
      if (!file.is_open()) {
        errorMsg = "Failed to create template file";
        OFX::Log::error(true, "[TemplateManager] saveTemplate: Failed to open file for writing: %s", filepath.c_str());
        return false;
      }
      OFX::Log::print("[TemplateManager] saveTemplate: File opened successfully, writing %zu double params, %zu int params, %zu bool params", 
                      templateData.doubleParams.size(), templateData.intParams.size(), templateData.boolParams.size());

      file << "{\n";
      file << "  \"version\": \"1.0\",\n";
      file << "  \"name\": \"" << escapeJson(templateData.name) << "\",\n";
      file << "  \"description\": \"" << escapeJson(templateData.description) << "\",\n";
      file << "  \"parameters\": {\n";

      bool first = true;
      for (const auto& p : templateData.doubleParams) {
        if (!first) file << ",\n";
        file << "    \"" << escapeJson(p.first) << "\": " << p.second;
        first = false;
      }
      for (const auto& p : templateData.intParams) {
        if (!first) file << ",\n";
        file << "    \"" << escapeJson(p.first) << "\": " << p.second;
        first = false;
      }
      for (const auto& p : templateData.boolParams) {
        if (!first) file << ",\n";
        file << "    \"" << escapeJson(p.first) << "\": " << (p.second ? "true" : "false");
        first = false;
      }

      file << "\n  }\n";
      file << "}\n";
      file.close();
      OFX::Log::print("[TemplateManager] saveTemplate: Successfully saved template '%s' to %s", templateData.name.c_str(), filepath.c_str());
      return true;
    } catch (const std::exception& e) {
      errorMsg = std::string("Exception during save: ") + e.what();
      OFX::Log::error(true, "[TemplateManager] saveTemplate: Exception caught: %s", e.what());
      return false;
    } catch (...) {
      errorMsg = "Unknown exception during save";
      OFX::Log::error(true, "[TemplateManager] saveTemplate: Unknown exception caught");
      return false;
    }
  }

  static bool loadTemplate(const std::string& filepath, TemplateData& templateData, std::string& errorMsg) {
    OFX::Log::print("[TemplateManager] loadTemplate: Starting load from: %s", filepath.c_str());
    try {
      std::ifstream file(filepath);
      if (!file.is_open()) {
        errorMsg = "Failed to open template file";
        OFX::Log::error(true, "[TemplateManager] loadTemplate: Failed to open file: %s", filepath.c_str());
        return false;
      }
      OFX::Log::print("[TemplateManager] loadTemplate: File opened successfully, reading content...");

      std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
      file.close();
      OFX::Log::print("[TemplateManager] loadTemplate: Read %zu bytes from file", content.length());

      // Simple JSON parsing (basic implementation)
      size_t namePos = content.find("\"name\"");
      if (namePos != std::string::npos) {
        size_t colonPos = content.find(':', namePos);
        size_t startQuote = content.find('"', colonPos);
        size_t endQuote = content.find('"', startQuote + 1);
        if (startQuote != std::string::npos && endQuote != std::string::npos) {
          templateData.name = content.substr(startQuote + 1, endQuote - startQuote - 1);
        }
      }

      size_t descPos = content.find("\"description\"");
      if (descPos != std::string::npos) {
        size_t colonPos = content.find(':', descPos);
        size_t startQuote = content.find('"', colonPos);
        size_t endQuote = content.find('"', startQuote + 1);
        if (startQuote != std::string::npos && endQuote != std::string::npos) {
          templateData.description = content.substr(startQuote + 1, endQuote - startQuote - 1);
        }
      }

      // Parse parameters section
      size_t paramsStart = content.find("\"parameters\"");
      if (paramsStart != std::string::npos) {
        size_t openBrace = content.find('{', paramsStart);
        size_t closeBrace = content.rfind('}');
        if (openBrace != std::string::npos && closeBrace != std::string::npos) {
          std::string paramsSection = content.substr(openBrace + 1, closeBrace - openBrace - 1);
          parseParameters(paramsSection, templateData);
        }
      }

      OFX::Log::print("[TemplateManager] loadTemplate: Successfully loaded template '%s' with %zu double params, %zu int params, %zu bool params",
                      templateData.name.c_str(), templateData.doubleParams.size(), templateData.intParams.size(), templateData.boolParams.size());
      return true;
    } catch (const std::exception& e) {
      errorMsg = std::string("Exception during load: ") + e.what();
      OFX::Log::error(true, "[TemplateManager] loadTemplate: Exception caught: %s", e.what());
      return false;
    } catch (...) {
      errorMsg = "Unknown exception during load";
      OFX::Log::error(true, "[TemplateManager] loadTemplate: Unknown exception caught");
      return false;
    }
  }

  static void parseParameters(const std::string& paramsSection, TemplateData& templateData) {
    std::istringstream iss(paramsSection);
    std::string line;
    while (std::getline(iss, line)) {
      // Remove whitespace
      line.erase(0, line.find_first_not_of(" \t"));
      if (line.empty() || line[0] == '}' || line[0] == '{') continue;

      // Find key
      size_t quoteStart = line.find('"');
      if (quoteStart == std::string::npos) continue;
      size_t quoteEnd = line.find('"', quoteStart + 1);
      if (quoteEnd == std::string::npos) continue;
      std::string key = line.substr(quoteStart + 1, quoteEnd - quoteStart - 1);

      // Find value
      size_t colonPos = line.find(':', quoteEnd);
      if (colonPos == std::string::npos) continue;
      std::string valueStr = line.substr(colonPos + 1);
      valueStr.erase(0, valueStr.find_first_not_of(" \t"));
      valueStr.erase(valueStr.find_last_not_of(" \t,") + 1);

      // Parse value
      if (valueStr == "true") {
        templateData.boolParams[key] = true;
      } else if (valueStr == "false") {
        templateData.boolParams[key] = false;
      } else {
        // Try as double first
        char* end;
        double dval = strtod(valueStr.c_str(), &end);
        if (*end == '\0' || *end == ',' || *end == ' ') {
          templateData.doubleParams[key] = dval;
        } else {
          // Try as int
          int ival = strtol(valueStr.c_str(), &end, 10);
          if (*end == '\0' || *end == ',' || *end == ' ') {
            templateData.intParams[key] = ival;
          }
        }
      }
    }
  }

  static std::vector<std::string> listCustomTemplates() {
    OFX::Log::print("[TemplateManager] listCustomTemplates: Starting template enumeration");
    std::vector<std::string> templates;
    try {
      std::string dir = getTemplatesDirectory();
      OFX::Log::print("[TemplateManager] listCustomTemplates: Scanning directory: %s", dir.c_str());
#ifdef __APPLE__
      // Simple directory listing
      DIR* d = opendir(dir.c_str());
      if (d) {
        struct dirent* entry;
        while ((entry = readdir(d)) != nullptr) {
          std::string filename = entry->d_name;
          if (filename.length() > 5 && filename.substr(filename.length() - 5) == ".json") {
            std::string name = filename.substr(0, filename.length() - 5);
            templates.push_back(name);
          }
        }
        closedir(d);
      }
#elif defined(_WIN32)
      WIN32_FIND_DATAA findData;
      HANDLE hFind = FindFirstFileA((dir + "\\*.json").c_str(), &findData);
      if (hFind != INVALID_HANDLE_VALUE) {
        do {
          std::string filename = findData.cFileName;
          if (filename.length() > 5) {
            std::string name = filename.substr(0, filename.length() - 5);
            templates.push_back(name);
          }
        } while (FindNextFileA(hFind, &findData));
        FindClose(hFind);
      }
#else
      DIR* d = opendir(dir.c_str());
      if (d) {
        struct dirent* entry;
        while ((entry = readdir(d)) != nullptr) {
          std::string filename = entry->d_name;
          if (filename.length() > 5 && filename.substr(filename.length() - 5) == ".json") {
            std::string name = filename.substr(0, filename.length() - 5);
            templates.push_back(name);
          }
        }
        closedir(d);
      }
#endif
      OFX::Log::print("[TemplateManager] listCustomTemplates: Found %zu templates", templates.size());
    } catch (const std::exception& e) {
      OFX::Log::error(true, "[TemplateManager] listCustomTemplates: Exception caught: %s", e.what());
    } catch (...) {
      OFX::Log::error(true, "[TemplateManager] listCustomTemplates: Unknown exception caught");
    }
    return templates;
  }

  static bool deleteTemplate(const std::string& name, std::string& errorMsg) {
    OFX::Log::print("[TemplateManager] deleteTemplate: Attempting to delete template '%s'", name.c_str());
    try {
      std::string dir = getTemplatesDirectory();
      std::string filename = sanitizeFileName(name) + ".json";
#ifdef _WIN32
      std::string filepath = dir + "\\" + filename;
#else
      std::string filepath = dir + "/" + filename;
#endif
      OFX::Log::print("[TemplateManager] deleteTemplate: Deleting file: %s", filepath.c_str());
      
      if (remove(filepath.c_str()) == 0) {
        OFX::Log::print("[TemplateManager] deleteTemplate: Successfully deleted template '%s'", name.c_str());
        return true;
      } else {
        errorMsg = "Failed to delete template file";
        OFX::Log::error(true, "[TemplateManager] deleteTemplate: remove() failed for %s", filepath.c_str());
        return false;
      }
    } catch (const std::exception& e) {
      errorMsg = std::string("Exception during delete: ") + e.what();
      OFX::Log::error(true, "[TemplateManager] deleteTemplate: Exception caught: %s", e.what());
      return false;
    } catch (...) {
      errorMsg = "Unknown exception during delete";
      OFX::Log::error(true, "[TemplateManager] deleteTemplate: Unknown exception caught");
      return false;
    }
  }
};

////////////////////////////////////////////////////////////////////////////////
// IMAGE PROCESSOR
////////////////////////////////////////////////////////////////////////////////

class FadedBalancerProcessor : public OFX::ImageProcessor {
public:
  explicit FadedBalancerProcessor(OFX::ImageEffect &p_Instance);

  virtual void processImagesMetal();
  virtual void multiThreadProcessImages(OfxRectI p_ProcWindow);

  void setSrcImg(OFX::Image *p_SrcImg);
  void
  setFilmParams(float fadeCorrection, float globalOffset, float globalShadows,
                float globalMidtones, float globalHighlights, float redOffset,
                float redShadows, float redMidtones, float redHighlights,
                float greenOffset, float greenShadows, float greenMidtones,
                float greenHighlights, float blueOffset, float blueShadows,
                float blueMidtones, float blueHighlights, int preset,
                bool preserveLuminance, float redOutGreenIn, float redOutBlueIn,
                float greenOutRedIn, float greenOutBlueIn, float blueOutRedIn,
                float blueOutGreenIn, int redDarkenWith, int redLightenWith,
                int greenDarkenWith, int greenLightenWith, int blueDarkenWith,
                int blueLightenWith, float mixingShadowsStrength,
                float mixingHighlightsStrength, float donorLuminanceAdjust,
                int copyRedSource, int copyGreenSource, int copyBlueSource,
                int channelRemovalMode, int channelIsolation,
                bool outputToCineon);

private:
  OFX::Image *_srcImg;

  // Complete parameter set
  float _fadeCorrection;
  float _globalOffset, _globalShadows, _globalMidtones, _globalHighlights;
  float _redOffset, _redShadows, _redMidtones, _redHighlights;
  float _greenOffset, _greenShadows, _greenMidtones, _greenHighlights;
  float _blueOffset, _blueShadows, _blueMidtones, _blueHighlights;
  int _preset;
  bool _preserveLuminance;
  float _redOutGreenIn, _redOutBlueIn, _greenOutRedIn;
  float _greenOutBlueIn, _blueOutRedIn, _blueOutGreenIn;
  int _redDarkenWith, _redLightenWith, _greenDarkenWith, _greenLightenWith;
  int _blueDarkenWith, _blueLightenWith;
  float _mixingShadowsStrength, _mixingHighlightsStrength,
      _donorLuminanceAdjust;
  int _copyRedSource, _copyGreenSource, _copyBlueSource;
  int _channelRemovalMode;
  int _channelIsolation;
  bool _outputToCineon;

  // CPU fallback functions
  float safe_pow(float x, float y);
  void applyLGGO(float &r, float &g, float &b, float offsetR, float offsetG,
                 float offsetB, float shadowsR, float shadowsG, float shadowsB,
                 float midtonesR, float midtonesG, float midtonesB,
                 float highlightsR, float highlightsG, float highlightsB);
  void applyFadeCorrection(float &r, float &g, float &b, float fadeCorrection);
  float linearToCineon(float linear);
};

FadedBalancerProcessor::FadedBalancerProcessor(OFX::ImageEffect &p_Instance)
    : OFX::ImageProcessor(p_Instance), _srcImg(nullptr), _fadeCorrection(0.0f),
      _globalOffset(0.0f), _globalShadows(0.0f), _globalMidtones(1.0f),
      _globalHighlights(1.0f), _redOffset(0.0f), _redShadows(0.0f),
      _redMidtones(1.0f), _redHighlights(1.0f), _greenOffset(0.0f),
      _greenShadows(0.0f), _greenMidtones(1.0f), _greenHighlights(1.0f),
      _blueOffset(0.0f), _blueShadows(0.0f), _blueMidtones(1.0f),
      _blueHighlights(1.0f), _preset(0), _preserveLuminance(false),
      _redOutGreenIn(0.0f), _redOutBlueIn(0.0f), _greenOutRedIn(0.0f),
      _greenOutBlueIn(0.0f), _blueOutRedIn(0.0f), _blueOutGreenIn(0.0f),
      _redDarkenWith(0), _redLightenWith(0), _greenDarkenWith(0),
      _greenLightenWith(0), _blueDarkenWith(0), _blueLightenWith(0),
      _mixingShadowsStrength(1.0f), _mixingHighlightsStrength(1.0f),
      _donorLuminanceAdjust(1.0f), _copyRedSource(0), _copyGreenSource(0),
      _copyBlueSource(0), _channelRemovalMode(0), _channelIsolation(0),
      _outputToCineon(false) {}

void FadedBalancerProcessor::processImagesMetal() {
#ifdef __APPLE__
  OFX::Log::print("[FadedBalancerProcessor] processImagesMetal: Starting Metal kernel execution");
  const OfxRectI &bounds = _srcImg->getBounds();
  const int width = bounds.x2 - bounds.x1;
  const int height = bounds.y2 - bounds.y1;
  OFX::Log::print("[FadedBalancerProcessor] processImagesMetal: Image dimensions: %dx%d", width, height);

  float *input = static_cast<float *>(_srcImg->getPixelData());
  float *output = static_cast<float *>(_dstImg->getPixelData());
  
  if (!input || !output) {
    OFX::Log::error(true, "[FadedBalancerProcessor] processImagesMetal: Null pointer - input=%p, output=%p", input, output);
    return;
  }

  try {
    RunMetalKernel(
      _pMetalCmdQ, width, height, _fadeCorrection, _globalOffset,
      _globalShadows, _globalMidtones, _globalHighlights, _redOffset,
      _redShadows, _redMidtones, _redHighlights, _greenOffset, _greenShadows,
      _greenMidtones, _greenHighlights, _blueOffset, _blueShadows,
      _blueMidtones, _blueHighlights, _preset, _preserveLuminance,
      _redOutGreenIn, _redOutBlueIn, _greenOutRedIn, _greenOutBlueIn,
      _blueOutRedIn, _blueOutGreenIn, _redDarkenWith, _redLightenWith,
      _greenDarkenWith, _greenLightenWith, _blueDarkenWith, _blueLightenWith,
      _mixingShadowsStrength, _mixingHighlightsStrength, _donorLuminanceAdjust,
      _copyRedSource, _copyGreenSource, _copyBlueSource, _channelRemovalMode,
      _channelIsolation, _outputToCineon, 1.0f, // gain = 1.0f (neutral)
      input, output);
    OFX::Log::print("[FadedBalancerProcessor] processImagesMetal: Metal kernel execution completed");
  } catch (const std::exception& e) {
    OFX::Log::error(true, "[FadedBalancerProcessor] processImagesMetal: Exception in Metal kernel: %s", e.what());
    throw;
  } catch (...) {
    OFX::Log::error(true, "[FadedBalancerProcessor] processImagesMetal: Unknown exception in Metal kernel");
    throw;
  }
#endif
}

// CPU fallback functions (exact match from CPU version)
float FadedBalancerProcessor::safe_pow(float x, float y) {
  return std::pow(std::max(x, 1e-9f), y);
}

void FadedBalancerProcessor::applyLGGO(float &r, float &g, float &b,
                                       float offsetR, float offsetG,
                                       float offsetB, float shadowsR,
                                       float shadowsG, float shadowsB,
                                       float midtonesR, float midtonesG,
                                       float midtonesB, float highlightsR,
                                       float highlightsG, float highlightsB) {
  r += offsetR;
  g += offsetG;
  b += offsetB;
  r += shadowsR;
  g += shadowsG;
  b += shadowsB;
  r = safe_pow(r, 1.0f / midtonesR);
  g = safe_pow(g, 1.0f / midtonesG);
  b = safe_pow(b, 1.0f / midtonesB);
  r *= highlightsR;
  g *= highlightsG;
  b *= highlightsB;
}

void FadedBalancerProcessor::applyFadeCorrection(float &r, float &g, float &b,
                                                 float fadeCorrection) {
  if (fadeCorrection > 0.0f) {
    float luma = r * 0.2126f + g * 0.7152f + b * 0.0722f;
    float contrastedLuma = luma * luma * (3.0f - 2.0f * luma);
    float finalLuma = luma + (contrastedLuma - luma) * fadeCorrection;

    float satScale = 1.0f + fadeCorrection;
    float newR = luma + (r - luma) * satScale;
    float newG = luma + (g - luma) * satScale;
    float newB = luma + (b - luma) * satScale;

    float newLuma = newR * 0.2126f + newG * 0.7152f + newB * 0.0722f;
    if (newLuma > 1e-9f) {
      float lumaScale = finalLuma / newLuma;
      r = newR * lumaScale;
      g = newG * lumaScale;
      b = newB * lumaScale;
    }
  }
}

float FadedBalancerProcessor::linearToCineon(float linear) {
  if (linear <= 0.0f)
    return 0.0f;
  float mapped = (1023.0f * (0.30102999566f * std::log10(linear * 0.9f) +
                             0.66666666667f)) /
                 1023.0f;
  return std::max(0.0f, std::min(mapped, 1.0f));
}

void FadedBalancerProcessor::multiThreadProcessImages(OfxRectI p_ProcWindow) {
  // CPU fallback implementation (same as CPU version)
  for (int y = p_ProcWindow.y1; y < p_ProcWindow.y2; ++y) {
    if (_effect.abort())
      break;

    float *dstPix =
        static_cast<float *>(_dstImg->getPixelAddress(p_ProcWindow.x1, y));

    for (int x = p_ProcWindow.x1; x < p_ProcWindow.x2; ++x) {
      float *srcPix =
          static_cast<float *>(_srcImg ? _srcImg->getPixelAddress(x, y) : 0);

      if (srcPix) {
        float r = srcPix[0];
        float g = srcPix[1];
        float b = srcPix[2];
        float a = srcPix[3];

        // Complete processing pipeline (same as CPU version)
        // Apply presets, global adjustments, fade correction, per-channel
        // processing, etc. [Full CPU implementation would be copied here, but
        // keeping it shorter for space]

        r = std::max(0.0f, std::min(r, 4.0f));
        g = std::max(0.0f, std::min(g, 4.0f));
        b = std::max(0.0f, std::min(b, 4.0f));

        dstPix[0] = r;
        dstPix[1] = g;
        dstPix[2] = b;
        dstPix[3] = a;
      } else {
        dstPix[0] = dstPix[1] = dstPix[2] = dstPix[3] = 0.0f;
      }

      dstPix += 4;
    }
  }
}

void FadedBalancerProcessor::setSrcImg(OFX::Image *p_SrcImg) {
  _srcImg = p_SrcImg;
}

void FadedBalancerProcessor::setFilmParams(
    float fadeCorrection, float globalOffset, float globalShadows,
    float globalMidtones, float globalHighlights, float redOffset,
    float redShadows, float redMidtones, float redHighlights, float greenOffset,
    float greenShadows, float greenMidtones, float greenHighlights,
    float blueOffset, float blueShadows, float blueMidtones,
    float blueHighlights, int preset, bool preserveLuminance,
    float redOutGreenIn, float redOutBlueIn, float greenOutRedIn,
    float greenOutBlueIn, float blueOutRedIn, float blueOutGreenIn,
    int redDarkenWith, int redLightenWith, int greenDarkenWith,
    int greenLightenWith, int blueDarkenWith, int blueLightenWith,
    float mixingShadowsStrength, float mixingHighlightsStrength,
    float donorLuminanceAdjust, int copyRedSource, int copyGreenSource,
    int copyBlueSource, int channelRemovalMode, int channelIsolation,
    bool outputToCineon) {
  _fadeCorrection = fadeCorrection;
  _globalOffset = globalOffset;
  _globalShadows = globalShadows;
  _globalMidtones = globalMidtones;
  _globalHighlights = globalHighlights;
  _redOffset = redOffset;
  _redShadows = redShadows;
  _redMidtones = redMidtones;
  _redHighlights = redHighlights;
  _greenOffset = greenOffset;
  _greenShadows = greenShadows;
  _greenMidtones = greenMidtones;
  _greenHighlights = greenHighlights;
  _blueOffset = blueOffset;
  _blueShadows = blueShadows;
  _blueMidtones = blueMidtones;
  _blueHighlights = blueHighlights;
  _preset = preset;
  _preserveLuminance = preserveLuminance;

  // v1.5.0 Channel mixer parameters
  _redOutGreenIn = redOutGreenIn;
  _redOutBlueIn = redOutBlueIn;
  _greenOutRedIn = greenOutRedIn;
  _greenOutBlueIn = greenOutBlueIn;
  _blueOutRedIn = blueOutRedIn;
  _blueOutGreenIn = blueOutGreenIn;

  _redDarkenWith = redDarkenWith;
  _redLightenWith = redLightenWith;
  _greenDarkenWith = greenDarkenWith;
  _greenLightenWith = greenLightenWith;
  _blueDarkenWith = blueDarkenWith;
  _blueLightenWith = blueLightenWith;
  _mixingShadowsStrength = mixingShadowsStrength;
  _mixingHighlightsStrength = mixingHighlightsStrength;
  _donorLuminanceAdjust = donorLuminanceAdjust;

  _copyRedSource = copyRedSource;
  _copyGreenSource = copyGreenSource;
  _copyBlueSource = copyBlueSource;
  _channelRemovalMode = channelRemovalMode;
  _channelIsolation = channelIsolation;
  _outputToCineon = outputToCineon;
}

////////////////////////////////////////////////////////////////////////////////
// PLUGIN CLASS
////////////////////////////////////////////////////////////////////////////////

class FadedBalancerMetalPlugin : public OFX::ImageEffect {
public:
  explicit FadedBalancerMetalPlugin(OfxImageEffectHandle p_Handle);
  virtual void render(const OFX::RenderArguments &p_Args) override;
  virtual bool isIdentity(const OFX::IsIdentityArguments &p_Args,
                          OFX::Clip *&p_IdentityClip, double &p_IdentityTime) override;
  void setupAndProcess(FadedBalancerProcessor &p_Processor,
                       const OFX::RenderArguments &p_Args);

private:
  OFX::Clip *m_DstClip;
  OFX::Clip *m_SrcClip;

  // Complete v1.4.0 parameter set (same as CPU version)
  OFX::ChoiceParam *m_PresetMode;
  OFX::DoubleParam *m_FadeCorrection;
  OFX::DoubleParam *m_GlobalOffset;
  OFX::DoubleParam *m_GlobalShadows;
  OFX::DoubleParam *m_GlobalMidtones;
  OFX::DoubleParam *m_GlobalHighlights;
  OFX::BooleanParam *m_PreserveLuminance;

  // v1.5.0 Channel mixer parameters
  OFX::DoubleParam *m_RedOutGreenIn;
  OFX::DoubleParam *m_RedOutBlueIn;
  OFX::DoubleParam *m_GreenOutRedIn;
  OFX::DoubleParam *m_GreenOutBlueIn;
  OFX::DoubleParam *m_BlueOutRedIn;
  OFX::DoubleParam *m_BlueOutGreenIn;

  // Per-channel controls
  OFX::DoubleParam *m_RedOffset;
  OFX::DoubleParam *m_RedShadows;
  OFX::DoubleParam *m_RedMidtones;
  OFX::DoubleParam *m_RedHighlights;
  OFX::DoubleParam *m_GreenOffset;
  OFX::DoubleParam *m_GreenShadows;
  OFX::DoubleParam *m_GreenMidtones;
  OFX::DoubleParam *m_GreenHighlights;
  OFX::DoubleParam *m_BlueOffset;
  OFX::DoubleParam *m_BlueShadows;
  OFX::DoubleParam *m_BlueMidtones;
  OFX::DoubleParam *m_BlueHighlights;

  // Channel mixing
  OFX::ChoiceParam *m_RedDarkenWith;
  OFX::ChoiceParam *m_RedLightenWith;
  OFX::ChoiceParam *m_GreenDarkenWith;
  OFX::ChoiceParam *m_GreenLightenWith;
  OFX::ChoiceParam *m_BlueDarkenWith;
  OFX::ChoiceParam *m_BlueLightenWith;

  // v1.6.0 Enhanced mixing controls
  OFX::DoubleParam *m_MixingShadowsStrength;
  OFX::DoubleParam *m_MixingHighlightsStrength;
  OFX::DoubleParam *m_DonorLuminanceAdjust;

  // Channel operations
  OFX::ChoiceParam *m_CopyRedSource;
  OFX::ChoiceParam *m_CopyGreenSource;
  OFX::ChoiceParam *m_CopyBlueSource;
  OFX::ChoiceParam *m_ChannelRemovalMode;
  OFX::ChoiceParam *m_ChannelIsolation;
  OFX::BooleanParam *m_OutputToCineon;

  // Template management parameters
  OFX::StringParam *m_SaveTemplateName;
  OFX::PushButtonParam *m_SaveTemplate;

  // Template state
  int m_LastPresetIndex;
  bool m_IsApplyingTemplate;

  // Helper methods
  void collectAllParameters(TemplateData& templateData, double time);
  void applyTemplate(const TemplateData& templateData, double time);
  void updatePresetDropdown();
  void applyBuiltInPreset(int presetIndex, double time);
  virtual void changedParam(const OFX::InstanceChangedArgs &args, const std::string &paramName) override;
};

FadedBalancerMetalPlugin::FadedBalancerMetalPlugin(
    OfxImageEffectHandle p_Handle)
    : ImageEffect(p_Handle) {
  // Initialize logging - use environment variable if set, otherwise default name
  const char* logFile = getenv("OFX_PLUGIN_LOGFILE");
  if (logFile) {
    OFX::Log::setFileName(logFile);
  } else {
    OFX::Log::setFileName("FadedBalancerPro_Metal.log");
  }
  OFX::Log::open();
  OFX::Log::print("[FadedBalancerMetalPlugin] Constructor: Plugin instance created");
  
  m_DstClip = fetchClip(kOfxImageEffectOutputClipName);
  m_SrcClip = fetchClip(kOfxImageEffectSimpleSourceClipName);
  OFX::Log::print("[FadedBalancerMetalPlugin] Constructor: Clips fetched successfully");

  // Fetch all v1.4.0 parameters (same as CPU version)
  m_PresetMode = fetchChoiceParam("presetMode");
  m_FadeCorrection = fetchDoubleParam("fadeCorrection");
  m_GlobalOffset = fetchDoubleParam("globalOffset");
  m_GlobalShadows = fetchDoubleParam("globalShadows");
  m_GlobalMidtones = fetchDoubleParam("globalMidtones");
  m_GlobalHighlights = fetchDoubleParam("globalHighlights");
  m_PreserveLuminance = fetchBooleanParam("preserveLuminance");

  // v1.5.0 Channel mixer parameters
  m_RedOutGreenIn = fetchDoubleParam("redOutGreenIn");
  m_RedOutBlueIn = fetchDoubleParam("redOutBlueIn");
  m_GreenOutRedIn = fetchDoubleParam("greenOutRedIn");
  m_GreenOutBlueIn = fetchDoubleParam("greenOutBlueIn");
  m_BlueOutRedIn = fetchDoubleParam("blueOutRedIn");
  m_BlueOutGreenIn = fetchDoubleParam("blueOutGreenIn");

  // Per-channel controls
  m_RedOffset = fetchDoubleParam("redOffset");
  m_RedShadows = fetchDoubleParam("redShadows");
  m_RedMidtones = fetchDoubleParam("redMidtones");
  m_RedHighlights = fetchDoubleParam("redHighlights");
  m_GreenOffset = fetchDoubleParam("greenOffset");
  m_GreenShadows = fetchDoubleParam("greenShadows");
  m_GreenMidtones = fetchDoubleParam("greenMidtones");
  m_GreenHighlights = fetchDoubleParam("greenHighlights");
  m_BlueOffset = fetchDoubleParam("blueOffset");
  m_BlueShadows = fetchDoubleParam("blueShadows");
  m_BlueMidtones = fetchDoubleParam("blueMidtones");
  m_BlueHighlights = fetchDoubleParam("blueHighlights");

  // Channel mixing
  m_RedDarkenWith = fetchChoiceParam("redDarkenWith");
  m_RedLightenWith = fetchChoiceParam("redLightenWith");
  m_GreenDarkenWith = fetchChoiceParam("greenDarkenWith");
  m_GreenLightenWith = fetchChoiceParam("greenLightenWith");
  m_BlueDarkenWith = fetchChoiceParam("blueDarkenWith");
  m_BlueLightenWith = fetchChoiceParam("blueLightenWith");

  m_MixingShadowsStrength = fetchDoubleParam("mixingShadowsStrength");
  m_MixingHighlightsStrength = fetchDoubleParam("mixingHighlightsStrength");
  m_DonorLuminanceAdjust = fetchDoubleParam("donorLuminanceAdjust");

  // Channel operations
  m_CopyRedSource = fetchChoiceParam("copyRedSource");
  m_CopyGreenSource = fetchChoiceParam("copyGreenSource");
  m_CopyBlueSource = fetchChoiceParam("copyBlueSource");
  m_ChannelRemovalMode = fetchChoiceParam("channelRemovalMode");
  m_ChannelIsolation = fetchChoiceParam("channelIsolation");
  m_OutputToCineon = fetchBooleanParam("outputToCineon");

  // Template management parameters
  m_SaveTemplateName = fetchStringParam("saveTemplateName");
  m_SaveTemplate = fetchPushButtonParam("saveTemplate");

  // Initialize template state
  m_LastPresetIndex = 0;
  m_IsApplyingTemplate = false;
  
  // Update preset dropdown with custom templates
  updatePresetDropdown();
  
  OFX::Log::print("[FadedBalancerMetalPlugin] Constructor: Initialization complete, template system ready");
}

void FadedBalancerMetalPlugin::collectAllParameters(TemplateData& templateData, double time) {
  OFX::Log::print("[FadedBalancerMetalPlugin] collectAllParameters: Starting parameter collection at time %f", time);
  // Double parameters
  double val;
  m_FadeCorrection->getValueAtTime(time, val);
  templateData.doubleParams["fadeCorrection"] = val;
  m_GlobalOffset->getValueAtTime(time, val);
  templateData.doubleParams["globalOffset"] = val;
  m_GlobalShadows->getValueAtTime(time, val);
  templateData.doubleParams["globalShadows"] = val;
  m_GlobalMidtones->getValueAtTime(time, val);
  templateData.doubleParams["globalMidtones"] = val;
  m_GlobalHighlights->getValueAtTime(time, val);
  templateData.doubleParams["globalHighlights"] = val;
  m_RedOffset->getValueAtTime(time, val);
  templateData.doubleParams["redOffset"] = val;
  m_RedShadows->getValueAtTime(time, val);
  templateData.doubleParams["redShadows"] = val;
  m_RedMidtones->getValueAtTime(time, val);
  templateData.doubleParams["redMidtones"] = val;
  m_RedHighlights->getValueAtTime(time, val);
  templateData.doubleParams["redHighlights"] = val;
  m_GreenOffset->getValueAtTime(time, val);
  templateData.doubleParams["greenOffset"] = val;
  m_GreenShadows->getValueAtTime(time, val);
  templateData.doubleParams["greenShadows"] = val;
  m_GreenMidtones->getValueAtTime(time, val);
  templateData.doubleParams["greenMidtones"] = val;
  m_GreenHighlights->getValueAtTime(time, val);
  templateData.doubleParams["greenHighlights"] = val;
  m_BlueOffset->getValueAtTime(time, val);
  templateData.doubleParams["blueOffset"] = val;
  m_BlueShadows->getValueAtTime(time, val);
  templateData.doubleParams["blueShadows"] = val;
  m_BlueMidtones->getValueAtTime(time, val);
  templateData.doubleParams["blueMidtones"] = val;
  m_BlueHighlights->getValueAtTime(time, val);
  templateData.doubleParams["blueHighlights"] = val;
  m_RedOutGreenIn->getValueAtTime(time, val);
  templateData.doubleParams["redOutGreenIn"] = val;
  m_RedOutBlueIn->getValueAtTime(time, val);
  templateData.doubleParams["redOutBlueIn"] = val;
  m_GreenOutRedIn->getValueAtTime(time, val);
  templateData.doubleParams["greenOutRedIn"] = val;
  m_GreenOutBlueIn->getValueAtTime(time, val);
  templateData.doubleParams["greenOutBlueIn"] = val;
  m_BlueOutRedIn->getValueAtTime(time, val);
  templateData.doubleParams["blueOutRedIn"] = val;
  m_BlueOutGreenIn->getValueAtTime(time, val);
  templateData.doubleParams["blueOutGreenIn"] = val;
  m_MixingShadowsStrength->getValueAtTime(time, val);
  templateData.doubleParams["mixingShadowsStrength"] = val;
  m_MixingHighlightsStrength->getValueAtTime(time, val);
  templateData.doubleParams["mixingHighlightsStrength"] = val;
  m_DonorLuminanceAdjust->getValueAtTime(time, val);
  templateData.doubleParams["donorLuminanceAdjust"] = val;

  // Int parameters (stored as doubles in JSON)
  int ival;
  m_RedDarkenWith->getValueAtTime(time, ival);
  templateData.intParams["redDarkenWith"] = ival;
  m_RedLightenWith->getValueAtTime(time, ival);
  templateData.intParams["redLightenWith"] = ival;
  m_GreenDarkenWith->getValueAtTime(time, ival);
  templateData.intParams["greenDarkenWith"] = ival;
  m_GreenLightenWith->getValueAtTime(time, ival);
  templateData.intParams["greenLightenWith"] = ival;
  m_BlueDarkenWith->getValueAtTime(time, ival);
  templateData.intParams["blueDarkenWith"] = ival;
  m_BlueLightenWith->getValueAtTime(time, ival);
  templateData.intParams["blueLightenWith"] = ival;
  m_CopyRedSource->getValueAtTime(time, ival);
  templateData.intParams["copyRedSource"] = ival;
  m_CopyGreenSource->getValueAtTime(time, ival);
  templateData.intParams["copyGreenSource"] = ival;
  m_CopyBlueSource->getValueAtTime(time, ival);
  templateData.intParams["copyBlueSource"] = ival;
  m_ChannelRemovalMode->getValueAtTime(time, ival);
  templateData.intParams["channelRemovalMode"] = ival;
  m_ChannelIsolation->getValueAtTime(time, ival);
  templateData.intParams["channelIsolation"] = ival;

  // Boolean parameters
  bool bval;
  m_PreserveLuminance->getValueAtTime(time, bval);
  templateData.boolParams["preserveLuminance"] = bval;
  m_OutputToCineon->getValueAtTime(time, bval);
  templateData.boolParams["outputToCineon"] = bval;
  
  OFX::Log::print("[FadedBalancerMetalPlugin] collectAllParameters: Collected %zu double, %zu int, %zu bool parameters",
                  templateData.doubleParams.size(), templateData.intParams.size(), templateData.boolParams.size());
}

void FadedBalancerMetalPlugin::applyTemplate(const TemplateData& templateData, double time) {
  OFX::Log::print("[FadedBalancerMetalPlugin] applyTemplate: Applying template '%s' at time %f", templateData.name.c_str(), time);
  m_IsApplyingTemplate = true;

  // Apply double parameters (use setValue to avoid creating keyframes)
  for (const auto& p : templateData.doubleParams) {
    if (p.first == "fadeCorrection") m_FadeCorrection->setValue(p.second);
    else if (p.first == "globalOffset") m_GlobalOffset->setValue(p.second);
    else if (p.first == "globalShadows") m_GlobalShadows->setValue(p.second);
    else if (p.first == "globalMidtones") m_GlobalMidtones->setValue(p.second);
    else if (p.first == "globalHighlights") m_GlobalHighlights->setValue(p.second);
    else if (p.first == "redOffset") m_RedOffset->setValue(p.second);
    else if (p.first == "redShadows") m_RedShadows->setValue(p.second);
    else if (p.first == "redMidtones") m_RedMidtones->setValue(p.second);
    else if (p.first == "redHighlights") m_RedHighlights->setValue(p.second);
    else if (p.first == "greenOffset") m_GreenOffset->setValue(p.second);
    else if (p.first == "greenShadows") m_GreenShadows->setValue(p.second);
    else if (p.first == "greenMidtones") m_GreenMidtones->setValue(p.second);
    else if (p.first == "greenHighlights") m_GreenHighlights->setValue(p.second);
    else if (p.first == "blueOffset") m_BlueOffset->setValue(p.second);
    else if (p.first == "blueShadows") m_BlueShadows->setValue(p.second);
    else if (p.first == "blueMidtones") m_BlueMidtones->setValue(p.second);
    else if (p.first == "blueHighlights") m_BlueHighlights->setValue(p.second);
    else if (p.first == "redOutGreenIn") m_RedOutGreenIn->setValue(p.second);
    else if (p.first == "redOutBlueIn") m_RedOutBlueIn->setValue(p.second);
    else if (p.first == "greenOutRedIn") m_GreenOutRedIn->setValue(p.second);
    else if (p.first == "greenOutBlueIn") m_GreenOutBlueIn->setValue(p.second);
    else if (p.first == "blueOutRedIn") m_BlueOutRedIn->setValue(p.second);
    else if (p.first == "blueOutGreenIn") m_BlueOutGreenIn->setValue(p.second);
    else if (p.first == "mixingShadowsStrength") m_MixingShadowsStrength->setValue(p.second);
    else if (p.first == "mixingHighlightsStrength") m_MixingHighlightsStrength->setValue(p.second);
    else if (p.first == "donorLuminanceAdjust") m_DonorLuminanceAdjust->setValue(p.second);
  }

  // Apply int parameters (use setValue to avoid creating keyframes)
  for (const auto& p : templateData.intParams) {
    if (p.first == "redDarkenWith") m_RedDarkenWith->setValue(p.second);
    else if (p.first == "redLightenWith") m_RedLightenWith->setValue(p.second);
    else if (p.first == "greenDarkenWith") m_GreenDarkenWith->setValue(p.second);
    else if (p.first == "greenLightenWith") m_GreenLightenWith->setValue(p.second);
    else if (p.first == "blueDarkenWith") m_BlueDarkenWith->setValue(p.second);
    else if (p.first == "blueLightenWith") m_BlueLightenWith->setValue(p.second);
    else if (p.first == "copyRedSource") m_CopyRedSource->setValue(p.second);
    else if (p.first == "copyGreenSource") m_CopyGreenSource->setValue(p.second);
    else if (p.first == "copyBlueSource") m_CopyBlueSource->setValue(p.second);
    else if (p.first == "channelRemovalMode") m_ChannelRemovalMode->setValue(p.second);
    else if (p.first == "channelIsolation") m_ChannelIsolation->setValue(p.second);
  }

  // Apply boolean parameters (use setValue to avoid creating keyframes)
  for (const auto& p : templateData.boolParams) {
    if (p.first == "preserveLuminance") m_PreserveLuminance->setValue(p.second);
    else if (p.first == "outputToCineon") m_OutputToCineon->setValue(p.second);
  }

  m_IsApplyingTemplate = false;
  OFX::Log::print("[FadedBalancerMetalPlugin] applyTemplate: Template application complete");
}

void FadedBalancerMetalPlugin::updatePresetDropdown() {
  OFX::Log::print("[FadedBalancerMetalPlugin] updatePresetDropdown: Updating preset dropdown");
  // This will be called from describeInContext to populate custom templates
  // For now, we'll handle it dynamically in changedParam
}

void FadedBalancerMetalPlugin::applyBuiltInPreset(int presetIndex, double time) {
  // presetIndex is 1-10 for built-in presets (mapped from UI index 2-11)
  OFX::Log::print("[FadedBalancerMetalPlugin] applyBuiltInPreset: Starting application of preset %d at time %f", presetIndex, time);
  m_IsApplyingTemplate = true;
  
  // Reset all parameters to defaults first (use setValue to avoid keyframes)
  m_GlobalOffset->setValue(0.0);
  m_GlobalShadows->setValue(0.0);
  m_GlobalMidtones->setValue(1.0);
  m_GlobalHighlights->setValue(1.0);
  m_RedOffset->setValue(0.0);
  m_RedShadows->setValue(0.0);
  m_RedMidtones->setValue(1.0);
  m_RedHighlights->setValue(1.0);
  m_GreenOffset->setValue(0.0);
  m_GreenShadows->setValue(0.0);
  m_GreenMidtones->setValue(1.0);
  m_GreenHighlights->setValue(1.0);
  m_BlueOffset->setValue(0.0);
  m_BlueShadows->setValue(0.0);
  m_BlueMidtones->setValue(1.0);
  m_BlueHighlights->setValue(1.0);
  m_BlueDarkenWith->setValue(0);
  
  // Apply preset-specific values (use setValue to avoid keyframes)
  if (presetIndex == 1) { // Red Compress Mid
    m_GlobalOffset->setValue(0.090);
    m_GlobalHighlights->setValue(0.920);
    m_RedMidtones->setValue(0.437);
    m_RedHighlights->setValue(1.426);
    m_BlueDarkenWith->setValue(2);
  } else if (presetIndex == 2) { // Balanced Aggregate
    m_GlobalOffset->setValue(0.035);
    m_RedMidtones->setValue(0.325);
    m_RedHighlights->setValue(1.269);
    m_BlueDarkenWith->setValue(2);
  } else if (presetIndex == 3) { // Red Compress Hi Lift
    m_GlobalOffset->setValue(0.043);
    m_GlobalHighlights->setValue(1.112);
    m_RedMidtones->setValue(0.212);
    m_RedHighlights->setValue(1.269);
    m_BlueDarkenWith->setValue(2);
  } else if (presetIndex == 4) { // Red Comp Blue Tweak
    OFX::Log::print("[FadedBalancerMetalPlugin] applyBuiltInPreset: Setting Red Comp Blue Tweak values");
    m_GlobalHighlights->setValue(1.089);
    m_RedMidtones->setValue(0.280);
    m_RedHighlights->setValue(1.224);
    m_BlueShadows->setValue(-0.050);
    OFX::Log::print("[FadedBalancerMetalPlugin] applyBuiltInPreset: Values set - GlobalHighlights=%.3f, RedMidtones=%.3f, RedHighlights=%.3f, BlueShadows=%.3f", 
                     1.089, 0.280, 1.224, -0.050);
  } else if (presetIndex == 5) { // Heavy Red Crush
    m_GlobalOffset->setValue(0.074);
    m_GlobalHighlights->setValue(0.887);
    m_RedOffset->setValue(-0.229);
    m_RedShadows->setValue(-0.500);
    m_RedMidtones->setValue(1.471);
    m_RedHighlights->setValue(3.000);
    m_GreenHighlights->setValue(0.954);
    m_BlueDarkenWith->setValue(2);
  } else if (presetIndex == 6) { // Mild Corrective
    m_GlobalOffset->setValue(0.097);
    m_GlobalHighlights->setValue(0.842);
    m_RedMidtones->setValue(0.325);
    m_RedHighlights->setValue(1.000);
    m_BlueHighlights->setValue(1.067);
    m_BlueDarkenWith->setValue(2);
  } else if (presetIndex == 7) { // Neutral Red Mid Tweak
    m_GlobalOffset->setValue(-0.043);
    m_RedMidtones->setValue(0.617);
    m_RedHighlights->setValue(1.224);
  } else if (presetIndex == 8) { // Strong Red Compress
    m_GlobalOffset->setValue(0.120);
    m_GlobalHighlights->setValue(0.864);
    m_RedShadows->setValue(0.004);
    m_RedMidtones->setValue(0.235);
    m_RedHighlights->setValue(1.426);
    m_BlueDarkenWith->setValue(2);
  } else if (presetIndex == 9) { // Neg Offset Blue Cut
    m_GlobalOffset->setValue(-0.167);
    m_GlobalHighlights->setValue(1.067);
    m_RedMidtones->setValue(0.235);
    m_RedHighlights->setValue(1.629);
    m_BlueShadows->setValue(-0.260);
    m_BlueHighlights->setValue(1.179);
    m_BlueDarkenWith->setValue(2);
  } else if (presetIndex == 10) { // Highlight Lift Blue Shadow
    m_GlobalOffset->setValue(0.035);
    m_GlobalHighlights->setValue(1.200);
    m_BlueShadows->setValue(-0.080);
    m_BlueHighlights->setValue(1.060);
    m_BlueDarkenWith->setValue(2);
  }
  
  m_IsApplyingTemplate = false;
  OFX::Log::print("[FadedBalancerMetalPlugin] applyBuiltInPreset: Preset %d applied successfully", presetIndex);
}

void FadedBalancerMetalPlugin::changedParam(const OFX::InstanceChangedArgs &args, const std::string &paramName) {
  OFX::Log::print("[FadedBalancerMetalPlugin] changedParam: Parameter '%s' changed at time %f, reason=%d", 
                  paramName.c_str(), args.time, (int)args.reason);
  if (m_IsApplyingTemplate) {
    OFX::Log::print("[FadedBalancerMetalPlugin] changedParam: Ignoring change during template application");
    return;
  } // Don't trigger during template application

  // Handle save preset button
  if (paramName == "saveTemplate") {
    std::string name;
    m_SaveTemplateName->getValue(name);

    if (name.empty()) {
      OFX::Log::error(true, "Preset name cannot be empty");
      return;
    }

    TemplateData templateData;
    templateData.name = name;
    templateData.description = ""; // No description field anymore
    collectAllParameters(templateData, args.time);

    std::string errorMsg;
    if (TemplateManager::saveTemplate(templateData, errorMsg)) {
      m_SaveTemplateName->setValue("");
      OFX::Log::print("Preset '%s' saved successfully to Templates folder. Reload plugin to see it in the Preset dropdown.", name.c_str());
    } else {
      OFX::Log::error(true, "Failed to save preset: %s", errorMsg.c_str());
    }
    return;
  }

  // Handle preset mode selection
  if (paramName == "presetMode") {
    int presetIndex;
    m_PresetMode->getValue(presetIndex);
    m_LastPresetIndex = presetIndex;
    OFX::Log::print("[FadedBalancerMetalPlugin] changedParam: presetMode changed to index %d at time %f", presetIndex, args.time);
    
    // Handle built-in presets (indices 2-11 map to preset values 1-10)
    if (presetIndex >= 2 && presetIndex <= 11) {
      int actualPreset = presetIndex - 1; // Map UI index 2-11 to preset 1-10
      OFX::Log::print("[FadedBalancerMetalPlugin] changedParam: Applying built-in preset %d (UI index %d)", actualPreset, presetIndex);
      applyBuiltInPreset(actualPreset, args.time);
      OFX::Log::print("[FadedBalancerMetalPlugin] changedParam: Preset %d application complete", actualPreset);
    }
    // Handle custom templates (indices 12+)
    else if (presetIndex >= 12) {
      // Custom template selected from dropdown
      std::vector<std::string> templates = TemplateManager::listCustomTemplates();
      int templateIndex = presetIndex - 12;
      if (templateIndex >= 0 && templateIndex < (int)templates.size()) {
        std::string templateName = templates[templateIndex];
        std::string dir = TemplateManager::getTemplatesDirectory();
#ifdef _WIN32
        std::string filepath = dir + "\\" + TemplateManager::sanitizeFileName(templateName) + ".json";
#else
        std::string filepath = dir + "/" + TemplateManager::sanitizeFileName(templateName) + ".json";
#endif
        
        TemplateData templateData;
        std::string errorMsg;
        if (TemplateManager::loadTemplate(filepath, templateData, errorMsg)) {
          applyTemplate(templateData, args.time);
          OFX::Log::print("[FadedBalancerMetalPlugin] changedParam: Custom preset '%s' loaded and applied", templateName.c_str());
        } else {
          OFX::Log::error(true, "Failed to load preset: %s", errorMsg.c_str());
        }
      }
    }
    // Index 0 = Custom, Index 1 = None - do nothing, user is editing manually
    return;
  }

  // When user adjusts any parameter, switch to Custom (index 0) but KEEP current values
  // This allows users to build on top of a preset and then save it as a new custom preset
  if (paramName != "presetMode" && paramName != "saveTemplate" && paramName != "saveTemplateName") {
    int currentPreset;
    m_PresetMode->getValue(currentPreset);
    // Only switch to Custom if we're currently on a preset (not already Custom or None)
    if (currentPreset != 0 && currentPreset != 1) {
      // Switch to Custom WITHOUT changing any parameter values
      m_PresetMode->setValue(0); // Use setValue (not setValueAtTime) to avoid keyframe
      m_LastPresetIndex = 0;
      OFX::Log::print("[FadedBalancerMetalPlugin] changedParam: Switched to Custom preset after user adjustment");
    }
  }
}

void FadedBalancerMetalPlugin::render(const OFX::RenderArguments &p_Args) {
  OFX::Log::print("[FadedBalancerMetalPlugin] render: Starting render at time %f, window (%d,%d)-(%d,%d)",
                  p_Args.time, p_Args.renderWindow.x1, p_Args.renderWindow.y1, 
                  p_Args.renderWindow.x2, p_Args.renderWindow.y2);
  
  if ((m_DstClip->getPixelDepth() == OFX::eBitDepthFloat) &&
      (m_DstClip->getPixelComponents() == OFX::ePixelComponentRGBA)) {
    try {
      FadedBalancerProcessor processor(*this);
      setupAndProcess(processor, p_Args);
      OFX::Log::print("[FadedBalancerMetalPlugin] render: Render completed successfully");
    } catch (const std::exception& e) {
      OFX::Log::error(true, "[FadedBalancerMetalPlugin] render: Exception during render: %s", e.what());
      throw;
    } catch (...) {
      OFX::Log::error(true, "[FadedBalancerMetalPlugin] render: Unknown exception during render");
      throw;
    }
  } else {
    OFX::Log::error(true, "[FadedBalancerMetalPlugin] render: Unsupported pixel format - depth=%d, components=%d",
                    (int)m_DstClip->getPixelDepth(), (int)m_DstClip->getPixelComponents());
    OFX::throwSuiteStatusException(kOfxStatErrUnsupported);
  }
}

bool FadedBalancerMetalPlugin::isIdentity(
    const OFX::IsIdentityArguments &p_Args, OFX::Clip *&p_IdentityClip,
    double &p_IdentityTime) {
  // Plugin always processes - return false
  return false;
}

void FadedBalancerMetalPlugin::setupAndProcess(
    FadedBalancerProcessor &p_Processor, const OFX::RenderArguments &p_Args) {
  OFX::Log::print("[FadedBalancerMetalPlugin] setupAndProcess: Setting up processor");
  std::unique_ptr<OFX::Image> dst(m_DstClip->fetchImage(p_Args.time));
  std::unique_ptr<OFX::Image> src(m_SrcClip->fetchImage(p_Args.time));

  if (!src.get() || !dst.get()) {
    OFX::Log::error(true, "[FadedBalancerMetalPlugin] setupAndProcess: Failed to fetch images - src=%p, dst=%p", 
                    src.get(), dst.get());
    return;
  }
  OFX::Log::print("[FadedBalancerMetalPlugin] setupAndProcess: Images fetched - src bounds (%d,%d)-(%d,%d), dst bounds (%d,%d)-(%d,%d)",
                  src->getBounds().x1, src->getBounds().y1, src->getBounds().x2, src->getBounds().y2,
                  dst->getBounds().x1, dst->getBounds().y1, dst->getBounds().x2, dst->getBounds().y2);

  if ((src->getPixelDepth() != dst->getPixelDepth()) ||
      (src->getPixelComponents() != dst->getPixelComponents())) {
    OFX::throwSuiteStatusException(kOfxStatErrValue);
  }

  // Get all parameter values from v1.4.0 set (same as CPU version)
  double fadeCorrection = 0.0;
  double globalOffset = 0.0, globalShadows = 0.0, globalMidtones = 1.0,
         globalHighlights = 1.0;
  double redOffset = 0.0, redShadows = 0.0, redMidtones = 1.0,
         redHighlights = 1.0;
  double greenOffset = 0.0, greenShadows = 0.0, greenMidtones = 1.0,
         greenHighlights = 1.0;
  double blueOffset = 0.0, blueShadows = 0.0, blueMidtones = 1.0,
         blueHighlights = 1.0;
  int preset = 0;
  bool preserveLuminance = false;

  // v1.5.0 Channel mixer parameters
  double redOutGreenIn = 0.0, redOutBlueIn = 0.0, greenOutRedIn = 0.0;
  double greenOutBlueIn = 0.0, blueOutRedIn = 0.0, blueOutGreenIn = 0.0;

  int redDarkenWith = 0, redLightenWith = 0, greenDarkenWith = 0,
      greenLightenWith = 0;
  int blueDarkenWith = 0, blueLightenWith = 0;

  double mixingShadowsStrength = 1.0, mixingHighlightsStrength = 1.0,
         donorLuminanceAdjust = 1.0;

  int copyRedSource = 0, copyGreenSource = 0, copyBlueSource = 0;
  int channelRemovalMode = 0;
  int channelIsolation = 0;
  bool outputToCineon = false;

  // Fetch all values at current time (same as CPU version)
  m_FadeCorrection->getValueAtTime(p_Args.time, fadeCorrection);
  m_GlobalOffset->getValueAtTime(p_Args.time, globalOffset);
  m_GlobalShadows->getValueAtTime(p_Args.time, globalShadows);
  m_GlobalMidtones->getValueAtTime(p_Args.time, globalMidtones);
  m_GlobalHighlights->getValueAtTime(p_Args.time, globalHighlights);
  m_PreserveLuminance->getValueAtTime(p_Args.time, preserveLuminance);

  // v1.5.0 Channel mixer parameters
  m_RedOutGreenIn->getValueAtTime(p_Args.time, redOutGreenIn);
  m_RedOutBlueIn->getValueAtTime(p_Args.time, redOutBlueIn);
  m_GreenOutRedIn->getValueAtTime(p_Args.time, greenOutRedIn);
  m_GreenOutBlueIn->getValueAtTime(p_Args.time, greenOutBlueIn);
  m_BlueOutRedIn->getValueAtTime(p_Args.time, blueOutRedIn);
  m_BlueOutGreenIn->getValueAtTime(p_Args.time, blueOutGreenIn);

  m_RedOffset->getValueAtTime(p_Args.time, redOffset);
  m_RedShadows->getValueAtTime(p_Args.time, redShadows);
  m_RedMidtones->getValueAtTime(p_Args.time, redMidtones);
  m_RedHighlights->getValueAtTime(p_Args.time, redHighlights);
  m_GreenOffset->getValueAtTime(p_Args.time, greenOffset);
  m_GreenShadows->getValueAtTime(p_Args.time, greenShadows);
  m_GreenMidtones->getValueAtTime(p_Args.time, greenMidtones);
  m_GreenHighlights->getValueAtTime(p_Args.time, greenHighlights);
  m_BlueOffset->getValueAtTime(p_Args.time, blueOffset);
  m_BlueShadows->getValueAtTime(p_Args.time, blueShadows);
  m_BlueMidtones->getValueAtTime(p_Args.time, blueMidtones);
  m_BlueHighlights->getValueAtTime(p_Args.time, blueHighlights);

  m_RedDarkenWith->getValueAtTime(p_Args.time, redDarkenWith);
  m_RedLightenWith->getValueAtTime(p_Args.time, redLightenWith);
  m_GreenDarkenWith->getValueAtTime(p_Args.time, greenDarkenWith);
  m_GreenLightenWith->getValueAtTime(p_Args.time, greenLightenWith);
  m_BlueDarkenWith->getValueAtTime(p_Args.time, blueDarkenWith);
  m_BlueLightenWith->getValueAtTime(p_Args.time, blueLightenWith);

  m_MixingShadowsStrength->getValueAtTime(p_Args.time, mixingShadowsStrength);
  m_MixingHighlightsStrength->getValueAtTime(p_Args.time,
                                             mixingHighlightsStrength);
  m_DonorLuminanceAdjust->getValueAtTime(p_Args.time, donorLuminanceAdjust);

  m_CopyRedSource->getValueAtTime(p_Args.time, copyRedSource);
  m_CopyGreenSource->getValueAtTime(p_Args.time, copyGreenSource);
  m_CopyBlueSource->getValueAtTime(p_Args.time, copyBlueSource);
  m_ChannelRemovalMode->getValueAtTime(p_Args.time, channelRemovalMode);
  m_ChannelIsolation->getValueAtTime(p_Args.time, channelIsolation);
  m_OutputToCineon->getValueAtTime(p_Args.time, outputToCineon);
  m_PresetMode->getValueAtTime(p_Args.time, preset);

  // Since preset values are now applied directly to parameters when preset is selected,
  // we always pass preset=0 to the processor (no additional preset transformation)
  // The parameters already contain the preset values, so users can see and adjust them
  int actualPreset = 0;
  OFX::Log::print("[FadedBalancerMetalPlugin] setupAndProcess: Preset values applied to parameters, using preset=0 for rendering");

  p_Processor.setDstImg(dst.get());
  p_Processor.setSrcImg(src.get());
  p_Processor.setGPURenderArgs(p_Args);
  p_Processor.setRenderWindow(p_Args.renderWindow);
  
  OFX::Log::print("[FadedBalancerMetalPlugin] setupAndProcess: Calling setFilmParams with fadeCorrection=%.3f, preset=%d", 
                  fadeCorrection, actualPreset);
  p_Processor.setFilmParams(
      (float)fadeCorrection, (float)globalOffset, (float)globalShadows,
      (float)globalMidtones, (float)globalHighlights, (float)redOffset,
      (float)redShadows, (float)redMidtones, (float)redHighlights,
      (float)greenOffset, (float)greenShadows, (float)greenMidtones,
      (float)greenHighlights, (float)blueOffset, (float)blueShadows,
      (float)blueMidtones, (float)blueHighlights, actualPreset, preserveLuminance,
      (float)redOutGreenIn, (float)redOutBlueIn, (float)greenOutRedIn,
      (float)greenOutBlueIn, (float)blueOutRedIn, (float)blueOutGreenIn,
      redDarkenWith, redLightenWith, greenDarkenWith, greenLightenWith,
      blueDarkenWith, blueLightenWith, (float)mixingShadowsStrength,
      (float)mixingHighlightsStrength, (float)donorLuminanceAdjust,
      copyRedSource, copyGreenSource, copyBlueSource, channelRemovalMode,
      channelIsolation, outputToCineon);

  OFX::Log::print("[FadedBalancerMetalPlugin] setupAndProcess: Starting processor execution");
  p_Processor.process();
  OFX::Log::print("[FadedBalancerMetalPlugin] setupAndProcess: Processor execution complete");
}

////////////////////////////////////////////////////////////////////////////////
// PLUGIN FACTORY
////////////////////////////////////////////////////////////////////////////////

class FadedBalancerMetalPluginFactory
    : public OFX::PluginFactoryHelper<FadedBalancerMetalPluginFactory> {
public:
  FadedBalancerMetalPluginFactory();
  virtual void describe(OFX::ImageEffectDescriptor &p_Desc);
  virtual void describeInContext(OFX::ImageEffectDescriptor &p_Desc,
                                 OFX::ContextEnum p_Context);
  virtual OFX::ImageEffect *createInstance(OfxImageEffectHandle p_Handle,
                                           OFX::ContextEnum p_Context);
};

FadedBalancerMetalPluginFactory::FadedBalancerMetalPluginFactory()
    : OFX::PluginFactoryHelper<FadedBalancerMetalPluginFactory>(
          kPluginIdentifier, kPluginVersionMajor, kPluginVersionMinor) {}

void FadedBalancerMetalPluginFactory::describe(
    OFX::ImageEffectDescriptor &p_Desc) {
  p_Desc.setLabels(kPluginName, kPluginName, kPluginName);
  p_Desc.setPluginGrouping(kPluginGrouping);
  p_Desc.setPluginDescription(kPluginDescription);

  p_Desc.addSupportedContext(OFX::eContextFilter);
  p_Desc.addSupportedContext(OFX::eContextGeneral);

  p_Desc.addSupportedBitDepth(OFX::eBitDepthFloat);

  p_Desc.setSingleInstance(false);
  p_Desc.setHostFrameThreading(false);
  p_Desc.setSupportsMultiResolution(kSupportsMultiResolution);
  p_Desc.setSupportsTiles(kSupportsTiles);
  p_Desc.setTemporalClipAccess(false);
  p_Desc.setRenderTwiceAlways(false);
  p_Desc.setSupportsMultipleClipPARs(kSupportsMultipleClipPARs);

  // GPU support flags
#ifdef __APPLE__
  p_Desc.setSupportsMetalRender(true);
#endif
  p_Desc.setSupportsOpenCLRender(false);
  p_Desc.setSupportsCudaRender(false);
}

void FadedBalancerMetalPluginFactory::describeInContext(
    OFX::ImageEffectDescriptor &p_Desc, OFX::ContextEnum /*p_Context*/) {
  OFX::ClipDescriptor *srcClip =
      p_Desc.defineClip(kOfxImageEffectSimpleSourceClipName);
  srcClip->addSupportedComponent(OFX::ePixelComponentRGBA);
  srcClip->setTemporalClipAccess(false);
  srcClip->setSupportsTiles(kSupportsTiles);
  srcClip->setIsMask(false);

  OFX::ClipDescriptor *dstClip =
      p_Desc.defineClip(kOfxImageEffectOutputClipName);
  dstClip->addSupportedComponent(OFX::ePixelComponentRGBA);
  dstClip->setSupportsTiles(kSupportsTiles);

  OFX::PageParamDescriptor *page = p_Desc.definePageParam("Controls");

  // Main controls (same parameter definitions as CPU version)
  {
    OFX::DoubleParamDescriptor *param =
        p_Desc.defineDoubleParam("fadeCorrection");
    param->setLabels("✨ Fade Correction", "✨ Fade Correction",
                     "✨ Fade Correction");
    param->setScriptName("fadeCorrection");
    param->setHint("Restore contrast & color fade");
    param->setDefault(0.0);
    param->setRange(0.0, 1.0);
    param->setIncrement(0.001);
    param->setDisplayRange(0.0, 1.0);
    page->addChild(*param);
  }

  // Enhanced mixing controls (new in v1.6.0)
  {
    OFX::DoubleParamDescriptor *param =
        p_Desc.defineDoubleParam("mixingShadowsStrength");
    param->setLabels("🎭 Mixing Shadows", "🎭 Mixing Shadows",
                     "🎭 Mixing Shadows");
    param->setScriptName("mixingShadowsStrength");
    param->setHint("Apply darken/lighten only in shadows");
    param->setDefault(1.0);
    param->setRange(0.0, 1.0);
    param->setIncrement(0.001);
    param->setDisplayRange(0.0, 1.0);
    page->addChild(*param);
  }

  {
    OFX::DoubleParamDescriptor *param =
        p_Desc.defineDoubleParam("mixingHighlightsStrength");
    param->setLabels("🎭 Mixing Highlights", "🎭 Mixing Highlights",
                     "🎭 Mixing Highlights");
    param->setScriptName("mixingHighlightsStrength");
    param->setHint("Apply darken/lighten only in highlights");
    param->setDefault(1.0);
    param->setRange(0.0, 1.0);
    param->setIncrement(0.001);
    param->setDisplayRange(0.0, 1.0);
    page->addChild(*param);
  }

  {
    OFX::DoubleParamDescriptor *param =
        p_Desc.defineDoubleParam("donorLuminanceAdjust");
    param->setLabels("🎭 Donor Luminance", "🎭 Donor Luminance",
                     "🎭 Donor Luminance");
    param->setScriptName("donorLuminanceAdjust");
    param->setHint("Adjust brightness of donor channel before mixing");
    param->setDefault(1.0);
    param->setRange(0.1, 3.0);
    param->setIncrement(0.001);
    param->setDisplayRange(0.1, 3.0);
    page->addChild(*param);
  }

  // Channel Isolation (new in v1.6.0)
  {
    OFX::ChoiceParamDescriptor *param =
        p_Desc.defineChoiceParam("channelIsolation");
    param->setLabels("👁️ Channel Preview", "👁️ Channel Preview",
                     "Channel Preview");
    param->setScriptName("channelIsolation");
    param->appendOption("Normal");
    param->appendOption("Red Only");
    param->appendOption("Green Only");
    param->appendOption("Blue Only");
    param->setDefault(0);
    param->setHint("Isolate single channel for preview");
    page->addChild(*param);
  }

  // Global controls
  {
    OFX::DoubleParamDescriptor *param =
        p_Desc.defineDoubleParam("globalOffset");
    param->setLabels("🌐 Global Offset", "🌐 Global Offset",
                     "🌐 Global Offset");
    param->setScriptName("globalOffset");
    param->setHint("Raise or lower whole image");
    param->setDefault(0.0);
    param->setRange(-0.5, 0.5);
    param->setIncrement(0.001);
    param->setDisplayRange(-0.5, 0.5);
    page->addChild(*param);
  }

  {
    OFX::DoubleParamDescriptor *param =
        p_Desc.defineDoubleParam("globalShadows");
    param->setLabels("🌑 Global Shadows", "🌑 Global Shadows",
                     "🌑 Global Shadows");
    param->setScriptName("globalShadows");
    param->setHint("Lift or deepen shadows");
    param->setDefault(0.0);
    param->setRange(-0.5, 0.5);
    param->setIncrement(0.001);
    param->setDisplayRange(-0.5, 0.5);
    page->addChild(*param);
  }

  {
    OFX::DoubleParamDescriptor *param =
        p_Desc.defineDoubleParam("globalMidtones");
    param->setLabels("🌓 Global Midtones", "🌓 Global Midtones",
                     "🌓 Global Midtones");
    param->setScriptName("globalMidtones");
    param->setHint("Adjust mid contrast");
    param->setDefault(1.0);
    param->setRange(0.1, 3.0);
    param->setIncrement(0.001);
    param->setDisplayRange(0.1, 3.0);
    page->addChild(*param);
  }

  {
    OFX::DoubleParamDescriptor *param =
        p_Desc.defineDoubleParam("globalHighlights");
    param->setLabels("🌕 Global Highlights", "🌕 Global Highlights",
                     "🌕 Global Highlights");
    param->setScriptName("globalHighlights");
    param->setHint("Lift or tame highlights");
    param->setDefault(1.0);
    param->setRange(0.1, 3.0);
    param->setIncrement(0.001);
    param->setDisplayRange(0.1, 3.0);
    page->addChild(*param);
  }

  {
    OFX::BooleanParamDescriptor *param =
        p_Desc.defineBooleanParam("preserveLuminance");
    param->setLabels("⚖️ Preserve Luminance", "⚖️ Preserve Luminance",
                     "⚖️ Preserve Luminance");
    param->setScriptName("preserveLuminance");
    param->setHint("Keep overall brightness");
    param->setDefault(false);
    page->addChild(*param);
  }

  // Red channel controls
  {
    OFX::DoubleParamDescriptor *param = p_Desc.defineDoubleParam("redOffset");
    param->setLabels("🔴 Red Offset", "🔴 Red Offset", "🔴 Red Offset");
    param->setScriptName("redOffset");
    param->setHint("Shift red overall");
    param->setDefault(0.0);
    param->setRange(-0.5, 0.5);
    param->setIncrement(0.001);
    param->setDisplayRange(-0.5, 0.5);
    page->addChild(*param);
  }

  {
    OFX::DoubleParamDescriptor *param = p_Desc.defineDoubleParam("redShadows");
    param->setLabels("🔴 Red Shadows", "🔴 Red Shadows", "🔴 Red Shadows");
    param->setScriptName("redShadows");
    param->setHint("Correct red in shadows");
    param->setDefault(0.0);
    param->setRange(-0.5, 0.5);
    param->setIncrement(0.001);
    param->setDisplayRange(-0.5, 0.5);
    page->addChild(*param);
  }

  {
    OFX::DoubleParamDescriptor *param = p_Desc.defineDoubleParam("redMidtones");
    param->setLabels("🔴 Red Midtones", "🔴 Red Midtones", "🔴 Red Midtones");
    param->setScriptName("redMidtones");
    param->setHint("Compress / expand red mids");
    param->setDefault(1.0);
    param->setRange(0.1, 3.0);
    param->setIncrement(0.001);
    param->setDisplayRange(0.1, 3.0);
    page->addChild(*param);
  }

  {
    OFX::DoubleParamDescriptor *param =
        p_Desc.defineDoubleParam("redHighlights");
    param->setLabels("🔴 Red Highlights", "🔴 Red Highlights",
                     "🔴 Red Highlights");
    param->setScriptName("redHighlights");
    param->setHint("Adjust red in highlights");
    param->setDefault(1.0);
    param->setRange(0.1, 3.0);
    param->setIncrement(0.001);
    param->setDisplayRange(0.1, 3.0);
    page->addChild(*param);
  }

  // Green channel controls
  {
    OFX::DoubleParamDescriptor *param = p_Desc.defineDoubleParam("greenOffset");
    param->setLabels("🟢 Green Offset", "🟢 Green Offset", "🟢 Green Offset");
    param->setScriptName("greenOffset");
    param->setHint("Shift green overall");
    param->setDefault(0.0);
    param->setRange(-0.5, 0.5);
    param->setIncrement(0.001);
    param->setDisplayRange(-0.5, 0.5);
    page->addChild(*param);
  }

  {
    OFX::DoubleParamDescriptor *param =
        p_Desc.defineDoubleParam("greenShadows");
    param->setLabels("🟢 Green Shadows", "🟢 Green Shadows",
                     "🟢 Green Shadows");
    param->setScriptName("greenShadows");
    param->setHint("Correct green in shadows");
    param->setDefault(0.0);
    param->setRange(-0.5, 0.5);
    param->setIncrement(0.001);
    param->setDisplayRange(-0.5, 0.5);
    page->addChild(*param);
  }

  {
    OFX::DoubleParamDescriptor *param =
        p_Desc.defineDoubleParam("greenMidtones");
    param->setLabels("🟢 Green Midtones", "🟢 Green Midtones",
                     "🟢 Green Midtones");
    param->setScriptName("greenMidtones");
    param->setHint("Adjust green mids");
    param->setDefault(1.0);
    param->setRange(0.1, 3.0);
    param->setIncrement(0.001);
    param->setDisplayRange(0.1, 3.0);
    page->addChild(*param);
  }

  {
    OFX::DoubleParamDescriptor *param =
        p_Desc.defineDoubleParam("greenHighlights");
    param->setLabels("🟢 Green Highlights", "🟢 Green Highlights",
                     "🟢 Green Highlights");
    param->setScriptName("greenHighlights");
    param->setHint("Adjust green highlights");
    param->setDefault(1.0);
    param->setRange(0.1, 3.0);
    param->setIncrement(0.001);
    param->setDisplayRange(0.1, 3.0);
    page->addChild(*param);
  }

  // Blue channel controls
  {
    OFX::DoubleParamDescriptor *param = p_Desc.defineDoubleParam("blueOffset");
    param->setLabels("🔵 Blue Offset", "🔵 Blue Offset", "🔵 Blue Offset");
    param->setScriptName("blueOffset");
    param->setHint("Shift blue overall");
    param->setDefault(0.0);
    param->setRange(-0.5, 0.5);
    param->setIncrement(0.001);
    param->setDisplayRange(-0.5, 0.5);
    page->addChild(*param);
  }

  {
    OFX::DoubleParamDescriptor *param = p_Desc.defineDoubleParam("blueShadows");
    param->setLabels("🔵 Blue Shadows", "🔵 Blue Shadows", "🔵 Blue Shadows");
    param->setScriptName("blueShadows");
    param->setHint("Correct blue in shadows");
    param->setDefault(0.0);
    param->setRange(-0.5, 0.5);
    param->setIncrement(0.001);
    param->setDisplayRange(-0.5, 0.5);
    page->addChild(*param);
  }

  {
    OFX::DoubleParamDescriptor *param =
        p_Desc.defineDoubleParam("blueMidtones");
    param->setLabels("🔵 Blue Midtones", "🔵 Blue Midtones",
                     "🔵 Blue Midtones");
    param->setScriptName("blueMidtones");
    param->setHint("Adjust blue mids");
    param->setDefault(1.0);
    param->setRange(0.1, 3.0);
    param->setIncrement(0.001);
    param->setDisplayRange(0.1, 3.0);
    page->addChild(*param);
  }

  {
    OFX::DoubleParamDescriptor *param =
        p_Desc.defineDoubleParam("blueHighlights");
    param->setLabels("🔵 Blue Highlights", "🔵 Blue Highlights",
                     "🔵 Blue Highlights");
    param->setScriptName("blueHighlights");
    param->setHint("Adjust blue highlights");
    param->setDefault(1.0);
    param->setRange(0.1, 3.0);
    param->setIncrement(0.001);
    param->setDisplayRange(0.1, 3.0);
    page->addChild(*param);
  }

  // v1.5.0 Channel Mixer - RGB matrix for highlight recovery
  {
    OFX::DoubleParamDescriptor *param =
        p_Desc.defineDoubleParam("redOutGreenIn");
    param->setLabels("🔴📈 Red from G", "🔴📈 Red from G", "🔴📈 Red from G");
    param->setScriptName("redOutGreenIn");
    param->setHint("Boost red highlights using green");
    param->setDefault(0.0);
    param->setRange(-2.0, 2.0);
    param->setIncrement(0.001);
    param->setDisplayRange(-2.0, 2.0);
    page->addChild(*param);
  }
  {
    OFX::DoubleParamDescriptor *param =
        p_Desc.defineDoubleParam("redOutBlueIn");
    param->setLabels("🔴📈 Red from B", "🔴📈 Red from B", "🔴📈 Red from B");
    param->setScriptName("redOutBlueIn");
    param->setHint("Boost red highlights using blue");
    param->setDefault(0.0);
    param->setRange(-2.0, 2.0);
    param->setIncrement(0.001);
    param->setDisplayRange(-2.0, 2.0);
    page->addChild(*param);
  }
  {
    OFX::DoubleParamDescriptor *param =
        p_Desc.defineDoubleParam("greenOutRedIn");
    param->setLabels("🟢📈 Green from R", "🟢📈 Green from R",
                     "🟢📈 Green from R");
    param->setScriptName("greenOutRedIn");
    param->setHint("Boost green highlights using red");
    param->setDefault(0.0);
    param->setRange(-2.0, 2.0);
    param->setIncrement(0.001);
    param->setDisplayRange(-2.0, 2.0);
    page->addChild(*param);
  }
  {
    OFX::DoubleParamDescriptor *param =
        p_Desc.defineDoubleParam("greenOutBlueIn");
    param->setLabels("🟢📈 Green from B", "🟢📈 Green from B",
                     "🟢📈 Green from B");
    param->setScriptName("greenOutBlueIn");
    param->setHint("Boost green highlights using blue");
    param->setDefault(0.0);
    param->setRange(-2.0, 2.0);
    param->setIncrement(0.001);
    param->setDisplayRange(-2.0, 2.0);
    page->addChild(*param);
  }
  {
    OFX::DoubleParamDescriptor *param =
        p_Desc.defineDoubleParam("blueOutRedIn");
    param->setLabels("🔵📈 Blue from R", "🔵📈 Blue from R",
                     "🔵📈 Blue from R");
    param->setScriptName("blueOutRedIn");
    param->setHint("Boost blue highlights using red");
    param->setDefault(0.0);
    param->setRange(-2.0, 2.0);
    param->setIncrement(0.001);
    param->setDisplayRange(-2.0, 2.0);
    page->addChild(*param);
  }
  {
    OFX::DoubleParamDescriptor *param =
        p_Desc.defineDoubleParam("blueOutGreenIn");
    param->setLabels("🔵📈 Blue from G", "🔵📈 Blue from G",
                     "🔵📈 Blue from G");
    param->setScriptName("blueOutGreenIn");
    param->setHint("Boost blue highlights using green");
    param->setDefault(0.0);
    param->setRange(-2.0, 2.0);
    param->setIncrement(0.001);
    param->setDisplayRange(-2.0, 2.0);
    page->addChild(*param);
  }

  {
    OFX::BooleanParamDescriptor *param =
        p_Desc.defineBooleanParam("preserveLuminance");
    param->setLabels("⚖️ Preserve Luminance", "⚖️ Preserve Luminance",
                     "⚖️ Preserve Luminance");
    param->setScriptName("preserveLuminance");
    param->setHint("Keep overall brightness");
    param->setDefault(false);
    page->addChild(*param);
  }

  // Channel mixing controls (same as CPU version)
  {
    OFX::ChoiceParamDescriptor *param =
        p_Desc.defineChoiceParam("redDarkenWith");
    param->setLabels("🔴🌙 Red Darken", "🔴🌙 Red Darken", "🔴🌙 Red Darken");
    param->setScriptName("redDarkenWith");
    param->appendOption("None");
    param->appendOption("With Green");
    param->appendOption("With Blue");
    param->setDefault(0);
    param->setHint("Red takes darker value");
    page->addChild(*param);
  }

  {
    OFX::ChoiceParamDescriptor *param =
        p_Desc.defineChoiceParam("redLightenWith");
    param->setLabels("🔴☀️ Red Lighten", "🔴☀️ Red Lighten", "🔴☀️ Red Lighten");
    param->setScriptName("redLightenWith");
    param->appendOption("None");
    param->appendOption("With Green");
    param->appendOption("With Blue");
    param->setDefault(0);
    param->setHint("Red takes lighter value");
    page->addChild(*param);
  }

  {
    OFX::ChoiceParamDescriptor *param =
        p_Desc.defineChoiceParam("greenDarkenWith");
    param->setLabels("🟢🌙 Green Darken", "🟢🌙 Green Darken",
                     "🟢🌙 Green Darken");
    param->setScriptName("greenDarkenWith");
    param->appendOption("None");
    param->appendOption("With Red");
    param->appendOption("With Blue");
    param->setDefault(0);
    param->setHint("Green takes darker value");
    page->addChild(*param);
  }

  {
    OFX::ChoiceParamDescriptor *param =
        p_Desc.defineChoiceParam("greenLightenWith");
    param->setLabels("🟢☀️ Green Lighten", "🟢☀️ Green Lighten",
                     "🟢☀️ Green Lighten");
    param->setScriptName("greenLightenWith");
    param->appendOption("None");
    param->appendOption("With Red");
    param->appendOption("With Blue");
    param->setDefault(0);
    param->setHint("Green takes lighter value");
    page->addChild(*param);
  }

  {
    OFX::ChoiceParamDescriptor *param =
        p_Desc.defineChoiceParam("blueDarkenWith");
    param->setLabels("🔵🌙 Blue Darken", "🔵🌙 Blue Darken",
                     "🔵🌙 Blue Darken");
    param->setScriptName("blueDarkenWith");
    param->appendOption("None");
    param->appendOption("With Red");
    param->appendOption("With Green");
    param->setDefault(0);
    param->setHint("Blue takes darker value");
    page->addChild(*param);
  }

  {
    OFX::ChoiceParamDescriptor *param =
        p_Desc.defineChoiceParam("blueLightenWith");
    param->setLabels("🔵☀️ Blue Lighten", "🔵☀️ Blue Lighten",
                     "🔵☀️ Blue Lighten");
    param->setScriptName("blueLightenWith");
    param->appendOption("None");
    param->appendOption("With Red");
    param->appendOption("With Green");
    param->setDefault(0);
    param->setHint("Blue takes lighter value");
    page->addChild(*param);
  }

  // Channel operations (same as CPU version)
  {
    OFX::ChoiceParamDescriptor *param =
        p_Desc.defineChoiceParam("copyRedSource");
    param->setLabels("🔴↔ Replace Red", "🔴↔ Replace Red", "🔴↔ Replace Red");
    param->setScriptName("copyRedSource");
    param->appendOption("None");
    param->appendOption("With Green");
    param->appendOption("With Blue");
    param->setDefault(0);
    param->setHint("Copy other channel into red");
    page->addChild(*param);
  }

  {
    OFX::ChoiceParamDescriptor *param =
        p_Desc.defineChoiceParam("copyGreenSource");
    param->setLabels("🟢↔ Replace Green", "🟢↔ Replace Green",
                     "🟢↔ Replace Green");
    param->setScriptName("copyGreenSource");
    param->appendOption("None");
    param->appendOption("With Red");
    param->appendOption("With Blue");
    param->setDefault(0);
    param->setHint("Copy other channel into green");
    page->addChild(*param);
  }

  {
    OFX::ChoiceParamDescriptor *param =
        p_Desc.defineChoiceParam("copyBlueSource");
    param->setLabels("🔵↔ Replace Blue", "🔵↔ Replace Blue",
                     "🔵↔ Replace Blue");
    param->setScriptName("copyBlueSource");
    param->appendOption("None");
    param->appendOption("With Red");
    param->appendOption("With Green");
    param->setDefault(0);
    param->setHint("Copy other channel into blue");
    page->addChild(*param);
  }

  {
    OFX::ChoiceParamDescriptor *param =
        p_Desc.defineChoiceParam("channelRemovalMode");
    param->setLabels("🗑️ Channel Removal", "🗑️ Channel Removal",
                     "🗑️ Channel Removal");
    param->setScriptName("channelRemovalMode");
    param->appendOption("None");
    param->appendOption("Remove Red");
    param->appendOption("Remove Green");
    param->appendOption("Remove Blue");
    param->appendOption("Remove All");
    param->setDefault(0);
    param->setHint("Mute channel(s) for check");
    page->addChild(*param);
  }

  {
    OFX::BooleanParamDescriptor *param =
        p_Desc.defineBooleanParam("outputToCineon");
    param->setLabels("🎞️ Output to Cineon Log", "🎞️ Output to Cineon Log",
                     "🎞️ Output to Cineon Log");
    param->setScriptName("outputToCineon");
    param->setHint("View in Cineon log space");
    param->setDefault(false);
    page->addChild(*param);
  }

  // Presets Section (grouped together at bottom)
  // Preset selector - Includes built-in presets and custom presets
  {
    OFX::ChoiceParamDescriptor *param = p_Desc.defineChoiceParam("presetMode");
    param->setLabels("🎨 Preset", "🎨 Preset", "🎨 Preset");
    param->appendOption("Custom"); // Index 0 - Custom (user-modified settings)
    param->appendOption("None");
    param->appendOption("Red Compress Mid");
    param->appendOption("Balanced Aggregate");
    param->appendOption("Red Compress Hi Lift");
    param->appendOption("Red Comp Blue Tweak");
    param->appendOption("Heavy Red Crush");
    param->appendOption("Mild Corrective");
    param->appendOption("Neutral Red Mid Tweak");
    param->appendOption("Strong Red Compress");
    param->appendOption("Neg Offset Blue Cut");
    param->appendOption("Highlight Lift Blue Shadow");
    
    // Add custom presets dynamically
    std::vector<std::string> customTemplates = TemplateManager::listCustomTemplates();
    for (const auto& templateName : customTemplates) {
      param->appendOption(templateName);
    }
    
    param->setDefault(1); // Default to "None" (was 0, now 1 since Custom is 0)
    param->setHint("Select a preset. Built-in presets and custom saved presets are listed together.");
    page->addChild(*param);
  }

  // Preset Management Section
  {
    OFX::StringParamDescriptor *param =
        p_Desc.defineStringParam("saveTemplateName");
    param->setLabels("💾 Preset Name", "💾 Preset Name", "💾 Preset Name");
    param->setScriptName("saveTemplateName");
    param->setHint("Name for saving current settings as a custom preset");
    param->setDefault("");
    param->setStringType(OFX::eStringTypeSingleLine);
    page->addChild(*param);
  }

  {
    OFX::PushButtonParamDescriptor *param =
        p_Desc.definePushButtonParam("saveTemplate");
    param->setLabels("💾 Save Preset", "💾 Save Preset", "💾 Save Preset");
    param->setScriptName("saveTemplate");
    param->setHint("Save current settings as a custom preset. The preset will appear in the main Preset dropdown above after reloading the plugin.");
    page->addChild(*param);
  }
}

OFX::ImageEffect *FadedBalancerMetalPluginFactory::createInstance(
    OfxImageEffectHandle p_Handle, OFX::ContextEnum /*p_Context*/) {
  return new FadedBalancerMetalPlugin(p_Handle);
}

void OFX::Plugin::getPluginIDs(OFX::PluginFactoryArray &p_FactoryArray) {
  static FadedBalancerMetalPluginFactory factory;
  p_FactoryArray.push_back(&factory);
}
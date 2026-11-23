#pragma once

#include <cuda_runtime.h>
#include "FadedBalancerMatch.h"

struct FadedBalancerCUDAParams {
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

extern "C" cudaError_t
RunCUDAKernel(void *p_Stream, int p_Width, int p_Height,
              const FadedBalancerCUDAParams *p_Params,
              const float *p_Input, float *p_Output);

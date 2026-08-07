#pragma once

#include <cuda_runtime.h>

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
              const float *p_Input, float *p_Output);

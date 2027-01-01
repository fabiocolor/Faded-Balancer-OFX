// Faded Balancer Pro CLI - GPU execution engine (OpenCL, CUDA, Metal) + CPU fallback.
// Shares the exact OFX plugin kernels (FadedBalancerOpenCL.cl, FadedBalancerCUDA.cu,
// FadedBalancerMetal_Kernel.h) and adds zero-copy / direct 10-bit DPX GPU pack/unpack
// plus highlight/shadow-safe CLI luma conditioning on device memory.
#ifndef FADED_BALANCER_CLI_GPU_H
#define FADED_BALANCER_CLI_GPU_H

#include "FadedBalancerDensitySolver.h"
#include "FadedBalancerIOTypes.h"
#include "FadedBalancerMatch.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace fbcli {

// Exact mirror of FadedBalancerParams in FadedBalancerOpenCL.cl & FadedBalancerMetal_Kernel.h.
struct CliKernelParams {
  int32_t rangeRecoveryMode = 0;
  int32_t rangeRecoveryReference = 0;
  float rangeRecoveryDarkR = 0.0f, rangeRecoveryDarkG = 0.0f, rangeRecoveryDarkB = 0.0f;
  float rangeRecoveryBrightR = 1.0f, rangeRecoveryBrightG = 1.0f, rangeRecoveryBrightB = 1.0f;
  float rangeRecoveryStrength = 1.0f, rangeRecoveryMaxGain = 4.0f;
  float fadeCorrection = 0.0f;
  float globalOffset = 0.0f, globalShadows = 0.0f, globalMidtones = 1.0f, globalHighlights = 1.0f;
  float redOffset = 0.0f, redShadows = 0.0f, redMidtones = 1.0f, redHighlights = 1.0f;
  float greenOffset = 0.0f, greenShadows = 0.0f, greenMidtones = 1.0f, greenHighlights = 1.0f;
  float blueOffset = 0.0f, blueShadows = 0.0f, blueMidtones = 1.0f, blueHighlights = 1.0f;
  int32_t preset = 0;
  int32_t preserveLuminance = 0;
  float redOutGreenIn = 0.0f, redOutBlueIn = 0.0f, greenOutRedIn = 0.0f;
  float greenOutBlueIn = 0.0f, blueOutRedIn = 0.0f, blueOutGreenIn = 0.0f;
  int32_t redDarkenWith = 0, redLightenWith = 0, greenDarkenWith = 0, greenLightenWith = 0;
  int32_t blueDarkenWith = 0, blueLightenWith = 0;
  int32_t copyRedSource = 0, copyGreenSource = 0, copyBlueSource = 0;
  int32_t channelRemovalMode = 0;
  int32_t channelIsolation = 0;
  float mixingShadowsStrength = 1.0f, mixingHighlightsStrength = 1.0f, donorLuminanceAdjust = 1.0f;
  int32_t outputToCineon = 0;
  float gain = 1.0f;
  // v1.8 Optical-Density Auto-Unfade, Guardrails & Diagnostics
  int32_t workflowMode = 0;
  int32_t exactSourceLuma = 0;
  float autoUnfadeStrength = 1.0f;
  float castNeutrality = 1.0f;
  float dyeRecoveryAmount = 1.0f;
  float shadowNoiseGuard = 0.5f;
  float densityBaseR = 0.0f, densityBaseG = 0.0f, densityBaseB = 0.0f;
  float densityGainR = 1.0f, densityGainG = 1.0f, densityGainB = 1.0f;
  float densityGammaR = 1.0f, densityGammaG = 1.0f, densityGammaB = 1.0f;
  float densityAnchorR = 0.15f, densityAnchorG = 0.15f, densityAnchorB = 0.15f;
  float densityCrosstalk = 0.0f;
  float dyeHealthR = 1.0f, dyeHealthG = 1.0f, dyeHealthB = 1.0f;
  float splitWipePos = 0.5f;
  NeutralEndpoints balance{};
  ToneBalance tone{};
  ReferenceMatch reference{};
};

struct CliLumaPrepParams {
  int32_t active = 0;
  float powerGamma = 1.0f;
  float exposureMult = 1.0f;
  float manualLift = 0.0f;
  float manualGain = 1.0f;
  float manualInvGamma = 1.0f;
  int32_t hasExposure = 0;
  int32_t hasLiftGain = 0;
  int32_t hasManualGamma = 0;

  bool isIdentity() const {
    return active == 0 && hasExposure == 0 && hasLiftGain == 0 && hasManualGamma == 0;
  }
};

struct BackendInfo {
  std::string requested = "auto";
  std::string selected = "cpu";
  std::string device = "CPU";
  std::string platform;
  bool fallback = false;
  std::string fallbackReason;
  bool cacheHit = false;
  double initSeconds = 0.0;
};

class GpuProcessor {
 public:
  virtual ~GpuProcessor() = default;
  virtual const BackendInfo &info() const = 0;
  virtual bool supportsDirectDpx10() const { return false; }

  // Process an interleaved float32 RGBA image (width * height * 4 floats) in-place or out-of-place.
  virtual bool processRgbaFloat(int width, int height, const float *inputRgba, float *outputRgba,
                                const CliKernelParams &params, const CliLumaPrepParams &lumaPrep,
                                std::string &err) = 0;

  // Direct 10-bit RGB DPX path: upload packed 32-bit DPX words, unpack on GPU ->
  // run exact OFX FadedBalancerKernel -> run LumaPrep (if active) -> pack 10-bit DPX on GPU ->
  // download packed words directly into dstWords. Avoids 4x larger float4 host transfers and
  // eliminates CPU pack/unpack overhead.
  virtual bool processDpx10Rgb(int width, int height, const uint8_t *srcWords, uint8_t *dstWords,
                               int packing, bool bigEndian, const CliKernelParams &params,
                               const CliLumaPrepParams &lumaPrep, fbio::QuantStats *qs,
                               std::string &err) {
    (void)width; (void)height; (void)srcWords; (void)dstWords; (void)packing;
    (void)bigEndian; (void)params; (void)lumaPrep; (void)qs;
    err = "Direct 10-bit DPX path not supported on this backend";
    return false;
  }
};

// Returns backend names compiled/supported on this OS (always ends with "cpu").
std::vector<std::string> supportedBackendsForPlatform();

// Probes available GPU backends without failing (for `controls` / `--dry-run`).
std::vector<std::string> probeAvailableBackends();

// Creates a GPU processor for `requestedBackend` ("auto", "opencl", "cuda", "metal", "cpu").
// - If "cpu": returns nullptr and populates `outInfo` with selected="cpu".
// - If "auto": tries platform GPU backends in order; falls back to CPU if none work
//   (returns nullptr, outInfo.selected="cpu", outInfo.fallback=true).
// - If explicit ("opencl", "cuda", "metal"): returns nullptr and sets `err` (caller should exit 3).
std::unique_ptr<GpuProcessor> createGpuProcessor(const std::string &requestedBackend,
                                                 BackendInfo &outInfo, std::string &err);

// Internal per-backend factory hooks (implemented conditionally per platform/toolkit).
std::unique_ptr<GpuProcessor> createOpenCLProcessor(std::string &err);
#ifdef WITH_CUDA
std::unique_ptr<GpuProcessor> createCUDAProcessor(std::string &err);
#endif
#if defined(WITH_METAL) && defined(__APPLE__)
std::unique_ptr<GpuProcessor> createMetalProcessor(std::string &err);
#endif

// Populate CliKernelParams from Faded Balancer Pro's solved UnfadeSettings + ReferenceMatch.
CliKernelParams buildKernelParams(const fbdensity::UnfadeSettings &settings,
                                  const ReferenceMatch &refMatch,
                                  bool exactSourceLuma,
                                  const double dyeHealth[3]);

}  // namespace fbcli

#endif  // FADED_BALANCER_CLI_GPU_H

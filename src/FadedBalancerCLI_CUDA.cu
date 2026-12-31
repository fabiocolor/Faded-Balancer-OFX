// Faded Balancer Pro CLI - CUDA backend (shares OFX RunCUDAKernel from FadedBalancerCUDA.cu).
#include "FadedBalancerCLI_GPU.h"
#include "FadedBalancerCUDA.h"

#include <cuda_runtime.h>
#include <chrono>
#include <cstring>
#include <mutex>

namespace fbcli {
namespace {

__device__ inline float cliSignedPow(float value, float exponent) {
  if (!isfinite(value) || !isfinite(exponent) || fabsf(exponent - 1.0f) <= 1e-7f) return value;
  float mag = powf(fabsf(value), exponent);
  if (!isfinite(mag)) return value;
  return value < 0.0f ? -mag : mag;
}

__global__ void FadedBalancerCliLumaPrepCUDA(float *__restrict__ buf, int width, int height,
                                             CliLumaPrepParams lp) {
  const int x = blockIdx.x * blockDim.x + threadIdx.x;
  const int y = blockIdx.y * blockDim.y + threadIdx.y;
  if (x >= width || y >= height) return;
  const int idx = (y * width + x) * 4;
  float r = buf[idx + 0];
  float g = buf[idx + 1];
  float b = buf[idx + 2];

  if (lp.active != 0) {
    float luma = fmaxf(0.0f, 0.2126f * r + 0.7152f * g + 0.0722f * b);
    if (luma > 1e-6f && luma < 1.0f) {
      float sc = fminf(4.0f, powf(luma, lp.powerGamma) / luma);
      r *= sc; g *= sc; b *= sc;
    }
  }
  if (lp.hasExposure != 0) {
    r *= lp.exposureMult; g *= lp.exposureMult; b *= lp.exposureMult;
  }
  if (lp.hasLiftGain != 0) {
    r = r * lp.manualGain + lp.manualLift * (1.0f - r);
    g = g * lp.manualGain + lp.manualLift * (1.0f - g);
    b = b * lp.manualGain + lp.manualLift * (1.0f - b);
  }
  if (lp.hasManualGamma != 0) {
    r = cliSignedPow(r, lp.manualInvGamma);
    g = cliSignedPow(g, lp.manualInvGamma);
    b = cliSignedPow(b, lp.manualInvGamma);
  }
  buf[idx + 0] = r;
  buf[idx + 1] = g;
  buf[idx + 2] = b;
}

__device__ inline uint32_t cudaBswap32(uint32_t v) {
  return ((v & 0x000000FFu) << 24) | ((v & 0x0000FF00u) << 8) |
         ((v & 0x00FF0000u) >> 8) | ((v & 0xFF000000u) >> 24);
}

__global__ void FadedBalancerCliUnpackDpx10CUDA(const uint32_t *__restrict__ srcWords,
                                                float *__restrict__ dstRgba, int width, int height,
                                                int packing, int swapEndian) {
  const int x = blockIdx.x * blockDim.x + threadIdx.x;
  const int y = blockIdx.y * blockDim.y + threadIdx.y;
  if (x >= width || y >= height) return;
  const int p = y * width + x;
  uint32_t w = srcWords[p];
  if (swapEndian != 0) w = cudaBswap32(w);
  const float inv = 1.0f / 1023.0f;
  uint32_t r, g, b;
  if (packing == 1) {
    r = (w >> 22) & 0x3FFu; g = (w >> 12) & 0x3FFu; b = (w >> 2) & 0x3FFu;
  } else {
    r = w & 0x3FFu; g = (w >> 10) & 0x3FFu; b = (w >> 20) & 0x3FFu;
  }
  const int idx = p * 4;
  dstRgba[idx + 0] = static_cast<float>(r) * inv;
  dstRgba[idx + 1] = static_cast<float>(g) * inv;
  dstRgba[idx + 2] = static_cast<float>(b) * inv;
  dstRgba[idx + 3] = 1.0f;
}

__device__ inline uint32_t cudaQuant10(float v, uint32_t *clipCounts) {
  if (!isfinite(v)) return 0u;
  if (v < 0.0f) { atomicAdd(&clipCounts[0], 1u); return 0u; }
  if (v > 1.0f) { atomicAdd(&clipCounts[1], 1u); return 1023u; }
  return static_cast<uint32_t>(v * 1023.0f + 0.5f);
}

__global__ void FadedBalancerCliPackDpx10CUDA(const float *__restrict__ srcRgba,
                                              uint32_t *__restrict__ dstWords, int width,
                                              int height, int packing, int swapEndian,
                                              uint32_t *clipCounts) {
  const int x = blockIdx.x * blockDim.x + threadIdx.x;
  const int y = blockIdx.y * blockDim.y + threadIdx.y;
  if (x >= width || y >= height) return;
  const int p = y * width + x;
  const int idx = p * 4;
  uint32_t r = cudaQuant10(srcRgba[idx + 0], clipCounts);
  uint32_t g = cudaQuant10(srcRgba[idx + 1], clipCounts);
  uint32_t b = cudaQuant10(srcRgba[idx + 2], clipCounts);
  uint32_t w = (packing == 1) ? ((r << 22) | (g << 12) | (b << 2))
                              : ((b << 20) | (g << 10) | r);
  if (swapEndian != 0) w = cudaBswap32(w);
  dstWords[p] = w;
}

FadedBalancerCUDAParams toCudaParams(const CliKernelParams &k) {
  FadedBalancerCUDAParams c{};
  c.rangeRecoveryMode = k.rangeRecoveryMode;
  c.rangeRecoveryReference = k.rangeRecoveryReference;
  c.rangeRecoveryDarkR = k.rangeRecoveryDarkR;
  c.rangeRecoveryDarkG = k.rangeRecoveryDarkG;
  c.rangeRecoveryDarkB = k.rangeRecoveryDarkB;
  c.rangeRecoveryBrightR = k.rangeRecoveryBrightR;
  c.rangeRecoveryBrightG = k.rangeRecoveryBrightG;
  c.rangeRecoveryBrightB = k.rangeRecoveryBrightB;
  c.rangeRecoveryStrength = k.rangeRecoveryStrength;
  c.rangeRecoveryMaxGain = k.rangeRecoveryMaxGain;
  c.fadeCorrection = k.fadeCorrection;
  c.globalOffset = k.globalOffset; c.globalShadows = k.globalShadows;
  c.globalMidtones = k.globalMidtones; c.globalHighlights = k.globalHighlights;
  c.redOffset = k.redOffset; c.redShadows = k.redShadows;
  c.redMidtones = k.redMidtones; c.redHighlights = k.redHighlights;
  c.greenOffset = k.greenOffset; c.greenShadows = k.greenShadows;
  c.greenMidtones = k.greenMidtones; c.greenHighlights = k.greenHighlights;
  c.blueOffset = k.blueOffset; c.blueShadows = k.blueShadows;
  c.blueMidtones = k.blueMidtones; c.blueHighlights = k.blueHighlights;
  c.preset = k.preset;
  c.preserveLuminance = k.preserveLuminance != 0;
  c.redOutGreenIn = k.redOutGreenIn; c.redOutBlueIn = k.redOutBlueIn;
  c.greenOutRedIn = k.greenOutRedIn; c.greenOutBlueIn = k.greenOutBlueIn;
  c.blueOutRedIn = k.blueOutRedIn; c.blueOutGreenIn = k.blueOutGreenIn;
  c.redDarkenWith = k.redDarkenWith; c.redLightenWith = k.redLightenWith;
  c.greenDarkenWith = k.greenDarkenWith; c.greenLightenWith = k.greenLightenWith;
  c.blueDarkenWith = k.blueDarkenWith; c.blueLightenWith = k.blueLightenWith;
  c.copyRedSource = k.copyRedSource; c.copyGreenSource = k.copyGreenSource; c.copyBlueSource = k.copyBlueSource;
  c.channelRemovalMode = k.channelRemovalMode;
  c.channelIsolation = k.channelIsolation;
  c.mixingShadowsStrength = k.mixingShadowsStrength;
  c.mixingHighlightsStrength = k.mixingHighlightsStrength;
  c.donorLuminanceAdjust = k.donorLuminanceAdjust;
  c.outputToCineon = k.outputToCineon != 0;
  c.gain = k.gain;
  c.workflowMode = k.workflowMode;
  c.exactSourceLuma = k.exactSourceLuma;
  c.autoUnfadeStrength = k.autoUnfadeStrength;
  c.castNeutrality = k.castNeutrality;
  c.dyeRecoveryAmount = k.dyeRecoveryAmount;
  c.shadowNoiseGuard = k.shadowNoiseGuard;
  c.densityBaseR = k.densityBaseR; c.densityBaseG = k.densityBaseG; c.densityBaseB = k.densityBaseB;
  c.densityGainR = k.densityGainR; c.densityGainG = k.densityGainG; c.densityGainB = k.densityGainB;
  c.densityGammaR = k.densityGammaR; c.densityGammaG = k.densityGammaG; c.densityGammaB = k.densityGammaB;
  c.densityAnchorR = k.densityAnchorR; c.densityAnchorG = k.densityAnchorG; c.densityAnchorB = k.densityAnchorB;
  c.densityCrosstalk = k.densityCrosstalk;
  c.dyeHealthR = k.dyeHealthR; c.dyeHealthG = k.dyeHealthG; c.dyeHealthB = k.dyeHealthB;
  c.splitWipePos = k.splitWipePos;
  c.balance = k.balance;
  c.tone = k.tone;
  c.reference = k.reference;
  return c;
}

class CUDAProcessor final : public GpuProcessor {
 public:
  ~CUDAProcessor() override { release(); }

  bool init(std::string &err) {
    auto t0 = std::chrono::steady_clock::now();
    int count = 0;
    cudaError_t st = cudaGetDeviceCount(&count);
    if (st != cudaSuccess || count <= 0) {
      err = std::string("No CUDA device available: ") + cudaGetErrorString(st);
      return false;
    }
    cudaDeviceProp prop{};
    if (cudaSetDevice(0) != cudaSuccess || cudaGetDeviceProperties(&prop, 0) != cudaSuccess) {
      err = "Failed to initialize CUDA device 0";
      return false;
    }
    if (cudaStreamCreate(&stream_) != cudaSuccess || cudaMalloc(&dClips_, sizeof(uint32_t) * 2) != cudaSuccess) {
      err = "Failed to create CUDA stream/buffers";
      release();
      return false;
    }
    info_.selected = "cuda";
    info_.device = std::string(prop.name) + " (sm_" + std::to_string(prop.major) + std::to_string(prop.minor) + ")";
    info_.platform = "NVIDIA CUDA";
    info_.initSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    return true;
  }

  const BackendInfo &info() const override { return info_; }
  bool supportsDirectDpx10() const override { return true; }

  bool processRgbaFloat(int width, int height, const float *inputRgba, float *outputRgba,
                        const CliKernelParams &params, const CliLumaPrepParams &lumaPrep,
                        std::string &err) override {
    std::lock_guard<std::mutex> lk(mu_);
    const size_t bytes = static_cast<size_t>(width) * static_cast<size_t>(height) * 4 * sizeof(float);
    if (!ensureFloatBuffers(bytes, err)) return false;
    FadedBalancerCUDAParams cp = toCudaParams(params);
    if (cudaMemcpyAsync(dIn_, inputRgba, bytes, cudaMemcpyHostToDevice, stream_) != cudaSuccess ||
        RunCUDAKernel(stream_, width, height, &cp, dIn_, dOut_) != cudaSuccess) {
      err = std::string("CUDA kernel execution failed: ") + cudaGetErrorString(cudaGetLastError());
      return false;
    }
    if (!lumaPrep.isIdentity()) {
      dim3 threads(16, 16);
      dim3 blocks((width + 15) / 16, (height + 15) / 16);
      FadedBalancerCliLumaPrepCUDA<<<blocks, threads, 0, stream_>>>(dOut_, width, height, lumaPrep);
    }
    if (cudaMemcpyAsync(outputRgba, dOut_, bytes, cudaMemcpyDeviceToHost, stream_) != cudaSuccess ||
        cudaStreamSynchronize(stream_) != cudaSuccess) {
      err = std::string("CUDA readback failed: ") + cudaGetErrorString(cudaGetLastError());
      return false;
    }
    return true;
  }

  bool processDpx10Rgb(int width, int height, const uint8_t *srcWords, uint8_t *dstWords,
                       int packing, bool bigEndian, const CliKernelParams &params,
                       const CliLumaPrepParams &lumaPrep, fbio::QuantStats *qs,
                       std::string &err) override {
    std::lock_guard<std::mutex> lk(mu_);
    const size_t nPix = static_cast<size_t>(width) * static_cast<size_t>(height);
    if (!ensureFloatBuffers(nPix * 4 * sizeof(float), err) ||
        !ensureWordBuffers(nPix * sizeof(uint32_t), err)) return false;
    const int swapEndian = (bigEndian == fbio::hostIsLittleEndian()) ? 1 : 0;
    dim3 threads(16, 16);
    dim3 blocks((width + 15) / 16, (height + 15) / 16);
    FadedBalancerCUDAParams cp = toCudaParams(params);
    if (cudaMemcpyAsync(dWordsIn_, srcWords, nPix * sizeof(uint32_t), cudaMemcpyHostToDevice, stream_) != cudaSuccess ||
        cudaMemsetAsync(dClips_, 0, sizeof(uint32_t) * 2, stream_) != cudaSuccess) {
      err = "CUDA H2D failed";
      return false;
    }
    FadedBalancerCliUnpackDpx10CUDA<<<blocks, threads, 0, stream_>>>(dWordsIn_, dIn_, width, height, packing, swapEndian);
    if (RunCUDAKernel(stream_, width, height, &cp, dIn_, dOut_) != cudaSuccess) {
      err = std::string("CUDA RunCUDAKernel failed: ") + cudaGetErrorString(cudaGetLastError());
      return false;
    }
    if (!lumaPrep.isIdentity()) {
      FadedBalancerCliLumaPrepCUDA<<<blocks, threads, 0, stream_>>>(dOut_, width, height, lumaPrep);
    }
    FadedBalancerCliPackDpx10CUDA<<<blocks, threads, 0, stream_>>>(dOut_, dWordsOut_, width, height, packing, swapEndian, dClips_);
    uint32_t clips[2] = {0, 0};
    if (cudaMemcpyAsync(dstWords, dWordsOut_, nPix * sizeof(uint32_t), cudaMemcpyDeviceToHost, stream_) != cudaSuccess ||
        cudaMemcpyAsync(clips, dClips_, sizeof(clips), cudaMemcpyDeviceToHost, stream_) != cudaSuccess ||
        cudaStreamSynchronize(stream_) != cudaSuccess) {
      err = std::string("CUDA DPX readback failed: ") + cudaGetErrorString(cudaGetLastError());
      return false;
    }
    if (qs) { qs->clippedLow += clips[0]; qs->clippedHigh += clips[1]; }
    return true;
  }

 private:
  bool ensureFloatBuffers(size_t bytes, std::string &err) {
    if (bytes <= floatCap_ && dIn_ && dOut_) return true;
    if (dIn_) cudaFree(dIn_);
    if (dOut_) cudaFree(dOut_);
    dIn_ = dOut_ = nullptr;
    if (cudaMalloc(&dIn_, bytes) != cudaSuccess || cudaMalloc(&dOut_, bytes) != cudaSuccess) {
      err = "CUDA malloc float buffers failed";
      return false;
    }
    floatCap_ = bytes;
    return true;
  }
  bool ensureWordBuffers(size_t bytes, std::string &err) {
    if (bytes <= wordCap_ && dWordsIn_ && dWordsOut_) return true;
    if (dWordsIn_) cudaFree(dWordsIn_);
    if (dWordsOut_) cudaFree(dWordsOut_);
    dWordsIn_ = dWordsOut_ = nullptr;
    if (cudaMalloc(&dWordsIn_, bytes) != cudaSuccess || cudaMalloc(&dWordsOut_, bytes) != cudaSuccess) {
      err = "CUDA malloc word buffers failed";
      return false;
    }
    wordCap_ = bytes;
    return true;
  }
  void release() {
    if (dWordsOut_) cudaFree(dWordsOut_);
    if (dWordsIn_) cudaFree(dWordsIn_);
    if (dClips_) cudaFree(dClips_);
    if (dOut_) cudaFree(dOut_);
    if (dIn_) cudaFree(dIn_);
    if (stream_) cudaStreamDestroy(stream_);
    dWordsOut_ = dWordsIn_ = dClips_ = nullptr;
    dOut_ = dIn_ = nullptr;
    stream_ = nullptr;
  }

  cudaStream_t stream_ = nullptr;
  float *dIn_ = nullptr;
  float *dOut_ = nullptr;
  uint32_t *dWordsIn_ = nullptr;
  uint32_t *dWordsOut_ = nullptr;
  uint32_t *dClips_ = nullptr;
  size_t floatCap_ = 0;
  size_t wordCap_ = 0;
  BackendInfo info_;
  std::mutex mu_;
};

}  // namespace

std::unique_ptr<GpuProcessor> createCUDAProcessor(std::string &err) {
  auto proc = std::make_unique<CUDAProcessor>();
  if (!proc->init(err)) return nullptr;
  return proc;
}

}  // namespace fbcli

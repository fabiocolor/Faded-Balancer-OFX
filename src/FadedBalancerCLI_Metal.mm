// Faded Balancer Pro CLI - Apple Metal backend (shares OFX kernelSourceMetal from FadedBalancerMetal_Kernel.h).
#if defined(WITH_METAL) && defined(__APPLE__)
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>

#include "FadedBalancerCLI_GPU.h"
#include "FadedBalancerMetal_Kernel.h"

#include <chrono>
#include <cstring>
#include <mutex>

namespace fbcli {
namespace {

static const char *const kCliCompanionMetal = R"FBMETAL(
struct CliLumaPrepParams {
  int active;
  float powerGamma;
  float exposureMult;
  float manualLift;
  float manualGain;
  float manualInvGamma;
  int hasExposure;
  int hasLiftGain;
  int hasManualGamma;
};

kernel void FadedBalancerCliLumaPrepKernel(
    device float *buf [[buffer(0)]],
    constant int &width [[buffer(1)]],
    constant int &height [[buffer(2)]],
    constant CliLumaPrepParams &lp [[buffer(3)]],
    uint2 id [[thread_position_in_grid]]) {
  if (id.x >= uint(width) || id.y >= uint(height)) return;
  int idx = (int(id.y) * width + int(id.x)) * 4;
  float r = buf[idx + 0];
  float g = buf[idx + 1];
  float b = buf[idx + 2];
  if (lp.active != 0) {
    float luma = max(0.0f, 0.2126f * r + 0.7152f * g + 0.0722f * b);
    if (luma > 1e-6f && luma < 1.0f) {
      float sc = min(4.0f, pow(luma, lp.powerGamma) / luma);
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
    r = safeSignedPow(r, lp.manualInvGamma);
    g = safeSignedPow(g, lp.manualInvGamma);
    b = safeSignedPow(b, lp.manualInvGamma);
  }
  buf[idx + 0] = r;
  buf[idx + 1] = g;
  buf[idx + 2] = b;
}
)FBMETAL";

class MetalProcessor final : public GpuProcessor {
 public:
  ~MetalProcessor() override { release(); }

  bool init(std::string &err) {
    @autoreleasepool {
      auto t0 = std::chrono::steady_clock::now();
      device_ = MTLCreateSystemDefaultDevice();
      if (!device_) {
        err = "No Metal GPU device available";
        return false;
      }
      queue_ = [device_ newCommandQueue];
      if (!queue_) {
        err = "Failed to create Metal command queue";
        release();
        return false;
      }
      std::string fullSrc = std::string(kernelSourceMetal) + kCliCompanionMetal;
      NSString *src = [NSString stringWithUTF8String:fullSrc.c_str()];
      NSError *nsErr = nil;
      library_ = [device_ newLibraryWithSource:src options:nil error:&nsErr];
      if (!library_) {
        err = std::string("Metal shader compile failed: ") +
              (nsErr ? [[nsErr localizedDescription] UTF8String] : "unknown");
        release();
        return false;
      }
      id<MTLFunction> fnMain = [library_ newFunctionWithName:@"FadedBalancerKernel"];
      id<MTLFunction> fnLuma = [library_ newFunctionWithName:@"FadedBalancerCliLumaPrepKernel"];
      psoMain_ = [device_ newComputePipelineStateWithFunction:fnMain error:&nsErr];
      psoLuma_ = [device_ newComputePipelineStateWithFunction:fnLuma error:&nsErr];
      if (!psoMain_ || !psoLuma_) {
        err = "Failed to create Metal compute pipelines";
        release();
        return false;
      }
      info_.selected = "metal";
      info_.device = [[device_ name] UTF8String];
      info_.platform = "Apple Metal";
      info_.initSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
      return true;
    }
  }

  const BackendInfo &info() const override { return info_; }

  bool processRgbaFloat(int width, int height, const float *inputRgba, float *outputRgba,
                        const CliKernelParams &params, const CliLumaPrepParams &lumaPrep,
                        std::string &err) override {
    std::lock_guard<std::mutex> lk(mu_);
    @autoreleasepool {
      const size_t bytes = static_cast<size_t>(width) * static_cast<size_t>(height) * 4 * sizeof(float);
      if (!ensureBuffers(bytes, err)) return false;
      std::memcpy([bufIn_ contents], inputRgba, bytes);
      id<MTLCommandBuffer> cmd = [queue_ commandBuffer];
      id<MTLComputeCommandEncoder> enc = [cmd computeCommandEncoder];
      [enc setComputePipelineState:psoMain_];
      [enc setBytes:&width length:sizeof(width) atIndex:11];
      [enc setBytes:&height length:sizeof(height) atIndex:12];
      [enc setBytes:&params length:sizeof(params) atIndex:13];
      [enc setBuffer:bufIn_ offset:0 atIndex:0];
      [enc setBuffer:bufOut_ offset:0 atIndex:8];
      MTLSize grid = MTLSizeMake(static_cast<NSUInteger>(width), static_cast<NSUInteger>(height), 1);
      MTLSize group = MTLSizeMake(16, 16, 1);
      [enc dispatchThreads:grid threadsPerThreadgroup:group];

      if (!lumaPrep.isIdentity()) {
        [enc setComputePipelineState:psoLuma_];
        [enc setBuffer:bufOut_ offset:0 atIndex:0];
        [enc setBytes:&width length:sizeof(width) atIndex:1];
        [enc setBytes:&height length:sizeof(height) atIndex:2];
        [enc setBytes:&lumaPrep length:sizeof(lumaPrep) atIndex:3];
        [enc dispatchThreads:grid threadsPerThreadgroup:group];
      }
      [enc endEncoding];
      [cmd commit];
      [cmd waitUntilCompleted];
      if ([cmd status] == MTLCommandBufferStatusError) {
        err = "Metal command buffer failed";
        return false;
      }
      std::memcpy(outputRgba, [bufOut_ contents], bytes);
      return true;
    }
  }

 private:
  bool ensureBuffers(size_t bytes, std::string &err) {
    if (bytes <= cap_ && bufIn_ && bufOut_) return true;
    bufIn_ = [device_ newBufferWithLength:bytes options:MTLResourceStorageModeShared];
    bufOut_ = [device_ newBufferWithLength:bytes options:MTLResourceStorageModeShared];
    if (!bufIn_ || !bufOut_) {
      err = "Metal buffer allocation failed";
      return false;
    }
    cap_ = bytes;
    return true;
  }
  void release() {
    bufOut_ = nil; bufIn_ = nil;
    psoLuma_ = nil; psoMain_ = nil;
    library_ = nil; queue_ = nil; device_ = nil;
  }

  id<MTLDevice> device_ = nil;
  id<MTLCommandQueue> queue_ = nil;
  id<MTLLibrary> library_ = nil;
  id<MTLComputePipelineState> psoMain_ = nil;
  id<MTLComputePipelineState> psoLuma_ = nil;
  id<MTLBuffer> bufIn_ = nil;
  id<MTLBuffer> bufOut_ = nil;
  size_t cap_ = 0;
  BackendInfo info_;
  std::mutex mu_;
};

}  // namespace

std::unique_ptr<GpuProcessor> createMetalProcessor(std::string &err) {
  auto proc = std::make_unique<MetalProcessor>();
  if (!proc->init(err)) return nullptr;
  return proc;
}

}  // namespace fbcli
#endif

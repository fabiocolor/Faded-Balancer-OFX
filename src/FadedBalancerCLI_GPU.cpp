// Faded Balancer Pro CLI - OpenCL GPU backend + backend selector.
// Loads the OpenCL runtime dynamically (dlopen / LoadLibrary) so the CLI binary
// works on headless CPU-only systems without libOpenCL installed, and caches
// compiled OpenCL program binaries in the user cache directory for near-instant startup.
#include "FadedBalancerCLI_GPU.h"
#include "FadedBalancerDPX.h"
#include "FadedBalancerFS.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <sstream>
#include <utility>

#ifdef FB_CLI_WITH_OPENCL_EMBEDDED
#define CL_TARGET_OPENCL_VERSION 120
#ifdef __APPLE__
#include <OpenCL/opencl.h>
#else
#include <CL/cl.h>
#endif
#include "FadedBalancerOpenCLSource.h"
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif
#endif

namespace fbcli {

CliKernelParams buildKernelParams(const fbdensity::UnfadeSettings &settings,
                                  const ReferenceMatch &refMatch,
                                  bool exactSourceLuma,
                                  const double dyeHealth[3]) {
  CliKernelParams p{};
  p.workflowMode = settings.workflowMode;
  p.exactSourceLuma = exactSourceLuma ? 1 : 0;
  p.autoUnfadeStrength = settings.strength;
  p.castNeutrality = settings.neutrality;
  p.dyeRecoveryAmount = settings.recovery;
  p.shadowNoiseGuard = settings.guard;
  p.densityBaseR = settings.base[0];
  p.densityBaseG = settings.base[1];
  p.densityBaseB = settings.base[2];
  p.densityGainR = settings.gain[0];
  p.densityGainG = settings.gain[1];
  p.densityGainB = settings.gain[2];
  p.densityGammaR = settings.gamma[0];
  p.densityGammaG = settings.gamma[1];
  p.densityGammaB = settings.gamma[2];
  p.densityAnchorR = settings.anchor[0];
  p.densityAnchorG = settings.anchor[1];
  p.densityAnchorB = settings.anchor[2];
  p.densityCrosstalk = settings.crosstalk;
  p.dyeHealthR = static_cast<float>(dyeHealth[0]);
  p.dyeHealthG = static_cast<float>(dyeHealth[1]);
  p.dyeHealthB = static_cast<float>(dyeHealth[2]);
  p.balance = settings.endpoints;
  p.tone = settings.tone;
  p.reference = refMatch;
  return p;
}

std::vector<std::string> supportedBackendsForPlatform() {
  std::vector<std::string> out;
#if defined(WITH_METAL) && defined(__APPLE__)
  out.push_back("metal");
#endif
#ifdef WITH_CUDA
  out.push_back("cuda");
#endif
#ifdef FB_CLI_WITH_OPENCL_EMBEDDED
  out.push_back("opencl");
#endif
  out.push_back("cpu");
  return out;
}

#ifdef FB_CLI_WITH_OPENCL_EMBEDDED
namespace {

static const char *const kCliCompanionOpenCL = R"FBCLI(

typedef struct {
  int active;
  float powerGamma;
  float exposureMult;
  float manualLift;
  float manualGain;
  float manualInvGamma;
  int hasExposure;
  int hasLiftGain;
  int hasManualGamma;
} CliLumaPrepParams;

__kernel void FadedBalancerCliLumaPrepKernel(
    __global float *restrict buf,
    const int width,
    const int height,
    const CliLumaPrepParams lp) {
  const int x = get_global_id(0);
  const int y = get_global_id(1);
  if (x >= width || y >= height) return;
  const int idx = (y * width + x) * 4;
  float r = buf[idx + 0];
  float g = buf[idx + 1];
  float b = buf[idx + 2];

  if (lp.active != 0) {
    float luma = fmax(0.0f, 0.2126f * r + 0.7152f * g + 0.0722f * b);
    if (luma > 1e-6f && luma < 1.0f) {
      float yNew = pow(luma, lp.powerGamma);
      float sc = fmin(4.0f, yNew / luma);
      r *= sc;
      g *= sc;
      b *= sc;
    }
  }
  if (lp.hasExposure != 0) {
    r *= lp.exposureMult;
    g *= lp.exposureMult;
    b *= lp.exposureMult;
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

static inline uint fbBswap32(uint v) {
  return ((v & 0x000000FFu) << 24) |
         ((v & 0x0000FF00u) << 8) |
         ((v & 0x00FF0000u) >> 8) |
         ((v & 0xFF000000u) >> 24);
}

__kernel void FadedBalancerCliUnpackDpx10Kernel(
    __global const uint *restrict srcWords,
    __global float *restrict dstRgba,
    const int width,
    const int height,
    const int packing,
    const int swapEndian) {
  const int x = get_global_id(0);
  const int y = get_global_id(1);
  if (x >= width || y >= height) return;
  const int p = y * width + x;
  uint w = srcWords[p];
  if (swapEndian != 0) w = fbBswap32(w);
  const float inv = 1.0f / 1023.0f;
  uint r, g, b;
  if (packing == 1) {
    r = (w >> 22) & 0x3FFu;
    g = (w >> 12) & 0x3FFu;
    b = (w >> 2) & 0x3FFu;
  } else {
    r = w & 0x3FFu;
    g = (w >> 10) & 0x3FFu;
    b = (w >> 20) & 0x3FFu;
  }
  const int idx = p * 4;
  dstRgba[idx + 0] = (float)r * inv;
  dstRgba[idx + 1] = (float)g * inv;
  dstRgba[idx + 2] = (float)b * inv;
  dstRgba[idx + 3] = 1.0f;
}

static inline uint fbQuant10(float v, __global uint *clipCounts) {
  if (!isfinite(v)) return 0u;
  if (v < 0.0f) {
    atomic_inc(&clipCounts[0]);
    return 0u;
  }
  if (v > 1.0f) {
    atomic_inc(&clipCounts[1]);
    return 1023u;
  }
  return (uint)(v * 1023.0f + 0.5f);
}

__kernel void FadedBalancerCliPackDpx10Kernel(
    __global const float *restrict srcRgba,
    __global uint *restrict dstWords,
    const int width,
    const int height,
    const int packing,
    const int swapEndian,
    __global uint *clipCounts) {
  const int x = get_global_id(0);
  const int y = get_global_id(1);
  if (x >= width || y >= height) return;
  const int p = y * width + x;
  const int idx = p * 4;
  const uint r = fbQuant10(srcRgba[idx + 0], clipCounts);
  const uint g = fbQuant10(srcRgba[idx + 1], clipCounts);
  const uint b = fbQuant10(srcRgba[idx + 2], clipCounts);
  uint w = (packing == 1) ? ((r << 22) | (g << 12) | (b << 2))
                          : ((b << 20) | (g << 10) | r);
  if (swapEndian != 0) w = fbBswap32(w);
  dstWords[p] = w;
}
)FBCLI";

#define FB_CL_FUNCS(X) \
  X(clGetPlatformIDs) X(clGetPlatformInfo) X(clGetDeviceIDs) X(clGetDeviceInfo) \
  X(clCreateContext) X(clReleaseContext) X(clCreateCommandQueue) X(clReleaseCommandQueue) \
  X(clCreateBuffer) X(clReleaseMemObject) X(clCreateProgramWithSource) \
  X(clCreateProgramWithBinary) X(clBuildProgram) X(clGetProgramInfo) \
  X(clGetProgramBuildInfo) X(clReleaseProgram) X(clCreateKernel) X(clReleaseKernel) \
  X(clSetKernelArg) X(clEnqueueNDRangeKernel) X(clEnqueueWriteBuffer) \
  X(clEnqueueReadBuffer) X(clFinish)

struct ClApi {
#define FB_CL_DECL(fn) decltype(&::fn) fn = nullptr;
  FB_CL_FUNCS(FB_CL_DECL)
#undef FB_CL_DECL
  bool load() {
#ifdef _WIN32
    HMODULE m = LoadLibraryW(L"OpenCL.dll");
    if (!m) return false;
    auto sym = [&](const char *n) { return reinterpret_cast<void *>(GetProcAddress(m, n)); };
#elif defined(__APPLE__)
    void *m = dlopen("/System/Library/Frameworks/OpenCL.framework/OpenCL", RTLD_NOW | RTLD_LOCAL);
    if (!m) return false;
    auto sym = [&](const char *n) { return dlsym(m, n); };
#else
    void *m = dlopen("libOpenCL.so.1", RTLD_NOW | RTLD_LOCAL);
    if (!m) m = dlopen("libOpenCL.so", RTLD_NOW | RTLD_LOCAL);
    if (!m) return false;
    auto sym = [&](const char *n) { return dlsym(m, n); };
#endif
#define FB_CL_LOAD(fn) fn = reinterpret_cast<decltype(fn)>(sym(#fn)); if (!fn) return false;
    FB_CL_FUNCS(FB_CL_LOAD)
#undef FB_CL_LOAD
    return true;
  }
};

ClApi *getClApi() {
  static ClApi api;
  static const bool ok = api.load();
  return ok ? &api : nullptr;
}

uint64_t fnv1a64(const std::string &s) {
  uint64_t h = 14695981039346656037ULL;
  for (unsigned char c : s) {
    h ^= c;
    h *= 1099511628211ULL;
  }
  return h;
}

std::string hex64(uint64_t v) {
  char buf[20];
  std::snprintf(buf, sizeof(buf), "%016llx", static_cast<unsigned long long>(v));
  return std::string(buf);
}

std::string getClString(ClApi *c, cl_device_id dev, cl_device_info param) {
  size_t n = 0;
  if (c->clGetDeviceInfo(dev, param, 0, nullptr, &n) != CL_SUCCESS || n == 0) return "";
  std::string s(n, '\0');
  if (c->clGetDeviceInfo(dev, param, n, &s[0], nullptr) != CL_SUCCESS) return "";
  while (!s.empty() && (s.back() == '\0' || s.back() == ' ')) s.pop_back();
  return s;
}

std::string getPlatformString(ClApi *c, cl_platform_id plat, cl_platform_info param) {
  size_t n = 0;
  if (c->clGetPlatformInfo(plat, param, 0, nullptr, &n) != CL_SUCCESS || n == 0) return "";
  std::string s(n, '\0');
  if (c->clGetPlatformInfo(plat, param, n, &s[0], nullptr) != CL_SUCCESS) return "";
  while (!s.empty() && (s.back() == '\0' || s.back() == ' ')) s.pop_back();
  return s;
}

class OpenCLProcessor final : public GpuProcessor {
 public:
  OpenCLProcessor() = default;
  ~OpenCLProcessor() override { release(); }

  bool init(std::string &err) {
    auto t0 = std::chrono::steady_clock::now();
    cl_ = getClApi();
    if (!cl_) {
      err = "OpenCL runtime library (libOpenCL / OpenCL.dll) not found";
      return false;
    }

    cl_uint numPlats = 0;
    if (cl_->clGetPlatformIDs(0, nullptr, &numPlats) != CL_SUCCESS || numPlats == 0) {
      err = "No OpenCL platforms available";
      return false;
    }
    std::vector<cl_platform_id> plats(numPlats);
    if (cl_->clGetPlatformIDs(numPlats, plats.data(), nullptr) != CL_SUCCESS) {
      err = "Failed to query OpenCL platforms";
      return false;
    }

    struct Candidate {
      cl_platform_id plat;
      cl_device_id dev;
      bool discrete;
      cl_ulong memBytes;
      std::string platName;
      std::string devName;
    };
    std::vector<Candidate> gpus;
    for (cl_platform_id p : plats) {
      cl_uint nd = 0;
      if (cl_->clGetDeviceIDs(p, CL_DEVICE_TYPE_GPU, 0, nullptr, &nd) != CL_SUCCESS || nd == 0)
        continue;
      std::vector<cl_device_id> devs(nd);
      if (cl_->clGetDeviceIDs(p, CL_DEVICE_TYPE_GPU, nd, devs.data(), nullptr) != CL_SUCCESS)
        continue;
      std::string pn = getPlatformString(cl_, p, CL_PLATFORM_NAME);
      for (cl_device_id d : devs) {
        cl_bool avail = CL_FALSE;
        cl_bool compiler = CL_FALSE;
        cl_->clGetDeviceInfo(d, CL_DEVICE_AVAILABLE, sizeof(avail), &avail, nullptr);
        cl_->clGetDeviceInfo(d, CL_DEVICE_COMPILER_AVAILABLE, sizeof(compiler), &compiler, nullptr);
        if (!avail || !compiler) continue;
        cl_ulong mem = 0;
        cl_bool unified = CL_FALSE;
        cl_->clGetDeviceInfo(d, CL_DEVICE_GLOBAL_MEM_SIZE, sizeof(mem), &mem, nullptr);
        cl_->clGetDeviceInfo(d, CL_DEVICE_HOST_UNIFIED_MEMORY, sizeof(unified), &unified, nullptr);
        gpus.push_back({p, d, unified == CL_FALSE, mem, pn, getClString(cl_, d, CL_DEVICE_NAME)});
      }
    }
    if (gpus.empty()) {
      err = "No OpenCL GPU devices found";
      return false;
    }

    size_t chosenIdx = 0;
    if (const char *env = std::getenv("FB_OPENCL_DEVICE"); env && *env) {
      long idx = std::strtol(env, nullptr, 10);
      if (idx >= 0 && static_cast<size_t>(idx) < gpus.size()) {
        chosenIdx = static_cast<size_t>(idx);
      }
    } else {
      // Discrete GPU first, then largest global memory.
      for (size_t i = 1; i < gpus.size(); ++i) {
        auto key = [](const Candidate &c) { return std::make_pair(c.discrete ? 1 : 0, c.memBytes); };
        if (key(gpus[i]) > key(gpus[chosenIdx])) chosenIdx = i;
      }
    }

    const Candidate &chosen = gpus[chosenIdx];
    device_ = chosen.dev;
    std::string driver = getClString(cl_, device_, CL_DRIVER_VERSION);

    cl_int status = CL_SUCCESS;
    context_ = cl_->clCreateContext(nullptr, 1, &device_, nullptr, nullptr, &status);
    if (status != CL_SUCCESS || !context_) {
      err = "Failed to create OpenCL context (error " + std::to_string(status) + ")";
      release();
      return false;
    }
    queue_ = cl_->clCreateCommandQueue(context_, device_, 0, &status);
    if (status != CL_SUCCESS || !queue_) {
      err = "Failed to create OpenCL command queue (error " + std::to_string(status) + ")";
      release();
      return false;
    }

    std::string fullSrc = std::string(kFadedBalancerOpenCLSource) + kCliCompanionOpenCL;
    const char *buildOpts = "-cl-std=CL1.2";

    // Try binary cache for instant startup on repeated invocations.
    std::string cacheFile;
    std::string cacheDir = fbfs::userCacheDir();
    if (!cacheDir.empty()) {
      std::string keyStr = std::string(kFadedBalancerOpenCLSourceSha256) + "|" +
                           hex64(fnv1a64(kCliCompanionOpenCL)) + "|" +
                           chosen.platName + "|" + chosen.devName + "|" + driver + "|" + buildOpts;
      cacheFile = fbfs::joinPath(cacheDir, "ocl-" + hex64(fnv1a64(keyStr)) + ".bin");
    }

    bool builtFromCache = false;
    if (!cacheFile.empty() && fbfs::isRegularFile(cacheFile)) {
      std::vector<uint8_t> bin;
      std::string rerr;
      if (fbio::readAllBytes(cacheFile, bin, rerr) && !bin.empty()) {
        size_t binSize = bin.size();
        const unsigned char *binPtr = bin.data();
        cl_int binStatus = CL_SUCCESS;
        program_ = cl_->clCreateProgramWithBinary(context_, 1, &device_, &binSize, &binPtr,
                                                  &binStatus, &status);
        if (status == CL_SUCCESS && binStatus == CL_SUCCESS && program_) {
          if (cl_->clBuildProgram(program_, 1, &device_, buildOpts, nullptr, nullptr) == CL_SUCCESS) {
            builtFromCache = true;
          } else {
            cl_->clReleaseProgram(program_);
            program_ = nullptr;
          }
        } else if (program_) {
          cl_->clReleaseProgram(program_);
          program_ = nullptr;
        }
      }
    }

    if (!builtFromCache) {
      const char *srcPtr = fullSrc.c_str();
      const size_t srcLen = fullSrc.size();
      program_ = cl_->clCreateProgramWithSource(context_, 1, &srcPtr, &srcLen, &status);
      if (status != CL_SUCCESS || !program_) {
        err = "Failed to create OpenCL program (error " + std::to_string(status) + ")";
        release();
        return false;
      }
      status = cl_->clBuildProgram(program_, 1, &device_, buildOpts, nullptr, nullptr);
      if (status != CL_SUCCESS) {
        size_t logSize = 0;
        cl_->clGetProgramBuildInfo(program_, device_, CL_PROGRAM_BUILD_LOG, 0, nullptr, &logSize);
        std::string log(logSize, '\0');
        if (logSize > 0) {
          cl_->clGetProgramBuildInfo(program_, device_, CL_PROGRAM_BUILD_LOG, logSize, &log[0], nullptr);
        }
        err = "OpenCL program build failed (" + std::to_string(status) + "): " + log.substr(0, 1500);
        release();
        return false;
      }
      // Best-effort save binary cache.
      if (!cacheFile.empty() && fbfs::createDirectories(cacheDir)) {
        size_t binSize = 0;
        if (cl_->clGetProgramInfo(program_, CL_PROGRAM_BINARY_SIZES, sizeof(binSize), &binSize, nullptr) == CL_SUCCESS &&
            binSize > 0 && binSize < (64u << 20)) {
          std::vector<unsigned char> bin(binSize);
          unsigned char *ptrs[1] = {bin.data()};
          if (cl_->clGetProgramInfo(program_, CL_PROGRAM_BINARIES, sizeof(ptrs), ptrs, nullptr) == CL_SUCCESS) {
            std::string werr;
            fbio::writeFileAtomic(cacheFile, bin.data(), bin.size(), nullptr, 0, nullptr, 0, werr);
          }
        }
      }
    }

    kernelMain_ = cl_->clCreateKernel(program_, "FadedBalancerKernel", &status);
    if (status != CL_SUCCESS || !kernelMain_) {
      err = "Failed to create OpenCL FadedBalancerKernel (error " + std::to_string(status) + ")";
      release();
      return false;
    }
    kernelLuma_ = cl_->clCreateKernel(program_, "FadedBalancerCliLumaPrepKernel", &status);
    kernelUnpack10_ = cl_->clCreateKernel(program_, "FadedBalancerCliUnpackDpx10Kernel", &status);
    kernelPack10_ = cl_->clCreateKernel(program_, "FadedBalancerCliPackDpx10Kernel", &status);
    if (!kernelLuma_ || !kernelUnpack10_ || !kernelPack10_) {
      err = "Failed to create OpenCL CLI companion kernels";
      release();
      return false;
    }

    bufParams_ = cl_->clCreateBuffer(context_, CL_MEM_READ_ONLY, sizeof(CliKernelParams), nullptr, &status);
    bufClips_ = cl_->clCreateBuffer(context_, CL_MEM_READ_WRITE, sizeof(cl_uint) * 2, nullptr, &status);
    if (status != CL_SUCCESS || !bufParams_ || !bufClips_) {
      err = "Failed to allocate OpenCL parameter buffers";
      release();
      return false;
    }

    info_.selected = "opencl";
    info_.device = chosen.devName;
    info_.platform = chosen.platName;
    info_.cacheHit = builtFromCache;
    info_.initSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    return true;
  }

  const BackendInfo &info() const override { return info_; }
  bool supportsDirectDpx10() const override { return true; }

  bool processRgbaFloat(int width, int height, const float *inputRgba, float *outputRgba,
                        const CliKernelParams &params, const CliLumaPrepParams &lumaPrep,
                        std::string &err) override {
    std::lock_guard<std::mutex> lk(mu_);
    const size_t nPix = static_cast<size_t>(width) * static_cast<size_t>(height);
    const size_t rgbaBytes = nPix * 4 * sizeof(float);
    if (!ensureFloatBuffers(rgbaBytes, err)) return false;
    if (!uploadParams(params, err)) return false;

    cl_int status = cl_->clEnqueueWriteBuffer(queue_, bufIn_, CL_FALSE, 0, rgbaBytes, inputRgba,
                                              0, nullptr, nullptr);
    if (status != CL_SUCCESS) {
      err = "OpenCL H2D upload failed (" + std::to_string(status) + ")";
      return false;
    }
    if (!enqueueMainAndLuma(width, height, lumaPrep, err)) return false;

    status = cl_->clEnqueueReadBuffer(queue_, bufOut_, CL_TRUE, 0, rgbaBytes, outputRgba,
                                      0, nullptr, nullptr);
    if (status != CL_SUCCESS) {
      err = "OpenCL D2H readback failed (" + std::to_string(status) + ")";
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
    const size_t rgbaBytes = nPix * 4 * sizeof(float);
    const size_t wordsBytes = nPix * sizeof(uint32_t);
    if (!ensureFloatBuffers(rgbaBytes, err)) return false;
    if (!ensureWordsBuffers(wordsBytes, err)) return false;
    if (!uploadParams(params, err)) return false;

    const cl_int swapEndian = (bigEndian == fbio::hostIsLittleEndian()) ? 1 : 0;
    const cl_int packArg = packing;
    const cl_uint zeroClips[2] = {0u, 0u};

    cl_int status = cl_->clEnqueueWriteBuffer(queue_, bufWordsIn_, CL_FALSE, 0, wordsBytes,
                                              srcWords, 0, nullptr, nullptr);
    status |= cl_->clEnqueueWriteBuffer(queue_, bufClips_, CL_FALSE, 0, sizeof(zeroClips),
                                        zeroClips, 0, nullptr, nullptr);

    // 1. Unpack 10-bit DPX words -> float4 bufIn_
    status |= cl_->clSetKernelArg(kernelUnpack10_, 0, sizeof(bufWordsIn_), &bufWordsIn_);
    status |= cl_->clSetKernelArg(kernelUnpack10_, 1, sizeof(bufIn_), &bufIn_);
    status |= cl_->clSetKernelArg(kernelUnpack10_, 2, sizeof(width), &width);
    status |= cl_->clSetKernelArg(kernelUnpack10_, 3, sizeof(height), &height);
    status |= cl_->clSetKernelArg(kernelUnpack10_, 4, sizeof(packArg), &packArg);
    status |= cl_->clSetKernelArg(kernelUnpack10_, 5, sizeof(swapEndian), &swapEndian);

    size_t local[2] = {16, 16};
    size_t global[2] = {((static_cast<size_t>(width) + 15) / 16) * 16,
                        ((static_cast<size_t>(height) + 15) / 16) * 16};
    status |= cl_->clEnqueueNDRangeKernel(queue_, kernelUnpack10_, 2, nullptr, global, local,
                                          0, nullptr, nullptr);
    if (status != CL_SUCCESS) {
      err = "OpenCL 10-bit DPX unpack failed (" + std::to_string(status) + ")";
      return false;
    }

    // 2. Run exact OFX FadedBalancerKernel + optional CLI LumaPrep
    if (!enqueueMainAndLuma(width, height, lumaPrep, err)) return false;

    // 3. Pack float4 bufOut_ -> 10-bit DPX words
    status = cl_->clSetKernelArg(kernelPack10_, 0, sizeof(bufOut_), &bufOut_);
    status |= cl_->clSetKernelArg(kernelPack10_, 1, sizeof(bufWordsOut_), &bufWordsOut_);
    status |= cl_->clSetKernelArg(kernelPack10_, 2, sizeof(width), &width);
    status |= cl_->clSetKernelArg(kernelPack10_, 3, sizeof(height), &height);
    status |= cl_->clSetKernelArg(kernelPack10_, 4, sizeof(packArg), &packArg);
    status |= cl_->clSetKernelArg(kernelPack10_, 5, sizeof(swapEndian), &swapEndian);
    status |= cl_->clSetKernelArg(kernelPack10_, 6, sizeof(bufClips_), &bufClips_);
    status |= cl_->clEnqueueNDRangeKernel(queue_, kernelPack10_, 2, nullptr, global, local,
                                          0, nullptr, nullptr);

    cl_uint outClips[2] = {0u, 0u};
    status |= cl_->clEnqueueReadBuffer(queue_, bufWordsOut_, CL_FALSE, 0, wordsBytes, dstWords,
                                       0, nullptr, nullptr);
    status |= cl_->clEnqueueReadBuffer(queue_, bufClips_, CL_TRUE, 0, sizeof(outClips), outClips,
                                       0, nullptr, nullptr);
    if (status != CL_SUCCESS) {
      err = "OpenCL 10-bit DPX pack/readback failed (" + std::to_string(status) + ")";
      return false;
    }
    if (qs) {
      qs->clippedLow += outClips[0];
      qs->clippedHigh += outClips[1];
    }
    return true;
  }

 private:
  bool ensureFloatBuffers(size_t bytes, std::string &err) {
    if (bytes <= floatCap_ && bufIn_ && bufOut_) return true;
    if (bufIn_) { cl_->clReleaseMemObject(bufIn_); bufIn_ = nullptr; }
    if (bufOut_) { cl_->clReleaseMemObject(bufOut_); bufOut_ = nullptr; }
    cl_int s1 = CL_SUCCESS, s2 = CL_SUCCESS;
    bufIn_ = cl_->clCreateBuffer(context_, CL_MEM_READ_WRITE, bytes, nullptr, &s1);
    bufOut_ = cl_->clCreateBuffer(context_, CL_MEM_READ_WRITE, bytes, nullptr, &s2);
    if (s1 != CL_SUCCESS || s2 != CL_SUCCESS || !bufIn_ || !bufOut_) {
      err = "OpenCL failed to allocate float frame buffers (" + std::to_string(bytes) + " bytes)";
      return false;
    }
    floatCap_ = bytes;
    return true;
  }

  bool ensureWordsBuffers(size_t bytes, std::string &err) {
    if (bytes <= wordsCap_ && bufWordsIn_ && bufWordsOut_) return true;
    if (bufWordsIn_) { cl_->clReleaseMemObject(bufWordsIn_); bufWordsIn_ = nullptr; }
    if (bufWordsOut_) { cl_->clReleaseMemObject(bufWordsOut_); bufWordsOut_ = nullptr; }
    cl_int s1 = CL_SUCCESS, s2 = CL_SUCCESS;
    bufWordsIn_ = cl_->clCreateBuffer(context_, CL_MEM_READ_ONLY, bytes, nullptr, &s1);
    bufWordsOut_ = cl_->clCreateBuffer(context_, CL_MEM_WRITE_ONLY, bytes, nullptr, &s2);
    if (s1 != CL_SUCCESS || s2 != CL_SUCCESS || !bufWordsIn_ || !bufWordsOut_) {
      err = "OpenCL failed to allocate DPX word buffers (" + std::to_string(bytes) + " bytes)";
      return false;
    }
    wordsCap_ = bytes;
    return true;
  }

  bool uploadParams(const CliKernelParams &params, std::string &err) {
    if (paramsUploaded_ && std::memcmp(&cachedParams_, &params, sizeof(params)) == 0) return true;
    cl_int status = cl_->clEnqueueWriteBuffer(queue_, bufParams_, CL_FALSE, 0, sizeof(params),
                                              &params, 0, nullptr, nullptr);
    if (status != CL_SUCCESS) {
      err = "OpenCL params upload failed (" + std::to_string(status) + ")";
      return false;
    }
    cachedParams_ = params;
    paramsUploaded_ = true;
    return true;
  }

  bool enqueueMainAndLuma(int width, int height, const CliLumaPrepParams &lumaPrep,
                          std::string &err) {
    size_t local[2] = {16, 16};
    size_t global[2] = {((static_cast<size_t>(width) + 15) / 16) * 16,
                        ((static_cast<size_t>(height) + 15) / 16) * 16};

    cl_int status = cl_->clSetKernelArg(kernelMain_, 0, sizeof(bufIn_), &bufIn_);
    status |= cl_->clSetKernelArg(kernelMain_, 1, sizeof(bufOut_), &bufOut_);
    status |= cl_->clSetKernelArg(kernelMain_, 2, sizeof(width), &width);
    status |= cl_->clSetKernelArg(kernelMain_, 3, sizeof(height), &height);
    status |= cl_->clSetKernelArg(kernelMain_, 4, sizeof(bufParams_), &bufParams_);
    status |= cl_->clEnqueueNDRangeKernel(queue_, kernelMain_, 2, nullptr, global, local,
                                          0, nullptr, nullptr);
    if (status != CL_SUCCESS) {
      err = "OpenCL FadedBalancerKernel enqueue failed (" + std::to_string(status) + ")";
      return false;
    }

    if (!lumaPrep.isIdentity()) {
      status = cl_->clSetKernelArg(kernelLuma_, 0, sizeof(bufOut_), &bufOut_);
      status |= cl_->clSetKernelArg(kernelLuma_, 1, sizeof(width), &width);
      status |= cl_->clSetKernelArg(kernelLuma_, 2, sizeof(height), &height);
      status |= cl_->clSetKernelArg(kernelLuma_, 3, sizeof(lumaPrep), &lumaPrep);
      status |= cl_->clEnqueueNDRangeKernel(queue_, kernelLuma_, 2, nullptr, global, local,
                                            0, nullptr, nullptr);
      if (status != CL_SUCCESS) {
        err = "OpenCL LumaPrep kernel enqueue failed (" + std::to_string(status) + ")";
        return false;
      }
    }
    return true;
  }

  void release() {
    if (!cl_) return;
    if (bufWordsOut_) cl_->clReleaseMemObject(bufWordsOut_);
    if (bufWordsIn_) cl_->clReleaseMemObject(bufWordsIn_);
    if (bufClips_) cl_->clReleaseMemObject(bufClips_);
    if (bufParams_) cl_->clReleaseMemObject(bufParams_);
    if (bufOut_) cl_->clReleaseMemObject(bufOut_);
    if (bufIn_) cl_->clReleaseMemObject(bufIn_);
    if (kernelPack10_) cl_->clReleaseKernel(kernelPack10_);
    if (kernelUnpack10_) cl_->clReleaseKernel(kernelUnpack10_);
    if (kernelLuma_) cl_->clReleaseKernel(kernelLuma_);
    if (kernelMain_) cl_->clReleaseKernel(kernelMain_);
    if (program_) cl_->clReleaseProgram(program_);
    if (queue_) cl_->clReleaseCommandQueue(queue_);
    if (context_) cl_->clReleaseContext(context_);
    bufWordsOut_ = bufWordsIn_ = bufClips_ = bufParams_ = bufOut_ = bufIn_ = nullptr;
    kernelPack10_ = kernelUnpack10_ = kernelLuma_ = kernelMain_ = nullptr;
    program_ = nullptr;
    queue_ = nullptr;
    context_ = nullptr;
  }

  ClApi *cl_ = nullptr;
  cl_device_id device_ = nullptr;
  cl_context context_ = nullptr;
  cl_command_queue queue_ = nullptr;
  cl_program program_ = nullptr;
  cl_kernel kernelMain_ = nullptr;
  cl_kernel kernelLuma_ = nullptr;
  cl_kernel kernelUnpack10_ = nullptr;
  cl_kernel kernelPack10_ = nullptr;
  cl_mem bufIn_ = nullptr;
  cl_mem bufOut_ = nullptr;
  cl_mem bufParams_ = nullptr;
  cl_mem bufClips_ = nullptr;
  cl_mem bufWordsIn_ = nullptr;
  cl_mem bufWordsOut_ = nullptr;
  size_t floatCap_ = 0;
  size_t wordsCap_ = 0;
  bool paramsUploaded_ = false;
  CliKernelParams cachedParams_{};
  BackendInfo info_;
  std::mutex mu_;
};

}  // namespace

std::unique_ptr<GpuProcessor> createOpenCLProcessor(std::string &err) {
  auto proc = std::make_unique<OpenCLProcessor>();
  if (!proc->init(err)) return nullptr;
  return proc;
}
#else
std::unique_ptr<GpuProcessor> createOpenCLProcessor(std::string &err) {
  err = "OpenCL support was not compiled into this binary";
  return nullptr;
}
#endif

std::vector<std::string> probeAvailableBackends() {
  std::vector<std::string> avail;
#if defined(WITH_METAL) && defined(__APPLE__)
  {
    std::string e;
    if (createMetalProcessor(e)) avail.push_back("metal");
  }
#endif
#ifdef WITH_CUDA
  {
    std::string e;
    if (createCUDAProcessor(e)) avail.push_back("cuda");
  }
#endif
#ifdef FB_CLI_WITH_OPENCL_EMBEDDED
  if (ClApi *cl = getClApi()) {
    cl_uint nPlats = 0;
    if (cl->clGetPlatformIDs(0, nullptr, &nPlats) == CL_SUCCESS && nPlats > 0) {
      std::vector<cl_platform_id> plats(nPlats);
      if (cl->clGetPlatformIDs(nPlats, plats.data(), nullptr) == CL_SUCCESS) {
        for (cl_platform_id p : plats) {
          cl_uint nd = 0;
          if (cl->clGetDeviceIDs(p, CL_DEVICE_TYPE_GPU, 0, nullptr, &nd) == CL_SUCCESS && nd > 0) {
            avail.push_back("opencl");
            break;
          }
        }
      }
    }
  }
#endif
  avail.push_back("cpu");
  return avail;
}

std::unique_ptr<GpuProcessor> createGpuProcessor(const std::string &requestedBackend,
                                                 BackendInfo &outInfo, std::string &err) {
  outInfo = BackendInfo{};
  outInfo.requested = requestedBackend;

  if (requestedBackend == "cpu") {
    outInfo.selected = "cpu";
    outInfo.device = "CPU";
    return nullptr;
  }

  auto tryBackend = [&](const std::string &name, std::string &berr) -> std::unique_ptr<GpuProcessor> {
    if (name == "opencl") return createOpenCLProcessor(berr);
#ifdef WITH_CUDA
    if (name == "cuda") return createCUDAProcessor(berr);
#else
    if (name == "cuda") { berr = "CUDA backend not compiled into this binary"; return nullptr; }
#endif
#if defined(WITH_METAL) && defined(__APPLE__)
    if (name == "metal") return createMetalProcessor(berr);
#else
    if (name == "metal") { berr = "Metal backend is only available on macOS"; return nullptr; }
#endif
    berr = "Unknown backend: " + name;
    return nullptr;
  };

  if (requestedBackend != "auto") {
    auto proc = tryBackend(requestedBackend, err);
    if (!proc) return nullptr;
    outInfo = proc->info();
    outInfo.requested = requestedBackend;
    return proc;
  }

  // Auto order: Metal (macOS) / CUDA (NVIDIA) -> OpenCL (AMD/Intel/NVIDIA) -> CPU fallback.
  std::vector<std::string> order;
#if defined(WITH_METAL) && defined(__APPLE__)
  order.push_back("metal");
#endif
#ifdef WITH_CUDA
  order.push_back("cuda");
#endif
#ifdef FB_CLI_WITH_OPENCL_EMBEDDED
  order.push_back("opencl");
#endif

  std::string reasons;
  for (const std::string &b : order) {
    std::string berr;
    if (auto proc = tryBackend(b, berr)) {
      outInfo = proc->info();
      outInfo.requested = "auto";
      return proc;
    }
    if (!reasons.empty()) reasons += "; ";
    reasons += b + ": " + berr;
  }

  outInfo.selected = "cpu";
  outInfo.device = "CPU";
  outInfo.fallback = true;
  outInfo.fallbackReason = reasons.empty() ? "No GPU backend compiled" : reasons;
  return nullptr;
}

}  // namespace fbcli

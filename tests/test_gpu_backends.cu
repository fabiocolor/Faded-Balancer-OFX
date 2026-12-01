#include <CL/cl.h>
#include <cuda_runtime.h>

#include <cmath>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

#include "FadedBalancerCUDA.h"

struct OpenCLParams {
  cl_int rangeRecoveryMode, rangeRecoveryReference;
  cl_float rangeRecoveryDarkR, rangeRecoveryDarkG, rangeRecoveryDarkB;
  cl_float rangeRecoveryBrightR, rangeRecoveryBrightG, rangeRecoveryBrightB;
  cl_float rangeRecoveryStrength, rangeRecoveryMaxGain;
  cl_float fadeCorrection;
  cl_float globalOffset, globalShadows, globalMidtones, globalHighlights;
  cl_float redOffset, redShadows, redMidtones, redHighlights;
  cl_float greenOffset, greenShadows, greenMidtones, greenHighlights;
  cl_float blueOffset, blueShadows, blueMidtones, blueHighlights;
  cl_int preset, preserveLuminance;
  cl_float redOutGreenIn, redOutBlueIn, greenOutRedIn;
  cl_float greenOutBlueIn, blueOutRedIn, blueOutGreenIn;
  cl_int redDarkenWith, redLightenWith, greenDarkenWith, greenLightenWith;
  cl_int blueDarkenWith, blueLightenWith;
  cl_int copyRedSource, copyGreenSource, copyBlueSource;
  cl_int channelRemovalMode, channelIsolation;
  cl_float mixingShadowsStrength, mixingHighlightsStrength, donorLuminanceAdjust;
  cl_int outputToCineon;
  cl_float gain;
  // v1.8 fields
  cl_int workflowMode, exactSourceLuma;
  cl_float autoUnfadeStrength, castNeutrality, dyeRecoveryAmount, shadowNoiseGuard;
  cl_float densityBaseR, densityBaseG, densityBaseB;
  cl_float densityGainR, densityGainG, densityGainB;
  cl_float densityGammaR, densityGammaG, densityGammaB;
  cl_float densityAnchorR, densityAnchorG, densityAnchorB;
  cl_float densityCrosstalk;
  cl_float dyeHealthR, dyeHealthG, dyeHealthB;
  cl_float splitWipePos;
  NeutralEndpoints balance;
  ToneBalance tone;
  ReferenceMatch reference;
};

static ReferenceMatch fixtureMatch() {
  ReferenceMatch match{};
  match.mix = .85f;
  match.palette = .35f;
  match.scaleRed = 1.2f;
  match.scaleBlue = .8f;
  match.offsetRed = .035f;
  match.offsetBlue = -.025f;
  match.count = 3;
  // {red, blue, luma, deltaRed, deltaBlue, invTwoVariance, invTwoVarLuma,
  //  strength, protect}
  match.patches[0] = {-.17f,.23f,-1.2f,.18f,-.09f,100.f,1.0204f,1.f,0};
  match.patches[1] = {-.14f,.24f,-1.6f,.08f,-.01f,80.f,.5f,.7f,0};
  match.patches[2] = {0.f,0.f,-1.f,0.f,0.f,25.f,1.0204f,.8f,1};
  match.hueOn = 1;
  for (int s = 0; s < 12; ++s) {
    match.hueRot[s] = (s % 2 == 0 ? 0.14f : -0.09f) * (1.0f - 0.04f * s);
    match.hueSat[s] = 1.0f + 0.03f * (s - 5);
  }
  return match;
}

static bool closeEnough(float actual, float expected) {
  return std::fabs(actual - expected) <= 1.0e-5f;
}

static bool verify(const char *backend, const std::vector<float> &input,
                   const std::vector<float> &output) {
  for (size_t pixel = 0; pixel < input.size() / 4; ++pixel) {
    const size_t i = pixel * 4;
    const float y = .2126f*input[i] + .7152f*input[i+1] + .0722f*input[i+2];
    const auto match = fixtureMatch();
    const auto rgb = applyReferenceMatch(&match,input[i],input[i+2],y,input[i],input[i+1],input[i+2],input[i]+.1f,input[i+1],input[i+2]);
    const float expected[4] = {rgb.r,rgb.g,rgb.b,input[i+3]};
    for (size_t channel = 0; channel < 4; ++channel) {
      if (!closeEnough(output[i + channel], expected[channel])) {
        std::cerr << backend << " mismatch at pixel " << pixel << ", channel "
                  << channel << ": expected " << expected[channel] << ", got "
                  << output[i + channel] << '\n';
        return false;
      }
    }
  }
  return true;
}

static bool g_toneOn = false;
template <typename P> static void applyToneFixture(P &p) {
  if (!g_toneOn) return;
  p.tone.on = 1;
  p.tone.white = 0.10f;
  p.tone.black = 1.60f;
  p.tone.limit = 3.0f;
  const float warm[5] = {-4.0f, -12.0f, -20.0f, -28.0f, -35.0f};
  const float tint[5] = {1.0f, -3.0f, -6.0f, -8.0f, -10.0f};
  for (int j = 0; j < 5; ++j) { p.tone.warm[j] = warm[j]; p.tone.tint[j] = tint[j]; }
}

static OpenCLParams neutralParams() {
  OpenCLParams p{};
  p.rangeRecoveryBrightR = p.rangeRecoveryBrightG = p.rangeRecoveryBrightB = 1.0f;
  p.rangeRecoveryStrength = 1.0f;
  p.rangeRecoveryMaxGain = 4.0f;
  p.globalMidtones = p.globalHighlights = 1.0f;
  p.redOffset = 0.1f;
  p.redMidtones = p.redHighlights = 1.0f;
  p.greenMidtones = p.greenHighlights = 1.0f;
  p.blueMidtones = p.blueHighlights = 1.0f;
  p.mixingShadowsStrength = p.mixingHighlightsStrength = 1.0f;
  p.donorLuminanceAdjust = p.gain = 1.0f;
  p.autoUnfadeStrength = 1.0f;
  p.castNeutrality = 1.0f;
  p.dyeRecoveryAmount = 1.0f;
  p.shadowNoiseGuard = 0.50f;
  p.densityGainR = p.densityGainG = p.densityGainB = 1.0f;
  p.densityGammaR = p.densityGammaG = p.densityGammaB = 1.0f;
  p.densityAnchorR = p.densityAnchorG = p.densityAnchorB = 0.15f;
  p.dyeHealthR = p.dyeHealthG = p.dyeHealthB = 1.0f;
  p.splitWipePos = 0.5f;
  p.reference = fixtureMatch();
  applyToneFixture(p);
  return p;
}

static FadedBalancerCUDAParams neutralCUDAParams() {
  FadedBalancerCUDAParams p{};
  p.rangeRecoveryBrightR = p.rangeRecoveryBrightG = p.rangeRecoveryBrightB = 1.0f;
  p.rangeRecoveryStrength = 1.0f;
  p.rangeRecoveryMaxGain = 4.0f;
  p.globalMidtones = p.globalHighlights = 1.0f;
  p.redOffset = 0.1f;
  p.redMidtones = p.redHighlights = 1.0f;
  p.greenMidtones = p.greenHighlights = 1.0f;
  p.blueMidtones = p.blueHighlights = 1.0f;
  p.mixingShadowsStrength = p.mixingHighlightsStrength = 1.0f;
  p.donorLuminanceAdjust = p.gain = 1.0f;
  p.autoUnfadeStrength = 1.0f;
  p.castNeutrality = 1.0f;
  p.dyeRecoveryAmount = 1.0f;
  p.shadowNoiseGuard = 0.50f;
  p.densityGainR = p.densityGainG = p.densityGainB = 1.0f;
  p.densityGammaR = p.densityGammaG = p.densityGammaB = 1.0f;
  p.densityAnchorR = p.densityAnchorG = p.densityAnchorB = 0.15f;
  p.dyeHealthR = p.dyeHealthG = p.dyeHealthB = 1.0f;
  p.splitWipePos = 0.5f;
  p.reference = fixtureMatch();
  applyToneFixture(p);
  return p;
}

static bool runCUDA(const std::vector<float> &input, std::vector<float> &output,
                    int width, int height) {
  int deviceIndex = 0;
  cudaDeviceProp properties{};
  if (cudaGetDevice(&deviceIndex) != cudaSuccess ||
      cudaGetDeviceProperties(&properties, deviceIndex) != cudaSuccess) {
    std::cerr << "Unable to identify the CUDA device\n";
    return false;
  }
  std::cout << "CUDA device: " << properties.name << " (sm_"
            << properties.major << properties.minor << ")\n";
  float *deviceInput = nullptr;
  float *deviceOutput = nullptr;
  cudaStream_t stream = nullptr;
  const size_t bytes = input.size() * sizeof(float);
  if (cudaStreamCreate(&stream) != cudaSuccess ||
      cudaMalloc(&deviceInput, bytes) != cudaSuccess ||
      cudaMalloc(&deviceOutput, bytes) != cudaSuccess ||
      cudaMemcpyAsync(deviceInput, input.data(), bytes, cudaMemcpyHostToDevice,
                      stream) != cudaSuccess) {
    std::cerr << "CUDA setup failed: " << cudaGetErrorString(cudaGetLastError()) << '\n';
    return false;
  }
  const FadedBalancerCUDAParams params = neutralCUDAParams();
  const cudaError_t status = RunCUDAKernel(
      stream, width, height, &params, deviceInput, deviceOutput);
  bool ok = status == cudaSuccess &&
            cudaMemcpyAsync(output.data(), deviceOutput, bytes,
                            cudaMemcpyDeviceToHost, stream) == cudaSuccess &&
            cudaStreamSynchronize(stream) == cudaSuccess;
  if (!ok) std::cerr << "CUDA execution failed: " << cudaGetErrorString(cudaGetLastError()) << '\n';
  cudaFree(deviceOutput);
  cudaFree(deviceInput);
  cudaStreamDestroy(stream);
  return ok;
}

static bool runOpenCL(const std::string &kernelPath,
                      const std::vector<float> &input,
                      std::vector<float> &output, int width, int height) {
  cl_int err = CL_SUCCESS;
  cl_uint platformCount = 0;
  clGetPlatformIDs(0, nullptr, &platformCount);
  std::vector<cl_platform_id> platforms(platformCount);
  clGetPlatformIDs(platformCount, platforms.data(), nullptr);
  cl_device_id device = nullptr;
  for (cl_platform_id platform : platforms) {
    if (clGetDeviceIDs(platform, CL_DEVICE_TYPE_GPU, 1, &device, nullptr) == CL_SUCCESS)
      break;
  }
  if (!device) {
    std::cerr << "No OpenCL GPU device found\n";
    return false;
  }
  size_t deviceNameSize = 0;
  clGetDeviceInfo(device, CL_DEVICE_NAME, 0, nullptr, &deviceNameSize);
  std::vector<char> deviceName(deviceNameSize + 1, '\0');
  clGetDeviceInfo(device, CL_DEVICE_NAME, deviceNameSize, deviceName.data(), nullptr);
  std::cout << "OpenCL device: " << deviceName.data() << '\n';
  cl_context context = clCreateContext(nullptr, 1, &device, nullptr, nullptr, &err);
  cl_command_queue queue = clCreateCommandQueue(context, device, 0, &err);
  std::ifstream file(kernelPath);
  const std::string source((std::istreambuf_iterator<char>(file)),
                           std::istreambuf_iterator<char>());
  const char *sourcePtr = source.c_str();
  const size_t sourceSize = source.size();
  cl_program program = clCreateProgramWithSource(context, 1, &sourcePtr, &sourceSize, &err);
  err = clBuildProgram(program, 1, &device, "-cl-std=CL1.2", nullptr, nullptr);
  if (err != CL_SUCCESS) {
    size_t size = 0;
    clGetProgramBuildInfo(program, device, CL_PROGRAM_BUILD_LOG, 0, nullptr, &size);
    std::vector<char> log(size + 1);
    clGetProgramBuildInfo(program, device, CL_PROGRAM_BUILD_LOG, size, log.data(), nullptr);
    std::cerr << "OpenCL build failed:\n" << log.data() << '\n';
    return false;
  }
  cl_kernel kernel = clCreateKernel(program, "FadedBalancerKernel", &err);
  const size_t bytes = input.size() * sizeof(float);
  cl_mem in = clCreateBuffer(context, CL_MEM_READ_ONLY | CL_MEM_COPY_HOST_PTR,
                             bytes, const_cast<float *>(input.data()), &err);
  cl_mem out = clCreateBuffer(context, CL_MEM_WRITE_ONLY, bytes, nullptr, &err);
  OpenCLParams params = neutralParams();
  cl_mem paramsBuffer = clCreateBuffer(context, CL_MEM_READ_ONLY | CL_MEM_COPY_HOST_PTR,
                                        sizeof(params), &params, &err);
  err = clSetKernelArg(kernel, 0, sizeof(in), &in);
  err |= clSetKernelArg(kernel, 1, sizeof(out), &out);
  err |= clSetKernelArg(kernel, 2, sizeof(width), &width);
  err |= clSetKernelArg(kernel, 3, sizeof(height), &height);
  err |= clSetKernelArg(kernel, 4, sizeof(paramsBuffer), &paramsBuffer);
  const size_t workSize[2] = {static_cast<size_t>(width), static_cast<size_t>(height)};
  err |= clEnqueueNDRangeKernel(queue, kernel, 2, nullptr, workSize, nullptr, 0,
                                nullptr, nullptr);
  err |= clEnqueueReadBuffer(queue, out, CL_TRUE, 0, bytes, output.data(), 0,
                             nullptr, nullptr);
  const bool ok = err == CL_SUCCESS;
  if (!ok) std::cerr << "OpenCL execution failed with status " << err << '\n';
  clReleaseMemObject(paramsBuffer);
  clReleaseMemObject(out);
  clReleaseMemObject(in);
  clReleaseKernel(kernel);
  clReleaseProgram(program);
  clReleaseCommandQueue(queue);
  clReleaseContext(context);
  return ok;
}

int main(int argc, char **argv) {
  if (argc != 2) {
    std::cerr << "usage: test_gpu_backends <FadedBalancerOpenCL.cl>\n";
    return 2;
  }
  const int width = 4;
  const int height = 1;
  const std::vector<float> input = {
      0.2f, 0.4f, 0.6f, 1.0f, -0.2f, 0.1f, 1.4f, 0.5f,
      0.0f, 0.5f, 0.9f, 0.0f, 1.2f, 0.3f, -0.1f, 1.0f};
  std::vector<float> cudaOutput(input.size());
  std::vector<float> openclOutput(input.size());
  const bool cudaOk = runCUDA(input, cudaOutput, width, height) &&
                      verify("CUDA", input, cudaOutput);
  const bool openclOk = runOpenCL(argv[1], input, openclOutput, width, height) &&
                        verify("OpenCL", input, openclOutput);
  if (!cudaOk || !openclOk) return 1;
  for (size_t i = 0; i < cudaOutput.size(); ++i) {
    if (!closeEnough(cudaOutput[i], openclOutput[i])) {
      std::cerr << "Backend parity mismatch at element " << i << '\n';
      return 1;
    }
  }
  std::cout << "CUDA and OpenCL production kernels executed with CPU-reference parity: OK\n";

  // Tone balance on: CUDA and OpenCL must agree, and the stage must act.
  g_toneOn = true;
  std::vector<float> cudaTone(input.size()), openclTone(input.size());
  if (!runCUDA(input, cudaTone, width, height) ||
      !runOpenCL(argv[1], input, openclTone, width, height)) return 1;
  bool moved = false;
  for (size_t i = 0; i < cudaTone.size(); ++i) {
    if (!std::isfinite(cudaTone[i]) || !closeEnough(cudaTone[i], openclTone[i])) {
      std::cerr << "Tone balance parity mismatch at element " << i << ": CUDA "
                << cudaTone[i] << ", OpenCL " << openclTone[i] << '\n';
      return 1;
    }
    if ((i % 4) != 3 && std::fabs(cudaTone[i] - cudaOutput[i]) > 1e-3f) moved = true;
  }
  if (!moved) {
    std::cerr << "Tone balance stage had no effect\n";
    return 1;
  }
  std::cout << "Tone balance: CUDA and OpenCL agree and the stage acts: OK\n";
  return 0;
}

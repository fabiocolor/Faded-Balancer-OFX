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
};

static bool closeEnough(float actual, float expected) {
  return std::fabs(actual - expected) <= 1.0e-5f;
}

static bool verify(const char *backend, const std::vector<float> &input,
                   const std::vector<float> &output) {
  for (size_t pixel = 0; pixel < input.size() / 4; ++pixel) {
    const size_t i = pixel * 4;
    const float expected[4] = {input[i] + 0.1f, input[i + 1], input[i + 2],
                               input[i + 3]};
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
  const cudaError_t status = RunCUDAKernel(
      stream, width, height, 0.0f, 0, 0, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f,
      1.0f, 1.0f, 4.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.1f, 0.0f, 1.0f,
      1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0, false,
      0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0, 0, 0, 0, 0, 1.0f,
      1.0f, 1.0f, 0, 0, 0, 0, 0, false, 1.0f, deviceInput, deviceOutput);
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
  return 0;
}

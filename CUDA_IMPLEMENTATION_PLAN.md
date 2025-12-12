# CUDA Implementation Plan for Faded Balancer Pro

## Executive Summary
This document outlines the complete strategy for implementing a CUDA GPU-accelerated variant of Faded Balancer Pro, maintaining **pixel-perfect DCTL v1.5.0 parity** with existing CPU and Metal implementations. Target platforms: **Windows** (primary) and **Linux** (secondary).

---

## 1. Architecture Overview

### 1.1 Dual-Architecture Consistency
Following the established pattern:
- **CPU**: `FadedBalancerPro_CPU.cpp` (reference implementation)
- **Metal GPU**: `FadedBalancerPro_Metal.cpp` + embedded Metal shader
- **CUDA GPU**: `FadedBalancerPro_CUDA.cpp` + `FadedBalancerCUDA.cu` (NEW)

### 1.2 CUDA Implementation Strategy
Unlike Metal's embedded shader string approach, CUDA uses:
- **Host code**: `FadedBalancerPro_CUDA.cpp` (C++ with CUDA runtime API)
- **Device code**: `FadedBalancerCUDA.cu` (CUDA kernel file, compiled separately by `nvcc`)
- **Runtime**: CUDA kernel compiled into same binary via CMake integration

### 1.3 Bundle Naming
- **Plugin ID**: `com.fabiocolor.FadedBalancerCUDA`
- **Plugin Name**: "FadedBalancerPro CUDA"
- **Windows Bundle**: `FadedBalancerProCUDA.ofx.bundle\Contents\Win64\FadedBalancerProCUDA.ofx`
- **Linux Bundle**: `FadedBalancerProCUDA.ofx.bundle/Contents/Linux-x86-64/FadedBalancerProCUDA.ofx`

---

## 2. CUDA Kernel Design

### 2.1 Kernel Structure
```cuda
// FadedBalancerCUDA.cu

#include <cuda_runtime.h>
#include <cmath>

// Parameter struct (matches Metal/CPU implementations)
struct FadedBalancerParams {
    float fadeCorrection;
    float globalOffset, globalShadows, globalMidtones, globalHighlights;
    float redOffset, redShadows, redMidtones, redHighlights;
    float greenOffset, greenShadows, greenMidtones, greenHighlights;
    float blueOffset, blueShadows, blueMidtones, blueHighlights;
    int preset;
    bool preserveLuminance;
    
    // v1.5.0 Channel mixer
    float redOutGreenIn, redOutBlueIn, greenOutRedIn;
    float greenOutBlueIn, blueOutRedIn, blueOutGreenIn;
    
    int redDarkenWith, redLightenWith, greenDarkenWith, greenLightenWith;
    int blueDarkenWith, blueLightenWith;
    int copyRedSource, copyGreenSource, copyBlueSource;
    int channelRemovalMode;
    bool outputToCineon;
    float gain;  // Reserved for future use
};

// Device functions (CUDA equivalents of Metal shader functions)
__device__ inline float safe_pow(float x, float y) {
    return powf(fmaxf(x, 1e-9f), y);
}

__device__ inline float3 applyLGGO(float3 rgb, 
                                    float3 offset, float3 shadows, 
                                    float3 midtones, float3 highlights) {
    rgb.x += offset.x; rgb.y += offset.y; rgb.z += offset.z;
    rgb.x += shadows.x; rgb.y += shadows.y; rgb.z += shadows.z;
    rgb.x = safe_pow(rgb.x, 1.0f / midtones.x);
    rgb.y = safe_pow(rgb.y, 1.0f / midtones.y);
    rgb.z = safe_pow(rgb.z, 1.0f / midtones.z);
    rgb.x *= highlights.x; rgb.y *= highlights.y; rgb.z *= highlights.z;
    return rgb;
}

__device__ inline float3 applyFadeCorrection(float3 rgb, float fadeCorrection) {
    if (fadeCorrection <= 0.0f) return rgb;
    
    float luma = rgb.x * 0.2126f + rgb.y * 0.7152f + rgb.z * 0.0722f;
    float contrastedLuma = luma * luma * (3.0f - 2.0f * luma);
    float finalLuma = luma + (contrastedLuma - luma) * fadeCorrection;
    
    float satScale = 1.0f + fadeCorrection;
    float3 newRgb = make_float3(
        luma + (rgb.x - luma) * satScale,
        luma + (rgb.y - luma) * satScale,
        luma + (rgb.z - luma) * satScale
    );
    
    float newLuma = newRgb.x * 0.2126f + newRgb.y * 0.7152f + newRgb.z * 0.0722f;
    if (newLuma > 1e-9f) {
        float lumaScale = finalLuma / newLuma;
        rgb = make_float3(newRgb.x * lumaScale, newRgb.y * lumaScale, newRgb.z * lumaScale);
    }
    return rgb;
}

__device__ inline float3 applyChannelMixer(float3 rgb,
                                           float redOutGreenIn, float redOutBlueIn, 
                                           float greenOutRedIn, float greenOutBlueIn,
                                           float blueOutRedIn, float blueOutGreenIn) {
    float3 newRgb;
    newRgb.x = rgb.x * 1.0f + rgb.y * redOutGreenIn + rgb.z * redOutBlueIn;
    newRgb.y = rgb.x * greenOutRedIn + rgb.y * 1.0f + rgb.z * greenOutBlueIn;
    newRgb.z = rgb.x * blueOutRedIn + rgb.y * blueOutGreenIn + rgb.z * 1.0f;
    return newRgb;
}

__device__ inline float3 applyChannelMixing(float3 rgb,
                                            int redDarkenWith, int redLightenWith,
                                            int greenDarkenWith, int greenLightenWith,
                                            int blueDarkenWith, int blueLightenWith) {
    // Red channel mixing
    if (redDarkenWith == 1) rgb.x = fminf(rgb.x, rgb.y);       // Darken with green
    else if (redDarkenWith == 2) rgb.x = fminf(rgb.x, rgb.z);  // Darken with blue
    
    if (redLightenWith == 1) rgb.x = fmaxf(rgb.x, rgb.y);      // Lighten with green
    else if (redLightenWith == 2) rgb.x = fmaxf(rgb.x, rgb.z); // Lighten with blue
    
    // Green channel mixing
    if (greenDarkenWith == 1) rgb.y = fminf(rgb.y, rgb.x);
    else if (greenDarkenWith == 2) rgb.y = fminf(rgb.y, rgb.z);
    
    if (greenLightenWith == 1) rgb.y = fmaxf(rgb.y, rgb.x);
    else if (greenLightenWith == 2) rgb.y = fmaxf(rgb.y, rgb.z);
    
    // Blue channel mixing
    if (blueDarkenWith == 1) rgb.z = fminf(rgb.z, rgb.x);
    else if (blueDarkenWith == 2) rgb.z = fminf(rgb.z, rgb.y);
    
    if (blueLightenWith == 1) rgb.z = fmaxf(rgb.z, rgb.x);
    else if (blueLightenWith == 2) rgb.z = fmaxf(rgb.z, rgb.y);
    
    return rgb;
}

__device__ inline float3 applyChannelReplacement(float3 rgb,
                                                 int copyRedSource, 
                                                 int copyGreenSource, 
                                                 int copyBlueSource) {
    if (copyRedSource == 1) rgb.x = rgb.y;        // Red from green
    else if (copyRedSource == 2) rgb.x = rgb.z;   // Red from blue
    
    if (copyGreenSource == 1) rgb.y = rgb.x;      // Green from red
    else if (copyGreenSource == 2) rgb.y = rgb.z; // Green from blue
    
    if (copyBlueSource == 1) rgb.z = rgb.x;       // Blue from red
    else if (copyBlueSource == 2) rgb.z = rgb.y;  // Blue from green
    
    return rgb;
}

__device__ inline float3 applyChannelRemoval(float3 rgb, int channelRemovalMode) {
    if (channelRemovalMode == 1) rgb.x = 0.0f;      // Remove red
    else if (channelRemovalMode == 2) rgb.y = 0.0f; // Remove green
    else if (channelRemovalMode == 3) rgb.z = 0.0f; // Remove blue
    else if (channelRemovalMode == 4) {             // Remove all
        rgb.x = rgb.y = rgb.z = 0.0f;
    }
    return rgb;
}

__device__ inline float linearToCineon(float linear) {
    if (linear <= 0.0f) return 0.0f;
    float mapped = (1023.0f * (0.30102999566f * log10f(linear * 0.9f) + 0.66666666667f)) / 1023.0f;
    return fmaxf(0.0f, fminf(mapped, 1.0f));
}

__device__ inline float3 linearToCineonRGB(float3 linear) {
    return make_float3(linearToCineon(linear.x),
                      linearToCineon(linear.y),
                      linearToCineon(linear.z));
}

// Preset application (device function)
__device__ void applyPreset(int preset, FadedBalancerParams& params) {
    if (preset == 0) return;
    
    switch (preset) {
        case 1: // Red Compress Mid
            params.globalOffset = 0.090f; params.globalHighlights = 0.920f;
            params.redMidtones = 0.437f; params.redHighlights = 1.426f;
            params.blueDarkenWith = 2;
            break;
        case 2: // Balanced Aggregate
            params.globalOffset = 0.035f;
            params.redMidtones = 0.325f; params.redHighlights = 1.269f;
            params.blueDarkenWith = 2;
            break;
        // ... [Include all 10 presets exactly as in Metal/CPU versions]
        case 10: // Highlight Lift Blue Shadow
            params.globalOffset = 0.035f; params.globalHighlights = 1.200f;
            params.blueShadows = -0.080f; params.blueHighlights = 1.060f;
            params.blueDarkenWith = 2;
            break;
    }
}

// Main CUDA kernel
__global__ void FadedBalancerKernel(
    const float* __restrict__ p_Input,
    float* __restrict__ p_Output,
    int p_Width,
    int p_Height,
    FadedBalancerParams params
) {
    const int x = blockIdx.x * blockDim.x + threadIdx.x;
    const int y = blockIdx.y * blockDim.y + threadIdx.y;
    
    if ((x >= p_Width) || (y >= p_Height)) return;
    
    const int index = ((y * p_Width) + x) * 4;
    
    // Load pixel
    float3 rgb = make_float3(p_Input[index], p_Input[index + 1], p_Input[index + 2]);
    float alpha = p_Input[index + 3];
    
    // Apply preset (non-destructive local modification)
    FadedBalancerParams localParams = params;
    applyPreset(localParams.preset, localParams);
    
    // Store original luminance for optional preservation
    float preChannelLuma = rgb.x * 0.2126f + rgb.y * 0.7152f + rgb.z * 0.0722f;
    
    // === v1.5.0 PROCESSING PIPELINE (EXACT DCTL ORDER) ===
    
    // 1. Global adjustments
    float3 globalOffset = make_float3(localParams.globalOffset);
    float3 globalShadows = make_float3(localParams.globalShadows);
    float3 globalMidtones = make_float3(localParams.globalMidtones);
    float3 globalHighlights = make_float3(localParams.globalHighlights);
    
    rgb = applyLGGO(rgb, globalOffset, globalShadows, globalMidtones, globalHighlights);
    
    // 2. Fade correction
    rgb = applyFadeCorrection(rgb, localParams.fadeCorrection);
    
    // 3. Per-channel processing
    rgb = applyLGGO(rgb,
                   make_float3(localParams.redOffset, localParams.greenOffset, localParams.blueOffset),
                   make_float3(localParams.redShadows, localParams.greenShadows, localParams.blueShadows),
                   make_float3(localParams.redMidtones, localParams.greenMidtones, localParams.blueMidtones),
                   make_float3(localParams.redHighlights, localParams.greenHighlights, localParams.blueHighlights));
    
    // 4. Luminance preservation (optional)
    if (localParams.preserveLuminance) {
        float postChannelLuma = rgb.x * 0.2126f + rgb.y * 0.7152f + rgb.z * 0.0722f;
        if (postChannelLuma > 1e-9f) {
            float lumaScale = preChannelLuma / postChannelLuma;
            rgb.x *= lumaScale; rgb.y *= lumaScale; rgb.z *= lumaScale;
        }
    }
    
    // 5. Channel Mixer - v1.5.0 RGB matrix transformation
    rgb = applyChannelMixer(rgb,
                           params.redOutGreenIn, params.redOutBlueIn, params.greenOutRedIn,
                           params.greenOutBlueIn, params.blueOutRedIn, params.blueOutGreenIn);
    
    // 6. Channel mixing (using local preset modified blueDarkenWith)
    int blueDarkenWith_l = params.blueDarkenWith;
    if (localParams.preset >= 1 && localParams.preset <= 10) {
        blueDarkenWith_l = localParams.blueDarkenWith;
    }
    
    rgb = applyChannelMixing(rgb,
                           params.redDarkenWith, params.redLightenWith,
                           params.greenDarkenWith, params.greenLightenWith,
                           blueDarkenWith_l, params.blueLightenWith);
    
    // 7. Channel replacement
    rgb = applyChannelReplacement(rgb,
                                 localParams.copyRedSource, localParams.copyGreenSource, localParams.copyBlueSource);
    
    // 8. Channel removal
    rgb = applyChannelRemoval(rgb, localParams.channelRemovalMode);
    
    // 9. Optional Cineon log output
    if (localParams.outputToCineon) {
        rgb = linearToCineonRGB(rgb);
    }
    
    // Clamp to valid range
    rgb.x = fmaxf(0.0f, fminf(rgb.x, 4.0f));
    rgb.y = fmaxf(0.0f, fminf(rgb.y, 4.0f));
    rgb.z = fmaxf(0.0f, fminf(rgb.z, 4.0f));
    
    // Write output
    p_Output[index] = rgb.x;
    p_Output[index + 1] = rgb.y;
    p_Output[index + 2] = rgb.z;
    p_Output[index + 3] = alpha;
}
```

### 2.2 Kernel Launch Configuration
```cpp
// Optimal thread block size for modern GPUs
dim3 threads(16, 16);  // 256 threads per block
dim3 blocks((width + threads.x - 1) / threads.x,
            (height + threads.y - 1) / threads.y);

FadedBalancerKernel<<<blocks, threads>>>(d_input, d_output, width, height, params);
```

---

## 3. Host Code Design (FadedBalancerPro_CUDA.cpp)

### 3.1 Header Structure
```cpp
#include <cuda_runtime.h>
#include <stdio.h>
#include <cmath>
#include <algorithm>

#include "ofxsImageEffect.h"
#include "ofxsMultiThread.h"
#include "ofxsProcessing.h"
#include "ofxsLog.h"

#define kPluginName "FadedBalancerPro CUDA"
#define kPluginGrouping "FabioColor"
#define kPluginDescription "Professional film restoration for chromogenic dye fading correction - CUDA GPU accelerated"
#define kPluginIdentifier "com.fabiocolor.FadedBalancerCUDA"
#define kPluginVersionMajor 1
#define kPluginVersionMinor 5
```

### 3.2 CUDA Kernel Launch Wrapper
```cpp
// Forward declaration of CUDA kernel (defined in .cu file)
extern "C" void RunCUDAKernel(
    const float* p_Input,
    float* p_Output,
    int p_Width,
    int p_Height,
    float fadeCorrection,
    float globalOffset, float globalShadows, float globalMidtones, float globalHighlights,
    float redOffset, float redShadows, float redMidtones, float redHighlights,
    float greenOffset, float greenShadows, float greenMidtones, float greenHighlights,
    float blueOffset, float blueShadows, float blueMidtones, float blueHighlights,
    int preset, bool preserveLuminance,
    float redOutGreenIn, float redOutBlueIn, float greenOutRedIn,
    float greenOutBlueIn, float blueOutRedIn, float blueOutGreenIn,
    int redDarkenWith, int redLightenWith, int greenDarkenWith, int greenLightenWith,
    int blueDarkenWith, int blueLightenWith,
    int copyRedSource, int copyGreenSource, int copyBlueSource,
    int channelRemovalMode, bool outputToCineon, float gain
);
```

### 3.3 Image Processor Class
```cpp
class FadedBalancerCUDAProcessor : public OFX::ImageProcessor
{
public:
    explicit FadedBalancerCUDAProcessor(OFX::ImageEffect& p_Instance);
    
    virtual void processCUDA();
    virtual void multiThreadProcessImages(OfxRectI p_ProcWindow) override;
    
    void setSrcImg(OFX::Image* p_SrcImg);
    void setFilmParams(/* same 38 parameters as Metal version */);

private:
    OFX::Image* _srcImg;
    // Complete v1.5.0 parameter set (identical to Metal/CPU)
    float _fadeCorrection;
    float _globalOffset, _globalShadows, _globalMidtones, _globalHighlights;
    // ... [all other parameters]
    
    // CPU fallback functions (same as Metal/CPU versions)
    float safe_pow(float x, float y);
    void applyLGGO(/* ... */);
    void applyFadeCorrection(/* ... */);
    float linearToCineon(float linear);
};

void FadedBalancerCUDAProcessor::processCUDA()
{
    const OfxRectI& bounds = _srcImg->getBounds();
    const int width = bounds.x2 - bounds.x1;
    const int height = bounds.y2 - bounds.y1;

    const float* input = static_cast<const float*>(_srcImg->getPixelData());
    float* output = static_cast<float*>(_dstImg->getPixelData());

    RunCUDAKernel(input, output, width, height,
                  _fadeCorrection, _globalOffset, _globalShadows, _globalMidtones, _globalHighlights,
                  _redOffset, _redShadows, _redMidtones, _redHighlights,
                  _greenOffset, _greenShadows, _greenMidtones, _greenHighlights,
                  _blueOffset, _blueShadows, _blueMidtones, _blueHighlights,
                  _preset, _preserveLuminance,
                  _redOutGreenIn, _redOutBlueIn, _greenOutRedIn,
                  _greenOutBlueIn, _blueOutRedIn, _blueOutGreenIn,
                  _redDarkenWith, _redLightenWith, _greenDarkenWith, _greenLightenWith,
                  _blueDarkenWith, _blueLightenWith,
                  _copyRedSource, _copyGreenSource, _copyBlueSource,
                  _channelRemovalMode, _outputToCineon, 1.0f);
}
```

---

## 4. CMake Integration

### 4.1 CUDA Compilation Setup
```cmake
# Enable CUDA language support
if(USE_CUDA)
  enable_language(CUDA)
  find_package(CUDAToolkit REQUIRED)
  
  # CUDA architecture targets (adjust based on target GPU)
  set(CMAKE_CUDA_ARCHITECTURES "50;60;70;75;80;86;89" CACHE STRING "CUDA architectures")
  
  message(STATUS "FadedBalancer Pro: CUDA GPU acceleration enabled")
  message(STATUS "CUDA Architectures: ${CMAKE_CUDA_ARCHITECTURES}")
endif()
```

### 4.2 Source File Configuration
```cmake
# CUDA GPU variant
set(SOURCE_FILE "src/FadedBalancerPro_CUDA.cpp")
set(CUDA_KERNEL_FILE "src/FadedBalancerCUDA.cu")
set(USE_CUDA ON)

add_library(FadedBalancerPro MODULE
  ${SOURCE_FILE}
  ${CUDA_KERNEL_FILE}  # CUDA kernel compiled by nvcc
  lib/ofxsCore.cpp
  lib/ofxsImageEffect.cpp
  # ... other support files
)

if(USE_CUDA)
  # Link CUDA runtime library
  target_link_libraries(FadedBalancerPro PRIVATE CUDA::cudart)
  
  # Set CUDA properties
  set_target_properties(FadedBalancerPro PROPERTIES
    CUDA_SEPARABLE_COMPILATION ON
    CUDA_RESOLVE_DEVICE_SYMBOLS ON)
endif()
```

### 4.3 Platform-Specific Bundle Output
```cmake
if(WIN32)
  if(USE_CUDA)
    set(BUNDLE_NAME "FadedBalancerProCUDA.ofx.bundle")
    set(PLUGIN_BINARY_NAME "FadedBalancerProCUDA.ofx")
  else()
    set(BUNDLE_NAME "FadedBalancerPro.ofx.bundle")
    set(PLUGIN_BINARY_NAME "FadedBalancerPro.ofx")
  endif()

  set(BUNDLE_ROOT "${CMAKE_BINARY_DIR}/${BUNDLE_NAME}")
  set(BUNDLE_WIN64_DIR "${BUNDLE_ROOT}/Contents/Win64")
  
  set_target_properties(FadedBalancerPro PROPERTIES
    OUTPUT_NAME ${PLUGIN_BINARY_NAME}
    PREFIX ""
    SUFFIX ""
    LIBRARY_OUTPUT_DIRECTORY "${BUNDLE_WIN64_DIR}"
    RUNTIME_OUTPUT_DIRECTORY "${BUNDLE_WIN64_DIR}")

elseif(UNIX AND NOT APPLE)
  # Linux bundle structure
  if(USE_CUDA)
    set(BUNDLE_NAME "FadedBalancerProCUDA.ofx.bundle")
    set(PLUGIN_BINARY_NAME "FadedBalancerProCUDA.ofx")
  else()
    set(BUNDLE_NAME "FadedBalancerPro.ofx.bundle")
    set(PLUGIN_BINARY_NAME "FadedBalancerPro.ofx")
  endif()

  set(BUNDLE_ROOT "${CMAKE_BINARY_DIR}/${BUNDLE_NAME}")
  set(BUNDLE_LINUX_DIR "${BUNDLE_ROOT}/Contents/Linux-x86-64")
  
  set_target_properties(FadedBalancerPro PROPERTIES
    OUTPUT_NAME ${PLUGIN_BINARY_NAME}
    PREFIX ""
    SUFFIX ".ofx"
    LIBRARY_OUTPUT_DIRECTORY "${BUNDLE_LINUX_DIR}")
endif()
```

---

## 5. Build System Modifications

### 5.1 Build Script Enhancement (Windows PowerShell)
```powershell
# build_and_test.ps1 (NEW - Windows version)

param(
    [string]$variant = "both"  # cpu, cuda, both
)

function Build-Variant {
    param([string]$implementation, [bool]$useCuda)
    
    Write-Host "Building $implementation variant..." -ForegroundColor Cyan
    
    # Backup CMakeLists.txt
    Copy-Item CMakeLists.txt CMakeLists.txt.bak
    
    # Modify CMakeLists.txt
    if ($useCuda) {
        (Get-Content CMakeLists.txt) -replace 'set\(SOURCE_FILE.*', "set(SOURCE_FILE ""src/FadedBalancerPro_CUDA.cpp"")" | Set-Content CMakeLists.txt
        (Get-Content CMakeLists.txt) -replace 'set\(USE_CUDA.*', "set(USE_CUDA ON)" | Set-Content CMakeLists.txt
    } else {
        (Get-Content CMakeLists.txt) -replace 'set\(SOURCE_FILE.*', "set(SOURCE_FILE ""src/FadedBalancerPro_CPU.cpp"")" | Set-Content CMakeLists.txt
        (Get-Content CMakeLists.txt) -replace 'set\(USE_CUDA.*', "set(USE_CUDA OFF)" | Set-Content CMakeLists.txt
    }
    
    # Clean build
    Remove-Item -Recurse -Force build -ErrorAction SilentlyContinue
    New-Item -ItemType Directory -Force -Path build | Out-Null
    
    # Build
    Push-Location build
    cmake -G "Visual Studio 17 2022" -A x64 ..
    cmake --build . --config Release
    Pop-Location
    
    # Install to OFX plugin path
    $ofxPath = "$env:ProgramFiles\Common Files\OFX\Plugins"
    if ($useCuda) {
        Copy-Item -Recurse -Force "build\Release\FadedBalancerProCUDA.ofx.bundle" "$ofxPath\"
    } else {
        Copy-Item -Recurse -Force "build\Release\FadedBalancerPro.ofx.bundle" "$ofxPath\"
    }
    
    # Restore CMakeLists.txt
    Move-Item -Force CMakeLists.txt.bak CMakeLists.txt
    
    Write-Host "$implementation build complete!" -ForegroundColor Green
}

switch ($variant) {
    "cpu" { Build-Variant "CPU" $false }
    "cuda" { Build-Variant "CUDA" $true }
    "both" {
        Build-Variant "CPU" $false
        Build-Variant "CUDA" $true
    }
}
```

### 5.2 Linux Build Script
```bash
#!/bin/bash
# build_and_test_linux.sh (NEW - Linux version)

VARIANT="${1:-both}"  # cpu, cuda, both

build_variant() {
    local impl=$1
    local use_cuda=$2
    
    echo "Building $impl variant..."
    
    # Backup CMakeLists.txt
    cp CMakeLists.txt CMakeLists.txt.bak
    
    # Modify CMakeLists.txt
    if [ "$use_cuda" = true ]; then
        sed -i 's/set(SOURCE_FILE.*/set(SOURCE_FILE "src\/FadedBalancerPro_CUDA.cpp")/' CMakeLists.txt
        sed -i 's/set(USE_CUDA.*/set(USE_CUDA ON)/' CMakeLists.txt
    else
        sed -i 's/set(SOURCE_FILE.*/set(SOURCE_FILE "src\/FadedBalancerPro_CPU.cpp")/' CMakeLists.txt
        sed -i 's/set(USE_CUDA.*/set(USE_CUDA OFF)/' CMakeLists.txt
    fi
    
    # Clean build
    rm -rf build
    mkdir -p build
    
    # Build
    cd build
    cmake -DCMAKE_BUILD_TYPE=Release ..
    make -j$(nproc)
    cd ..
    
    # Install to OFX plugin path
    if [ "$use_cuda" = true ]; then
        sudo cp -r build/FadedBalancerProCUDA.ofx.bundle /usr/OFX/Plugins/
    else
        sudo cp -r build/FadedBalancerPro.ofx.bundle /usr/OFX/Plugins/
    fi
    
    # Restore CMakeLists.txt
    mv CMakeLists.txt.bak CMakeLists.txt
    
    echo "$impl build complete!"
}

case $VARIANT in
    cpu)
        build_variant "CPU" false
        ;;
    cuda)
        build_variant "CUDA" true
        ;;
    both)
        build_variant "CPU" false
        build_variant "CUDA" true
        ;;
esac
```

---

## 6. Platform-Specific Considerations

### 6.1 Windows
- **CUDA Toolkit**: Requires NVIDIA CUDA Toolkit 11.0+ installed
- **Visual Studio**: 2019 or 2022 with C++ and CUDA support
- **OFX Plugin Path**: `C:\Program Files\Common Files\OFX\Plugins\`
- **Bundle Structure**:
  ```
  FadedBalancerProCUDA.ofx.bundle\
    Contents\
      Win64\
        FadedBalancerProCUDA.ofx
        cudart64_XX.dll (redistributable CUDA runtime)
  ```

### 6.2 Linux
- **CUDA Toolkit**: 11.0+ via package manager or NVIDIA installer
- **Compiler**: GCC 9+ with CUDA support
- **OFX Plugin Path**: `/usr/OFX/Plugins/`
- **Bundle Structure**:
  ```
  FadedBalancerProCUDA.ofx.bundle/
    Contents/
      Linux-x86-64/
        FadedBalancerProCUDA.ofx
  ```

### 6.3 CUDA Runtime Distribution
**Option 1: Static Linking** (Recommended)
```cmake
target_link_libraries(FadedBalancerPro PRIVATE CUDA::cudart_static)
```
- Larger binary size (~2-3 MB increase)
- No external DLL dependencies
- Simpler deployment

**Option 2: Dynamic Linking**
```cmake
target_link_libraries(FadedBalancerPro PRIVATE CUDA::cudart)
```
- Smaller binary
- Requires `cudart64_XX.dll` (Windows) or `libcudart.so` (Linux) in bundle
- More complex deployment

---

## 7. Parameter Synchronization Strategy

### 7.1 Consistency Enforcement
All three implementations (CPU, Metal, CUDA) MUST maintain identical:
1. **Parameter names** (script names in OFX descriptor)
2. **Parameter ranges** (min, max, default values)
3. **Processing order** (v1.5.0 DCTL pipeline)
4. **Preset values** (10 film stock presets)

### 7.2 Verification Checklist
When adding/modifying parameters:
- [ ] Update `FadedBalancerPro_CPU.cpp` parameter declarations
- [ ] Update `FadedBalancerPro_Metal.cpp` parameter declarations
- [ ] Update `FadedBalancerPro_CUDA.cpp` parameter declarations
- [ ] Update Metal kernel embedded string
- [ ] Update `FadedBalancerCUDA.cu` kernel parameters
- [ ] Update parameter struct in all three implementations
- [ ] Test identical output with same parameter values

---

## 8. Testing Strategy

### 8.1 Parity Validation
**Test Methodology**:
1. Load identical film scan in DaVinci Resolve
2. Apply all three plugin variants with identical parameter values
3. Export frames from each variant
4. Compare pixel-by-pixel using image diff tools

**Test Cases**:
- All 10 presets
- Edge cases: extreme parameter values
- Bit depth variations: 32-bit float (primary)
- Resolution variations: SD, HD, 4K, 8K

### 8.2 Performance Benchmarking
**Metrics**:
- Frame processing time (ms per frame)
- GPU memory usage
- CPU fallback performance

**Expected Performance** (relative to real-time playback):
- CPU: 1-2x slower than real-time (1920x1080)
- Metal GPU: 5-10x faster than real-time
- CUDA GPU: 5-10x faster than real-time

### 8.3 Host Compatibility Testing
**Primary Targets**:
- DaVinci Resolve 18+ (Windows/Linux)
- Natron (Windows/Linux)
- Adobe After Effects (Windows - via OFX wrapper)

**Secondary Targets**:
- Nuke (Linux)
- Fusion Studio (Windows)

---

## 9. Error Handling & Fallbacks

### 9.1 CUDA Runtime Error Handling
```cpp
void RunCUDAKernel(/* ... */) {
    cudaError_t err;
    
    // Check for previous CUDA errors
    err = cudaGetLastError();
    if (err != cudaSuccess) {
        fprintf(stderr, "Pre-existing CUDA error: %s\n", cudaGetErrorString(err));
        return;
    }
    
    // Allocate device memory
    float *d_input, *d_output;
    size_t bufferSize = width * height * 4 * sizeof(float);
    
    err = cudaMalloc(&d_input, bufferSize);
    if (err != cudaSuccess) {
        fprintf(stderr, "Failed to allocate input buffer: %s\n", cudaGetErrorString(err));
        return;
    }
    
    err = cudaMalloc(&d_output, bufferSize);
    if (err != cudaSuccess) {
        fprintf(stderr, "Failed to allocate output buffer: %s\n", cudaGetErrorString(err));
        cudaFree(d_input);
        return;
    }
    
    // Copy input to device
    err = cudaMemcpy(d_input, p_Input, bufferSize, cudaMemcpyHostToDevice);
    if (err != cudaSuccess) {
        fprintf(stderr, "Failed to copy input to device: %s\n", cudaGetErrorString(err));
        cudaFree(d_input); cudaFree(d_output);
        return;
    }
    
    // Launch kernel
    dim3 threads(16, 16);
    dim3 blocks((width + 15) / 16, (height + 15) / 16);
    
    FadedBalancerKernel<<<blocks, threads>>>(d_input, d_output, width, height, params);
    
    err = cudaGetLastError();
    if (err != cudaSuccess) {
        fprintf(stderr, "Kernel launch failed: %s\n", cudaGetErrorString(err));
        cudaFree(d_input); cudaFree(d_output);
        return;
    }
    
    // Wait for kernel completion
    err = cudaDeviceSynchronize();
    if (err != cudaSuccess) {
        fprintf(stderr, "Kernel execution failed: %s\n", cudaGetErrorString(err));
        cudaFree(d_input); cudaFree(d_output);
        return;
    }
    
    // Copy output back to host
    err = cudaMemcpy(p_Output, d_output, bufferSize, cudaMemcpyDeviceToHost);
    if (err != cudaSuccess) {
        fprintf(stderr, "Failed to copy output to host: %s\n", cudaGetErrorString(err));
    }
    
    // Cleanup
    cudaFree(d_input);
    cudaFree(d_output);
}
```

### 9.2 CPU Fallback Strategy
If CUDA kernel fails (missing GPU, driver issues, OOM):
1. Log error to OFX host console
2. Fall back to CPU implementation automatically
3. Use same `multiThreadProcessImages()` CPU fallback as Metal version

---

## 10. Documentation Updates Required

### 10.1 README.md Updates
Add CUDA variant section:
```markdown
## GPU Acceleration

### CUDA (Windows/Linux)
- Plugin ID: `com.fabiocolor.FadedBalancerCUDA`
- Requirements: NVIDIA GPU (Compute Capability 5.0+), CUDA Toolkit 11.0+
- Build: `./build_and_test.ps1 -variant cuda` (Windows) or `./build_and_test_linux.sh cuda` (Linux)
```

### 10.2 Build Instructions
```markdown
### Windows Build (CUDA)
1. Install CUDA Toolkit 11.0+ from NVIDIA
2. Install Visual Studio 2022 with C++ and CUDA support
3. Run: `.\build_and_test.ps1 -variant cuda`
4. Plugin installs to: `C:\Program Files\Common Files\OFX\Plugins\`

### Linux Build (CUDA)
1. Install CUDA Toolkit: `sudo apt install nvidia-cuda-toolkit` (Ubuntu/Debian)
2. Install build tools: `sudo apt install cmake g++ make`
3. Run: `./build_and_test_linux.sh cuda`
4. Plugin installs to: `/usr/OFX/Plugins/`
```

### 10.3 Copilot Instructions Update
Add CUDA section to `.github/copilot-instructions.md`:
```markdown
### CUDA GPU Implementation
- **Host code**: `FadedBalancerPro_CUDA.cpp` (C++ with CUDA Runtime API)
- **Device code**: `FadedBalancerCUDA.cu` (CUDA kernel, compiled by nvcc)
- **Platforms**: Windows and Linux
- **Runtime**: CUDA Runtime library (static or dynamic linking)
- **Critical**: Kernel must maintain DCTL v1.5.0 parity with CPU/Metal
```

---

## 11. Implementation Timeline

### Phase 1: Foundation (Week 1)
1. Create `FadedBalancerCUDA.cu` with complete v1.5.0 kernel
2. Create `FadedBalancerPro_CUDA.cpp` host code
3. Update `CMakeLists.txt` with CUDA support
4. Create Windows PowerShell build script

### Phase 2: Testing & Validation (Week 2)
1. Build and test on Windows with NVIDIA GPU
2. Verify DCTL parity with reference CPU implementation
3. Test all 10 presets for identical output
4. Performance benchmarking vs CPU/Metal

### Phase 3: Linux Port (Week 3)
1. Create Linux build script
2. Test on Linux with NVIDIA GPU
3. Validate bundle structure for Resolve/Natron

### Phase 4: Documentation & Release (Week 4)
1. Update all documentation
2. Create installation instructions
3. Package CUDA runtime redistributables
4. Final parity validation across all three implementations

---

## 12. Key Challenges & Mitigations

### Challenge 1: CUDA Toolkit Dependency
**Mitigation**: Provide clear installation instructions, consider static linking to minimize runtime dependencies

### Challenge 2: GPU Memory Management
**Mitigation**: Implement robust error handling with automatic CPU fallback on OOM

### Challenge 3: Cross-Platform Build Complexity
**Mitigation**: Separate build scripts for Windows (PowerShell) and Linux (Bash), clear CMake abstraction

### Challenge 4: DCTL Parity Verification
**Mitigation**: Automated pixel-diff testing, regression test suite with reference frames

---

## 13. Optimization Opportunities

### 13.1 Constant Memory
For read-only parameters accessed by all threads:
```cuda
__constant__ FadedBalancerParams c_params;

// In host code:
cudaMemcpyToSymbol(c_params, &params, sizeof(FadedBalancerParams));
```
**Benefit**: Faster parameter access (cached in constant memory)

### 13.2 Shared Memory
For collaborative pixel neighborhood operations (future enhancement):
```cuda
__shared__ float tile[18][18];  // 16x16 + 1-pixel border
```

### 13.3 Texture Memory
For linear interpolation of lookup tables (future enhancement):
```cuda
texture<float, cudaTextureType2D> inputTex;
```

---

## 14. Conclusion

This CUDA implementation plan ensures:
- ✅ **Pixel-perfect parity** with CPU and Metal variants
- ✅ **Complete v1.5.0 feature set** (all LGGO, fade correction, channel mixer, presets)
- ✅ **Cross-platform support** (Windows primary, Linux secondary)
- ✅ **Robust error handling** with CPU fallback
- ✅ **Professional build system** with automated testing
- ✅ **Clear documentation** for users and future maintainers

**Next Steps**: Proceed with Phase 1 implementation - create `FadedBalancerCUDA.cu` and host code.

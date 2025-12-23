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
The implementation optimizes performance by using the **OpenFX Zero-Copy** architecture, similar to the existing Metal implementation:
- **Host code**: `src/FadedBalancerPro_CUDA.cpp` (Retrives GPU pointers and stream from host)
- **Device code**: `src/FadedBalancerCUDA.cu` (Kernel processes data in-place)
- **Runtime**: CUDA kernel is compiled by `nvcc` and linked into the OFX binary.

### 1.3 Bundle Naming
- **Plugin ID**: `com.fabiocolor.FadedBalancerCUDA`
- **Plugin Name**: "FadedBalancerPro CUDA"
- **Windows Bundle**: `FadedBalancerProCUDA.ofx.bundle\Contents\Win64\FadedBalancerProCUDA.ofx`
- **Linux Bundle**: `FadedBalancerProCUDA.ofx.bundle/Contents/Linux-x86-64/FadedBalancerProCUDA.ofx`

---

## 2. CUDA Kernel Design

### 2.1 Kernel Structure
The kernel `FadedBalancerCUDA.cu` defines `RunCUDAKernel` which:
1. Receives **device pointers** directly from the OFX host (DaVinci Resolve).
2. Receives a `cudaStream_t` from the host via `kOfxImageEffectPropCudaStream`.
3. Executes the processing kernel asynchronously on that stream.
4. **NO** manual `cudaMalloc` or `cudaMemcpy` is performed, ensuring maximum throughput.

### 2.2 Kernel Launch
```cpp
extern "C" void RunCUDAKernel(void* p_Stream, ... params ..., const float* p_Input, float* p_Output) {
    cudaStream_t stream = (cudaStream_t)p_Stream;
    FadedBalancerKernel<<<blocks, threads, 0, stream>>>(p_Input, p_Output, ...);
}
```

---

## 3. Host Code Design (FadedBalancerPro_CUDA.cpp)

### 3.1 OpenFX Properties
The plugin advertises CUDA support to the host:
```cpp
p_Desc.getPropertySet().propSetString(kOfxImageEffectPropCudaRenderSupported, "true");
```

### 3.2 Render Action
In `processCUDA()`:
1. `_srcImg->getPixelData()` returns a **device pointer** (checked via `kOfxImageEffectPropCudaEnabled` implicitly or explicitly).
2. `kOfxImageEffectPropCudaStream` is retrieved to synchronize with the host's render pipeline.
3. The kernel wrapper is called directly.

---

## 4. Build Instructions

### 4.1 Prerequisites
- **Windows**: Visual Studio 2019/2022, CUDA Toolkit 11.0+, CMake 3.18+
- **Linux**: GCC with CUDA support, CUDA Toolkit 11.0+, CMake 3.18+

### 4.2 Building
The updated `build_and_test.sh` (or `ps1` on Windows) handles the flags:

**Build CUDA Version:**
```bash
bash ./build_and_test.sh --cuda
```

**Build All (if on a machine with both compilers, rare):**
```bash
bash ./build_and_test.sh --cpu --cuda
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

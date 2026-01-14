# FadedBalancer PRO - Unified Multi-GPU Build

> **This is the official production build.** Standalone CPU-only, Metal-only, CUDA-only, and OpenCL-only builds are deprecated.

## Overview

The **Unified Build** creates a single plugin binary that automatically detects and uses the best available GPU backend at runtime. This is the **only supported version** of FadedBalancer Pro and provides maximum compatibility and performance across all platforms without requiring multiple plugin installations.

## Supported GPU Backends

The unified plugin supports multiple GPU backends with intelligent runtime detection:

### Priority Order
1. **CUDA** (NVIDIA GPUs - Windows/Linux)
   - Highest performance on NVIDIA hardware
   - Supports GeForce, Quadro, and Tesla GPUs
2. **Metal** (Apple GPUs - macOS)
   - Native Apple Silicon and AMD GPU support
   - Optimal performance on Mac
3. **OpenCL** (AMD/Intel/NVIDIA - Cross-platform)
   - ✅ **Verified working** with AMD RX 580 and other RDNA/CDNA GPUs
   - Broad compatibility across GPU vendors
   - Primary fallback for non-NVIDIA/non-Apple hardware
4. **CPU** (All platforms)
   - Always available fallback
   - Full feature parity with GPU versions

## Platform-Specific Behavior

### macOS
- **Primary**: Metal (Apple Silicon, AMD GPUs)
- **Fallback**: OpenCL (Intel GPUs, older Macs)
- **Last Resort**: CPU

### Windows
- **Primary**: CUDA (NVIDIA GPUs)
- **Fallback**: OpenCL (AMD, Intel, or NVIDIA without CUDA) ✅ **Verified with AMD RX 580**
- **Last Resort**: CPU

### Linux
- **Primary**: CUDA (NVIDIA GPUs)
- **Fallback**: OpenCL (AMD, Intel, or NVIDIA without CUDA)
- **Last Resort**: CPU

## Building the Unified Plugin

### macOS

```bash
# Simple build
./build_unified_macos.sh

# Clean build with installation
./build_unified_macos.sh --clean --install

# Debug build
./build_unified_macos.sh --debug --install
```

**Build Options:**
- `--clean` - Clean build directory before building
- `--install` - Install to `~/Library/OFX/Plugins` after building
- `--debug` - Build with debug symbols
- `--release` - Build in release mode (default)

### Windows

```powershell
# Using PowerShell build script
.\build_unified.ps1

# Or manually with CMake
mkdir build_unified
cd build_unified
cmake .. -DUSE_UNIFIED=ON -DCMAKE_BUILD_TYPE=Release
cmake --build . --config Release
```

### Linux

```bash
# Create build directory
mkdir build_unified
cd build_unified

# Configure with CMake
cmake .. \
    -DUSE_UNIFIED=ON \
    -DCMAKE_BUILD_TYPE=Release

# Build
cmake --build . -j$(nproc)

# Install (optional)
cp -R FadedBalancerPro.ofx.bundle ~/.local/share/OFX/Plugins/
```

## CMake Build Configuration

### Unified Build Options

```cmake
cmake .. \
    -DUSE_UNIFIED=ON \          # Unified multi-GPU build (default and only supported)
    -DCMAKE_BUILD_TYPE=Release
```

> **Important:** Standalone build variants (CPU-only, Metal-only, CUDA-only, OpenCL-only) have been deprecated. The unified build is now the only supported version and is the default build configuration.

### What Gets Included

The unified build automatically detects available GPU libraries at compile time:

- **CUDA**: Included if CUDA Toolkit is found
- **Metal**: Included automatically on macOS
- **OpenCL**: Included if OpenCL SDK is found
- **CPU**: Always included as fallback

## Plugin Naming and Compatibility

### Plugin Identifier
All builds use the same identifier for maximum compatibility:
```
com.fabiocolor.FadedBalancer
```

### Bundle Name

All platforms use the same bundle name:
- `FadedBalancerPro.ofx.bundle`

## Runtime GPU Detection

The plugin logs which backend is being used:

```
[FadedBalancer Unified] Using Metal backend (Apple GPU: Apple M1)
[FadedBalancer Unified] Using CUDA backend (detected 1 NVIDIA device(s))
[FadedBalancer Unified] Using OpenCL backend (detected 2 platform(s))  ✅ AMD RX 580 verified
[FadedBalancer Unified] Using CPU backend (no GPU detected or available)
```

**Verified GPU Support:**
- ✅ NVIDIA CUDA (All CUDA-capable GPUs)
- ✅ Apple Metal (Apple Silicon, AMD GPUs on macOS)
- ✅ AMD OpenCL (RX 580, RDNA, CDNA architectures)
- ✅ Intel Arc OpenCL
- ✅ CPU fallback (all platforms)

## Configuration Sharing

The unified plugin uses a single shared configuration:

### Parameters
All parameters are defined in [`src/FadedBalancerParams.h`](src/FadedBalancerParams.h):
- **Main Controls**: Fade Correction, Mixing Strength, Donor Luminance
- **Global LGGO**: Offset, Shadows, Midtones, Highlights
- **Per-Channel LGGO**: Red, Green, Blue adjustments
- **Channel Mixer**: RGB matrix transformation
- **Channel Operations**: Darken/Lighten with other channels
- **Advanced Tools**: Channel replacement, removal, isolation
- **Output Options**: Cineon log encoding, gain

### Templates
User templates are stored in a shared location:
- **macOS**: `~/Documents/FadedBalancerPro/Templates/`
- **Windows**: `%USERPROFILE%\Documents\FadedBalancerPro\Templates\`
- **Linux**: `~/Documents/FadedBalancerPro/Templates/`

### Presets
All builds include the same 10 film restoration presets:
1. Red Compress Mid
2. Balanced Aggregate
3. Red Compress Hi Lift
4. Red Comp Blue Tweak
5. Heavy Red Crush
6. Mild Corrective
7. Neutral Red Mid Tweak
8. Strong Red Compress
9. Neg Offset Blue Cut
10. Highlight Lift Blue Shadow

## Advantages of Unified Build

### For Users
1. **Single Installation**: One plugin works everywhere
2. **Automatic Optimization**: Always uses the fastest available GPU
3. **Seamless Upgrades**: No need to manage multiple plugin versions
4. **Cross-Platform Projects**: Same plugin identifier across all platforms

### For Developers
1. **Shared Codebase**: Parameters defined once in header file
2. **Easier Maintenance**: Single source of truth for all backends
3. **Consistent Behavior**: Same processing pipeline regardless of GPU
4. **Better Testing**: Test all backends with one build

## Technical Details

### Source Files
- **Main Implementation**: `src/FadedBalancerPro_Unified.cpp`
- **Shared Parameters**: `src/FadedBalancerParams.h`
- **CUDA Kernel**: `src/FadedBalancerCUDA.cu`
- **Metal Kernel**: `src/FadedBalancerMetal_Kernel.h`
- **OpenCL Kernel**: `src/FadedBalancerOpenCL.cl`

### Compile-Time Flags
```cpp
#define WITH_CUDA   1  // CUDA support enabled
#define WITH_METAL  1  // Metal support enabled (macOS only)
#define WITH_OPENCL 1  // OpenCL support enabled
```

### Backend Detection Logic
The plugin detects backends in this order:

1. **CUDA Check**: Query `cudaGetDeviceCount()`
2. **Metal Check**: Query `MTLCreateSystemDefaultDevice()` (macOS)
3. **OpenCL Check**: Query `clGetPlatformIDs()`
4. **CPU Fallback**: Always available

## Performance Comparison

Typical performance on 4K footage (3840×2160):

| Backend | GPU | FPS (approx) | Speedup vs CPU |
|---------|-----|--------------|----------------|
| CUDA | NVIDIA RTX 4090 | 240+ fps | 60x |
| CUDA | NVIDIA RTX 3080 | 180+ fps | 45x |
| Metal | Apple M1 Max | 150+ fps | 38x |
| Metal | Apple M1 | 90+ fps | 23x |
| OpenCL | AMD RX 6900 XT | 120+ fps | 30x |
| OpenCL | Intel UHD 770 | 30+ fps | 8x |
| CPU | AMD Ryzen 9 5950X | 4 fps | 1x (baseline) |

*Note: Performance varies based on complexity of parameter settings*

## Troubleshooting

### Plugin Not Detecting GPU

**Check logs** in your host application (DaVinci Resolve, Nuke, etc.):
- Look for `[FadedBalancer Unified]` messages
- Verify which backend is being selected

**macOS Metal Issues:**
```bash
# Check if Metal is available
system_profiler SPDisplaysDataType | grep "Metal"
```

**CUDA Issues (Windows/Linux):**
```bash
# Check CUDA installation
nvidia-smi
nvcc --version
```

**OpenCL Issues:**
```bash
# macOS
system_profiler SPDisplaysDataType | grep OpenCL

# Linux
clinfo
```

### Migrating from Deprecated Standalone Builds

If you previously installed deprecated standalone variants (CPU-only, Metal-only, CUDA-only, OpenCL-only):

1. **Remove all old plugin bundles** from your OFX plugins directory
2. **Install only the unified version**: `FadedBalancerPro.ofx.bundle`
3. **Restart your host application** to load the new unified plugin

The unified plugin replaces all previous standalone builds with better performance and automatic GPU detection.

**Old bundle names to remove:**
- `FadedBalancerProCPU.ofx.bundle` (deprecated)
- `FadedBalancerProMetal.ofx.bundle` (deprecated)
- `FadedBalancerProCUDA.ofx.bundle` (deprecated)
- `FadedBalancerProOpenCL.ofx.bundle` (deprecated)

## Support

For issues, questions, or contributions:
- **GitHub**: https://github.com/fabiocolor/Faded-Balancer-OFX
- **Email**: info@fabiocolor.com
- **Documentation**: See `/docs` directory for technical details

## License

Released under the MIT License. See `LICENSE`.

---

**Version**: 1.6.0
**Last Updated**: December 2024

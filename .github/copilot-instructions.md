# Faded Balancer Pro - AI Coding Guidelines

## Project Overview
Faded Balancer Pro is an OFX plugin for professional film restoration, specifically designed to correct chromogenic dye fading in scanned film. It uses a **unified multi-GPU build** with automatic GPU backend detection (CUDA, Metal, OpenCL, CPU) and provides **full DCTL v1.6.0 parity** - all presets and processing produce pixel-perfect identical results.

## Architecture
- **Framework**: OpenFX (OFX) plugin standard with `ofxs*` support library
- **Build Type**: Unified multi-GPU build (ONLY supported version - standalone builds are deprecated)
- **GPU Backends**: Automatic runtime detection: CUDA → Metal → OpenCL → CPU fallback
- **DCTL Parity**: All implementations verified to match original v1.6.0 DCTL reference exactly
- **Build System**: CMake with `-DUSE_UNIFIED=ON` flag (default)
- **Bundle Structure**: Cross-platform `.ofx.bundle` format
- **Plugin Registration**: Standard OFX `getPluginIDs()` pattern for host discovery
- **Plugin ID**: `com.fabiocolor.FadedBalancer` (single unified plugin)

## Critical Workflows

### Building

**Current (Unified - ONLY supported):**
```bash
# macOS
./build_unified_macos.sh --clean --install

# Windows
.\build_unified.ps1

# Linux
mkdir build_unified && cd build_unified
cmake .. -DUSE_UNIFIED=ON -DCMAKE_BUILD_TYPE=Release
cmake --build . -j$(nproc)
```

**Deprecated (DO NOT USE):**
- Standalone CPU-only, Metal-only, CUDA-only, OpenCL-only builds are deprecated
- Old build scripts in `archive_old_versions/` are for historical reference only

### Installation
```bash
# macOS
./install.sh

# Windows (auto-elevates for admin)
.\install.ps1

# Linux
sudo ./install.sh
```

### Testing
- Manual testing in OFX hosts: DaVinci Resolve, Natron, Nuke
- Unified plugin ID: `com.fabiocolor.FadedBalancer`
- Verify GPU backend in host logs: `[FadedBalancer Unified] Using <backend>`

## Key Patterns

### Parameter System
- Complete v1.6.0 parameter set with 39+ controls including shadow/highlight targeting
- Preset system with 10 predefined film correction looks
- LGGO (Lift/Gamma/Gain/Offset) processing per channel
- Channel mixing with darken/lighten operations
- Channel replacement and removal modes
- Choice parameters use 0-based indexing with `appendOption()`

### Processing Pipeline
```cpp
// 1. Global LGGO adjustments
applyLGGO(r, g, b, globalOffset, globalShadows, globalMidtones, globalHighlights);

// 2. Fade correction (contrast + saturation boost)
applyFadeCorrection(r, g, b, fadeCorrection);

// 3. Per-channel LGGO with optional luminance preservation
applyLGGO(r, g, b, red/green/blue_Offset, Shadows, Midtones, Highlights);

// 4. Channel mixing (min/max operations)
if (redDarkenWith == 1) r = min(r, g); // With Green

// 5. Channel replacement
if (copyRedSource == 1) r = g; // From Green

// 6. Channel removal
if (channelRemovalMode == 1) r = 0.0f; // Remove Red

// 7. Output transform (optional Cineon log)
if (outputToCineon) rgb = linearToCineon(rgb);
```

### Unified GPU Implementation
- Single plugin binary with runtime GPU backend detection
- Automatic backend selection: CUDA → Metal → OpenCL → CPU fallback
- All backends share identical parameter structure and processing logic
- GPU kernels: `FadedBalancerCUDA.cu`, `FadedBalancerMetal_Kernel.h`, `FadedBalancerOpenCL.cl`
- Main implementation: `src/FadedBalancerPro_Unified.cpp`

### Bundle Structure
- Unified: `FadedBalancerPro.ofx.bundle` (ONLY supported version)
- OpenCL kernel embedded in `Contents/Win64/` or platform-specific directory
- No `Info.plist`/`PkgInfo` files (interferes with Resolve)

## Development Conventions

### File Organization
- `src/`: Main implementation (Unified) and GPU kernels (CUDA, Metal, OpenCL)
- `lib/`: OpenFX support library (ofxs* files)
- `include/`: OpenFX headers
- `build_unified/`: CMake build artifacts and final bundle

### CMake Configuration
```cmake
# Unified build (default and only supported):
cmake .. -DUSE_UNIFIED=ON -DCMAKE_BUILD_TYPE=Release

# Automatically detects and includes available GPU backends:
# - CUDA (if CUDA Toolkit found)
# - Metal (if on macOS)
# - OpenCL (if OpenCL SDK found)
# - CPU (always included)
```

### Parameter Definitions
- All parameters defined in `describeInContext()` with consistent naming
- Script names match variable names (e.g., `fadeCorrection`)
- Ranges and defaults match v1.5.0 specification
- Choice parameters use 0-based indexing with `appendOption()`

### Error Handling
- Flexible image validation (don't require exact format matches)
- Abort checks in processing loops
- Safe math operations (prevent NaN/infinity)

## Integration Points

### OFX Hosts
- DaVinci Resolve (primary target)
- Natron, Nuke (secondary)
- Plugin discovery requires clean bundle metadata

### Platform Frameworks
- **Windows**: CUDA runtime (NVIDIA), OpenCL (AMD/Intel/NVIDIA)
- **macOS**: Metal.framework, OpenCL, Foundation.framework, CoreGraphics.framework
- **Linux**: CUDA runtime (NVIDIA), OpenCL (AMD/Intel/NVIDIA)

### Build Dependencies
- CMake 3.18+
- C++17 compiler (MSVC, Clang, GCC)
- CUDA Toolkit 11.0+ (optional, for CUDA support)
- OpenCL SDK (optional, for OpenCL support)
- macOS universal binaries (arm64 + x86_64)

## Common Pitfalls

### Deprecated Standalone Builds
- DO NOT use CPU-only, Metal-only, CUDA-only, or OpenCL-only standalone builds
- ONLY the unified build is supported and maintained
- Remove old standalone bundles to avoid conflicts
- Use `install.ps1` (Windows) or `install.sh` (macOS/Linux) for proper installation

### Bundle Management
- Use only `FadedBalancerPro.ofx.bundle` (unified version)
- Clean old bundles before installing new ones
- Remove `Info.plist` files that break Resolve discovery

### GPU Backend Detection
- Plugin automatically detects best available GPU at runtime
- Check host logs for `[FadedBalancer Unified] Using <backend>` messages
- CUDA requires NVIDIA CUDA Toolkit installed before building
- OpenCL requires GPU drivers with OpenCL support
- Metal requires macOS 10.13+ with Metal-capable GPU

### Parameter Synchronization
- All GPU backends share identical parameter definitions from `src/FadedBalancerParams.h`
- Preset definitions must match exactly across all backends
- Processing pipeline order must be identical

### Host Compatibility
- Support multiple pixel formats (RGBA, RGB, Alpha)
- Handle various bit depths (UByte, UShort, Float)
- Flexible context support (Filter, General)

## Key Files
- `CMakeLists.txt`: Build configuration with unified multi-GPU support
- `build_unified_macos.sh`: macOS unified build script
- `build_unified.ps1`: Windows unified build script
- `install.ps1`: Windows installation script (auto-elevates for admin)
- `install.sh`: macOS/Linux installation script
- `src/FadedBalancerPro_Unified.cpp`: Main unified implementation
- `src/FadedBalancerParams.h`: Shared parameter definitions
- `src/FadedBalancerCUDA.cu`: CUDA GPU kernel
- `src/FadedBalancerMetal_Kernel.h`: Metal GPU kernel
- `src/FadedBalancerOpenCL.cl`: OpenCL GPU kernel
- `README.md`: User documentation and quick start guide
- `README_UNIFIED_BUILD.md`: Technical documentation for unified build</content>
<parameter name="filePath">/Users/fabiobedoya/Library/CloudStorage/OneDrive-Personal/Faded-Balancer-OFX/.github/copilot-instructions.md
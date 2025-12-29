# Faded Balancer Pro - AI Coding Guidelines

## Project Overview
Faded Balancer Pro is an OFX plugin for professional film restoration, specifically designed to correct chromogenic dye fading in scanned film. It provides CPU, Metal GPU, CUDA GPU, and OpenCL GPU implementations with **full DCTL v1.6.0 parity** - all presets and processing produce pixel-perfect identical results.

## Architecture
- **Framework**: OpenFX (OFX) plugin standard with `ofxs*` support library
- **Implementations**: Multi-path architecture with CPU, Metal GPU, CUDA GPU, and OpenCL GPU variants
- **DCTL Parity**: All implementations verified to match original v1.6.0 DCTL reference exactly
- **Build System**: CMake with conditional compilation based on `USE_METAL` flag
- **Bundle Structure**: macOS `.ofx.bundle` format with Contents/MacOS binary and Contents/Resources for Metal shaders
- **Plugin Registration**: Standard OFX `getPluginIDs()` pattern for host discovery

## Critical Workflows

### Building
```bash
# Build both versions (default)
./build_and_test.sh --both

# Build specific version
./build_and_test.sh --cpu    # CPU only
./build_and_test.sh --gpu    # Metal GPU only
```

The build script:
1. Modifies `CMakeLists.txt` to set `SOURCE_FILE` and `USE_METAL` variables
2. Cleans and rebuilds in `build/` directory
3. Creates macOS bundle structure
4. Installs to `~/Library/OFX/Plugins/` and `/Library/OFX/Plugins/`
5. Removes problematic `Info.plist` and `PkgInfo` files that interfere with Resolve discovery

### Testing
- Manual testing only (automated tests removed)
- Test in OFX hosts: DaVinci Resolve, Natron, Nuke
- CPU plugin ID: `com.fabiocolor.FadedBalancer`
- Metal plugin ID: `com.fabiocolor.FadedBalancerMetal`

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

### Metal GPU Implementation
- Runtime Metal shader compilation from `FadedBalancerMetal.metal`
- Shader copied to bundle Resources at build time
- Identical parameter structure and processing logic as CPU version
- Objective-C++ compilation (`.mm` extension) for Metal integration
- Embedded kernel source compiled at runtime via `MTLLibrary`

### Bundle Management
- CPU: `FadedBalancerPro.ofx.bundle`
- Metal: `FadedBalancerProMetal.ofx.bundle`
- Bundle names must differ to avoid conflicts
- Metal shaders embedded in `Contents/Resources/`
- No `Info.plist`/`PkgInfo` files (interferes with Resolve)

## Development Conventions

### File Organization
- `src/`: Main implementations (CPU, Metal, Metal shader)
- `lib/`: OpenFX support library (ofxs* files)
- `include/`: OpenFX headers
- `build/`: CMake build artifacts and final bundles

### CMake Configuration
```cmake
# Switch implementations by setting these variables:
set(SOURCE_FILE "src/FadedBalancerPro_CPU.cpp")  # or _Metal.cpp
set(USE_METAL OFF)  # or ON

# Metal-specific linking
if(USE_METAL)
    target_link_libraries(FadedBalancerPro ${METAL_FRAMEWORK} ${FOUNDATION_FRAMEWORK})
    set_source_files_properties(${SOURCE_FILE} PROPERTIES COMPILE_FLAGS "-x objective-c++")
endif()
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

### macOS Frameworks
- Metal.framework (GPU version)
- Foundation.framework (both versions)
- CoreGraphics.framework (both versions)

### Build Dependencies
- CMake 3.18+
- C++17 compiler (Clang, GCC, MSVC)
- macOS universal binaries (arm64 + x86_64)

## Common Pitfalls

### Bundle Conflicts
- CPU and Metal versions must have different bundle names
- Clean old bundles before installing new ones
- Remove `Info.plist` files that break Resolve discovery

### Metal Compilation
- Use Objective-C++ (`.mm`) for Metal host code
- Shader compilation happens at runtime
- Metal shaders must be in bundle Resources

### Parameter Synchronization
- CPU and Metal versions must have identical parameter sets
- Preset definitions must match exactly
- Processing pipeline order must be identical

### Host Compatibility
- Support multiple pixel formats (RGBA, RGB, Alpha)
- Handle various bit depths (UByte, UShort, Float)
- Flexible context support (Filter, General)

## Key Files
- `CMakeLists.txt`: Build configuration with implementation switching
- `build_and_test.sh`: Complete build and deployment workflow
- `src/FadedBalancerPro_CPU.cpp`: Reference CPU implementation
- `src/FadedBalancerMetal.metal`: Metal shader (runtime compiled)
- `README.md`: User documentation and quick start guide</content>
<parameter name="filePath">/Users/fabiobedoya/Library/CloudStorage/OneDrive-Personal/Faded-Balancer-OFX/.github/copilot-instructions.md
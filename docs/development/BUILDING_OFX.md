# Building the Faded Balancer OFX Plugin (VERIFIED WORKING METHOD - August 21, 2025)

## 🎉 BREAKTHROUGH DISCOVERY: Binary Extension Critical

**ROOT CAUSE IDENTIFIED:** Plugin must have `.ofx` extension on binary file!

### ✅ Working Pattern (Like GainPlugin.ofx, TemporalBlurPlugin.ofx):
```
FadedBalancerPro.ofx.bundle/
└── Contents/
    └── MacOS/
        └── FadedBalancerPro.ofx  # ← .ofx extension REQUIRED
```

### ❌ Broken Pattern (Our previous attempt):
```
FadedBalancerPro.ofx.bundle/
└── Contents/
    └── MacOS/
        └── FadedBalancerPro      # ← Missing .ofx extension
```

## Quick Start ✅

### Prerequisites
- **macOS:** Xcode Command Line Tools
- **CMake:** Version 3.18 or higher
- **OFX Support Library:** Included locally in `include/` and `lib/`

### Proven Build Process (VERIFIED WORKING)
```bash
# Navigate to project root
cd /path/to/Faded-Balancer-OPEN-FX

# Build with correct configuration
cd build
make clean
make

# CRITICAL: Remove metadata files that interfere with discovery
rm -rf FadedBalancerPro.ofx.bundle/Contents/Info.plist
rm -rf FadedBalancerPro.ofx.bundle/Contents/PkgInfo

# Verify correct structure
ls -la FadedBalancerPro.ofx.bundle/Contents/MacOS/
# Should show: FadedBalancerPro.ofx (with .ofx extension)

# Install to OFX plugin directories
sudo cp -R FadedBalancerPro.ofx.bundle "/Library/OFX/Plugins/"
cp -R FadedBalancerPro.ofx.bundle "$HOME/Library/OFX/Plugins/"
```

**Result:** Plugin appears in DaVinci Resolve Color > Effects as "FadedBalancerPro" with working UI!

## Architecture: What Works ✅

### Working Foundation
- **Base Implementation:** `src/FadedBalancerMinimal.cpp` (CONFIRMED WORKING)
- **Library Approach:** OFX Support Library (high-level C++ wrappers)
- **Plugin Identity:** `com.fabiocolor.FadedBalancer`
- **Bundle Structure:** No Info.plist (CONFIRMED interferes with discovery)
- **Binary Extension:** MUST have `.ofx` extension (BREAKTHROUGH DISCOVERY)
- **Plugin Category:** "Color" (not custom grouping names)

### Critical Decisions (CONFIRMED WORKING)
1. **Binary Extension:** `OUTPUT_NAME FadedBalancerPro.ofx` in CMakeLists.txt
2. **Clean Bundle:** Remove Info.plist and PkgInfo after build
3. **OFX Support Library:** Eliminates compilation and discovery issues
4. **Simple Parameter Hierarchy:** Flat structure for DaVinci Resolve compatibility
5. **Universal Binary:** arm64/x86_64 with proper symbol visibility

## Current Working Configuration

### File Structure (VERIFIED WORKING)
```
src/FadedBalancerMinimal.cpp   # ✅ Working implementation (CONFIRMED)
src/FadedBalancerSimple.cpp    # ❌ Previous version (deprecated)
CMakeLists.txt                 # ✅ Updated for .ofx extension
include/                       # OFX Support Library headers
lib/                          # OFX Support Library source files
build/FadedBalancerPro.ofx.bundle/Contents/MacOS/FadedBalancerPro.ofx  # ✅ WORKING output
```

### Build Settings (VERIFIED)
```cmake
# CRITICAL: Binary must have .ofx extension
set_target_properties(FadedBalancerPro PROPERTIES
  OUTPUT_NAME FadedBalancerPro.ofx
  PREFIX ""
  SUFFIX ""
  LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/FadedBalancerPro.ofx.bundle/Contents/MacOS")

# Universal binary for macOS
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64")

# Proper symbol visibility
target_compile_options(FadedBalancerPro PRIVATE -fvisibility=hidden)
```

## Deployment

### Automatic Discovery
DaVinci Resolve automatically finds the plugin when built correctly:
1. Plugin builds to `build/FadedBalancerPro.ofx.bundle`
2. Host scans standard OFX directories
3. Plugin appears in Color > Effects panel

### Manual Installation (if needed)
```bash
# User directory
cp -r build/FadedBalancerPro.ofx.bundle ~/Library/OFX/Plugins/

# System directory (requires admin)
sudo cp -r build/FadedBalancerPro.ofx.bundle /Library/OFX/Plugins/
```

## What Doesn't Work ❌

### Deprecated Approaches
```
src/Plugin.cpp                # Raw OFX C API (compilation issues)
src/Parameters.cpp             # Raw OFX approach (complex)
src/Processor.cpp              # Raw OFX approach (discovery problems)
resources/Info.plist           # Interferes with plugin discovery
```

### Failed Strategies
1. **Raw OFX C API:** Too complex, causes host discovery failures
2. **Complex Parameter Groups:** Nested hierarchies cause UI layout problems
3. **Manual Plugin Registration:** Host discovery fails without OFX Support Library

## Algorithm Implementation (v1.4.0)

### Reference Source
- **Primary:** `dctl_reference/FadedBalancerOFXv1.4.0.dctl`
- **Processing Pipeline:** Presets → Global → Fade → Per-Channel → Mixing → Replace → Removal → Output

### Core Functions to Implement
```cpp
// From v1.4.0 DCTL
float safe_pow(float x, float y);
float3 applyLGGO(float3 col, float3 offset, float3 shadows, float3 midtones, float3 highlights);
float3 applyFadeCorrection(float3 col, float fadeCorrection);
float linearToCineon(float linear);
```

### Parameter Set (23 total)
- 1 Preset selector (10 Eastman film stock modes)
- 5 Global controls (offset, shadows, midtones, highlights, fade correction)
- 12 Per-channel RGB controls (offset, shadows, midtones, highlights × 3)
- 6 Channel mixing controls (darken/lighten × 3)
- 3 Channel replacement controls
- 2 Output controls (removal mode, Cineon output)

## Testing & Validation

### Professional Testing Framework (REQUIRED after every build)
```bash
# ALWAYS run after building - Quick validation (30 seconds)
python3 tests/automation/master_test_runner.py --basic-only

# Before releases - Full comprehensive testing (5-10 minutes)  
python3 tests/automation/master_test_runner.py

# Development workflow - Fast validation
python3 tests/automation/quick_test.py
```

### Automated Testing Phases
1. **Basic Validation** (Always Required)
   - Plugin installation verification (CPU + GPU versions)
   - Host application detection (Resolve, Natron, Nuke)
   - Binary architecture validation (Universal: arm64 + x86_64)
   - OFX symbols presence verification

2. **Host Rendering Tests** (Professional Grade)
   - Nuke headless automation with parameter testing
   - Natron headless automation with rendering validation
   - Actual plugin processing verification with test footage

3. **Advanced Testing** (Production Quality)
   - CPU vs GPU render output comparison
   - DaVinci Resolve Fusion composition testing
   - UI automation for plugin interfaces
   - Performance benchmarking between versions

### Legacy Testing Methods
```cpp
// Identity Test - Basic algorithm validation
if (all_parameters_at_default) {
    output = input; // Identity transformation required
}
```

### Manual Host Verification (if automated tests pass)
1. Plugin loads without errors in DaVinci Resolve
2. All 59 parameters appear in UI correctly
3. Parameter changes update preview in real-time
4. No crashes during processing with various footage types
5. Preset dropdown shows all 10 film stock modes

### Film Restoration Quality Validation
1. Preset modes apply correct Eastman film stock corrections
2. Fade correction restores contrast and saturation properly
3. Per-channel adjustments maintain color relationships
4. Luminance preservation maintains brightness consistency

## Troubleshooting (UPDATED WITH FINDINGS)

### Plugin Loads But No UI (SOLVED ✅)
- **Root Cause:** Missing `.ofx` extension on binary file
- **Solution:** Set `OUTPUT_NAME FadedBalancerPro.ofx` in CMakeLists.txt
- **Verification:** Check that binary is named `FadedBalancerPro.ofx`, not `FadedBalancerPro`

### Plugin Not Found (SOLVED ✅)
- **Root Cause:** Info.plist interference with DaVinci Resolve discovery
- **Solution:** Remove Info.plist and PkgInfo from bundle after build
- **Verification:** Bundle should only contain `Contents/MacOS/FadedBalancerPro.ofx`

### Plugin Not Visible in Effects Panel
1. **Binary Extension:** Verify `.ofx` extension exists
2. **Bundle Structure:** Remove Info.plist interference  
3. **Plugin Category:** Use "Color" not custom grouping
4. **Code Signing:** macOS may require signed plugins

### Build Failures  
1. **Missing Headers:** Check `include/` contains OFX Support Library
2. **Link Errors:** Verify OFX Support Library source files in `lib/`
3. **Architecture:** Confirm universal binary settings (arm64;x86_64)

### Runtime Issues
1. **Parameter Errors:** Use OFX Support Library parameter types
2. **Processing Failures:** Implement CPU fallback for GPU operations
3. **Memory Problems:** Proper image buffer management required

## References
- **Working Implementation:** `src/FadedBalancerSimple.cpp`
- **Algorithm Reference:** `dctl_reference/FadedBalancerOFXv1.4.0.dctl`
- **OFX Support Library:** Local headers in `include/`
- **Host Documentation:** `docs/development/hosts/resolve/README.md`


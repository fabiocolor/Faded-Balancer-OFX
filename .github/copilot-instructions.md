# Copilot Project Instructions — Faded-Balancer-PRO v1.4.0

Purpose: Enable AI coding agents to safely extend and maintain the C++ OFX plugin for film restoration.

## Big Picture
- **Target Host:** DaVinci Resolve (primary), with broad OFX host compatibility
- **Architecture:** C++ OFX plugin using OFX Support Library (NOT raw OFX C API)
- **Build Output:** Universal macOS binary `.ofx.bundle` with proper code signing
- **Core Algorithm:** Film restoration for chromogenic dye fading correction
- **Reference Implementation:** v1.4.0 DCTL (latest stable) in `dctl_reference/FadedBalancerOFXv1.4.0.dctl`

## Critical Architecture Decisions (LEARNED FROM IMPLEMENTATION)
### ✅ WORKING FOUNDATION - CONFIRMED WORKING
- **Use OFX Support Library:** `FadedBalancerMinimal.cpp` is the PROVEN WORKING foundation
- **Plugin Identity:** `com.fabiocolor.FadedBalancer` (unique identifier that works)
- **UI Visibility:** Appears in DaVinci Resolve Color > Effects under "FabioColor"
- **Binary Naming:** CRITICAL - Binary MUST have `.ofx` extension (e.g., `FadedBalancerPro.ofx`)
- **Bundle Structure:** Clean bundle with NO Info.plist (interferes with discovery)
- **Plugin Category:** "FabioColor" (company branding)
- **OFX Installation:** CRITICAL - Install to BOTH `/Library/OFX/Plugins/` AND `~/Library/OFX/Plugins/` for maximum compatibility

### ❌ AVOID THESE APPROACHES - CONFIRMED BROKEN
- **Raw OFX C API:** Complex, causes compilation and host discovery issues
- **Info.plist in bundle:** CONFIRMED to interfere with plugin discovery in DaVinci Resolve
- **Binary without .ofx extension:** Plugin loads but won't appear in UI
- **Complex parameter hierarchies:** Keep parameter structure flat and intuitive
- **Custom plugin groupings:** Plugin grouping can be company name like "FabioColor"

## DCTL Processing Pipeline (v1.4.0 Reference)
1. **Preset Application** → Modify local parameter copies (non-destructive to UI)
2. **Global Adjustments** → Offset, Shadows, Midtones, Highlights (affects luminance)
3. **Fade Correction** → Contrast and saturation restoration for faded film
4. **Per-Channel Processing** → RGB channel-specific LGGO (Lift, Gamma, Gain, Offset)
5. **Luminance Preservation** → Optional: maintain brightness after channel adjustments
6. **Channel Mixing** → Darken/Lighten composites between channels
7. **Channel Replacement** → Copy operations between RGB channels
8. **Channel Removal** → Mute channels for analysis
9. **Output Transform** → Optional Cineon log conversion for inspection

## Key Conventions
- **C++ Standard:** Modern C++11+ with cross-platform compatibility
- **OFX Support Library:** Always use high-level C++ wrappers, not raw C API
- **Parameter Naming:** Match v1.4.0 DCTL exactly including emoji prefixes for UI clarity
- **GPU Acceleration:** CUDA (Linux/Windows), Metal (macOS), OpenCL (fallback)
- **Thread Safety:** All processing must be GPU and multi-thread safe

## Film Restoration Context
- **Target Material:** Chromogenic color film with dye layer fading
- **Color Science:** RGB channel rebalancing to restore original color relationships
- **Workflow Integration:** Non-destructive correction in professional color grading
- **Preset System:** 10 predefined Eastman film stock corrections (non-destructive)

## Development Workflow
### ✅ WORKING BUILD PROCESS - VERIFIED AUGUST 2025
1. Use existing `CMakeLists.txt` (works with OFX Support Library)
2. **CRITICAL:** Set `OUTPUT_NAME FadedBalancerPro.ofx` (must include .ofx extension)
3. Build: `cd build && make` produces working `FadedBalancerPro.ofx.bundle`
4. **CRITICAL:** Remove Info.plist and PkgInfo from bundle after build
5. **CRITICAL OFX INSTALLATION:** Always install to BOTH locations to ensure compatibility:
   - System: `sudo cp -R plugin.ofx.bundle "/Library/OFX/Plugins/"`
   - User: `cp -R plugin.ofx.bundle "~/Library/OFX/Plugins/"`
   - Check for conflicts: Remove old versions from both locations before installing
   - Verify: `ls -la /Library/OFX/Plugins/ && ls -la ~/Library/OFX/Plugins/`
6. Deploy: Bundle appears automatically in DaVinci Resolve
7. Test: Plugin loads and shows UI successfully

### PARAMETER IMPLEMENTATION PATTERN
```cpp
// v1.4.0 Parameter Structure (STABLE REFERENCE)
static const std::string kParamFadeCorrectionName = "fadeCorrection";
static const std::string kParamFadeCorrectionLabel = "✨ Fade Correction";
// Default: 0.0f, Range: 0.0f to 1.0f, Step: 0.001f

// In describeInContext():
DoubleParamDescriptor* param = p_Desc.defineDoubleParam(kParamFadeCorrectionName);
param->setLabels(kParamFadeCorrectionLabel, kParamFadeCorrectionLabel, kParamFadeCorrectionLabel);
param->setDefault(0.0f);
param->setRange(0.0f, 1.0f);
param->setIncrement(0.001f);
param->setHint("Restore contrast & color fade");
```

## Safety & Validation
- **Identity Test:** Default parameters must produce input == output
- **NaN Prevention:** Use `std::max(value, 1e-9f)` before `pow()` operations
- **Range Clamping:** All outputs clamped to [0,1] for standard color ranges
- **Preset Non-Destructiveness:** Presets modify processing values, not UI sliders

## OFX Installation & Troubleshooting
### Plugin Discovery Order (DaVinci Resolve)
1. **User Directory:** `~/Library/OFX/Plugins/` (checked first)
2. **System Directory:** `/Library/OFX/Plugins/` (checked second)

### Installation Best Practices
- **Always install to BOTH directories** for maximum host compatibility
- **Use installation script:** `./tools/install_plugin.sh` automates proper dual installation
- **Check for conflicts:** Remove old versions from both locations before installing new ones
- **Verify architecture:** Ensure universal binary (x86_64 + arm64) with `file` command
- **Bundle validation:** No Info.plist files, only `.ofx` binary with correct extension

### Common Issues & Solutions
- **Plugin not appearing:** Check both directories for conflicting versions
- **Wrong version loading:** User directory takes precedence, check timestamps
- **Host can't find plugin:** Verify binary has `.ofx` extension and correct permissions

## File Structure (CURRENT WORKING STATE - AUGUST 2025)
```
src/FadedBalancerMinimal.cpp   # ✅ WORKING OFX Support Library implementation
src/FadedBalancerSimple.cpp    # ❌ Previous version (deprecated)
src/Plugin.cpp                # ❌ Raw OFX approach (deprecated)
src/Parameters.cpp             # ❌ Raw OFX approach (deprecated)  
src/Processor.cpp              # ❌ Raw OFX approach (deprecated)
dctl_reference/FadedBalancerOFXv1.4.0.dctl  # ✅ STABLE algorithm reference
CMakeLists.txt                 # ✅ WORKING build configuration (updated for .ofx extension)
build/FadedBalancerPro.ofx.bundle/Contents/MacOS/FadedBalancerPro.ofx  # ✅ WORKING plugin output
```

## Authoritative References
- **Primary Algorithm:** `dctl_reference/FadedBalancerOFXv1.4.0.dctl` (latest stable)
- **Working Code:** `src/FadedBalancerSimple.cpp` (proven OFX Support Library approach)
- **OFX Support Library:** Headers in `include/` directory (local copy)
- **Build System:** `CMakeLists.txt` (configured for Universal macOS binary)

## Implementation Status (AUGUST 21, 2025)
### ✅ COMPLETED & VERIFIED
- Plugin compilation and deployment
- DaVinci Resolve UI visibility and loading (**CONFIRMED WORKING**)
- Basic OFX Support Library integration
- Universal macOS binary with code signing
- Unique plugin identifier system
- **BREAKTHROUGH: Binary .ofx extension requirement identified and implemented**
- **Core film restoration algorithm working (CPU-based)**
- **Real-time processing in DaVinci Resolve confirmed**

### 🔄 IN PROGRESS  
- Complete v1.4.0 DCTL algorithm implementation (core features working)
- Full parameter set from v1.4.0 reference (basic set implemented)
- Film restoration processing pipeline (foundation working)

### 📋 PENDING
- GPU kernel implementations (CUDA/Metal/OpenCL) for performance
- Comprehensive preset system (10 Eastman film stocks) - basic presets working
- Performance optimization for real-time grading

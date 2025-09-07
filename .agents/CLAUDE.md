# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Overview

FadedBalancer Pro is a professional OpenFX plugin for film restoration and color correction, specifically designed for balancing RGB channels and correcting faded film scans. It's production-ready software used by professional colorists in DaVinci Resolve and other OFX hosts.

## Build Commands

### Standard Build & Install
```bash
# Configure and build
mkdir -p build && cd build && cmake .. && make -j8

# Install plugins to OFX directories
cp -R *.ofx.bundle ~/Library/OFX/Plugins/

# ALWAYS test after building
python3 ../tests/automation/master_test_runner.py --basic-only
```

### macOS-Specific Build (If Available)
```bash
# Use optimized macOS build script (if exists)
./tools/build_macOS.sh
./tools/install_plugin_macOS.sh

# Test installation
python3 tests/automation/master_test_runner.py --basic-only
```

### Clean Rebuild
```bash
cd build
rm -rf *
cmake ..
make -j8

# Install and test
cp -R *.ofx.bundle ~/Library/OFX/Plugins/
python3 ../tests/automation/master_test_runner.py --basic-only
```

### Switch Between CPU and GPU Versions
Edit `CMakeLists.txt` (lines 16-22) to toggle between:
- **CPU Version** (default): `set(SOURCE_FILE "src/FadedBalancerPro_CPU.cpp")` and `set(USE_METAL OFF)`
- **GPU Version**: `set(SOURCE_FILE "src/FadedBalancerPro_Metal_Test.cpp")` and `set(USE_METAL ON)`

After switching, perform a clean rebuild.

## Testing & Validation

### Professional Testing Framework
**ALWAYS run comprehensive tests after building new versions:**

```bash
# Quick validation (30 seconds) - Run after every build
python3 tests/automation/master_test_runner.py --basic-only

# Full comprehensive testing (5-10 minutes) - Before releases
python3 tests/automation/master_test_runner.py

# Development workflow testing
python3 tests/automation/quick_test.py
```

### Testing Phases
1. **Basic Validation** (Always Required)
   - Plugin installation verification (CPU + GPU versions)
   - Host application detection (Resolve, Natron)
   - Binary architecture validation (Universal: arm64 + x86_64)
   - OFX symbols presence

2. **Host Rendering Tests** (Professional Grade)
   - Nuke headless automation with parameter testing
   - Natron headless automation with rendering validation
   - Actual plugin processing verification

3. **Advanced Testing** (Production Quality)  
   - CPU vs GPU render output comparison
   - DaVinci Resolve Fusion composition testing
   - UI automation for plugin interfaces
   - Performance benchmarking

### CI/CD Integration
Tests are designed for continuous integration:
- Exit code 0 = SUCCESS (safe to deploy)
- Exit code 1 = FAILURE (critical issues found)
- JSON + human-readable reports in `tests/results/`

### Legacy Testing Tools
```bash
# Legacy preset validation
python3 tools/validate_presets.py docs/resources/presets/presets.json

# Legacy build verification (superseded by new framework)
../tools/install_plugin.sh
```

## Architecture Overview

### Current Implementation Status
- **v1.4.0 CPU**: Complete production implementation with all 59 parameters and 10 presets
- **Metal GPU**: Working foundation with basic features (full port in progress)

### Core Source Files
- **`src/FadedBalancerPro_CPU.cpp`**: Complete v1.4.0 implementation (production)
- **`src/FadedBalancerPro_Metal_Test.cpp`**: Metal GPU test version with working acceleration
- **`src/FadedBalancerMetal.metal`**: Complete Metal compute shaders
- **`dctl_reference/FadedBalancerOFXv1.4.0.dctl`**: Authoritative algorithm reference

### Plugin Processing Pipeline (7 Stages)
1. **Preset Application** → Non-destructive internal parameter modification
2. **Global Adjustments** → Offset, Shadows, Midtones, Highlights
3. **Fade Correction** → Contrast curve + saturation restoration
4. **Per-Channel Processing** → RGB channel-specific LGGO (Lift, Gamma, Gain, Offset)
5. **Luminance Preservation** → Optional brightness maintenance
6. **Channel Mixing** → Darken/Lighten composites using min/max operations
7. **Channel Operations** → Replace/removal + optional Cineon log output

### OpenFX Integration
- Uses OFX Support Library (high-level C++ wrappers, not raw C API)
- Plugin IDs: `com.fabiocolor.FadedBalancer` (CPU) / `com.fabiocolor.FadedBalancerTestMetalFixed` (GPU)
- Universal macOS binary with automatic code signing
- Dual installation (system + user directories) for maximum compatibility

## Development Rules

### Algorithm Compliance
All processing changes must match `dctl_reference/FadedBalancerOFXv1.4.0.dctl` exactly. This is the authoritative reference implementation.

### OpenFX Development
Always reference `docs/development/reference/openfx-main/` (official Academy Software Foundation examples) before making OpenFX-related changes. See `docs/development/OFFICIAL_EXAMPLES_COMPLIANCE.md` for mandatory compliance patterns.

### GPU Implementation
Follow official GPUGain patterns from Academy examples. Use host-provided Metal command queue, not custom device creation.

### Metal GPU Patterns
- Use `mathMode` with runtime detection (not deprecated `fastMathEnabled`)
- Host-provided command queue integration
- Resource management following official examples

## Key Documentation

### Development Documentation
- **`docs/development/ROADMAP.md`**: Future versions (v1.5.0, v2.0.0)
- **`docs/development/BUILDING_OFX.md`**: Complete build process documentation
- **`docs/development/OFFICIAL_EXAMPLES_COMPLIANCE.md`**: Mandatory OpenFX compliance guide
- **`.github/copilot-instructions.md`**: Complete development knowledge base

### Version Management
- **`SWITCHING_VERSIONS.md`**: Guide for switching between CPU/GPU implementations
- **Current**: v1.4.0 (production ready)
- **Next**: v1.5.0 Enhanced Preset System (presets modify UI sliders)

## Installation Verification

After building and installing, verify the plugin appears in:
**DaVinci Resolve → Color → Effects → FabioColor → FadedBalancer Pro**

The plugin should show 59 parameters organized into sections:
- Presets & Global Controls (11 parameters)
- Per-Channel Controls (12 parameters: 4×RGB)
- Channel Mixing (6 parameters)
- Channel Operations (4 parameters)
- Output Controls (2 parameters)
# FadedBalancer Pro - AI Agent Instructions (v1.5.0 Development)

Status: 🎉 **METAL PRO v1.4.0 WORKING** → Preparing for v1.5.0
Updated: September 7, 2025
Branch: `001-fadedbalancer-ofx`

## 🚀 MILESTONE ACHIEVED: Metal Pro v1.4.0 Production Ready!

**FadedBalancerProMetal.ofx** is now fully working with complete GPU acceleration! This major achievement provides:
- ✅ Full DCTL parity with CPU version
- ✅ Metal compute shader optimization  
- ✅ Production deployment in DaVinci Resolve
- ✅ Universal binary (ARM64 + x86_64)

With Metal Pro proven successful, the project now advances to v1.5.0 development based on specifications in `specs/001-fadedbalancer-ofx/`.

## v1.5.0 Specification Overview

The full specification, plan, and tasks are defined in `specs/001-fadedbalancer-ofx/`. All development must adhere to these documents.

- `spec.md`: Defines the high-level user stories and functional requirements.
- `plan.md`: Outlines the technical approach and project structure.
- `data-model.md`: Details the parameter and preset data model.
- `tasks.md`: Provides a detailed, ordered list of implementation tasks.
- `contracts/*.h`: Defines the plugin's public properties and parameter names for v1.5.0.

## Current Status: Working Implementations
- ✅ **CPU Version**: `FadedBalancerPro.ofx` - Production ready
- ✅ **Metal GPU Version**: `FadedBalancerProMetal.ofx` - **Production ready** 🚀
- 🏗️ **v1.5.0 in planning**: Multi-GPU, enhanced presets, TDD framework

## Key Features for v1.5.0
- **Multi-Platform GPU Support**: Extend beyond Metal to include CUDA and OpenCL
- **Advanced Preset System**: Enhanced JSON-based preset management  
- **Test-Driven Development**: Comprehensive testing framework
- **AI Chroma Enhancement**: Optional chroma-only AI features
- **Modular Architecture**: Refactored codebase structure

## Development Workflow & Rules

1.  **Follow the Tasks**: Adhere strictly to the task list in `specs/001-fadedbalancer-ofx/tasks.md`.
2.  **TDD is Mandatory**: Write failing tests in `tests/parity/` and `tests/unit/` before implementing features. The core parity test (`tests/parity/test_parity.cpp`) is the primary measure of success.
3.  **Algorithm Compliance**: All color processing logic must exactly match the `dctl_reference/FadedBalancerOFXv1.4.0.dctl` reference.
4.  **Code Structure**: Follow the new modular structure (`src/core/`, `src/gpu/`) as planned.
5.  **OpenFX Standards**: Reference `docs/development/reference/openfx-main/` for any OpenFX API questions.

## Build & Test Commands

### Primary Build Process
Use CMake and Make for all builds.

```bash
# Configure and build
mkdir -p build && cd build && cmake .. && make -j8

# Install the plugin (NEVER use sudo directly - always use osascript)
# macOS: osascript -e 'do shell script "cp -R *.ofx.bundle /Library/OFX/Plugins/" with administrator privileges'
# Windows: copy *.ofx.bundle "C:\Program Files\Common Files\OFX\Plugins\"
# Linux: cp -R *.ofx.bundle /usr/OFX/Plugins/
```

### Testing Framework
The new testing harness is central to this version.

```bash
# Run all tests (unit + parity) from the build directory
make test

# For more detailed testing, use the scripts in tests/automation/
python3 ../tests/automation/master_test_runner.py
```

## Key Files & Locations
- **Specification**: `specs/001-fadedbalancer-ofx/`
- **Source Code**: `src/` (to be refactored)
- **Unit Tests**: `tests/unit/`
- **Parity Tests**: `tests/parity/`
- **Algorithm Reference**: `dctl_reference/FadedBalancerOFXv1.4.0.dctl`

This update shifts the project focus from maintenance of v1.4.0 to the active development of v1.5.0. All agents should now use the new specs as the single source of truth.

## CRITICAL: Permission Management
- **NEVER use `sudo` directly** - it will fail without a terminal
- **ALWAYS use `osascript`** for admin privileges on macOS:
  ```bash
  osascript -e 'do shell script "command here" with administrator privileges'
  ```
- This applies to ALL system operations: installing plugins, copying to /Library, etc.

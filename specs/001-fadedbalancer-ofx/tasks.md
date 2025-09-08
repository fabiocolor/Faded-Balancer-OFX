# Tasks: FadedBalancer OpenFX Plugin

**Input**: Design documents from `/specs/001-fadedbalancer-ofx/`

## Format: `[ID] [P?] Description`
- **[P]**: Can run in parallel (different files, no dependencies)

## Phase 3.1: Setup & Core Structure
- [ ] T001 Configure `CMakeLists.txt` for the OFX plugin, including C/C++ standards and linking OpenFX headers.
- [ ] T002 Add GoogleTest as a dependency for unit testing.
- [ ] T003 [P] Configure `.clang-format` to enforce a consistent coding style.
- [ ] T004 Create the basic plugin structure in `src/FadedBalancerPro_CPU.cpp`, including the main entry point and required OFX actions.

## Phase 3.2: Tests First (TDD) ⚠️ MUST COMPLETE BEFORE 3.3
- [ ] T005 [P] Set up the parity test harness: a CLI tool in `tests/parity/` that can load the OFX plugin and process a fixture image.
- [ ] T006 [P] Create an automation script in `tests/parity/` to render a fixture image through the reference DCTL v1.4.0 in DaVinci Resolve.
- [ ] T007 Write the core parity comparison test in `tests/parity/test_parity.cpp` that compares the output of the OFX plugin with the DCTL render and asserts they are identical (using a 1e-6 tolerance). This test must fail initially.
- [ ] T008 Write unit tests in `tests/unit/test_colormath.cpp` for the core color math functions (lift, gamma, gain, offset). These tests must fail initially.

## Phase 3.3: Core Implementation (ONLY after tests are failing)
- [ ] T009 Implement the core color math functions in `src/core/ColorMath.h` and `src/core/ColorMath.cpp` using 32-bit float precision to make the unit tests pass.
- [ ] T010 In `src/FadedBalancerPro_CPU.cpp`, define all plugin parameters as specified in `data-model.md`.
- [ ] T011 Implement the CPU rendering path in `src/FadedBalancerPro_CPU.cpp` to perform the color corrections, making the parity test pass for the Channel Balance feature.
- [ ] T012 Implement the bypass logic for all section toggles.
- [ ] T013 Implement the Channel Copy and Channel Removal features and update parity tests to cover them.

## Phase 3.4: GPU Acceleration
- [ ] T014 Define a common GPU backend interface in `src/gpu/GPUInterface.h`.
- [ ] T015 [P] Implement the Metal rendering path, including the `.metal` shader and the C++ host code in `src/gpu/MetalBackend.cpp`.
- [ ] T016 [P] Implement the CUDA rendering path in `src/gpu/CUDABackend.cu`.
- [ ] T017 [P] Implement the OpenCL rendering path in `src/gpu/OpenCLBackend.cpp`.
- [ ] T018 Implement the fallback logic in `src/FadedBalancerPro_CPU.cpp` to select the appropriate GPU backend or default to the CPU.

## Phase 3.5: Features & Polish
- [ ] T019 Implement the preset system to save/load parameters to/from a JSON sidecar file.
- [ ] T020 [P] Implement the optional AI chroma enhancement module, ensuring it operates only on chroma and is isolated from the core restoration logic.
- [ ] T021 [P] Write technical documentation: `HOST-NOTES.md` for host-specific quirks and `TECH-NOTES.md` for architectural details.
- [ ] T022 [P] Create a script to auto-generate the `PARITY-MATRIX.md` from the parity test results.

## Phase 3.6: Finalization
- [ ] T023 Conduct performance profiling for both CPU and GPU paths on 4K footage and optimize where necessary.
- [ ] T024 Finalize the CMake packaging configuration to create distributable OFX bundles for macOS, Windows, and Linux.
- [ ] T025 Manually execute all steps in `quickstart.md` to validate the build and installation process.

## Dependencies
- **T007, T008** must be complete and failing before **T009-T013** begin.
- **T014** must be complete before **T015, T016, T017**.
- Core implementation (**T009-T013**) should be complete before GPU acceleration (**T014-T018**).
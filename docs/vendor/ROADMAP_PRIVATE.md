MAINTAINER ONLY: This roadmap is private to maintainers. Public-facing docs should not link here.

# Private Roadmap (Feature Concepts for C++ OFX Plugin)

This roadmap outlines future development for the C++ OFX plugin. The features below are conceptual and will be implemented by porting the reference DCTL logic to C++ and the OFX API.

## Core Goal
Transition all features from the DCTL reference implementation into a high-performance, cross-platform C++ OFX plugin.

## Feature Porting Priority
The immediate roadmap is focused on porting the existing, validated features from the `.dctl` files into the C++ plugin. New feature development is secondary to achieving a stable, feature-complete C++ version.

### High Priority (Core Functionality)
- [ ] **C++ Build System:** Establish a robust build system (e.g., CMake) for Windows, macOS, and Linux.
- [ ] **OFX Plugin Structure:** Create the main plugin structure, entry points, and parameter definitions.
- [ ] **Image Processing Pipeline:** Port the entire DCTL image processing pipeline to C++ and GPU kernels (CUDA, Metal, OpenCL).
- [ ] **Presets:** Implement the non-destructive preset system.

### Medium Priority (UI and UX)
- [ ] **UI Layout:** Replicate the DCTL plugin's UI layout and control grouping using the OFX API.
- [ ] **Performance Optimization:** Profile and optimize the C++ and GPU code.

### Low Priority (New Features from DCTL Roadmap)
The following features, previously conceptualized for the DCTL, are now planned for the C++ OFX plugin after the core port is complete.

-   **Neutral-Pick Auto Scaling:** Automatically neutralize a user-picked gray.
-   **Auto Black/White Normalization:** Map picked black and white points.
-   **One-Click White Balance:** Fast global white balance.
-   **Highlight/Shadow-Restricted Mixing:** Tonal-range-limited channel mixing.
-   **True Cineon Log Conversion:** Match the DaVinci Resolve CST Cineon transform.

## Implemented Features (in DCTL reference)
- **Channel Mixer (v1.4.0)**: A 3x3 RGB channel mixer is present in the experimental DCTL and will be ported to the C++ plugin.

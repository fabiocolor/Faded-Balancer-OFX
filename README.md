# Faded Balancer PRO

![Version](https://img.shields.io/badge/version-v1.4.0%20Metal%20✅-green)
![Status](https://img.shields.io/badge/status-Metal%20Pro%20Working!-brightgreen)
![Branch](https://img.shields.io/badge/branch-001--fadedbalancer--ofx-blue)

A professional OFX plugin for balancing RGB channels and correcting faded film scans.

## 🎉 MILESTONE: Metal Pro v1.4.0 Working!

**FadedBalancerPro Metal** is now **production ready** with full GPU acceleration! This represents complete feature parity with the CPU version plus Metal compute performance.

✅ **Working Implementations:**
- **CPU Version** (`FadedBalancerPro.ofx`) - Production ready
- **Metal GPU Version** (`FadedBalancerProMetal.ofx`) - **Production ready** 🚀

The repository is now being prepared for **v1.5.0** development with enhanced multi-GPU support.

<p align="center">
  <a href="specs/001-fadedbalancer-ofx/spec.md">v1.5.0 Feature Spec</a> •
  <a href="specs/001-fadedbalancer-ofx/plan.md">Implementation Plan</a> •
  <a href="specs/001-fadedbalancer-ofx/tasks.md">Development Tasks</a>
</p>

## 🚀 v1.5.0 Development Status (Sept 2025)

The project is actively developing version 1.5.0, a significant update with a focus on a more robust and feature-rich implementation. All development is guided by the official specification documents.

### Key Features in Development for v1.5.0:
- **Full DCTL Parity**: Ensuring the CPU output is 1:1 with the `v1.4.0` DCTL reference.
- **Multi-Platform GPU Support**: Hardware acceleration for Metal, CUDA, and OpenCL.
- **Enhanced Preset System**: A dynamic system to save, load, and manage presets as JSON files.
- **Host Validation**: Manual verification in Resolve and Natron during development.
- **Modular Codebase**: Refactoring the source code for better maintainability.

## Quick Start (v1.5.0 Development Branch)

### Build Requirements
- CMake 3.18+ 
- A C++17 compatible compiler (MSVC, Clang, or GCC)

### Build
Use the build script to compile CPU and GPU variants and install to your user OFX directory (`~/Library/OFX/Plugins` on macOS):

```bash
# Build both CPU and GPU versions
bash ./build_and_test.sh --both

# Build only CPU
bash ./build_and_test.sh --cpu

# Build only GPU (Metal Pro - WORKING!)
bash ./build_and_test.sh --gpu
```

### Installation
The build script copies bundles to your user plugin directory automatically.

Manual installation (if needed) — bundles are in `build/`:

-   **macOS**: Copy `FadedBalancerPro.ofx.bundle` to `/Library/OFX/Plugins/`.
-   **Windows**: Copy `FadedBalancerPro.ofx.bundle` to `C:\Program Files\Common Files\OFX\Plugins\`.
-   **Linux**: Copy `FadedBalancerPro.ofx.bundle` to `/usr/OFX/Plugins/`.

After installation, the plugin will be available in your OFX host application (e.g., DaVinci Resolve, Natron, Nuke).

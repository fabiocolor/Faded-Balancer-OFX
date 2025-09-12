# Faded Balancer PRO

![Version](https://img.shields.io/badge/version-v1.4.0%20Metal%20✅-green)
![Status](https://img.shields.io/badge/status-Metal%20Pro%20Working!-brightgreen)
![Branch](https://img.shields.io/badge/builds-CPU%20%7C%20Metal-blue)

A professional OFX plugin for balancing RGB channels and correcting faded film scans.

## 🎉 Production-Ready Builds

**FadedBalancerPro** ships in two variants, both production-ready:
- CPU: `FadedBalancerPro.ofx`
- Metal GPU: `FadedBalancerProMetal.ofx`

## Quick Start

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

# Build only GPU (Metal)
bash ./build_and_test.sh --gpu
```

### Installation
The build script copies bundles to your user plugin directory automatically.

Manual installation (if needed) — bundles are in `build/`:

-   **macOS**: Copy `FadedBalancerPro.ofx.bundle` to `/Library/OFX/Plugins/`.
-   **Windows**: Copy `FadedBalancerPro.ofx.bundle` to `C:\Program Files\Common Files\OFX\Plugins\`.
-   **Linux**: Copy `FadedBalancerPro.ofx.bundle` to `/usr/OFX/Plugins/`.

After installation, the plugins will be available in your OFX host application (e.g., DaVinci Resolve, Natron, Nuke).

Identifiers in host:
- CPU: name "FadedBalancerPro" (ID `com.fabiocolor.FadedBalancer`)
- Metal: name "FadedBalancerPro Metal" (ID `com.fabiocolor.FadedBalancerMetal`)

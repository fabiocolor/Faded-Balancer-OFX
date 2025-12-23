# Faded Balancer PRO

![Version](https://img.shields.io/badge/version-v1.5.0%20Metal%20✅-green)
![Status](https://img.shields.io/badge/status-Metal%20%26%20DCTL%20Parity%20✅-brightgreen)
![Branch](https://img.shields.io/badge/builds-CPU%20%7C%20Metal-blue)

A professional OFX plugin for balancing RGB channels and correcting faded film scans, with full Metal GPU acceleration and DCTL reference parity.

## 🎉 Production-Ready Builds

**FadedBalancerPro** ships in two variants, both production-ready and **fully equivalent to DCTL reference**:
- **CPU**: `FadedBalancerPro.ofx` - Reference CPU implementation
- **Metal GPU**: `FadedBalancerProMetal.ofx` - Hardware-accelerated Metal implementation
- **CUDA GPU**: `FadedBalancerProCUDA.ofx` - Hardware-accelerated CUDA implementation

**✅ Verified Parity**: All presets and processing behavior are identical between CPU, Metal, CUDA, and DCTL reference implementations.

## 🎯 DCTL Reference Parity

This OFX plugin maintains **full mathematical parity** with the original DCTL reference implementation:
- **Identical Presets**: All 10 film stock correction presets produce pixel-perfect results
- **Consistent Processing**: LGGO (Lift, Gamma, Gain, Offset) processing matches DCTL behavior exactly
- **Cross-Platform**: CPU, Metal, and CUDA implementations produce identical output
- **Future-Proof**: Custom preset system designed for seamless DCTL compatibility

## Quick Start

### Build Requirements
- CMake 3.18+ 
- A C++17 compatible compiler (MSVC, Clang, or GCC)
- **CUDA**: NVIDIA CUDA Toolkit 11.0+ (for CUDA build)

> **Tip**: On Windows, you can run `.\install_deps.ps1` to automatically install CMake, CUDA, and Visual Studio Build Tools.

### Build
Use the build script to compile CPU and GPU variants and install to your user OFX directory (`~/Library/OFX/Plugins` on macOS, Linux, or Windows):

```bash
# Build all supported versions for your platform
bash ./build_and_test.sh --both

# Build only CPU
bash ./build_and_test.sh --cpu

# Build only GPU (Metal)
bash ./build_and_test.sh --gpu

# Build only GPU (CUDA)
bash ./build_and_test.sh --cuda
```

### Windows Build (PowerShell)
For a native Windows build experience (CUDA), use the provided PowerShell script:
```powershell
.\build_cuda.ps1
```

### Installation
The build script copies bundles to your user plugin directory automatically.

Manual installation (if needed) — bundles are in `build/`:

-   **macOS**: Copy `*.ofx.bundle` to `/Library/OFX/Plugins/`.
-   **Windows**: Copy `*.ofx.bundle` to `C:\Program Files\Common Files\OFX\Plugins\`.
-   **Linux**: Copy `*.ofx.bundle` to `/usr/OFX/Plugins/`.

After installation, the plugins will be available in your OFX host application (e.g., DaVinci Resolve, Natron, Nuke).

Identified in host as:
- CPU: "FadedBalancerPro" (ID `com.fabiocolor.FadedBalancer`)
- Metal: "FadedBalancerPro Metal" (ID `com.fabiocolor.FadedBalancerMetal`)
- CUDA: "FadedBalancerPro CUDA" (ID `com.fabiocolor.FadedBalancerCUDA`)

## 🎨 Preset System

FadedBalancer Pro includes a streamlined preset workflow for quick color correction and custom preset management.

### Built-in Presets

10 professional film stock correction presets are included:
1. Red Compress Mid
2. Balanced Aggregate
3. Red Compress Hi Lift
4. Red Comp Blue Tweak
5. Heavy Red Crush
6. Mild Corrective
7. Neutral Red Mid Tweak
8. Strong Red Compress
9. Neg Offset Blue Cut
10. Highlight Lift Blue Shadow

### Using Presets

**To apply a preset:**
1. Select from the **Preset** dropdown at the top of the plugin
2. Preset values apply immediately to all parameters
3. All parameter values remain visible in the UI

**To customize and save:**
1. Start with any built-in preset
2. Adjust any parameters to fit your footage
3. The preset dropdown automatically switches to "Custom" (keeps your values)
4. Enter a name in the **Preset Name** field
5. Click **Save Preset**
6. Reload the plugin to see your custom preset in the dropdown

### Custom Preset Storage

Custom presets are saved as JSON files in:
- **macOS**: `~/Library/Application Support/FadedBalancerPro/Templates/`
- **Windows**: `%APPDATA%/FadedBalancerPro/Templates/`
- **Linux**: `~/.local/share/FadedBalancerPro/Templates/`

**To share presets:** Simply copy the `.json` files between the Templates folders on different machines.

### Key Features

✅ **No keyframes created** - Presets use `setValue()` to avoid cluttering your timeline
✅ **Values always visible** - See exactly what each preset does to your parameters
✅ **Build on presets** - Start with a preset, adjust, and save as a new custom preset
✅ **Simple sharing** - Just copy/paste JSON files to share with colleagues

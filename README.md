# Faded Balancer PRO

![Version](https://img.shields.io/badge/version-v1.6.0-green)
![DCTL Parity](https://img.shields.io/badge/DCTL%20Parity-v1.6.0%20✅-brightgreen)
![Builds](https://img.shields.io/badge/builds-CPU%20%7C%20Metal%20%7C%20CUDA%20%7C%20OpenCL-blue)
![License](https://img.shields.io/badge/license-MIT-blue)

The **professional-grade OFX plugin** for balancing RGB channels and correcting faded film scans, with custom preset support, multi-platform compatibility, and full Metal/CUDA GPU acceleration.

## What is FadedBalancer Pro?

**The professional edition of Faded Balancer with enhanced features for film restoration workflows.**

Faded Balancer Pro is a professional film restoration tool for correcting chromogenic dye fading in scanned film, with advanced features beyond the standard [DCTL version](https://github.com/fabiocolor/Faded-Balancer-DCTL).

Most color motion picture film uses a chromogenic process (like Kodak's Eastman Color from 1950) where three dyes—cyan, magenta, and yellow—create the image. Over time, these organic dyes chemically break down at different rates. The cyan and yellow dyes deteriorate significantly faster than magenta, causing a characteristic **red or magenta cast** known as "pink fade." This is the single most common type of color degradation in archival film from the 1950s-1980s.

![Faded Film Example](assets/examples/before/captain_before.png)
*Typical faded film with magenta cast caused by cyan dye failure*

### Pro Features

**What makes this the Pro edition:**
- 💾 **Custom Preset System** - Save and share your own correction presets as JSON files
- 🖥️ **Multi-Platform Support** - Works in DaVinci Resolve, Natron, Nuke, and other OFX hosts
- ⚡ **Dedicated GPU Acceleration** - Metal (macOS) and CUDA (Windows/Linux) implementations
- 🔮 **Future-Ready** - More pro features planned (batch processing, preset marketplace, etc.)

**Core Capabilities** (shared with standard version):
- **10 film-stock specific presets** for instant correction
- **Per-channel LGGO controls** (Lift, Gamma, Gain, Offset) for precise adjustments
- **Advanced channel mixing** to recover lost detail using surviving channels
- **Full DCTL parity** - Identical processing algorithm and results

**Perfect for:**
- Film archivists restoring faded prints
- Colorists working with vintage scans
- Post houses processing legacy footage
- Students and educators studying film restoration

[Learn more about the science of film fading →](docs/BACKGROUND_FILM_FADING.md)

## 🎉 Production-Ready Builds

**FadedBalancerPro** is available in multiple build variants, all **fully equivalent to DCTL v1.6.0**:

### Recommended: Unified Multi-GPU Build ⭐
- **Unified**: `FadedBalancerPro.ofx` - **Single plugin with automatic GPU detection**
  - Automatically selects the best available backend: CUDA → Metal → OpenCL → CPU
  - Works on all platforms with all GPU types
  - **No need to choose** - the plugin picks the fastest option for your system
  - See [README_UNIFIED_BUILD.md](README_UNIFIED_BUILD.md) for details

### Standalone GPU Builds
For specialized use cases, individual GPU backends are also available:
- **Metal GPU**: `FadedBalancerProMetal.ofx` - Apple Silicon & Intel Macs with Metal support
- **CUDA GPU**: `FadedBalancerProCUDA.ofx` - NVIDIA GPUs (Windows/Linux) - **Production Ready**
- **OpenCL GPU**: `FadedBalancerProOpenCL.ofx` - AMD/Intel GPUs (All platforms) - **Production Ready**
- **CPU**: Reference CPU implementation (included in unified build)

**✅ Verified Parity**: All builds produce identical output with the same processing pipeline as the [DCTL reference](https://github.com/fabiocolor/Faded-Balancer-DCTL).

### Pro vs Standard - Which Should I Use?

| Feature | **Faded Balancer PRO** (OFX - this repo) | Faded Balancer (DCTL) |
|---------|----------------------|-------------|
| **Platform Support** | ✅ DaVinci Resolve, Natron, Nuke, other OFX hosts | DaVinci Resolve only |
| **Custom Presets** | ✅ Save/load custom presets as JSON files | Built-in presets only |
| **GPU Acceleration** | ✅ Metal (macOS), CUDA (NVIDIA), OpenCL (AMD/Intel), CPU fallback | Resolve's GPU pipeline |
| **Processing Core** | Identical LGGO algorithm and preset values | Identical LGGO algorithm and preset values |
| **Future Features** | Enhanced pro features planned | Standard feature set |
| **Best For** | Professional workflows, custom preset libraries, multi-platform | Quick installation, Resolve-only users |

**Recommendation:** Choose **Faded Balancer PRO** (this OFX plugin) for professional workflows requiring custom presets, multi-platform support, and upcoming pro features. Both versions produce identical image quality with the same 10 built-in presets.

## 🎯 DCTL v1.6.0 Reference Parity

This OFX plugin maintains **full mathematical parity** with [DCTL v1.6.0](https://github.com/fabiocolor/Faded-Balancer-DCTL):
- **Identical Presets**: All 10 film stock correction presets produce pixel-perfect results
- **v1.6.0 Features**: Shadow/highlight targeting for channel mixing, channel preview/isolation
- **Consistent Processing**: Complete 11-step pipeline matches DCTL v1.6.0 exactly
- **Cross-Platform**: CPU, Metal, and CUDA implementations produce identical output
- **Enhanced Mixing**: Donor luminance adjustment and tonal masking for precise restoration

## Quick Start (60 Seconds)

**New to FadedBalancer?** Get productive in under a minute:

1. **Apply the plugin** to your faded film clip in DaVinci Resolve (or your OFX host)
2. **Select a preset** from the dropdown (try "Balanced Aggregate" for moderate fading)
3. **Toggle Channel Preview** to diagnose which RGB channel is most degraded
4. **Adjust Fade Correction** slider (0.0-1.0) to control overall correction intensity
5. **Fine-tune** individual channel parameters if needed

**Want a guided tutorial?** See [Quick Start Tutorial](docs/QUICK_START_TUTORIAL.md) for a complete walkthrough with screenshots and examples.

---

## Build & Installation

### Build Requirements
- CMake 3.18+
- A C++17 compatible compiler (MSVC, Clang, or GCC)
- **CUDA** (optional): NVIDIA CUDA Toolkit 11.0+ (for CUDA build)
- **OpenCL** (optional): OpenCL SDK/drivers (for OpenCL build)
  - AMD: AMD Adrenalin drivers
  - Intel: Intel Graphics drivers
  - NVIDIA: NVIDIA drivers (includes OpenCL support)

> **Tip**: On Windows, you can run `.\install_deps.ps1` to automatically install CMake, CUDA, and Visual Studio Build Tools.

### Build

#### Recommended: Unified Build (All Platforms)
Build a single plugin that automatically selects the best GPU backend:

**macOS:**
```bash
./build_unified_macos.sh --clean --install
./install_both_paths.sh  # Install to both user and system paths
```

**Windows:**
```powershell
.\build_unified.ps1
```

**Linux:**
```bash
mkdir build_unified && cd build_unified
cmake .. -DUSE_UNIFIED=ON -DCMAKE_BUILD_TYPE=Release
cmake --build . -j$(nproc)
cp -R FadedBalancerPro.ofx.bundle ~/.local/share/OFX/Plugins/
```

See [README_UNIFIED_BUILD.md](README_UNIFIED_BUILD.md) for complete unified build documentation.

#### Alternative: Standalone GPU Builds
For specialized use cases, you can build individual GPU variants:

```bash
# Build all supported versions for your platform
bash ./build_and_test.sh --both

# Build only CPU
bash ./build_and_test.sh --cpu

# Build only GPU (Metal - macOS)
bash ./build_and_test.sh --gpu

# Build only GPU (CUDA - NVIDIA)
bash ./build_and_test.sh --cuda

# Build only GPU (OpenCL - AMD/Intel)
bash ./build_and_test.sh --opencl
```

**Windows Build Scripts (PowerShell):**
```powershell
# CUDA (NVIDIA GPUs)
.\build_cuda.ps1

# OpenCL (AMD/Intel GPUs)
.\build_opencl.ps1

# Unified (all GPUs)
.\build_unified.ps1
```

**Linux/macOS Build Scripts:**
```bash
# OpenCL
./build_opencl.sh

# CUDA (Linux only)
./build_cuda.sh

# Unified (recommended)
./build_unified_macos.sh  # macOS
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
- OpenCL: "FadedBalancerPro OpenCL" (ID `com.fabiocolor.FadedBalancerOpenCL`)

## 🎨 Preset System

Faded Balancer Pro includes a streamlined preset workflow for quick color correction and custom preset management.

### Built-in Presets

10 professional film stock correction presets are included, each targeting specific fading patterns:

| Preset | Use Case | Best For |
|--------|----------|----------|
| **Mild Corrective** | Gentle correction for slightly faded prints | Minor fading, well-preserved footage |
| **Balanced Aggregate** | Generalized moderate fade with magenta cast | Most common fading scenario (versatile) |
| **Red Compress Mid** | Red channel dominance in midtones only | Moderate red cast, highlights OK |
| **Red Compress Hi Lift** | Clipped red highlights + shadow recovery | Severe red fading with washed highlights |
| **Red Comp Blue Tweak** | Nuanced magenta cast correction | Magenta cast with subtle blue adjustment |
| **Heavy Red Crush** | Extreme red channel dominance | Severe magenta/red fading (use cautiously) |
| **Neutral Red Mid Tweak** | Minor red imbalances | Nearly good footage, needs slight tweak |
| **Strong Red Compress** | Dominant or clipped red channel | Heavy red compression needed |
| **Neg Offset Blue Cut** | Blue/cyan cast in shadows | Negative scans, overall lift needed |
| **Highlight Lift Blue Shadow** | Yellow/green cast correction | Washed highlights + blue shadows |

**See [Preset Guide](docs/PRESET_GUIDE.md)** for detailed technical breakdowns, before/after examples, and parameter values for each preset.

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

---

## 📚 Documentation

- **[Quick Start Tutorial](docs/QUICK_START_TUTORIAL.md)** - Get productive in 5-10 minutes
- **[Preset Guide](docs/PRESET_GUIDE.md)** - Understanding the 10 built-in presets with examples
- **[FAQ](docs/FAQ.md)** - Frequently asked questions and Pro feature explanations
- **[Parameter Reference](docs/PARAMETER_REFERENCE.md)** - Complete control documentation (40+ parameters)
- **[Background: Film Fading](docs/BACKGROUND_FILM_FADING.md)** - The science behind chromogenic dye degradation
- **[Advanced Workflows](docs/WORKFLOWS.md)** - Film restoration techniques and best practices
- **[Troubleshooting](docs/TROUBLESHOOTING.md)** - Common issues and solutions

---

## ⚡ Performance

**Which variant should I use?**

| Variant | Performance @ 4K | Best For |
|---------|------------------|----------|
| **CUDA** | ~40-80 fps | Windows/Linux with NVIDIA GPU (RTX 3060+) |
| **Metal** | ~30-60 fps | macOS with Apple Silicon (M1/M2/M3) or AMD GPU |
| **CPU** | ~5-15 fps | Universal fallback, any platform |

**Recommendation:** Use GPU variants (Metal or CUDA) for interactive grading. CPU variant is suitable for final rendering when GPU acceleration isn't available.

**Host Application Support:**
- ✅ DaVinci Resolve 18+ (Primary target, fully tested)
- ✅ Natron 2.3+
- ✅ Nuke 13+ (OFX support required)

---

## Support & Contributing

**Found an issue?** Report it on [GitHub Issues](https://github.com/fabiocolor/Faded-Balancer-OFX/issues)
**Questions?** See the [Troubleshooting Guide](docs/TROUBLESHOOTING.md) or start a discussion

**Contact:** info@fabiocolor.com
**More tools:** [fabiocolor.com](https://fabiocolor.com)

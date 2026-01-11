# Faded Balancer PRO

![Version](https://img.shields.io/badge/version-v1.6.0-green)
![DCTL Parity](https://img.shields.io/badge/DCTL%20Parity-v1.6.0%20✅-brightgreen)
![OFX Certified](https://img.shields.io/badge/OFX%201.4-Certified%20✅-blue)
![Production](https://img.shields.io/badge/DaVinci%20Resolve-Verified%20✅-brightgreen)
![Hosts](https://img.shields.io/badge/Hosts-Phoenix%20%7C%20Vegas%20Pro%20%7C%20Resolve-brightgreen)
![Builds](https://img.shields.io/badge/builds-Unified%20Multi--GPU-blue)
![License](https://img.shields.io/badge/license-MIT-blue)

The **professional-grade OFX plugin** for balancing RGB channels and correcting faded film scans, with custom preset support, multi-platform compatibility, and full CUDA/Metal/OpenCL GPU acceleration.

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
- ⚡ **Dedicated GPU Acceleration** - CUDA (Windows/Linux), Metal (macOS), OpenCL (AMD/Intel), CPU fallback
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

## 🎉 Production Build

**FadedBalancerPro** is maintained as a single **unified multi-GPU build** - this is the only supported version.

### Unified Multi-GPU Build (Current Version) ⭐
- **`FadedBalancerPro.ofx`** - Single plugin with automatic GPU detection
  - Automatically selects the best available backend: CUDA (Windows/Linux) → Metal (macOS) → OpenCL → CPU
  - Works on all platforms with all GPU types
  - **No need to choose** - the plugin picks the fastest option for your system
  - See [README_UNIFIED_BUILD.md](README_UNIFIED_BUILD.md) for details

**Host Notes:**
- **Phoenix/Vegas Pro:** The plugin automatically adapts the UI for Phoenix/Vegas Pro with a streamlined single-page layout. Essential parameters (fade correction, RGB channels, mixing controls, channel operations, presets) are visible, while advanced parameters (global controls, RGB offsets, Cineon output) are hidden but remain functional. Section labels organize the interface for easier navigation.

**✅ Verified Parity**: Produces identical output with the same processing pipeline as the [DCTL reference](https://github.com/fabiocolor/Faded-Balancer-DCTL).

> **Note:** Standalone CPU-only, Metal-only, CUDA-only, and OpenCL-only builds are deprecated. All users should use the unified build for maximum compatibility and performance.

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
- **Cross-Platform**: CUDA, Metal, OpenCL, and CPU paths produce identical output
- **Enhanced Mixing**: Donor luminance adjustment and tonal masking for precise restoration

## Quick Start (60 Seconds)

**New to FadedBalancer?** Get productive in under a minute:

1. **Apply the plugin** to your faded film clip in DaVinci Resolve (or your OFX host)
2. **Select a preset** from the dropdown (try "Balanced Aggregate" for moderate fading)
3. **Toggle Channel Preview** to diagnose which RGB channel is most degraded
4. **Adjust Fade Correction** slider (0.0-1.0) to control overall correction intensity
5. **Fine-tune** individual channel parameters if needed

**Want a guided tutorial?** See [Quick Start Tutorial](docs/QUICK_START_TUTORIAL.md) for a complete walkthrough with screenshots and examples.

**⚠️ Having issues?** The plugin automatically creates a detailed log file (`FadedBalancerPro_Unified.log`) that will help identify any problems. **Always check the log file first** before making changes or reporting issues. See the [Troubleshooting Guide](docs/TROUBLESHOOTING.md) for instructions.

---

## Build & Installation

### Build Requirements
- CMake 3.18+
- A C++17 compatible compiler (MSVC, Clang, or GCC)
- **CUDA** (optional): NVIDIA CUDA Toolkit 11.0+ (for CUDA support in the unified build)
- **OpenCL** (optional): OpenCL SDK/drivers (for OpenCL support in the unified build)
  - AMD: AMD Adrenalin drivers
  - Intel: Intel Graphics drivers
  - NVIDIA: NVIDIA drivers (includes OpenCL support)

### Build and Install

Build and install the unified plugin for your platform:

**macOS:**
```bash
./build_unified_macos.sh --clean
```
*Note: Requires administrator privileges (will prompt for sudo password)*

**Windows:**
```powershell
.\build_unified.ps1
```
*Note: Requires administrator privileges (will auto-elevate on Windows)*

**Linux:**
```bash
mkdir build_unified && cd build_unified
cmake .. -DUSE_UNIFIED=ON -DCMAKE_BUILD_TYPE=Release
cmake --build . -j$(nproc)
cd ..
sudo ./build_unified_macos.sh  # Uses same script as macOS (detects platform)
```

The build and install scripts will:
- Build the unified plugin with automatic GPU backend detection
- Copy the plugin bundle to the system OFX plugins directory
- Set proper permissions
- Show installation confirmation with file details

See [README_UNIFIED_BUILD.md](README_UNIFIED_BUILD.md) for complete build documentation.

**System installation paths:**
- **macOS**: `/Library/OFX/Plugins/`
- **Windows**: `C:\Program Files\Common Files\OFX\Plugins\`
- **Linux**: `/usr/OFX/Plugins/`

After installation, the plugins will be available in your OFX host application (e.g., DaVinci Resolve, Natron, Nuke).

Identified in host as:
- "FadedBalancerPro" (ID `com.fabiocolor.FadedBalancer`)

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
- **macOS**: `~/Documents/FadedBalancerPro/Templates/`
- **Windows**: `%USERPROFILE%\Documents\FadedBalancerPro\Templates\`
- **Linux**: `~/Documents/FadedBalancerPro/Templates/`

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
- **[Parameter Reference](docs/PARAMETER_REFERENCE.md)** - Control list and descriptions
- **[Background: Film Fading](docs/BACKGROUND_FILM_FADING.md)** - The science behind chromogenic dye degradation
- **[Advanced Workflows](docs/WORKFLOWS.md)** - Film restoration techniques and best practices
- **[Troubleshooting](docs/TROUBLESHOOTING.md)** - Common issues and solutions

---

## ⚡ Performance

**Unified backend selection**

The unified plugin automatically picks the fastest available backend on your system. Typical 4K performance depends on the selected backend:

| Backend | Performance @ 4K | Best For |
|---------|------------------|----------|
| **CUDA** | ~40-80 fps | Windows/Linux with NVIDIA GPU (RTX 3060+) |
| **Metal** | ~30-60 fps | macOS with Apple Silicon (M1/M2/M3) or AMD GPU |
| **OpenCL** | ~20-50 fps | AMD/Intel GPUs across platforms |
| **CPU** | ~5-15 fps | Universal fallback, any platform |

**Host Application Support:**
- ✅ DaVinci Resolve 18+ (Primary target, **production verified**)
- ✅ Phoenix (Verified - plugin recognition working)
- ✅ Vegas Pro 23+ (Verified - plugin recognition working)
- ✅ Natron 2.3+ (OFX 1.4 compatible)
- ✅ Nuke 13+ (OFX support required)
- ✅ OFX 1.4 compliant - works with all major OFX hosts

---

## Support & Contributing

**Found an issue?** 

**⚠️ IMPORTANT: Before reporting issues, always check the plugin log file first!**

The plugin automatically creates a detailed log file (`FadedBalancerPro_Unified.log`) that contains comprehensive information about plugin loading, initialization, and rendering. This log file will show the exact cause of most issues.

**Log file location:**
- **Default**: `FadedBalancerPro_Unified.log` (in the directory where the host application was launched)
- **Recommended**: Set a fixed location via `OFX_PLUGIN_LOGFILE` environment variable
  - **Windows**: `C:\Users\<YourUsername>\FadedBalancerPro_Unified.log`
  - **macOS/Linux**: `~/FadedBalancerPro_Unified.log`

**To set a fixed log location (Windows):**
```powershell
[System.Environment]::SetEnvironmentVariable("OFX_PLUGIN_LOGFILE", "$env:USERPROFILE\FadedBalancerPro_Unified.log", "User")
```

**To set a fixed log location (macOS/Linux):**
```bash
export OFX_PLUGIN_LOGFILE="$HOME/FadedBalancerPro_Unified.log"
```

After setting the environment variable, restart your host application.

**When reporting issues, please include:**
1. ✅ The complete log file (or relevant sections)
2. ✅ Host application and version (from log file)
3. ✅ OS and GPU details
4. ✅ Steps to reproduce

See the [Troubleshooting Guide](docs/TROUBLESHOOTING.md) for detailed instructions on using logs for debugging.

**Report issues:** [GitHub Issues](https://github.com/fabiocolor/Faded-Balancer-OFX/issues)
**Questions?** See the [Troubleshooting Guide](docs/TROUBLESHOOTING.md) or start a discussion

**Contact:** info@fabiocolor.com
**More tools:** [fabiocolor.com](https://fabiocolor.com)

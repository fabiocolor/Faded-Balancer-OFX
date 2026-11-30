# Faded Balancer PRO

![Version](https://img.shields.io/badge/version-v1.6.0-green)
![License](https://img.shields.io/badge/license-MIT-blue)

A **film restoration plugin** for balancing RGB channels and correcting faded film scans. Built for archivists, colorists, and anyone working with vintage or faded footage in DaVinci Resolve and other supported hosts.

---

## Download & Install

**Three steps:** Download installer ZIP -> Extract -> Run installer, then restart your video app.

1. **[Releases](https://github.com/fabiocolor/Faded-Balancer-OFX/releases)** — open the latest release.
2. **Download** the installer ZIP for your system:
   - **Mac:** `FadedBalancerPro-<version>-macos.zip` (contains `.pkg`)
   - **Windows:** `FadedBalancerPro-<version>-win64.zip` (contains `.exe`)
3. **Install** by following:
   - **Mac:** [Install on macOS](docs/INSTALL_MACOS.md)
   - **Windows:** [Install on Windows](docs/INSTALL_WINDOWS.md)

Manual fallback assets are also available (`FadedBalancerPro-ofx-bundle-*.zip`) if you prefer direct file copy install.
If your system blocks the download or extracted installer, see [Install help](docs/INSTALL_HELP.md).

---

## What is Faded Balancer Pro?

Faded Balancer Pro corrects **chromogenic dye fading** in scanned film—the red or magenta cast (“pink fade”) common in archival film from the 1950s–1980s. It works in DaVinci Resolve, Natron, Nuke, and other hosts that support OFX plugins.

![Faded Film Example](assets/examples/before/captain_before.png)
*Typical faded film with magenta cast caused by cyan dye failure*

**What you get:**
- **10 built-in presets** for different fading patterns (e.g. Balanced Aggregate, Mild Corrective)
- **Custom presets** — save and load your own settings as JSON files
- **Per-channel controls** (Lift, Gamma, Gain, Offset) for fine-tuning
- **Channel mixing** to recover detail from healthier channels
- **GPU acceleration** when available (Metal on Mac, CUDA/OpenCL on Windows), with CPU fallback

**Best for:** Film archivists, colorists working with vintage scans, post houses, and educators. [More on the science of film fading →](docs/BACKGROUND_FILM_FADING.md)

### Pro vs DCTL version

| | **Faded Balancer PRO** (this plugin) | [Faded Balancer DCTL](https://github.com/fabiocolor/Faded-Balancer-DCTL) |
|---|--------------------------------------|----------------------------------------------------------------------------|
| **Where it runs** | DaVinci Resolve, Natron, Nuke, others | DaVinci Resolve only |
| **Custom presets** | Yes (save/load JSON) | Built-in presets only |
| **Image result** | Same processing and presets as DCTL v1.6.0 | Same |

Use **Pro** if you want custom presets or use more than one host. Both give the same correction quality.

---

## Quick Start (60 seconds)

1. **Install** the plugin from installer ZIP (or [Quick Start Tutorial](docs/QUICK_START_TUTORIAL.md)).
2. In DaVinci Resolve, open the **Color** page and add the **FadedBalancerPro** effect to your clip.
3. Choose a **preset** (e.g. **Balanced Aggregate**) from the dropdown.
4. Use **Channel Preview** to see which channel is most faded (Red / Green / Blue only).
5. Adjust **Fade Correction** (0–1) and fine-tune other sliders as needed.

**Guided walkthrough:** [Quick Start Tutorial](docs/QUICK_START_TUTORIAL.md)  
**Problems?** See [Troubleshooting](docs/TROUBLESHOOTING.md). The plugin writes a log file that helps diagnose issues.

## Preset System

**Built-in presets:** 10 film-stock correction presets (e.g. Balanced Aggregate, Mild Corrective, Red Compress Mid). Pick one from the **Preset** dropdown; all sliders update so you can see and tweak the values.

**Custom presets:** Adjust any parameter, enter a name in **Preset Name**, click **Save Preset**. Your presets are stored as JSON files in `Documents/FadedBalancerPro/Templates/` (Mac/Windows). You can copy those files to share with others.

**See [Preset Guide](docs/PRESET_GUIDE.md)** for a table of all presets and when to use them.

---

## Documentation

- **[Quick Start Tutorial](docs/QUICK_START_TUTORIAL.md)** — Install and first steps
- **[Install on macOS](docs/INSTALL_MACOS.md)** — Simple step-by-step install
- **[Install on Windows](docs/INSTALL_WINDOWS.md)** — Simple step-by-step install
- **[Install help](docs/INSTALL_HELP.md)** — If your Mac or Windows blocks the download or bundle
- **[Preset Guide](docs/PRESET_GUIDE.md)** — The 10 built-in presets with examples
- **[Parameter Reference](docs/PARAMETER_REFERENCE.md)** — All controls explained
- **[FAQ](docs/FAQ.md)** — Common questions
- **[Background: Film Fading](docs/BACKGROUND_FILM_FADING.md)** — Why film fades and how the plugin helps
- **[Workflows](docs/WORKFLOWS.md)** — Restoration techniques and best practices
- **[Troubleshooting](docs/TROUBLESHOOTING.md)** — Fixing problems and using the log file

---

## Hosts and performance

**Works in:** DaVinci Resolve 18+, Phoenix, Vegas Pro 23+, Natron, Nuke, and other OFX hosts. The plugin uses GPU when available (Metal on Mac, CUDA or OpenCL on Windows) and falls back to CPU otherwise.

---

## Support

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
**Questions?** See the [Troubleshooting Guide](docs/TROUBLESHOOTING.md) or start a discussion.

**Contact:** info@fabiocolor.com · [fabiocolor.com](https://fabiocolor.com)

---

## Advanced: Building from source

If you prefer to build the plugin yourself (e.g. on Linux or to customize the build), see [README_UNIFIED_BUILD.md](README_UNIFIED_BUILD.md). You need CMake, a C++17 compiler, and optionally CUDA or OpenCL. Most users should use the [release ZIP files](https://github.com/fabiocolor/Faded-Balancer-OFX/releases) instead.

Releases for every platform are built locally by Fabio. There are no GitHub Actions or CI workflows. Former workflow files are kept for reference only in `.ci-archive/github-actions/` and are not run.

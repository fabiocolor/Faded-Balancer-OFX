# Faded Balancer PRO

![Version](https://img.shields.io/badge/candidate-v1.9.0-blue)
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
- **Automatic current-frame channel analysis** that detects one shifted or compacted RGB record from the two agreeing channels
- **Progressive two-point channel recovery** with inspectable, editable endpoints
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
| **Automatic analysis** | Analyzes current source pixels, detects a uniquely imbalanced channel, and derives recovery endpoints | Sample-based target selection only |
| **Two-point recovery** | Yes, with animatable RGB samples and selectable donor reference | Yes, using the average of the two peer channels |
| **Image result** | DCTL v1.7 processing parity plus OFX workflow extensions | Reference v1.7 implementation |

Use **Pro** when you want the image-aware automatic workflow, inspectable recovery values, custom presets, or more than one host. Manual controls retain DCTL v1.7 correction parity.

---

## Choosing a starting point in the 1.9 release candidate

- On faded footage, start with **Auto balance → Balance** on the Balance page. By default it solves the shot together with its reel at equal weight (the whole clip in Natron and Nuke, the shots already balanced on the same Reel in Resolve); the status line says which level was used. For a whole reel, balance it shot by shot: see [Balancing a faded reel](docs/WORKFLOWS.md#workflow-6-balancing-a-faded-reel). Every value it works out (white and black point, the warm/magenta balance at five tones) appears on the same page and stays editable. If something that should be grey is still off, eyedrop it into **Neutral pick 1** (and a darker or lighter one into **Neutral pick 2**). The balance is held until you adjust or reset it.
- For individual colours, continue with **Reference matching → Sample a patch pair**. Choose a slot and open **Pick in viewer**. Click a colour in the Auto Balance preview on the left and its counterpart in the reference on the right, or drag a box over an area such as a face to sample its whole range of tones, then choose **Save patch pair**. Instead of a reference, a patch's **Target** can be a built-in colour. Skin tones (fair, light, medium, dark, deep) are the recommended starting point; foliage, grass, sky, water, fire, sand and neutral grey are also offered, but depend on how well Auto Balance separated that material and may not have the intended effect on every shot. Each of the four patches can use a different reference still.
- **Reference matching → Match whole frame** is available when you want an overall palette change and the two pictures have similar lighting and a similar mix of subjects.

Use **Show affected colours** to check coverage and **Colour range** to adjust how far a patch reaches. **Keep unpicked colours** reduces spill into the rest of the scene. A **Protect colour** patch can help when two materials overlap in colour and brightness. **Reference mix** blends the reference adjustments, which preserve the luminance entering that stage. [Reference controls and file formats](docs/PARAMETER_REFERENCE.md#reference-matching)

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
- **[Validation Matrix](docs/VALIDATION.md)** — Tested hosts, backends, and release boundaries
- **[Install help](docs/INSTALL_HELP.md)** — If your Mac or Windows blocks the download or bundle
- **[Preset Guide](docs/PRESET_GUIDE.md)** — The 10 built-in presets with examples
- **[Parameter Reference](docs/PARAMETER_REFERENCE.md)** — All controls explained
- **[Channel Recovery](docs/CHANNEL_RECOVERY.md)** — Two-point recovery workflow and OFX extensions
- **[FAQ](docs/FAQ.md)** — Common questions
- **[Background: Film Fading](docs/BACKGROUND_FILM_FADING.md)** — Why film fades and how the plugin helps
- **[Workflows](docs/WORKFLOWS.md)** — Restoration techniques and best practices
- **[Troubleshooting](docs/TROUBLESHOOTING.md)** — Fixing problems and using the log file

---

## Host targets

The plug-in targets DaVinci Resolve and other hosts implementing the required OFX image-effect APIs. Version 1.7 has completed installed-host renders in DaVinci Resolve Studio, Nuke Indie, Phoenix Finish, and DIAMANT-Film on the host versions listed in the [validation matrix](docs/VALIDATION.md). Do not extend those results to unlisted versions or backends without another installed-host render. GPU use is selected by the host, with CPU fallback when the host does not enable a compiled GPU backend.

---

## Support

**Found an issue?**

**⚠️ IMPORTANT: Before reporting issues, always check the plugin log file first!**

The plugin automatically creates a detailed log file (`FadedBalancerPro_Unified.log`) that contains comprehensive information about plugin loading, initialization, and rendering. This log file will show the exact cause of most issues.

**Log file location:**
- **Default**: `%TEMP%\FadedBalancerPro_Unified.log` on Windows; `$TMPDIR/FadedBalancerPro_Unified.log` (or `/tmp/FadedBalancerPro_Unified.log`) on macOS/Linux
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

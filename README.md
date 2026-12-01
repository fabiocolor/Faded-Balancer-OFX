# Faded Balancer PRO

![Version](https://img.shields.io/badge/version-1.9.0-blue)
![License](https://img.shields.io/badge/license-MIT-blue)

A **film restoration plugin** for balancing RGB channels and correcting faded film scans. Built for archivists, colorists, and anyone working with vintage or faded footage in DaVinci Resolve and other supported hosts.

---

## Download & Install

**Three steps:** Download installer ZIP -> Extract -> Run installer, then restart your video app.

1. **[Releases](https://github.com/fabiocolor/Faded-Balancer-OFX/releases)** — open the latest release.
2. **Download** the plug-and-play package for your system:
   - **Mac:** `FadedBalancerPro-<version>-macos.zip` (contains `.pkg`)
   - **Windows:** `FadedBalancerPro-<version>-win64.zip` (contains `.exe`, prebuilt with CUDA + OpenCL + CPU)
   - **Linux:** `FadedBalancerPro-<version>-linux-x86_64.tar.gz` (contains `install.sh`, `uninstall.sh`, and prebuilt Linux x86_64 bundle)
3. **Install** by following:
   - **Mac:** [Install on macOS](docs/INSTALL_MACOS.md)
   - **Windows:** [Install on Windows](docs/INSTALL_WINDOWS.md)
   - **Linux:** [Install on Linux](docs/INSTALL_LINUX.md)

Manual fallback assets are also available (`FadedBalancerPro-ofx-bundle-*.zip`) if you prefer direct file copy install.
If your system blocks the download or extracted installer, see [Install help](docs/INSTALL_HELP.md).

---

## What is Faded Balancer Pro?

Faded Balancer Pro corrects **chromogenic dye fading** in scanned film—the red or magenta cast (“pink fade”) common in archival film from the 1950s–1980s. It works in DaVinci Resolve, Natron, Nuke, and other hosts that support OFX plugins.

![Faded Film Example](assets/examples/before/captain_before.png)
*Typical faded film with magenta cast caused by cyan dye failure*

## Using the 1.9 panel

1. Park on a representative frame and press **Auto Balance**. **Analysis Status** reports whether it used the shot, used reel measurements or found the source already balanced. Adjust **Balance Strength** and use **Before / After** to compare the result.
2. If a known grey still has a cast, place **Neutral Position** over it and press **Pick Neutral**. The plug-in samples the source at that position.
3. For a single material such as skin, choose a **Target Preset** under **Match One Colour**. Use **Show Affected Colours** to inspect coverage and adjust **Match Strength**.
4. For a colour copy of a shot, press **Choose Still...** to pick a PNG or JPEG under **Match a Reference Still** (or wire the optional **Reference** input pin in Resolve/Nuke) and press **Match Whole Frame**. Inspect the result against the source, adjust **Whole-Frame Strength**, or turn off **Use Reference Match**. Turn off comparison and coverage previews before exporting.

**Reel Settings** lets shots share measurements when you give them the same reel name on one computer. A new instance starts with an empty name. **Export LUT** writes the colour transform to a 3D `.cube` file (use **Choose .cube...** or leave **New .cube file** empty and press **Export LUT** to open a Save dialog).

The OFX provides the automatic workflow and these adjustments in its own panel. The Resolve DCTL provides the manual grading controls. Earlier OFX projects retain their saved parameter IDs. See the [quick start](docs/QUICK_START_TUTORIAL.md) and [host validation record](docs/VALIDATION.md).

DaVinci Resolve Studio live validation passed on Windows (CUDA + AMD OpenCL), macOS (Apple Silicon Universal Metal), and Linux (CPU fallback). Phoenix Finish rendered a saved match and still needs interactive panel verification. DustBuster+ 15.0.37 on Windows stores the balance and fitted reference in the project on each filter range. Use **Split on Cuts** and paste the grade into the selected range. [DustBuster+ instructions](docs/QUICK_START_TUTORIAL.md#dustbuster-15037-on-a-continuous-reel)

---

## Documentation

- **[Quick Start Tutorial](docs/QUICK_START_TUTORIAL.md)** — Install and first steps
- **[Install on macOS](docs/INSTALL_MACOS.md)** — Simple step-by-step install
- **[Install on Windows](docs/INSTALL_WINDOWS.md)** — Simple step-by-step install
- **[Install on Linux](docs/INSTALL_LINUX.md)** — Simple step-by-step install
- **[Validation Matrix](docs/VALIDATION.md)** — Tested hosts, backends, and release boundaries
- **[Install help](docs/INSTALL_HELP.md)** — If your Mac or Windows blocks the download or bundle
- **[Preset Guide](docs/PRESET_GUIDE.md)** — Legacy manual presets with examples
- **[Parameter Reference](docs/PARAMETER_REFERENCE.md)** — Parameter details and legacy controls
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

Release builds keep logging disabled by default. To capture a detailed diagnostic log (`FadedBalancerPro_Unified.log`) showing plugin loading, initialization, backend dispatch, and any errors, set the `OFX_PLUGIN_LOGFILE` environment variable before launching your host:

**Log file location:**
- **Recommended**: Set a fixed location via `OFX_PLUGIN_LOGFILE`
  - **Windows**: `C:\Users\<YourUsername>\FadedBalancerPro_Unified.log`
  - **macOS/Linux**: `~/FadedBalancerPro_Unified.log`
- **Development build default**: `%TEMP%\FadedBalancerPro_Unified.log` on Windows; `$TMPDIR/FadedBalancerPro_Unified.log` (or `/tmp/FadedBalancerPro_Unified.log`) on macOS/Linux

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

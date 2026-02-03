# Packaging FadedBalancer Pro (for maintainers / CI)

This folder contains scripts to build **unsigned** installers for end users. Users do not need to open this; they download the finished `.pkg` (Mac) or `.exe` (Windows) from the [Releases](https://github.com/fabiocolor/Faded-Balancer-OFX/releases) page.

## Prerequisites

1. **Build the plugin** (from repository root):
   - **macOS:** `./build_unified_macos.sh --clean` (bundle appears in `build_unified/FadedBalancerPro.ofx.bundle`)
   - **Windows:** `.\build_unified.ps1` (bundle appears in `build_unified\FadedBalancerPro.ofx.bundle`)

2. **macOS:** No extra tools; `pkgbuild` is built in.
3. **Windows:** [Inno Setup](https://jrsoftware.org/iscc.php) (install the "Inno Setup Compiler").

## Create installers

### macOS

From repository root:

```bash
./packaging/macos/create_pkg.sh [version]
```

- `version` is optional; default is `1.6.0`.
- Output: `packaging/macos/output/FadedBalancerPro-1.6.0-mac.pkg` (or the version you passed).

### Windows

1. Build the plugin: `.\build_unified.ps1` (from repo root).
2. Open the Inno Setup Compiler and load `packaging\windows\FadedBalancerPro.iss`, then compile.
   - Or from command line (if `iscc` is in PATH):  
     `iscc packaging\windows\FadedBalancerPro.iss`
3. Output: `packaging\windows\output\FadedBalancerPro-1.6.0-win64.exe`.

Update `MyAppVersion` in `FadedBalancerPro.iss` when releasing a new version.

## Release

1. Create a GitHub Release and attach:
   - **Mac:** `FadedBalancerPro-1.6.0-mac.pkg`
   - **Windows:** `FadedBalancerPro-1.6.0-win64.exe`
2. In the release notes, one line each: **Mac:** … .pkg | **Windows:** … .exe

Users run the installer, then restart DaVinci Resolve (or their OFX host). If the system blocks the installer (unidentified developer / SmartScreen), the main README and docs explain how to allow it.

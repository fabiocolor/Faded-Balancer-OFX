# Packaging FadedBalancer Pro (for maintainers / CI)

This folder contains scripts to build **unsigned** installers for end users. Users do not need to open this; they download the finished `.pkg` (Mac) or `.exe` (Windows) from the [Releases](https://github.com/fabiocolor/Faded-Balancer-OFX/releases) page.

## Prerequisites

1. **Build the plugin** (from repository root):
   - **macOS:** `./build_unified_macos.sh --clean` (bundle appears in `build_unified/FadedBalancerPro.ofx.bundle`)
   - **Windows:** `.\build_unified.ps1` (bundle appears in `build_unified\FadedBalancerPro.ofx.bundle`)

2. **macOS:** No extra tools; `pkgbuild` is built in.
3. **Windows:** [Inno Setup](https://jrsoftware.org/iscc.php) (install the "Inno Setup Compiler").

## Create installers

### macOS (one package: Install or Uninstall)

From repository root:

```bash
# Requires build first: ./build_unified_macos.sh --clean
./packaging/macos/create_combined_pkg.sh [version]
```

- `version` is optional; default is `1.6.0`.
- Output: `packaging/macos/output/FadedBalancerPro-1.6.0-mac.pkg`. User double-clicks it and chooses *Install* or *Uninstall* in the installer.

### Windows (one .exe: Install or Uninstall)

1. Build the plugin: `.\build_unified.ps1` (from repo root).
2. Compile `packaging\windows\FadedBalancerPro.iss` with Inno Setup (or `iscc packaging\windows\FadedBalancerPro.iss`).
3. Output: `FadedBalancerPro-1.6.0-win64.exe`. User runs it and chooses *Install* or *Uninstall* on the first page.

Update `MyAppVersion` in the `.iss` when releasing a new version.

## Release

1. Create a GitHub Release and attach:
   - **Mac:** `FadedBalancerPro-1.6.0-mac.pkg` (one file: Install or Uninstall)
   - **Windows:** `FadedBalancerPro-1.6.0-win64.exe` (one file: Install or Uninstall)
2. In the release notes: one line each for Mac and Windows; note that the same file installs or uninstalls.
3. Add one line for security blocks:

   **If your Mac or Windows blocks the installer,** see [Install help](https://github.com/fabiocolor/Faded-Balancer-OFX/blob/main/docs/INSTALL_HELP.md) (two clicks).

One package per platform: double-click, choose Install or Uninstall, enter password (Mac) or allow SmartScreen (Windows) once, then restart the video app if needed.

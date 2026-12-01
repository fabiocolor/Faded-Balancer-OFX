# Packaging Faded Balancer Pro

This folder contains the reproducible release-packaging scripts. Installers and
plug-in bundles for normal use are published on the [Releases](https://github.com/fabiocolor/Faded-Balancer-OFX/releases) page.

## Prerequisites

1. **Build the plugin** (from repository root):
   - **macOS:** `./build_unified_macos.sh --clean` (bundle appears in `build_unified/FadedBalancerPro.ofx.bundle`)
   - **Windows:** `.\build_unified.ps1` (bundle appears in `build_unified\FadedBalancerPro.ofx.bundle`)
   - **Linux:** `cmake -S . -B build_unified -DCMAKE_BUILD_TYPE=Release -DENABLE_LOGGING_BY_DEFAULT=OFF -DCMAKE_CUDA_ARCHITECTURES=all-major && cmake --build build_unified --parallel` (bundle appears in `build_unified/FadedBalancerPro.ofx.bundle`)

2. **macOS:** No extra tools; `pkgbuild` is built in.
3. **Windows:** [Inno Setup](https://jrsoftware.org/iscc.php) (install the "Inno Setup Compiler").
4. **Linux:** `tar`. After the local Linux build, stage `packaging/linux/install.sh`, `packaging/linux/uninstall.sh`, `docs/INSTALL_LINUX.md`, and `FadedBalancerPro.ofx.bundle` into the release tarball.

## Create installers

### macOS (one package: Install or Uninstall)

From repository root:

```bash
# Requires build first: ./build_unified_macos.sh --clean
./packaging/macos/create_combined_pkg.sh [version]
```

- `version` is optional; default is `1.9.0`.
- Output: `packaging/macos/output/FadedBalancerPro-1.9.0-mac.pkg` (wrapped into `FadedBalancerPro-1.9.0-macos.zip` for public release assets).

### Windows (one .exe: Install or Uninstall)

1. Build the plugin: `.\build_unified.ps1` (from repo root).
2. Compile `packaging\windows\FadedBalancerPro.iss` with Inno Setup (or `iscc packaging\windows\FadedBalancerPro.iss`).
3. Output: `FadedBalancerPro-1.9.0-win64.exe` (wrapped into `FadedBalancerPro-1.9.0-win64.zip` for public release assets).

Update `MyAppVersion` in the `.iss` when releasing a new version.

### Linux (self-contained `.tar.gz` with `install.sh` and `uninstall.sh`)

1. Build the plugin into `build_unified/FadedBalancerPro.ofx.bundle` (with CUDA static `cudart` + OpenCL + CPU).
2. Stage `FadedBalancerPro.ofx.bundle`, `packaging/linux/install.sh`, `packaging/linux/uninstall.sh`, and `docs/INSTALL_LINUX.md` into `FadedBalancerPro-1.9.0-linux-x86_64.tar.gz`.
3. After the Linux build, confirm the plug-in does not link `libcudart` (`ldd`) and does not import `std::filesystem` (`nm -D -u … | grep St10filesystem` must be empty). That ABI check is a local step, not a CI job.

## Release

Public release assets should be user-facing only:
- **Mac:** `FadedBalancerPro-ofx-bundle-macos.zip`
- **Windows:** `FadedBalancerPro-ofx-bundle-win64.zip`
- **Linux:** `FadedBalancerPro-ofx-bundle-linux-x86_64.tar.gz`
- **Mac installer ZIP:** `FadedBalancerPro-<version>-macos.zip` (contains `.pkg`)
- **Windows installer ZIP:** `FadedBalancerPro-<version>-win64.zip` (contains `.exe`)
- **Linux installer tarball:** `FadedBalancerPro-<version>-linux-x86_64.tar.gz` (contains `install.sh`, `uninstall.sh`, bundle, and `INSTALL_LINUX.md`)
- Optional install guides: `INSTALL_MACOS.md`, `INSTALL_WINDOWS.md`, `INSTALL_LINUX.md`

Keep technical diagnostics and check files with the maintainer, not in public release downloads.

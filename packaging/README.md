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

- `version` is optional; default is `1.11.0`.
- Output: `packaging/macos/output/FadedBalancerPro-1.11.0-mac.pkg` (wrapped into `FadedBalancerPro-1.11.0-macos.zip` for public release assets).

### Windows (one .exe: Install or Uninstall)

1. Build the plugin: `.\build_unified.ps1` (from repo root).
2. Compile `packaging\windows\FadedBalancerPro.iss` with Inno Setup (or `iscc packaging\windows\FadedBalancerPro.iss`).
3. Output: `FadedBalancerPro-1.11.0-win64.exe` (wrapped into `FadedBalancerPro-1.11.0-win64.zip` for public release assets).

Update `MyAppVersion` in the `.iss` when releasing a new version.

### Linux (self-contained `.tar.gz` with `install.sh` and `uninstall.sh`)

1. Build the plugin into `build_unified/FadedBalancerPro.ofx.bundle` (with CUDA static `cudart` + OpenCL + CPU).
2. Stage `FadedBalancerPro.ofx.bundle`, `packaging/linux/install.sh`, `packaging/linux/uninstall.sh`, and `docs/INSTALL_LINUX.md` into `FadedBalancerPro-1.11.0-linux-x86_64.tar.gz`.
3. After the Linux build, confirm the plug-in does not link `libcudart` (`ldd`) and does not import `std::filesystem` (`nm -D -u … | grep St10filesystem` must be empty). That ABI check is a local step, not a CI job.

### Command line (all platforms)

1. Build with OpenEXR linked statically, so the command runs on computers
   without OpenEXR: build OpenEXR 3.3.5 with `-DBUILD_SHARED_LIBS=OFF
   -DOPENEXR_FORCE_INTERNAL_IMATH=ON -DOPENEXR_FORCE_INTERNAL_DEFLATE=ON` and
   pass its install folder as `CMAKE_PREFIX_PATH`. On macOS build it, and the
   plug-in, for `arm64;x86_64`.
2. `python packaging/package_cli.py <version> --executable <built faded-balancer> --output dist`
   writes `FadedBalancerCLI-<version>-<platform>` with the guide, the licences
   and a manifest. It refuses uncommitted source and a version mismatch.
3. On Linux, `ldd` must list no OpenEXR, Imath or `libcudart`.
4. On Windows use the static C++ runtime, so the command starts without the
   Visual C++ Redistributable: configure OpenEXR and a separate build folder for
   the command with `-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded`, and OpenEXR
   also with `-DCMAKE_POLICY_DEFAULT_CMP0091=NEW`, without which it ignores that
   setting. `dumpbin /dependents` then lists only `KERNEL32.dll`.
5. On macOS set `MACOSX_DEPLOYMENT_TARGET=13.0` for OpenEXR, the plug-in and the
   command. Without it they need the macOS version of the build computer.

## Release

Public release assets should be user-facing only:
- **Mac:** `FadedBalancerPro-ofx-bundle-macos.zip`
- **Windows:** `FadedBalancerPro-ofx-bundle-win64.zip`
- **Linux:** `FadedBalancerPro-ofx-bundle-linux-x86_64.tar.gz`
- **Mac installer ZIP:** `FadedBalancerPro-<version>-macos.zip` (contains `.pkg`)
- **Windows installer ZIP:** `FadedBalancerPro-<version>-win64.zip` (contains `.exe`)
- **Linux installer tarball:** `FadedBalancerPro-<version>-linux-x86_64.tar.gz` (contains `install.sh`, `uninstall.sh`, bundle, and `INSTALL_LINUX.md`)
- **Command line archives:** `FadedBalancerCLI-<version>-windows-x64.zip`, `-macos-universal.tar.gz`, `-linux-x64.tar.gz`
- Optional install guides: `INSTALL_MACOS.md`, `INSTALL_WINDOWS.md`, `INSTALL_LINUX.md`

Keep technical diagnostics and check files with the maintainer, not in public release downloads.

## winget

Windows users can install with `winget install FabioColor.FadedBalancerPro`
once the package is live in
[microsoft/winget-pkgs](https://github.com/microsoft/winget-pkgs). The
submitted manifests for each version are kept in
[`packaging/windows/winget/<version>`](windows/winget/1.9.1). Submitting is free
and needs no CI here: Microsoft's own pipeline scans and test-installs the
installer.

The 1.9.1 package was submitted in
[microsoft/winget-pkgs#496451](https://github.com/microsoft/winget-pkgs/pull/496451).

For each release:

1. Wait until the plain `.exe` is live on GitHub Releases and its downloaded
   bytes match `SHA256SUMS`.
2. Copy the previous version folder under `packaging/windows/winget/` and update
   `PackageVersion`, `ReleaseDate`, `InstallerUrl`, `InstallerSha256`
   (uppercase), `LicenseUrl` and `ReleaseNotesUrl`.
3. Submit it to microsoft/winget-pkgs as `Update: FabioColor.FadedBalancerPro
   to <version>` and follow the pull request until it merges.

The manifest uses:

- `Scope: machine`, `ElevationRequirement: elevatesSelf` (the OFX folder needs
  administrator rights)
- `ProductCode: '{A1B2C3D4-E5F6-7890-ABCD-EF1234567890}_is1'`. The Inno Setup
  `AppId` registers this exact key; keep it unchanged so upgrades match.
- `InstallerType: inno` with the explicit switches:
  - `Silent: /VERYSILENT /SUPPRESSMSGBOXES /NOCANCEL /NORESTART /SP-`
  - `SilentWithProgress: /SILENT /SUPPRESSMSGBOXES /NOCANCEL /NORESTART /SP-`

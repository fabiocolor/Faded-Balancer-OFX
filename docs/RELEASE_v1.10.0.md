Free, open-source OFX plugin and command line for restoring faded colour film
scans on macOS, Windows and Linux.

### New in 1.10.0

- **Command line (`faded-balancer`).** Auto Balance, Neutral Black & White,
  Pick Neutral and Match a Reference Still on DPX and OpenEXR sequences without
  a host application. One correction per shot, so it adds no flicker. Runs on
  Metal, CUDA or OpenCL, and on the CPU when there is no GPU. It can also write
  the correction as a `.cube` LUT. See the
  [command line guide](https://github.com/fabiocolor/Faded-Balancer-OFX/blob/v1.10.0/docs/CLI.md).
- **Plugin, OpenCL:** the GPU program is rewritten to use less memory per
  pixel. It gives the same pixels as 1.9.1. CUDA, Metal and CPU processing are
  unchanged.

Drop-in update from 1.9.1. Saved grades do not change.

### Packages

- **macOS 13 or later, Universal (`arm64` + `x86_64`):**
  `FadedBalancerPro-1.10.0-macos.zip`
  (combined Install/Uninstall `.pkg`) or `FadedBalancerPro-ofx-bundle-macos.zip`.
- **Windows x64:** `FadedBalancerPro-1.10.0-win64.zip` / `.exe` installer, or
  `FadedBalancerPro-ofx-bundle-win64.zip`. No CUDA Toolkit required.
- **Linux x86_64 (Ubuntu 24.04 / glibc 2.38+):**
  `FadedBalancerPro-1.10.0-linux-x86_64.tar.gz` (`./install.sh`) or
  `FadedBalancerPro-ofx-bundle-linux-x86_64.tar.gz`. No CUDA Toolkit required.
- **Command line only:** `FadedBalancerCLI-1.10.0-windows-x64.zip`,
  `FadedBalancerCLI-1.10.0-macos-universal.tar.gz`,
  `FadedBalancerCLI-1.10.0-linux-x64.tar.gz`. Unpack and run; nothing to install.

Install guides: [macOS](https://github.com/fabiocolor/Faded-Balancer-OFX/blob/v1.10.0/docs/INSTALL_MACOS.md) · [Windows](https://github.com/fabiocolor/Faded-Balancer-OFX/blob/v1.10.0/docs/INSTALL_WINDOWS.md) · [Linux](https://github.com/fabiocolor/Faded-Balancer-OFX/blob/v1.10.0/docs/INSTALL_LINUX.md) · [Validation](https://github.com/fabiocolor/Faded-Balancer-OFX/blob/v1.10.0/docs/VALIDATION.md)

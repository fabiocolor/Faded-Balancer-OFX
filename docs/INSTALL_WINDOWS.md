# Install on Windows

[Home](../README.md) | [Validation matrix](VALIDATION.md) | [Troubleshooting](TROUBLESHOOTING.md)

## Option 1 (recommended): Installer ZIP

The Windows release bundle is prebuilt with **CUDA + OpenCL + CPU** support (CUDA runtime statically linked, OpenCL delay-loaded — no CUDA Toolkit installation required).

1. Download `FadedBalancerPro-<version>-win64.zip` from the latest release.
2. Right-click the ZIP and click **Extract All...**
3. Run the extracted installer `.exe`.
4. Restart DaVinci Resolve (or your OFX host).

Note: because the installer is unsigned, Windows SmartScreen may show a warning.
If needed, see [Install help](INSTALL_HELP.md).

## Option 2: Manual bundle ZIP

1. Download `FadedBalancerPro-ofx-bundle-win64.zip`.
2. Extract it and copy `FadedBalancerPro.ofx.bundle` to:
   `C:\Program Files\Common Files\OFX\Plugins\`
3. Restart your host.

### DustBuster+ 15

If the effect is missing from **Add Filter**, check **Configuration → General → OFX plugins**. On a workstation that uses DIAMANT's allowlist, include `FadedBalancerPro` under `[bundles]` and `com.fabiocolor.FadedBalancer` under `[plugins]` in `<DIAMANT installation>\bin64\config\OFXPluginWhitelist.txt`. Preserve the existing entries and restart DustBuster+. Look for the effect under **Fabio Color**.

## Uninstall

Delete this folder (if manually installed), or run the installer uninstall option:
`C:\Program Files\Common Files\OFX\Plugins\FadedBalancerPro.ofx.bundle`

## Build and validation

To build the current source with CUDA/OpenCL support, follow the unified build instructions and the [validation matrix](VALIDATION.md). A successful build is only a preflight; confirm the installed plug-in with a non-identity render and the matching backend completion marker in the log.

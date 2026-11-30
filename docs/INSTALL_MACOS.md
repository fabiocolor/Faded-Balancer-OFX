# Install on macOS

## Option 1 (recommended): Installer ZIP

The macOS release bundle is a Universal binary (**Apple Silicon `arm64` + Intel `x86_64`**) prebuilt with **Metal + OpenCL + CPU** support.

1. Download `FadedBalancerPro-<version>-macos.zip` from the latest release.
2. Double-click the ZIP to extract it.
3. Run the extracted installer `.pkg`.
4. Restart DaVinci Resolve (or your OFX host).

Note: because the installer is unsigned/not notarized, macOS may show a warning.
If needed, see [Install help](INSTALL_HELP.md).

## Option 2: Manual bundle ZIP

1. Download `FadedBalancerPro-ofx-bundle-macos.zip`.
2. Extract it and copy `FadedBalancerPro.ofx.bundle` to:
   `/Library/OFX/Plugins/`
3. Restart your host.

## Uninstall

Delete this folder (if manually installed), or run the installer uninstall option:
`/Library/OFX/Plugins/FadedBalancerPro.ofx.bundle`

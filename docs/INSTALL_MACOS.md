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
3. If macOS blocks the unsigned downloaded bundle, clear quarantine on the copied folder in Terminal:
   ```bash
   xattr -dr com.apple.quarantine /Library/OFX/Plugins/FadedBalancerPro.ofx.bundle
   ```
4. Restart your host.

## Option 3: No admin rights (user-folder / workshop install)

On a managed Mac without administrator privileges:

1. Extract `FadedBalancerPro-ofx-bundle-macos.zip` into a folder you own (for example `~/OFX/Plugins/` or `~/Library/OFX/Plugins/`).
2. Clear quarantine if needed (`xattr -dr com.apple.quarantine ~/OFX/Plugins/FadedBalancerPro.ofx.bundle`).
3. If using a custom folder outside `~/Library/OFX/Plugins/`, launch your host with `OFX_PLUGIN_PATH="$HOME/OFX/Plugins"` set in your environment.

## Uninstall

Delete this folder (if manually installed), or run the installer uninstall option:
`/Library/OFX/Plugins/FadedBalancerPro.ofx.bundle`

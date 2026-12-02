# Install on macOS

[Home](../README.md) | [Install help](INSTALL_HELP.md) | [Troubleshooting](TROUBLESHOOTING.md)

The macOS release is a Universal binary (**Apple Silicon `arm64` + Intel
`x86_64`**) with **Metal + OpenCL + CPU** support.

## Option 1 (recommended): Installer ZIP

1. Download `FadedBalancerPro-<version>-macos.zip` from the latest release.
2. Double-click the ZIP to extract it.
3. Open the `.pkg` installer.
4. Restart DaVinci Resolve (or your OFX host).

Because the installer is unsigned, macOS may block it the first time. See
[Install help](INSTALL_HELP.md) to allow it.

## Option 2: Manual bundle install

1. Download `FadedBalancerPro-ofx-bundle-macos.zip`.
2. Extract it and copy `FadedBalancerPro.ofx.bundle` to `/Library/OFX/Plugins/`.
3. Clear the quarantine flag if macOS blocks the bundle:
   ```bash
   xattr -dr com.apple.quarantine /Library/OFX/Plugins/FadedBalancerPro.ofx.bundle
   ```
4. Restart your host.

## Option 3: No admin rights

1. Extract `FadedBalancerPro-ofx-bundle-macos.zip` into a folder you own (for
   example `~/Library/OFX/Plugins/` or `~/OFX/Plugins/`).
2. Clear quarantine if needed:
   ```bash
   xattr -dr com.apple.quarantine ~/Library/OFX/Plugins/FadedBalancerPro.ofx.bundle
   ```
3. If using a custom folder outside `~/Library/OFX/Plugins/`, launch your host
   with `OFX_PLUGIN_PATH="$HOME/OFX/Plugins"`.

## Uninstall

Run the uninstall option in the `.pkg` installer, or delete
`/Library/OFX/Plugins/FadedBalancerPro.ofx.bundle`.

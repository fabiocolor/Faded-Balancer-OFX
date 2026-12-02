# Install on Windows

[Home](../README.md) | [Install help](INSTALL_HELP.md) | [Troubleshooting](TROUBLESHOOTING.md)

The Windows release includes **CUDA + OpenCL + CPU** support. The CUDA runtime
is statically linked and OpenCL is delay-loaded, so no CUDA Toolkit
installation is required.

## Option 1 (recommended): Installer ZIP

1. Download `FadedBalancerPro-<version>-win64.zip` from the latest release.
2. Right-click the ZIP and choose **Extract All...**
3. Run the extracted `.exe` installer.
4. Restart DaVinci Resolve (or your OFX host).

Because the installer is unsigned, Windows SmartScreen may warn you the first
time. Click **More info** → **Run anyway** (see [Install help](INSTALL_HELP.md)).

## Option 2: Manual bundle install

1. Download `FadedBalancerPro-ofx-bundle-win64.zip`.
2. Extract `FadedBalancerPro.ofx.bundle` to
   `C:\Program Files\Common Files\OFX\Plugins\`.
3. Restart your host.

## Option 3: No administrator rights

1. Extract `FadedBalancerPro.ofx.bundle` from
   `FadedBalancerPro-ofx-bundle-win64.zip` into a folder you own (for example
   `%LOCALAPPDATA%\OFX\Plugins\`).
2. Add a user environment variable `OFX_PLUGIN_PATH` pointing to that folder
   (Start → *Edit environment variables for your account* → **New…**).
3. Restart your host.

### DustBuster+ 15

If the plugin doesn't appear under **Add Filter**, check **Configuration →
General → OFX plugins**. On systems using DIAMANT's allowlist, add
`FadedBalancerPro` under `[bundles]` and `com.fabiocolor.FadedBalancer` under
`[plugins]` in `<DIAMANT installation>\bin64\config\OFXPluginWhitelist.txt`,
then restart DustBuster+. The plugin appears under **Fabio Color**.

## Uninstall

Use Windows **Installed apps** / the uninstaller, or delete
`C:\Program Files\Common Files\OFX\Plugins\FadedBalancerPro.ofx.bundle`.

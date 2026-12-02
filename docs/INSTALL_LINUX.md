# Install on Linux (x86_64)

[Home](../README.md) | [Validation matrix](VALIDATION.md) | [Troubleshooting](TROUBLESHOOTING.md)

The Linux release bundle is prebuilt with **CUDA + OpenCL + CPU** support (with the CUDA runtime statically linked, so no CUDA Toolkit installation is required).

## Option 1 (recommended): Plug-and-play package

1. Download `FadedBalancerPro-<version>-linux-x86_64.tar.gz` from the latest release.
2. Extract it and run the included installer:
   ```bash
   tar -xzf FadedBalancerPro-<version>-linux-x86_64.tar.gz
   cd FadedBalancerPro-<version>-linux-x86_64
   ./install.sh
   ```
3. Restart DaVinci Resolve, Nuke, Natron, or your OFX host.

## Option 2: Manual bundle install

1. Download `FadedBalancerPro-ofx-bundle-linux-x86_64.tar.gz`.
2. Extract `FadedBalancerPro.ofx.bundle` and copy it to:
   `/usr/OFX/Plugins/`
3. Restart your host.

## Option 3: No root / sudo rights (managed / workshop workstations)

```bash
OFX_INSTALL_DIR="$HOME/.local/share/OFX/Plugins" ./install.sh
export OFX_PLUGIN_PATH="$HOME/.local/share/OFX/Plugins${OFX_PLUGIN_PATH:+:$OFX_PLUGIN_PATH}"
```
Add the `export OFX_PLUGIN_PATH=...` line to `~/.profile` or `~/.bashrc` and restart your host.

### Optional file picker dialog helper

For the **Choose Still...** and **Export LUT** native file dialogs on Linux, install either `zenity` (GNOME/Ubuntu) or `kdialog` (KDE) if not already installed. Nuke and Natron also provide their own built-in folder browse buttons next to the path fields. In DaVinci Resolve the dialog holds Resolve's main thread while it is open, so GNOME may show "resolve is not responding" after a few seconds. Click **Wait**, not **Force Quit**, and finish choosing the file; Resolve carries on as normal.

## Uninstall

Run `./uninstall.sh` from the extracted archive, or remove:
`/usr/OFX/Plugins/FadedBalancerPro.ofx.bundle`

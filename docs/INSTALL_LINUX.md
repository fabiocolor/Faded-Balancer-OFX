# Install on Linux (x86_64)

[Home](../README.md) | [Validation](VALIDATION.md) | [Troubleshooting](TROUBLESHOOTING.md)

The Linux release includes **CUDA + OpenCL + CPU** support, with the CUDA
runtime statically linked so no CUDA Toolkit installation is required.

## Option 1 (recommended): Installer archive

1. Download `FadedBalancerPro-<version>-linux-x86_64.tar.gz` from the latest
   release.
2. Extract and run the installer:
   ```bash
   tar -xzf FadedBalancerPro-<version>-linux-x86_64.tar.gz
   cd FadedBalancerPro-<version>-linux-x86_64
   ./install.sh
   ```
3. Restart DaVinci Resolve, Nuke, Natron, or your OFX host.

## Option 2: Manual bundle install

1. Download `FadedBalancerPro-ofx-bundle-linux-x86_64.tar.gz`.
2. Extract `FadedBalancerPro.ofx.bundle` into `/usr/OFX/Plugins/`.
3. Restart your host.

## Option 3: No root / sudo rights

```bash
OFX_INSTALL_DIR="$HOME/.local/share/OFX/Plugins" ./install.sh
export OFX_PLUGIN_PATH="$HOME/.local/share/OFX/Plugins${OFX_PLUGIN_PATH:+:$OFX_PLUGIN_PATH}"
```

Add the `export` line to `~/.profile` or `~/.bashrc` and restart your host.

### Native file dialogs

**Choose Still...** and **Export LUT** use `zenity` (GNOME/Ubuntu) or `kdialog`
(KDE) when installed. In DaVinci Resolve, GNOME may show a "resolve is not
responding" dialog while the picker is open—click **Wait** and finish choosing
your file; Resolve resumes normally once the picker closes.

## Uninstall

Run `./uninstall.sh` from the extracted archive, or remove
`/usr/OFX/Plugins/FadedBalancerPro.ofx.bundle`.

# Install on Windows

[Home](../README.md) | [Install help](INSTALL_HELP.md) | [Troubleshooting](TROUBLESHOOTING.md)

The Windows release includes **CUDA + OpenCL + CPU** support. The CUDA runtime
is statically linked and OpenCL is delay-loaded, so no CUDA Toolkit
installation is required.

Close DaVinci Resolve (or your OFX host) before installing or upgrading, and
restart it afterwards.

> **Coming soon: winget.** Faded Balancer Pro has been submitted to the Windows
> Package Manager and has passed Microsoft's automated checks, including its
> malware scan. It is waiting for approval
> ([microsoft/winget-pkgs#496451](https://github.com/microsoft/winget-pkgs/pull/496451)).
> Once approved, you'll be able to install with
> `winget install FabioColor.FadedBalancerPro`, without browser or SmartScreen
> warnings. Until then, use one of the options below. We're also looking for a
> free way to code-sign future Windows releases.

## Option 1: Installer ZIP

1. Download `FadedBalancerPro-<version>-win64.zip` from the latest release.
2. Right-click the ZIP and choose **Extract All...**
3. Run the extracted `.exe` installer.
4. Restart DaVinci Resolve (or your OFX host).

Because the installer is unsigned, Windows SmartScreen may warn you the first
time. Click **More info** → **Run anyway** (see [Install help](INSTALL_HELP.md)).

## Option 2: Plugin bundle ZIP (no installer)

Use this if your browser, antivirus or SmartScreen blocks the installer. It
contains only the plugin itself.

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

## Antivirus warnings

The installer and plugin are not code-signed, because the project is free and
has no paid certificate. A few antivirus engines occasionally flag unsigned
installers with generic or machine-learning verdicts (names like
`BehavesLike…`, `Generic…` or just `Malicious`) even though the file is clean.
To check that your download is the genuine release:

1. Download `SHA256SUMS` from the same release.
2. In PowerShell, run:

   ```powershell
   Get-FileHash .\FadedBalancerPro-<version>-win64.exe -Algorithm SHA256
   ```

3. Confirm the hash matches the line for that file in `SHA256SUMS`.

If your antivirus still blocks the installer, use Option 2. If you see a named
detection, please [open an issue](https://github.com/fabiocolor/Faded-Balancer-OFX/issues)
with the scanner name and the VirusTotal link so it can be reported as a false
positive.

### DustBuster+ 15

If the plugin doesn't appear under **Add Filter**, check **Configuration →
General → OFX plugins**. On systems using DIAMANT's allowlist, add
`FadedBalancerPro` under `[bundles]` and `com.fabiocolor.FadedBalancer` under
`[plugins]` in `<DIAMANT installation>\bin64\config\OFXPluginWhitelist.txt`,
then restart DustBuster+. The plugin appears under **Fabio Color**.

## Uninstall

Use Windows **Installed apps** / the uninstaller, or delete
`C:\Program Files\Common Files\OFX\Plugins\FadedBalancerPro.ofx.bundle`.

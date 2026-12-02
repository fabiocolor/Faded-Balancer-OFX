# Troubleshooting

[Home](../README.md) | [Quick Start](QUICK_START_TUTORIAL.md) | [Parameter Reference](PARAMETER_REFERENCE.md) | [FAQ](FAQ.md)

---

## macOS or Windows blocks the installer

The installers are unsigned. Follow [Install help](INSTALL_HELP.md) for the
exact steps to allow them on macOS Gatekeeper or Windows SmartScreen.

## Plugin does not appear in the host

1. Confirm `FadedBalancerPro.ofx.bundle` is in the expected OFX folder:
   - **macOS:** `/Library/OFX/Plugins/` (or `~/Library/OFX/Plugins/`)
   - **Windows:** `C:\Program Files\Common Files\OFX\Plugins\`
   - **Linux:** `/usr/OFX/Plugins/` (or `$OFX_PLUGIN_PATH`)
2. Remove any old standalone variants (CPU-only, Metal-only, CUDA-only, or
   OpenCL-only bundles from earlier versions).
3. Restart your host application.
4. In **DustBuster+ 15**, check **Configuration → General → OFX plugins** and,
   if an allowlist is enabled, add `FadedBalancerPro` and
   `com.fabiocolor.FadedBalancer` to `OFXPluginWhitelist.txt` (see
   [Install on Windows](INSTALL_WINDOWS.md)).

## Linux: "resolve is not responding" while choosing a file

When **Choose Still...** or **Export LUT** opens a `zenity` or `kdialog` file
picker in DaVinci Resolve on Linux, GNOME may show a "resolve is not
responding" prompt after a few seconds because the dialog blocks Resolve's main
thread. Click **Wait** (not **Force Quit**) and pick your file—Resolve resumes
normally once the dialog closes.

If no picker opens at all, install `zenity` (GNOME/Ubuntu) or `kdialog` (KDE),
or paste the path directly into the text field.

## Running on CPU instead of GPU

Your host selects the render backend from the ones compiled into the bundle
(Metal on macOS; CUDA and OpenCL on Windows/Linux; CPU fallback everywhere):

- **NVIDIA:** make sure current NVIDIA drivers are installed (no CUDA Toolkit
  is required for release builds—the CUDA runtime is statically linked).
- **AMD / Intel:** make sure GPU drivers with OpenCL support are installed and
  OpenCL processing is enabled in your host preferences.
- **macOS:** Metal is used automatically on macOS 10.13+.

To confirm which backend actually ran, enable diagnostic logging below and look
for `processImagesMetal`, `processImagesCUDA`, `processImagesOpenCL`, or
`CPU fallback active`.

## Enabling diagnostic logs

Release builds keep logging off by default. To record a log when diagnosing an
issue, set `OFX_PLUGIN_LOGFILE` before launching your host:

**macOS / Linux:**
```bash
export OFX_PLUGIN_LOGFILE="$HOME/FadedBalancerPro.log"
```

**Windows (PowerShell):**
```powershell
[System.Environment]::SetEnvironmentVariable("OFX_PLUGIN_LOGFILE", "$env:USERPROFILE\FadedBalancerPro.log", "User")
```

Restart your host, reproduce the issue, then unset `OFX_PLUGIN_LOGFILE` when
done. A healthy render log looks like:

```text
[14:43:20] [FadedBalancerUnified] Plugin ID: com.fabiocolor.FadedBalancer
[14:43:20] [FadedBalancerUnified] Version: 1.9
[14:43:20] [FadedBalancerUnified]   Host Name: DaVinciResolve
[14:43:23] [FadedBalancerUnifiedProcessor] processImagesCUDA: Starting CUDA processing
```

## Reporting a bug

Open an issue on
[GitHub Issues](https://github.com/fabiocolor/Faded-Balancer-OFX/issues) and
include:

- OS, GPU, and host application version
- Steps to reproduce
- The diagnostic log (if applicable)

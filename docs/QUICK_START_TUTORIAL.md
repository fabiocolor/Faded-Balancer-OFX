# Quick Start Tutorial

[Home](../README.md) | [Preset Guide](PRESET_GUIDE.md) | [FAQ](FAQ.md) | [Parameter Reference](PARAMETER_REFERENCE.md)

---

## 1. Install the plugin

**Recommended:** Use the installer ZIP (easiest).

1. Go to the [Releases](https://github.com/fabiocolor/Faded-Balancer-OFX/releases) page.
2. Download the installer ZIP for your system:
   - **Mac:** `FadedBalancerPro-<version>-macos.zip`
   - **Windows:** `FadedBalancerPro-<version>-win64.zip`
3. Follow:
   - [Install on macOS](INSTALL_MACOS.md)
   - [Install on Windows](INSTALL_WINDOWS.md)
4. If your system blocks the download or extracted plugin, see [Install help](INSTALL_HELP.md).
5. Restart DaVinci Resolve (or your video application).

The plugin will appear as **FadedBalancerPro** in the effects list.

**💡 Tip:** If the plugin doesn't appear or fails to load, check the log file. The plugin creates `FadedBalancerPro_Unified.log` where your host was launched. See the [Troubleshooting Guide](TROUBLESHOOTING.md) for details.

**Advanced:** If you prefer to build from source (e.g. on Linux), see [Building from source](../README.md#advanced-building-from-source) in the README.

---

## 2. Apply the plugin

In DaVinci Resolve:
1. Open the **Color** page.
2. Open the **Effects Library**.
3. Search for **FadedBalancerPro**.
4. Drag the effect onto your clip (or double-click to add it).

The plugin also works in other hosts such as Natron and Nuke.

---

## 3. Balance a faded shot

On faded footage, open the **Balance** page, keep **Analyse from: Auto** and press **Balance**. The plug-in solves the shot together with its reel and fills the white and black point and the tone balance with editable values; the status line says which level was used. For a whole reel, balance shot by shot as described in [Balancing a faded reel](WORKFLOWS.md#workflow-6-balancing-a-faded-reel). To fix individual colours afterwards, use **Reference matching** (for example a box over a face with a built-in skin tone).

## 3b. Let Pro analyze the current frame (single-channel recovery)


For footage with a suspected single-channel imbalance, park on a representative frame and click **Analyze Current Frame**. A successful analysis visibly resolves Recovery Target to Red, Green, or Blue and fills editable dark/bright recovery samples. If the evidence is ambiguous, recovery stays Off.

See [Channel Recovery](CHANNEL_RECOVERY.md) for the analysis and fail-closed rules.

---

## 4. Start with a preset

Choose a preset from the Preset dropdown. A good starting point for most scans is:
- Balanced Aggregate

Presets update the UI sliders so you can see and adjust the exact values.

---

## 5. Diagnose with Channel Preview

Use Channel Preview to inspect damage by channel:
- Red Only: often most faded in magenta casts
- Green Only: typically the healthiest channel
- Blue Only: may retain shadow detail

Return to Normal after diagnosis.

---

## 6. Control intensity

Use the Fade Correction slider (0.0 to 1.0) to set the overall correction strength.

---

## 7. Fine-tune with LGGO and Mixing

- Use Global LGGO (Lift, Gamma, Gain, Offset) for overall balance
- Use per-channel LGGO for targeted fixes
- Use Mixing Shadows/Highlights to limit repairs to tonal ranges
- Use Donor Luminance to control how strongly channels contribute

---

## 8. Save a custom preset

1. Enter a name in Preset Name
2. Click Save Preset
3. Reload the plugin to see it in the dropdown

Custom preset locations:
- macOS: `~/Documents/FadedBalancerPro/Templates/`
- Windows: `%USERPROFILE%\Documents\FadedBalancerPro\Templates\`
- Linux: `~/Documents/FadedBalancerPro/Templates/`

---

## Verify GPU backend

The OFX host selects one of the backends compiled into the unified plug-in. Check the plug-in log for the processing path actually entered.

**Finding the log file:**
- **Default location**: `%TEMP%\FadedBalancerPro_Unified.log` on Windows; `$TMPDIR/FadedBalancerPro_Unified.log` or `/tmp/FadedBalancerPro_Unified.log` on macOS/Linux
- **Recommended**: Set a fixed location via `OFX_PLUGIN_LOGFILE` environment variable (see [Troubleshooting Guide](TROUBLESHOOTING.md))

**What to look for in the log:**
```
[14:43:20] [FadedBalancerUnified] Factory::describe() - CUDA support enabled
[14:43:23] [FadedBalancerUnified] render: CUDA enabled=1, stream=000001F98429C950
[14:43:23] [FadedBalancerUnifiedProcessor] processImagesCUDA: Starting CUDA processing
```

The log file contains comprehensive information about:
- Plugin loading and host information
- GPU backend selection (CUDA, Metal, OpenCL, or CPU)
- Render operations with full details
- Parameter changes and preset applications
- Any errors or warnings

See the [Troubleshooting Guide](TROUBLESHOOTING.md) for detailed instructions on using logs for debugging.

---

## Next steps

- [Preset Guide](PRESET_GUIDE.md)
- [Parameter Reference](PARAMETER_REFERENCE.md)
- [FAQ](FAQ.md)
- [Troubleshooting](TROUBLESHOOTING.md)

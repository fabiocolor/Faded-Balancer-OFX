# Quick Start Tutorial

[Home](../README.md) | [Preset Guide](PRESET_GUIDE.md) | [FAQ](FAQ.md) | [Parameter Reference](PARAMETER_REFERENCE.md)

---

## 1. Install the plugin

Build the unified plugin and copy the bundle to your OFX plugins directory:

- macOS: `~/Library/OFX/Plugins/`
- Windows: `C:\Program Files\Common Files\OFX\Plugins\`
- Linux: `~/.local/share/OFX/Plugins/`

Restart your host application after installation.

**💡 Tip:** If the plugin doesn't appear or fails to load, check the log file first! The plugin automatically creates `FadedBalancerPro_Unified.log` in the directory where the host application was launched. This log file contains detailed information about plugin loading and will help identify any issues. See the [Troubleshooting Guide](TROUBLESHOOTING.md) for details.

---

## 2. Apply the plugin

In DaVinci Resolve:
1. Open the Color page
2. Open the Effects Library
3. Search for "FadedBalancerPro"
4. Apply it to your clip

The plugin also works in other OFX hosts such as Natron and Nuke.

---

## 3. Start with a preset

Choose a preset from the Preset dropdown. A good starting point for most scans is:
- Balanced Aggregate

Presets update the UI sliders so you can see and adjust the exact values.

---

## 4. Diagnose with Channel Preview

Use Channel Preview to inspect damage by channel:
- Red Only: often most faded in magenta casts
- Green Only: typically the healthiest channel
- Blue Only: may retain shadow detail

Return to Normal after diagnosis.

---

## 5. Control intensity

Use the Fade Correction slider (0.0 to 1.0) to set the overall correction strength.

---

## 6. Fine-tune with LGGO and Mixing

- Use Global LGGO (Lift, Gamma, Gain, Offset) for overall balance
- Use per-channel LGGO for targeted fixes
- Use Mixing Shadows/Highlights to limit repairs to tonal ranges
- Use Donor Luminance to control how strongly channels contribute

---

## 7. Save a custom preset

1. Enter a name in Preset Name
2. Click Save Preset
3. Reload the plugin to see it in the dropdown

Custom preset locations:
- macOS: `~/Documents/FadedBalancerPro/Templates/`
- Windows: `%USERPROFILE%\Documents\FadedBalancerPro\Templates\`
- Linux: `~/Documents/FadedBalancerPro/Templates/`

---

## Verify GPU backend

The unified plugin automatically selects the fastest available backend. Check the plugin log file for backend selection information.

**Finding the log file:**
- **Default location**: `FadedBalancerPro_Unified.log` (in the directory where the host application was launched)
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

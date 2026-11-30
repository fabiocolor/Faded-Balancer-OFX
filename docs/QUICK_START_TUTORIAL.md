# Quick Start Tutorial

[Home](../README.md) | [Preset Guide](PRESET_GUIDE.md) | [FAQ](FAQ.md) | [Parameter Reference](PARAMETER_REFERENCE.md)

---

## 1. Install the plugin

**Recommended:** Use the installer ZIP (easiest).

1. Go to the [Releases](https://github.com/fabiocolor/Faded-Balancer-OFX/releases) page.
2. Download the plug-and-play package for your system:
   - **Mac:** `FadedBalancerPro-<version>-macos.zip`
   - **Windows:** `FadedBalancerPro-<version>-win64.zip`
   - **Linux:** `FadedBalancerPro-<version>-linux-x86_64.tar.gz`
3. Follow:
   - [Install on macOS](INSTALL_MACOS.md)
   - [Install on Windows](INSTALL_WINDOWS.md)
   - [Install on Linux](INSTALL_LINUX.md)
4. If your system blocks the download or extracted plugin, see [Install help](INSTALL_HELP.md).
5. Restart DaVinci Resolve (or your video application).

The plugin will appear as **Faded Balancer Pro** (under **Fabio Color**) in the effects list.

**💡 Tip:** Release builds keep logging off by default. To capture a diagnostic log, set `OFX_PLUGIN_LOGFILE` before launching your host. See the [Troubleshooting Guide](TROUBLESHOOTING.md) for details.

**Advanced:** If you prefer to build from source (e.g. on Linux), see [Building from source](../README.md#advanced-building-from-source) in the README.

---

## 2. Apply the plugin

In DaVinci Resolve:
1. Open the **Color** page.
2. Open the **Effects Library**.
3. Search for **Faded Balancer Pro**.
4. Drag the effect onto your clip (or double-click to add it).

The plugin also works in other hosts such as Natron and Nuke.

---

## 3. Balance a faded shot

Park on a frame with detail across the subject and press **Auto Balance**. Read **Analysis Status**. If there is too little evidence, try another frame. For a single-frame solve, select **Current Frame** under **Reel Settings → Balance Mode**.

Adjust **Balance Strength** and turn on **Before / After** to compare the source on the left with the result on the right. If a known neutral still has a cast, set **Neutral Position** over a grey object and press **Pick Neutral**. The plug-in measures a patch of source pixels and repeats the balance. **Reset Balance** clears the balance solution.

### DustBuster+ 15.0.37 on a continuous reel

1. Mark the shot changes as **CUT** markers. Add Faded Balancer across the desired reel range. Right-click its bar in **Filter Track**, then choose **Change Filter Range → Split on Cuts**. Check the **From** and **To** in the inspector before grading.
2. Select a filter range **and park the playhead inside it** on a representative frame. Press **Auto Balance** — the plug-in calculates the balance on that frame and copies the grade token to your clipboard. Because DustBuster+ 15.0.37 only renders and saves values entered by the operator into its project file, click **Shot Balance (Ctrl+V to save)**, press **`Ctrl+V`** then **Enter** to apply and save it on that filter range. Adjust **Balance Strength** by eye. Use **Copy Balance** anytime to re-copy an already-saved shot grade and paste it onto another cut.
3. For a reference still, press **Choose Still...** to pick a PNG or JPEG (no path typing needed), choose **Still encoding**, press **Match Whole Frame** (which also copies the fitted match to your clipboard), click **Shot Match (Ctrl+V to save)**, press **`Ctrl+V`** then **Enter**, and turn on **Use Reference Match**. Set **Whole-Frame Strength** to taste. Use **Copy Reference Match** to copy a saved match to another range.

For a neutral pick, enter the position of a known grey detail in **Neutral Position (0-1)** (the centre is `0.5, 0.5`), press **Pick Neutral** (auto-copied to clipboard), then paste (`Ctrl+V` + **Enter**) into **Shot Balance (Ctrl+V to save)**.

The project stores both pasted values on that filter range. You can close the project and render it later with the reference image offline. To remove a saved balance, clear **Shot Balance** and press **Enter** (or press **Reset Balance** to clear an unsaved preview). To compare with the balance alone, switch off **Use Reference Match**. If you move a CUT afterward, check the filter ranges again.

## 4. Match one colour

Choose a **Target Preset**, such as a skin tone, and inspect **Show Affected Colours**. Use **Match Strength** to control its effect. **Find Colour Again** measures the selected material on the current frame. Switch off the coverage preview after checking it.

## 5. Match a reference still

Press **Choose Still...** to browse for a PNG or JPEG reference still (or paste a path into **Reference Still**, or wire the optional **Reference** input pin in Resolve/Nuke). Set **Still encoding** to suit the relationship between the still and your working image. If the source is linear Rec.709 and the reference is an ordinary sRGB image, select **sRGB still to linear Rec.709**. Press **Match Whole Frame** and read **Reference Status**.

To export a 3D `.cube` LUT of the active balance and reference match, press **Choose .cube...** (or simply leave **New .cube file** empty and press **Export LUT** to open a native Save dialog).

An aligned colour copy of the same frame gives the matcher the strongest correspondence. A chart can be effective when the same chart is visible in the source. A different shot, painting or unrelated chart can change the overall palette. When the source has too little hue information, the palette fallback can tint an entire shot. Compare using **Use Reference Match**, then set **Whole-Frame Strength** by eye.

## 6. Balance the rest of the reel

To share shot measurements on this computer, enter a distinct **Reel** name for the print and use the same name on its other shots. Leave the field empty to keep measurements out of shared reel memory. Turn **Before / After** and **Show Affected Colours** off before delivery.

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

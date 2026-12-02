# Quick Start Tutorial

[Home](../README.md) | [Workflows](WORKFLOWS.md) | [Parameter Reference](PARAMETER_REFERENCE.md) | [FAQ](FAQ.md)

---

## 1. Install

1. Download the package for your OS from the
   [Releases](https://github.com/fabiocolor/Faded-Balancer-OFX/releases) page:
   - **macOS:** `FadedBalancerPro-<version>-macos.zip`
   - **Windows:** `FadedBalancerPro-<version>-win64.zip`
   - **Linux:** `FadedBalancerPro-<version>-linux-x86_64.tar.gz`
2. Follow the install guide for [macOS](INSTALL_MACOS.md),
   [Windows](INSTALL_WINDOWS.md), or [Linux](INSTALL_LINUX.md). If your OS
   warns about an unsigned installer, see [Install help](INSTALL_HELP.md).
3. Restart your host application.

The plugin appears as **Faded Balancer Pro** under **Fabio Color**. To build
from source instead, see [Build from source](../README.md#build-from-source).

---

## 2. Apply the plugin

- **DaVinci Resolve:** open the **Color** page, find **Faded Balancer Pro** in
  the Effects Library, and drag it onto a node.
- **Nuke / Natron:** press Tab and search for **Faded Balancer Pro**.

---

## 3. Balance a faded shot

1. Park on a representative frame and press **Auto Balance**.
2. Check **Analysis Status** to confirm the solve (or move to a clearer frame
   if there wasn't enough image detail).
3. Toggle **Before / After** to compare original vs. balanced, and adjust
   **Balance Strength** if needed.
4. If a known grey still carries a tint, set **Neutral Position** over it and
   press **Pick Neutral** to anchor the balance.
5. Press **Reset Balance** anytime to return to the original image.

### Balancing across a whole reel

Under **Reel Settings**, enter a **Reel** name (for example `Reel_01`) and use
the same name across shots from that print. Auto Balance shares measurements
across the reel to keep shot-to-shot balance steady while protecting unusual
scenes. Leave **Reel** blank for an independent shot.

---

## 4. Match one colour (optional)

Use **Match One Colour** to refine a single material such as skin tones,
foliage, or sky:

1. Choose a **Target Preset**.
2. Toggle **Show Affected Colours** to verify which pixels are targeted (press
   **Find Colour Again** if you moved to a different frame).
3. Dial **Match Strength**, then switch **Show Affected Colours** back off.

---

## 5. Match a reference still (optional)

If you have a surviving colour copy (DVD, telecine, or print frame):

1. Press **Choose Still...** to pick a PNG or JPEG (or connect the optional
   **Reference** input pin).
2. Set **Still encoding** to match your timeline (for example **sRGB still to
   linear Rec.709** if working in linear).
3. Press **Match Whole Frame** and check **Reference Status**.
4. Toggle **Use Reference Match** to compare and set **Whole-Frame Strength**
   by eye.

An aligned frame from the same shot gives the cleanest match.

---

## 6. Export a 3D LUT (optional)

Under **Export LUT**, press **Export LUT** (or pick a path first with **Choose
.cube...**) to write the active balance and reference match to a 33×33×33
`.cube` file.

Before final rendering, make sure **Before / After** and **Show Affected
Colours** are turned off.

---

## DustBuster+ 15.0.37 on a continuous reel

DustBuster+ only saves parameter values entered directly by the operator, so
Faded Balancer Pro includes a **Copy / Paste Grade** section on that host:

1. Mark shot changes with **CUT** markers, apply Faded Balancer across the
   reel, right-click the bar in **Filter Track**, and choose **Change Filter
   Range → Split on Cuts**.
2. Select a range, park inside it, and press **Auto Balance** (the solved grade
   is copied to your clipboard automatically). Click **Shot Balance (Ctrl+V to
   save)**, press **Ctrl+V**, and press **Enter**.
3. For a reference still, press **Choose Still...**, press **Match Whole
   Frame**, paste (`Ctrl+V`, **Enter**) into **Shot Match (Ctrl+V to save)**,
   and enable **Use Reference Match**.
4. For a neutral pick, enter coordinates in **Neutral Position (0-1)** (centre
   is `0.5, 0.5`), press **Pick Neutral**, and paste into **Shot Balance**.

Saved ranges render offline even if the reference still is later moved. Use
**Copy Balance** or **Copy Reference Match** to copy a grade to another range.

---

## Next steps

- [Workflows](WORKFLOWS.md) — reel balancing and QC checklist
- [Parameter Reference](PARAMETER_REFERENCE.md) — every control explained
- [Troubleshooting](TROUBLESHOOTING.md) — logs, GPU backend check, and common fixes

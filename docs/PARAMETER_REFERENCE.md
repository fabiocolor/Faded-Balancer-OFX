# Parameter Reference

[Home](../README.md) | [Quick Start](QUICK_START_TUTORIAL.md) | [Workflows](WORKFLOWS.md) | [FAQ](FAQ.md)

---

Faded Balancer Pro 1.9 puts all everyday controls on a single panel, grouped by
task. Exact ranges and defaults are shown in your host UI.

## Balance

| Control | ID | What it does |
| --- | --- | --- |
| **Auto Balance** | `autoBalanceFrame` | Analyzes the picture in optical density and solves the colour balance using the selected **Balance Mode**. |
| **Analysis Status** | `analysisStatus` | Reports how the balance was solved (shot, shot + reel, or already balanced). |
| **Balance Strength** | `autoUnfadeStrength` | Blends between the original image (`0`) and the full balance (`1`). |
| **Before / After** | `compareBalance` | Split-screen wipe in the viewer (left = original, right = balanced). Turn off before rendering. |
| **Neutral Position** | `neutralPosition` | Normalized `(X, Y)` point (`0–1`, centre `0.5, 0.5`) placed over a known neutral grey in the source. |
| **Pick Neutral** | `sampleNeutralPosition` | Samples a patch around **Neutral Position** and re-solves the balance anchored on that grey. |
| **Reset Balance** | `resetAutoUnfade` | Clears the current balance and neutral picks back to identity. |

## Match One Colour

Refine a single material after Auto Balance without affecting neutral greys.

| Control | ID | What it does |
| --- | --- | --- |
| **Target Preset** | `matchPatch1TargetPreset` | Choose a built-in target (Skin: fair/light/medium/dark/deep, Foliage, Grass, Blue sky, Water, Sand/earth, Fire, Neutral grey) or a custom target. |
| **Find Colour Again** | `autoDetectMatchPatch` | Re-scans the current balanced frame to locate pixels matching the chosen preset. |
| **Action** | `matchPatch1Mode` | **Off**, **Match colour** (shift toward target), or **Protect colour** (shield from whole-frame matching). |
| **Match Strength** | `matchPatch1Strength` | Controls the strength of the targeted colour adjustment. |
| **Show Affected Colours** | `matchCoverage` | Shows a coverage matte of pixels affected by the match (white = full, black = untouched). Turn off before rendering. |

## Match a Reference Still

Align overall hue and saturation to a surviving colour reference.

| Control | ID | What it does |
| --- | --- | --- |
| **Reference Still** | `referenceFile` | Path to a PNG or JPEG reference image. Leave empty to use the optional **Reference** OFX input pin. |
| **Choose Still...** | `chooseReferenceStill` | Opens a file picker for a PNG or JPEG still. |
| **Still encoding** | `referenceEncoding` | Selects how the still maps to your working space (same space, or **sRGB still to linear Rec.709**). |
| **Match Whole Frame** | `captureFrameMatch` | Compares the balanced frame against the reference still and computes a 12-sector hue/chroma fit. Near-empty source channels are capped so grain isn't stretched. |
| **Use Reference Match** | `frameMatchEnabled` | Toggles the fitted reference match on or off. |
| **Whole-Frame Strength** | `frameMatchStrength` | Blends the reference match strength. |
| **Reference Status** | `referenceStatus` | Shows how many hue sectors matched and whether any were held back due to weak source colour. |

Saved projects store the fitted match inside the plugin, so they continue to
render even if the reference image is moved offline.

## Reel Settings

| Control | ID | What it does |
| --- | --- | --- |
| **Balance Mode** | `analysisScope` | **Auto (Shot + Reel)** (default): solves the shot and cross-checks it with the reel. **Current Shot**: current shot only. **Whole Reel**: solves across the entire reel/clip. **Current Frame**: solves only the parked frame. |
| **Reel** | `reelName` | Shared reel name (empty by default). Shots with the same name share compact analysis samples on this computer so Auto Balance stays consistent across cuts. |
| **Clear reel memory** | `clearReelMemory` | Clears stored samples for the current **Reel** name on this computer. Existing shot grades are unaffected. |

Reel memory is stored locally per user:
- **macOS:** `~/Library/Application Support/FadedBalancer/reels/`
- **Windows:** `%APPDATA%\FadedBalancer\reels\`
- **Linux:** `~/.local/share/FadedBalancer/reels/` (or `$XDG_DATA_HOME/FadedBalancer/reels/`)

## Export LUT

| Control | ID | What it does |
| --- | --- | --- |
| **New .cube file** | `referenceCubePath` | Output path for the exported `.cube` file. Leave empty to be prompted on export. |
| **Choose .cube...** | `chooseCubePath` | Opens a Save dialog to choose the output path. |
| **Export LUT** | `exportMatchCube` | Writes the active Auto Balance and Reference Match as a 33×33×33 `.cube` LUT. |

## Copy / Paste Grade (DustBuster+ only)

Shown in DIAMANT-Film DustBuster+ 15 so solved grades persist in project files:
**Shot Balance (Ctrl+V to save)** (`dustShotBalance`), **Copy Balance**,
**Shot Match (Ctrl+V to save)** (`dustShotMatch`), and **Copy Reference Match**.
See the [DustBuster+ steps](QUICK_START_TUTORIAL.md#dustbuster-15037-on-a-continuous-reel).

---

## Compatibility with older projects

Parameters from v1.6–v1.8 (built-in manual presets, Fade Correction,
two-point channel recovery, per-channel LGGO, channel mixing/replacement, and
legacy optical-density controls) remain defined internally with their original
IDs, but are hidden in the 1.9 UI. Existing projects saved with earlier
versions continue to open and render identically.

Implementation files: `src/FadedBalancerPro_Unified.cpp` (parameters, solver,
CPU/Metal host), `src/FadedBalancerCUDA.cu`, `src/FadedBalancerOpenCL.cl`, and
`src/FadedBalancerMetal_Kernel.h`.

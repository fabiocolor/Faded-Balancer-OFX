# Parameter Reference

The simplified 1.9 panel is described in the [quick start](QUICK_START_TUTORIAL.md). This reference also covers saved parameters and controls from earlier panels.


[Home](../README.md) | [Quick Start](QUICK_START_TUTORIAL.md) | [Channel Recovery](CHANNEL_RECOVERY.md) | [Preset Guide](PRESET_GUIDE.md) | [FAQ](FAQ.md)

This reference summarizes the Faded Balancer Pro controls. Exact ranges and defaults are shown in your host UI.

The simplified panel groups its controls by task across every host (**Auto Balance**, **Pick Neutral**, **Match One Colour**, **Match a Reference Still** with **Choose Still...**, and **Export LUT** with **Choose .cube...** / automatic Save dialog). On DustBuster+ 15.0.37, **Auto Balance**, **Pick Neutral**, and **Match Whole Frame** automatically copy the solved grade token to the clipboard so you can paste (`Ctrl+V`, Enter) straight into **Shot Balance (Ctrl+V to save)** (`dustShotBalance`) or **Shot Match (Ctrl+V to save)** (`dustShotMatch`) in the separate **Copy / Paste Grade** section; **Copy Balance** and **Copy Reference Match** re-copy saved grades anytime to transfer between cuts. **Balance Strength**, **Use Reference Match**, and **Whole-Frame Strength** remain ordinary host controls. An empty field preserves the behavior of grades saved with earlier versions. [DustBuster+ workflow](QUICK_START_TUTORIAL.md#dustbuster-15037-on-a-continuous-reel)

## Layout: Balance page and Expert page

The everyday controls sit on one **Balance** page meant to fit on screen without scrolling: the **Auto balance** block and a short **Target matching** block. Every other control is on the **Expert** page, with its parameter ID unchanged. Natron and Nuke show the two pages as tabs. Other hosts get one page: the Expert controls follow the main ones, inside one collapsed **Expert controls** group, or after an "Expert controls" separator in plain-label hosts.

## Auto balance (Balance page)

Every value Balance works out is written to a control on this page and stays editable.

| Control | ID | What it is |
|---|---|---|
| Balance | `autoBalanceFrame` | Runs the analysis at the chosen scope and fills every value below. |
| Analyse from | `analysisScope` | **Auto** (default): solves the shot (stopping at cuts) together with the reel at equal weight: the whole clip in hosts that give the plug-in the whole reel (Natron, Nuke), otherwise the shots already saved in the same Reel (Resolve). Also **Current frame**, **Shot**, **Whole reel/clip** (choice order unchanged). |
| Reel | `reelName` | Name of the shared reel memory (empty by default: reel sharing off). Shots with the same name are checked against each other. Use one name per print reel. |
| Analysis Status | `analysisStatus` | Which level was used and why, the solver result, and the colour stretch limit. |
| Neutral pick 1, Neutral pick 2 | `neutralHint`, `neutralPick2` | Optional source colours of something that should be grey, white or black. Picking re-runs Balance. Each pick bends the curve near its own brightness (Gaussian reach 0.3 D) so it lands exactly on neutral; one light and one dark pick work best. (0,0,0) = automatic. |
| White / black point | `toneEndpoints` | Measured source green level of the shot's white and black (linear values). |
| White, Highlights, Mids, Shadows, Black | `toneWhite` … `toneBlack` | The balance at five tones evenly spaced in density between the white and black points. Each has **Warm** (+ warmer, − cooler) and **Magenta** (+ magenta, − green), in density × 100. |
| Colour stretch limit | `toneChromaLimit` | Greys follow the full curve; a colour's distance from grey is stretched at most this many times (default 3, 0 = off). Keeps bright skin and lamps from going pink on badly faded channels. |
| Restoration Strength | `autoUnfadeStrength` | Blend of the whole balance. |
| Reset Auto Solution | `resetAutoUnfade` | Clears the balance, the picks and the legacy density values. |

**How the curve works.** Green passes through. Red and blue each follow a straight-segment density curve through the five tones: a neutral at a tone has red density `(Magenta + Warm) / 100` and blue density `(Magenta − Warm) / 100` above green. Segment slopes are held within 0.15–12. Beyond the measured white and black the curve runs parallel to green, so super-whites and letterbox bars keep the neutrality of the measured endpoint. The solver reads the five tones off the shot's measured neutral grey ladder after its grey-pixel refinement, uses no dye crosstalk, and damps the curve toward identity on one-colour scenes and when the result would overshoot the source cast.

**Shot sampling.** A shot is read from the playhead. Each frame is summarised by the 10/25/50/75/90 % optical-density levels of every dye record; a frame belongs to the shot while its levels stay within 0.06 D (mean of the 15 values) of the frames already accepted. A one-off change (flash, blur, a passing object) is skipped; a change that persists into the next step ends the shot. In hosts where each shot is its own clip (Resolve) the plug-in walks forward only, in 4-frame steps, keeping a frame every 12 (up to 8), because the host serves source frames across the edit. In whole-reel hosts it reads up to 72 frames either side of the playhead. **Whole reel/clip** reads 96 frames spread evenly across the clip.

**Auto scope and the peer check.** Auto solves the shot and then the reel it belongs to. When the host gives the plug-in the whole reel as one clip (Natron, Nuke; the clip must span at least four times the shot's analysed frames), it also solves 96 frames spread across the clip and up to six of those frames on their own. The shot is then solved together with the clip at equal weight ("Clip + shot balance"), unless it cannot be solved or is the odd one out: it differs from the clip solve by more than max(15, 3 × the clip frames' typical difference), in which case the clip solve is used. The difference is the largest per-band (shadows, mids, highlights) median CIELAB a*b* distance between the two renders of the shot. Neutral picks keep the shot's own solve. In hosts where each shot is its own clip (Resolve), the same check runs against the shots already balanced on the same Reel once it holds 3 or more ("Reel + shot balance"). The status line gives the numbers.

**Shared reel memory.** Hosts such as Resolve give every shot its own instance, which sees only its own clip, so the whole-clip check cannot reach the other shots. Every Balance therefore saves a compact copy of the shot's analysis (a fixed random subset of 4,000 samples, its frame range, noise level and time) under the **Reel** name. In hosts where each shot is its own clip, once the reel holds at least 3 other shots Auto pools their samples into a reel solve, solves up to six of them on their own, applies the same odd-one-out rule (max(15, 3 × their typical difference)) against the reel, and otherwise solves the shot together with the reel at equal weight ("Reel + shot balance"). Below 3 other shots it keeps the shot's own solve. In hosts that give the plug-in the whole reel (Natron, Nuke) the whole-clip check comes first; the saved reel is used only when the clip is no larger than the shot or cannot be solved. **Whole reel/clip** pools all saved shots of the Reel once it holds 3 or more, otherwise it solves the whole clip. Neutral picks are shot-specific: they are not used for reel solves, and a shot with picks keeps its own solve (the status says when it would have been the odd one out). Re-balancing the same shot replaces its entry (same clip frame range and overlapping analysed frames); balancing far-apart frames of one long shot can add a second entry. A reel keeps at most 400 shots; the oldest drop out.

Storage: one file per reel, `~/Library/Application Support/FadedBalancer/reels/` (macOS), `%APPDATA%\FadedBalancer\reels\` (Windows), `$XDG_DATA_HOME` or `~/.local/share/FadedBalancer/reels/` (Linux), written atomically. All instances in one host process also share it in memory. A missing or corrupt file is ignored and rewritten; if the folder cannot be written, the memory works for the session only and the status line says so. Nothing else is written. **Clear reel memory** (`clearReelMemory`, Expert page) forgets the current Reel on this computer; grades already applied are unchanged. The status line reports how many shots the reel holds after each Balance.

**Older projects.** **Tone balance curve** (`toneBalanceOn`, Expert page) is off by default, so projects saved before 1.9 keep rendering with the solved optical density values (base, gain, curvature, crosstalk). Balance switches it on and sets those legacy values to identity; editing any tone value by hand also switches it on. **Pre-Balance for ML** keeps the legacy curve and its ML-safe gain caps.

## Neutral black & white (Expert page)

**Neutral black & white** is a manual tool, off by default. Balance measures the black and white of its result (luma-ranked bands of the active picture) into **Measured black** and **Measured white** but no longer switches the stage on: against graded references it shifted the mid tones along with black and white. When switched on, the stage maps the two measured colours to neutral grey at their own luminance, per channel and linearly, with no clamp. Each endpoint fails closed: a black whose channels sit far apart, or a "white" that is clearly coloured (a lit wall, a close-up with no white in it), is not trusted. An untrusted white stays at 1.0, so only the black is balanced.

Targeted colour matching is keyed on this balanced colour, not on the raw Auto Balance colour, so a skin match only has to move skin. A colour match never moves neutral pixels: its influence fades in only as a pixel's chroma approaches that of the sampled colour.

## Progressive Channel Recovery

- Recovery Target: Off, Auto, Red, Green, or Blue. Auto analyzes the current source frame once and resolves visibly to the detected channel.
- Analyze Current Frame: Re-runs OFX pixel analysis at the current timeline frame and configures recovery from the result.
- Analysis Status: Reports the detected channel, confidence, and accepted neutral-evidence sample count, or explains why correction stayed Off.
- Recovery Reference: Average Other Channels, Red, Green, or Blue. Selecting the target itself safely falls back to its peer average.
- Step 1 Dark Neutral: First neutral RGB sample; applies black-point alignment immediately
- Step 2 Bright Neutral: Second neutral RGB sample; completes the black-anchored stretch
- Recovery Strength: Blends original and recovered target values
- Recovery Max Gain: Caps range expansion to control noise and grain amplification

The analyzer fills the two RGB samples with its robust dark and bright endpoint estimates. They remain normal, animatable OFX parameters that can be inspected, edited, or replaced with manual picks. See [Channel Recovery](CHANNEL_RECOVERY.md) for the full workflow and fail-closed rules.

## Presets and Templates

- Preset: Select one of the built-in film restoration presets
- Preset Tonal Only: Keep a built-in preset's tonal recipe without its optional Blue Darken operation
- Preset Name: Name for a custom preset
- Save Preset: Saves current settings, including recovery controls, as a custom preset

Custom preset locations:

- macOS: `~/Documents/FadedBalancerPro/Templates/`
- Windows: `%USERPROFILE%\Documents\FadedBalancerPro\Templates\`
- Linux: `~/Documents/FadedBalancerPro/Templates/`

## Main Controls

- Fade Correction: Deterministic normalized-luma contrast and chroma correction
- Mixing Shadows: Weights matrix and min/max mixing in shadows
- Mixing Highlights: Weights matrix and min/max mixing in highlights
- Donor Luminance: Scales donor contributions in both mixing methods
- Preserve Luminance: Preserves Rec.709-weighted luma across the per-channel stage only

## Global Controls

- Global Offset
- Global Lift: Legacy additive control retained for grade compatibility
- Global Gamma
- Global Gain

## Per-Channel Controls

Each channel has the same four controls:

- Red Offset, Red Lift, Red Gamma, Red Gain
- Green Offset, Green Lift, Green Gamma, Green Gain
- Blue Offset, Blue Lift, Blue Gamma, Blue Gain

## Channel Mixer

- Red from Green, Red from Blue
- Green from Red, Green from Blue
- Blue from Red, Blue from Green

Mixing Shadows, Mixing Highlights, and Donor Luminance affect this matrix and the Darken/Lighten operations consistently.

## Channel Darken/Lighten

- Red Darken, Red Lighten
- Green Darken, Green Lighten
- Blue Darken, Blue Lighten

These controls use min/max compositing against a selected donor channel.

## Channel Replacement

- Replace Red
- Replace Green
- Replace Blue

Multiple replacements always read from the same pre-replacement RGB snapshot, so their result does not depend on UI order.

## Analysis and Output

- Channel Removal: Mutes selected channels for analysis
- Channel Preview: Red Only, Green Only, Blue Only, or Normal
- Diagnostic Log Preview: Monotonic display compression for inspection; it is not a Cineon or delivery transform

## Implementation references

- Parameter IDs, labels, hints, and CPU/host implementation: `src/FadedBalancerPro_Unified.cpp`
- GPU kernels: `src/FadedBalancerCUDA.cu`, `src/FadedBalancerOpenCL.cl`, and `src/FadedBalancerMetal_Kernel.h`


## Reference matching

Choose a PNG or JPEG in **Reference still**, or clear the file and connect **Reference** in hosts offering a second input. Prepare both pictures in the same working colour space. For an sRGB still with a linear Rec.709 source, select **sRGB still to linear Rec.709**. Embedded ICC profiles, camera log curves and automatic gamut conversion are outside the still reader. A host-managed reference input can supply other formats and colour transforms.

**Match whole frame** compares the median and spread of two chroma axes. It samples each frame independently and excludes fully transparent areas and deep black. The default palette strength is 35%. Use a comparable composition for whole-frame matching. A different shot can have a different mix of colours.

On faded footage, run **Balance** before sampling targeted colours. The Balance page carries **Reference still**, **Match whole frame**, **Pick in viewer**, **Save patch pair**, the patch 1 **Skin / target** choice and the status; the rest of reference matching is on the Expert page. **Pick in viewer** shows the Auto Balance preview on the left and the reference on the right. Click the corresponding colours and choose **Save patch pair**. A click samples the median of up to 49 pixels. Drag instead to draw a box: the box's median colour becomes the swatch, and on the source side the spread of the boxed pixels sets the patch's **Colour range** and **Tone range**, so a box over a face covers its highlights, mid tones and shadows instead of one sampled value. Keep colours that fall inside the box's range are dropped when the pair is saved, so they cannot hold back the selected material. A box on the reference side averages a swatch, a chart patch or an area of skin. The box sizes are also editable as **Source area size** and **Reference area size** (0 samples a point). Source swatches store the sampled input RGB so they can follow later changes to Auto Balance. In hosts without viewer overlays, enter normalized positions (left to right, bottom to top) or edit the patch colour swatches directly. Switch reference files and choose a new slot to add a second pair. Open the picker again if the playhead or balance changes.

Each of the four patches has **Off**, **Match colour** and **Protect colour** actions. A match uses the balanced colour (Auto Balance, then Neutral black & white), expressed as log chroma and luminance, to find similar pixels while allowing for changes in shading. It shifts chroma toward the target and preserves the incoming Rec.709-weighted luma and alpha. **Colour range** controls the chroma falloff in log units (default 0.12). Match influence tapers smoothly to zero at three times that range. **Tone range** is the luminance tolerance in log units (default 0.7); widen it for a material that runs from deep shadow to highlight.

**Target** chooses where a patch's target colour comes from. *From reference* samples the reference still or input. The built-in targets need no reference.

- **Skin tones (recommended).** Viewers judge a restoration by its faces, and a face usually keeps enough colour after Auto balance to be matched reliably. Box a face, choose the closest skin tone and save. *Skin: light* and *Skin: dark* are the X-Rite ColorChecker Classic skin patches. *Skin: fair*, *Skin: medium* and *Skin: deep* are derived from them in log chroma (fair is light at 65% saturation, medium is their midpoint, deep is dark at 115%). The match changes only chroma and keeps the picture's own luminance, so hue and saturation are what a skin target sets.
- **Other materials (may not suit every shot).** *Foliage*, *Grass / yellow-green*, *Blue sky*, *Fire / flame edge* and *Neutral grey* are ColorChecker patches; *Water* and *Sand / earth* have no chart patch and are restrained, plausible directions. They depend on how well Auto balance separated the material from the rest of the picture. On prints faded almost to monochrome, a material can share its colour with everything else, and the patch then moves the whole frame. Saving one of these targets adds a reminder to the status.

Choosing a target fills the Target swatch and the material's usual Colour range; with **Still encoding** set to sRGB-to-linear the swatch is linearized for linear footage. Targets are directions chosen by the restorer, not measurements of the original. When a box is saved, the status reports how strongly the patch also acts on the rest of the frame. A high value means the colour key alone may not isolate the material: check **Show affected colours**, lower **Patch strength**, or use a host mask. Clipped highlights, such as flame cores, carry no colour to steer. Overlapping matches blend independently of slot order. Protection reduces the influence of both patch and frame matches. **Show affected colours** previews the resulting influence. **Reference mix** blends the result with the incoming grade.

**Keep unpicked colours** (on by default) reduces spill into other colours, such as a foliage correction spilling onto faces. Saving a patch pair stores up to eight representative scene colours as **Keep colours**. They compete with the picked patches during rendering. Keep colours inside a picked sample's core are ignored. Re-save a patch on a representative frame if the shot's palette changes.

Projects and custom presets store the sampled colours and whole-frame coefficients. A saved grade can render without its reference file. **Export reference LUT** writes Auto balance followed by the reference adjustments to a new 33³ .cube in normalized working RGB. Matching is keyed on the balanced colour, so Auto balance, Neutral black & white and the match travel together. Apply the LUT to the same input encoding. The export approximates narrow keys and excludes manual grading stages, which are evaluated inside the plug-in.

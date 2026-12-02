# Advanced Workflows

[Home](../README.md) | [Quick Start](QUICK_START_TUTORIAL.md) | [Preset Guide](PRESET_GUIDE.md) | [FAQ](FAQ.md)

---

For the current automatic OFX panel, start with the [quick start](QUICK_START_TUTORIAL.md). Workflows 1–5 below describe earlier manual-panel versions.

## Workflow 1: Fast correction pass

1. Apply the plugin and choose a preset
2. Set Fade Correction between 0.5 and 0.8
3. Toggle Channel Preview to verify the damaged channel
4. Make small per-channel midtone adjustments
5. Save a custom preset if the look is reusable

## Workflow 2: Channel repair with mixing

1. Identify the weakest channel using Channel Preview
2. Use RGB mixer controls (e.g., Blue <- Green) to rebuild the target
3. Use Darken/Lighten mixing for subtle repairs
4. Adjust Donor Luminance to avoid overcorrection

## Workflow 3: Tonal range targeting

1. Set Mixing Shadows or Mixing Highlights to restrict repairs
2. Use per-channel LGGO to rebalance tonal ranges
3. Enable Preserve Luminance to maintain exposure

## Workflow 4: Preset library for batches

1. Start from the closest built-in preset
2. Dial in a final look for a representative clip
3. Save a custom preset with a descriptive name
4. Apply the custom preset across the batch

## Workflow 5: Cross-platform projects

The unified plugin uses the same processing pipeline across macOS, Windows, and Linux. Use the same presets across machines without rebalancing.

---

## Related docs

- [Preset Guide](PRESET_GUIDE.md)
- [Parameter Reference](PARAMETER_REFERENCE.md)
- [Troubleshooting](TROUBLESHOOTING.md)

## Workflow 6: Balancing a faded reel

A print fades as a whole, so each shot's balance is solved together with the reel it belongs to. Balancing shot by shot gives every shot its own correction while the reel keeps them consistent.

**DaVinci Resolve (each timeline shot is its own clip)**
1. Run scene cut detection so each shot is a separate timeline clip.
2. Apply Faded Balancer Pro to the first shot, keep **Balance Mode** on **Auto (Shot + Reel)** and enter a unique **Reel** name, park on the shot's first frame and press **Auto Balance**.
3. Copy the node to the following shots and press **Auto Balance** on each, in timeline order. The first three shots use their own solve; from the fourth on, the status identifies the reel blend or the pooled reel used for an outlying shot.
4. Re-balance the first three shots at the end if you want them to use the reel too.

**Natron and Nuke (the whole reel is one clip)**
- One instance per shot (or per shot range), parked inside the shot, **Balance Mode → Auto (Shot + Reel)**, **Auto Balance**. The status identifies when the shot is solved together with samples from up to 96 frames of the whole clip. An odd-one-out shot takes the clip balance alone.
- For one quick balance of the whole reel, choose **Balance Mode → Whole Reel** instead. On the reference trailer this scored about 1 worse in the shadows than shot by shot, and slightly better in the highlights.

**In every host**
- Neutral picks are shot-specific: a shot with picks keeps its own solve.
- Keep one **Reel** name per film reel, and use a new name (or **Clear reel memory** under Reel Settings) for a different reel.
- See [Validation](VALIDATION.md) for the measured results.


## Workflow 7: Decide, balance, then check (AMIA 2026 workshop)

These notes come from the questions asked at the AMIA 2026 workshop (1 December 2026).

**Decide first.** Before pressing anything, settle what kind of shot this is:
- **Part of a reel with consistent fading.** Keep **Balance Mode → Auto (Shot + Reel)** and a **Reel** name (Workflow 6). This is the right choice most of the time.
- **An isolated or unusual shot** (an insert, an optical, a stock-footage cut-in). Use **Current Shot**, or give it its own **Reel** name so it neither borrows from nor pollutes the reel.
- **A shot with a surviving colour reference** (an aligned DVD, telecine or print frame). Balance first, then **Match a Reference Still**. An aligned reference of the same frame gives the strongest match.

**Current Frame** solves only the frame under the playhead. It helps when one frame is a clean basis (a grey card, a neutral wall), but everything else in that frame steers the solve, so the other colours can move. Prefer Auto, and use Current Frame only when you know the frame is representative.

**Look at the channels before and after.** In Resolve, **Viewer → Show Channel** (or a Splitter/Combiner node) shows what each record still carries. Faded Balancer rebalances the surviving dye records. It cannot recover a record that is gone: a "blue" built from the other two channels is not real blue. Say so when you show the result.

**Intentional tints and grades.** A print that was tinted or graded on purpose (night tints, a stylised sequence) will be balanced towards neutral like any other cast. Either lower **Balance Strength** for that shot, or balance it and let the colourist restore the look from a surviving print in a second pass. Faded Balancer aims for a balanced picture, not the original creative grade.

**Superimposed titles.** White titles printed over a faded picture are kept neutral at the clearest density each dye record reaches (fixed in 1.9.1). If a record is clipped at its stained base, a light residual cast on the titles can remain. Check title cards in your QC pass.

**Reference stills with little surviving colour.** A whole-frame match stretches each hue towards the reference, and stretching also multiplies grain. From 1.9.1 the stretch is limited where little source colour survives. The status reports how many hue sectors were held back. If a held-back hue still matters, the information is not in the scan: rescan, find a better element, or treat that colour as reconstruction rather than recovery.

**QC across a reel.**
1. Toggle **Before / After** on a few shots per reel: first shot, darkest night shot, brightest exterior, a title card.
2. Watch the RGB Parade: blacks and whites should line up, and mid-tones should not lean to one channel across the reel.
3. Scrub across cuts in playback. A shot that jumps in colour against its neighbours is the one to re-balance or move to its own Reel.
4. Check skin, foliage and sky. If one material is off, use **Match One Colour** rather than re-balancing the whole shot.
5. Once happy, **Export LUT** per shot or per reel to render without the effect.

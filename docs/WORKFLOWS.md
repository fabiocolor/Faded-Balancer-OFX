# Workflows

[Home](../README.md) | [Quick Start](QUICK_START_TUTORIAL.md) | [Parameter Reference](PARAMETER_REFERENCE.md) | [FAQ](FAQ.md)

---

## 1. Balancing a faded reel

A print fades as a whole, so solving each shot together with its reel keeps
cuts consistent while still adapting to individual scenes.

### DaVinci Resolve (one clip per shot)

1. Run Scene Cut Detection so each shot is its own timeline clip.
2. Add **Faded Balancer Pro** to the first shot, keep **Balance Mode** on
   **Auto (Shot + Reel)**, enter a **Reel** name (for example `Reel_01`), park
   on a representative frame, and press **Auto Balance**.
3. Copy the node to the remaining shots and press **Auto Balance** on each in
   timeline order. After three shots are stored, Auto Balance blends each new
   shot with the reel and uses the reel balance alone on outlier shots
   (firelight, monochrome inserts).
4. Optional: re-run **Auto Balance** on the first three shots at the end so
   they benefit from the full reel too.

### Natron and Nuke (one clip for the whole reel)

- Add one instance per shot range, park inside the shot, keep **Balance Mode**
  on **Auto (Shot + Reel)**, and press **Auto Balance**. The plugin samples the
  shot alongside the full clip and falls back to the clip balance on outliers.
- For a single fast pass over the whole clip, switch **Balance Mode** to
  **Whole Reel**.

### Reel tips

- Use one **Reel** name per film reel. Switch names (or press **Clear reel
  memory**) when moving to a new reel.
- **Pick Neutral** is always shot-specific and keeps that shot's own balance.

---

## 2. Choosing a mode, handling tints and titles, and QC

### Pick the right approach first

- **Normal reel with consistent fading:** use **Auto (Shot + Reel)** with a
  **Reel** name. This is the right default for most work.
- **Isolated or unusual shot** (optical, stock cut-in, different stock): use
  **Current Shot**, or give it a separate **Reel** name so it doesn't skew the
  rest of the reel.
- **Current Frame:** solves only the frame under the playhead. Useful when one
  frame has a clear grey card or neutral surface, but sensitive to whatever
  else is in that frame. Prefer **Auto** unless you know that single frame is
  representative.
- **Surviving colour reference available:** run **Auto Balance** first, then
  use **Match a Reference Still**. An aligned frame from the same shot gives
  the best match.

### Inspecting channels

Check individual RGB channels before and after balancing (in Resolve:
**Viewer → Show Channel**). Auto Balance rebalances the dye information that
survives in the scan; if a channel is gone into noise, lower **Balance
Strength** or follow with chroma denoising.

### Intentional tints and creative grades

Intentionally tinted scenes (blue night, sepia, red inserts) are treated like
any other colour cast by Auto Balance. Either lower **Balance Strength**, bypass
the plugin on those shots, or balance first and restore the tint in a grading
node afterwards.

### Title cards

- **White titles over live footage** stay neutral automatically (fixed in
  1.9.1).
- **Full-frame coloured title cards** (for example white text on a solid red
  card) look like a colour cast to Auto Balance. Bypass the plugin on those
  cards or borrow the balance from an adjacent live-action shot via Reel
  memory.

### Reference stills on heavily faded scans

When a colour barely survives in the scan, whole-frame matching holds back its
chroma boost so it doesn't stretch grain, and reports how many hue sectors were
held back in **Reference Status**.

### Quick reel QC checklist

1. Toggle **Before / After** on a few anchor shots: first shot, darkest night
   shot, brightest exterior, and any title cards.
2. Check the RGB parade: blacks and whites should align cleanly across shots.
3. Play across cuts. If one shot jumps relative to its neighbours, re-balance
   it on a better frame or give it its own **Reel** name.
4. Check skin tones, foliage, and skies. Fix a single material with **Match One
   Colour** rather than re-running the whole shot.
5. Turn off **Before / After** and **Show Affected Colours**, or **Export LUT**
   if you want to bake the balance into a `.cube`.

---

## 3. Legacy manual workflows (pre-1.9 / DCTL edition)

The manual grading controls (presets, Fade Correction, per-channel LGGO,
channel mixing and replacement) are hidden in Faded Balancer Pro 1.9 so the
interface stays focused on automatic balancing, while older projects continue
to render identically. For manual preset-driven grading, use the DCTL edition
or see the [Preset Guide](PRESET_GUIDE.md).

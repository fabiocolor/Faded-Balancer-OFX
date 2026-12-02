# Faded Balancer Pro - Presets Guide

<p align="center">
  <a href="../README.md">Home</a> •
  <a href="QUICK_START_TUTORIAL.md">Quick Start</a> •
  <a href="BACKGROUND_FILM_FADING.md">Background & Science</a> •
  <a href="PARAMETER_REFERENCE.md">Parameter Reference</a>
</p>

---

> **Note:** Faded Balancer Pro 1.9 uses automatic optical-density balancing
> (**Auto Balance**). Built-in manual presets are kept internally for older
> projects and the standard DCTL edition. For the 1.9 workflow, see the
> [Quick Start Tutorial](QUICK_START_TUTORIAL.md).

## About Presets

The built-in presets are non-destructive starting points for manual film
fading correction:

- No keyframes are created on your timeline
- All parameter values stay visible and editable in manual/DCTL mode
- You can switch between presets without losing manual tweaks
- Custom presets can be saved as JSON files

This workflow allows you to:
1.  Quickly test a corrective strategy
2.  Refine the result using the main UI controls
3.  Toggle between the preset and your manual grade without losing any work
4.  Save your refined settings as a custom preset

---

## Corrective Presets Guide

These presets are designed to address common film fading scenarios, particularly the characteristic magenta cast caused by cyan dye failure in Eastman Color film stock from the 1950s-1980s.

### Quick Reference Table

| Your Footage Looks Like | Try This Preset |
|------------------------|-----------------|
| Slight fading, mostly good | **Mild Corrective** |
| Moderate red/magenta cast | **Balanced Aggregate** |
| Strong red midtones, highlights OK | **Red Compress Mid** |
| Severe red fading, washed highlights | **Red Compress Hi Lift** |
| Magenta cast needing blue boost | **Red Comp Blue Tweak** |
| Extreme orange/magenta | **Heavy Red Crush** |
| Nearly perfect, slight red | **Neutral Red Mid Tweak** |
| Clipped/dominant red channel | **Strong Red Compress** |
| Blue/cyan shadows, overall dark | **Neg Offset Blue Cut** |
| Yellow/green cast, washed highlights | **Highlight Lift Blue Shadow** |

---

## Detailed Preset Breakdowns

### Mild Corrective

**Goal:** A gentle starting point for slightly faded prints.

**Action:** Applies a small amount of fade correction and subtly boosts the blue channel.

**When to use:**
- Film is generally well-preserved
- Minor color shifts need addressing
- You want the most conservative correction possible

**Technical profile:**
- Low Fade Correction intensity
- Subtle blue channel boost
- Minimal red compression

| Before | After |
| :---: | :---: |
| ![Mild Corrective Before](../assets/examples/before/MildCorrective_before.png) | ![Mild Corrective After](../assets/examples/after/MildCorrective_after.png) |

---

### Balanced Aggregate

**Goal:** A generalized correction for moderately faded footage with a strong magenta cast.

**Action:** Averages multiple corrective strategies for a robust, balanced result.

**When to use:**
- **Most common scenario** - moderate magenta/red fading
- When you're unsure which preset to start with
- Footage shows typical cyan dye failure patterns

**Why it works:**
This is the most versatile preset, combining red channel compression with blue channel balancing and global adjustments. It's designed to handle the "average" faded film scenario.

**Workflow tip:**
Start here for most faded film. If it's too strong, try Mild Corrective. If it's too weak, try Red Compress Mid or Strong Red Compress.

| Before | After |
| :---: | :---: |
| ![Balanced Aggregate Before](../assets/examples/before/BalancedAggregate_before.png) | ![Balanced Aggregate After](../assets/examples/after/BalancedAggregate_after.png) |

---

### Strong Red Compress

**Goal:** Tame a dominant or clipped red channel.

**Action:** Aggressively compresses the red channel's highlights and midtones.

**When to use:**
- Red channel significantly stronger than green/blue
- Clipping or near-clipping in red highlights
- Balanced Aggregate isn't strong enough

**Technical profile:**
- Heavy red midtone compression
- Red highlight reduction
- Global offset to compensate for darkening

| Before | After |
| :---: | :---: |
| ![Strong Red Compress Before](../assets/examples/before/StrongRedCompress_before.png) | ![Strong Red Compress After](../assets/examples/after/StrongRedCompress_after.png) |

---

### Red Compress Mid

**Goal:** Address red channel dominance, focusing only on the midtones.

**Action:** Compresses red midtones, which is useful when highlights are less of a problem.

**When to use:**
- Red cast primarily in midtones
- Highlights are relatively OK
- You need targeted midtone correction without affecting highlights

**Technical profile:**
- Red Midtones parameter reduced (typically 0.437)
- Red Highlights expanded to recover detail (1.426)
- Blue Darken With Green to suppress excess blue

**Workflow note:**
This is one of the most commonly used presets for moderate fading where the problem is concentrated in the midtone range.

| Before | After |
| :---: | :---: |
| ![Red Compress Mid Before](../assets/examples/before/RedCompressMid_before.png) | ![Red Compress Mid After](../assets/examples/after/RedCompressMid_after.png) |

---

### Red Compress Hi Lift

**Goal:** Correct clipped red highlights while simultaneously lifting shadow detail.

**Action:** Compresses red highlights and applies a lift to the red shadows.

**When to use:**
- Red highlights are clipped or very washed out
- Shadows need recovery
- Severe red channel degradation

**Technical profile:**
- Red Midtones heavily compressed (0.212)
- Global Highlight lift
- Red shadow lift to recover detail

| Before | After |
| :---: | :---: |
| ![Red Compress Hi Lift Before](../assets/examples/before/RedCompressHiLift_before.png) | ![Red Compress Hi Lift After](../assets/examples/after/RedCompressHiLift_after.png) |

---

### Heavy Red Crush

**Goal:** An aggressive solution for extreme red channel dominance.

**Action:** Severely darkens the red channel across its entire range. Use with caution.

**When to use:**
- **Last resort** for extreme fading
- Film appears almost entirely orange/magenta
- Other presets don't provide enough correction

**Warning:**
This preset makes dramatic changes. It's designed for footage where the red channel is so degraded that aggressive intervention is necessary. Start with a lower Fade Correction value (0.3-0.5) and increase gradually.

**Technical profile:**
- Red Midtones expanded (1.471) - counterintuitive but works with other parameters
- Red Highlights maximized (3.0)
- Extreme red offset and shadow adjustments
- Blue Darken With Green

| Before | After |
| :---: | :---: |
| ![Heavy Red Crush Before](../assets/examples/before/heavyredcrush_before.png) | ![Heavy Red Crush After](../assets/examples/after/heavyredcrush_after.png) |

---

### Highlight Lift Blue Shadow

**Goal:** Correct a yellow or green cast by reintroducing blue into the image.

**Action:** Lifts the global highlights while pushing blue into the shadows.

**When to use:**
- Footage has yellow/green cast instead of magenta
- Highlights are washed out
- Blue channel needs boosting

**Technical profile:**
- Global Highlights lifted (1.2)
- Blue Shadows adjusted (-0.08)
- Blue Highlights boosted (1.06)

**Note:**
This preset addresses a less common fading pattern where yellow/magenta dyes have faded differently, creating a yellow/green cast.

| Before | After |
| :---: | :---: |
| ![Highlight Lift Blue Shadow Before](../assets/examples/before/HighlightLiftBlueShadow_before.png) | ![Highlight Lift Blue Shadow After](../assets/examples/after/HighlightLiftBlueShadow_after.png) |

---

### Red Comp Blue Tweak

**Goal:** A nuanced correction for common magenta casts.

**Action:** Compresses the red channel while subtly boosting blue midtones for a natural rebalance.

**When to use:**
- Magenta cast with slight blue deficiency
- You need a more subtle approach than Strong Red Compress
- Film needs both red reduction and blue boost

**Technical profile:**
- Red compression
- Blue Shadows reduction (-0.05)
- Blue Darken With Green

| Before | After |
| :---: | :---: |
| ![Red Comp Blue Tweak Before](../assets/examples/before/RedCompBlueTweak_before.png) | ![Red Comp Blue Tweak After](../assets/examples/after/RedCompBlueTweak_after.png) |

---

### Neg Offset Blue Cut

**Goal:** Counteract a blue or cyan cast in the shadows, often seen in negative scans.

**Action:** Lifts the overall image (negative offset) and cuts the blue channel's shadows.

**When to use:**
- Negative scans with blue/cyan shadow cast
- Overall image is too dark
- Blue channel dominates shadows

**Technical profile:**
- Global Offset negative (-0.167)
- Blue Shadows heavily reduced (-0.26)
- Red Highlights boosted (1.629)
- Blue Highlights lifted (1.179)

**Note:**
Despite the name "Neg Offset," this can also be useful for certain positive prints with blue shadow issues.

| Before | After |
| :---: | :---: |
| ![Neg Offset Blue Cut Before](../assets/examples/before/NegOffsetBlueCut_before.png) | ![Neg Offset Blue Cut After](../assets/examples/after/NegOffsetBlueCut_after.png) |

---

### Neutral Red Mid Tweak

**Goal:** A very subtle correction for minor red imbalances in otherwise good footage.

**Action:** Slightly nudges the red midtones down to achieve a more perfect neutral.

**When to use:**
- Film is mostly well-preserved
- Very slight red/warm bias needs correction
- You want the absolute minimum intervention

**Technical profile:**
- Minimal red midtone adjustment
- No other significant parameter changes

**Workflow tip:**
This is useful for final polish on footage that's already in good shape, or as a starting point before making more targeted adjustments.

| Before | After |
| :---: | :---: |
| ![Neutral Red Mid Tweak Before](../assets/examples/before/NeutralRedMid%20Tweak_before.png) | ![Neutral Red Mid Tweak After](../assets/examples/after/NeutralRedMid%20Tweak_after.png) |

---

## Preset Workflow Recommendations

### 1. Start with Diagnosis

Before applying any preset:
- Use [Channel Preview](PARAMETER_REFERENCE.md#channel-preview) to isolate Red, Green, Blue channels
- Identify which channel(s) are most degraded
- Assess whether the cast is red/magenta, blue/cyan, or yellow/green

### 2. Select Appropriate Preset

Based on your diagnosis:
- **Moderate magenta cast:** Start with **Balanced Aggregate**
- **Heavy magenta:** Try **Strong Red Compress** or **Red Compress Mid**
- **Extreme fading:** Use **Heavy Red Crush** (cautiously)
- **Slight fading:** Start with **Mild Corrective**
- **Blue shadows:** Try **Neg Offset Blue Cut** or **Red Comp Blue Tweak**

### 3. Refine with Manual Adjustments

After applying a preset:
- Adjust **Fade Correction** slider (0.0-1.0) to control overall intensity
- Fine-tune individual parameters visible in the UI
- The preset dropdown automatically switches to "Custom" when you make changes

### 4. Save Your Custom Preset

Once you've refined the correction:
1. Enter a descriptive name in **Preset Name** field
2. Click **Save Preset** button
3. Your preset will be available in the dropdown after reloading the plugin

### 5. Build a Preset Library

Over time, create custom presets for:
- Specific film stocks you work with frequently
- Common fading patterns in your archive
- Client-specific color preferences
- Different scanning equipment characteristics

---

## Technical Parameter Values

For detailed technical parameter breakdowns showing exact values for each preset, see:
- [Parameter Reference - Preset Definitions](PARAMETER_REFERENCE.md)
- Source code: `src/FadedBalancerPro_Unified.cpp` (preset definitions)

---

<p align="center">
  <a href="../README.md">Back to Home</a> •
  <a href="QUICK_START_TUTORIAL.md">Quick Start Tutorial</a> •
  <a href="PARAMETER_REFERENCE.md">Parameter Reference</a>
</p>

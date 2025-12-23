# Faded Balancer Pro - Background & Science

<p align="center">
  <a href="../README.md">Home</a> •
  <a href="QUICK_START_TUTORIAL.md">Quick Start</a> •
  <a href="PRESET_GUIDE.md">Presets Guide</a> •
  <a href="PARAMETER_REFERENCE.md">Parameter Reference</a>
</p>

---

## The Science of Film Fading

This document provides a brief, practical overview of why color film fades and the strategies Faded Balancer Pro employs to correct it.

### How Color Film Works

Most color motion picture film is **chromogenic**, meaning it creates color through a chemical process. A prominent example of this is the **Eastman Color** process, developed by Kodak in 1950. This process uses a multilayer film (an Integral Tripack) where three key layers, each sensitive to a primary color of light, are exposed in a standard camera.

During development, a process called **dye-coupling** occurs. A special developing agent combines with color-forming couplers in each layer to create dyes of the complementary color. The concentration of the dye is proportional to the amount of silver in the image, and the silver is removed later in the process.

The following diagram illustrates the structure of Eastman Color Print Film Type 5381, showing the different emulsion layers.

![Structure of Eastman Color Print Film](../assets/diagrams/Craig_Eastman-Color_1953-plate-2b.png)
*Source: Craig Eastman (1953), Plate 2b. More historical diagrams can be found in the Eastman Color gallery on [filmcolors.org](https://filmcolors.org/galleries/eastmancolor-illustrations/).*

| Light Sensitivity | Forms Dye |
| :---: | :---: |
| 🔵 Blue | 🟡 Yellow |
| 🟢 Green | 🟣 Magenta |
| 🔴 Red | 🩵 Cyan |

These three dyes (Cyan, Magenta, Yellow) are organic and inherently unstable. Over time, they chemically break down, causing the image to fade and shift in color.

### The "Magenta Cast" Problem

While all dyes are unstable, the dyes in Eastman Color film stock, particularly from the 1950s to the early 1980s, were known for their chemical instability. The **cyan and yellow dyes are notoriously less stable** than the magenta dye. As they deteriorate at a faster rate, the image loses its blue and green information, leaving the more stable magenta dye to dominate the color balance.

This phenomenon is especially common in certain film stocks, such as the **Eastman Color Print Film** widely used for theatrical distribution prints during that era. The result is a characteristic **strong red or magenta cast**, often referred to as the "pink fade." It wasn't until the early 1980s that more stable "Low Fade" stocks were introduced.

**This is the single most common type of color degradation in archival film**, and it is the primary problem Faded Balancer Pro is designed to solve.

**Example of Faded Film with a Magenta Cast:**

| Before (Faded) | After (Corrected) |
| :---: | :---: |
| ![Captain Scene Before](../assets/examples/before/captain_before.png) | ![Captain Scene After](../assets/examples/after/captain_after.png) |

*Typical faded film showing magenta/red cast caused by cyan dye failure*

### Why True Restoration Is Impossible

Because the original dye information is permanently lost from the film, a true pixel-perfect restoration of the original colors is impossible. The chemical data simply no longer exists in the physical film.

Instead, the goal is to **re-balance the remaining color channels** to achieve a neutral, believable image. This process is a form of digital approximation, using the remaining data to make an informed "guess" at the intended look.

### Corrective Strategies in Faded Balancer Pro

Faded Balancer Pro employs multiple complementary strategies to address faded film:

#### 1. Reduce the Dominant Channel

The most direct approach is to reduce the strength of the red channel to bring it back in line with the green and blue channels.

**Tools:** The per-channel Red controls (Offset, Shadows, Midtones, Highlights) and several presets ([Strong Red Compress](PRESET_GUIDE.md#strong-red-compress), [Red Compress Mid](PRESET_GUIDE.md#red-compress-mid)) are designed for this purpose.

**Example:** Lowering Red Midtones from 1.0 to 0.3-0.6 compresses excessive red in the midtone range.

#### 2. Channel Mixing & Replacement

In severe cases, the red channel may be too noisy, clipped, or degraded to be useful on its own. In these situations, we can "borrow" information from a healthier channel.

**Mixing:** Operations like "Blue Darken With Green" (`Blue = min(Blue, Green)`) can effectively suppress the blue channel where it appears unnaturally strong, helping remove color casts.

**Replacement:** A more drastic step, "Replace Red With Green", replaces the red channel's data entirely with the green channel's. This is highly effective at removing the cast but will alter the scene's original color palette.

**See:** [Parameter Reference - Channel Mixing](PARAMETER_REFERENCE.md#channel-mixing---darkenlighten) for detailed explanations.

#### 3. The Fade Correction Algorithm

The **Fade Correction** slider (0.0-1.0) is an adaptive tool that analyzes the image to intelligently boost contrast and saturation.

**Purpose:** It is designed to counteract the washed-out, low-contrast look that is typical of faded film. It serves as an excellent first step before making fine-tuned manual adjustments to individual color channels.

**Workflow:** Start with Fade Correction at 0.5-0.7, then fine-tune per-channel LGGO controls as needed.

#### 4. Adaptive LGGO Controls

LGGO (Lift, Gamma, Gain, Offset) processing provides both global and per-channel control:

- **Global LGGO**: Affects all three RGB channels equally for overall tonal adjustments
- **Per-Channel LGGO**: Independent control for Red, Green, and Blue channels for surgical corrections

This dual approach allows you to make broad corrections while preserving the ability to target specific problem areas in individual color channels.

---

## Scientific References

The techniques in Faded Balancer Pro are informed by research in digital film restoration:

- **Trumpy, G., Flueckiger, B., & Goeth, O. (2023).** "Digital film unfading: A computational pipeline for the restoration of color in faded analog film." *SMPTE Motion Imaging Journal*.

For more information on film color processes and degradation:
- [Film Colors](https://filmcolors.org/) - Database of film color processes and historical context
- [Eastman Color Illustrations Gallery](https://filmcolors.org/galleries/eastmancolor-illustrations/)

---

## Practical Workflow

Understanding the science helps inform your restoration workflow:

1. **Diagnose** using [Channel Preview](PARAMETER_REFERENCE.md#channel-preview) to identify which channel(s) are most degraded
2. **Start** with an appropriate [preset](PRESET_GUIDE.md) matching your fading pattern
3. **Adjust** Fade Correction to control overall correction intensity
4. **Fine-tune** per-channel LGGO controls for surgical corrections
5. **Apply** channel mixing if needed to borrow information from healthier channels

**See:** [Quick Start Tutorial](QUICK_START_TUTORIAL.md) for a hands-on walkthrough.

---

<p align="center">
  <a href="../README.md">Back to Home</a> •
  <a href="QUICK_START_TUTORIAL.md">Quick Start Tutorial</a> •
  <a href="PRESET_GUIDE.md">Preset Guide</a>
</p>

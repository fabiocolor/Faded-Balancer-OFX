# Film Fading Background

[Home](../README.md) | [Quick Start](QUICK_START_TUTORIAL.md) | [Workflows](WORKFLOWS.md) | [Parameter Reference](PARAMETER_REFERENCE.md)

---

## Why colour film fades

Most 20th-century colour motion picture film is **chromogenic** (such as Kodak
Eastman Color, introduced in 1950). Three emulsion layers sensitive to blue,
green, and red light form complementary organic dyes—yellow, magenta, and
cyan—during development.

![Structure of Eastman Color Print Film](../assets/diagrams/Craig_Eastman-Color_1953-plate-2b.png)
*Source: Craig Eastman (1953), Plate 2b. More historical diagrams at [filmcolors.org](https://filmcolors.org/galleries/eastmancolor-illustrations/).*

| Light Sensitivity | Forms Dye |
| :---: | :---: |
| Blue | Yellow |
| Green | Magenta |
| Red | Cyan |

All three organic dyes decay over time, especially in warm or humid storage. In
1950s–early 1980s Eastman Color prints, **cyan dye fades fastest** (often
followed by yellow), while magenta survives much longer. Because cyan dye
controls red light, losing cyan leaves too much red in the scan—the classic
pink or crimson cast.

| Before (Faded) | After (Balanced) |
| :---: | :---: |
| ![Captain Scene Before](../assets/examples/before/captain_before.png) | ![Captain Scene After](../assets/examples/after/captain_after.png) |

## What digital unfading can and cannot do

Lost dye cannot be physically put back on the film, so digital unfading works
by measuring how much contrast and base density remain in each colour record
and rebalancing them in optical density (`-log10`).

- **Optical-density Auto Balance** measures the surviving dye records across
  the active picture (ignoring letterbox bars and clipped overscan borders) and
  aligns blacks, midtones, and highlights back to neutral—without crushing
  dark scenes or shifting healthy prints.
- **Shared Reel Memory** pools measurements across cuts from the same print so
  a single unusual shot (like firelight or a monochrome insert) doesn't drift
  away from the rest of the reel.
- **Match One Colour** and **Match a Reference Still** refine specific
  materials (skin, foliage, sky) or align hue and chroma to a surviving colour
  copy while capping gain on weak channels so grain isn't stretched.

When a dye layer has vanished completely into scanner noise, lowering **Balance
Strength** or following with chroma denoising keeps the image clean.

## Further reading

- Trumpy, G., Flueckiger, B., & Goeth, O. (2023). "Digital film unfading: A
  computational pipeline for the restoration of color in faded analog film."
  *SMPTE Motion Imaging Journal*.
- [Film Colors](https://filmcolors.org/) — historical database of film colour
  processes.

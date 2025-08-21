# Faded Balancer PRO

![Version](https://img.shields.io/badge/version-v1.5.0--beta.1-blue)

[![Donate](https://img.shields.io/badge/donate-PayPal-blue.svg)](https://paypal.me/fabiocolor)

<p align="center">
  <a href="docs/user/BACKGROUND_FILM_FADING.md">Background & Science</a> •
  <a href="docs/user/presets_companion.md">Presets Companion</a> •
  <a href="docs/user/FAQ.md">FAQ</a>
</p>

A standalone OFX plugin for balancing RGB channels and correcting faded film scans, compatible with DaVinci Resolve and other OFX hosts. It provides accessible and flexible tools for channel adjustment, mixing, and restoration preparation.

This project is transitioning from a DCTL-based tool to a compiled C++ OFX plugin for wider compatibility and performance. The core image processing logic is being ported from the existing `.dctl` files, which now serve as a reference. The final product will be a compiled `.ofx.bundle` that can be installed in any OFX-compatible host.

---

### Version

**Current: v1.5.0-beta.1** (previous public base was v1.4.0; earlier versions in `previous_versions/`)

#### What's New in v1.5.0-beta.1 (Experimental)
- **Channel Mixer:** Added a full 3x3 RGB channel mixer for advanced color corrections and creative effects, such as highlight recovery. This feature is currently available in the `FadedBalancerPro_Experimental.dctl` file.

#### What's New in v1.4.0
- Added non-destructive preset system (10 starter corrective presets; toggling back to None restores baseline UI state).
- Internal pipeline clarified (see Pipeline section) – ordering unchanged from spec; presets occur before global stage.
- Minor doc clarifications; no processing math changes versus v1.3.0.

#### What's New in v1.3.0
- Added `Preserve Luminance` (⚖) – normalizes luma after per-channel stage only (global adjustments still shift exposure).
- Renamed channel "Copy" operations to clearer **Replace** (e.g. "Replace Red → With Green").
- Locked processing order: Global → Fade Correction → Per-Channel → Mixing → Replace → Removal → Output.
- Consolidated UI/label/icon overhaul (option text simplification, Darken/Lighten composite combos, consistent icon set, duplicate definitions removed).

#### What's New in v1.2.0
- Removed final hard clamp to preserve full floating-point range during grading.
- Added `Output to Cineon Log` checkbox to inspect and balance channels safely without clipping.
- Added per-channel Offset controls (Red/Green/Blue) for finer pre-lift channel alignment.

---

### Features

 -   **Film Fade Correction:** A dedicated tool to correct faded footage by adaptively enhancing contrast and saturation (see `docs/user/BACKGROUND_FILM_FADING.md` for background and correction strategies).
-   **Global & Per-Channel Balance:** Adjust Lift, Gamma, and Gain for all channels together or individually.
-   **Preserve Luminance (⚖):** Optional re-normalization of luma after per-channel adjustments.
-   **Channel Mixing:** Min/Max composites (e.g., `Red = min(Red, Green)` or `Blue = max(Blue, Green)`), deterministic and invertible.
-   **Channel Mixer:** A full 3x3 RGB channel mixer for advanced corrections and creative effects. This can be used for tasks like highlight recovery in clipped channels.
-   **Channel Replace & Removal:** Replace a channel's data with another or remove a channel entirely (previously labeled Copy).
-   **Optional Cineon Output:** Linear → Cineon-like log inspection mode (not a color managed export transform).
 -   **Presets (v1.4.0):** Non-destructive internal presets that modify only temporary variables; UI slider values remain untouched. See `docs/user/presets_companion.md` for preset descriptions and guidance.

### Pipeline (Canonical Order)
1. Preset application (internal temporary variables only)
2. Global Adjust (Offset / Shadows / Midtones / Highlights)
3. Fade Correction (contrast + saturation nudge)
4. Per-Channel Adjust (R/G/B)
5. Optional Preserve Luminance (post per-channel only)
6. Channel Mixer
7. Mixing (Darken / Lighten via min/max)
8. Replace (explicit channel copy)
9. Removal (zero out channels)
10. Optional Output to Cineon Log

Identity: defaults with preset=None produce output ≈ input (floating point tolerance). Do not reorder without spec update.

---

### Before & After

Here are a few examples showcasing the plugin's effectiveness in correcting faded film scans.

**Example 1: Captain Scene**

| Before | After |
| :---: | :---: |
| ![Captain Scene Before](docs/resources/assets/before/captain_before.png) | ![Captain Scene After](docs/resources/assets/after/captain_after.png) |

**Example 2: Beach Scene**

| Before | After |
| :---: | :---: |
| ![Beach Scene Before](docs/resources/assets/before/beach_before.png) | ![Beach Scene After](docs/resources/assets/after/beach_after.png) |

**Example 3: Table Scene**

| Before | After |
| :---: | :---: |
| ![Table Scene Before](docs/resources/assets/before/table_before.png) | ![Table Scene After](docs/resources/assets/after/table_after.png) |

**Example 4: Boy Scene**

| Before | After |
| :---: | :---: |
| ![Boy Scene Before](docs/resources/assets/before/boy_before.png) | ![Boy Scene After](docs/resources/assets/after/boy_after.png) |

**Example 5: Night Scene**

| Before | After |
| :---: | :---: |
| ![Night Scene Before](docs/resources/assets/before/night_before.png) | ![Night Scene After](docs/resources/assets/after/night_after.png) |

---

### Intended Use

Faded Balancer PRO is designed for archivists, restoration specialists, and anyone working with digitally scanned film that exhibits dye fading or other channel imbalances. While it cannot restore lost color information, it provides the essential tools to neutralize color casts and prepare footage for further restoration work.

---

### OFX Plugin Installation

Once built, install the `.ofx.bundle` to your system's OFX plugins directory and restart your host (DaVinci Resolve, Natron, etc.).

- macOS: `/Library/OFX/Plugins/`
- Windows: `C:\\Program Files\\Common Files\\OFX\\Plugins\\`
- Linux: `/usr/OFX/Plugins/`

For building and packaging details, see `docs/development/BUILDING_OFX.md`.

---

### Usage

-   **Fade Correction:** Start with the "Fade Correction" slider to globally improve contrast and saturation.
-   **Channel Balance:** Use the "Global" sliders for overall adjustments, then fine-tune with the individual Red, Green, and Blue controls.
-   **Channel Mixing/Replace:** Use these tools to manage severe color casts. For example, on a film where the cyan dye has faded (leaving a red cast), you can mix or replace the green or blue channels into the red channel to neutralize the image.
-   **Presets (v1.4.0+):** Pick the closest corrective starting point, then refine. Switching back to None returns to baseline instantly (non-destructive).

### Workflow Recommendations

To achieve the best results and preserve maximum image fidelity, consider the following workflow:

*   **Prevent Clipping:** Enable the `Output to Cineon Log` checkbox to verify there is no highlight or shadow clipping in your image.
*   **Avoid Clipping in Red Channel:** When dealing with significant red channel imbalances (common in faded film), it is often better to use the `Red Midtones` control for the primary correction. Using `Red Shadows` (lift) can sometimes crush shadow detail, whereas adjusting the midtones offers a gentler re-balance.
*   **Use Presets Conservatively:** Apply a preset, evaluate scopes, then refine with per-channel midtones before heavy shadow or highlight changes.

For common questions and troubleshooting, see the FAQ: `docs/user/FAQ.md`.

### Video Demonstration

For a visual guide on how to use the plugin, check out the video tutorial below:

[![Faded Balancer PRO Video Tutorial](https://img.youtube.com/vi/ATPkq5BHs-A/maxresdefault.jpg)](https://youtu.be/ATPkq5BHs-A)



---

### Credits

Developed by Fabio Bedoya.

---

### Contact

-   **Email:** [info@fabiocolor.com](mailto:info@fabiocolor.com)
-   **Instagram:** [@fabiocolor](https://www.instagram.com/fabiocolor)
-   **LinkedIn:** [Fabio Bedoya](https://www.linkedin.com/in/fabiobedoya/)
-   **YouTube:** [@fabiocolor](https://www.youtube.com/@fabiocolor)

---

### Acknowledgements

The "Film Fade Correction" feature was partially inspired by insights from the following paper, which provided a valuable foundation for the approach used:

-   Trumpy, G., Flueckiger, B., & Goeth, A. (2023). *Digital Unfading of Chromogenic Film Informed by Its Spectral Densities*. [Link to paper](https://ntnuopen.ntnu.no/ntnu-xmlui/handle/11250/3101572)

---

### Support the Project

If you find this plugin useful and would like to support its ongoing development, please consider making a donation. Your support is greatly appreciated!

[Donate via PayPal](https://paypal.me/fabiocolor)

---

### Development

- Build instructions: `docs/development/BUILDING_OFX.md`
- Plugin parameter spec: `docs/development/PLUGIN_SPEC.md`
- Agent guide for contributors: `.github/AGENTS.md`
- Host notes: `docs/development/hosts/resolve/README.md`

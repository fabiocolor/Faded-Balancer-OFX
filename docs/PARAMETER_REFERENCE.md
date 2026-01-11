# Parameter Reference

[Home](../README.md) | [Quick Start](QUICK_START_TUTORIAL.md) | [Preset Guide](PRESET_GUIDE.md) | [FAQ](FAQ.md)

---

This reference summarizes the Faded Balancer Pro controls. Exact ranges and defaults are shown in your host UI.

**Phoenix/Vegas Pro UI:** The plugin automatically adapts for Phoenix/Vegas Pro with a streamlined single-page layout featuring section labels (Main Controls, RGB Channels, Channel Operations) for easier navigation. Advanced parameters (global controls, RGB offsets, Cineon output) are hidden in Phoenix but remain accessible in other hosts.

## Presets and Templates

- Preset: Select one of the built-in film restoration presets
- Preset Name: Name for a custom preset
- Save Preset: Saves current settings as a custom preset

Custom preset locations:
- macOS: `~/Documents/FadedBalancerPro/Templates/`
- Windows: `%USERPROFILE%\Documents\FadedBalancerPro\Templates\`
- Linux: `~/Documents/FadedBalancerPro/Templates/`

## Main Controls

- Fade Correction: Overall correction strength
- Mixing Shadows Strength: Limits mixing to shadow tonal range
- Mixing Highlights Strength: Limits mixing to highlight tonal range
- Donor Luminance Adjust: Brightens or darkens the donor channel before mixing
- Preserve Luminance: Maintains overall brightness after per-channel adjustments

## Global LGGO (Lift, Gamma, Gain, Offset)

- Global Offset (Lift)
- Global Shadows
- Global Midtones (Gamma)
- Global Highlights (Gain)

## Per-Channel LGGO

Each channel has the same four controls:

- Red Offset, Red Shadows, Red Midtones, Red Highlights
- Green Offset, Green Shadows, Green Midtones, Green Highlights
- Blue Offset, Blue Shadows, Blue Midtones, Blue Highlights

## Channel Mixer (RGB Matrix)

- Red <- Green
- Red <- Blue
- Green <- Red
- Green <- Blue
- Blue <- Red
- Blue <- Green

These parameters mix data from one channel into another.

## Channel Darken/Lighten Operations

- Red Darken With, Red Lighten With
- Green Darken With, Green Lighten With
- Blue Darken With, Blue Lighten With

These controls use min/max compositing to repair channels.

## Channel Replacement

- Copy Red From
- Copy Green From
- Copy Blue From

These controls replace a channel entirely with another.

## Analysis Tools

- Channel Removal: Removes selected channels for analysis
- Channel Isolation: Shows a single channel for diagnostics
- Channel Preview: Red Only, Green Only, Blue Only, or Normal

## Output

- Output to Cineon Log: Diagnostic log output for highlight/shadow inspection
- Gain: Final output gain

---

## Implementation references

- Parameter IDs and hints: `src/FadedBalancerParams.h`
- Preset definitions: `src/FadedBalancerPro_Unified.cpp`

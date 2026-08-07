# Parameter Reference

[Home](../README.md) | [Quick Start](QUICK_START_TUTORIAL.md) | [Channel Recovery](CHANNEL_RECOVERY.md) | [Preset Guide](PRESET_GUIDE.md) | [FAQ](FAQ.md)

This reference summarizes the Faded Balancer Pro controls. Exact ranges and defaults are shown in your host UI.

Resolve, Nuke, Phoenix, DIAMANT, and Vegas receive the same Pro control set. Hosts identified as restoration/compositing compatibility targets use plain labels and lightweight section separators, but no processing controls are hidden.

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

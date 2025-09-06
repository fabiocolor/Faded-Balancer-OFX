# FadedBalancer OFX Plugin — Parameter Spec

This document defines the public parameter interface and processing order for the OpenFX plugin. Implementations must follow this spec exactly for host and preset compatibility.

## Processing Order (canonical)
1. Preset application (internal temps only)
2. Global Adjust (Offset / Shadows / Midtones / Highlights)
3. Fade Correction (contrast + saturation nudge)
4. Per-Channel Adjust (R/G/B)
5. Preserve Luminance (optional; after per-channel only)
6. Channel Mixer (3x3)
7. Mixing (Darken / Lighten via min/max)
8. Replace (explicit channel copy)
9. Removal (zero channels)
10. Output to Cineon (optional)

Defaults must produce identity (input ~= output) within floating point tolerance.

## Parameters

General
- `Enable` (bool, default: true)

Fade Correction
- `FadeCorrection` (double, default: 0.0, range: [-1.0, 1.0]) — gentle contrast/sat correction for faded footage

Global Adjust
- `Global.Offset` (double3, default: 0,0,0, range: [-1.0, 1.0])
- `Global.Shadows` (double3, default: 0,0,0, range: [-1.0, 1.0])
- `Global.Midtones` (double3, default: 0,0,0, range: [-1.0, 1.0])
- `Global.Highlights` (double3, default: 0,0,0, range: [-1.0, 1.0])

Per-Channel Adjust
- `Red.Offset` / `Green.Offset` / `Blue.Offset` (double, default: 0.0, range: [-1.0, 1.0])
- `Red.Shadows` / `Green.Shadows` / `Blue.Shadows` (double, default: 0.0, range: [-1.0, 1.0])
- `Red.Midtones` / `Green.Midtones` / `Blue.Midtones` (double, default: 0.0, range: [-1.0, 1.0])
- `Red.Highlights` / `Green.Highlights` / `Blue.Highlights` (double, default: 0.0, range: [-1.0, 1.0])

Preserve Luminance
- `PreserveLuma` (bool, default: false)

Channel Mixer
- `Mixer` (double3x3, default: identity)

Mixing (min/max composites)
- `Mixing.Mode` (choice: None, Darken, Lighten; default: None)
- `Mixing.Target` (choice: R, G, B; default: R)
- `Mixing.Source` (choice: R, G, B; default: G)

Replace
- `Replace.Target` (choice: None, R, G, B; default: None)
- `Replace.Source` (choice: R, G, B; default: G)

Removal
- `Removal.Channel` (choice: None, R, G, B, RG, RB, GB, RGB; default: None)

Output
- `Output.CineonLog` (bool, default: false)

## UI Grouping (recommended)
- Group: Fade Correction
- Group: Global (Offset/Shadows/Midtones/Highlights)
- Group: Per-Channel (R/G/B sub-groups)
- Group: Channel Mixer
- Group: Mixing / Replace / Removal
- Group: Output

## Clip Preferences and Capabilities
- Context: `kOfxImageEffectContextFilter`
- Bit depths: support `kOfxBitDepthFloat` (RGBA)
- Components: `kOfxImageComponentRGBA`
- Tiling: supported
- Multi-threading: `kOfxImageEffectRenderFullySafe` or `InstanceSafe` if applicable
- Premultiplication: respect premult; output premult matches input

## Notes
- Parameter ranges mirror the DCTL reference. If a host requires normalization, apply consistent mapping.
- Do not clamp final output unless specified; maintain float range to avoid unintended clipping.
- Presets must be non-destructive to UI values; they operate on internal temps.


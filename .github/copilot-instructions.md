# Copilot Project Instructions — Faded-Balancer-PRO

Purpose: Enable AI coding agents to safely extend and maintain the C++ OFX plugin.

## Big Picture
- This is a standalone C++ OFX plugin, compiled into a `.ofx.bundle`.
- The image processing logic is ported from a reference DCTL implementation.
- The original DCTL pipeline must be maintained: presets → global → fadeCorrection → per‑channel (+ optional luminance preserve) → mixing (darken/lighten) → replace → removal → optional Cineon output.
- Presets are non-destructive and should not alter the user-facing UI parameters, only the image data being processed.

## Key Conventions
- **C++:** Write modern, cross-platform C++ code.
- **OFX API:** Use the OFX C++ support libraries for host interaction.
- **GPU Acceleration:** Implement CUDA, Metal, and OpenCL kernels for rendering.
- **UI:** Define UI parameters using the OFX API, matching the layout of the original DCTL.

## Adding / Modifying Features
- Porting logic from DCTL: Faithfully translate the algorithms from the `.dctl` reference files.
- Presets: Ensure the C++ implementation of presets is non-destructive.
- UI Controls: When adding new UI controls, append them to the appropriate parameter group.

## Safety / Validation
- **Identity Test:** With default settings, the plugin's output must match the input.
- **NaN Prevention:** Clamp inputs to mathematical functions like `pow` and `log` to avoid NaNs.

## Authoritative References
- **OFX API:** The OpenFX Image Effect API specification is the primary reference. Headers are in `docs/vendor/vendor/openfx/`.
- **DCTL Logic:** The `.dctl` files in `dctl_reference/` are the reference for the image processing algorithms.
- **Resolve DCTL Docs:** The documentation in `docs/vendor/vendor/bmd-dctl/` provides context for the original DCTL implementation.

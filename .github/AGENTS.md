# Repository Guidelines

## Project Overview
FadedBalancerOFX is a standalone C++ OFX plugin for DaVinci Resolve and other OFX hosts. The project is transitioning from a DCTL script to a compiled plugin for broader compatibility and performance.

## Project Structure
- `dctl_reference/`: Reference DCTLs for the image processing logic.
- `docs/`: Project documentation.
- `tools/`: Python helper scripts for validation.
- `.github/`: CI and agent documentation.

## Build, Run, Validate
- **Build:** The plugin is built from the C++ source in the `src/` directory using standard C++ toolchains (e.g., Make, CMake, Xcode, Visual Studio). The output is a `FadedBalancerOFX.ofx.bundle`.
- **Preset Validation:** `python3 tools/validate_presets.py docs/resources/presets/presets.json`.

## Installation
- Copy the compiled `FadedBalancerOFX.ofx.bundle` to the appropriate OFX plugin directory:
  - **macOS:** `/Library/OFX/Plugins/`
  - **Windows:** `C:\Program Files\Common Files\OFX\Plugins\`
  - **Linux:** `/usr/OFX/Plugins/`
- Restart the host application.

## Coding Conventions (C++)
- **Pipeline:** The original DCTL image processing pipeline must be strictly followed.
- **Style:** Adhere to modern C++ best practices.
- **GPU Kernels:** Implement GPU-accelerated code using CUDA, Metal, and OpenCL for cross-host compatibility.
- **OFX API:** Use the OFX C++ support libraries for interaction with the host.
- **Presets:** Presets should be implemented in a non-destructive way, mirroring the logic of the original DCTL.

## Testing & Safety
- **Identity:** With default parameters, the plugin should produce output that is identical to the input (within floating-point tolerances).
- **NaN Prevention:** Ensure that mathematical operations (e.g., pow, log) are safe and do not produce NaNs.

## Commits & PRs
- Use Conventional Commits (`feat:`, `fix:`, `docs:`, etc.).
- Update `README.md` and `docs/` for any user-facing changes.

## Authoritative References
- **OFX API:** The primary reference is the OpenFX Image Effect API specification. The necessary headers are in `docs/vendor/vendor/openfx/`.
- **DCTL Logic:** The `.dctl` files in `dctl_reference/` are the authoritative source for the image processing algorithms.
- **Resolve DCTL Docs:** The vendor documentation in `docs/vendor/vendor/bmd-dctl/` can be used to understand the original DCTL implementation details.

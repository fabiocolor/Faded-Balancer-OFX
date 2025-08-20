# Repository Guidelines

## Project Overview
FadedBalancerOFX is a standalone C++ OFX plugin for DaVinci Resolve and other OFX hosts. The project is transitioning from a DCTL script to a compiled plugin for broader compatibility and performance.

## Project Structure
- `src/`: C++ source code for the OFX plugin.
- `FadedBalancerOFX.dctl`, `FadedBalancerOFX_Experimental.dctl`: Reference DCTLs for the image processing logic.
- `docs/`: Public documentation (background, presets, FAQ).
- `tools/`: Python helper scripts for validation.
- `.github/`: CI and agent documentation.

## Build, Run, Validate
- **Build:** The plugin is built from the C++ source in the `src/` directory using standard C++ toolchains (e.g., Make, CMake, Xcode, Visual Studio). The output is a `FadedBalancerOFX.ofx.bundle`.
- **Preset Validation:** `python3 tools/validate_presets.py presets/presets.json`.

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
- **OFX API:** The primary reference is the OpenFX Image Effect API specification. The necessary headers are in `internal/docs/vendor/openfx/`.
- **DCTL Logic:** The `.dctl` files are the authoritative source for the image processing algorithms.
- **Resolve DCTL Docs:** The vendor documentation in `internal/docs/vendor/bmd-dctl/` can be used to understand the original DCTL implementation details.

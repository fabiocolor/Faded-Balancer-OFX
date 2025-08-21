# Agent Guide — Building the OpenFX Plugin

Audience: AI/code agents contributing C++ for the OpenFX plugin targeting DaVinci Resolve, Natron, and other OFX hosts.

## Goals
- Produce a cross-platform OpenFX Image Effect plugin that implements the Faded Balancer PRO pipeline from the DCTL reference.
- Ship as `FadedBalancerPro.ofx.bundle` (macOS) / `.ofx.bundle` containing `.dll` (Windows) / `.so` (Linux).

## Repo Structure (relevant)
- `dctl_reference/`: Authoritative image processing logic and parameters.
- `docs/`: User and developer docs; includes OpenFX and DCTL vendor references under `docs/vendor/vendor/`.
- `docs/development/PLUGIN_SPEC.md`: Target parameter list, defaults, and ranges.
- `docs/development/BUILDING_OFX.md`: Build and packaging instructions per OS/host.
- `tools/`: Helper scripts (e.g., preset validators).
- `.github/`: Agent instructions (this file) and chat modes.

## Required Deliverables
- `src/` with a minimal but correct OFX Image Effect implementation:
  - `src/Plugin.cpp`: `kOfxActionDescribe`, `kOfxActionLoad`, `kOfxActionCreateInstance`, `kOfxImageEffectActionRender`, suites plumbed.
  - `src/Parameters.hpp/.cpp`: Define parameters matching PLUGIN_SPEC.
  - `src/Processor.hpp/.cpp`: CPU reference processor that mirrors DCTL.
  - Optional GPU: Metal (macOS), CUDA (Windows/Linux NVIDIA), OpenCL (fallback) behind feature flags.
- `CMakeLists.txt` to build platform targets and output a valid `.ofx.bundle`.
- Bundle metadata: `Contents/Info.plist` (macOS) and `bundle.ofx/Contents/Info.plist` per OFX spec across platforms.

## Build Summary
- Use CMake: `cmake -S . -B build && cmake --build build --config Release`.
- Include OpenFX headers from `docs/vendor/vendor/openfx/include` or a submodule path. Do not assume system installs.
- Packaging rules, export names, and install paths: see `docs/development/BUILDING_OFX.md`.

## Parameter Contract
- Implement exactly what’s specified in `docs/development/PLUGIN_SPEC.md`.
- Defaults must yield near-identity output (floating-point tolerance).
- Preserve the pipeline order from README and PLUGIN_SPEC; do not reorder without a spec change.

## Performance & Safety
- Avoid NaNs/Infs: guard divisions, logs, and powers; clamp only where spec permits.
- Tile or scanline render; support multi-threading via OfxMultiThread suite.
- Respect ROI/ROD, pixel aspect, premult, and `kOfxImageEffectPropRenderThreadSafety`.

## Host Compatibility
- Test priority: Resolve (primary), Natron (reference), others opportunistically.
- Support `kOfxImageEffectContextFilter` initially; defer custom interacts until core is stable.
- Avoid host-specific behavior unless guarded; adhere to OFX spec.

## Installation Paths
- macOS: `/Library/OFX/Plugins/`
- Windows: `C:\\Program Files\\Common Files\\OFX\\Plugins\\`
- Linux: `/usr/OFX/Plugins/`

## Checklists
Build
- CMake config detects platform and sets correct bundle layout.
- Includes OpenFX headers from repo path; exports correct symbols.

Runtime
- Parameters enumerate/persist; defaults render identity; respects tiles and bounds.
- No out-of-range reads; honors pixel depth; reports capabilities accurately.

QA
- Compare CPU implementation against DCTL outputs on sample frames.
- Validate presets load and produce bounded outputs; verify no NaNs/Infs.

## References
- OpenFX spec and headers: `docs/vendor/vendor/openfx/`
- DCTL reference logic: `dctl_reference/`
- Additional notes: `docs/vendor/CODING_GUIDE.md`, `docs/vendor/API.md`

## Conventions
- Conventional Commits; focused PRs; keep style consistent with the repo.
- Update `README.md` and relevant docs for user-visible changes.


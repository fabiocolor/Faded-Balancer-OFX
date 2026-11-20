# Faded Balancer Pro (OFX)

Environment context: read `00_INDEX/CORE_ENVIRONMENT_GUIDE.md` in the Obsidian vault (local path in ~/OBSIDIAN_AGENT_START.md).

One unified OFX plug-in with a CPU fallback and host-selected GPU backends. This repo needs no GPU jobs; if it ever does, use CWC as described in `CWC.md`. Toolchain, supported hosts, build scripts and check commands are in `README.md` and `docs/`, not here.

## Layout
- `src/FadedBalancerPro_Unified.cpp`: descriptors, parameters, presets, analyzer, CPU path and dispatch; the GPU kernels sit beside it in `src/`.
- `include/`, `lib/`: plug-in SDK. `CMakeLists.txt`: the only supported build.
- The standalone per-backend plug-ins and the separate params header are retired. Do not recreate them.

## Product contract
- The DCTL edition is the Lite reference for parameter IDs, names, presets and manual processing. Pro keeps that contract and adds current-frame analysis, editable recovery endpoints, donor selection, animatable samples and custom presets.
- Processing order: two-point recovery → global → fade correction → per-channel (optional preserve luminance) → channel matrix → darken/lighten → replace → removal → channel preview → diagnostic log preview.
- Analyze Current Frame is host-neutral and fails closed unless one channel is uniquely imbalanced against two agreeing peers. It never runs on every frame.
- Every Pro control stays visible in every supported host; compatibility hosts may use plain labels.
- Only float RGB/RGBA is advertised. Use signed power for gamma; preserve negative and super-white values; no final clamp.
- `outputToCineon` is a legacy ID for Diagnostic Log Preview, not Cineon encoding.

## Change rules
- Keep public parameter IDs and choice order unless a migration is designed.
- Keep the math and stage order of every backend in sync. Backend failures must fail the render.
- Keep plug-in, About, packaging and workflow versions aligned. Keep the default bundle free of extra platform metadata files (see `docs/`).
- Run the pipeline test and per-backend syntax checks after changes. Report host-tested and code-compatible targets separately; never claim a host or backend you did not run.

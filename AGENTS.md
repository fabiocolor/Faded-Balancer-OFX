# Faded Balancer Pro (OFX)

One unified OFX plug-in with a CPU fallback and host-selected GPU backends. Toolchain, supported hosts, build scripts and check commands are in `README.md` and `docs/`, not here.

## Layout
- `src/FadedBalancerPro_Unified.cpp`: descriptors, parameters, presets, analyzer, CPU path and dispatch; the GPU kernels sit beside it in `src/`.
- `include/`, `lib/`: plug-in SDK. `CMakeLists.txt`: the only supported build.
- The standalone per-backend plug-ins and the separate params header are retired. Do not recreate them.

## Product contract
- The DCTL edition is the Lite reference for parameter IDs, names, presets and manual processing. Pro keeps that contract and adds automatic optical-density balancing, shared reel memory, reference still matching, LUT export, and custom presets.
- Processing order: optical-density auto balance → two-point recovery → global → fade correction → per-channel (optional preserve luminance) → channel matrix → darken/lighten → replace → removal → reference matching → channel preview → diagnostic log preview.
- Auto Balance is host-neutral and fails closed on healthy balanced prints. It never runs on every frame.
- Every Pro control stays visible in every supported host; compatibility hosts may use plain labels.
- Only float RGB/RGBA is advertised. Use signed power for gamma; preserve negative and super-white values; no final clamp.
- `outputToCineon` is a legacy ID for Diagnostic Log Preview, not Cineon encoding.

## Change rules
- Keep public parameter IDs and choice order unless a migration is designed.
- Keep the math and stage order of every backend in sync. Backend failures must fail the render cleanly.
- Keep plug-in, About, packaging and documentation versions aligned. Keep the default bundle free of extra platform metadata files (see `docs/`).
- Do not use `std::filesystem` in runtime plug-in translation units (Linux DaVinci Resolve exports an incompatible `std::filesystem` ABI from `libProResRAW.so`).
- Run the pipeline contract tests and unit tests after changes. Report host-tested and code-compatible targets separately; never claim a host or backend you did not run.

## GitHub Actions
- No GitHub Actions or any CI workflows. Never add `.github/workflows`. Releases for every platform are built locally by Fabio.

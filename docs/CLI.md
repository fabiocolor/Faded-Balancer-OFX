# Faded Balancer Pro — Headless CLI (`faded-balancer`)

`faded-balancer` runs Faded Balancer Pro's optical-density solver, Neutral Black & White endpoints, Pick Neutral anchor, Reference Still whole-frame calibration, and highlight/shadow-safe dark-scan luma conditioning directly on DPX and OpenEXR image sequences without an OFX host.

It shares the exact OFX plugin math (`FadedBalancerDensitySolver.h`, `FadedBalancerMatch.inc`, `FadedBalancerReferenceSampling.h`) and GPU kernels (`FadedBalancerOpenCL.cl`, `FadedBalancerCUDA.cu`, `FadedBalancerMetal_Kernel.h`), with automatic GPU→CPU fallback and a pipelined multi-threaded read → process → write engine.

## Commands

```sh
faded-balancer version
faded-balancer controls
faded-balancer guide
faded-balancer analyze --input <dir|file|pattern> [options]
faded-balancer render  --input <dir|file|pattern> --output <dir|file> [options]
```

- `version`: prints CLI version.
- `controls`: prints machine-readable JSON describing every control (type, range, default, the plug-in parameter it mirrors and its stage), the fixed stage order, the agent guide, and compiled/available GPU backends.
- `guide`: prints how an agent should work with the tool: automatic first, then which control answers which fault.
- `analyze`: samples representative frames across the shot (using parallel sparse DPX reads) and outputs a JSON signal report without writing frames.
- `render`: solves once per shot (100% temporally constant; zero introduced flicker) and writes processed frames atomically to `--output`.

## Input & Output

- **Inputs**: a sequence directory, a single frame file, or a pattern (`shot.####.dpx`, `shot.%07d.exr`).
- **DPX (SMPTE 268M)**: 8-, 10- (Method A & B), 12- (Method A & B), and 16-bit RGB or RGBA, big-endian (`SDPX`) and little-endian (`XPDS`). Original DPX headers, line padding, trailing data, bit depth, and endianness are preserved unless overridden with `--dpx-bit-depth`.
- **OpenEXR**: scanline RGB or RGBA, `HALF` or `FLOAT`, preserving unbounded negative and super-white values without clamping, plus source header attributes.
- **Safety**: `render` refuses to write inside the input folder or overwrite an input file in place (exit status `2`). Every output file is written to a temporary file and atomically renamed into place.

## GPU Backends (`--backend`)

| Value | Behaviour |
| --- | --- |
| `auto` (default) | Selects Metal (macOS) → CUDA (NVIDIA) → OpenCL (AMD/Intel/NVIDIA), falling back cleanly to multi-threaded CPU if no GPU runtime or device is available. |
| `opencl` | Runs the embedded OFX `FadedBalancerOpenCL.cl` kernel via dynamically loaded `libOpenCL` / `OpenCL.dll` / `OpenCL.framework` with binary shader caching (`$XDG_CACHE_HOME/fabiocolor/faded-balancer`) and a direct GPU 10-bit RGB DPX unpack/pack fast path. Set `FB_OPENCL_DEVICE=<index>` to pick a specific GPU when multiple platforms exist. |
| `cuda` | Runs the OFX `RunCUDAKernel` (`FadedBalancerCUDA.cu`) with direct GPU 10-bit RGB DPX unpack/pack when built with CUDA Toolkit. |
| `metal` | Runs the OFX `FadedBalancerMetal_Kernel.h` compute shader on macOS when built with Metal. |
| `cpu` | Multi-threaded CPU execution using the exact same stage order and math. |

Requesting an explicit GPU backend (`opencl`, `cuda`, `metal`) that is unavailable fails cleanly with exit status `3` rather than silently falling back.

## Key Options

### Execution & I/O
- `--backend auto|opencl|cuda|metal|cpu` (default `auto`)
- `--frames <A-B[,C-D]>` — target frames to analyze/render
- `--shot-range <A-B>` — shot range used for shot-constant solving
- `--region <x,y,w,h>` — active picture area in pixels (skip overscan)
- `--output-format same|dpx|exr` (default `same`)
- `--dpx-bit-depth 8|10|12|16` — override DPX output bit depth
- `--exr-pixel-type same|half|float` (default `same`)
- `--exr-compression same|none|zips|zip|piz` (default `same`)
- `--sample-frames <N>` — representative frames sampled for solving (default `9`)
- `--threads <N>` — CPU / I/O worker thread count (default: auto)
- `--export-cube <path.cube>` — export the solved transform as a 33×33×33 `.cube` 3D LUT
- `--summary <path.json>` — write the JSON report to disk in addition to stdout
- `--dry-run` — solve and validate without writing frames or LUTs
- `--quiet`, `-q` — suppress stderr progress output

### OFX Balance, Reference Matching & Signal Prep Controls
- `--balance-mode auto|off` (default `auto`; fails closed on already-balanced prints)
- `--workflow-mode restore|ml_prebalance|manual` (default `restore`)
- `--archetype auto|eastman_pink|magenta_cyan|two_strip` (default `auto`)
- `--strength <0..1>` (default `1.0`), `--neutrality <0..1>` (default `1.0`), `--shadow-guard <0..1>` (default `0.5`), `--chroma-limit <0..8>` (default `3.0`)
- `--neutral-endpoints on|off` (default `on`)
- `--exact-source-luma on|off` (default `off`)
- `--pick-neutral <x,y>` — sample a 7×7 median grey anchor (`0..1` normalized or pixel coordinates) to steer Auto Balance
- `--reference-still <path>` — PNG, JPEG, DPX, or EXR reference still for OFX **Match Whole Frame** colour calibration
- `--reference-strength <0..1>` (default `1.0`), `--reference-encoding display|linear` (default `display`)
- `--luma-prep auto|off` (default `auto`) — highlight- and shadow-safe midtone lift when balanced median luma `< 0.22` and `q99 < 0.85`
- `--target-midtone <0.20..0.55>` (default `0.34`), `--max-highlight <0.80..0.96>` (default `0.92`)
- `--exposure <-3..3>`, `--lift <-0.5..0.5>`, `--gamma <0.4..2.5>`, `--gain <0.2..4.0>`

## Every Plug-in Stage (1.11.0)

The command line carries every processing control of the OFX plug-in, in the plug-in's units, ranges, choice order and stage order. `faded-balancer controls` is the reference: each entry names its `ofx_id` and `stage`. A value outside its range is refused (exit `2`), never clamped; so are contradictions (a tone trim with `--tone-curve off`, a two-point recovery that would change nothing).

| Stage | Options |
| --- | --- |
| Auto balance | `--dye-recovery`, `--tone-curve on\|off`, `--pick-neutral-2 x,y`, `--neutral-rgb r,g,b`, `--neutral-rgb-2 r,g,b`, `--neutral-black r,g,b`, `--neutral-white r,g,b` |
| Auto balance, correct the solve | `--tone-white`, `--tone-highlights`, `--tone-mids`, `--tone-shadows`, `--tone-black` as `warm,magenta` in density x 100, **added to the solved value**; `--tone-endpoints white,black` |
| Auto balance, legacy curve (tone curve off) | `--density-base`, `--density-gain`, `--density-gamma`, `--density-anchor` as `r,g,b`; `--density-crosstalk` (these replace the solved value) |
| Two-point recovery | `--recovery-target off\|auto\|red\|green\|blue`, `--recovery-reference average\|red\|green\|blue`, `--recovery-dark r,g,b` or `--recovery-dark-pick x,y`, `--recovery-bright r,g,b` or `--recovery-bright-pick x,y`, `--recovery-strength`, `--recovery-max-gain` |
| Global | `--global-offset`, `--global-lift`, `--global-gamma`, `--global-gain` |
| Fade correction | `--fade-correction` |
| Per channel | `--red-offset\|lift\|gamma\|gain`, the same for `green` and `blue`, `--preserve-luminance on\|off` |
| Channel mixer | `--red-from-green`, `--red-from-blue`, `--green-from-red`, `--green-from-blue`, `--blue-from-red`, `--blue-from-green`, `--mix-shadows`, `--mix-highlights`, `--donor-luminance` |
| Darken / lighten | `--red-darken-with`, `--red-lighten-with`, and the same for `green` and `blue` |
| Replace / remove | `--replace-red\|green\|blue <channel>`, `--remove-channel none\|red\|green\|blue\|all` |
| Presets | `--preset <name>` (the ten built-in presets), `--preset-tonal-only on\|off`; options given on the command line override the preset |
| Matching | `--match-colour SOURCE:TARGET[:strength[:range[:tone]]]` and `--protect-colour SOURCE[:range[:tone]]` (repeatable, four in all), `--match-mix`, `--match-keep-others on\|off` |
| Diagnostics | `--view normal\|red\|green\|blue\|split\|recoverability\|chroma_diff\|evidence\|match_coverage`, `--split-position`, `--log-preview on\|off`, `--dye-health r,g,b` |

`SOURCE` is `x,y` on the middle sampled frame (`0..1` or pixels) or the balanced colour `r,g,b`. `TARGET` is `r,g,b` or a named target: `skin_fair`, `skin_light`, `skin_medium`, `skin_dark`, `skin_deep`, `foliage`, `grass_yellow_green`, `blue_sky`, `water`, `fire_flame_edge`, `sand_earth`, `neutral_grey`.

A diagnostic view replaces the picture: luma prep and manual exposure are skipped, the summary says `"diagnostic_output": true`, and such a render is never a delivery.

### Reusing a balance

- `--save-balance <file>` writes the balance in effect as `FB-B1` text, the same text as the plug-in's **Copy Shot Balance**. The summary carries it as `balance.balance_text`.
- `--load-balance <file|text>` uses it instead of solving, so every shot of a reel can share one balance. Trims, overrides and later stages still apply on top.
- `--save-match <file>` / `--load-match <file|text>` do the same for a reference-still fit (`FB-M1`, the plug-in's **Copy Shot Match**).

### What the summary adds

`solved` (tone curve rows, legacy curve values and neutral endpoints in effect), `settings` (every plug-in stage value used), `manual_stages_active`, `two_point_recovery`, `match`, `view` and `diagnostic_output`, so a run can be read back, adjusted and repeated.

### Not carried over from the plug-in

- Reel memory (**Balance Mode: Auto (Shot + Reel)**, the comparison of a shot against the reel's other shots). Solve on the range you choose with `--shot-range`, and share a balance with `--save-balance` / `--load-balance`.
- Saved custom presets, which live in a host's preferences.
- On-screen pickers, the reference split preview and status texts, which belong to a viewer. The command line takes positions and colours as numbers.

## Exit Status

| Code | Meaning |
| --- | --- |
| `0` | Success |
| `1` | Render or I/O failure |
| `2` | Invalid arguments or refused output path |
| `3` | Explicitly requested GPU backend is unavailable |

## Build

`faded-balancer` builds alongside the OFX plugin by default (`-DBUILD_CLI=ON`):

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DENABLE_LOGGING_BY_DEFAULT=OFF -DBUILD_TESTING=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

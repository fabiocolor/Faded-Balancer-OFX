# Faded Balancer Pro — Headless CLI (`faded-balancer`)

`faded-balancer` runs Faded Balancer Pro's optical-density solver, Neutral Black & White endpoints, Pick Neutral anchor, Reference Still whole-frame calibration, and highlight/shadow-safe dark-scan luma conditioning directly on DPX and OpenEXR image sequences without an OFX host.

It shares the exact OFX plugin math (`FadedBalancerDensitySolver.h`, `FadedBalancerMatch.inc`, `FadedBalancerReferenceSampling.h`) and GPU kernels (`FadedBalancerOpenCL.cl`, `FadedBalancerCUDA.cu`, `FadedBalancerMetal_Kernel.h`), with automatic GPU→CPU fallback and a pipelined multi-threaded read → process → write engine.

## Commands

```sh
faded-balancer version
faded-balancer controls
faded-balancer analyze --input <dir|file|pattern> [options]
faded-balancer render  --input <dir|file|pattern> --output <dir|file> [options]
```

- `version`: prints CLI version.
- `controls`: prints machine-readable JSON describing every control, its defaults/ranges, and compiled/available GPU backends.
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

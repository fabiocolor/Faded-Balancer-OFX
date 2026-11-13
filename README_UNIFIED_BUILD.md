# Faded Balancer Pro unified build

Faded Balancer Pro is built as one OFX plug-in containing the CPU implementation and every GPU backend available at compile time. Standalone CPU, Metal, CUDA, and OpenCL variants are not supported.

## Backend selection

The plug-in supports two GPU dispatch modes:

- When an OFX host enables a GPU render action, `OFX::ImageProcessor::process()` uses the host-owned Metal, CUDA, or OpenCL buffer and queue/stream without an extra copy.
- When a host supplies ordinary CPU image buffers, the plug-in's GPU bridge packs the requested RGBA render window, uploads it to CUDA or OpenCL, runs the same production kernel, downloads the result, and writes it back while honoring image bounds and row stride. This is the path used by the tested Nuke and Phoenix releases, which do not expose the OFX CUDA/OpenCL properties.

Set `FADED_BALANCER_GPU_BRIDGE` before launching the host to control the CPU-buffer bridge:

- `AUTO` or unset: try CUDA, then OpenCL, then CPU if neither GPU backend can run.
- `CUDA`: require CUDA; the render fails instead of silently falling back to CPU.
- `OPENCL`: require OpenCL; the render fails instead of silently falling back to CPU.
- `OFF`: disable the bridge and use the CPU renderer for CPU-buffer actions.

Compile-time availability is independent of host selection:

- Metal is included on macOS when the Metal framework is present.
- CUDA is included when CMake finds the CUDA Toolkit.
- OpenCL is included when CMake finds OpenCL.
- CPU is always included.

The current validation status is recorded in [docs/VALIDATION.md](docs/VALIDATION.md). Do not interpret successful compilation as proof that a GPU backend has run in a host.

## Build

Requirements are CMake 3.18 or newer, a C++17 compiler, and the OpenFX headers included in this repository. CUDA builds should use CMake 3.23 or newer so the default `all-major` architecture set is available; with older CMake, pass an explicit `CMAKE_CUDA_ARCHITECTURES` list.

### macOS

```bash
./build_unified_macos.sh
```

The script supports `--clean`, `--debug`, and `--release`, then installs to the system OFX directory (prompting for elevation where required). It does not implement an `--install` option because installation is already part of the script.

### Windows

```powershell
.\build_unified.ps1
```

For Windows, first run the portable test and native GPU parity target described in the [validation matrix](docs/VALIDATION.md), then verify the installed plug-in in the intended OFX host. `OpenCL.dll` alone is not proof that the OpenCL development package was found or that a host entered the OpenCL render path.

Or configure manually:

```powershell
cmake -S . -B build_unified -DUSE_UNIFIED=ON
cmake --build build_unified --config Release
```

### Linux

```bash
cmake -S . -B build_unified -DUSE_UNIFIED=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build_unified --parallel
```

## Active source layout

- `src/FadedBalancerPro_Unified.cpp`: OFX parameters, host integration, CPU path, and embedded Metal host bridge
- `src/FadedBalancerCUDA.cu`: CUDA kernel
- `src/FadedBalancerMetal_Kernel.h`: embedded Metal kernel source
- `src/FadedBalancerOpenCL.cl`: OpenCL kernel source
- `include/ofxsProcessing.h`: host-flag backend dispatch

The parameter ABI structure is intentionally declared next to each backend boundary. The validation suite checks that field order remains identical across CPU/host, CUDA, Metal, and OpenCL implementations.

`include/` and `lib/` hold the OpenFX SDK headers and support sources. The standalone CPU/CUDA/Metal/OpenCL plug-ins and the shared `FadedBalancerParams.h` header were retired in v1.7 and are not part of the build.

The tagged DCTL v1.7 source is the Lite/reference implementation for shared names, parameter IDs, presets and manual processing semantics; this OFX (Pro) keeps that contract and adds its own analysis and workflow features. Target hosts are Resolve, Nuke, Phoenix, DIAMANT and other OFX hosts.

## Bundle identity

- Plug-in ID: `com.fabiocolor.FadedBalancer`
- Bundle: `FadedBalancerPro.ofx.bundle`
- Display name: `Faded Balancer Pro`

On macOS the tested Resolve layout omits `Info.plist` by default. Other OFX hosts may require a spec-style property list; configure with `-DENABLE_MACOS_INFO_PLIST=ON` when targeting one of those hosts.

## Logs

Set `OFX_PLUGIN_LOGFILE` to choose an exact log path. Without it, the plug-in writes `FadedBalancerPro_Unified.log` under `%TEMP%` on Windows and `$TMPDIR` (or `/tmp`) on macOS/Linux.

The render log identifies the actual path entered, such as `processImagesMetal`, `processImagesCUDA`, `processImagesOpenCL`, `[GPUBridge][CUDA] COMPLETED`, `[GPUBridge][OpenCL] COMPLETED`, or the CPU fallback. Forced `CUDA` and `OPENCL` bridge modes fail the render if the requested backend cannot complete, so a silent CPU fallback cannot be mistaken for certification evidence.

## Verification

Run the portable parity suite:

```bash
python3 tests/test_v170_pipeline.py
```

Syntax checks for each backend:

```bash
clang++ -std=c++17 -fsyntax-only -Iinclude -Isrc src/FadedBalancerPro_Unified.cpp
clang++ -std=c++17 -fsyntax-only -x objective-c++ -DWITH_METAL=1 -Iinclude -Isrc src/FadedBalancerPro_Unified.cpp
clang -x cl -cl-std=CL1.2 -fsyntax-only src/FadedBalancerOpenCL.cl
```

Production builds: `./build_unified_macos.sh --clean` (macOS) or `.\build_unified.ps1` (Windows). The macOS release bundle must contain both arm64 and x86_64 slices, and the default Resolve-tested bundle carries neither `Info.plist` nor `PkgInfo`. Host validation records the host, OS, architecture and backend, the source fixture, a non-identity result and clean log evidence.

Then build the target bundle and test it inside the intended OFX host. A release should not claim CUDA or OpenCL execution merely because their kernels pass syntax checks.

On a Windows machine with both CUDA and OpenCL development packages, execute the production kernels directly before host testing:

```powershell
cmake -S . -B build_gpu_tests -A x64 -DBUILD_GPU_TESTS=ON
cmake --build build_gpu_tests --config Release --target test_gpu_backends
ctest --test-dir build_gpu_tests -C Release -R gpu_backends --output-on-failure
```

This checks CUDA and OpenCL output against a CPU reference and against each other. It proves kernel execution on the selected devices; the plug-in log is still required to prove which path a particular OFX host entered.

## Installation locations

- macOS system: `/Library/OFX/Plugins/`
- macOS user test location: `~/Library/OFX/Plugins/` (set `OFX_PLUGIN_PATH` if the host does not scan it)
- Windows: `C:\Program Files\Common Files\OFX\Plugins\`
- Linux: `/usr/OFX/Plugins/` or a host-specific user location

Custom JSON presets are stored in `Documents/FadedBalancerPro/Templates/` for the current user.

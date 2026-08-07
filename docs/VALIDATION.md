# Faded Balancer Pro v1.7 Validation

Validation is recorded per host, version, operating system, and backend. A
successful build or plug-in discovery is not a render pass. Each host result
below required a non-identity output and a clean backend-completion marker.

## Installed-host results

| Host | Platform | Backend path | Verified result |
|---|---|---|---|
| DaVinci Resolve Studio 20.3.3.0010 | macOS 26.5.1, Apple Silicon | Host-owned Metal | Current-frame analysis detected the damaged red record and a 132-frame full-resolution delivery completed without render or Metal failures. |
| DaVinci Resolve Studio 20.3.2.9 | Windows, NVIDIA RTX 3090 | Host-owned CUDA | Current-frame analysis and a 120-frame 1920×1080 delivery completed through CUDA without a CPU fallback. |
| Nuke Indie 17.0v3 | Windows, NVIDIA RTX 3090 | CUDA and OpenCL host-memory bridges | Both forced backends produced three 1920×1080 frames; corresponding decoded frames matched. |
| Phoenix Finish 2024.2.007 | Windows, NVIDIA RTX 3090 | CUDA and OpenCL host-memory bridges | Both forced backends produced complete 774-frame 2048×1080 ProRes exports; decoded frame comparisons matched. |
| DIAMANT-Film DustBuster+ 15.0.37 | Windows, NVIDIA RTX 3090 | CUDA and OpenCL host-memory bridges | Both forced backends completed the 70-frame tutorial render. A separate two-frame 10-bit DPX comparison matched between CUDA and OpenCL. |

These results apply only to the versions and backend paths listed. Other OFX
hosts and other point releases remain compatibility targets until they complete
the same installed-host test.

## Source-level checks

Run the portable contract and syntax gates from the repository root:

```bash
python3 tests/test_v170_pipeline.py
clang++ -std=c++17 -fsyntax-only -Iinclude -Isrc src/FadedBalancerPro_Unified.cpp
clang++ -std=c++17 -fsyntax-only -x objective-c++ -DWITH_METAL=1 -Iinclude -Isrc src/FadedBalancerPro_Unified.cpp
clang -x cl -cl-std=CL1.2 -fsyntax-only src/FadedBalancerOpenCL.cl
```

On Windows with CUDA and OpenCL development packages, also execute the
production kernels against the CPU reference:

```powershell
cmake -S . -B build_gpu_tests -A x64 -DBUILD_GPU_TESTS=ON
cmake --build build_gpu_tests --config Release --target test_gpu_backends
ctest --test-dir build_gpu_tests -C Release -R gpu_backends --output-on-failure
```

## Installed-host acceptance

Before adding another row:

1. record the host, version, OS, architecture, GPU, driver, source commit, and plug-in hash;
2. confirm the complete Pro control surface and save/reload behavior;
3. run Analyze Current Frame on a known fixture and confirm non-sentinel endpoints;
4. render a bounded full-resolution output that is visibly or numerically non-identity;
5. retain the output hash and a dedicated log containing the requested backend's completion marker;
6. reject the run if the requested backend silently falls back or the log contains a render failure.

Viewer and thumbnail work can add render calls, so completion counts need not
equal the delivery frame count. They must be non-zero, dimensionally consistent
with the output, and free of backend failures.

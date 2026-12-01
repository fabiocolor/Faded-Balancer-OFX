# Faded Balancer Pro v1.9.0

One-click optical-density unfading for chromogenic colour film scans, shared reel memory across shots, whole-frame reference still matching, and direct 3D `.cube` LUT export — tested live across macOS (Apple Silicon Metal), Windows (NVIDIA CUDA & AMD OpenCL), and Linux DaVinci Resolve Studio.

### New

- **Simplified 1.9 Auto Balance panel.** Park on a representative frame and press **Auto Balance**. The optical-density solver models two-channel and single-channel dye fading (magenta, red, and cyan/blue casts), handles letterboxed/pillarboxed 4:3 scans inside 16:9 timelines via a 2-pass active picture box, and skips already-balanced footage (`Source already balanced.`).
- **Dark-shot & high-key tone handling.** Skewed-tone range-normalized spine and highlight slope extrapolation keep night exteriors, headlights, sirens, and bright skies neutral without crushing highlights green.
- **Shared Reel Memory.** Assign the same **Reel** name across shots to pool dye measurements across a reel, automatically protecting unusual/monochrome shots while blending normal shots for shot-to-shot consistency.
- **Neutral Pick & Targeted Colour Matching.** Place **Neutral Position** on a known grey and press **Pick Neutral**, or use **Match One Colour** with built-in target presets (skin tones, foliage, skies) and **Show Affected Colours** coverage preview.
- **Match a Reference Still.** Press **Choose Still...** (PNG or JPEG, including Unicode paths) or wire the optional **Reference** input pin and press **Match Whole Frame** to align hue and chroma to a colour reference copy.
- **3D `.cube` LUT Export.** Export the active Auto Balance + Reference Match transform directly to a 33×33×33 `.cube` LUT with locale-independent dot decimals and safe atomic overwrite (`.cube` / `.CUBE`).

### Fixed

- **Linux DaVinci Resolve `Export LUT` crash (`libProResRAW.so` ABI conflict).** Removed all `std::filesystem` usage from runtime plug-in translation units and verified zero `St10filesystem` imports.
- **Single-channel zero-clipped overscan borders.** Excluded zero-clipped overscan/soundtrack pixels so 16mm overscan scans no longer falsely trip the lighting guard.
- **Healthy balanced portraits & coloured walls.** Added a post-refinement healthy-print guard so well-preserved prints are left untouched by Auto Balance.
- **LUT overwrite & Unicode paths.** Fixed second-click / Save-Replace `.cube` overwrites, case-insensitive `.CUBE` extensions, Windows UTF-16 custom preset folders, and `dladdr()` / `GetModuleHandleExW()` OpenCL kernel lookup inside `.ofx.bundle`.
- **Release logging & OFX contract polish.** Disabled default per-frame file logging in release builds (opt in anytime via `OFX_PLUGIN_LOGFILE`), wrapped **Reset Balance** in a single Undo edit block, added explicit `getFramesNeeded()`, preserved premultiplication, and hardened CPU fallback + low-VRAM CUDA error cleanup.
- **Zero-admin & upgrade-clean installers.** Windows Inno Setup cleans stale v1.7/v1.8 bundles on upgrade; Linux `install.sh`/`uninstall.sh` skip `sudo` for user-writable `OFX_INSTALL_DIR`; all three install guides document zero-admin `OFX_PLUGIN_PATH` setup.

### Downloads & Verification

- **macOS Universal (`arm64` + `x86_64`, Metal + OpenCL + CPU):** `FadedBalancerPro-1.9.0-macos.zip` (combined Install/Uninstall `.pkg`) or `FadedBalancerPro-ofx-bundle-macos.zip`. Verified live on Apple M5 Pro (macOS 27.2.1, DaVinci Resolve Studio 21.1.1.10, `704` Metal renders, `0` fallbacks, `0` errors).
- **Windows x64 (CUDA `all-major` static `cudart` + delay-loaded OpenCL + CPU):** `FadedBalancerPro-1.9.0-win64.zip` (Inno Setup `.exe`) or `FadedBalancerPro-ofx-bundle-win64.zip`. Verified live on NVIDIA RTX 4500 Ada (Resolve Studio 21.1.2.10, `579` CUDA renders, `0` fallbacks, `0` errors; `5/5` CTest including CUDA/OpenCL/CPU parity) and AMD-only Radeon RX 580 (zero CUDA installed, clean Unicode load, AMD OpenCL 1.2 kernel build).
- **Linux x86_64 (CPU build, Ubuntu 24.04 / glibc 2.38+):** `FadedBalancerPro-1.9.0-linux-x86_64.tar.gz` (includes `install.sh`, `uninstall.sh`, `INSTALL_LINUX.md`, `LICENSE`) or `FadedBalancerPro-ofx-bundle-linux-x86_64.tar.gz`. Verified live on DaVinci Resolve Studio 21.2.0.6 (`234` renders, zero `St10filesystem` imports, zero crashes).

Full install instructions: [macOS](https://github.com/fabiocolor/Faded-Balancer-OFX/blob/v1.9.0/docs/INSTALL_MACOS.md) · [Windows](https://github.com/fabiocolor/Faded-Balancer-OFX/blob/v1.9.0/docs/INSTALL_WINDOWS.md) · [Linux](https://github.com/fabiocolor/Faded-Balancer-OFX/blob/v1.9.0/docs/INSTALL_LINUX.md) · What was tested: [VALIDATION.md](https://github.com/fabiocolor/Faded-Balancer-OFX/blob/v1.9.0/docs/VALIDATION.md)

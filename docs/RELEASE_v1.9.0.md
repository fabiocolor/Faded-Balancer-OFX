One-click optical-density unfading for faded colour film scans, shared reel
memory across shots, whole-frame reference still matching, and 3D `.cube` LUT
export.

### New

- **Simplified 1.9 Auto Balance panel.** Park on a representative frame and
  press **Auto Balance**. The optical-density solver measures the active picture
  area (ignoring letterbox bars and clipped overscan edges), models one- and
  two-channel chromogenic dye fading, and leaves already-balanced prints alone.
- **Dark-shot and high-key highlight handling.** Skewed-tone range-normalized
  solving and highlight slope extrapolation keep night exteriors, headlights,
  sirens and bright skies neutral without crushing highlights green.
- **Shared Reel Memory.** Assign a shared **Reel** name across shots to pool
  measurements across a reel, keep shot-to-shot balance consistent, and protect
  unusual or monochrome inserts automatically.
- **Neutral Pick and Match One Colour.** Anchor a solve on a known grey with
  **Pick Neutral**, or refine a single material (skin tones, foliage, skies)
  with **Match One Colour** and **Show Affected Colours**.
- **Match a Reference Still.** Pick a PNG or JPEG colour reference (or wire the
  optional **Reference** input pin) and press **Match Whole Frame** to align hue
  and chroma to a surviving colour copy.
- **Export LUT.** Write the active Auto Balance and Reference Match transform to
  a 33×33×33 `.cube` file with locale-independent dot decimals and safe atomic
  overwrites.

### Fixed

- **Linux DaVinci Resolve `Export LUT` crash (`libProResRAW.so` ABI conflict).**
  Removed all `std::filesystem` usage from runtime plug-in translation units and
  verified zero `St10filesystem` imports.
- **Clipped 16mm overscan borders.** Excluded single-channel zero-clipped edge
  pixels so overscan soundtrack borders no longer trip the lighting guard.
- **Balanced prints and coloured walls.** Added a post-refinement healthy-print
  guard so non-faded colour footage is left untouched by Auto Balance.
- **LUT overwrite, Unicode paths and OpenCL bundle lookup.** Fixed overwriting
  existing `.cube` / `.CUBE` files, Windows UTF-16 custom preset folders, and
  `dladdr()` / `GetModuleHandleExW()` OpenCL kernel lookup inside `.ofx.bundle`.
- **Release logging and OFX polish.** Disabled default per-frame logging in
  release builds (opt in via `OFX_PLUGIN_LOGFILE`), wrapped **Reset Balance** in
  a single Undo edit block, added explicit `getFramesNeeded()`, preserved
  premultiplication, and cleaned up stale v1.7/v1.8 bundles on Windows upgrades.

### Tested

- **macOS Universal (`arm64` + `x86_64`, Metal + OpenCL + CPU):** DaVinci
  Resolve Studio 21.1.1.10 on Apple M5 Pro (`704` Metal renders, `0` fallbacks,
  `0` errors), `4/4` unit tests, combined Install/Uninstall `.pkg`.
- **Windows x64 (CUDA + delay-loaded OpenCL + CPU):** DaVinci Resolve Studio
  21.1.2.10 on NVIDIA RTX 4500 Ada (`579` CUDA renders, `0` fallbacks, `0`
  errors; `5/5` tests including CUDA/OpenCL/CPU parity), Inno Setup installer,
  plus AMD-only Radeon RX 580 verification (zero CUDA installed, Unicode load,
  AMD OpenCL 1.2 kernel build).
- **Linux x86_64 (CPU build, Ubuntu 24.04 / glibc 2.38+):** DaVinci Resolve
  Studio 21.2.0.6 (`234` renders, zero `St10filesystem` imports, zero crashes),
  `4/4` unit tests, self-contained `install.sh` / `uninstall.sh` tarball.

Full install instructions: [macOS](https://github.com/fabiocolor/Faded-Balancer-OFX/blob/v1.9.0/docs/INSTALL_MACOS.md) · [Windows](https://github.com/fabiocolor/Faded-Balancer-OFX/blob/v1.9.0/docs/INSTALL_WINDOWS.md) · [Linux](https://github.com/fabiocolor/Faded-Balancer-OFX/blob/v1.9.0/docs/INSTALL_LINUX.md) · What was tested: [VALIDATION.md](https://github.com/fabiocolor/Faded-Balancer-OFX/blob/v1.9.0/docs/VALIDATION.md)

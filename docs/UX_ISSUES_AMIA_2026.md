# AMIA 2026 UX & OFX Edge-Case Audit — Faded Balancer Pro v1.9.0

Living tracker of user-experience, OFX-contract, packaging, and archival-footage edge cases identified ahead of the AMIA 2026 workshop (1 Dec 2026) and conference (2–4 Dec 2026).

---

## 1. Issues Found & Fixed

| ID | Severity | Area | Symptom / Attendee Risk | Root Cause & Fix | Commit | Verification |
|---|---|---|---|---|---|---|
| **SOLVER-01** | High | Dark / low-key night shots | Sparse bright highlights (police car sirens, headlights, doorways) crushed neon green (`postRG(H) = -0.39` on *Ben* night exterior; `-0.21` on *Counterattack* `fanji_6000s`). | `toneFromLadder()` held a constant negative offset above dark `g[0] > 0.20`, predicting negative red density. Extended bright knot to `g = 0.05` along measured positive dye slope (`FadedBalancerDensitySolver.h`). | `aee9e21` | `test_density_solver` + live Resolve CUDA (`resolve-windows-edgecases.mp4`) |
| **SOLVER-02** | High | Balanced portraits & coloured walls | Healthy non-faded colour prints with warm faces or coloured walls (*Breathless* 1983, *Wake in Fright*, *Obsession* balanced, *The Evictors*) were shifted cyan or magenta by Auto Balance. | Healthy-print guard only ran pre-refinement; grey refinement latched onto midtone faces/walls (`0ch fade` / `maxGain = 1.00`). Added post-refinement guard requiring real dye-slope divergence or consistent white/black base stain. | `aee9e21` | `test_density_solver` + live Resolve CUDA (`Source already balanced.`) |
| **SOLVER-03** | High | 16mm overscan borders / zero-clipped shadows | Cyan/blue overscan soundtrack borders with `R = 0.000` (*Candy Candy* 16mm) spiked `-log10(eps) ≈ 4.4` and falsely tripped `"Not a dye fade: red-dominant lighting"`. | Excluded single-channel zero-clipped pixels (`minC <= 0.002f`, symmetric with `minC >= 0.990f`) in `gatherFrameSamples()`. | `aee9e21` | `test_density_solver` + *Candy Candy* archival sweep |
| **UX-01** | **Critical** | Export LUT overwrite & `.CUBE` casing | Clicking **Export LUT** a second time after tweaking a grade, confirming Replace in the OS Save dialog, or typing uppercase `.CUBE` all failed with `"Choose a new, writable .cube filename."`. | `saveCube()` in `FadedBalancerReferenceStill.cpp` used exclusive `"wbx"` and case-sensitive `".cube"` check. Switched to case-insensitive `.cube` check and atomic temp-file write + replace (`MoveFileExW` / `rename`) with `std::locale::classic()` dot decimals. | `98beac5` | `test_save_cube` (Linux & Win MSVC) + live double Export LUT overwrite in Resolve CUDA to `AMIA 2026 Café\AMIA Grade 1.CUBE` |
| **UX-02** | **Critical** | OpenCL bundle lookup (Linux, macOS, Win Unicode) | OpenCL kernel loader failed to locate `FadedBalancerOpenCL.cl` on Linux/macOS hosts and on Windows non-ASCII `OFX_PLUGIN_PATH` directories. | `getBundleDirectory()` used `/proc/self/exe` (Linux) and `_NSGetExecutablePath` (macOS) — returning the host binary instead of the `.ofx` bundle — and ANSI `GetModuleFileNameA` (Windows). Replaced with `dladdr()` on Linux/macOS and `GetModuleHandleExW`/`GetModuleFileNameW` + `_wfopen` on Windows. | `98beac5` | Linux `.ofx` compile + zero `St10filesystem` + Windows RTX 4500 Ada `gpu_backends` OpenCL/CUDA/CPU parity pass |
| **UX-03** | High | Windows Unicode custom presets | International attendees with accented/non-ASCII Windows usernames (`José`, `Müller`, `田中`) could not save, list, load, or delete custom JSON presets. | `TemplateManager` used ANSI `SHGetFolderPathA`, `_mkdir`, `std::ofstream`, `FindFirstFileA`, `remove`. Upgraded Windows paths to UTF-16 (`SHGetFolderPathW`, `CreateDirectoryW`, `_wfopen`, `FindFirstFileW`, `_wremove`) with `std::locale::classic()`. | `98beac5` | Windows MSVC build + `test_save_cube` Unicode path verification |
| **UX-04** | High | Install / upgrade / zero-admin workshop laptops | (1) Windows interactive upgrades over v1.7/v1.8 left stale bundle files (cleanup only ran on `/SILENT`) and lacked `CloseApplications=yes`; (2) Linux `install.sh` forced `sudo` even on user-writable `OFX_INSTALL_DIR`; (3) no zero-admin `OFX_PLUGIN_PATH` guide for managed workshop laptops. | Updated `FadedBalancerPro.iss` (`CurStepChanged(ssInstall)` cleanup + `CloseApplications=yes`), `packaging/linux/install.sh` (`needs_sudo()` check), `InstallNote.txt`, `INSTALL_WINDOWS.md`, and `INSTALL_LINUX.md`. | `98beac5` | Verified script logic & pipeline contract tests |
| **UX-05** | High | OFX `process()` CPU fallback, low-VRAM CUDA error & premultiplication | (1) Fallback after host-memory GPU bridge failure on non-float/RGB images could re-enter zero-copy GPU override via `ImageProcessor::process()`; (2) `processHostMemoryCUDA()` left sticky CUDA error after `cudaMalloc` low-VRAM failure; (3) `getClipPreferences` unconditionally forced `eImageUnPreMultiplied`. | Direct `preProcess(); multiThread(); postProcess();` CPU fallback, `cudaGetLastError()` cleanup in `fail()`, and preserve `_srcClip->getPreMultiplication()` in `getClipPreferences`. | `98beac5` | Live Resolve CUDA RGBA alpha passthrough (`02_rgba_alpha_4444.mov`) + `gpu_backends` pass |
| **UX-06** | Medium | OFX `getFramesNeeded` & zero-PAR picker guard | Optional `Reference` clip lacked explicit `getFramesNeeded`; `pickNeutralAtPosition()` divided by `getPixelAspectRatio()` without guarding `<= 0`. | Added explicit `getFramesNeeded()` and `par > 1e-4 ? par : 1.0` guard. | `98beac5` | Live Resolve CUDA 576i non-square PAR (`64/45`) & odd-res still pass |
| **UX-07** | Medium | `Reset Balance` Undo/Redo | Clicking **Reset Balance** wrote 16+ parameters without an edit block, requiring 16 `Ctrl+Z` presses to undo. | Wrapped `resetAutoUnfadeSolution()` in `beginEditBlock("Reset Balance")` / `endEditBlock()`. | `98beac5` | Live Resolve Undo/Redo (`Ctrl+Z` / `Ctrl+Shift+Z`) pass |
| **TEST-01** | Low | Pipeline contract tests after CI removal | `test_v170_pipeline.py` and `test_v180_pipeline.py` failed with `FileNotFoundError` referencing removed `.github/workflows/release-macos.yml`. | Updated both scripts to match local-build policy (`cb4c193`). | `98beac5` | Both Python contract tests pass |

---

## 2. OFX Call Paths & Edge Cases Exercised (30 Nov 2026)

### DaVinci Resolve Studio 21.1.2.10 — Windows 11, NVIDIA RTX 4500 Ada (`RESTORE5`, CUDA)
- **Build:** Commit `98beac5` built locally (MSVC 17 2022 + CUDA 13.1, isolated ID `com.fabiocolor.FadedBalancerProV19Test`, SHA-256 `e142d0ebe83731fea5319b292d56855fc48256d4b3d368aad5000a7c38fafe4c`).
- **Automated CTest (`5/5` passed):** `density_solver`, `reference_match`, `reel_memory`, `save_cube` (native Windows UTF-16 Unicode `.CUBE` overwrite), `gpu_backends` (CUDA + OpenCL + CPU exact parity).
- **Live CUDA UX stress recording (`resolve-windows-ux-stress.mp4`, `491/491` `processImagesCUDA` renders, `0` CPU fallbacks, `0` errors):**
  - Odd resolution + single-frame still + spaces & Unicode folder (`AMIA 2026 Café\Odd Still 1921x1081.png`) — clean balance, zero stride shearing.
  - ProRes 4444 RGBA with circular alpha mask (`02_rgba_alpha_4444.mov`) — crisp alpha passthrough, zero fringing.
  - Interlaced 720×576 PAL TFF + non-square PAR `64:45` (`03_interlaced_576i.mov`) — clean balance.
  - Ultra-short 3-frame clip (`04_short_3frames.mov`) — falls back cleanly to 1-frame analysis (`80% conf`).
  - Multiple stacked instances on one clip (Node 01 + Node 03), Undo/Redo (`Ctrl+Z` / `Ctrl+Shift+Z`), Before/After split wipe, forward & reverse playback (`L`/`J`/`K`).
  - `Choose Still...` from `AMIA 2026 Café\Ref Still 1.png` + `Match Whole Frame`.
  - Double `Export LUT` overwrite to `AMIA 2026 Café\AMIA Grade 1.CUBE` (`35,939` lines, `1,187,939` bytes, dot decimals, zero commas).
  - Project Save → Close → Reload (`LABTEST_FadedUXStress_20261130`) + Deliver Render Queue full timeline export (`Complete`, `100%`, `2.84 s`).

### DaVinci Resolve Studio 21.2.0.6 — Ubuntu 24.04 Linux, NVIDIA RTX 3090 X11 session 3 (`JIMIND`, CPU fallback path)
- **Build:** Commit `9ac9c28` built locally on `JIMIND` (`g++ -O2 -std=c++17`, isolated ID `com.fabiocolor.FadedBalancerProV19Test`, SHA-256 `fa9d774e12bea1276e3861b58936d712e477cbadf9ebea032a1e43c9fadbfe3d`; zero `St10filesystem` undefined symbols verified via `nm -D -u`). Because `JIMIND` does not have `nvcc` or OpenCL headers installed, this local build exercised the `UX-05` CPU fallback path under Resolve's CUDA session (`234` completed CPU fallback renders across viewer, thumbnails, and Deliver, `0` crashes).
- **Automated native C++ tests (`4/4` passed):** `test_density_solver`, `test_reference_match`, `test_reel_memory`, `test_save_cube`.
- **Live Linux Resolve recording (`resolve-linux.mp4`, `1920×1080`, `112.9 s`):**
  - 4-clip archival `Auto Balance` + Before/After split wipe: *Ben* night police car (vivid red siren, clean night blacks), *Counterattack/反击* 1976, *Obsession* Bujold, and balanced control *Breathless* 1983 (untouched).
  - Undo/Redo (`Ctrl+Z` / `Ctrl+Shift+Z`), forward & reverse playback (`L`/`J`/`K`).
  - Unicode Reference Still path (`AMIA 2026 Café/Ref Still 1.png`) + `Match Whole Frame` (`Unaligned gamut guide active`).
  - Double `Export LUT` atomic overwrite to uppercase `.CUBE` inside Unicode folder (`AMIA 2026 Café/Linux Grade 1.CUBE`, `35,939` dot-decimal lines, `TITLE "Faded Balancer auto balance and reference match"`, mtime updated cleanly on second click, zero `libProResRAW.so` crash).
  - Project Save → Close → Reload (`LABTEST_FadedLinux_20261130`) + 48-frame Deliver Render Queue ProRes 422 HQ export (`Complete`, `11.04 s`, `ffprobe` confirmed `1920×1080` `48` frames).

### Other OFX Hosts & Platforms Status (30 Nov 2026)

| Host / Platform | Status | Notes |
|---|---|---|
| **DaVinci Resolve Studio (Windows CUDA, `RESTORE5`)** | **Verified (live recorded)** | Both 6-clip archival edge-case walkthrough (`resolve-windows-edgecases.mp4`) and 5-clip UX stress walkthrough (`resolve-windows-ux-stress.mp4`) passed with `0` errors, `0` CPU fallbacks. |
| **DaVinci Resolve Studio (Linux, `JIMIND`)** | **Verified (live recorded, CPU fallback path)** | Live X11 session 3 recording (`resolve-linux.mp4`, `112.9 s`), `4/4` C++ tests, zero `St10filesystem` symbols, Unicode `Match Whole Frame`, double `.CUBE` overwrite (`35,939` lines), Save/Reload, and 48-frame Deliver export all passed on Resolve Studio `21.2.0.6`. Native Linux CUDA build awaits a Linux host with `nvcc` installed. |
| **DaVinci Resolve Studio (macOS Metal, `JIMIN-M5PRO`)** | **Skipped (do not disturb)** | Travelling with Fabio and being troubleshot; intentionally untouched. |
| **Nuke 17.0v3 (`RESTORE5`)** | **Skipped (unlicensed)** | Installed at `C:\Program Files\Nuke17.0v3\Nuke17.0.exe`, but both `--indie` and standard return `ENT_STATUS_RLM_LICENSE_NOPRODUCT` / no Foundry login token. Documented and skipped per policy. |
| **Phoenix Finish (`RESTORE5`)** | **Installed, GUI/license not active in CLI** | `C:\Program Files\Phoenix\FW2026_1\phoenix_finish.exe` present; earlier 1.9 CLI DPX qualification recorded in `docs/VALIDATION.md`. |
| **DIAMANT-Film DustBuster+ 15** | **Not installed on `RESTORE5`** | Earlier 1.9 shot-range & DPX pixel comparison (mean CIEDE2000 `0.86` vs Resolve) recorded in `docs/VALIDATION.md`. |
| **Fusion Studio / Baselight / Flame / Natron** | **Not installed on `RESTORE5` or JiminU** | Earlier Natron 2.5.0 macOS Rosetta validation recorded in `docs/VALIDATION.md`. |

---

## 3. Remaining Open Items / Watchlist for AMIA 2026

1. **Native Linux CUDA build (`nvcc`):** `resolve-linux.mp4` verified the Linux Resolve Studio `21.2.0.6` UI, ABI, LUT export, Reference Match, Save/Reload, and Deliver on the `UX-05` CPU fallback path (`JIMIND` lacked `nvcc` / OpenCL headers). A final native Linux CUDA build + parity pass should be run locally once CUDA Toolkit is installed on a Linux build host.
2. **macOS Universal local release build & Metal recording (`resolve-macos.mp4`):** Pending Fabio's return with `JIMIN-M5PRO` and Screen Recording / Accessibility permissions.
3. **Nuke / Fusion / Baselight / Flame live 1.9.0 pass:** Re-run `nuke_ux_stress.py` (already staged) on a workstation with an active Nuke license when available.
4. **Windows zero-copy GPU padded stride on hosts with `rowBytes > width * 16`:** Resolve CUDA handled `1921×1081` cleanly (packed float4), and CPU/bridge paths handle arbitrary `rowBytes`, but if any third-party CUDA host supplies padded GPU pitch on odd widths, adding explicit `rowFloats` parameters to `RunCUDAKernel` / OpenCL / Metal kernels is a worthwhile post-AMIA hardening item.

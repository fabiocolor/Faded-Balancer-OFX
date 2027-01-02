# Faded Balancer Pro validation

Validation is recorded per host, version, operating system, and backend. A
successful build or plug-in discovery is not a render pass. Each host result
below required a non-identity output and a clean backend-completion marker.

## v1.11.0 — command line carries every plug-in stage, Linux only, 2 January 2027

The plug-in's processing code is unchanged from 1.10.0 (version number only). No host has been run with 1.11.0.
- **Build and tests:** Linux x86_64 (GCC), OpenCL and CPU, OpenEXR linked. CTest 5/5; `cli_signal_prep` now renders 17 stage groups and requires each to change the picture and the GPU to agree with the CPU within one 10-bit code. `test_v170_pipeline.py` and `test_v180_pipeline.py` pass.
- **Against 1.10.0:** real 10-bit DPX film frames (720x546, overscanned), default options and Pick Neutral with Exact Source Luminance: the 1.11.0 output is bit-identical to the packaged 1.10.0 command on CPU and on OpenCL.
- **New stages, CPU against OpenCL (AMD Radeon 680M):** 23 option groups on the same frames: tone trims, Dye / Colour Recovery, given black and white, second neutral pick, legacy density curve, two-point recovery (values and picks), global, fade correction, per channel with Preserve Luminance, mixer, darken / lighten, replace, remove, presets, every diagnostic view, Match One Colour with Protect Colour and its coverage. Largest difference: one 10-bit code.
- **Saved balance:** a render with `--load-balance` is bit-identical to the render that wrote it with `--save-balance`.
- Not run for 1.11.0: CUDA, Metal, Windows, macOS, and any OFX host. On those the new stages are code-compatible only: the GPU backends receive them through the same kernel parameters the plug-in fills.

## v1.10.0 — offline checks on Windows, macOS and Linux, 1 January 2027

Synthetic pictures only. No host has shown a picture changed by 1.10.0 yet: the plug-in's own code differs from 1.9.1 only in its version number and its OpenCL program.
- **Builds:** Windows 11 (MSVC 19.44, CUDA 13.1.115), macOS 27.2 (universal, runs on macOS 13 or later) and an Ubuntu 24.04 container (GCC 13, CUDA 12.9.86), each with OpenCL or Metal and with OpenEXR 3.3.5 linked statically. CTest 5/5 on each. On Windows `gpu_backends` shows CUDA and OpenCL match the CPU on an RTX 3090. On Linux `test_v170_pipeline.py` and `test_v180_pipeline.py` pass, the plug-in imports no `St10filesystem` symbols and neither binary links `libcudart`.
- **Plug-in OpenCL program against 1.9.1:** 440 random settings covering all 11 presets, run directly on an AMD Radeon 680M through both the AMD and the Mesa (rusticl) drivers. Every output is bit-identical to the 1.9.1 program.
- **Plug-in loading:** the bundle loads and reports version 1.10 on all three systems. Phoenix Finish 2026.4.007 on Windows lists it, adds it to a clip and exports with it at its default settings, which leave the picture unchanged.
- **Command line:** the packaged command on synthetic faded 10-bit DPX and half-float EXR: CUDA, OpenCL and CPU on an RTX 3090 (Windows), Metal, OpenCL and CPU on an Apple M5 Pro, OpenCL and CPU on an AMD Radeon 680M (Linux). Every backend agrees with the CPU within one 10-bit code for DPX and 5e-7 for EXR. `auto` chose CUDA, Metal and OpenCL. Asking for CUDA without an NVIDIA card stops with exit status 3.
- Not run for 1.10.0: the Linux command line on CUDA (built only), Intel Macs, and Resolve.

## v1.9.1 — offline checks and Linux and Windows Resolve, 2 December 2026

Offline checks and live host runs are listed separately below.
- Checked on macOS (Apple Silicon M5 Pro): `test_density_solver`, `test_reference_match`, `test_reel_memory`, `test_save_cube` (4/4), `test_v170_pipeline.py`, `test_v180_pipeline.py`, and the CPU, Metal-host and OpenCL 1.2 syntax checks all pass. GPU kernels are unchanged from 1.9.0.
- Offline solver replay on `OBSESSION_TLR.mov` (ProRes 2048×1556, BT.709 limited range → full-range RGB): on title frames 1464 and 1488, the brightest band (title text) went from R−G −0.140 / −0.127 to −0.044 / −0.037. Frame 1392, which has no title, is unchanged.
- Metal kernel, run directly (not in a host): the embedded `kernelSourceMetal` compiled with fast math on an Apple M5 Pro and was fed the 1.9.1 Auto Balance solve for *Obsession* frames 1392, 1464 and 1488. It matches the CPU balance stage to within 1.8e-7 (max abs). On the GPU output the title band's R−G is −0.044 / −0.037, the same as the CPU result.
- **Linux, DaVinci Resolve Studio 21.2.0.6, native CUDA (host-tested, 2 December 2026):** Ubuntu 24.04 workstation, NVIDIA RTX 3090. Built `ccc0be0` natively with CUDA 13.4.92 and OpenCL, Release, default logging off (`FadedBalancerPro.ofx` SHA-256 `b55b3cc7242a99c893a3e9d016982c640c4e0105f5e4206a5e48212fcb206b9b`).
  - CTest 5/5, including `gpu_backends`: CUDA sm_86 and OpenCL both match the CPU. `nm -D -u` shows no `St10filesystem` symbols, and `libcudart` is not linked dynamically.
  - Installed with the tarball's `install.sh`; About shows v1.9.1. 503/503 renders went through `processImagesCUDA`, with 0 CPU fallbacks, 0 errors and no crash.
  - *Obsession* title, trailer frames 1464/1488: the delivered title reads about RGB (0.81, 0.82, 0.83), R−G −0.009 / −0.012. 1.9.0 gave about −0.14.
  - *Breathless* control left untouched (mean drift ≤ 0.0004). *Counterattack* balanced: two-channel fade, 95% confidence.
  - Reel memory across 4 *Obsession* shots: shot 4 used the reel plus shot balance from 3 saved shots.
  - Match One Colour (Skin: light) passed. Match Whole Frame with a still in a folder named `AMIA 2026 Café` matched 11/12 hue sectors and held 1 back, with the new status text.
  - Export LUT overwrote the same `.CUBE` three times: 35,937 rows with dot decimals, no leftover temp file.
  - Save → close → reload kept every setting. Deliver rendered 374 frames of 1920×1080 ProRes 422 HQ, checked with ffprobe.
  - Not host-tested on Linux: OpenCL (unit test only, because Resolve chose CUDA), the CPU fallback, and Pick in viewer (no OpenGL in that build).
  - Known issue: while the zenity file dialog is open, GNOME may say Resolve is not responding; clicking Wait is safe. See [INSTALL_LINUX.md](INSTALL_LINUX.md).
- **Windows, DaVinci Resolve Studio 21.1.2.10, CUDA (host-tested, 2 December 2026):** Windows 11 workstation, NVIDIA RTX 4500 Ada, driver 597.16. Built `ccc0be0` with MSVC and CUDA 13.1.115, Release, default logging off (`FadedBalancerPro.ofx` SHA-256 `eccab1dd7c2621d654081343d3530d68df41e023dbde94831a21b5cb4ba3e62a`; installer `FadedBalancerPro-1.9.1-win64.exe` `497d28bd834278744aa15509ef48ce297241c52c7027c419d59ca8823a3cadb0`).
  - CTest 5/5. `gpu_backends` shows CUDA and OpenCL match the CPU reference.
  - The plug-in links no CUDA runtime DLLs and loads `OpenCL.dll` only on demand. The silent install exited 0.
  - About shows v1.9.1. 847 renders went through CUDA, with 0 CPU fallbacks and 0 errors.
  - *Obsession* title: the brightest title pixels have R−G about −0.04 (1.9.0: −0.140). The *Breathless* control was left untouched; *Ben* and *Counterattack* were balanced.
  - Reel memory used the shot plus the reel across 4 shots. Match One Colour auto-detected Skin: light.
  - Match Whole Frame showed the new "held back" status (11/12 matched, 2 held back). Export LUT overwrote the same file twice with identical, dot-decimal output.
  - Save → close → reload kept all 9 node states byte-identical. Deliver rendered 691 frames of 2048×1556 ProRes 4444, all on CUDA.
  - Not host-tested on Windows 1.9.1: Resolve on OpenCL (AMD Radeon RX 580 workstation was not run for 1.9.1; OpenCL kernel is unchanged from 1.9.0 and verified via `gpu_backends`).
- Not host-tested for 1.9.1: Resolve on macOS (direct Metal kernel check passed; Metal kernel unchanged from 1.9.0), Resolve on OpenCL, Nuke, Natron, Baselight and Flame.

## v1.9.0 release candidate — cross-platform Resolve, dark/skewed-tone solver fix, and packaging, 30 November 2026

- **Solver fixes (`src/FadedBalancerDensitySolver.h`, `tests/test_density_solver.cpp`):**
  - Replaced single-pass border cropping in `gatherFrameSamples()` with a 2-pass active picture box so 4:3 scans with faded film-base letterbox bars inside 16:9 pillarboxed timelines do not leak bar pixels into the density solver.
  - Added skewed-tone range-normalized spine (`(D - q01)/(q99 - q01)`) and equal-tone ladder/refinement slicing for strongly dark-dominant (`gSkew > 0.68`) and bright-dominant (`gSkew < 0.32`) shots. On single-shot `Auto Balance` (blank `Reel`, no `Pick Neutral`), *Obsession* dark night exterior (`03_obsession_darknight.mov`) moved from highlight-crushing green (`tone.white = 0.758`, doorway `RGB 0.234, 0.411, 0.301`) to clean neutral highlights (`tone.white = 0.200`, warm tungsten doorway and blue night sky), and *Obsession* restaurant (`02_obsession_bujold.mov`) moved from cool/cyan blouse (`0.32, 0.58, 0.55` pre-crop; `0.546, 0.608, 0.612` post-crop) to neutral white (`0.608, 0.608, 0.611`) with warm skin tones.
  - Multi-subject archival edge-case sweep across 20+ real film sources (*Ben*, *Unman, Wittering and Zigo*, *Reptilicus*, *Juggernaut*, *Counterattack/反击*, *Point Blank*, *Audi*, *The Evictors*, *Candy Candy* 16mm overscan, *Obsession*, *Miss Universo* 16mm, all 11 cropped preset examples, plus balanced controls *Breathless* 1983, *Wake in Fright*, *Obsession* balanced, *Kes*, *Holy Cow*, *Jerry*, *Mountain Range*, *Ksiezna*, *Tinterillo*) caught and fixed three additional edge cases:
    1. **Single-channel zero-clipped pixels (`minC <= 0.002f`):** excluded in `gatherFrameSamples()` so cyan/blue overscan soundtrack borders or clipped shadows do not spike `-log10(eps) ≈ 4.0` and falsely trigger the red-dominant lighting guard (*Candy Candy* 16mm overscan).
    2. **Dark-shot highlight extrapolation (`toneFromLadder`):** when `g[0] > 0.20` with a faded dye below green, extend the bright knot to `g = 0.05` along the measured positive dye slope instead of holding a large constant offset above `g[0]`, eliminating green-crushed headlights/sirens/highlights (*Ben* night police car `postRG(H)` `-0.39` → `+0.01`, *Counterattack* `fanji_6000s` `-0.21` → `+0.02`).
    3. **Post-refinement healthy-print / midtone-belly guard (`solveOpticalDensity`):** after grey-pixel refinement, fail closed in Auto when neither non-anchor channel shows genuine dye-slope divergence nor a consistent same-sign white/black base stain, stopping healthy warm portraits or coloured walls from being shifted (*Breathless* 1983, *Wake in Fright*, *Obsession* balanced, *The Evictors* all left untouched while *Miss Universo* 16mm, *Point Blank*, *Audi*, and all 11 preset examples continue solving cleanly).
  - All regression unit tests (`test_density_solver`, `test_reference_match`, `test_reel_memory`, `test_v170_pipeline.py`, `test_v180_pipeline.py`) pass.
- **Linux Resolve ABI fix (`src/FadedBalancerFileDialog.cpp`, `src/FadedBalancerReferenceStill.cpp`, `src/FadedBalancerReelMemory.h`):**
  - Removed all `std::filesystem` usage from runtime plug-in translation units after live Linux Resolve Studio 21.2.0.6 testing hit a `SIGSEGV` inside Resolve's bundled `/opt/resolve/libs/libProResRAW.so` during `Export LUT`.
  - Verified zero `St10filesystem` undefined symbols on Linux (`b4c3e2bb29d14f7bf732f237c43607765682c3e1bdf821965c5c7fc3b536f8c6` from HEAD `cf3f0a8`) and confirmed the Linux plug-in must not import `std::filesystem` (check locally after the build with `nm -D -u` on the `.ofx`).
  - **Linux DaVinci Resolve Studio 21.2.0.6 (Ubuntu 24.04, NVIDIA GeForce RTX 3090 X11, local `g++` CPU fallback path):** Built commit `9ac9c28` natively on Ubuntu 24.04 (`g++ -O2 -std=c++17`, isolated test ID `com.fabiocolor.FadedBalancerProV19Test`, SHA-256 `fa9d774e12bea1276e3861b58936d712e477cbadf9ebea032a1e43c9fadbfe3d`; the Ubuntu 24.04 workstation has no `nvcc`/`cmake`/OpenCL headers installed, so the binary exercises the `UX-05` CPU fallback path under Resolve's CUDA GPU pipeline with zero crashes across `234` completed renders). Passed `4/4` native C++ unit tests (`test_density_solver`, `test_reference_match`, `test_reel_memory`, `test_save_cube`), confirmed zero `St10filesystem` undefined symbols (`nm -D -u`), and recorded `resolve-linux.mp4` (`1920×1080`, `112.9 s`): 4-clip live `Auto Balance` + Before/After split wipe (*Ben* night police car, *Counterattack/反击* 1976, *Obsession* Bujold, and balanced control *Breathless* 1983 untouched), Undo/Redo, Unicode `Match Whole Frame` (`AMIA 2026 Café/Ref Still 1.png` → `Unaligned gamut guide active`), double atomic `Export LUT` overwrite (`AMIA 2026 Café/Linux Grade 1.CUBE`, `35,939` dot-decimal lines, zero `std::filesystem` crash), Project Save → Close → Reload, and 48-frame Deliver Render Queue ProRes 422 HQ export (`Complete`, `11.04 s`, `ffprobe` verified `1920×1080` `48` frames). A native Linux CUDA build (`nvcc`) remains outstanding once CUDA Toolkit is installed on a Linux build host.
- **Windows DaVinci Resolve Studio 21.1.2.10 (CUDA, the Windows 11 RTX 4500 Ada workstation, RTX 4500 Ada) & Production Release Packaging (1 Dec 2026):**
  - Built production-ID Windows v1.9.0 release assets from commit `443ca11` locally on the Windows 11 RTX 4500 Ada workstation (`.\build_unified.ps1 -NoInstall`, MSVC 19.44 + CUDA 13.1 `-arch=all-major` + static `cudart` + delay-loaded `OpenCL.dll` + verified `ENABLE_LOGGING_BY_DEFAULT=OFF` in `CMakeCache.txt`):
    - `FadedBalancerPro.ofx` (`com.fabiocolor.FadedBalancer` v1.9, SHA-256 `e0363f192503ee482f9c7d6c8ad7945bcb52e9af9ac52893a0f6f7a21f6330ae`) + sidecar `FadedBalancerOpenCL.cl` (`41,019` bytes), `dumpbin /dependents` confirmed zero `cudart*.dll` and delay-loaded `OpenCL.dll`.
    - `5/5` CTest passed (`density_solver`, `reference_match`, `reel_memory`, `save_cube`, `gpu_backends` CUDA + OpenCL + CPU exact parity on RTX 4500 Ada in `2.70 s`).
    - Inno Setup 6.7.3 compiled `FadedBalancerPro-1.9.0-win64.exe` (`2,710,138` bytes, SHA-256 `1cffab957a5b7a16c68b0ceeb5139733ce351f6a7145721fb4fa186502d7ba81`) cleanly in `1.30 s`.
    - Verified the exact production bundle on an AMD-only Windows 10 Radeon RX 580 workstation (Windows 10, Radeon RX 580 `Ellesmere`, `0` `cudart*.dll` in `System32`): `LoadLibraryW` loaded cleanly from a Unicode path (`AMIA 2026 Café`), exported `com.fabiocolor.FadedBalancer` v1.9, created no default `ofxTestLog.txt` (`ENABLE_LOGGING_BY_DEFAULT=OFF` confirmed at runtime), and AMD's OpenCL 1.2 compiler compiled `FadedBalancerOpenCL.cl` (`FadedBalancerKernel`) cleanly on both `Ellesmere` devices.
  - Built commit `98beac5` locally on the Windows 11 RTX 4500 Ada workstation (MSVC 17 2022 + CUDA 13.1, isolated test ID `com.fabiocolor.FadedBalancerProV19Test`, SHA-256 `e142d0ebe83731fea5319b292d56855fc48256d4b3d368aad5000a7c38fafe4c`, `5/5` CTest passed: `density_solver`, `reference_match`, `reel_memory`, `save_cube` native Windows Unicode `.CUBE` overwrite, and `gpu_backends` CUDA + OpenCL + CPU parity on RTX 4500 Ada) and recorded the AMIA 2026 UX stress walkthrough (`resolve-windows-ux-stress.mp4`, `491/491` `processImagesCUDA` renders, `0` CPU fallbacks, `0` errors): odd resolution `1921×1081` single-frame still in Unicode folder `AMIA 2026 Café`, ProRes 4444 RGBA alpha passthrough, interlaced 720×576 PAL TFF (`64:45` PAR), ultra-short 3-frame clip, multiple stacked instances on one clip, Undo/Redo, Unicode `Choose Still...` + `Match Whole Frame`, double `Export LUT` overwrite to `AMIA Grade 1.CUBE` (`35,939` dot-decimal lines), Save → Close → Reload persistence, and Deliver Render Queue export (`Complete`, `2.84 s`). Full AMIA 2026 UX issue log in [UX_ISSUES_AMIA_2026.md](UX_ISSUES_AMIA_2026.md).
  - Built commit `aee9e21` locally on the Windows 11 RTX 4500 Ada workstation (SHA-256 `3d12fd08972565ac5a6dfadc40291c4f5aaee661a1319ccf86cbac455e72625d`, `3/3` CTest passed) and recorded the 6-clip archival edge-case walkthrough (`resolve-windows-edgecases.mp4`, `88/88` `processImagesCUDA` renders, `0` CPU fallbacks, `0` errors): *Ben* night police car, *Counterattack/反击* 1976, *Obsession* Bujold, plus three balanced controls left untouched (*Point Blank*, *Breathless* 1983, *Wake in Fright*).
  - Nuke 17.0v3 on the Windows 11 RTX 4500 Ada workstation reported no active RLM/login license (`ENT_STATUS_RLM_LICENSE_NOPRODUCT`) and was skipped without touching licenses.
  - On 30 Nov a GitHub-hosted Windows runner (run `46461360668`, commit `cf3f0a8`, `windows-2022`, CUDA 12.6.3) built and unit-tested (`density_solver`, `reference_match`, `reel_memory`) the plug-and-play Win64 package (`FadedBalancerPro-1.9.0-win64.zip`, `FadedBalancerPro-ofx-bundle-win64.zip`, `FadedBalancerPro.ofx` SHA-256 `4e6d981e7ef00f29e6c586ac7da814f4caf64b9b6f13e3d45bce831d81345a07`) with static `cudart` and delay-loaded `OpenCL.dll`. Confirmed `LoadLibraryW` + `OfxGetNumberOfPlugins`/`OfxGetPlugin` load cleanly on an AMD-only Windows 10 Radeon RX 580 workstation (zero `cudart*.dll` installed). That workflow has been removed; future Windows releases are built locally by Fabio.
- **macOS Universal (`arm64` + `x86_64`, Metal + OpenCL + CPU) — Apple M5 Pro, macOS 27.2.1 (1 Dec 2026):**
  - Built production-ID Universal (`x86_64` + `arm64`) release assets locally from commit `0ab88b0` (`./build_unified_macos.sh --clean --no-install`, AppleClang 21.0, Metal + OpenCL + CPU, verified `ENABLE_LOGGING_BY_DEFAULT:BOOL=OFF` in `CMakeCache.txt`):
    - `FadedBalancerPro.ofx` (`2,157,720` bytes, `lipo -info`: `x86_64 arm64`, ad-hoc linker-signed, SHA-256 `43a870aa0e1e15d395033941d6b51472657305e946e647e6268dd5b2cf58c9bb`) + `Contents/Resources/FadedBalancerOpenCL.cl` (`40,027` bytes).
    - `4/4` macOS CTest passed (`density_solver`, `reference_match`, `reel_memory`, `save_cube`), plus `dlopen()` confirmed `com.fabiocolor.FadedBalancer` v1.9 and zero default `ofxTestLog.txt` created.
    - Built combined Install/Uninstall `.pkg` (`./packaging/macos/create_combined_pkg.sh 1.9.0`): `FadedBalancerPro-1.9.0-mac.pkg` (`824K`, SHA-256 `1d4987554da383301b267b67a7737961ad96fd94c13a80516a49ac6d2ae0941a`) + `FadedBalancerPro-1.9.0-macos.zip` + `FadedBalancerPro-ofx-bundle-macos.zip`.
  - **Live DaVinci Resolve Studio 21.1.1.10 Metal pass (Apple M5 Pro):** Built isolated test bundle (`com.fabiocolor.FadedBalancerProV19Test`, SHA-256 `f3515e88c9645f1d75955a358666ff8a0967249ee3c1c5d4c0d7ed00cbafb248`), ran 4-clip timeline (*Ben*, *Obsession* Bujold, balanced control *Breathless* 1983, and odd-resolution `1921×1081` still in Unicode folder `AMIA 2026 Café`):
    - **`704` `processImagesMetal` calls, `0` CPU fallbacks, `0` errors.**
    - `Auto Balance` restored all 3 faded clips (`Balanced using shot.`) and left *Breathless* untouched (`Source already balanced.`).
    - Unicode `Match Whole Frame` (`AMIA 2026 Café/Ref Still 1.png` → `Unaligned gamut guide active: 8/12 hue sectors matched`) + double atomic `Export LUT` overwrite (`AMIA 2026 Café/macOS Grade 1.CUBE`, `35,939` dot-decimal lines, `mtime` updated cleanly on 2nd export).
    - Project Save → Close → Reload (`True`) + full 192-frame Deliver Render Queue ProRes 422 HQ export (`Complete`, `1.68 s`), decoded frames visually verified (zero Metal stride shearing on `1921×1081`).

## DustBuster+ picture comparison with Resolve, 29 November 2026

The saved Resolve Studio 21.1.2.10 Windows Fusion CPU delivery of the *Obsession* title shot provided the visual benchmark (decoded matched frame `78e9195dfeb9cc726f13937b3ef21e8d`). DustBuster+ 15.0.37 on Windows independently balanced the same source and fitted the same colour reference on CPU at 75% Whole-Frame Strength. The DustBuster input was decoded directly from the original JPEG into a 10-bit RGB DPX. Resolve sampled eight frames of its repeated still and DustBuster sampled the parked frame.

After aligning the Resolve delivery to the source raster, the mean absolute difference per RGB channel in the central picture area was 0.98 on a 0–255 scale. Mean CIEDE2000 was 0.86 using the same Rec.709-to-sRGB viewing transform for both images. The earlier DustBuster browser previews had inherited a linear-light tag on display-encoded pixels, which made them look washed out.

The revised test build restores neutral dye gain and gamma when DustBuster returns missing values as all-zero triples. All three ungraded 2048 × 1556 DPX frames passed through exactly at 10-bit precision. The two-range project from the marker test below reopened with both reference paths offline and reproduced all three original frame hashes after clearing the previous renders and cache. The Windows binary SHA-256 was `8715385b5c7d009c6aa21a315769072a4c00286d992b95b4d542543d864b21f9`.

On a separate *Obsession* shot with an aligned, independently balanced transfer exported from Resolve, the automatic fit reduced the centre frame's mean absolute RGB error from 29.2 to 22.7 levels out of 255. A neutral pick on the coat followed by a refit yielded 22.4. The coat and trees retained a visible magenta cast across all three sampled frames.

## DustBuster+ shot ranges, 29 November 2026

DIAMANT-Film DustBuster+ 15.0.37 on Windows rendered the project-owned balance and whole-frame reference match on CPU. The final candidate used the test identifier `com.fabiocolor.FadedBalancerPanelStudy`. Its Windows binary SHA-256 was `7c9af752183c01416cb66bcb9bea5d0f66954ecb2b23510862d84eac8b6bdb5e`.

| Native test | Result |
|---|---|
| Add a CUT at frame 2 of one continuous three-frame DPX sequence | The original filter still covered frames 1–3. **Change Filter Range → Split on Cuts** created ranges 1–1 and 2–3. |
| Identical source on all three frames, same balance, different reference on either side | The saved project contained two different fitted curves. Frame 1 decoded to `b5e0eb084b16f6acf014fcda921ab427`. Frames 2 and 3 both decoded to `fb1259b9a81acc8a24f41676f3fa8300`. With reference matching disabled all three decoded to `02e4fec78a065953ad608d6206902817`. |
| Restart and run Render All with both reference paths offline | The previous outputs and render cache were moved out of the project while closed. All three newly rendered DPXs reproduced their respective decoded pixel hashes, including on the final build. |
| Replace frames 2–3 with a different film shot and fit both ranges to the same reference | The two parked frames produced different balances and different reference curves. The right range decoded to `f03e9efb418eae15f888897c94d6d7e6`. A centre neutral pick changed only that range. Running Auto Balance again and refitting restored its original pixels. |

The check covers current-frame balance, the numeric neutral pick, whole-frame match, range isolation and offline project rendering on this host. It does not qualify the single-colour preset workflow, other DIAMANT versions, or a DustBuster GPU delivery. [Operator steps](QUICK_START_TUTORIAL.md#dustbuster-15037-on-a-continuous-reel)

## Earlier simplified 1.9 panel, 29 November 2026

The Windows candidate used a separate test identifier and display name, Faded Balancer Panel Study. The final test binary's SHA-256 was `e998fd14dd84a6533571f59cb142a434a0da2dc8e6ad651325b23f405e3fe79e`. The preceding build had the same Resolve and Phoenix paths and exposed the two status parameters as label strings in DIAMANT.

| Host | Evidence on this build |
|---|---|
| Resolve Studio 21.1.2.10, Windows, Fusion page | Auto Balance used eight available frames. Matching the colour copy reported an aligned fit with 11 of 12 hue sectors. The 1920×1080 delivery differed from bypass. The saved project reopened with the same curve and decoded output. Before / After produced a separate wipe render. On a fresh effect with the Fusion page active, a current-frame solve, centre neutral pick, reset and save completed. The delivery log reported CPU processing. |
| Phoenix Finish 2025.4.004, Windows | Phoenix described both OFX contexts and instantiated the plug-in. The native CLI reloaded a saved whole-frame fit and exported a 10-bit DPX. Decoded frame hashes differed for the source, saved match and affected-colour mask. The fit was calculated with the production matching routine before loading it into the composition. Interactive analysis, neutral picking, still browsing and status redraw require a GUI test. |
| DIAMANT-Film DustBuster+ 15.0.37, Windows | **Failed grade persistence.** The native inspector ran Auto Balance on a three-frame DPX fixture. Analysis detected a two-channel fade with 80% confidence. Both status rows appeared with the revised descriptors but their values stayed blank. The inspector accepted a reference path and ran Match Whole Frame. Checking Use Reference Match manually and switching between the faded and graded reference images produced identical decoded frames. In the saved project, the reference path and operator-set switch survived, the hue curve was empty, and tone rows and matching offsets had their defaults. |

On the Windows 11 RTX 4500 Ada workstation, a fresh Resolve project using the final binary produced the same 1920×1080 decoded match as the preceding build (`78e9195dfeb9cc726f13937b3ef21e8d`). The final Phoenix source and saved-match decoded frame hashes were `f8092ffa7c55018f953608cdd7aaee02` and `c455f2cc3608b41f0c873fa3faede240`.

In DustBuster+, small rounding differences between the input and exported DPX initially gave different checksums. The donor-swap control produced the same checksum on all three frames for both references (`1d883683226fcd31a7380694e3c3f992`). A separate diagnostic build advertised the legacy OFX permission for the plug-in to write parameters. DustBuster+ accepted the descriptor, but its renderer still read an empty hue curve and zero offsets. This prevents release of the one-click workflow for 15.0.37.

The Resolve action time and the page matter for automation. A static Fusion edit with an undefined time previously requested frame −2,000,000,000. The candidate declines out-of-range requests. A scripted pick issued directly after a delivery also stalled. The pick completed with the Fusion page active and a valid playhead time.

The universal macOS bundle built locally. The pipeline contracts and both CTest targets passed. The Apple Metal compiler built the embedded production kernel, Clang accepted the OpenCL 1.2 source, and NVIDIA nvcc compiled the CUDA kernel to PTX. These compilation checks do not qualify a GPU host render.

### Full-reference study

Six film shots from three titles were tested from both Auto Balance and an already graded starting point, with eight donors and three chart/grayscale controls. The 396 renders used the production CPU fit and pixel transform at 0%, 35%, 75% and 100% strength. At 75%, the exact colour frame improved mean CIELAB a*b* error from 9.48 to 8.84 on the six Auto Balance starts. An unrelated chart worsened all six. Desaturating a chart and supplying the original colour chart reduced error from 17.35 to 3.01. A painting applied to grayscale found zero common hue sectors and still produced a tint through the palette fallback. An earlier Auto Balance pass was baked into the input proxies. These results measure the reference stage on the selected stills.

## Installed-host results for 1.7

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

## 1.9 release candidate

Natron 2.5.0 on macOS 27.0.1 loaded the Intel slice through Rosetta. The GUI accepted clicks in both source and reference panels and saved the selected pair. Its saved project reopened and rendered the jacket correction. The CPU renderer exercised two separate PNG references, a protected colour, whole-frame matching, a connected and subsequently disconnected reference, and zero reference mix. Three moving fixture frames reopened identically with the donor still offline. A saved custom JSON preset restored its patch action, target RGB and enabled frame match.

Direct Metal and OpenCL kernels ran on an Apple M5 Pro. CUDA passed Clang host/device syntax checks using NVIDIA 12.4 headers. Native CUDA execution and qualification of this candidate in Resolve, Nuke, Phoenix and DIAMANT remain open. The Mac's NatronRenderer occasionally faulted during Python teardown after the completed renders, including runs of the preceding build. The saved pixels, project reloads and GUI interactions were verified independently of process exit status.

### Tone balance and Balance page (working tree, 22 November 2026)

Host-tested: Natron 2.5.0 NatronRenderer (CPU render path, Intel slice through Rosetta) on macOS 27 with a test build (`PLUGIN_IDENTIFIER_OVERRIDE=com.fabiocolor.FadedBalancerSubjectTest`). Balance and Expert appeared as two pages with every parameter parented. **Balance** filled the tone values and left Neutral black & white off. On a 30-frame Reptilicus fixture made of ten graded-reference frames, Auto kept the shot's own solve on a normal frame (difference 1.1) and switched to the whole clip on the fire and bridge frames (differences 35.7 and 35.6 against a typical 3.3). Clips shorter than 24 frames reported the clip check as unavailable and used the shot. A 2048×1556 Obsession frame rendered with finite output. In the brightest areas red grain rose from 0.009 to 0.019 (high-pass standard deviation) with the colour stretch limit at 3, and to 0.025 with the limit off; luma grain rose from 0.0105 to 0.0126.

Code-compatible only: the production Metal and OpenCL sources compiled at run time on an Apple M5 Pro, and `applyToneBalance` matched the CPU on 8,190 densities × 3 settings (Metal within 2.4e-7, OpenCL exact). The full pipeline kernels were not executed. CUDA: no toolkit on this Mac. A Clang device-side syntax pass with stand-in headers accepted the changed code; native CUDA compilation and execution remain open, as do Resolve, Nuke, Phoenix and DIAMANT. Resolve's handling of the single-list layout (nested collapsed groups) is untested.

Offline scoring with the repository solver and CPU stage against graded references (Obsession 9 frames, Reptilicus 10; CIELAB a*b* distance from the grade, shadows / mids / highlights):

- reel-pooled: 4.9 / 5.1 / 5.5, no frame above 8;
- single frame: 8.5 / 7.2 / 6.5.

Across 17 known neutral objects in 9 test shots (shot-pooled), average leftover chroma was 4.1 and the worst 9.4.

### Shared reel memory (working tree, 23 November 2026)

Host-tested: Natron 2.5.0 NatronRenderer (CPU path) on macOS 27 with the same test identifier. Ten separate plug-in instances on the 30-frame Reptilicus fixture shared one Reel through the store. The first three shots fell back to the whole-clip check and reported "peer check needs 3". From the fourth shot on, Auto checked each shot against the saved shots: normal shots kept their own solve (differences 3.8–8.4 against a typical 2.3–3.2, limit 15), and the fire and bridge shots switched to the reel balance (35.2 and 34.6 against a typical 3.3 and 3.6). **Whole reel/clip** pooled the 8 saved shots, a second Reel name started empty, and the reel files appeared in `~/Library/Application Support/FadedBalancer/reels/` (removed after the test). Unit test `test_reel_memory` covers the file round trip, corrupt and truncated files, replacement of the same shot, the 400-shot cap, the odd-one-out decision on synthetic prints, fewer than 3 peers, two threads saving to one reel, and clearing.

Resolve and Windows `%APPDATA%` storage were tested on 23 November (next section). Not tested: several host processes writing one reel at the same time (last writer wins per save; each save re-reads the file first).

### Windows build and DaVinci Resolve (working tree, 23 November 2026)

Host-tested: DaVinci Resolve Studio 21.0.4.5 on Windows 11 (Windows 11, RTX 3090, NVIDIA driver 32.0.16.1088), test bundle `FadedBalancerProTest` built there with Visual Studio Build Tools 2022 and CUDA 13.3. Resolve rendered the plug-in through the CUDA path. `ctest` passed `reference_match`, `reel_memory` and `gpu_backends`: the CUDA and OpenCL production kernels ran on the RTX 3090 with CPU-reference parity, and with the tone balance on, CUDA and OpenCL agreed and the stage acted.

The Windows build exposed and fixed three portability faults: a lambda-captured local `constexpr` array size that MSVC rejects (now `static constexpr`), a stale `applyReferenceMatch` call in `tests/test_gpu_backends.cu`, and the `FB_MATCH_CODE(...)` variadic macro, which NVIDIA's OpenCL compiler rejects. The generated OpenCL program now carries the shared math without that wrapper.

Resolve gives every timeline shot its own instance, the same reported frame range (0–1,440,000) and the same local time (86400). Two fixes followed: in Resolve the whole-clip check is skipped (the clip is the shot), and a reel entry is matched to an earlier one only when the clip range matches, the analysis windows are centred on each other and the 10/25/50/75/90 % density profile of every channel agrees within 0.045. On Resolve's own reel file, different shots differed by at least 0.083 and resampling one shot by at most about 0.05. On a 10-shot Reptilicus reel balanced shot by shot, all 10 shots were saved, normal shots kept their own solve (differences 1.9–9.2 against a typical 2.2–3.0), the fire and bridge shots switched to the reel balance (35.7 and 34.8), and re-balancing a shot replaced its own entry. The Balance page's Auto balance block fits Resolve's default Settings panel at 1920×1080; Target matching needs a scroll; Expert controls appears as one collapsed group whose nested groups open normally. Resolve's eyedropper writes the source colour into Neutral pick 1, which is what the picks expect.

Resolve's main window did not paint on the Windows console display (a Parsec virtual display); the test ran inside a remote desktop session. Not tested: Resolve on macOS, Nuke, Phoenix, DIAMANT.

### Resolve scene-cut workflow (working tree, 23 November 2026)

Host-tested on the same Resolve venue with the full Reptilicus trailer (2,941 frames, ProRes 2048×1556): Resolve's scene cut detection made 48 shots; the test bundle was pasted and balanced shot by shot in timeline order on one Reel. In this workflow Resolve passes each shot its **source** frame numbers, and the plug-in can fetch frames beyond the edit points. Two of 46 logged shots read frames from the neighbouring shot (shot 3 read 139, 115 and 79 from shot 2; shot 17 read 1317 from shot 16), and most shots read a single frame because the cut check stopped early on the grainy print. Fifteen shots switched to the reel balance. Against Fabio's grade on the 10 reference frames (8-bit H.264 renders; bypass renders differ from the source by 0.3–0.4) the scene-cut result scored 9.3 / 7.2 / 8.3 (shadows / mids / highs) against 6.4 / 5.5 / 5.0 for the offline reel solve and 12.6 / 8.5 / 6.0 for offline single frames. The largest error is frame 1180 (shot 13), whose own solve was kept at a difference of 14.8, just under the limit of 15 (37.7 in the shadows). A whole-frame reference match with the graded frame 1360 as the still ran and rendered, but moved shadows from 4.1 to 7.9 while highlights improved from 13.0 to 11.8.

### Shot + reel blend (working tree, 23 November 2026, after council review)

Changes: once a Reel holds 3 or more other shots, Auto solves the shot's samples together with the pooled reel at equal weight ("Reel + shot balance"); an odd-one-out shot still takes the reel alone, a shot with neutral picks keeps its own solve. In hosts where the clip is the shot (Resolve), shot analysis walks forward only from the playhead in 4-frame steps (sample every 12 frames, up to 8) and never reads backward. Offline replay on the 48 scene-cut shots (repo solver, half-resolution analysis frames) against Fabio's grade: shot from its first frame 14.4 / 11.2 / 10.3; shot from 5 inside frames 9.7 / 7.4 / 6.1; reel pooled from first frames 7.1 / 4.6 / 5.0; reel from 5 frames per shot 7.6 / 5.1 / 4.4; shot + reel equal weight 6.7 / 5.3 / 5.0. Host-tested in Resolve Studio 21.0.4.5 (Windows, CUDA), same project, 48 shots balanced in timeline order: 28 shots took the blend, 17 the reel, 3 (no peers yet) their own solve; one short shot read past its cut. Score on the 10 reference frames: **7.5 / 5.0 / 5.7** (before: 9.3 / 7.2 / 8.3; offline whole-reel 6.4 / 5.5 / 5.0). Frame 1180 went from 37.7 to 8.5 in the shadows; 30 shots still read a single frame because the cut check stops early on this print.

### Shot sampling by density profile, and Natron whole-clip comparison (working tree, 23 November 2026)

Change: shot membership is judged by colour content instead of a luma-histogram/tile test. Each frame is summarised by the 10/25/50/75/90 % density levels of every dye record from about 4,096 point samples; a frame joins the shot while it stays within 0.06 D (mean of the 15 levels) of the median profile of the frames already accepted, a one-off change is skipped, and only a change that persists into the next step ends the shot. Resolve walks forward in 4-frame steps (sample every 12, up to 8); whole-reel hosts expand ±12/36/72 frames with the same test. On the 48-shot Reptilicus trailer, the old test stopped inside 37 shots (30 kept a single frame); about half of those stops were real cuts that Resolve's scene detection had merged (frames 1031, 1143, 1283, 2006, 2053, 2209, 2608, 2771), the rest grain, camera moves, titles and flashes.

Offline replay of the per-shot Resolve workflow in timeline order with the plug-in's own reel memory (`checkAgainstReel`, equal-weight blend, odd-one-out), half-resolution analysis, scored against Fabio's grade on the 10 reference frames (shadows / mids / highs): the logged frames of the Resolve run 7.0 / 5.1 / 5.5 (Resolve itself measured 7.5 / 5.0 / 5.7); new sampling 6.6 / 4.8 / 5.4 (better on 8 of 10 frames; frame 820 worse in mids and highs); no cut check, 8 frames read across cuts 7.2 / 5.2 / 5.1; 5 frames inside each true shot 7.5 / 5.5 / 5.0. Once the reel blend is used, sampling changes the score by less than 0.5.

Host-tested: Natron 2.5.0 NatronRenderer (CPU), test identifier, the same trailer as raw float EXRs (source values, no colour conversion), one instance, Analyse from = Whole reel/clip: "Whole clip (chosen) ... Density Unfade (24 frames)"; the 10 reference frames rendered at 2048×1556 scored **7.7 / 5.6 / 5.0**. The offline harness on the same 24 frames gave 7.9 / 5.4 / 5.0 (within about 0.2 of the host). Whole reel/clip now samples 96 evenly spaced frames instead of 24. Offline on the same trailer: 24 frames 7.9 / 5.4 / 5.0, 48 frames 8.1 / 5.3 / 4.3, 72 frames 7.6 / 5.2 / 4.3, 96 frames 7.3 / 5.1 / 4.3, 144 frames 7.4 / 4.9 / 4.6. Host-tested in Natron 2.5.0 with the same setup: "Density Unfade (96 frames)", analysis plus the 10 renders in 13 s, score **7.7 / 5.3 / 4.2** (24 frames: 7.7 / 5.6 / 5.0); highlights improved on every reference frame, shadows stayed about 7.8 on all ten.

Weighting each shot equally in the whole-clip solve did not help (offline, same trailer): 96 frames each weighted equally 7.3 / 5.1 / 4.3; grouped into 51 shots by the density-profile test 7.2 / 5.0 / 4.5; a dense scan for shots with 2–3 frames each 7.6–8.5 / 5.3–5.7 / 4.1–4.4; Resolve's 48 true shots, 5 frames each, equal weight 7.8 / 5.1 / 4.4. A single balance for the whole trailer stays near 7.3–7.8 in shadows however it is weighted. Solving each graded shot together with the 96-frame clip at equal weight gave 6.8 / 4.9 / 5.0, matching the per-shot Resolve workflow: the shadow gain comes from per-shot solves, not from reel weighting. Whole-clip sampling was left at 96 evenly spaced frames.

Change: in hosts that give the plug-in the whole reel as one clip (Natron, Nuke), Auto now solves the shot together with the whole clip (96 frames) at equal weight ("Clip + shot balance"), before the reel route; an odd-one-out shot takes the clip alone, neutral picks keep the shot's own solve, and the check gives way to the reel route when the clip is no larger than four times the shot's analysed span plus 24 frames. Host-tested in Natron 2.5.0 (CPU, test identifier), shot by shot like the Resolve run: one instance per graded shot, the reader offset so each instance analysed from its shot's first frame (Resolve's scene-cut starts), source frames as raw float EXRs. Seven shots took the clip + shot balance; 1180, 2080 and 2260 were odd ones out (15.5, 21.8, 34.4 against a typical 4.2) and took the clip. Analysis and renders of the 10 reference frames took 47 s. Score against Fabio's grade: **6.6 / 5.2 / 4.7** (shadows / mids / highs), against 7.7 / 5.3 / 4.2 for one whole-clip balance in Natron and 6.6 / 4.8 / 5.4 for the Resolve per-shot workflow (offline replay with the new sampling).

Not tested: Resolve with the new sampling (the licence key had no free activation), Nuke.

## Fade benchmark case selection

For this project, prioritise faded subjects with a strong magenta, red, or
bluish-magenta cast. Use scan provenance, documented dye deterioration, or a
credible reference to establish that the cast comes from fading. Desaturation
and intentional colour tints alone are insufficient evidence of fade. Include
well-preserved low-saturation and intentionally tinted scenes as negative
controls for Auto Balance.

## Source-level checks

Run the portable contract and syntax gates from the repository root:

```bash
python3 tests/test_v170_pipeline.py
python3 tests/test_v180_pipeline.py
cmake -S . -B build -DBUILD_TESTING=ON
cmake --build build --target test_reference_match test_reel_memory
ctest --test-dir build -R "reference_match|reel_memory" --output-on-failure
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

## Isolated host test bundle

A test build can sit next to an installed release bundle. Windows (MSVC, CUDA and OpenCL found automatically when installed):

```powershell
cmake -S . -B build_test -A x64 -DCMAKE_BUILD_TYPE=Release `
  -DPLUGIN_IDENTIFIER_OVERRIDE=com.fabiocolor.FadedBalancerSubjectTest `
  -DPLUGIN_NAME_OVERRIDE="Faded Balancer Pro (test)" `
  -DPLUGIN_BUNDLE_NAME_OVERRIDE=FadedBalancerProTest `
  -DBUILD_TESTING=ON
cmake --build build_test --config Release
ctest --test-dir build_test -C Release --output-on-failure
```

The bundle appears as `build_test\FadedBalancerProTest.ofx.bundle` (binary `Contents\Win64\FadedBalancerProTest.ofx`).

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

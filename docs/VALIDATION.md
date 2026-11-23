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

Host-tested: DaVinci Resolve Studio 21.0.4.5 on Windows 11 (JIMINH, RTX 3090, NVIDIA driver 32.0.16.1088), test bundle `FadedBalancerProTest` built there with Visual Studio Build Tools 2022 and CUDA 13.3. Resolve rendered the plug-in through the CUDA path. `ctest` passed `reference_match`, `reel_memory` and `gpu_backends`: the CUDA and OpenCL production kernels ran on the RTX 3090 with CPU-reference parity, and with the tone balance on, CUDA and OpenCL agreed and the stage acted.

The Windows build exposed and fixed three portability faults: a lambda-captured local `constexpr` array size that MSVC rejects (now `static constexpr`), a stale `applyReferenceMatch` call in `tests/test_gpu_backends.cu`, and the `FB_MATCH_CODE(...)` variadic macro, which NVIDIA's OpenCL compiler rejects. The generated OpenCL program now carries the shared math without that wrapper.

Resolve gives every timeline shot its own instance, the same reported frame range (0–1,440,000) and the same local time (86400). Two fixes followed: in Resolve the whole-clip check is skipped (the clip is the shot), and a reel entry is matched to an earlier one only when the clip range matches, the analysis windows are centred on each other and the 10/25/50/75/90 % density profile of every channel agrees within 0.045. On Resolve's own reel file, different shots differed by at least 0.083 and resampling one shot by at most about 0.05. On a 10-shot Reptilicus reel balanced shot by shot, all 10 shots were saved, normal shots kept their own solve (differences 1.9–9.2 against a typical 2.2–3.0), the fire and bridge shots switched to the reel balance (35.7 and 34.8), and re-balancing a shot replaced its own entry. The Balance page's Auto balance block fits Resolve's default Settings panel at 1920×1080; Target matching needs a scroll; Expert controls appears as one collapsed group whose nested groups open normally. Resolve's eyedropper writes the source colour into Neutral pick 1, which is what the picks expect.

Resolve's main window did not paint on JIMINH's console display (a Parsec virtual display); the test ran inside a remote desktop session. Not tested: Resolve on macOS, Nuke, Phoenix, DIAMANT.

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

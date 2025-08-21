# OpenFX Examples and References (Resolve-Focused)

Curated examples from the report to guide implementation choices for Faded Balancer PRO. These are known-working OpenFX plugins or sample sets that target DaVinci Resolve or are broadly compatible across hosts.

## Blackmagic Design: DaVinci Resolve SDK Samples
- URL: https://documents.blackmagicdesign.com/DeveloperTools/DaVinci_Resolve_SDK.zip
- Highlights: C++ OpenFX 1.4 samples (e.g., Gain, TemporalBlur, DissolveTransition, RandomFrameAccess).
- Tech: CPU + GPU implementations (CUDA, OpenCL, Metal), cross‑platform build projects (VS, Xcode, Makefile).
- Packaging: Produces `[PluginName].ofx.bundle` drop‑in for Resolve’s OFX directory.
- Why useful here: Canonical host integration, action lifecycles, GPU path patterns, and cross‑platform packaging behaviors.

## Paul Dore “Baldavenger” OpenFX Suite (Resolve)
- URL: https://github.com/baldavenger/ofx
- Highlights: ~18 advanced grading/image plugins (ACES transforms, FilmGrade, VideoGrade, Qualifier, Frequency Separation, etc.).
- Tech: C++ with Resolve‑oriented GPU acceleration (CUDA/OpenCL/Metal), leverages Resolve’s extended OFX API when available.
- License: GPL‑3.0.
- Why useful here: Resolve‑specific GPU integration patterns, robust parameter UX, and performance practices.

## Gyroflow OpenFX (Stabilization)
- URL: https://github.com/gyroflow/gyroflow
- Highlights: Gyro‑based video stabilization working in Resolve.
- Tech: Cross‑platform (Windows/macOS/Linux) with OpenGL/OpenCL/CUDA/Metal, CPU fallback; temporal effects + external library integration.
- Why useful here: Clear example of temporal clip access, multi‑backend GPU support, and graceful CPU fallback.

## ntsc‑rs (Analog TV Emulation)
- URL: https://github.com/valadaptive/ntsc-rs
- Highlights: Retro NTSC emulation as an OFX plugin; Rust core with a C interface; packaged as `.ofx.bundle` for Resolve.
- Tech: Addresses host color‑processing differences in Resolve (provides an “Apply sRGB gamma” toggle).
- Why useful here: Color‑space/gamma handling patterns specific to Resolve; example of non‑C++ core with a C ABI shim.

## openfx‑misc (Natron/Community)
- URL: https://github.com/NatronGitHub/openfx-misc
- Highlights: Large CPU‑based effect set (Invert, Gamma, ColorCorrect, Blur, Sharpen, etc.).
- Tech: C++, GPL‑2; portable and spec‑adherent; effects are self‑contained and instructive for parameter/clip structure.
- Why useful here: Bread‑and‑butter OpenFX structures, parameter handling, and cross‑host compatibility patterns.

---

## Patterns To Reuse In This Project
- Contexts: Advertise only contexts we implement (start with `kOfxImageEffectContextFilter`). Implement `DescribeInContext` per context.
- Clips: Define mandated clip names exactly (`Source`, `Output`).
- Components: Support both `kOfxImageComponentRGBA` and `kOfxImageComponentRGB` where feasible; map processing for 3 vs 4 channels.
- Pixel Depths: Start with `kOfxBitDepthFloat` (Color page). Consider adding 8/16‑bit support if we want broader Edit‑page presence.
- Identity: Implement `kOfxImageEffectActionIsIdentity` accurately for disabled/neutral parameters to help host caching and listing.
- Premult: Detect `kOfxImageEffectPropPreMultiplication` and unpremultiply/re‑premultiply around color math.
- Multithreading: Use `OfxMultiThreadSuiteV1` to parallelize row/tile processing on CPU.
- GPU (optional roadmap): Mirror CPU algorithm in shader path; keep CPU fallback. See Blackmagic samples and Baldavenger for host/GPU APIs.
- Temporal access (future): If needed, set `kOfxImageEffectPropTemporalClipAccess` and follow SDK/Gyroflow patterns for frame fetching.

## Notes For Our Implementation
- Quick wins: Limit to Filter context; add RGB component support; add multithreaded CPU processing.
- Resolve quirks: Consider an optional “Apply sRGB Gamma” toggle similar to `ntsc-rs` if we encounter color‑space mismatches.
- Packaging: Keep a single universal Mach‑O bundle as `CFBundleExecutable`; avoid extra `.dylib`/`.so` copies inside the bundle.


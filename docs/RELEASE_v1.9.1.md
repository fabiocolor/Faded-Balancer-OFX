Targeted fixes and workflow improvements based on live testing with faded
Eastmancolor prints at the AMIA 2026 workshop.

### Fixed

- **White titles stay white.** On pink-faded prints, Auto Balance could push
  superimposed white titles slightly greenish-cyan. Highlight extension now
  stops at the clearest density each channel actually reaches, keeping white
  titles neutral while leaving normal shots and skin tones natural.
- **Cleaner reference matching on faint channels.** Whole-frame reference
  matching now scales its chroma boost to the colour that actually survives in
  each hue instead of stretching near-empty channels into grain. **Reference
  Status** reports when any hue sectors are held back.

### Documentation

- Added a practical workflow guide in [WORKFLOWS.md](WORKFLOWS.md) covering
  shot vs. reel vs. reference choices, intentionally tinted scenes, title
  cards, and reel QC.
- Refreshed the Quick Start, Parameter Reference, FAQ, and Troubleshooting
  guides to match the 1.9 interface.

### Builds & validation

- **macOS Universal (`arm64` + `x86_64`, Metal + OpenCL + CPU):** 4/4 unit
  tests, direct Metal kernel parity check on Apple Silicon, combined
  Install/Uninstall `.pkg`.
- **Windows x64 (CUDA + delay-loaded OpenCL + CPU):** DaVinci Resolve Studio
  21.1.2.10 on NVIDIA RTX 4500 Ada (847 CUDA renders, 0 fallbacks, 0 errors),
  5/5 unit tests including CUDA/OpenCL/CPU parity, Inno Setup installer.
- **Linux x86_64 (CUDA + OpenCL + CPU, Ubuntu 24.04 / glibc 2.38+):** DaVinci
  Resolve Studio 21.2.0.6 on NVIDIA RTX 3090 (503 CUDA renders, 0 fallbacks,
  0 errors), 5/5 unit tests including CUDA/OpenCL/CPU parity, zero
  `std::filesystem` imports, static CUDA runtime.

Drop-in update from 1.9.0. Existing projects keep their saved grades until you
press **Auto Balance** or **Match Whole Frame** again.

Install guides: [macOS](https://github.com/fabiocolor/Faded-Balancer-OFX/blob/v1.9.1/docs/INSTALL_MACOS.md) · [Windows](https://github.com/fabiocolor/Faded-Balancer-OFX/blob/v1.9.1/docs/INSTALL_WINDOWS.md) · [Linux](https://github.com/fabiocolor/Faded-Balancer-OFX/blob/v1.9.1/docs/INSTALL_LINUX.md) · [Validation](https://github.com/fabiocolor/Faded-Balancer-OFX/blob/v1.9.1/docs/VALIDATION.md)

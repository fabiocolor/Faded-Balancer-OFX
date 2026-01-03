# Troubleshooting

[Home](../README.md) | [Quick Start](QUICK_START_TUTORIAL.md) | [FAQ](FAQ.md) | [Parameter Reference](PARAMETER_REFERENCE.md)

---

## Plugin does not appear in the host

- Confirm the bundle is in the correct OFX folder
- Restart the host application after installing
- Remove any older standalone variants to avoid conflicts

Common paths:
- macOS: `~/Library/OFX/Plugins/` or `/Library/OFX/Plugins/`
- Windows: `C:\Program Files\Common Files\OFX\Plugins\`
- Linux: `~/.local/share/OFX/Plugins/` or `/usr/OFX/Plugins/`

## GPU backend not detected

The unified plugin uses the fastest available backend compiled into the build:
- CUDA (Windows/Linux with NVIDIA GPUs)
- Metal (macOS)
- OpenCL (AMD/Intel/NVIDIA)
- CPU fallback

Check your host logs for `[FadedBalancer Unified]` messages to confirm the backend.

If a backend is missing:
- CUDA: Install the CUDA Toolkit before building
- OpenCL: Install GPU drivers and OpenCL runtime
- Metal: Ensure the macOS SDK and Metal framework are available

## Custom presets not showing

- Confirm the JSON file is in the correct Templates folder
- Reload the plugin after adding or changing presets

Template locations:
- macOS: `~/Documents/FadedBalancerPro/Templates/`
- Windows: `%USERPROFILE%\Documents\FadedBalancerPro\Templates\`
- Linux: `~/Documents/FadedBalancerPro/Templates/`

## Build issues

- CMake not found: Install CMake 3.18+
- CUDA not found: Ensure the CUDA Toolkit is installed and in PATH
- OpenCL not found: Install the OpenCL SDK or GPU drivers

## Performance is slower than expected

- Confirm the GPU backend is active in logs
- Reduce resolution or disable heavy mixing operations while grading
- Use presets as a starting point and fine-tune gradually

---

## Support

If issues persist, open a GitHub issue with:
- Host application and version
- OS and GPU details
- Steps to reproduce
- Any relevant log output

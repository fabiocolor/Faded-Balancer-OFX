# Gemini Project Instructions — Faded-Balancer-PRO

This document provides context for the Gemini AI assistant to understand and interact with the Faded Balancer PRO project.

## Project Overview

Faded Balancer PRO is a standalone OFX plugin for balancing RGB channels and correcting faded film scans, compatible with DaVinci Resolve and other OFX hosts.

The project is transitioning from a DCTL-based tool to a compiled C++ OFX plugin. The core image processing logic is being ported from the existing `.dctl` files, which now serve as a reference. The final product will be a compiled `.ofx.bundle` that can be installed in any OFX-compatible host.

## Key Conventions

*   **Pipeline Order:** The image processing pipeline from the original DCTL is canonical and must be preserved: presets → global → fadeCorrection → per‑channel (+ optional luminance preserve) → mixing (darken/lighten) → replace → removal → optional Cineon output.
*   **C++ Implementation:** The C++ code should be modern, efficient, and cross-platform (Windows, macOS, Linux). Use the OFX C++ support libraries where appropriate.
*   **GPU Acceleration:** The plugin should be GPU-accelerated using CUDA, Metal, and OpenCL for maximum performance, following the patterns in the OFX SDK examples.
*   **UI Parameters:** UI parameters will be defined using the OFX API. The layout and grouping should match the original DCTL plugin's UI.

## Building and Running

The project is built from C++ source files into a `.ofx.bundle`.

**Building:**

1.  Set up a C++ development environment (Visual Studio on Windows, Xcode on macOS, GCC/Clang on Linux).
2.  Use the provided build scripts or project files (e.g., Makefile, CMake, Xcode project) to compile the plugin.
3.  The build process will generate a `Faded Balancer PRO.ofx.bundle` directory.

**Installation:**

1.  Copy the `Faded Balancer PRO.ofx.bundle` directory to the appropriate OFX plugins folder:
    *   **macOS:** `/Library/OFX/Plugins/`
    *   **Windows:** `C:\Program Files\Common Files\OFX\Plugins\`
    *   **Linux:** `/usr/OFX/Plugins/`
2.  Restart your OFX host application (e.g., DaVinci Resolve).
3.  The plugin will appear in the host's effects library.

**Validation:**

The project includes Python scripts for validation.
*   `python3 tools/validate_presets.py docs/resources/presets/presets.json`: Validates the presets in `docs/resources/presets/presets.json`.

## Authoritative References

*   **OFX API:** The OpenFX Image Effect API specification is the primary reference for the plugin's structure, UI, and interaction with the host. The header files are located in `docs/vendor/vendor/openfx/`.
*   **DCTL Logic:** The original `.dctl` files (`dctl_reference/Faded Balancer PRO.dctl`, `dctl_reference/Faded Balancer PRO_Experimental.dctl`) are the authoritative reference for the image processing algorithms and pipeline order.
*   **Resolve DCTL Docs:** The Blackmagic Design DCTL reference in `docs/vendor/vendor/bmd-dctl/` can be consulted to understand the original implementation context and behavior of DCTL-specific functions.

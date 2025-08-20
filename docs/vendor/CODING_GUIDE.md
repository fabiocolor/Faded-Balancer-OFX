# MAINTAINER ONLY — Coding Guide (C++ OFX Plugin)

MAINTAINER ONLY: Internal coding rules and pre-review checklists for the C++ OFX plugin.

## Core Principles
- **C++ Best Practices:** Follow modern C++ standards (C++17 or newer).
- **OFX API:** Adhere to the OpenFX Image Effect API specification. Use the C++ support libraries provided with the OFX SDK.
- **Cross-Platform Compatibility:** Ensure code is compatible with Windows, macOS, and Linux.
- **Performance:** Write efficient, GPU-accelerated code using CUDA, Metal, and OpenCL.

## Authoritative References
- **OFX API Specification:** `docs/vendor/vendor/openfx/`
- **DCTL Logic Reference:** `dctl_reference/` directory.
- **Project Specification:** `docs/development/PLUGIN_SPEC.md`

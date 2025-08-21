# Building the Faded Balancer PRO OpenFX Plugin

This guide describes how to build and package the C++ OpenFX Image Effect plugin across macOS, Windows, and Linux, and how to install it into common hosts like DaVinci Resolve and Natron.

## Prerequisites
- C++17 toolchain: Xcode (macOS), MSVC (Windows), gcc/clang (Linux)
- CMake 3.18+
- OpenFX headers: use the vendored headers under `docs/vendor/vendor/openfx/include`
- Optional GPU SDKs (if implementing accelerators):
  - Metal SDK (macOS), CUDA Toolkit (Windows/Linux), OpenCL SDK (all)

## Repository Layout (expected)
- `src/` — C++ sources
  - `Plugin.cpp` — entry points and suite wiring
  - `Parameters.[hc]pp` — define OFX parameters (matches PLUGIN_SPEC)
  - `Processor.[hc]pp` — CPU reference pipeline mirroring DCTL
- `CMakeLists.txt` — cross-platform build + packaging
- `resources/` — bundle icons and metadata (e.g., `Info.plist` template)

You can scaffold these using the details below.

## CMake: High-level
- Create a shared library target per platform.
- Link only against the C runtime by default; OFX is a C API, C++ wrappers are allowed but avoid adding non-portable deps.
- Add `docs/vendor/vendor/openfx/include` to your include paths.
- Output must be inside an `.ofx.bundle` directory structure as defined by the OpenFX spec and host expectations.

## Bundle Layout by Platform

macOS
- `FadedBalancerPro.ofx.bundle/`
  - `Contents/Info.plist` — CFBundle metadata per OFX guidelines
  - `Contents/MacOS/FadedBalancerPro` — Mach-O binary (no extension)
  - `Contents/Resources/` — optional icons/docs

Windows
- `FadedBalancerPro.ofx.bundle/`
  - `Contents/Info.plist`
  - `Contents/Win64/FadedBalancerPro.ofx.dll` — plugin binary

Linux
- `FadedBalancerPro.ofx.bundle/`
  - `Contents/Info.plist`
  - `Contents/Linux-x86-64/FadedBalancerPro.ofx.so` — plugin binary

Info.plist
- Include: bundle name, identifier (e.g., `com.fabiocolor.FadedBalancerPro`), version, plugin type `OfxImageEffect`.
- See the OpenFX docs in `docs/vendor/vendor/openfx/` for keys and examples.

## Minimal CMake Skeleton
```
cmake_minimum_required(VERSION 3.18)
project(FadedBalancerPro CXX)

set(CMAKE_CXX_STANDARD 17)
set(OFX_INCLUDE "${CMAKE_SOURCE_DIR}/docs/vendor/vendor/openfx/include")

add_library(FadedBalancerPro SHARED
  src/Plugin.cpp
  src/Parameters.cpp
  src/Processor.cpp)

target_include_directories(FadedBalancerPro PRIVATE ${OFX_INCLUDE} src)

# Platform-specific bundle output
if(APPLE)
  set_target_properties(FadedBalancerPro PROPERTIES
    OUTPUT_NAME FadedBalancerPro
    BUNDLE TRUE
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/FadedBalancerPro.ofx.bundle/Contents/MacOS")
  # Install Info.plist
  add_custom_command(TARGET FadedBalancerPro POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:FadedBalancerPro>/../"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      "${CMAKE_SOURCE_DIR}/resources/Info.plist"
      "$<TARGET_FILE_DIR:FadedBalancerPro>/../Info.plist")
elseif(WIN32)
  set_target_properties(FadedBalancerPro PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/FadedBalancerPro.ofx.bundle/Contents/Win64"
    OUTPUT_NAME FadedBalancerPro.ofx)
elseif(UNIX)
  set_target_properties(FadedBalancerPro PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/FadedBalancerPro.ofx.bundle/Contents/Linux-x86-64"
    OUTPUT_NAME FadedBalancerPro.ofx)
endif()
```

Adjust paths to match your actual source tree. For a full example, follow the OpenFX sample plugins structure.

## Parameters and UI
Define parameters exactly as listed in `docs/development/PLUGIN_SPEC.md` using the Parameter Suite. Use groups for: Global, Per-Channel, Fade Correction, Mixer, Mixing/Replace/Removal, and Output.

## Render
- Implement CPU reference path first (float RGBA images; handle premult). This de-risks host differences.
- Use multi-threading suite; render tiles if host requests; support `kOfxBitDepthFloat`.
- Optional: add GPU paths behind feature flags.

## Install into Hosts
- Copy the `.ofx.bundle` folder to the system OFX Plugins path:
  - macOS: `/Library/OFX/Plugins/`
  - Windows: `C:\\Program Files\\Common Files\\OFX\\Plugins\\`
  - Linux: `/usr/OFX/Plugins/`
- Restart the host (Resolve/Natron) and verify the effect appears under filters.

## Troubleshooting
- Plugin not shown: validate bundle layout and Info.plist, check arch/bitness.
- Crashes on load: ensure suites are requested after `kOfxActionLoad`, guard null suite pointers.
- Black frames: verify premult handling, region of definition (ROD), and bounds.

## References
- OpenFX spec and examples: `docs/vendor/vendor/openfx/`
- DCTL logic for parity: `dctl_reference/`
- Host notes: `docs/development/hosts/resolve/README.md`


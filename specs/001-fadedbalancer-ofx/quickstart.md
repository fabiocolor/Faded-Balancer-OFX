# Quickstart: FadedBalancer OFX Plugin

This guide provides instructions for building and installing the plugin.

## Build Requirements
-   CMake 3.15+
-   A C++17 compatible compiler (MSVC, Clang, or GCC)
-   Platform-specific GPU SDKs (optional, for GPU acceleration):
    -   Metal: Xcode
    -   CUDA: CUDA Toolkit
    -   OpenCL: SDK from your GPU vendor

## Building the Plugin
1.  Clone the repository.
2.  Create a build directory: `mkdir build && cd build`
3.  Run CMake: `cmake ..`
4.  Build the plugin: `make`

## Installation
The build process will create an OFX bundle (`FadedBalancerPro.ofx.bundle`).

-   **macOS**: Copy the bundle to `/Library/OFX/Plugins/`.
-   **Windows**: Copy the bundle to `C:\Program Files\Common Files\OFX\Plugins\`.
-   **Linux**: Copy the bundle to `/usr/OFX/Plugins/`.

After installation, the plugin will be available in your OFX host application (e.g., DaVinci Resolve, Nuke).

## Running Tests
The test suite can be run from the build directory:
```bash
make test
```
This will execute unit tests and the parity harness.


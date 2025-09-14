# Gemini Code Assistant Report

## Project Overview

This project is a professional OFX (OpenFX) plugin named "Faded Balancer PRO" for balancing RGB channels and correcting faded film scans. It is written in C++ and has two implementations: a CPU version and a hardware-accelerated version using Apple's Metal framework. The plugin is designed to be used in OFX-compatible host applications like DaVinci Resolve, Natron, and Nuke.

The project uses CMake for its build system and provides a shell script (`build_and_test.sh`) for easy compilation and installation. The plugin has full mathematical parity with an original DCTL (DaVinci Resolve's scripting language) reference implementation, ensuring consistent results across different versions.

## Building and Running

The project can be built using the provided shell script `build_and_test.sh`. The script supports building either the CPU or GPU (Metal) version, or both.

**Build Requirements:**

*   CMake 3.18+
*   A C++17 compatible compiler (MSVC, Clang, or GCC)
*   On macOS, Xcode and the command line tools are required for the Metal build.

**Build Commands:**

*   **Build both CPU and GPU versions:**
    ```bash
    bash ./build_and_test.sh --both
    ```
*   **Build only the CPU version:**
    ```bash
    bash ./build_and_test.sh --cpu
    ```
*   **Build only the GPU (Metal) version:**
    ```bash
    bash ./build_and_test.sh --gpu
    ```

The build script automatically installs the compiled plugins into the user's OFX plugin directory (`~/Library/OFX/Plugins` on macOS).

## Development Conventions

*   **Code Style:** The code follows a consistent C++ style, with clear separation of concerns between the plugin logic, the OFX API interaction, and the image processing itself. The use of namespaces (`OFX`) and classes helps to organize the code.
*   **Testing:** The `build_and_test.sh` script previously included automated tests, but they have been removed in favor of manual testing in host applications.
*   **Architecture:** The plugin is architected to support both CPU and GPU processing. The `CMakeLists.txt` file uses a `USE_METAL` flag to switch between the two implementations. The Metal implementation includes the Metal shader code as a string literal within the C++ source file, which is then compiled at runtime.
*   **Dependencies:** The project has a dependency on the OpenFX API, with the necessary headers included in the `include` directory. The OFX Support Library is used to provide a C++ wrapper around the C-based OFX API.

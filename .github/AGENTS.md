# Repository Guidelines

## Project Structure & Module Organization
- src: Plugin sources (`FadedBalancerPro_CPU.cpp`, `FadedBalancerPro_Metal.cpp`, `FadedBalancerMetal.metal`).
- include: OpenFX SDK headers used by the plugin.
- lib: OpenFX support sources compiled into the module.
- CMakeLists.txt: Selects implementation via `SOURCE_FILE` and `USE_METAL`.
- build_and_test.sh: Primary build/installer for CPU and Metal bundles.
- .github: Contributor prompts and AI helper docs.

## Build, Test, and Development Commands
- Build both variants: `bash ./build_and_test.sh --both`
- CPU only: `bash ./build_and_test.sh --cpu`
- GPU (Metal) only: `bash ./build_and_test.sh --gpu`
- Manual CMake (advanced):
  - `mkdir -p build && cd build && cmake .. && make -j8`
- Output: bundles appear in `build/*.ofx.bundle` and are copied to `~/Library/OFX/Plugins/`.

## Coding Style & Naming Conventions
- Language: C++17; 4‑space indentation; no tabs.
- Naming: Classes `PascalCase` (e.g., `ImageScaler`), methods `camelCase`, private fields prefixed with `_`.
- Headers from `include/` via `#include "ofxs..."`; keep includes ordered and minimal.
- Prefer small, focused functions; avoid unrelated refactors.

## Testing Guidelines
- Automated tests are currently removed. Validate in host apps:
  - Resolve/Natron: load plugin by ID — CPU `com.fabiocolor.FadedBalancer`, Metal `com.fabiocolor.FadedBalancerMetal`.
  - Verify CPU vs. Metal parity on sample media and presets.
- Report host, OS, media format, and steps when filing issues.

## Commit & Pull Request Guidelines
- Messages: use concise, imperative style; Conventional Commits encouraged (`feat:`, `fix:`, `chore:`). Emojis optional.
- PRs: include purpose, scope, build output paths, host validation notes, and screenshots if UI changes.
- Keep diffs surgical. If toggling implementation, only change `SOURCE_FILE`/`USE_METAL` or use the script.

## Security & Configuration Tips
- macOS Metal builds require Xcode CLTs and Metal framework. Script may request admin to install to `/Library/OFX/Plugins`; skip if user‑level install suffices.
- Do not add Info.plist/PkgInfo to bundles; some hosts ignore plugins when present.

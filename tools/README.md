# Development Tools & Utilities

This directory contains development and utility scripts for FadedBalancer PRO. These are not required for normal building and installation.

## Scripts

### Windows Development Utilities

- **`build_all_gpu.ps1`** - Convenience script to build all GPU variants (CUDA + OpenCL) in one command
- **`clear_resolve_cache.ps1`** - Clears DaVinci Resolve plugin cache (useful when testing new builds)
- **`fix_plugin_location.ps1`** - Fixes plugin installation location on Windows
- **`install_cuda_system.ps1`** - Installs CUDA plugin to Windows system path
- **`install_system_cuda.ps1`** - Alternative system installer for CUDA plugin

## Usage

These scripts are primarily for development and debugging. For normal plugin building and installation, use the main build scripts in the repository root:

- **Recommended:** `build_unified_macos.sh` (macOS) or `build_unified.ps1` (Windows)
- **Standalone builds:** `build_cuda.ps1`, `build_opencl.ps1`, etc.

## Notes

- Most users will not need these utility scripts
- These are kept for development workflow and troubleshooting
- See main [README.md](../README.md) for standard build instructions

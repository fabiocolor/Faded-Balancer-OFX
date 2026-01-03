# Archived Legacy Builds

This directory contains legacy build scripts and documentation that have been superseded by the **unified multi-GPU build**.

## What's Here

### Build Scripts (Archived)
- `build_and_test.sh` - Old macOS build script for separate CPU/Metal versions
- `build_cuda.sh` - CUDA-specific build script
- `build_cuda.ps1` - Windows PowerShell CUDA build
- `build_opencl.sh` - OpenCL-specific build script
- `build_opencl.ps1` - Windows PowerShell OpenCL build
- `install_both_paths.sh` - Old installation script for separate versions

## Why Archived?

The **unified build** (`build_unified_macos.sh` and `build_unified.ps1`) replaces all of these:
- ✅ Single binary with automatic GPU detection
- ✅ Cleaner codebase (no multiple build variants)
- ✅ Easier maintenance and testing
- ✅ Same performance and identical output
- ✅ Simplified distribution

## Current Maintained Version

All development and releases use the **unified multi-GPU build**:

**macOS:**
```bash
./build_unified_macos.sh --clean --install
```

**Windows:**
```powershell
.\build_unified.ps1
```

See [README_UNIFIED_BUILD.md](../README_UNIFIED_BUILD.md) for details.

## If You Need Historical Information

Each archived script contains full documentation in its comments. If you need to understand how individual GPU variants were built, check the original scripts here. Legacy build outputs are intentionally removed to keep the repository clean.

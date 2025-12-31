# FadedBalancer Pro - Build All GPU Versions
# Builds both CUDA and OpenCL for maximum GPU compatibility
#
# Usage: .\build_all_gpu.ps1
#

$ErrorActionPreference = "Stop"

Write-Host "=============================================" -ForegroundColor Cyan
Write-Host "FadedBalancer Pro - Multi-GPU Build" -ForegroundColor Cyan
Write-Host "============================================="
Write-Host ""
Write-Host "Building all GPU-accelerated versions for Windows" -ForegroundColor Yellow
Write-Host ""

$hasCUDA = Get-Command nvcc -ErrorAction SilentlyContinue
$hasOpenCL = Test-Path "C:\Windows\System32\OpenCL.dll"

if ($hasCUDA) {
    Write-Host "[✓] CUDA Toolkit detected - building CUDA version" -ForegroundColor Green
    & "$PSScriptRoot\build_cuda.ps1"
    Write-Host ""
} else {
    Write-Warning "[!] CUDA Toolkit not found - skipping CUDA build"
}

if ($hasOpenCL) {
    Write-Host "[✓] OpenCL detected - building OpenCL version" -ForegroundColor Green
    & "$PSScriptRoot\build_opencl.ps1"
    Write-Host ""
} else {
    Write-Warning "[!] OpenCL not found - skipping OpenCL build"
}

Write-Host "=============================================" -ForegroundColor Cyan
Write-Host "Multi-GPU Build Complete!" -ForegroundColor Cyan
Write-Host "============================================="
Write-Host ""
Write-Host "Installed plugins will auto-detect your GPU:" -ForegroundColor Yellow
Write-Host ""

if ($hasCUDA) {
    Write-Host "  ✓ FadedBalancerPro CUDA" -ForegroundColor Green
    Write-Host "    └─ Best for: NVIDIA GPUs" -ForegroundColor Gray
    Write-Host "    └─ Fallback: CPU if CUDA unavailable" -ForegroundColor Gray
}

if ($hasOpenCL) {
    Write-Host "  ✓ FadedBalancerPro OpenCL" -ForegroundColor Green
    Write-Host "    └─ Best for: AMD and Intel GPUs" -ForegroundColor Gray
    Write-Host "    └─ Fallback: CPU if OpenCL unavailable" -ForegroundColor Gray
}

Write-Host ""
Write-Host "Usage in DaVinci Resolve:" -ForegroundColor Yellow
if ($hasCUDA -and $hasOpenCL) {
    Write-Host "  • Use 'FadedBalancerPro CUDA' for NVIDIA GPUs"
    Write-Host "  • Use 'FadedBalancerPro OpenCL' for AMD or Intel GPUs"
    Write-Host "  • Both will automatically fall back to CPU if needed"
} elseif ($hasCUDA) {
    Write-Host "  • Use 'FadedBalancerPro CUDA'"
    Write-Host "  • Automatically falls back to CPU if CUDA unavailable"
} elseif ($hasOpenCL) {
    Write-Host "  • Use 'FadedBalancerPro OpenCL'"
    Write-Host "  • Automatically falls back to CPU if OpenCL unavailable"
}

Write-Host ""
Write-Host "Both plugins have identical functionality and will work on any system!" -ForegroundColor Green

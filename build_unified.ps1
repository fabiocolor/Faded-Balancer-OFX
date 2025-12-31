# FadedBalancer Pro - Windows Unified Build Script
# Builds a single plugin with CUDA + OpenCL + CPU support
#
# Usage: .\build_unified.ps1
#

$ErrorActionPreference = "Stop"

$SCRIPT_DIR = $PSScriptRoot
$BUILD_DIR = "$SCRIPT_DIR/build_unified"
$INSTALL_DIR = "C:\Program Files\Common Files\OFX\Plugins"

Write-Host "=============================================" -ForegroundColor Cyan
Write-Host "FadedBalancer Pro - Unified Build (Windows)" -ForegroundColor Cyan
Write-Host "============================================="
Write-Host ""
Write-Host "Building single plugin with multi-GPU support:" -ForegroundColor Yellow
Write-Host "  1. CUDA (NVIDIA GPUs) - Primary"
Write-Host "  2. OpenCL (AMD/Intel GPUs) - Fallback"
Write-Host "  3. CPU - Final Fallback"
Write-Host ""

# Check for cmake
if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) {
    Write-Error "CMake is not found in PATH. Please install CMake."
}

# Check for CUDA
$hasCUDA = $false
if (Get-Command nvcc -ErrorAction SilentlyContinue) {
    $hasCUDA = $true
    Write-Host "[OK] CUDA Toolkit detected" -ForegroundColor Green
} else {
    Write-Warning "[!] CUDA Toolkit not found - CUDA support will be disabled"
}

# Check for OpenCL
$hasOpenCL = $false
if (Test-Path "C:\Windows\System32\OpenCL.dll") {
    $hasOpenCL = $true
    Write-Host "[OK] OpenCL detected" -ForegroundColor Green
} else {
    Write-Warning "[!] OpenCL not found - OpenCL support will be disabled"
}

if (-not $hasCUDA -and -not $hasOpenCL) {
    Write-Warning "Neither CUDA nor OpenCL detected. Plugin will use CPU only."
}

Write-Host ""

# Clean build directory
Write-Host "Cleaning build directory..." -ForegroundColor Yellow
if (Test-Path $BUILD_DIR) {
    Remove-Item -Path $BUILD_DIR -Recurse -Force
}
New-Item -Path $BUILD_DIR -ItemType Directory | Out-Null

# Configure
Write-Host "Configuring with CMake..." -ForegroundColor Yellow
Set-Location $BUILD_DIR
try {
    cmake .. -DUSE_UNIFIED=ON -DUSE_METAL=OFF -A x64
}
catch {
    Write-Error "CMake configuration failed."
}

# Build
Write-Host "Compiling..." -ForegroundColor Yellow
try {
    cmake --build . --config Release --parallel 8
}
catch {
    Write-Error "Compilation failed."
}

# Fix bundle structure (VS puts binary in Release subdirectory)
Write-Host "Fixing bundle structure..." -ForegroundColor Yellow
$BUNDLE_NAME = "FadedBalancerPro.ofx.bundle"
$BUNDLE_PATH = "$BUILD_DIR/$BUNDLE_NAME"
$WIN64_PATH = "$BUNDLE_PATH/Contents/Win64"

if (Test-Path "$WIN64_PATH/Release/FadedBalancerPro.ofx") {
    Write-Host "  Moving binary from Release subdirectory..."
    Copy-Item -Path "$WIN64_PATH/Release/FadedBalancerPro.ofx" -Destination "$WIN64_PATH/FadedBalancerPro.ofx" -Force
    Write-Host "  OK Bundle structure fixed"
}

# Install
Write-Host "Installing plugin..." -ForegroundColor Yellow

# Create target directory
if (-not (Test-Path $INSTALL_DIR)) {
    Write-Host "Target directory '$INSTALL_DIR' does not exist. Attempting to create (admin required)..."
    New-Item -Path $INSTALL_DIR -ItemType Directory -Force
}

# Copy
try {
    Copy-Item -Path "$BUNDLE_PATH" -Destination $INSTALL_DIR -Recurse -Force
    Write-Host "SUCCESS: Successfully installed to: $INSTALL_DIR\$BUNDLE_NAME" -ForegroundColor Green
}
catch {
    Write-Error "Failed to install. Ensure you are running as Administrator."
}

Write-Host ""
Write-Host "Build and Installation Complete." -ForegroundColor Cyan
Write-Host ""
Write-Host "Plugin Information:" -ForegroundColor Yellow
Write-Host "  Name: FadedBalancerPro"
Write-Host "  Type: Unified Multi-GPU"

if ($hasCUDA) {
    Write-Host "  OK CUDA support: ENABLED (NVIDIA GPUs)" -ForegroundColor Green
}
if ($hasOpenCL) {
    Write-Host "  OK OpenCL support: ENABLED (AMD/Intel GPUs)" -ForegroundColor Green
}
Write-Host "  OK CPU fallback: ALWAYS AVAILABLE" -ForegroundColor Green

Write-Host ""
Write-Host "The plugin will automatically detect and use the best available backend:" -ForegroundColor Yellow
Write-Host "  1. CUDA (if NVIDIA GPU detected)"
Write-Host "  2. OpenCL (if AMD/Intel GPU detected)"
Write-Host "  3. CPU (fallback if no GPU available)"
Write-Host ""

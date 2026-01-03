# FadedBalancer Pro - Windows CUDA Build Script
# 
# Usage: .\build_cuda.ps1
#

$ErrorActionPreference = "Stop"

$SCRIPT_DIR = $PSScriptRoot
$BUILD_DIR = "$SCRIPT_DIR/build"
$INSTALL_DIR = "C:\Program Files\Common Files\OFX\Plugins"

Write-Host "==========================================" -ForegroundColor Cyan
Write-Host "FadedBalancer Pro - CUDA Build (Windows)" -ForegroundColor Cyan
Write-Host "=========================================="
Write-Host ""

# Check for cmake
if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) {
    Write-Error "CMake is not found in PATH. Please install CMake."
}

# Check for nvcc (CUDA)
if (-not (Get-Command nvcc -ErrorAction SilentlyContinue)) {
    Write-Warning "nvcc (CUDA Compiler) not found in PATH. Build may fail if CUDA Toolkit is not properly installed."
}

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
    cmake .. -DUSE_CUDA=ON -A x64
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
$BUNDLE_NAME = "FadedBalancerProCUDA.ofx.bundle"
$BUNDLE_PATH = "$BUILD_DIR/$BUNDLE_NAME"
$WIN64_PATH = "$BUNDLE_PATH/Contents/Win64"

if (Test-Path "$WIN64_PATH/Release/FadedBalancerProCUDA.ofx") {
    Write-Host "  Moving binary from Release subdirectory..."
    Copy-Item -Path "$WIN64_PATH/Release/FadedBalancerProCUDA.ofx" -Destination "$WIN64_PATH/FadedBalancerProCUDA.ofx" -Force
    Write-Host "  ✓ Bundle structure fixed"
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
    Write-Host "✅ Successfully installed to: $INSTALL_DIR\$BUNDLE_NAME" -ForegroundColor Green
}
catch {
    Write-Error "Failed to install. Ensure you are running as Administrator."
}

Write-Host ""
Write-Host "Build and Installation Complete." -ForegroundColor Cyan

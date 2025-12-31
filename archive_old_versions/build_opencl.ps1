# FadedBalancer Pro - Windows OpenCL Build Script
#
# Usage: .\build_opencl.ps1
#

$ErrorActionPreference = "Stop"

$SCRIPT_DIR = $PSScriptRoot
$BUILD_DIR = "$SCRIPT_DIR/build"
$INSTALL_DIR = "C:\Program Files\Common Files\OFX\Plugins"

Write-Host "============================================" -ForegroundColor Cyan
Write-Host "FadedBalancer Pro - OpenCL Build (Windows)" -ForegroundColor Cyan
Write-Host "============================================"
Write-Host ""

# Check for cmake
if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) {
    Write-Error "CMake is not found in PATH. Please install CMake."
}

# Check for OpenCL
Write-Host "Checking for OpenCL support..." -ForegroundColor Yellow
if (-not (Test-Path "C:\Windows\System32\OpenCL.dll")) {
    Write-Warning "OpenCL.dll not found in System32. Please ensure GPU drivers with OpenCL support are installed."
    Write-Warning "- AMD: Install AMD Adrenalin drivers"
    Write-Warning "- Intel: Install Intel Graphics drivers"
    Write-Warning "- NVIDIA: Install NVIDIA drivers (includes OpenCL)"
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
    cmake .. -DUSE_OPENCL=ON -DUSE_METAL=OFF -A x64
}
catch {
    Write-Error "CMake configuration failed. Ensure OpenCL SDK is installed."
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
$BUNDLE_NAME = "FadedBalancerProOpenCL.ofx.bundle"
$BUNDLE_PATH = "$BUILD_DIR/$BUNDLE_NAME"
$WIN64_PATH = "$BUNDLE_PATH/Contents/Win64"

if (Test-Path "$WIN64_PATH/Release/FadedBalancerProOpenCL.ofx") {
    Write-Host "  Moving binary from Release subdirectory..."
    Copy-Item -Path "$WIN64_PATH/Release/FadedBalancerProOpenCL.ofx" -Destination "$WIN64_PATH/FadedBalancerProOpenCL.ofx" -Force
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
Write-Host ""
Write-Host "Plugin Information:" -ForegroundColor Yellow
Write-Host "  Name: FadedBalancerPro OpenCL"
Write-Host "  Type: OpenCL GPU Acceleration"
Write-Host "  Compatible with: AMD GPUs, Intel GPUs, and other OpenCL 1.2+ devices"
Write-Host ""
Write-Host "To verify OpenCL devices are detected, you can use:" -ForegroundColor Yellow
Write-Host "  clinfo (if installed)" -ForegroundColor Gray


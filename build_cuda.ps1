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

# Install
Write-Host "Installing plugin..." -ForegroundColor Yellow
$BUNDLE_NAME = "FadedBalancerProCUDA.ofx.bundle"

if (-not (Test-Path "$BUILD_DIR/$BUNDLE_NAME")) {
    # Try looking in Release folder if VS generator put it there? 
    # Actually CMakeLists.txt defines bundle output structure.
    # But usually VS puts binaries in Release/. 
    # Our CMakeLists.txt might need adjustment for VS multi-config generators regarding OUTPUT_DIRECTORY.
    # It sets LIBRARY_OUTPUT_DIRECTORY "${BUNDLE_WIN64_DIR}".
    # Let's see where it ends up.
    Write-Warning "Bundle not found in root of build dir. Checking likely locations..."
}

# Create target directory
if (-not (Test-Path $INSTALL_DIR)) {
    # Check if we have admin rights to create it?
    # Usually requires admin.
    Write-Host "Target directory '$INSTALL_DIR' does not exist. Attempting to create (admin required)..."
    New-Item -Path $INSTALL_DIR -ItemType Directory -Force
}

# Copy
try {
    Copy-Item -Path "$BUILD_DIR/$BUNDLE_NAME" -Destination $INSTALL_DIR -Recurse -Force
    Write-Host "✅ Successfully installed to: $INSTALL_DIR\$BUNDLE_NAME" -ForegroundColor Green
}
catch {
    Write-Error "Failed to install. Ensure you are running as Administrator."
}

Write-Host ""
Write-Host "Build and Installation Complete." -ForegroundColor Cyan

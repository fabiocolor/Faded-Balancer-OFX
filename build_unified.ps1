# FadedBalancer Pro - Windows Unified Build and Install Script
# Builds and installs a single plugin with CUDA + OpenCL + CPU support
#
# Usage: .\build_unified.ps1 [-NoInstall] [-EnableLogging]
#

param(
    [switch]$NoInstall,
    [switch]$EnableLogging
)

$ErrorActionPreference = "Stop"

$SCRIPT_DIR = $PSScriptRoot
$BUILD_DIR = "$SCRIPT_DIR/build_unified"
$SYSTEM_INSTALL_DIR = "C:\Program Files\Common Files\OFX\Plugins"

Write-Host "=============================================" -ForegroundColor Cyan
Write-Host "FadedBalancer Pro - Unified Build (Windows)" -ForegroundColor Cyan
Write-Host "============================================="
Write-Host ""
Write-Host "Building single plugin with multi-GPU support:" -ForegroundColor Yellow
Write-Host "  - CUDA when found at build time and enabled by the host"
Write-Host "  - OpenCL when found at build time and enabled by the host"
Write-Host "  - CPU when the host does not enable a compiled GPU backend"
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
$logFlag = if ($EnableLogging) { "ON" } else { "OFF" }
Write-Host "Configuring with CMake (logging by default: $logFlag)..." -ForegroundColor Yellow
Set-Location $BUILD_DIR
try {
    cmake .. "-DUSE_UNIFIED=ON" "-DENABLE_LOGGING_BY_DEFAULT=$logFlag" -A x64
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

Write-Host ""
Write-Host "Build Complete!" -ForegroundColor Green
Write-Host ""
Write-Host "Plugin Information:" -ForegroundColor Yellow
Write-Host "  Name: FadedBalancerPro"
Write-Host "  Type: Unified Multi-GPU"
Write-Host "  Location: $BUNDLE_PATH"

if ($hasCUDA) {
    Write-Host "  OK CUDA support: ENABLED (NVIDIA GPUs)" -ForegroundColor Green
}
if ($hasOpenCL) {
    Write-Host "  OK OpenCL support: ENABLED (AMD/Intel GPUs)" -ForegroundColor Green
}
Write-Host "  OK CPU fallback: ALWAYS AVAILABLE" -ForegroundColor Green

Write-Host ""
Write-Host "The OFX host selects a backend compiled into this bundle:" -ForegroundColor Yellow
Write-Host "  - CUDA, OpenCL, or CPU"
Write-Host ""

if ($NoInstall) {
    Write-Host "Skipping system install (-NoInstall)." -ForegroundColor Yellow
    Write-Host "Bundle ready for packaging at: $BUNDLE_PATH" -ForegroundColor Green
    exit 0
}

# Install plugin
Write-Host "Installing plugin..." -ForegroundColor Cyan

$INSTALL_DIRS = @($SYSTEM_INSTALL_DIR)
$INSTALL_PATHS = $INSTALL_DIRS | ForEach-Object { Join-Path $_ $BUNDLE_NAME }

# Check if we're running as administrator
$isAdmin = ([Security.Principal.WindowsPrincipal] [Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)

if (-not $isAdmin) {
    Write-Host "Requesting administrator privileges..." -ForegroundColor Yellow
    $arguments = "-NoExit -File `"$PSCommandPath`""
    Start-Process powershell -ArgumentList $arguments -Verb RunAs
    exit
}

# Display plugin info
$ofxFile = Get-Item (Join-Path $BUNDLE_PATH "Contents\Win64\FadedBalancerPro.ofx")
Write-Host "Plugin to install:" -ForegroundColor Yellow
Write-Host "  Location: $BUNDLE_PATH"
Write-Host "  Build date: $($ofxFile.LastWriteTime)"
Write-Host "  Size: $(($ofxFile.Length/1MB).ToString('F2')) MB"
Write-Host ""

# Remove old version
foreach ($path in $INSTALL_PATHS) {
    if (Test-Path $path) {
        Write-Host "Removing old version at $path..." -ForegroundColor Yellow
        Remove-Item -Path $path -Recurse -Force
    }
}

# Create install directory if needed
foreach ($dir in $INSTALL_DIRS) {
    if (-not (Test-Path $dir)) {
        Write-Host "Creating install directory: $dir" -ForegroundColor Yellow
        New-Item -Path $dir -ItemType Directory -Force | Out-Null
    }
}

# Install plugin
Write-Host "Installing plugin..." -ForegroundColor Cyan
foreach ($dir in $INSTALL_DIRS) {
    Copy-Item -Path $BUNDLE_PATH -Destination $dir -Recurse -Force
}

Write-Host ""
Write-Host "SUCCESS! Plugin built and installed." -ForegroundColor Green
Write-Host ""
Write-Host "Installation locations:" -ForegroundColor Cyan
$INSTALL_PATHS | ForEach-Object { Write-Host "  $_" }
Write-Host ""
Write-Host "Installed files (system path):" -ForegroundColor Cyan
$systemInstallPath = Join-Path $SYSTEM_INSTALL_DIR $BUNDLE_NAME
if (Test-Path $systemInstallPath) {
    Get-ChildItem (Join-Path $systemInstallPath "Contents\Win64") | ForEach-Object {
        $size = if ($_.Length -gt 1MB) { "$(($_.Length/1MB).ToString('F2')) MB" } else { "$(($_.Length/1KB).ToString('F1')) KB" }
        Write-Host "  $($_.Name) - $size"
    }
}

Write-Host ""
Write-Host "Plugin ready to use in:" -ForegroundColor Green
Write-Host "  • DaVinci Resolve"
Write-Host "  • Natron"
Write-Host "  • Any OFX-compatible host"
Write-Host ""
Write-Host "Please restart your video editing application to load the plugin." -ForegroundColor Yellow
Write-Host ""

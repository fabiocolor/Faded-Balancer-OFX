# FadedBalancer Pro - Dependency Installer
# Installs CMake, CUDA Toolkit, and VS Build Tools using winget.

$ErrorActionPreference = "Continue"

Write-Host "============================" -ForegroundColor Cyan
Write-Host "Dependency Installation Check" -ForegroundColor Cyan
Write-Host "============================"
Write-Host ""

# 1. CMake
if (Get-Command cmake -ErrorAction SilentlyContinue) {
    Write-Host "✅ CMake is already installed." -ForegroundColor Green
}
else {
    Write-Host "Installing CMake..." -ForegroundColor Yellow
    winget install -e --id Kitware.CMake
}

# 2. NVIDIA CUDA Toolkit
if (Get-Command nvcc -ErrorAction SilentlyContinue) {
    Write-Host "✅ NVIDIA CUDA Toolkit is already installed." -ForegroundColor Green
}
else {
    Write-Host "Installing NVIDIA CUDA Toolkit..." -ForegroundColor Yellow
    Write-Host "Please approve any UAC prompts..."
    winget install -e --id Nvidia.CUDA
    
    Write-Host "⚠️  IMPORTANT: You MUST restart your terminal (and potentially your PC) after CUDA installation for PATH changes to take effect." -ForegroundColor Red
}

# 3. Visual Studio C++ Tools
# We check if cl.exe is reachable or if the directory exists.
# Since cl.exe is not in PATH by default, we check common install paths.
$vsInstalled = ($null -ne (Get-Command vswhere -ErrorAction SilentlyContinue)) -or (Test-Path "C:\Program Files\Microsoft Visual Studio\2022") -or (Test-Path "C:\Program Files (x86)\Microsoft Visual Studio\2019")

if ($vsInstalled) {
    Write-Host "✅ Visual Studio appears to be installed." -ForegroundColor Green
}
else {
    Write-Host "Visual Studio not found. Installing VS 2022 Build Tools (C++ Workload)..." -ForegroundColor Yellow
    Write-Host "This will take some time..."
    winget install -e --id Microsoft.VisualStudio.2022.BuildTools --override "--add Microsoft.VisualStudio.Workload.VCTools --includeRecommended --passive"
}

Write-Host ""
Write-Host "Installation process completed." -ForegroundColor Cyan
Write-Host "Please RESTART your terminal/PowerShell session to pick up new PATH variables before building." -ForegroundColor Cyan

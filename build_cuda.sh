#!/bin/bash
# FadedBalancer Pro - CUDA Build Script for Linux
# Quick build script specifically for CUDA development

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$SCRIPT_DIR"

echo "=========================================="
echo "FadedBalancer Pro - CUDA Build (Linux)"
echo "=========================================="
echo ""

# Check for CUDA toolkit
if ! command -v nvcc &> /dev/null; then
    echo "❌ Error: CUDA toolkit not found!"
    echo "Please install CUDA toolkit 11.0 or later"
    echo "Visit: https://developer.nvidia.com/cuda-downloads"
    exit 1
fi

echo "✅ CUDA toolkit found: $(nvcc --version | grep release | awk '{print $5}' | sed 's/,//')"
echo ""

# Clean and rebuild
echo "🔨 Building CUDA version..."
echo "----------------------------------------"

mkdir -p build
cd build
rm -rf *

echo "  • Configuring with CMake..."
cmake -DUSE_CUDA=ON -DUSE_METAL=OFF .. || {
    echo "❌ CMake configuration failed"
    exit 1
}

echo "  • Compiling..."
make -j$(nproc) || {
    echo "❌ Compilation failed"
    exit 1
}

echo "  • Installing to OFX directories..."
mkdir -p ~/.local/share/OFX/Plugins
cp -R *.ofx.bundle ~/.local/share/OFX/Plugins/ 2>/dev/null || true

# Also install to system-wide location (requires sudo)
echo "  • Installing to system OFX directory..."
sudo mkdir -p /usr/OFX/Plugins 2>/dev/null || echo "    Warning: Could not create system directory"
sudo cp -R *.ofx.bundle /usr/OFX/Plugins/ 2>/dev/null || echo "    Warning: Could not install to system directory"
sudo chmod -R 755 /usr/OFX/Plugins/FadedBalancer* 2>/dev/null || echo "    Warning: Could not set permissions"

cd ..

echo "  ✅ CUDA build completed"
echo ""
echo "=========================================="
echo "📊 Build Summary:"
echo "  • CUDA Version: ~/.local/share/OFX/Plugins/FadedBalancerProCUDA.ofx.bundle"
echo "  • System Location: /usr/OFX/Plugins/FadedBalancerProCUDA.ofx.bundle"
echo ""
echo "🎬 Testing in DaVinci Resolve:"
echo "  1. Launch Resolve"
echo "  2. Create new project"
echo "  3. Go to Color page"
echo "  4. Add FadedBalancerPro CUDA node from Effects Library"
echo "  5. Try different presets (Kodachrome, Ektachrome, etc.)"
echo ""
echo "Plugin ID: com.fabiocolor.FadedBalancerCUDA"
echo "=========================================="

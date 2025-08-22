#!/bin/bash
# FadedBalancer Pro - macOS Specific Build Script
# Optimized for Apple Silicon (M1/M2/M3/M4) and Intel Macs

set -e

echo "🍎 FadedBalancer Pro - macOS Build System"
echo "=========================================="

# Detect system architecture
ARCH=$(uname -m)
if [ "$ARCH" = "arm64" ]; then
    echo "🚀 Building on Apple Silicon ($ARCH)"
    APPLE_SILICON=1
else
    echo "💻 Building on Intel Mac ($ARCH)"
    APPLE_SILICON=0
fi

# Build directories
BUILD_DIR="build_macOS"
PROJECT_ROOT="$(pwd)"

echo "📁 Project root: $PROJECT_ROOT"
echo "📁 Build directory: $BUILD_DIR"

# Clean previous build
if [ -d "$BUILD_DIR" ]; then
    echo "🧹 Cleaning previous build..."
    rm -rf "$BUILD_DIR"
fi

# Create build directory
mkdir -p "$BUILD_DIR"
cd "$BUILD_DIR"

echo "⚙️  Configuring CMake for macOS..."

# Use the existing CMakeLists.txt with macOS-specific flags
cmake \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_OSX_DEPLOYMENT_TARGET=10.14 \
    -DCMAKE_OSX_ARCHITECTURES="x86_64;arm64" \
    -DCMAKE_CXX_STANDARD=17 \
    -DCMAKE_CXX_FLAGS="-fvisibility=hidden -O3" \
    ..

echo "🔨 Building plugin..."
make -j$(sysctl -n hw.ncpu)

# Verify build
if [ -f "FadedBalancerPro.ofx.bundle/Contents/MacOS/FadedBalancerPro.ofx" ]; then
    echo "✅ Build successful!"
    
    # Check architecture
    echo "🔍 Verifying binary architecture..."
    file "FadedBalancerPro.ofx.bundle/Contents/MacOS/FadedBalancerPro.ofx"
    
    # Check symbols
    echo "🔍 Checking OFX symbols..."
    nm "FadedBalancerPro.ofx.bundle/Contents/MacOS/FadedBalancerPro.ofx" | grep -i ofx | head -5
    
    # Check GPU frameworks
    echo "🔍 Checking GPU framework dependencies..."
    otool -L "FadedBalancerPro.ofx.bundle/Contents/MacOS/FadedBalancerPro.ofx" | grep -E "(Metal|OpenCL|CoreGraphics)"
    
    echo ""
    echo "🎉 FadedBalancer Pro macOS build complete!"
    echo "📦 Bundle location: $BUILD_DIR/FadedBalancerPro.ofx.bundle"
    echo ""
    echo "🚀 Ready to install with: ./tools/install_plugin_macOS.sh"
    
else
    echo "❌ Build failed!"
    exit 1
fi

#!/bin/bash
# FadedBalancer Pro - OpenCL Build Script for Linux/macOS
# Quick build script specifically for OpenCL development

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$SCRIPT_DIR"

echo "============================================="
echo "FadedBalancer Pro - OpenCL Build"
echo "============================================="
echo ""

# Detect OS
if [[ "$OSTYPE" == "darwin"* ]]; then
    OS="macOS"
    INSTALL_DIR="$HOME/Library/OFX/Plugins"
    SYS_INSTALL_DIR="/Library/OFX/Plugins"
elif [[ "$OSTYPE" == "linux-gnu"* ]]; then
    OS="Linux"
    INSTALL_DIR="$HOME/.local/share/OFX/Plugins"
    SYS_INSTALL_DIR="/usr/OFX/Plugins"
else
    echo "❌ Error: Unsupported operating system"
    exit 1
fi

echo "Detected OS: $OS"
echo ""

# Check for OpenCL
echo "Checking for OpenCL support..."
if [[ "$OS" == "macOS" ]]; then
    # macOS has OpenCL built-in
    echo "✅ macOS has OpenCL support built-in"
elif [[ "$OS" == "Linux" ]]; then
    # Check for OpenCL on Linux
    if [ -f "/usr/lib/x86_64-linux-gnu/libOpenCL.so" ] || \
       [ -f "/usr/lib64/libOpenCL.so" ] || \
       command -v clinfo &> /dev/null; then
        echo "✅ OpenCL found"
        if command -v clinfo &> /dev/null; then
            echo "OpenCL Platforms:"
            clinfo -l 2>/dev/null || echo "  (clinfo failed to enumerate devices)"
        fi
    else
        echo "⚠️  Warning: OpenCL runtime not detected"
        echo "Install OpenCL ICD loader and drivers:"
        echo "  Ubuntu/Debian: sudo apt-get install ocl-icd-opencl-dev"
        echo "  Fedora/RHEL: sudo dnf install ocl-icd-devel"
        echo "  + GPU-specific drivers (AMD ROCm, Intel Compute Runtime, etc.)"
    fi
fi
echo ""

# Clean and rebuild
echo "🔨 Building OpenCL version..."
echo "---------------------------------------------"

mkdir -p build
cd build
rm -rf *

echo "  • Configuring with CMake..."
if [[ "$OS" == "macOS" ]]; then
    cmake -DUSE_OPENCL=ON -DUSE_METAL=OFF .. || {
        echo "❌ CMake configuration failed"
        exit 1
    }
else
    cmake -DUSE_OPENCL=ON .. || {
        echo "❌ CMake configuration failed"
        exit 1
    }
fi

echo "  • Compiling..."
if [[ "$OS" == "macOS" ]]; then
    make -j$(sysctl -n hw.ncpu) || {
        echo "❌ Compilation failed"
        exit 1
    }
else
    make -j$(nproc) || {
        echo "❌ Compilation failed"
        exit 1
    }
fi

echo "  • Installing to OFX directories..."
mkdir -p "$INSTALL_DIR"
cp -R *.ofx.bundle "$INSTALL_DIR/" 2>/dev/null || true

# Also install to system-wide location (requires sudo)
if [[ "$OS" == "Linux" ]]; then
    echo "  • Installing to system OFX directory..."
    sudo mkdir -p "$SYS_INSTALL_DIR" 2>/dev/null || echo "    Warning: Could not create system directory"
    sudo cp -R *.ofx.bundle "$SYS_INSTALL_DIR/" 2>/dev/null || echo "    Warning: Could not install to system directory"
    sudo chmod -R 755 "$SYS_INSTALL_DIR"/FadedBalancer* 2>/dev/null || echo "    Warning: Could not set permissions"
fi

cd ..

echo "  ✅ OpenCL build completed"
echo ""
echo "============================================="
echo "📊 Build Summary:"
echo "  • OpenCL Version: $INSTALL_DIR/FadedBalancerProOpenCL.ofx.bundle"
if [[ "$OS" == "Linux" ]]; then
    echo "  • System Location: $SYS_INSTALL_DIR/FadedBalancerProOpenCL.ofx.bundle"
fi
echo ""
echo "🎬 Testing in DaVinci Resolve:"
echo "  1. Launch Resolve"
echo "  2. Create new project"
echo "  3. Go to Color page"
echo "  4. Add FadedBalancerPro OpenCL node from Effects Library"
echo "  5. Try different presets (Kodachrome, Ektachrome, etc.)"
echo ""
echo "Plugin ID: com.fabiocolor.FadedBalancerOpenCL"
echo "Compatible GPUs: AMD, Intel, and other OpenCL 1.2+ devices"
echo ""
echo "To verify OpenCL devices:"
if command -v clinfo &> /dev/null; then
    echo "  clinfo"
else
    echo "  Install clinfo: sudo apt-get install clinfo (Linux)"
fi
echo "============================================="

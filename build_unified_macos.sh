#!/bin/bash
################################################################################
# Build script for FadedBalancer PRO - Unified Multi-GPU Version (macOS)
# Supports: Metal + OpenCL + CPU fallback
#
# This script builds a single unified plugin that automatically detects
# and uses the best available GPU backend at runtime.
#
# Usage:
#   ./build_unified_macos.sh [options]
#
# Options:
#   --clean      Clean build directory before building
#   --install    Install plugin to ~/Library/OFX/Plugins after building
#   --release    Build in release mode (default is release)
#   --debug      Build in debug mode with symbols
#   --help       Show this help message
#
################################################################################

set -e  # Exit on error

# Parse command line arguments
CLEAN_BUILD=0
INSTALL_PLUGIN=0
BUILD_TYPE="Release"

while [[ $# -gt 0 ]]; do
    case $1 in
        --clean)
            CLEAN_BUILD=1
            shift
            ;;
        --install)
            INSTALL_PLUGIN=1
            shift
            ;;
        --debug)
            BUILD_TYPE="Debug"
            shift
            ;;
        --release)
            BUILD_TYPE="Release"
            shift
            ;;
        --help)
            grep '^#' "$0" | tail -n +2 | head -n -1 | cut -c 3-
            exit 0
            ;;
        *)
            echo "Unknown option: $1"
            echo "Use --help for usage information"
            exit 1
            ;;
    esac
done

# Build directory
BUILD_DIR="build_unified"

echo "================================"
echo "FadedBalancer PRO - Unified Build"
echo "================================"
echo "Build Type: $BUILD_TYPE"
echo "Platform: macOS (Universal Binary: arm64 + x86_64)"
echo "GPU Backends:"
echo "  - Metal (Apple GPUs) - Primary"
echo "  - OpenCL (AMD/Intel/NVIDIA) - Fallback"
echo "  - CPU - Always available"
echo ""

# Clean build directory if requested
if [ $CLEAN_BUILD -eq 1 ]; then
    echo "Cleaning build directory..."
    rm -rf "$BUILD_DIR"
fi

# Create build directory
mkdir -p "$BUILD_DIR"
cd "$BUILD_DIR"

# Configure with CMake
echo "Configuring CMake..."
cmake .. \
    -DCMAKE_BUILD_TYPE=$BUILD_TYPE \
    -DUSE_UNIFIED=ON \
    -DUSE_CUDA=OFF \
    -DUSE_OPENCL=OFF \
    -DUSE_METAL=OFF \
    -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"

# Build
echo ""
echo "Building plugin..."
cmake --build . --config $BUILD_TYPE -j$(sysctl -n hw.ncpu)

# Check if build was successful
if [ $? -eq 0 ]; then
    echo ""
    echo "✓ Build successful!"
    echo ""
    echo "Plugin location:"
    BUNDLE_PATH="$(pwd)/FadedBalancerPro.ofx.bundle"
    echo "  $BUNDLE_PATH"

    # Show bundle structure
    echo ""
    echo "Bundle structure:"
    ls -lh "$BUNDLE_PATH/Contents/MacOS/"
    if [ -d "$BUNDLE_PATH/Contents/Resources" ]; then
        echo ""
        echo "Resources:"
        ls -lh "$BUNDLE_PATH/Contents/Resources/"
    fi

    # Install if requested
    if [ $INSTALL_PLUGIN -eq 1 ]; then
        echo ""
        echo "Installing plugin..."
        INSTALL_DIR="$HOME/Library/OFX/Plugins"
        mkdir -p "$INSTALL_DIR"

        # Remove old version if exists
        if [ -d "$INSTALL_DIR/FadedBalancerPro.ofx.bundle" ]; then
            echo "  Removing old version..."
            rm -rf "$INSTALL_DIR/FadedBalancerPro.ofx.bundle"
        fi

        # Copy new version
        echo "  Copying to $INSTALL_DIR..."
        cp -R "$BUNDLE_PATH" "$INSTALL_DIR/"

        echo "✓ Plugin installed successfully!"
        echo ""
        echo "Installation location:"
        echo "  $INSTALL_DIR/FadedBalancerPro.ofx.bundle"
        echo ""
        echo "The plugin will automatically detect and use:"
        echo "  1. Metal (if available) - Best performance on Apple Silicon"
        echo "  2. OpenCL (if available) - Good performance on AMD/Intel GPUs"
        echo "  3. CPU (always available) - Fallback option"
    else
        echo ""
        echo "To install the plugin, run:"
        echo "  cp -R \"$BUNDLE_PATH\" \"$HOME/Library/OFX/Plugins/\""
        echo ""
        echo "Or rebuild with --install flag:"
        echo "  ./build_unified_macos.sh --install"
    fi

    echo ""
    echo "Done!"
else
    echo ""
    echo "✗ Build failed!"
    exit 1
fi

#!/bin/bash
################################################################################
# Build and Install script for FadedBalancer PRO - Unified Multi-GPU Version (macOS/Linux)
# Supports: Metal + OpenCL + CPU fallback (macOS) or CUDA + OpenCL + CPU (Linux)
#
# This script builds and installs one plug-in with the backends found at build
# time. The OFX host selects the backend used for each render.
#
# Usage:
#   ./build_unified_macos.sh [options]
#
# Options:
#   --clean      Clean build directory before building
#   --release    Build in release mode (default is release)
#   --debug      Build in debug mode with symbols
#   --no-install Build bundle only without installing to system OFX folder
#   --help       Show this help message
#
################################################################################

set -e  # Exit on error

# Parse command line arguments
CLEAN_BUILD=0
BUILD_TYPE="Release"
SKIP_INSTALL=0

while [[ $# -gt 0 ]]; do
    case $1 in
        --clean)
            CLEAN_BUILD=1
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
        --no-install)
            SKIP_INSTALL=1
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
echo "  - Metal (Apple GPUs) when enabled by the host"
echo "  - OpenCL when found at build time and enabled by the host"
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
ENABLE_LOGGING="OFF"
if [ "$BUILD_TYPE" = "Debug" ]; then
    ENABLE_LOGGING="ON"
fi
echo "Configuring CMake (logging by default: $ENABLE_LOGGING)..."
cmake .. \
    -DCMAKE_BUILD_TYPE=$BUILD_TYPE \
    -DUSE_UNIFIED=ON \
    -DENABLE_LOGGING_BY_DEFAULT=$ENABLE_LOGGING \
    -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"

# Build
echo ""
echo "Building plugin..."
JOBS="$(sysctl -n hw.ncpu 2>/dev/null || nproc 2>/dev/null || echo 4)"
cmake --build . --config $BUILD_TYPE -j"$JOBS"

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
    if [[ "$OSTYPE" == "darwin"* ]]; then
        ls -lh "$BUNDLE_PATH/Contents/MacOS/" 2>/dev/null || echo "  (Plugin files present)"
    elif [[ "$OSTYPE" == "linux-gnu"* ]]; then
        ls -lh "$BUNDLE_PATH/Contents/Linux-x86-64/" 2>/dev/null || echo "  (Plugin files present)"
    fi
    if [ -d "$BUNDLE_PATH/Contents/Resources" ]; then
        echo ""
        echo "Resources:"
        ls -lh "$BUNDLE_PATH/Contents/Resources/"
    fi

    if [ $SKIP_INSTALL -eq 1 ]; then
        echo ""
        echo "Skipping system install (--no-install)."
        echo "Done!"
        exit 0
    fi

    # Install plugin
    echo ""
    echo "Installing plugin..."

    BUNDLE_NAME="FadedBalancerPro.ofx.bundle"

    # Detect platform and set install directory
    if [[ "$OSTYPE" == "darwin"* ]]; then
        # macOS
        SYSTEM_PLUGIN_DIR="/Library/OFX/Plugins"
        OFX_FILE="$BUNDLE_PATH/Contents/MacOS/FadedBalancerPro.ofx"
    elif [[ "$OSTYPE" == "linux-gnu"* ]]; then
        # Linux
        SYSTEM_PLUGIN_DIR="/usr/OFX/Plugins"
        OFX_FILE="$BUNDLE_PATH/Contents/Linux-x86-64/FadedBalancerPro.ofx"
    else
        echo "❌ ERROR: Unsupported platform: $OSTYPE"
        exit 1
    fi

    INSTALL_PATH="$SYSTEM_PLUGIN_DIR/$BUNDLE_NAME"

    # Display plugin info
    if [ -f "$OFX_FILE" ]; then
        FILE_SIZE=$(du -h "$OFX_FILE" | cut -f1)
        if [[ "$OSTYPE" == "darwin"* ]]; then
            FILE_DATE=$(stat -f "%Sm" -t "%Y-%m-%d %H:%M:%S" "$OFX_FILE" 2>/dev/null || date -r "$OFX_FILE" "+%Y-%m-%d %H:%M:%S")
        else
            FILE_DATE=$(stat -c "%y" "$OFX_FILE" 2>/dev/null | cut -d' ' -f1,2 | cut -d'.' -f1 || date -r "$OFX_FILE" "+%Y-%m-%d %H:%M:%S" 2>/dev/null || ls -l "$OFX_FILE" | awk '{print $6, $7, $8}')
        fi
        echo "Plugin to install:"
        echo "  Location: $BUNDLE_PATH"
        echo "  Build date: $FILE_DATE"
        echo "  Size: $FILE_SIZE"
        echo ""
    fi

    # Install plugin (use osascript on macOS for GUI password prompt; sudo on Linux)
    echo "Installing plugin..."
    if [[ "$OSTYPE" == "darwin"* ]]; then
        INSTALL_SCRIPT="mkdir -p '$SYSTEM_PLUGIN_DIR' && rm -rf '$INSTALL_PATH' && cp -R '$BUNDLE_PATH' '$SYSTEM_PLUGIN_DIR/' && chmod -R 755 '$INSTALL_PATH' && rm -f '$INSTALL_PATH/Contents/Info.plist' 2>/dev/null; rm -f '$INSTALL_PATH/Contents/PkgInfo' 2>/dev/null; true"
        if ! osascript -e "do shell script \"$INSTALL_SCRIPT\" with administrator privileges"; then
            echo "Installation failed (user may have cancelled the password prompt)."
            exit 1
        fi
    else
        echo "Creating system plugin directory..."
        sudo mkdir -p "$SYSTEM_PLUGIN_DIR"
        if [ -d "$INSTALL_PATH" ]; then
            echo "Removing old version..."
            sudo rm -rf "$INSTALL_PATH"
        fi
        echo "Installing plugin..."
        sudo cp -R "$BUNDLE_PATH" "$SYSTEM_PLUGIN_DIR/"
        echo "Setting permissions..."
        sudo chmod -R 755 "$INSTALL_PATH"
    fi

    echo ""
    echo "✅ SUCCESS! Plugin built and installed."
    echo ""
    echo "Installation location:"
    echo "  $INSTALL_PATH"
    echo ""
    echo "Installed files:"
    if [[ "$OSTYPE" == "darwin"* ]]; then
        ls -lh "$INSTALL_PATH/Contents/MacOS"/*.ofx 2>/dev/null || echo "  (Plugin files present)"
    else
        ls -lh "$INSTALL_PATH/Contents/Linux-x86-64"/*.ofx 2>/dev/null || echo "  (Plugin files present)"
    fi

    echo ""
    echo "Plugin ready to use in:"
    echo "  • DaVinci Resolve"
    echo "  • Natron"
    echo "  • Any OFX-compatible host"
    echo ""
    echo "Please restart your video editing application to load the plugin."
    echo ""
    echo "Done!"
else
    echo ""
    echo "✗ Build failed!"
    exit 1
fi

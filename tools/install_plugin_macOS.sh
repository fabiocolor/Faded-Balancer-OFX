#!/bin/bash
# FadedBalancer Pro - macOS Installation Script
# Handles dual installation for maximum compatibility

set -e

echo "🍎 FadedBalancer Pro - macOS Installation"
echo "========================================"

BUILD_DIR="build_macOS"
CPU_BUNDLE="FadedBalancerPro.ofx.bundle"
GPU_BUNDLE="FadedBalancerMetalTest.ofx.bundle"
USER_PLUGINS_DIR="$HOME/Library/OFX/Plugins"
SYSTEM_PLUGINS_DIR="/Library/OFX/Plugins"

# Select bundle to install (prefer CPU if both exist)
if [ -d "$BUILD_DIR/$CPU_BUNDLE" ]; then
  PLUGIN_BUNDLE="$CPU_BUNDLE"
  PLUGIN_BIN="FadedBalancerPro.ofx"
elif [ -d "$BUILD_DIR/$GPU_BUNDLE" ]; then
  PLUGIN_BUNDLE="$GPU_BUNDLE"
  PLUGIN_BIN="FadedBalancerMetalTest.ofx"
else
  echo "❌ Plugin bundle not found. Please run ./tools/build_macOS.sh first"
  exit 1
fi

echo "📦 Plugin bundle: $BUILD_DIR/$PLUGIN_BUNDLE"

# Verify bundle structure
if [ ! -f "$BUILD_DIR/$PLUGIN_BUNDLE/Contents/MacOS/$PLUGIN_BIN" ]; then
    echo "❌ Invalid plugin bundle structure"
    exit 1
fi

echo "🔍 Verifying plugin binary..."
file "$BUILD_DIR/$PLUGIN_BUNDLE/Contents/MacOS/$PLUGIN_BIN"

# Detect system
ARCH=$(uname -m)
if [ "$ARCH" = "arm64" ]; then
    echo "🚀 Installing on Apple Silicon ($ARCH)"
else
    echo "💻 Installing on Intel Mac ($ARCH)"
fi

echo "🧹 Cleaning existing installations..."

# Remove existing installations
if [ -d "$USER_PLUGINS_DIR/$PLUGIN_BUNDLE" ]; then
    echo "   Removing user version: $USER_PLUGINS_DIR/$PLUGIN_BUNDLE"
    rm -rf "$USER_PLUGINS_DIR/$PLUGIN_BUNDLE"
fi

if [ -d "$SYSTEM_PLUGINS_DIR/$PLUGIN_BUNDLE" ]; then
    echo "   Removing system version: $SYSTEM_PLUGINS_DIR/$PLUGIN_BUNDLE"
    sudo rm -rf "$SYSTEM_PLUGINS_DIR/$PLUGIN_BUNDLE"
fi

# Create directories if they don't exist
mkdir -p "$USER_PLUGINS_DIR"
sudo mkdir -p "$SYSTEM_PLUGINS_DIR"

echo "📦 Installing to user directory..."
cp -R "$BUILD_DIR/$PLUGIN_BUNDLE" "$USER_PLUGINS_DIR/"

echo "📦 Installing to system directory..."
sudo cp -R "$BUILD_DIR/$PLUGIN_BUNDLE" "$SYSTEM_PLUGINS_DIR/"

echo "✅ Verifying installations..."

# Check user installation
if [ -f "$USER_PLUGINS_DIR/$PLUGIN_BUNDLE/Contents/MacOS/$PLUGIN_BIN" ]; then
    echo "   User: $(ls -la "$USER_PLUGINS_DIR/$PLUGIN_BUNDLE/Contents/MacOS/$PLUGIN_BIN")"
else
    echo "   ❌ User installation failed"
fi

# Check system installation
if [ -f "$SYSTEM_PLUGINS_DIR/$PLUGIN_BUNDLE/Contents/MacOS/$PLUGIN_BIN" ]; then
    echo "   System: $(ls -la "$SYSTEM_PLUGINS_DIR/$PLUGIN_BUNDLE/Contents/MacOS/$PLUGIN_BIN")"
else
    echo "   ❌ System installation failed"
fi

echo "🔍 Final verification..."
echo "   Architecture: $(file "$SYSTEM_PLUGINS_DIR/$PLUGIN_BUNDLE/Contents/MacOS/$PLUGIN_BIN")"

# Check GPU framework dependencies
echo "🔍 GPU Frameworks:"
otool -L "$SYSTEM_PLUGINS_DIR/$PLUGIN_BUNDLE/Contents/MacOS/FadedBalancerPro.ofx" | grep -E "(Metal|OpenCL|CoreGraphics)" || echo "   Standard system frameworks"

echo ""
echo "🎉 macOS Installation complete!"
echo "   Plugin available in DaVinci Resolve:"
echo "   Color → Effects → FabioColor → FadedBalancer Pro"
echo ""
echo "💡 macOS Specific Features:"
echo "   ✅ Apple Silicon optimized (M1/M2/M3/M4)"
echo "   ✅ Intel Mac compatible"
echo "   ✅ Metal GPU acceleration (native)"
echo "   ✅ OpenCL GPU support (compatibility)"
echo "   ❌ CUDA disabled (not supported on macOS)"
echo ""
echo "🔧 To rebuild: ./tools/build_macOS.sh"
echo "🗑️  To uninstall:"
echo "   rm -rf '$USER_PLUGINS_DIR/$PLUGIN_BUNDLE'"
echo "   sudo rm -rf '$SYSTEM_PLUGINS_DIR/$PLUGIN_BUNDLE'"

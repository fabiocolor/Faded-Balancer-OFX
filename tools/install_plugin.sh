#!/bin/bash

# OFX Plugin Installation Script for FadedBalancer Pro
# Ensures proper installation to both user and system directories

set -e

PLUGIN_NAME="FadedBalancerPro.ofx.bundle"
BUILD_DIR="$(dirname "$0")/../build"
SYSTEM_OFX_DIR="/Library/OFX/Plugins"
USER_OFX_DIR="$HOME/Library/OFX/Plugins"

echo "🔧 Installing FadedBalancer Pro OFX Plugin..."

# Check if built plugin exists
if [ ! -d "$BUILD_DIR/$PLUGIN_NAME" ]; then
    echo "❌ Error: Plugin not found at $BUILD_DIR/$PLUGIN_NAME"
    echo "   Please build the plugin first with: cd build && make"
    exit 1
fi

# Verify plugin binary has correct extension
if [ ! -f "$BUILD_DIR/$PLUGIN_NAME/Contents/MacOS/FadedBalancerPro.ofx" ]; then
    echo "❌ Error: Plugin binary missing .ofx extension"
    echo "   Expected: FadedBalancerPro.ofx"
    exit 1
fi

# Create user OFX directory if it doesn't exist
mkdir -p "$USER_OFX_DIR"

# Remove any existing versions to prevent conflicts
echo "🧹 Cleaning existing installations..."
if [ -d "$USER_OFX_DIR/$PLUGIN_NAME" ]; then
    echo "   Removing user version: $USER_OFX_DIR/$PLUGIN_NAME"
    rm -rf "$USER_OFX_DIR/$PLUGIN_NAME"
fi

if [ -d "$SYSTEM_OFX_DIR/$PLUGIN_NAME" ]; then
    echo "   Removing system version: $SYSTEM_OFX_DIR/$PLUGIN_NAME"
    sudo rm -rf "$SYSTEM_OFX_DIR/$PLUGIN_NAME"
fi

# Install to both locations
echo "📦 Installing to user directory..."
cp -R "$BUILD_DIR/$PLUGIN_NAME" "$USER_OFX_DIR/"

echo "📦 Installing to system directory..."
sudo cp -R "$BUILD_DIR/$PLUGIN_NAME" "$SYSTEM_OFX_DIR/"

# Verify installations
echo "✅ Verifying installations..."
echo "   User: $(ls -la "$USER_OFX_DIR/$PLUGIN_NAME/Contents/MacOS/" 2>/dev/null | grep .ofx || echo 'NOT FOUND')"
echo "   System: $(ls -la "$SYSTEM_OFX_DIR/$PLUGIN_NAME/Contents/MacOS/" 2>/dev/null | grep .ofx || echo 'NOT FOUND')"

# Check binary architecture
echo "🔍 Binary architecture:"
file "$SYSTEM_OFX_DIR/$PLUGIN_NAME/Contents/MacOS/FadedBalancerPro.ofx"

echo ""
echo "🎉 Installation complete!"
echo "   Plugin should now be available in DaVinci Resolve:"
echo "   Color → Effects → FabioColor → FadedBalancer Pro"
echo ""
echo "💡 To reinstall, run this script again."
echo "💡 To uninstall, remove from both directories:"
echo "   rm -rf '$USER_OFX_DIR/$PLUGIN_NAME'"
echo "   sudo rm -rf '$SYSTEM_OFX_DIR/$PLUGIN_NAME'"

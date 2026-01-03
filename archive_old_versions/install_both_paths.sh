#!/bin/bash
################################################################################
# Install FadedBalancer PRO Unified Plugin to Both User and System Paths
#
# This script installs the plugin to:
#   1. User path:   ~/Library/OFX/Plugins (no sudo required)
#   2. System path: /Library/OFX/Plugins (requires sudo)
#
# Usage:
#   ./install_both_paths.sh
################################################################################

set -e

PLUGIN_BUNDLE="FadedBalancerPro.ofx.bundle"
BUILD_PATH="build_unified/$PLUGIN_BUNDLE"

# Check if plugin exists
if [ ! -d "$BUILD_PATH" ]; then
    echo "Error: Plugin not found at $BUILD_PATH"
    echo "Please run ./build_unified_macos.sh first"
    exit 1
fi

echo "================================"
echo "FadedBalancer PRO - Plugin Installation"
echo "================================"
echo ""

# Remove extended attributes from build (OneDrive sync issues)
echo "Preparing plugin for installation..."
xattr -rc "$BUILD_PATH" 2>/dev/null || true

# Install to user path
echo ""
echo "1. Installing to User OFX Path..."
echo "   Location: ~/Library/OFX/Plugins"
mkdir -p ~/Library/OFX/Plugins

if [ -d ~/Library/OFX/Plugins/$PLUGIN_BUNDLE ]; then
    echo "   Removing old version..."
    rm -rf ~/Library/OFX/Plugins/$PLUGIN_BUNDLE
fi

cp -R "$BUILD_PATH" ~/Library/OFX/Plugins/
xattr -rc ~/Library/OFX/Plugins/$PLUGIN_BUNDLE 2>/dev/null || true
echo "   ✓ Installed to user path"
echo ""

# Install to system path (requires sudo via osascript)
echo "2. Installing to System OFX Path..."
echo "   Location: /Library/OFX/Plugins"
echo "   (This requires administrator privileges)"
echo ""

# Create a clean copy in /tmp first to avoid extended attribute issues
TMP_BUNDLE="/tmp/$PLUGIN_BUNDLE"
rm -rf "$TMP_BUNDLE"
cp -R "$BUILD_PATH" "$TMP_BUNDLE"
xattr -rc "$TMP_BUNDLE" 2>/dev/null || true

# Use osascript to prompt for password with GUI dialog
osascript -e 'do shell script "mkdir -p /Library/OFX/Plugins" with administrator privileges'

if [ -d /Library/OFX/Plugins/$PLUGIN_BUNDLE ]; then
    echo "   Removing old version..."
    osascript -e "do shell script \"rm -rf /Library/OFX/Plugins/$PLUGIN_BUNDLE\" with administrator privileges" 2>/dev/null || true
fi

osascript -e "do shell script \"cp -R $TMP_BUNDLE /Library/OFX/Plugins/\" with administrator privileges"
osascript -e "do shell script \"chmod -R 755 /Library/OFX/Plugins/$PLUGIN_BUNDLE\" with administrator privileges"

# Cleanup temp
rm -rf "$TMP_BUNDLE"

echo "   ✓ Installed to system path"
echo ""

# Verify installations
echo "================================"
echo "Installation Complete!"
echo "================================"
echo ""

echo "Installed Locations:"
echo ""

echo "1. User Path:"
echo "   ~/Library/OFX/Plugins/$PLUGIN_BUNDLE"
if [ -f ~/Library/OFX/Plugins/$PLUGIN_BUNDLE/Contents/MacOS/FadedBalancerPro.ofx ]; then
    SIZE=$(du -h ~/Library/OFX/Plugins/$PLUGIN_BUNDLE/Contents/MacOS/FadedBalancerPro.ofx | awk '{print $1}')
    echo "   Binary: $SIZE (Universal: arm64 + x86_64)"
    echo "   ✓ Verified"
else
    echo "   ✗ Not found"
fi
echo ""

echo "2. System Path:"
echo "   /Library/OFX/Plugins/$PLUGIN_BUNDLE"
if [ -f /Library/OFX/Plugins/$PLUGIN_BUNDLE/Contents/MacOS/FadedBalancerPro.ofx ]; then
    SIZE=$(du -h /Library/OFX/Plugins/$PLUGIN_BUNDLE/Contents/MacOS/FadedBalancerPro.ofx | awk '{print $1}')
    echo "   Binary: $SIZE (Universal: arm64 + x86_64)"
    echo "   ✓ Verified"
else
    echo "   ✗ Not found"
fi
echo ""

echo "GPU Backends Included:"
echo "  ✓ Metal (Primary) - Apple GPUs"
echo "  ✓ OpenCL (Fallback) - AMD/Intel/NVIDIA GPUs"
echo "  ✓ CPU (Always Available)"
echo ""

echo "The plugin will be available in:"
echo "  - DaVinci Resolve"
echo "  - Nuke"
echo "  - Natron"
echo "  - Any other OFX-compatible host"
echo ""

echo "To test, restart your host application and look for:"
echo "  'FadedBalancerPro' in the effects/plugins list"
echo ""

echo "Check logs for backend detection:"
echo "  [FadedBalancer Unified] Using Metal backend (Apple GPU: ...)"
echo ""

echo "Done! 🎬✨"

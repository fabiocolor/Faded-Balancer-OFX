#!/bin/bash
# Install plugins to system folder using osascript (requires admin password)

echo "Installing FadedBalancer Pro plugins to system folder..."
echo "This requires administrator privileges."
echo ""

# Get absolute paths
USER_PLUGIN_DIR="$HOME/Library/OFX/Plugins"
SYSTEM_PLUGIN_DIR="/Library/OFX/Plugins"
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

# Create system directory if it doesn't exist
osascript -e "do shell script \"mkdir -p $SYSTEM_PLUGIN_DIR\" with administrator privileges" 2>/dev/null || {
    echo "❌ Failed to create system directory"
    exit 1
}

# Copy plugins using osascript
echo "Copying FadedBalancerPro.ofx.bundle..."
osascript -e "do shell script \"cp -R '$USER_PLUGIN_DIR/FadedBalancerPro.ofx.bundle' '$SYSTEM_PLUGIN_DIR/'\" with administrator privileges" 2>/dev/null || {
    echo "❌ Failed to copy CPU plugin"
    exit 1
}

echo "Copying FadedBalancerProMetal.ofx.bundle..."
osascript -e "do shell script \"cp -R '$USER_PLUGIN_DIR/FadedBalancerProMetal.ofx.bundle' '$SYSTEM_PLUGIN_DIR/'\" with administrator privileges" 2>/dev/null || {
    echo "❌ Failed to copy Metal plugin"
    exit 1
}

# Set permissions
echo "Setting permissions..."
osascript -e "do shell script \"chmod -R 755 $SYSTEM_PLUGIN_DIR/FadedBalancerPro*.ofx.bundle\" with administrator privileges" 2>/dev/null || {
    echo "⚠️  Warning: Could not set permissions"
}

# Clean up bundle metadata
echo "Cleaning up bundle metadata..."
osascript -e "do shell script \"rm -f $SYSTEM_PLUGIN_DIR/FadedBalancerPro*.ofx.bundle/Contents/Info.plist\" with administrator privileges" 2>/dev/null || true
osascript -e "do shell script \"rm -f $SYSTEM_PLUGIN_DIR/FadedBalancerPro*.ofx.bundle/Contents/PkgInfo\" with administrator privileges" 2>/dev/null || true

echo ""
echo "✅ Plugins installed to system folder:"
osascript -e "do shell script \"ls -lh $SYSTEM_PLUGIN_DIR/FadedBalancer*.ofx.bundle/Contents/MacOS/*.ofx\" with administrator privileges" 2>/dev/null || echo "   (Check manually: ls -lh $SYSTEM_PLUGIN_DIR/FadedBalancer*.ofx.bundle/Contents/MacOS/*.ofx)"


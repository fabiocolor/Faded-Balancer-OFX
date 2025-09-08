#!/bin/bash
# Manual Plugin Installation Script for DaVinci Resolve

echo "=========================================="
echo "FadedBalancer Plugin Installation for DaVinci Resolve"
echo "=========================================="

# Check if plugins exist
if [ ! -d "$HOME/Library/OFX/Plugins/FadedBalancerPro.ofx.bundle" ]; then
    echo "❌ Plugins not found. Run ./build_and_test.sh first"
    exit 1
fi

echo "Installing plugins to system OFX directory..."
echo "You will be prompted for your admin password."

# Copy plugins to system directory
sudo cp -R "$HOME/Library/OFX/Plugins/FadedBalancerPro.ofx.bundle" /Library/OFX/Plugins/
sudo cp -R "$HOME/Library/OFX/Plugins/FadedBalancerMetalTest.ofx.bundle" /Library/OFX/Plugins/
sudo cp -R "$HOME/Library/OFX/Plugins/FadedBalancerProMetal.ofx.bundle" /Library/OFX/Plugins/

# Set proper permissions
sudo chmod -R 755 /Library/OFX/Plugins/FadedBalancerPro.ofx.bundle
sudo chmod -R 755 /Library/OFX/Plugins/FadedBalancerMetalTest.ofx.bundle
sudo chmod -R 755 /Library/OFX/Plugins/FadedBalancerProMetal.ofx.bundle

echo "✅ Plugins installed successfully!"
echo ""
echo "📋 Next steps:"
echo "1. Quit DaVinci Resolve completely (if running)"
echo "2. Launch DaVinci Resolve"  
echo "3. Go to Settings > Video Plugins"
echo "4. Look for 'FadedBalancerPro' and 'FadedBalancer Test Metal Fixed'"
echo "5. If not visible, try:"
echo "   - Click 'Disable All' then 'Enable All'"
echo "   - Restart DaVinci Resolve"
echo ""
echo "Plugin locations:"
echo "• CPU: /Library/OFX/Plugins/FadedBalancerPro.ofx.bundle"
echo "• GPU Test: /Library/OFX/Plugins/FadedBalancerMetalTest.ofx.bundle"
echo "• GPU Full: /Library/OFX/Plugins/FadedBalancerProMetal.ofx.bundle"
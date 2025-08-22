#!/bin/bash

# FadedBalancer Pro - Build Switcher
# Easily switch between CPU and GPU accelerated builds for testing

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(dirname "$SCRIPT_DIR")"
SRC_DIR="$PROJECT_ROOT/src"
BUILD_DIR="$PROJECT_ROOT/build"

echo "🔧 FadedBalancer Pro - Build Switcher"
echo ""

# Check current state
if [ -f "$SRC_DIR/FadedBalancerMinimal_macOS_GPU.cpp" ]; then
    CURRENT_BUILD="GPU-accelerated (macOS Metal + OpenCL)"
    GPU_AVAILABLE=true
else
    CURRENT_BUILD="CPU-accelerated (cross-platform)"
    GPU_AVAILABLE=false
fi

echo "📍 Current build: $CURRENT_BUILD"
echo ""

# Show options
echo "Available builds:"
echo "  1) GPU-accelerated (macOS Metal + OpenCL + CPU fallback)"
echo "  2) CPU-accelerated (cross-platform, proven working)"
echo ""

read -p "Select build (1 or 2, Enter for current): " choice

case $choice in
    1)
        if [ "$GPU_AVAILABLE" = true ]; then
            echo "✅ GPU build already active"
        else
            echo "🔄 Switching to GPU build..."
            # No action needed - GPU build is the default when file exists
        fi
        TARGET_BUILD="GPU"
        ;;
    2)
        echo "🔄 Switching to CPU build..."
        if [ -f "$SRC_DIR/FadedBalancerMinimal_macOS_GPU.cpp" ]; then
            mv "$SRC_DIR/FadedBalancerMinimal_macOS_GPU.cpp" "$SRC_DIR/FadedBalancerMinimal_macOS_GPU.cpp.disabled"
            echo "   GPU build temporarily disabled"
        fi
        TARGET_BUILD="CPU"
        ;;
    "")
        echo "✅ Keeping current build: $CURRENT_BUILD"
        exit 0
        ;;
    *)
        echo "❌ Invalid selection"
        exit 1
        ;;
esac

# Re-enable GPU build if switching to it
if [ "$TARGET_BUILD" = "GPU" ] && [ -f "$SRC_DIR/FadedBalancerMinimal_macOS_GPU.cpp.disabled" ]; then
    mv "$SRC_DIR/FadedBalancerMinimal_macOS_GPU.cpp.disabled" "$SRC_DIR/FadedBalancerMinimal_macOS_GPU.cpp"
    echo "   GPU build re-enabled"
fi

echo ""
echo "🔨 Building $TARGET_BUILD version..."

# Clean and rebuild
cd "$BUILD_DIR"
rm -rf CMakeFiles CMakeCache.txt
cmake .. && make

if [ $? -eq 0 ]; then
    echo ""
    echo "✅ Build successful!"
    echo ""
    read -p "Install this build? (y/N): " install_choice
    if [[ $install_choice =~ ^[Yy]$ ]]; then
        cd "$PROJECT_ROOT"
        ./tools/install_plugin.sh
    else
        echo "💡 To install later, run: ./tools/install_plugin.sh"
    fi
else
    echo "❌ Build failed!"
    exit 1
fi

echo ""
echo "🎉 Ready for testing in DaVinci Resolve!"
echo "   Location: Color → Effects → FabioColor → FadedBalancer Pro"

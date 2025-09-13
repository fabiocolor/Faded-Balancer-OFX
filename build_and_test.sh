#!/bin/bash
# FadedBalancer Pro - Build and Test Script
# Professional development workflow with integrated testing

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$SCRIPT_DIR"

echo "=========================================="
echo "FadedBalancer Pro - Build & Test Workflow"
echo "=========================================="
echo "Project: $PROJECT_ROOT"
echo ""

# Function to build a specific version
build_version() {
    local version_name="$1"
    local source_file="$2"
    local use_metal="$3"
    
    echo "🔨 Building $version_name..."
    echo "----------------------------------------"
    
    # Update CMakeLists.txt for the version
    sed -i.bak \
        -e "s|^set(SOURCE_FILE .*)|set(SOURCE_FILE \"$source_file\")|" \
        -e "s|^set(USE_METAL .*)|set(USE_METAL $use_metal)|" \
        CMakeLists.txt
    
    # Clean build
    cd build
    rm -rf *
    
    # Configure and build
    echo "  • Configuring..."
    cmake .. > /dev/null
    
    echo "  • Compiling..."
    make -j8 > /dev/null
    
    # Install to OFX directories
    echo "  • Installing..."
    mkdir -p ~/Library/OFX/Plugins
    cp -R *.ofx.bundle ~/Library/OFX/Plugins/

    # Clean up bundle metadata that can interfere with Resolve discovery
    for b in ~/Library/OFX/Plugins/*.ofx.bundle; do
      if [ -d "$b/Contents" ]; then
        rm -f "$b/Contents/Info.plist" "$b/Contents/PkgInfo" 2>/dev/null || true
      fi
    done
    
    # Also install to system-wide location for Resolve (requires admin)
    echo "  • Installing to system OFX directory (requires admin permissions)..."
    echo "    You may be prompted for your password..."
    osascript -e "do shell script \"mkdir -p /Library/OFX/Plugins\" with administrator privileges" 2>/dev/null || echo "    Warning: Could not create system directory"
    osascript -e "do shell script \"cp -R $PWD/*.ofx.bundle /Library/OFX/Plugins/\" with administrator privileges" 2>/dev/null || echo "    Warning: Could not install to system directory"
    osascript -e "do shell script \"chmod -R 755 /Library/OFX/Plugins/FadedBalancer*\" with administrator privileges" 2>/dev/null || echo "    Warning: Could not set permissions"
    
    cd ..
    echo "  ✅ $version_name build completed"
}

# Tests removed: keep function stub to avoid breaking workflows
run_tests() {
    echo ""
    echo "🧪 Automated tests have been removed. Skipping."
    echo "----------------------------------------"
    echo "Use manual testing in Resolve/Natron instead."
    return 0
}

# Parse command line arguments
BUILD_CPU=false
BUILD_GPU=false
BUILD_BOTH=false
TEST_TYPE="basic"
SKIP_TESTS=false

while [[ $# -gt 0 ]]; do
    case $1 in
        --cpu)
            BUILD_CPU=true
            shift
            ;;
        --gpu)
            BUILD_GPU=true
            shift
            ;;
        --both)
            BUILD_BOTH=true
            shift
            ;;
        --test=*)
            # Deprecated: tests removed
            TEST_TYPE="${1#*=}"
            shift
            ;;
        --skip-tests)
            # Deprecated: tests removed
            SKIP_TESTS=true
            shift
            ;;
        --help)
            echo "Usage: $0 [OPTIONS]"
            echo ""
            echo "Build Options:"
            echo "  --cpu          Build CPU version only"
            echo "  --gpu          Build GPU version only"
            echo "  --both         Build both versions (default)"
            echo ""
            echo "Tests:"
            echo "  Automated tests removed. Perform manual testing in hosts."
            echo ""
            echo "Examples:"
            echo "  $0            # Build both"
            echo "  $0 --cpu      # Build CPU only"
            echo "  $0 --gpu      # Build GPU only"
            exit 0
            ;;
        *)
            echo "Unknown option: $1"
            echo "Use --help for usage information"
            exit 1
            ;;
    esac
done

# Default to building both if no specific build option given
if [[ "$BUILD_CPU" == false && "$BUILD_GPU" == false && "$BUILD_BOTH" == false ]]; then
    BUILD_BOTH=true
fi

# Ensure build directory exists
mkdir -p build

# Build requested versions
if [[ "$BUILD_CPU" == true || "$BUILD_BOTH" == true ]]; then
    build_version "CPU" "src/FadedBalancerPro_CPU.cpp" "OFF"
fi

if [[ "$BUILD_GPU" == true || "$BUILD_BOTH" == true ]]; then
    # Build the full Metal GPU implementation (production)
    build_version "GPU (Metal)" "src/FadedBalancerPro_Metal.cpp" "ON"
fi

# Run tests if requested
echo ""
echo "✅ BUILD COMPLETED"
echo "----------------------------------------"
echo "Automated tests have been removed. Suggested manual steps:"
echo "  • Resolve: Import Fusion comps from tests/assets/fusion_comps/"
echo "  • Natron: Add node by ID (CPU: com.fabiocolor.FadedBalancer / GPU: com.fabiocolor.FadedBalancerMetal)"

echo ""
echo "📊 Build Summary:"
if [[ "$BUILD_CPU" == true || "$BUILD_BOTH" == true ]]; then
    echo "  • CPU Version: ~/Library/OFX/Plugins/FadedBalancerPro.ofx.bundle"
fi
if [[ "$BUILD_GPU" == true || "$BUILD_BOTH" == true ]]; then
    echo "  • GPU Version: ~/Library/OFX/Plugins/FadedBalancerProMetal.ofx.bundle"
fi
echo ""
echo ""

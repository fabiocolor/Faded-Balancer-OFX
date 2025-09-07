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
    
    cd ..
    echo "  ✅ $version_name build completed"
}

# Function to run tests
run_tests() {
    local test_type="$1"
    
    echo ""
    echo "🧪 Running $test_type Tests..."
    echo "----------------------------------------"
    
    case "$test_type" in
        "basic")
            python3 tests/automation/master_test_runner.py --basic-only
            ;;
        "comprehensive")  
            python3 tests/automation/master_test_runner.py
            ;;
        "quick")
            python3 tests/automation/quick_test.py
            ;;
        *)
            echo "Unknown test type: $test_type"
            return 1
            ;;
    esac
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
            TEST_TYPE="${1#*=}"
            shift
            ;;
        --skip-tests)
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
            echo "Test Options:"
            echo "  --test=TYPE    Test type: basic (default), comprehensive, quick"
            echo "  --skip-tests   Skip testing phase"
            echo ""
            echo "Examples:"
            echo "  $0                           # Build both, run basic tests"
            echo "  $0 --cpu --test=quick        # Build CPU only, quick test"
            echo "  $0 --both --test=comprehensive  # Build both, full testing"
            echo "  $0 --gpu --skip-tests        # Build GPU only, no tests"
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
    build_version "GPU" "src/FadedBalancerPro_Metal_Test.cpp" "ON"
fi

# Run tests if requested
if [[ "$SKIP_TESTS" == false ]]; then
    run_tests "$TEST_TYPE"
    
    # Check test results
    if [ $? -eq 0 ]; then
        echo ""
        echo "🎉 BUILD AND TEST SUCCESS!"
        echo "----------------------------------------"
        echo "✅ All builds completed successfully"
        echo "✅ All tests passed"
        echo ""
        echo "Ready for:"
        echo "  • Manual testing in DaVinci Resolve"
        echo "  • Manual testing in Natron" 
        echo "  • Production deployment"
    else
        echo ""
        echo "❌ TESTS FAILED"
        echo "----------------------------------------"  
        echo "Build completed but tests detected issues."
        echo "Check test reports in tests/results/ for details."
        exit 1
    fi
else
    echo ""
    echo "✅ BUILD COMPLETED"
    echo "----------------------------------------"
    echo "Tests were skipped. Run manually:"
    echo "  python3 tests/automation/master_test_runner.py --basic-only"
fi

echo ""
echo "📊 Build Summary:"
if [[ "$BUILD_CPU" == true || "$BUILD_BOTH" == true ]]; then
    echo "  • CPU Version: ~/Library/OFX/Plugins/FadedBalancerPro.ofx.bundle"
fi
if [[ "$BUILD_GPU" == true || "$BUILD_BOTH" == true ]]; then
    echo "  • GPU Version: ~/Library/OFX/Plugins/FadedBalancerMetalTest.ofx.bundle"
fi
echo "  • Test Reports: tests/results/"
echo ""
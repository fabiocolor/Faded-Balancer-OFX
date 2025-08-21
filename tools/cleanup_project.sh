#!/bin/bash

echo "🧹 Cleaning deprecated and unused files from FadedBalancer OFX project..."

# Remove deprecated source files (only FadedBalancerMinimal.cpp is used in CMake)
echo "📁 Removing deprecated source files..."
rm -f src/FadedBalancerComplete.cpp
rm -f src/FadedBalancerOFXS.cpp  
rm -f src/FadedBalancerSimple.cpp
rm -f src/Parameters.cpp
rm -f src/Parameters.h
rm -f src/Plugin.cpp
rm -f src/Processor.cpp
rm -f src/Processor.h

# Remove deprecated makefiles (CMake is now the build system)
echo "📁 Removing deprecated makefiles..."
rm -f Makefile.simple
rm -f Makefile.ofxs

# Remove test artifacts
echo "📁 Removing test artifacts..."
rm -rf TestMinimal.ofx.bundle
rm -f test_minimal.cpp
rm -f resolve_output.log

# Remove build artifacts and temp files
echo "📁 Removing build artifacts..."
rm -f .DS_Store
rm -f src/.DS_Store 2>/dev/null || true

# Remove .env file if it exists (not needed for OFX plugin)
rm -f .env

echo "✅ Cleanup complete! Project now contains only:"
echo "   - src/FadedBalancerMinimal.cpp (working implementation)"
echo "   - CMakeLists.txt (build system)"
echo "   - include/ and lib/ (OFX Support Library)"
echo "   - dctl_reference/ (algorithm reference)"
echo "   - docs/ (documentation)"
echo "   - tools/ (installation scripts)"

echo ""
echo "🔍 Remaining source files:"
ls -la src/ 2>/dev/null || echo "   (src directory cleaned)"

echo ""
echo "🎯 Project is now clean and ready for production!"

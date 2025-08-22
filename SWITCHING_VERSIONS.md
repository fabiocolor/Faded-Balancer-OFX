# FadedBalancer Pro - Switching Between CPU and GPU Versions

## Two Clear Implementations

### 1. **FadedBalancerPro_CPU.cpp** - Complete v1.4.0 Implementation
- ✅ **All 59 parameters** implemented and working
- ✅ **All 10 film stock presets** with non-destructive application
- ✅ **Complete 7-stage processing pipeline** from DCTL reference
- ✅ **Real-time performance** on modern CPUs
- ✅ **Cross-platform compatibility** (macOS, Windows, Linux)
- ✅ **Plugin Identity:** `com.fabiocolor.FadedBalancer`
- 🎯 **Status:** Production ready for professional use

### 2. **FadedBalancerPro_Metal_Test.cpp** - Metal GPU Foundation
- ✅ **Metal GPU acceleration** confirmed working
- ✅ **Basic image processing** pipeline functional
- ✅ **Official Academy patterns** implemented correctly
- ⚠️ **Limited feature set** - test implementation only
- ✅ **Plugin Identity:** `com.fabiocolor.FadedBalancerTestMetalFixed`
- 🎯 **Status:** Foundation for full GPU implementation

## How to Switch Versions

### Method 1: Edit CMakeLists.txt (Recommended)

1. **Open** `CMakeLists.txt` in the project root
2. **Find** these lines (around line 16-22):
   ```cmake
   # CLEAN BUILD: Choose one of the two working implementations
   # Option 1: Full-featured CPU processing (COMPLETE v1.4.0 DCTL implementation)
   set(SOURCE_FILE "src/FadedBalancerPro_CPU.cpp")
   set(USE_METAL OFF)

   # Option 2: Metal GPU acceleration (WORKING Metal structure, basic features only) 
   # set(SOURCE_FILE "src/FadedBalancerPro_Metal_Test.cpp")
   # set(USE_METAL ON)
   ```

3. **For CPU Version** (current default):
   ```cmake
   set(SOURCE_FILE "src/FadedBalancerPro_CPU.cpp")
   set(USE_METAL OFF)

   # set(SOURCE_FILE "src/FadedBalancerPro_Metal_Test.cpp")
   # set(USE_METAL ON)
   ```

4. **For Metal GPU Version**:
   ```cmake
   # set(SOURCE_FILE "src/FadedBalancerPro_CPU.cpp")
   # set(USE_METAL OFF)

   set(SOURCE_FILE "src/FadedBalancerPro_Metal_Test.cpp")
   set(USE_METAL ON)
   ```

5. **Rebuild and Install**:
   ```bash
   cd build
   rm -rf *
   cmake ..
   make
   sudo cp -R "FadedBalancerPro.ofx.bundle" "/Library/OFX/Plugins/"
   cp -R "FadedBalancerPro.ofx.bundle" "~/Library/OFX/Plugins/"
   ```

### Method 2: Use Build Scripts (Future)

*Build scripts for easy switching coming soon*

## When to Use Each Version

### Use CPU Version When:
- ✅ **Production work** requiring all features
- ✅ **Cross-platform compatibility** needed
- ✅ **Stable, proven implementation** required
- ✅ **Full parameter control** needed
- ✅ **All 10 presets** required

### Use Metal GPU Version When:
- 🧪 **Testing GPU acceleration** 
- 🚀 **Developing new GPU features**
- ⚡ **Performance testing** on Apple Silicon
- 🔬 **Research and development**

## Plugin Identities

**Important:** Each version has a different plugin identifier, so they can coexist in DaVinci Resolve:

- **CPU Version:** `com.fabiocolor.FadedBalancer` → Appears as "FadedBalancer Pro"
- **GPU Version:** `com.fabiocolor.FadedBalancerTestMetalFixed` → Appears as "FadedBalancer Test Metal Fixed"

## Future Development Path

1. **Current Phase:** Two separate, working implementations
2. **Next Phase:** Port all CPU features to GPU version
3. **Final Phase:** Single implementation with automatic CPU/GPU switching

---

**Last Updated:** August 21, 2025  
**Status:** Clean architecture established, ready for development

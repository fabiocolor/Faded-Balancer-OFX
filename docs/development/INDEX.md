# Development Documentation Index

**Last Updated:** August 21, 2025

## 🏛️ **OFFICIAL ACADEMY SOFTWARE FOUNDATION REFERENCES (PRIMARY)**

**⚠️ CRITICAL: Always reference these official examples before implementing any OpenFX feature!**

### OpenFX Official Examples (MANDATORY REFERENCE)
- **Location:** `docs/development/reference/openfx-main/` (Complete Academy examples)
- **Basic Plugin Structure:** `docs/development/reference/openfx-main/Examples/Basic/basic.cpp`
- **GPU Implementation (Metal/CUDA/OpenCL):** `docs/development/reference/openfx-main/Support/Plugins/GPUGain/`
- **Parameter Handling:** `docs/development/reference/openfx-main/Support/include/ofxsParam.h`
- **Processing Framework:** `docs/development/reference/openfx-main/Support/include/ofxsProcessing.h`

### Pre-Development Workflow
1. **📚 Check Official Examples First** - Navigate to relevant example in `openfx-main/`
2. **🔍 Analyze Official Patterns** - Study API usage, parameter structures, GPU flags
3. **✅ Verify Compliance** - Ensure your implementation matches Academy standards
4. **🧪 Test Against Reference** - Validate behavior matches official examples

---

## 🗺️ **PROJECT NAVIGATION**

### **🎯 Current Status & Planning**
- **📋 Development Roadmap**: `ROADMAP.md` - v1.5.0 and v2.0.0 vision and timeline
- **✅ v1.4.0 Implementation**: `V1_4_0_IMPLEMENTATION_COMPLETE.md` - Complete feature documentation
- **🚀 Metal GPU Guide**: `METAL_GPU_ACCELERATION.md` - Definitive GPU acceleration documentation

### **🏗️ Build & Setup**
- **⚙️ Build Instructions**: `BUILDING_OFX_v1.4.0.md` - Complete build guide for all platforms
- **🏛️ OpenFX Compliance**: `OFFICIAL_EXAMPLES_COMPLIANCE.md` - Academy standards compliance

### **🔬 Research & Future Development**
- **v1.5.0 Enhancement**: `ENHANCED_PRESET_SYSTEM.md` - Advanced preset system implementation
- **v2.0.0 AI Integration**: `AI_DOCUMENTATION_INDEX.md` - Complete AI integration documentation package

### **📊 Analysis & Breakthroughs**
- **🚀 Metal GPU Breakthrough**: `METAL_GPU_BREAKTHROUGH_AUGUST_2025.md` - Complete breakthrough timeline
- **🔧 Crash Analysis**: `METAL_GPU_CRASH_FIX.md` - Root cause analysis and solution
- **🎉 UI Breakthrough**: `BREAKTHROUGH_AUGUST_2025.md` - Plugin visibility solution

---

## 📖 **SPECIFICATION & DOCUMENTATION**

### OpenFX (Spec + Guides)
- HTML (latest): `docs/vendor/vendor/openfx/openfx-docs-html/openfx-latest/index.html`
- Programming Guide (single page): `docs/vendor/vendor/openfx/openfx_programming_guide.html`

### OpenFX API Headers
- `docs/development/reference/openfx-headers/*.h`

## 🎯 **HOST INTEGRATION**

DaVinci Resolve (Host)
- README: `docs/development/hosts/resolve/README.md`
- Place SDK under: `docs/development/hosts/resolve/SDK/` (user-supplied, not versioned)

Filmworkz Phoenix / Nucoda (Host)
- README: `docs/development/hosts/phoenix/README.md`
- Place docs/SDK under: `docs/development/hosts/phoenix/` (user-supplied, not versioned)

DCTL (Resolve)
- BMD DCTL README: `docs/vendor/vendor/bmd-dctl/README.md`

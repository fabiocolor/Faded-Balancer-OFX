# Development Documentation Index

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

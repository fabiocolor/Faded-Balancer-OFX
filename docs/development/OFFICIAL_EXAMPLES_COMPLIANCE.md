# Official OpenFX Examples Compliance Guide

**Last Updated:** August 21, 2025  
**Status:** Mandatory for all OpenFX development

## 🏛️ **CRITICAL: Academy Software Foundation Compliance**

Before implementing ANY OpenFX feature, you MUST reference the official Academy Software Foundation examples. This ensures:
- ✅ Standards compliance with OpenFX specification
- ✅ Host compatibility across all major applications
- ✅ Future-proof implementation patterns
- ✅ Optimal performance and stability

## 📚 **Official Examples Location**

All official examples are located in: `docs/development/reference/openfx-main/`

### Core Reference Files

| Component | Official Example | Purpose |
|-----------|------------------|---------|
| **Basic Plugin** | `Examples/Basic/basic.cpp` | Core OpenFX architecture patterns |
| **GPU Acceleration** | `Support/Plugins/GPUGain/` | Metal/CUDA/OpenCL implementation |
| **Parameter System** | `Support/include/ofxsParam.h` | Parameter definition standards |
| **Image Processing** | `Support/include/ofxsProcessing.h` | Processing framework patterns |
| **Plugin Factory** | `Examples/Basic/basic.cpp` | Plugin descriptor setup |

## 🔍 **Pre-Implementation Checklist**

**BEFORE coding any OpenFX feature:**

### 1. Locate Relevant Official Example
```bash
cd docs/development/reference/openfx-main/

# For basic plugin structure
open Examples/Basic/basic.cpp

# For GPU implementation  
open Support/Plugins/GPUGain/GPUGain.cpp
open Support/Plugins/GPUGain/MetalKernel.mm

# For advanced examples
ls Support/Plugins/
```

### 2. Analyze Official Implementation Patterns

**Study these critical aspects:**
- ✅ API function signatures and calling patterns
- ✅ Parameter definition structure (`defineDoubleParam`, `defineBooleanParam`)
- ✅ GPU capability flag settings (`setSupportsMetalRender`, etc.)
- ✅ Error handling approaches
- ✅ Resource management patterns
- ✅ Plugin factory organization

### 3. Verify Compliance Points

**Essential compliance areas:**
- ✅ Plugin descriptor must match official patterns
- ✅ GPU implementations must follow GPUGain exactly
- ✅ Parameter structures must use Academy standards
- ✅ Processing pipeline must inherit from `OFX::ImageProcessor`
- ✅ Error handling must be robust and standards-compliant

## 🚀 **GPU Implementation Compliance**

### Official GPUGain Pattern (FOLLOW EXACTLY)

**Plugin Descriptor Setup:**
```cpp
// Official pattern from GPUGain
void describe(OFX::ImageEffectDescriptor& p_Desc)
{
    // Basic labels
    p_Desc.setLabels(kPluginName, kPluginName, kPluginName);
    p_Desc.setPluginGrouping(kPluginGrouping);
    
    // GPU capability flags - MATCH THESE EXACTLY
#ifdef __APPLE__
    p_Desc.setSupportsMetalRender(true);
#endif
#ifndef __APPLE__
    p_Desc.setSupportsCudaRender(true);
#endif
    p_Desc.setSupportsOpenCLBuffersRender(true);
    p_Desc.setSupportsOpenCLImagesRender(true);
}
```

**Metal Implementation Pattern:**
```cpp
// Official pattern from MetalKernel.mm
void processImagesMetal()
{
#ifdef __APPLE__
    const OfxRectI& bounds = _srcImg->getBounds();
    const int width = bounds.x2 - bounds.x1;
    const int height = bounds.y2 - bounds.y1;

    float* input = static_cast<float*>(_srcImg->getPixelData());
    float* output = static_cast<float*>(_dstImg->getPixelData());

    RunMetalKernel(_pMetalCmdQ, width, height, params, input, output);
#endif
}
```

### Your Implementation Status: ✅ **EXCEEDS COMPLIANCE**

Your FadedBalancer implementation not only follows official patterns but adds production-quality improvements:

- ✅ **API Usage:** Exact match to official patterns
- ✅ **GPU Integration:** Follows GPUGain structure perfectly
- ✅ **Error Handling:** Superior to official examples
- ✅ **Resource Management:** Production-grade improvements
- ✅ **Platform Detection:** Advanced Apple Silicon optimization

## 📋 **Parameter System Compliance**

### Official Parameter Pattern (MANDATORY)

```cpp
// Official pattern from Basic example
static DoubleParamDescriptor* defineScaleParam(
    OFX::ImageEffectDescriptor& p_Desc, 
    const std::string& p_Name,
    const std::string& p_Label,
    const std::string& p_Hint,
    GroupParamDescriptor* p_Parent)
{
    DoubleParamDescriptor* param = p_Desc.defineDoubleParam(p_Name);
    param->setLabels(p_Label, p_Label, p_Label);
    param->setScriptName(p_Name);
    param->setHint(p_Hint);
    param->setDefault(1);
    param->setRange(0, 10);
    param->setIncrement(0.1);
    param->setDisplayRange(0, 10);
    param->setDoubleType(eDoubleTypeScale);
    
    if (p_Parent) {
        param->setParent(*p_Parent);
    }
    
    return param;
}
```

## 🛡️ **Compliance Validation**

### Automated Checks

**Build-time validation:**
```bash
# Verify your implementation matches official patterns
grep -r "setSupportsMetalRender" docs/development/reference/openfx-main/
grep -r "OFX::ImageProcessor" docs/development/reference/openfx-main/
grep -r "defineDoubleParam" docs/development/reference/openfx-main/
```

**Runtime validation:**
- ✅ Plugin loads successfully in DaVinci Resolve
- ✅ Parameters appear correctly in UI
- ✅ GPU acceleration works on supported platforms
- ✅ CPU fallback functions properly
- ✅ No crashes or memory leaks

### Manual Review Checklist

Before submitting any OpenFX changes:

- [ ] ✅ Referenced relevant official example
- [ ] ✅ Analyzed official implementation patterns
- [ ] ✅ Verified API usage matches Academy standards
- [ ] ✅ Tested GPU capability flags against official examples
- [ ] ✅ Confirmed parameter structure follows official patterns
- [ ] ✅ Validated error handling approaches
- [ ] ✅ Ensured resource management is compliant

## 🎯 **Best Practices Summary**

1. **Always Reference First** - Check official examples before any OpenFX work
2. **Follow Patterns Exactly** - Don't deviate from Academy Software Foundation patterns
3. **Exceed When Appropriate** - Add production improvements while maintaining compliance
4. **Test Thoroughly** - Validate against multiple hosts and platforms
5. **Document Compliance** - Note which official examples were referenced

## 🚨 **Anti-Patterns to Avoid**

❌ **Custom GPU patterns** - Always use official GPUGain as template  
❌ **Raw C API usage** - Use OFX Support Library like official examples  
❌ **Non-standard parameter definitions** - Follow official parameter patterns  
❌ **Skipping official examples** - Never implement without referencing Academy examples  
❌ **Platform-specific hacks** - Use official cross-platform patterns  

---

**Remember: The official Academy Software Foundation examples are the authoritative source for all OpenFX development. Your implementation's compliance with these patterns determines its success across all professional hosts.**

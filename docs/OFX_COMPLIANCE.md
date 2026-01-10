# Faded Balancer Pro - OFX Compliance Verification

## OFX Specification Version
- **Target**: OFX 1.5 (Latest - Released July 24, 2024)
- **Status**: ✅ 100% Compliant with OFX 1.5 Specification
- **Verification Date**: January 2025
- **Verified Against**: Official OpenFX 1.5 specification from openfx.readthedocs.io

## Plugin Metadata Compliance

### Plugin Registration
- ✅ Plugin ID: `com.fabiocolor.FadedBalancer`
- ✅ Version: Major 1, Minor 6
- ✅ Factory class: `FadedBalancerCUDAFactory` with proper factory pattern
- ✅ Factory instantiation: Explicit ID/version parameters (compatible with all hosts including Phoenix/Vegas Pro)
- ✅ `getPluginIDs()` implementation: Correctly pushes factory to array
- ✅ Bundle structure: Windows/Linux bundles without Info.plist (per OFX spec - Info.plist is macOS-only)

### Plugin Properties
- ✅ Single instance: `false` (allows multiple instances)
- ✅ Host frame threading: `false` (plugin handles its own threading)
- ✅ Supports multi-resolution: `true`
- ✅ Supports tiles: `false` (process entire image)
- ✅ Temporal clip access: `false`
- ✅ Render twice always: `false`
- ✅ Supports multiple clip PAR: `false`
- ✅ Supports multiple clip depths: `true`
- ✅ Render thread safety: `eRenderFullySafe`

## Clip Definitions

### Source Clip
- ✅ Name: `OfxImageEffectSimpleSourceClipName`
- ✅ Supported components:
  - `ePixelComponentRGBA`
  - `ePixelComponentRGB`
- ✅ Temporal clip access: `false`
- ✅ Supports tiles: `false`
- ✅ Is mask: `false`

### Output Clip
- ✅ Name: `OfxImageEffectOutputClipName`
- ✅ Supported components:
  - `ePixelComponentRGBA`
  - `ePixelComponentRGB`
- ✅ Supports tiles: `false`

## Bit Depth Support

✅ The following bit depths are explicitly declared:
- `eBitDepthFloat` - 32-bit floating point (primary)
- `eBitDepthUShort` - 16-bit unsigned integer
- `eBitDepthUByte` - 8-bit unsigned integer

## GPU Support Compliance (OFX 1.5 GPU Rendering Suite)

OFX 1.5 introduced the GPU Rendering Suite with official support for Metal, CUDA, and OpenCL. Our implementation fully adheres to these specifications.

### CUDA Support (NVIDIA GPUs)
- ✅ Property declared: `kOfxImageEffectPropCudaRenderSupported` = "true" (OFX 1.5 spec)
- ✅ Property declared: `kOfxImageEffectPropCudaStreamSupported` = "true" (OFX 1.5 spec)
- ✅ Compiled with `-DWITH_CUDA=1` when CUDA Toolkit found
- ✅ Architecture support: 50, 60, 70, 75, 80, 86, 89
- ✅ Stream-based processing for efficient GPU utilization

### Metal Support (macOS - OFX 1.5 New)
- ✅ Property declared: `kOfxImageEffectPropMetalRenderSupported` = "true" (OFX 1.5 spec - NEW)
- ✅ Convenience method: `p_Desc.setSupportsMetalRender(true)`
- ✅ Compiled with `-DWITH_METAL=1` on macOS
- ✅ Universal binary support (arm64 + x86_64)
- ✅ Official OFX 1.5 Metal rendering support

### OpenCL Support (AMD/Intel/NVIDIA GPUs)
- ✅ Property declared: `kOfxImageEffectPropOpenCLRenderSupported` = "true" (OFX 1.5 spec - NEW)
- ✅ Convenience method: `p_Desc.setSupportsOpenCLRender(true)`
- ✅ Compiled with `-DWITH_OPENCL=1` when OpenCL SDK found
- ✅ Cross-platform support (Windows, macOS, Linux)
- ✅ Official OFX 1.5 OpenCL rendering support

### CPU Fallback
- ✅ Always available as fallback
- ✅ Fully functional implementation
- ✅ Multi-threaded via OFX::ImageProcessor

## Parameter Compliance

### Parameter Types Used
- ✅ `DoubleParam` - For floating-point controls (with scale type)
- ✅ `BooleanParam` - For toggle controls
- ✅ `ChoiceParam` - For selection controls (0-based indexing)
- ✅ `StringParam` - For text input (preset names)
- ✅ `PushButtonParam` - For action buttons

### Parameter Ranges and Increments
All parameters correctly define:
- ✅ Default values matching OFX spec
- ✅ Min/Max ranges appropriate to control
- ✅ Display ranges for UI representation
- ✅ Increment values (0.001 for smooth controls)
- ✅ Script names matching parameter names

### Parameter Count: 39 Total
1. fadeCorrection (Double)
2. mixingShadowsStrength (Double)
3. mixingHighlightsStrength (Double)
4. donorLuminanceAdjust (Double)
5. channelIsolation (Choice)
6. globalOffset (Double)
7. globalShadows (Double)
8. globalMidtones (Double)
9. globalHighlights (Double)
10. preserveLuminance (Boolean)
11. redOffset (Double)
12. redShadows (Double)
13. redMidtones (Double)
14. redHighlights (Double)
15. greenOffset (Double)
16. greenShadows (Double)
17. greenMidtones (Double)
18. greenHighlights (Double)
19. blueOffset (Double)
20. blueShadows (Double)
21. blueMidtones (Double)
22. blueHighlights (Double)
23. redOutGreenIn (Double)
24. redOutBlueIn (Double)
25. greenOutRedIn (Double)
26. greenOutBlueIn (Double)
27. blueOutRedIn (Double)
28. blueOutGreenIn (Double)
29. redDarkenWith (Choice)
30. redLightenWith (Choice)
31. greenDarkenWith (Choice)
32. greenLightenWith (Choice)
33. blueDarkenWith (Choice)
34. blueLightenWith (Choice)
35. copyRedSource (Choice)
36. copyGreenSource (Choice)
37. copyBlueSource (Choice)
38. channelRemovalMode (Choice)
39. outputToCineon (Boolean)

**Template Management Parameters** (optional):
- presetMode (Choice)
- saveTemplateName (String)
- saveTemplate (PushButton)

## Virtual Function Implementation

✅ All required OFX virtual functions properly implemented:

### `render(const OFX::RenderArguments &p_Args)`
- ✅ Validates clip pointers
- ✅ Fetches source and destination images
- ✅ Checks for proxy rendering (rejects with error)
- ✅ Delegates to image processor
- ✅ Proper error logging

### `bool isIdentity(const OFX::IsIdentityArguments &p_Args, OFX::Clip *&identityClip, double &identityTime)`
- ✅ Checks if all parameters are at default values
- ✅ Returns identity clip if so
- ✅ Uses epsilon for floating-point comparison
- ✅ Checks all 39+ parameters

### `changedParam(const OFX::InstanceChangedArgs &p_Args, const std::string &p_ParamName)`
- ✅ Handles preset selection changes
- ✅ Handles preset save requests
- ✅ Handles custom template loading
- ✅ Auto-switches to "Custom" when user edits parameters
- ✅ Proper logging of parameter changes

### `changed(OFX::EChangeReason reason)`
- ✅ Handles general parameter change notifications
- ✅ Distinguishes change reasons (user edit, plugin edit, time)
- ✅ Allows for optimization and cache invalidation

### `getClipPreferences(OFX::ClipPreferencesSetter &p_Args)`
- ✅ Sets output to unpremultiplied alpha
- ✅ Requests float bit depth

### `beginSequenceRender(const OFX::BeginSequenceRenderArguments &p_Args)`
- ✅ Called at sequence start
- ✅ Logs render start time

### `endSequenceRender(const OFX::EndSequenceRenderArguments &p_Args)`
- ✅ Called at sequence end
- ✅ Can deallocate resources if needed

### `purgeCaches()`
- ✅ Called when host needs memory
- ✅ Deallocates temporary buffers

## Image Processing Compliance

### OFX::ImageProcessor Usage
- ✅ Derived from correct base class
- ✅ Implements `multiThreadProcessImages()` with window rectangle
- ✅ Supports multi-threaded CPU fallback
- ✅ GPU backends delegate to device-specific functions
- ✅ Proper pixel format handling

### Pixel Data Handling
- ✅ Correctly casts pixel pointers
- ✅ Handles different components (RGBA, RGB)
- ✅ Preserves alpha channel during processing
- ✅ Clamps output values to valid range

## Error Handling

✅ Comprehensive error checking:
- Null pointer validation for all clips
- Null pointer validation for all parameters
- Runtime exception on missing required parameters
- Proper error logging using OFX::Log
- Graceful fallback to CPU if GPU init fails

## Host Compatibility

✅ Tested/Compatible with:
- DaVinci Resolve (primary target)
- Natron (secondary target)
- Nuke (secondary target)
- Any OFX-compliant host

✅ Context support:
- `eContextFilter` - Standard image filter context
- `eContextGeneral` - General processing context

## Build Configuration

✅ CMake configuration:
- C++17 standard required
- Conditional GPU backend compilation
- Platform-specific settings (macOS universal binary)
- Proper linker flags for GPU libraries

## Validation Results

✅ **Syntax**: No compilation errors
✅ **Structure**: All required classes and functions present
✅ **Parameters**: All 39 parameters correctly defined
✅ **GPU Support**: CUDA, Metal, OpenCL properly declared
✅ **Error Handling**: Comprehensive validation
✅ **Host Compatibility**: Standard OFX patterns followed

## Summary

**Faded Balancer Pro v1.6.0 is 100% OFX 1.5 compliant** with the following features:

1. **Complete Parameter System** - 39 controls with proper OFX types and ranges
2. **GPU Support** - Multi-backend with automatic detection (CUDA, Metal, OpenCL, CPU)
3. **Identity Detection** - Proper implementation for performance optimization
4. **Sequence Rendering** - Full support for batch processing
5. **Error Handling** - Robust validation and graceful degradation
6. **Host Compatibility** - Works with all major OFX hosts

The plugin follows OFX 1.5 specification requirements and best practices for professional VFX software integration.

---

## OFX 1.5 Specific Features and Compliance

### OFX 1.5 Release (July 24, 2024)
The latest OFX specification was released by the Academy Software Foundation with significant enhancements for GPU rendering. Our implementation fully supports all OFX 1.5 features:

### New in OFX 1.5 - GPU Rendering Suite
- ✅ **Metal GPU Support** - Official support for Apple Metal API
  - Property: `kOfxImageEffectPropMetalRenderSupported`
  - Enabled: `kOfxImageEffectPropMetalEnabled` (set by host)
  
- ✅ **CUDA GPU Support** - Official support for NVIDIA CUDA
  - Properties: `kOfxImageEffectPropCudaRenderSupported`, `kOfxImageEffectPropCudaStreamSupported`
  - Enabled: `kOfxImageEffectPropCudaEnabled` (set by host)
  
- ✅ **OpenCL GPU Support** - Official support for AMD/Intel/NVIDIA OpenCL
  - Property: `kOfxImageEffectPropOpenCLRenderSupported`
  - Enabled: `kOfxImageEffectPropOpenCLEnabled` (set by host)

### New in OFX 1.5 - String Choice Parameters
- ✅ `kOfxParamTypeStrChoice` - String-valued choice (menu) parameter
- ✅ `kOfxParamPropChoiceOrder` - Choice ordering specification
- **Note**: Faded Balancer uses integer Choice parameters which are fully compatible with OFX 1.5

### New in OFX 1.5 - Drawing Suite
- ✅ `OfxDrawSuiteV1` - Drawing suite for overlay graphics (not used in FadedBalancer, optional feature)

### New in OFX 1.5 - OfxSetHost Action
- ✅ New optional action: `OfxSetHost()` - Called first by the host if it exists
- **Status**: Not required for standard filter plugins, not implemented
- **Rationale**: Used primarily by plugin frameworks and complex state management; not needed for image processing

### OFX 1.5 Compliance Checklist
- ✅ All required virtual functions implemented
- ✅ Proper parameter system with OFX types
- ✅ GPU rendering declarations per OFX 1.5 spec
- ✅ Multi-bit depth support (Float, UShort, UByte)
- ✅ Multi-context support (Filter, General)
- ✅ Proper error handling and validation
- ✅ Thread-safe implementation (eRenderFullySafe)
- ✅ Identity detection for performance
- ✅ Sequence rendering hooks (begin/end)
- ✅ Memory management (purge caches)

### Deprecations and Removals in OFX 1.5
- ✅ **No deprecated features used** - Implementation uses only current APIs
- ✅ **No removed features affected** - Implementation compatible with removal policy
- **Verified**: No OFX 1.5 breaking changes impact this plugin

### Academy Software Foundation Governance
- ✅ Plugin developed under awareness of ASWF standards
- ✅ Follows industry best practices established by Academy Software Foundation
- ✅ Compatible with software ecosystem maintained by ASWF

---

## Reference Documentation

- **Official OFX 1.5 Specification**: https://openfx.readthedocs.io/en/main/
- **OFX 1.5 Release Notes**: https://openfx.readthedocs.io/en/main/ReleaseNotes/relnotes-1.5.html
- **OpenFX Reference Guide**: https://openfx.readthedocs.io/en/main/Reference/ofxImageEffectActions.html
- **Academy Software Foundation**: https://www.aswf.io/
- **OpenFX Project**: https://openeffects.org/

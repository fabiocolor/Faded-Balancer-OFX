# FadedBalancer Pro - Logging Guide

## Overview

Comprehensive logging has been implemented throughout the plugin to help debug crashes and track execution flow. All critical operations are logged with detailed context.

## Logging Status

**Development Builds**: Logging is **enabled by default** to help catch issues during development.

**Release Builds**: Logging is **disabled by default** for performance, but can be enabled via environment variable.

## Enabling/Disabling Logging

### Default Behavior

- **Development**: Logging is ON by default
- **Release**: Logging is OFF by default (set `ENABLE_LOGGING_BY_DEFAULT=0` in CMakeLists.txt)

### Method 1: Custom Log File Path (Override)

Set the environment variable to specify a custom log file location:

```bash
export OFX_PLUGIN_LOGFILE="/path/to/FadedBalancerPro.log"
```

**macOS (DaVinci Resolve):**
```bash
export OFX_PLUGIN_LOGFILE="$HOME/Desktop/FadedBalancerPro.log"
open -a "DaVinci Resolve"
```

**macOS (Premiere Pro):**
```bash
export OFX_PLUGIN_LOGFILE="$HOME/Desktop/FadedBalancerPro.log"
open -a "Adobe Premiere Pro 2024"
```

### Method 2: Disable Logging (Even in Development)

To disable logging even in development builds:

```bash
export OFX_PLUGIN_DISABLE_LOG=1
```

### Method 3: Build-Time Configuration

For release builds, disable logging by default by modifying `CMakeLists.txt`:

```cmake
add_definitions(-DENABLE_LOGGING_BY_DEFAULT=0)
```

Or modify `lib/ofxsLog.cpp` directly:

```cpp
#define ENABLE_LOGGING_BY_DEFAULT 0  // Set to 0 for releases
```

## Log File Locations

By default, log files are created in the current working directory:

- **CPU Version**: `FadedBalancerPro_CPU.log`
- **Metal Version**: `FadedBalancerPro_Metal.log`
- **CUDA Version**: `FadedBalancerPro_CUDA.log`

If `OFX_PLUGIN_LOGFILE` is set, that path is used instead.

## What Gets Logged

### Plugin Lifecycle
- Plugin instance creation
- Parameter initialization
- Template system initialization

### Template Operations
- Template save/load operations with file paths
- Template enumeration
- Template deletion
- Parameter collection (counts of each parameter type)
- Template application

### Parameter Changes
- All parameter changes with parameter name, time, and reason
- Preset mode changes
- Automatic "Custom" switching

### Render Operations
- Render start with time and render window coordinates
- Image fetch operations with bounds
- Preset index mapping
- Processor execution start/end
- GPU kernel execution:
  - **Metal**: Metal kernel execution with dimensions and pointers
  - **CUDA**: CUDA kernel execution with stream, dimensions, and device pointers
  - **CPU**: Multi-threaded processing
- Completion status
- CUDA-specific: CUDA render enabled flag, stream pointer validation

### Error Conditions
- File I/O failures with full paths
- JSON parsing errors
- Exception details (with exception messages)
- Null pointer checks:
  - **All versions**: Clip pointers, image pointers, pixel data pointers
  - **CUDA**: Device pointer validation
  - **Metal**: Command queue validation
- Unsupported pixel formats
- Image fetch failures

## Log Format

Each log entry includes:
- `[Component]` - Component name (e.g., `[FadedBalancerCUDA]`, `[FadedBalancerMetalPlugin]`, `[FadedBalancerPlugin]`, `[TemplateManager]`)
- Function name
- Detailed context (parameters, file paths, values, etc.)

Example log entries:

### CPU Version
```
[FadedBalancerPlugin] render: Starting render at time 0.000000, window (0,0)-(1920,1080)
[FadedBalancerPlugin] setupAndProcess: Setting up processor
[FadedBalancerPlugin] setupAndProcess: Images fetched - src bounds (0,0)-(1920,1080), dst bounds (0,0)-(1920,1080)
[FadedBalancerPlugin] setupAndProcess: Calling setFilmParams with fadeCorrection=0.500, preset=0
[FadedBalancerPlugin] setupAndProcess: Starting processor execution
[FadedBalancerPlugin] setupAndProcess: Processor execution complete
```

### Metal Version
```
[FadedBalancerMetalPlugin] render: Starting render at time 0.000000, window (0,0)-(1920,1080)
[FadedBalancerMetalPlugin] setupAndProcess: Setting up processor
[FadedBalancerMetalPlugin] setupAndProcess: Images fetched - src bounds (0,0)-(1920,1080), dst bounds (0,0)-(1920,1080)
[FadedBalancerProcessor] processImagesMetal: Starting Metal kernel execution
[FadedBalancerProcessor] processImagesMetal: Image dimensions: 1920x1080
[FadedBalancerProcessor] processImagesMetal: Metal kernel execution completed
[FadedBalancerMetalPlugin] setupAndProcess: Processor execution complete
```

### CUDA Version
```
[FadedBalancerCUDA] render: Starting render at time 0.000000
[FadedBalancerCUDA] render: Images fetched successfully
[FadedBalancerCUDA] render: Calling processor.process() - CUDA enabled=1
[FadedBalancerCUDAProcessor] processImagesCUDA: Starting CUDA processing
[FadedBalancerCUDAProcessor] processImagesCUDA: Image dimensions: 1920x1080, bounds=(0,0)->(1920,1080)
[FadedBalancerCUDAProcessor] processImagesCUDA: Calling CUDA kernel with stream=0x0, input=0x7f8a4c000000, output=0x7f8a4d000000
[FadedBalancerCUDAProcessor] processImagesCUDA: CUDA kernel completed
[FadedBalancerCUDA] render: Render completed successfully
```

### Template Operations
```
[TemplateManager] saveTemplate: Starting save for template 'My Template'
[TemplateManager] saveTemplate: Templates directory: C:\Users\username\Documents\FadedBalancerPro\Templates
[TemplateManager] saveTemplate: Successfully saved template 'My Template' to C:\Users\username\Documents\FadedBalancerPro\Templates\My_Template.json
[FadedBalancerCUDA] changedParam: Parameter 'fadeCorrection' changed at time 0.000000, reason=0
ERROR : [TemplateManager] loadTemplate: Failed to open file: /path/to/template.json
```

## Debugging Crashes

When a crash occurs, check the log file for:

1. **Last successful operation** - Shows where execution stopped
2. **Error messages** - Look for `ERROR :` entries
3. **Exception details** - Check for exception messages
4. **Parameter values** - Verify parameter values are within expected ranges
5. **File paths** - Ensure template file paths are valid
6. **Null pointers** - Check for null pointer warnings

## Common Issues and Log Patterns

### Template Load Failures
```
ERROR : [TemplateManager] loadTemplate: Failed to open file: ...
```
- Check file path exists
- Verify file permissions
- Check JSON syntax

### Parameter Value Issues
```
[FadedBalancerMetalPlugin] setupAndProcess: Calling setFilmParams with fadeCorrection=...
```
- Verify parameter values are reasonable
- Check for NaN or infinity values

### Render Failures
```
[FadedBalancerCUDA] render: Starting render at time ...
ERROR : [FadedBalancerCUDA] render: NULL clips - srcClip=0x0, dstClip=0x12345678
ERROR : [FadedBalancerCUDA] render: Failed to fetch images - srcImg=0x0, dstImg=0x12345678
ERROR : [FadedBalancerCUDAProcessor] processImagesCUDA: NULL pixel data pointers - input=0x0, output=0x12345678
```
- Check image bounds
- Verify pixel format compatibility
- Check GPU kernel execution:
  - **Metal**: Metal command queue and kernel execution
  - **CUDA**: CUDA stream, device pointers, kernel launch
- Verify CUDA is enabled (`CUDA enabled=1` in logs)

## Performance Considerations

Logging adds minimal overhead when enabled. Log entries are buffered and flushed immediately, so logs are available even if the plugin crashes.

## Disabling Logging

To disable logging, simply don't set `OFX_PLUGIN_LOGFILE` and don't define `DEBUG`. Logging calls will be no-ops in this case.

## Complete Pipeline Logging Stages

All three versions (CPU, Metal, CUDA) log every stage of the rendering pipeline:

### Stage 1: Plugin Initialization
- Constructor called
- Clips fetched
- Parameters initialized
- Template system initialized

### Stage 2: Parameter Changes
- User adjusts parameters
- Preset selection changes
- Automatic "Custom" mode switching
- Template save/load operations

### Stage 3: Render Entry
**CPU/Metal:**
```
[Plugin] render: Starting render at time X, window (x1,y1)-(x2,y2)
```

**CUDA:**
```
[FadedBalancerCUDA] render: Starting render at time X
```

### Stage 4: Image Fetch
**All versions:**
- Fetch source and destination images
- Validate non-null pointers
- Log image bounds

### Stage 5: Processor Setup
**CPU/Metal:**
```
[Plugin] setupAndProcess: Setting up processor
[Plugin] setupAndProcess: Images fetched - src bounds (...), dst bounds (...)
```

**CUDA:**
```
[FadedBalancerCUDA] render: Images fetched successfully
```

### Stage 6: Parameter Application
**CPU/Metal:**
```
[Plugin] setupAndProcess: Calling setFilmParams with fadeCorrection=X, preset=Y
```

**CUDA:**
- Parameters passed directly to processor via `setFilmParams()`

### Stage 7: GPU/CPU Processing
**CPU:**
```
[Plugin] setupAndProcess: Starting processor execution
[Plugin] setupAndProcess: Processor execution complete
```

**Metal:**
```
[FadedBalancerProcessor] processImagesMetal: Starting Metal kernel execution
[FadedBalancerProcessor] processImagesMetal: Image dimensions: WxH
[FadedBalancerProcessor] processImagesMetal: Metal kernel execution completed
```

**CUDA:**
```
[FadedBalancerCUDA] render: Calling processor.process() - CUDA enabled=1
[FadedBalancerCUDAProcessor] processImagesCUDA: Starting CUDA processing
[FadedBalancerCUDAProcessor] processImagesCUDA: Image dimensions: WxH, bounds=(x1,y1)->(x2,y2)
[FadedBalancerCUDAProcessor] processImagesCUDA: Calling CUDA kernel with stream=0xXXXX, input=0xXXXX, output=0xXXXX
[FadedBalancerCUDAProcessor] processImagesCUDA: CUDA kernel completed
```

### Stage 8: Render Completion
**All versions:**
```
[Plugin] render: Render completed successfully
```

### Error Logging at Each Stage

Each stage includes comprehensive error checking:

1. **Null Pointer Checks**: Clips, images, pixel data, GPU resources
2. **Validation**: Image bounds, parameter ranges, file paths
3. **Exception Handling**: Try-catch blocks with detailed error messages
4. **Resource Validation**: GPU streams, command queues, device pointers

This ensures that if a crash occurs, the logs will show exactly which stage failed and why.


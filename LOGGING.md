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
- Metal kernel execution (Metal version only)
- Completion status

### Error Conditions
- File I/O failures with full paths
- JSON parsing errors
- Exception details (with exception messages)
- Null pointer checks
- Unsupported pixel formats

## Log Format

Each log entry includes:
- `[Component]` - Component name (e.g., `[FadedBalancerMetalPlugin]`, `[TemplateManager]`)
- Function name
- Detailed context (parameters, file paths, values, etc.)

Example log entries:
```
[FadedBalancerMetalPlugin] Constructor: Plugin instance created
[FadedBalancerMetalPlugin] Constructor: Clips fetched successfully
[FadedBalancerMetalPlugin] changedParam: Parameter 'fadeCorrection' changed at time 0.000000, reason=0
[TemplateManager] saveTemplate: Starting save for template 'My Template'
[TemplateManager] saveTemplate: Templates directory: /Users/username/Documents/FadedBalancerPro/Templates
[TemplateManager] saveTemplate: Successfully saved template 'My Template' to /Users/username/Documents/FadedBalancerPro/Templates/My_Template.json
[FadedBalancerMetalPlugin] render: Starting render at time 0.000000, window (0,0)-(1920,1080)
[FadedBalancerMetalPlugin] setupAndProcess: Images fetched - src bounds (0,0)-(1920,1080), dst bounds (0,0)-(1920,1080)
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
[FadedBalancerMetalPlugin] render: Starting render at time ...
ERROR : [FadedBalancerMetalPlugin] render: Exception during render: ...
```
- Check image bounds
- Verify pixel format compatibility
- Check Metal kernel execution (Metal version)

## Performance Considerations

Logging adds minimal overhead when enabled. Log entries are buffered and flushed immediately, so logs are available even if the plugin crashes.

## Disabling Logging

To disable logging, simply don't set `OFX_PLUGIN_LOGFILE` and don't define `DEBUG`. Logging calls will be no-ops in this case.


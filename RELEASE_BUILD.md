# Release Build Guide

## Disabling Logging for Release Builds

When preparing a release build, disable logging by default for better performance:

### Method 1: CMake Configuration (Recommended)

Modify `CMakeLists.txt` to disable logging:

```cmake
option(ENABLE_LOGGING_BY_DEFAULT "Enable logging by default (ON for dev, OFF for release)" OFF)
```

Or pass it via command line:

```bash
cmake -DENABLE_LOGGING_BY_DEFAULT=OFF ..
```

### Method 2: Build Script

Modify `build_and_test.sh` to add:

```bash
cmake -DENABLE_LOGGING_BY_DEFAULT=OFF ..
```

### Verification

After building, you should see:

```
-- Logging: DISABLED by default (release mode)
```

## User Override

Even in release builds, users can still enable logging by setting:

```bash
export OFX_PLUGIN_LOGFILE="/path/to/logfile.log"
```

This allows users to enable logging for troubleshooting without needing a special build.

## Development vs Release

- **Development**: Logging ON by default (`ENABLE_LOGGING_BY_DEFAULT=ON`)
- **Release**: Logging OFF by default (`ENABLE_LOGGING_BY_DEFAULT=OFF`)

Users can always override via environment variables regardless of build configuration.


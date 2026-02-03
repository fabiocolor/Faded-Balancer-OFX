# Troubleshooting

[Home](../README.md) | [Quick Start](QUICK_START_TUTORIAL.md) | [FAQ](FAQ.md) | [Parameter Reference](PARAMETER_REFERENCE.md)

---

## My computer says the installer is from an unidentified developer (Mac)

When you double-click the `.pkg` file, macOS may block it with a message like "cannot be opened because the developer cannot be verified." The plugin is safe; the installers are simply not signed yet (a signed version may be offered later).

**To allow the installer:**
1. **Right-click** the `.pkg` file and choose **Open**.
2. In the dialog, click **Open**.
3. Complete the installation as usual.

If you don't see an "Open" option: go to **System Preferences → Security & Privacy → General**. You should see a message about the installer; click **Open Anyway**.

---

## Windows says the app might be unsafe (SmartScreen)

When you run the installer, Windows may show "Windows protected your PC" or "SmartScreen has prevented an unrecognized app from starting." The plugin is safe; the installer is not signed yet (a signed version may be offered later).

**To run the installer:**
1. Click **More info**.
2. Click **Run anyway**.

You only need to do this once. After that, the plugin will be installed and you can restart DaVinci Resolve (or your video app).

---

## 🔍 **IMPORTANT: Check Logs First!**

**Before making any changes or reporting issues, always check the plugin log file first.** The log file contains detailed information about every step of plugin loading, initialization, and rendering, which will help identify the exact cause of any problem.

### Finding the Log File

The plugin automatically creates a log file when it loads. By default, it's located at:

- **Default location**: `FadedBalancerPro_Unified.log` (in the current working directory where the host application was launched)
- **Custom location**: Set via `OFX_PLUGIN_LOGFILE` environment variable

**Recommended: Set a fixed log file location**

To ensure you can always find the log file, set the environment variable before launching your host application:

**Windows (PowerShell):**
```powershell
[System.Environment]::SetEnvironmentVariable("OFX_PLUGIN_LOGFILE", "$env:USERPROFILE\FadedBalancerPro_Unified.log", "User")
```

**macOS/Linux (Bash):**
```bash
export OFX_PLUGIN_LOGFILE="$HOME/FadedBalancerPro_Unified.log"
# Add to ~/.bashrc or ~/.zshrc to make it permanent
```

After setting the environment variable, restart your host application. The log file will be created at the specified location.

**Common log file locations (if not set):**
- **macOS**: Usually in `~/` or the directory where you launched the application
- **Windows**: Usually in `C:\Users\<YourUsername>\` or the directory where you launched the application
- **Linux**: Usually in `~/` or the directory where you launched the application

### What to Look For in Logs

The log file contains comprehensive information about:

1. **Plugin Discovery** - `[FadedBalancerUnified] getPluginIDs()` - Shows if the plugin is being discovered
2. **Plugin Loading** - `[FadedBalancerUnified] Factory::load()` - Shows host information and plugin initialization
3. **Plugin Description** - `[FadedBalancerUnified] Factory::describe()` - Shows plugin capabilities being registered
4. **Context Description** - `[FadedBalancerUnified] Factory::describeInContext()` - Shows parameter definitions
5. **Instance Creation** - `[FadedBalancerUnified] Factory::createInstance()` - Shows plugin instance creation
6. **Constructor** - `[FadedBalancerUnified] Constructor` - Shows clip and parameter fetching
7. **Rendering** - `[FadedBalancerUnified] render:` - Shows render operations and GPU backend selection
8. **Errors** - `ERROR :` - Shows any errors with full context

### Log File Format

Each log entry includes:
- **Timestamp** (HH:MM:SS format)
- **Function/component name** (e.g., `[FadedBalancerUnified] Factory::load()`)
- **Detailed information** (parameters, values, status)

**Example log entries from actual Resolve session:**

```
[14:43:20] [FadedBalancerUnified] getPluginIDs() - Plugin discovery started
[14:43:20] [FadedBalancerUnified] Plugin ID: com.fabiocolor.FadedBalancer
[14:43:20] [FadedBalancerUnified] Version: 1.6
[14:43:20] [FadedBalancerUnified] Factory::load() - Plugin loading started
[14:43:20] [FadedBalancerUnified] Host Information:
[14:43:20] [FadedBalancerUnified]   Host Name: DaVinciResolve
[14:43:20] [FadedBalancerUnified]   Host Version: 19.1.4
[14:43:20] [FadedBalancerUnified]   OFX API Version: 1.4
[14:43:20] [FadedBalancerUnified]   Supports CUDA: Yes
[14:43:23] [FadedBalancerUnified] render: CUDA enabled=1, stream=000001F98429C950
[14:43:23] [FadedBalancerUnifiedProcessor] processImagesCUDA: Starting CUDA processing
[14:43:23] [FadedBalancerUnified] render: ========== RENDER COMPLETED SUCCESSFULLY ==========
```

**Log file size:** Typically 100KB-2MB depending on usage (comprehensive logging enabled by default in development builds)

### Disabling Logging

If you want to disable logging (not recommended during development):
- Set environment variable: `OFX_PLUGIN_DISABLE_LOG=1`

---

## Plugin does not appear in the host

**First step: Check the log file!** Look for:
- `[FadedBalancerUnified] getPluginIDs()` - If this appears, the plugin is being discovered
- `[FadedBalancerUnified] Factory::load()` - If this appears, the plugin is loading
- `[FadedBalancer Unified] Using <backend> backend` - Shows which GPU backend is active
- Any `ERROR :` messages indicating what failed

If the log file doesn't exist or shows errors:

- Confirm the bundle is in the correct OFX folder
- Restart the host application after installing
- **Remove any deprecated standalone variants** (CPU-only, Metal-only, CUDA-only, OpenCL-only) to avoid conflicts
- Ensure you're using the unified build: `FadedBalancerPro.ofx.bundle`

### GPU Backend Not Detected

If the plugin uses CPU fallback instead of your GPU:

**For AMD GPUs (RX 500/580, RDNA/CDNA):**
- Ensure AMD GPU drivers are installed with OpenCL support
- Plugin will automatically detect and use OpenCL backend ✅
- Verify in log file: `[FadedBalancer Unified] Using OpenCL backend`

**For NVIDIA GPUs:**
- Install CUDA Toolkit (v11.0 or higher)
- Or rely on OpenCL fallback (if installed)

**For Intel Arc/UHD GPUs:**
- Install Intel Arc GPU drivers with OpenCL support
- Check log file for `[FadedBalancer Unified] Using OpenCL backend` message

Common paths:
- macOS: `~/Library/OFX/Plugins/` or `/Library/OFX/Plugins/`
- Windows: `C:\Program Files\Common Files\OFX\Plugins\`
- Linux: `~/.local/share/OFX/Plugins/` or `/usr/OFX/Plugins/`

## GPU backend not detected

**First step: Check the log file!** Look for:
- `[FadedBalancerUnified] Using CUDA backend` - CUDA is active
- `[FadedBalancerUnified] Using Metal backend` - Metal is active
- `[FadedBalancerUnified] Using OpenCL backend` - OpenCL is active
- `[FadedBalancerUnified] Using CPU backend` - CPU fallback is active
- `[FadedBalancerUnified] Factory::describe()` - Check GPU support declarations

The **unified plugin** (the only supported version) automatically detects and uses the fastest available GPU backend:
- **CUDA** (Windows/Linux with NVIDIA GPUs) - Best performance on NVIDIA hardware
- **Metal** (macOS) - Optimized for Apple Silicon and AMD GPUs
- **OpenCL** (AMD/Intel/NVIDIA) - Broad cross-platform compatibility
- **CPU fallback** - Always available, full feature parity

**If GPU acceleration is not working:**

1. **Check the log file first** - Look for GPU initialization messages and any errors
2. **Verify backend selection** - The log will show which backend was selected and why

1. **Verify you have the unified build** (not a deprecated standalone variant)
2. **Check build-time dependencies:**
   - CUDA: Install NVIDIA CUDA Toolkit 11.0+ before building
   - OpenCL: Install GPU drivers and OpenCL SDK/runtime
   - Metal: macOS SDK with Metal framework (automatic on macOS)
3. **Check runtime requirements:**
   - CUDA: NVIDIA drivers installed
   - OpenCL: GPU drivers with OpenCL support
   - Metal: macOS 10.13+ with Metal-capable GPU

## Custom presets not showing

**First step: Check the log file!** Look for:
- `[TemplateManager] listCustomTemplates:` - Shows template enumeration
- `[FadedBalancerUnified] describeInContext:` - Shows if templates were loaded during plugin description
- Any `ERROR :` or exception messages related to template loading

If you see errors about template enumeration:
- The plugin will still load, but custom presets won't appear in the dropdown
- Check file permissions on the Templates folder
- Verify the Templates folder exists and is accessible

**Then verify:**
- Confirm the JSON file is in the correct Templates folder
- Reload the plugin after adding or changing presets

Template locations:
- macOS: `~/Documents/FadedBalancerPro/Templates/`
- Windows: `%USERPROFILE%\Documents\FadedBalancerPro\Templates\`
- Linux: `~/Documents/FadedBalancerPro/Templates/`

## Build issues

- CMake not found: Install CMake 3.18+
- CUDA not found: Ensure the CUDA Toolkit is installed and in PATH
- OpenCL not found: Install the OpenCL SDK or GPU drivers

## Performance is slower than expected

**First step: Check the log file!** Look for:
- `[FadedBalancerUnified] render:` - Check which GPU backend is being used
- `[FadedBalancerUnified] Using CPU backend` - If you see this, GPU acceleration is not active
- Render timing information in the log entries

**Then verify:**
- Confirm the GPU backend is active in logs (should show CUDA, Metal, or OpenCL, not CPU)
- Reduce resolution or disable heavy mixing operations while grading
- Use presets as a starting point and fine-tune gradually

---

## Plugin fails to load in specific host (e.g., Natron)

**CRITICAL: Check the log file first!** This is the most important step.

The log file will show exactly where the loading process fails:

1. **If you see `getPluginIDs()` but no `Factory::load()`:**
   - Plugin discovery succeeded but loading failed
   - Check for errors after `getPluginIDs()`

2. **If you see `Factory::load()` but no `Factory::describe()`:**
   - Plugin loading succeeded but description failed
   - Check for errors after `Factory::load()`

3. **If you see `Factory::describe()` but no `Factory::describeInContext()`:**
   - Basic description succeeded but context description failed
   - Often related to parameter definitions or template enumeration
   - Look for template-related errors

4. **If you see `Factory::createInstance()` but no `Constructor`:**
   - Instance creation started but constructor failed
   - Check for parameter fetching errors

5. **If you see errors about template enumeration:**
   - The plugin should still load (we've added error handling)
   - Custom presets won't be available, but the plugin will work

**Common issues found in logs:**
- File system access errors (template enumeration)
- Missing parameters
- GPU initialization failures
- Host compatibility issues

**Before reporting an issue, always include:**
- The complete log file (or relevant sections)
- The exact error messages from the log
- Host application and version
- OS and GPU details

---

## Support

**Before opening a GitHub issue, please:**

1. ✅ **Check the log file first** - This will show the exact cause of most issues
2. ✅ **Search existing issues** - Your problem may already be reported
3. ✅ **Gather information** from the log file:
   - Host information (name, version, OFX API version)
   - Plugin loading sequence (which functions succeeded/failed)
   - Any ERROR messages with full context
   - GPU backend selection information

**When opening an issue, include:**
- **Complete log file** (or relevant sections showing the error)
- Host application and version (from log file)
- OS and GPU details
- Steps to reproduce
- Expected vs. actual behavior
- Any relevant log output (especially ERROR messages)

**Log file location reminder:**
- Default: `FadedBalancerPro_Unified.log` (in the directory where the host was launched)
- Custom: Set via `OFX_PLUGIN_LOGFILE` environment variable

# FadedBalancer Pro - Testing Documentation

Professional-grade automated testing framework for validating OpenFX plugins across multiple host applications.

## Quick Testing Commands

```bash
# After every build - Quick validation (30 seconds)
python3 tests/automation/master_test_runner.py --basic-only

# Before releases - Full comprehensive testing (5-10 minutes)
python3 tests/automation/master_test_runner.py

# Development workflow - Fast validation
python3 tests/automation/quick_test.py

# Integrated build + test workflow (RECOMMENDED)
./build_and_test.sh
```

## Professional Testing Framework

### 🎯 Master Test Orchestrator
**`tests/automation/master_test_runner.py`** - Primary testing interface

**Command Options:**
```bash
# Basic validation only (CI-friendly)
python3 tests/automation/master_test_runner.py --basic-only

# Skip host tests (if Nuke/Natron not available)
python3 tests/automation/master_test_runner.py --skip-hosts

# Skip advanced tests (UI automation, etc.)
python3 tests/automation/master_test_runner.py --skip-advanced

# Full comprehensive testing
python3 tests/automation/master_test_runner.py
```

### 📊 Testing Phases

#### **Phase 1: Basic Validation** (Always Required)
- ✅ Plugin installation verification (CPU + GPU versions)
- ✅ Host application detection (Resolve, Natron, Nuke)
- ✅ Binary architecture validation (Universal: arm64 + x86_64)
- ✅ OFX symbols presence verification

#### **Phase 2: Host Rendering Tests** (Professional Grade)
- 🎬 **Nuke headless automation** with parameter testing
- 🎨 **Natron headless automation** with rendering validation
- ⚡ Actual plugin processing verification with test footage

#### **Phase 3: Advanced Testing** (Production Quality)
- 📈 **CPU vs GPU render comparison**
- 🎭 **DaVinci Resolve Fusion composition** testing
- 🖱️ **UI automation** for plugin interfaces
- 📊 **Performance benchmarking** between versions

## Test Results & Reporting

### 📄 Comprehensive Reports
All test results saved to `tests/results/` with timestamps:

- **JSON Reports**: `master_test_report_YYYYMMDD_HHMMSS.json` (detailed data)
- **Human Summaries**: `test_summary_YYYYMMDD_HHMMSS.txt` (readable results)
- **Screenshots**: `screenshots/` (UI automation documentation)
- **Render Outputs**: `renders/` (comparison images)

### 🎯 CI/CD Integration
Tests designed for continuous integration:
- **Exit code 0** = SUCCESS (safe to deploy)
- **Exit code 1** = FAILURE (critical issues found)
- **Exit code 2** = PERMISSION ISSUES (macOS accessibility)

### 📊 Current Test Status
Latest Results:
```
✅ Basic Validation: 2/2 tests passed
  • Plugin installation verified (CPU + GPU versions)
  • Host detection confirmed (Resolve + Natron)
  • Universal binary architecture validated
  • CI Status: PASS
```

## Individual Testing Tools

### 🔍 Core Testing Components

#### `quick_test.py` ⚡ - Fast Daily Validation
```bash
python3 tests/automation/quick_test.py
```
- Plugin installation verification
- Host application detection
- Binary architecture validation
- 30-second validation cycle

#### `nuke_headless_test.py` 🎬 - Nuke Automation
```bash
# Run inside Nuke environment
nuke -t tests/automation/nuke_headless_test.py
```
- Plugin loading verification
- Parameter count validation (59 expected)
- Render testing with comparison
- UI opening verification

#### `natron_headless_test.py` 🎨 - Natron Automation
```bash
# Run inside Natron environment  
Natron -t tests/automation/natron_headless_test.py
```
- Plugin creation testing
- Parameter access validation
- Rendering with output files
- Cross-platform compatibility

#### `resolve_fusion_test.py` 🎭 - DaVinci Resolve Integration
```bash
python3 tests/automation/resolve_fusion_test.py
```
- Creates Fusion compositions for testing
- Provides manual testing instructions
- Professional workflow integration

#### `render_comparison.py` 📈 - Output Analysis
```bash
python3 tests/automation/render_comparison.py
```
- CPU vs GPU output comparison
- Image difference analysis
- Cross-host consistency verification

#### `ui_automation_test.py` 🖱️ - Interface Testing
```bash
python3 tests/automation/ui_automation_test.py
```
- macOS UI automation
- Plugin interface opening
- Basic interaction testing
- Screenshot documentation

## Manual Testing Guidelines

### In DaVinci Resolve (Primary Target)
1. **Navigate**: Color → Effects → FabioColor
2. **Verify**: Both plugins appear:
   - `FadedBalancer Pro` (CPU version)
   - `FadedBalancerTestMetalFixed` (GPU version)
3. **Test**: Apply to test footage
4. **Validate**: All 59 parameters load correctly
5. **Check**: Preset dropdown functionality (10 options)

### In Natron (Debugging-Friendly)
1. **Create**: Right-click → Create → OFX → FabioColor
2. **Debug**: Console output available for troubleshooting
3. **Develop**: Can potentially attach debugger

## Troubleshooting

### Plugin Not Found
```bash
# Check installation paths
ls -la ~/Library/OFX/Plugins/
ls -la /Library/OFX/Plugins/

# Verify plugin structure
file ~/Library/OFX/Plugins/FadedBalancerPro.ofx.bundle/Contents/MacOS/*.ofx
```

### Host Application Issues
```bash
# Check application availability
ls -la /Applications/DaVinci\ Resolve/
ls -la /Applications/Natron.app/

# Test basic detection
python3 tests/automation/quick_test.py
```

### macOS Accessibility Permissions
For UI automation testing:
1. **System Preferences** → **Security & Privacy**
2. **Privacy** → **Accessibility**
3. **Add**: Terminal or your terminal application
4. **Restart** terminal and retry tests

### Test Framework Issues
```bash
# Verify Python environment
python3 --version

# Check test framework
ls -la tests/automation/

# Run basic validation only
python3 tests/automation/master_test_runner.py --basic-only
```

## Development Integration

### After Code Changes
```bash
# Quick validation (every build)
python3 tests/automation/master_test_runner.py --basic-only
```

### Before Releases
```bash
# Full comprehensive testing
python3 tests/automation/master_test_runner.py
```

### Integrated Workflow
```bash
# Build and test in one command
./build_and_test.sh --both --test=comprehensive
```

## Testing Architecture

### Based on Professional OFX Testing Guide
This framework implements industry best practices:

- **Headless host automation** (Nuke, Natron)
- **Fusion composition workarounds** (DaVinci Resolve)
- **Cross-platform compatibility** testing
- **Render output verification** with image comparison
- **UI automation** with accessibility APIs
- **Performance benchmarking** between implementations

### Host-Specific Testing Approaches

#### **Nuke** - Full Automation Support
- Python scripting with `nuke -t`
- Complete parameter access
- Headless rendering capability
- Exception handling for plugin errors

#### **Natron** - Open Source Testing Platform
- Python API similar to Nuke
- Background mode operation
- Good debugging capabilities
- Cross-platform compatibility

#### **DaVinci Resolve** - Manual + Automation Hybrid
- Limited scripting API for effects
- Fusion composition workaround method
- Manual testing with guided instructions
- Production environment validation

## Contributing to Testing

### Adding New Tests
1. Create test script in `tests/automation/`
2. Follow existing naming conventions
3. Update `master_test_runner.py` integration
4. Document in this file

### Test Data Guidelines
- Use non-copyrighted test images
- Keep test files small (< 1MB each)
- Include both success and failure cases
- Document expected behaviors

### Reporting Issues
- Include test reports from `tests/results/`
- Specify host application versions
- Provide system information (macOS version, architecture)
- Include screenshots for UI-related issues
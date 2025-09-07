# FadedBalancer Pro - Professional Automated Testing Suite

This directory contains a comprehensive, professional-grade testing framework for validating both CPU and GPU versions of the FadedBalancer Pro OpenFX plugin across multiple host applications.

**Based on industry best practices from the official OpenFX testing guide.**

## Quick Start

```bash
# Run comprehensive test suite (recommended)
python3 tests/automation/master_test_runner.py

# Quick validation only
python3 tests/automation/quick_test.py

# Basic tests only (CI-friendly)
python3 tests/automation/master_test_runner.py --basic-only
```

## Professional Testing Framework

### 🎯 **`master_test_runner.py`** - **MAIN TEST ORCHESTRATOR**
**The primary testing interface - USE THIS**
- Runs all testing phases in sequence
- CI/CD ready with exit codes
- Comprehensive reporting
- Command line options for different scenarios

### 📊 **Testing Phases**

#### **Phase 1: Basic Validation** (Always Required)
- `quick_test.py` ⚡ - Plugin installation & host detection  
- `binary_validator.py` 🔍 - OFX symbols & architecture validation

#### **Phase 2: Host Rendering Tests** (Professional Grade)
- `nuke_headless_test.py` 🎬 - Nuke headless automation with parameter testing
- `natron_headless_test.py` 🎨 - Natron headless automation with rendering validation

#### **Phase 3: Advanced Testing** (Production Quality)
- `render_comparison.py` 📈 - CPU vs GPU output comparison
- `resolve_fusion_test.py` 🎭 - DaVinci Resolve Fusion composition method
- `ui_automation_test.py` 🖱️ - macOS UI automation testing

### 🔧 **Legacy Tools** (For Reference)
- `plugin_tester.py` - Original comprehensive tester
- `run_tests.sh` - Original bash orchestrator

## Test Results

All test results are saved to `tests/results/` with timestamps:
- `quick_test_YYYYMMDD_HHMMSS.json` - Quick test results
- `test_report_YYYYMMDD_HHMMSS.json` - Detailed test data
- `test_summary_YYYYMMDD_HHMMSS.txt` - Human-readable summary

## What Gets Tested

### Plugin Installation
- ✅ Both CPU and GPU plugin bundles exist
- ✅ Universal binary architecture (arm64 + x86_64)
- ✅ Proper OFX bundle structure
- ✅ Binary file sizes and integrity

### Host Compatibility
- ✅ DaVinci Resolve detection and path validation
- ✅ Natron detection and path validation
- ✅ Plugin loading without crashes
- ✅ Parameter count validation (59 expected)

### Performance Testing
- ⚡ CPU vs GPU rendering performance comparison
- ⚡ Plugin load time measurements
- ⚡ Memory usage analysis (when available)

## Manual Testing Guidelines

After automated tests pass, manually verify:

### In DaVinci Resolve:
1. **Color** → **Effects** → **FabioColor**
2. Look for:
   - `FadedBalancer Pro` (CPU version)
   - `FadedBalancerTestMetalFixed` (GPU version)
3. Apply to test footage
4. Verify all 59 parameters load correctly
5. Test preset dropdown functionality

### In Natron:
1. **Right-click** → **Create** → **OFX** → **FabioColor**
2. Better for debugging with console output
3. Can potentially attach debugger for development

## Current Test Status

Latest automated test results:
- ✅ **2/2 plugins installed** (CPU + GPU versions)
- ✅ **2/2 hosts available** (Resolve + Natron)  
- ✅ **Universal binary architecture** (arm64 + x86_64)
- ✅ **Ready for manual testing**

## Troubleshooting

### Plugin Not Found
```bash
# Check installation paths
ls -la ~/Library/OFX/Plugins/
ls -la /Library/OFX/Plugins/
```

### Host Not Detected
```bash
# Check application paths
ls -la /Applications/DaVinci\ Resolve/
ls -la /Applications/Natron.app/
```

### Build Issues
```bash
# Rebuild both versions
cd build && rm -rf * && cmake .. && make -j8
```

## Integration with Development Workflow

1. **After making code changes**: Run `quick_test.py`
2. **Before releases**: Run full `run_tests.sh`
3. **CI/CD integration**: Use exit codes for automated pipelines
4. **Performance monitoring**: Compare benchmark results over time
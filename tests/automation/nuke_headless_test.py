#!/usr/bin/env python3
"""
Nuke Headless Testing for FadedBalancer Pro
Based on professional OFX testing guide recommendations
"""

import nuke
import os
import sys
from pathlib import Path

def setup_test_environment():
    """Setup basic test environment in Nuke"""
    # Clear any existing nodes
    nuke.scriptClear()
    
    # Create test image source
    read_node = nuke.createNode("Constant")
    read_node['color'].setValue([1.0, 0.5, 0.2, 1.0])  # Orange test color
    read_node['format'].setValue("HD_1080")
    
    return read_node

def test_plugin_loading(plugin_identifier):
    """Test if FadedBalancer plugin loads without errors"""
    try:
        plugin_node = nuke.createNode(plugin_identifier)
        print(f"SUCCESS: Plugin '{plugin_identifier}' loaded successfully")
        return plugin_node, True
    except Exception as e:
        print(f"ERROR: Failed to load plugin '{plugin_identifier}': {str(e)}")
        return None, False

def test_plugin_parameters(plugin_node, plugin_name):
    """Test plugin parameter access and basic functionality"""
    if not plugin_node:
        return False
    
    try:
        # Get all knobs (parameters)
        knobs = plugin_node.allKnobs()
        param_count = len([k for k in knobs if not k.name().startswith('_')])
        
        print(f"Parameter count for {plugin_name}: {param_count}")
        
        # Test preset parameter if it exists
        if plugin_node.knob('preset'):
            preset_knob = plugin_node.knob('preset')
            print(f"Preset parameter found: {preset_knob.enumName()}")
            
            # Try setting different presets
            if hasattr(preset_knob, 'values'):
                values = preset_knob.values()
                print(f"Available presets: {values[:5]}...")  # Show first 5
                
                # Test setting a preset
                if len(values) > 1:
                    preset_knob.setValue(1)  # Set to second preset
                    print(f"Set preset to: {preset_knob.enumName()}")
        
        # Test key parameters
        test_params = ['fade_strength', 'global_offset', 'red_gamma', 'contrast_curve']
        for param_name in test_params:
            if plugin_node.knob(param_name):
                param = plugin_node.knob(param_name)
                original_value = param.value()
                param.setValue(0.5)  # Set test value
                new_value = param.value()
                print(f"Parameter '{param_name}': {original_value} -> {new_value}")
                param.setValue(original_value)  # Restore
        
        return True
        
    except Exception as e:
        print(f"ERROR: Parameter testing failed: {str(e)}")
        return False

def test_plugin_rendering(input_node, plugin_node, plugin_name):
    """Test actual plugin rendering with comparison"""
    if not plugin_node or not input_node:
        return False
    
    try:
        # Connect input to plugin
        plugin_node.setInput(0, input_node)
        
        # Create Write nodes for comparison
        results_dir = Path(__file__).parent.parent / "results" / "renders"
        results_dir.mkdir(parents=True, exist_ok=True)
        
        # Write original (bypass)
        write_original = nuke.createNode("Write")
        write_original.setInput(0, input_node)
        original_path = str(results_dir / f"original_{plugin_name}.exr")
        write_original['file'].setValue(original_path)
        
        # Write processed
        write_processed = nuke.createNode("Write")
        write_processed.setInput(0, plugin_node)
        processed_path = str(results_dir / f"processed_{plugin_name}.exr")
        write_processed['file'].setValue(processed_path)
        
        print(f"Rendering test frames for {plugin_name}...")
        
        # Execute renders
        nuke.execute(write_original, 1, 1)  # Render frame 1
        nuke.execute(write_processed, 1, 1)
        
        # Verify files were created
        if Path(original_path).exists() and Path(processed_path).exists():
            print(f"SUCCESS: Renders completed for {plugin_name}")
            print(f"  Original: {original_path}")
            print(f"  Processed: {processed_path}")
            return True
        else:
            print(f"ERROR: Render files not created for {plugin_name}")
            return False
            
    except Exception as e:
        print(f"ERROR: Rendering test failed for {plugin_name}: {str(e)}")
        return False

def test_ui_opening(plugin_node, plugin_name):
    """Test opening plugin UI (if running in GUI mode)"""
    if not plugin_node:
        return False
    
    try:
        # This will only work if Nuke is running in GUI mode
        if nuke.GUI:
            plugin_node.showControlPanel()
            print(f"SUCCESS: UI opened for {plugin_name}")
            return True
        else:
            print(f"SKIP: UI test (running headless) for {plugin_name}")
            return True
    except Exception as e:
        print(f"ERROR: UI test failed for {plugin_name}: {str(e)}")
        return False

def run_comprehensive_test():
    """Run comprehensive test suite for both plugin versions"""
    print("=" * 60)
    print("FadedBalancer Pro - Nuke Headless Test Suite")
    print("=" * 60)
    
    # Plugin identifiers to test
    plugins_to_test = [
        ("com.fabiocolor.FadedBalancer", "FadedBalancer_Pro_CPU"),
        ("com.fabiocolor.FadedBalancerTestMetalFixed", "FadedBalancer_Metal_GPU")
    ]
    
    test_results = {}
    
    for plugin_id, plugin_name in plugins_to_test:
        print(f"\\nTesting {plugin_name}...")
        print("-" * 40)
        
        # Setup test environment
        input_node = setup_test_environment()
        
        # Test 1: Plugin Loading
        plugin_node, load_success = test_plugin_loading(plugin_id)
        
        test_results[plugin_name] = {
            "load_success": load_success,
            "parameter_test": False,
            "render_test": False,
            "ui_test": False
        }
        
        if load_success:
            # Test 2: Parameter Access
            test_results[plugin_name]["parameter_test"] = test_plugin_parameters(plugin_node, plugin_name)
            
            # Test 3: Rendering
            test_results[plugin_name]["render_test"] = test_plugin_rendering(input_node, plugin_node, plugin_name)
            
            # Test 4: UI Opening
            test_results[plugin_name]["ui_test"] = test_ui_opening(plugin_node, plugin_name)
        
        # Clean up for next test
        nuke.scriptClear()
    
    # Print summary
    print("\\n" + "=" * 60)
    print("TEST SUMMARY")
    print("=" * 60)
    
    for plugin_name, results in test_results.items():
        print(f"\\n{plugin_name}:")
        for test_name, result in results.items():
            status = "✓ PASS" if result else "✗ FAIL"
            print(f"  {test_name.replace('_', ' ').title()}: {status}")
    
    # Overall success
    all_critical_passed = all(
        results["load_success"] and results["parameter_test"] and results["render_test"]
        for results in test_results.values()
    )
    
    print(f"\\nOverall Result: {'✓ SUCCESS' if all_critical_passed else '✗ ISSUES DETECTED'}")
    
    return test_results, all_critical_passed

if __name__ == "__main__":
    # This script is designed to be run with: nuke -t nuke_headless_test.py
    results, success = run_comprehensive_test()
    
    # Exit with appropriate code for CI
    sys.exit(0 if success else 1)
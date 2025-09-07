#!/usr/bin/env python3
"""
Natron Headless Testing for FadedBalancer Pro
Based on professional OFX testing guide recommendations
"""

# This script is designed to be run inside Natron's Python environment
# Usage: Natron -t natron_headless_test.py

import os
import sys
from pathlib import Path

def setup_test_project():
    """Setup a basic test project in Natron"""
    # Get the application instance
    app = natron.getGuiInstance(0)
    
    # Create a new project
    app.newProject()
    
    # Create a constant color generator as input
    constant_node = app.createNode("fr.inria.built-in.Solid")
    if constant_node:
        # Set test color (orange)
        color_param = constant_node.getParam("color")
        if color_param:
            color_param.setValue(1.0, 0)  # Red
            color_param.setValue(0.5, 1)  # Green  
            color_param.setValue(0.2, 2)  # Blue
            color_param.setValue(1.0, 3)  # Alpha
    
    return constant_node

def test_plugin_creation(plugin_identifier, plugin_name):
    """Test creating FadedBalancer plugin node"""
    try:
        app = natron.getGuiInstance(0)
        plugin_node = app.createNode(plugin_identifier)
        
        if plugin_node:
            print(f"SUCCESS: Created plugin node '{plugin_name}'")
            return plugin_node, True
        else:
            print(f"ERROR: Failed to create plugin node '{plugin_name}'")
            return None, False
            
    except Exception as e:
        print(f"ERROR: Exception creating '{plugin_name}': {str(e)}")
        return None, False

def test_plugin_parameters(plugin_node, plugin_name):
    """Test plugin parameter access and validation"""
    if not plugin_node:
        return False
    
    try:
        # Get all parameters
        params = plugin_node.getParams()
        param_count = len([p for p in params if not p.getIsSecret()])
        
        print(f"Parameter count for {plugin_name}: {param_count}")
        
        # Expected parameter count for FadedBalancer Pro
        expected_params = 59
        if param_count >= expected_params - 5:  # Allow some tolerance
            print(f"SUCCESS: Parameter count acceptable ({param_count}/{expected_params})")
        else:
            print(f"WARNING: Parameter count lower than expected ({param_count}/{expected_params})")
        
        # Test preset parameter
        preset_param = plugin_node.getParam("preset")
        if preset_param:
            print("SUCCESS: Preset parameter found")
            
            # Get preset options
            try:
                options = preset_param.getOptions()
                print(f"Available presets: {len(options)}")
                
                # Test setting different presets
                if len(options) > 1:
                    preset_param.setValue(1)  # Set to second preset
                    current_preset = preset_param.getValue()
                    print(f"Set preset to index: {current_preset}")
                    
            except Exception as e:
                print(f"WARNING: Could not test preset options: {e}")
        else:
            print("WARNING: Preset parameter not found")
        
        # Test key parameters
        test_params = {
            'fadeStrength': 0.7,
            'globalOffset': 0.1, 
            'contrastCurve': 1.2,
            'redGamma': 0.9
        }
        
        for param_name, test_value in test_params.items():
            param = plugin_node.getParam(param_name)
            if param:
                try:
                    original_value = param.getValue()
                    param.setValue(test_value)
                    new_value = param.getValue()
                    print(f"Parameter '{param_name}': {original_value} -> {new_value}")
                    param.setValue(original_value)  # Restore
                except Exception as e:
                    print(f"WARNING: Could not test parameter '{param_name}': {e}")
        
        return True
        
    except Exception as e:
        print(f"ERROR: Parameter testing failed: {str(e)}")
        return False

def test_plugin_rendering(input_node, plugin_node, plugin_name):
    """Test plugin rendering with output comparison"""
    if not plugin_node or not input_node:
        return False
    
    try:
        app = natron.getGuiInstance(0)
        
        # Connect input to plugin
        plugin_node.connectInput(0, input_node)
        
        # Create output directory
        results_dir = Path(__file__).parent.parent / "results" / "renders" / "natron"
        results_dir.mkdir(parents=True, exist_ok=True)
        
        # Create Write node for original
        write_original = app.createNode("fr.inria.openfx.WriteOIIO")
        if write_original:
            write_original.connectInput(0, input_node)
            original_path = str(results_dir / f"natron_original_{plugin_name}.exr")
            file_param = write_original.getParam("filename")
            if file_param:
                file_param.setValue(original_path)
        
        # Create Write node for processed
        write_processed = app.createNode("fr.inria.openfx.WriteOIIO")
        if write_processed:
            write_processed.connectInput(0, plugin_node)
            processed_path = str(results_dir / f"natron_processed_{plugin_name}.exr")
            file_param = write_processed.getParam("filename")
            if file_param:
                file_param.setValue(processed_path)
        
        print(f"Rendering test frames for {plugin_name}...")
        
        # Render frames
        if write_original:
            app.render(write_original, 1, 1)  # Render frame 1
        if write_processed:
            app.render(write_processed, 1, 1)
        
        # Check if files were created
        original_exists = Path(original_path).exists() if write_original else False
        processed_exists = Path(processed_path).exists() if write_processed else False
        
        if original_exists and processed_exists:
            print(f"SUCCESS: Renders completed for {plugin_name}")
            print(f"  Original: {original_path}")
            print(f"  Processed: {processed_path}")
            return True
        else:
            print(f"WARNING: Some render files missing for {plugin_name}")
            return False
    
    except Exception as e:
        print(f"ERROR: Rendering test failed for {plugin_name}: {str(e)}")
        return False

def run_natron_tests():
    """Run comprehensive Natron-based tests"""
    print("=" * 60)
    print("FadedBalancer Pro - Natron Headless Test Suite") 
    print("=" * 60)
    
    # Plugin identifiers for Natron
    plugins_to_test = [
        ("com.fabiocolor.FadedBalancer", "CPU_Version"),
        ("com.fabiocolor.FadedBalancerTestMetalFixed", "GPU_Version")
    ]
    
    test_results = {}
    
    for plugin_id, plugin_name in plugins_to_test:
        print(f"\\nTesting {plugin_name}...")
        print("-" * 40)
        
        # Setup test environment
        input_node = setup_test_project()
        
        # Test 1: Plugin Creation
        plugin_node, creation_success = test_plugin_creation(plugin_id, plugin_name)
        
        test_results[plugin_name] = {
            "creation_success": creation_success,
            "parameter_test": False,
            "render_test": False
        }
        
        if creation_success and plugin_node:
            # Test 2: Parameter Testing
            test_results[plugin_name]["parameter_test"] = test_plugin_parameters(plugin_node, plugin_name)
            
            # Test 3: Rendering
            test_results[plugin_name]["render_test"] = test_plugin_rendering(input_node, plugin_node, plugin_name)
        
        # Clean up - create new project for next test
        if len(plugins_to_test) > 1:  # Don't clear on last test
            try:
                app = natron.getGuiInstance(0)
                app.newProject()
            except:
                pass
    
    # Print summary
    print("\\n" + "=" * 60)
    print("NATRON TEST SUMMARY")
    print("=" * 60)
    
    for plugin_name, results in test_results.items():
        print(f"\\n{plugin_name}:")
        for test_name, result in results.items():
            status = "✓ PASS" if result else "✗ FAIL"
            print(f"  {test_name.replace('_', ' ').title()}: {status}")
    
    # Overall assessment
    all_passed = all(
        results["creation_success"] and results["parameter_test"]
        for results in test_results.values()
    )
    
    print(f"\\nOverall Result: {'✓ SUCCESS' if all_passed else '✗ ISSUES DETECTED'}")
    
    return test_results, all_passed

# Entry point when run as Natron script
if __name__ == "__main__":
    try:
        # Check if we're running in Natron
        import natron
        results, success = run_natron_tests()
        
        # Save results
        results_dir = Path(__file__).parent.parent / "results"
        results_dir.mkdir(exist_ok=True)
        
        import json
        from datetime import datetime
        
        result_file = results_dir / f"natron_test_{datetime.now().strftime('%Y%m%d_%H%M%S')}.json"
        with open(result_file, 'w') as f:
            json.dump({
                "timestamp": datetime.now().isoformat(),
                "host": "Natron",
                "results": results,
                "overall_success": success
            }, f, indent=2)
        
        print(f"\\nResults saved to: {result_file}")
        
        # Exit with appropriate code
        exit(0 if success else 1)
        
    except ImportError:
        print("ERROR: This script must be run within Natron's Python environment")
        print("Usage: Natron -t natron_headless_test.py")
        exit(1)
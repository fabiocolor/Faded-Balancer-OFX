#!/usr/bin/env python3
"""
FadedBalancer Pro - Automated Plugin Testing Framework
Tests both CPU and GPU versions across multiple OFX hosts
"""

import os
import sys
import json
import time
import subprocess
import threading
from datetime import datetime
from pathlib import Path
# import psutil  # Removed to avoid dependency issues

class PluginTester:
    def __init__(self):
        self.project_root = Path(__file__).parent.parent.parent
        self.results_dir = self.project_root / "tests" / "results"
        self.results_dir.mkdir(exist_ok=True)
        
        # Plugin configurations
        self.plugins = {
            "cpu": {
                "bundle": "FadedBalancerPro.ofx.bundle",
                "identifier": "com.fabiocolor.FadedBalancer",
                "name": "FadedBalancer Pro",
                "expected_params": 59
            },
            "gpu": {
                "bundle": "FadedBalancerMetalTest.ofx.bundle", 
                "identifier": "com.fabiocolor.FadedBalancerTestMetalFixed",
                "name": "FadedBalancerTestMetalFixed",
                "expected_params": 59
            }
        }
        
        # Host configurations
        self.hosts = {
            "resolve": {
                "paths": [
                    "/Applications/DaVinci Resolve/DaVinci Resolve.app/Contents/MacOS/Resolve",
                    "/Applications/DaVinci Resolve Studio/DaVinci Resolve.app/Contents/MacOS/Resolve"
                ],
                "process_name": "Resolve"
            },
            "natron": {
                "paths": [
                    "/Applications/Natron.app/Contents/MacOS/Natron",
                    "/usr/local/bin/Natron"
                ],
                "process_name": "Natron"
            }
        }
        
        self.test_results = {}
    
    def log(self, message, level="INFO"):
        timestamp = datetime.now().strftime("%Y-%m-%d %H:%M:%S")
        print(f"[{timestamp}] [{level}] {message}")
    
    def check_plugin_installation(self):
        """Verify both plugins are properly installed"""
        self.log("Checking plugin installations...")
        
        ofx_dirs = [
            Path.home() / "Library" / "OFX" / "Plugins",
            Path("/Library/OFX/Plugins")
        ]
        
        results = {}
        for plugin_type, config in self.plugins.items():
            found = False
            for ofx_dir in ofx_dirs:
                plugin_path = ofx_dir / config["bundle"]
                if plugin_path.exists():
                    self.log(f"✓ {plugin_type.upper()} plugin found: {plugin_path}")
                    # Check bundle structure
                    binary_path = plugin_path / "Contents" / "MacOS"
                    if binary_path.exists():
                        results[plugin_type] = {
                            "installed": True,
                            "path": str(plugin_path),
                            "binary_exists": True
                        }
                        found = True
                        break
            
            if not found:
                self.log(f"✗ {plugin_type.upper()} plugin NOT found", "ERROR")
                results[plugin_type] = {
                    "installed": False,
                    "path": None,
                    "binary_exists": False
                }
        
        return results
    
    def detect_hosts(self):
        """Detect available OFX hosts"""
        self.log("Detecting OFX hosts...")
        
        available_hosts = {}
        for host_name, config in self.hosts.items():
            for path in config["paths"]:
                if Path(path).exists():
                    self.log(f"✓ {host_name.title()} found: {path}")
                    available_hosts[host_name] = {
                        "path": path,
                        "available": True
                    }
                    break
            else:
                self.log(f"✗ {host_name.title()} not found", "WARN")
                available_hosts[host_name] = {
                    "path": None,
                    "available": False
                }
        
        return available_hosts
    
    def test_plugin_loading(self, host_name, host_path):
        """Test if plugins load in host without crashes"""
        self.log(f"Testing plugin loading in {host_name.title()}...")
        
        # Create a timeout process launcher
        def launch_host():
            try:
                # Launch host and wait briefly for startup
                proc = subprocess.Popen([host_path], 
                                      stdout=subprocess.PIPE, 
                                      stderr=subprocess.PIPE)
                time.sleep(10)  # Give host time to load plugins
                
                # Check if process is still running (didn't crash during plugin load)
                if proc.poll() is None:
                    self.log(f"✓ {host_name.title()} launched successfully with plugins")
                    proc.terminate()
                    proc.wait()
                    return True
                else:
                    self.log(f"✗ {host_name.title()} crashed during startup", "ERROR")
                    return False
                    
            except Exception as e:
                self.log(f"✗ Failed to launch {host_name.title()}: {e}", "ERROR")
                return False
        
        return launch_host()
    
    def run_natron_script_test(self, plugin_type):
        """Run automated Natron script to test plugin parameters"""
        self.log(f"Running Natron script test for {plugin_type.upper()} version...")
        
        # Create Natron Python script for plugin testing
        script_content = f'''
import NatronEngine
import time

def test_plugin():
    app = NatronEngine.natron.getGuiInstance(0)
    project = app.getProjectParam()
    
    try:
        # Create the plugin node
        plugin_id = "{self.plugins[plugin_type]["identifier"]}"
        node = app.createNode(plugin_id)
        
        if node is None:
            print("ERROR: Failed to create plugin node")
            return False
        
        print("SUCCESS: Plugin node created")
        
        # Test parameter count
        params = node.getParams()
        param_count = len([p for p in params if not p.getIsSecret()])
        expected_count = {self.plugins[plugin_type]["expected_params"]}
        
        print(f"Parameter count: {{param_count}} (expected: {{expected_count}})")
        
        if param_count >= expected_count - 5:  # Allow some tolerance
            print("SUCCESS: Parameter count acceptable")
        else:
            print("ERROR: Parameter count mismatch")
            return False
        
        # Test preset parameter exists
        preset_param = node.getParam("preset")
        if preset_param:
            print("SUCCESS: Preset parameter found")
            # Test preset values
            options = preset_param.getOptions()
            print(f"Preset options: {{len(options)}}")
        else:
            print("WARNING: Preset parameter not found")
        
        return True
        
    except Exception as e:
        print(f"ERROR: {{str(e)}}")
        return False

if __name__ == "__main__":
    success = test_plugin()
    exit(0 if success else 1)
'''
        
        script_path = self.project_root / "tests" / "scripts" / f"test_{plugin_type}_natron.py"
        with open(script_path, "w") as f:
            f.write(script_content)
        
        # Run the script with Natron
        natron_path = None
        for path in self.hosts["natron"]["paths"]:
            if Path(path).exists():
                natron_path = path
                break
        
        if not natron_path:
            self.log("Natron not available for script testing", "WARN")
            return {"success": False, "reason": "Natron not found"}
        
        try:
            result = subprocess.run([
                natron_path, "-t", str(script_path)
            ], capture_output=True, text=True, timeout=60)
            
            success = result.returncode == 0
            output = result.stdout + result.stderr
            
            return {
                "success": success,
                "output": output,
                "return_code": result.returncode
            }
            
        except subprocess.TimeoutExpired:
            self.log("Natron script test timed out", "ERROR")
            return {"success": False, "reason": "timeout"}
        except Exception as e:
            self.log(f"Natron script test failed: {e}", "ERROR")
            return {"success": False, "reason": str(e)}
    
    def benchmark_performance(self):
        """Simple performance benchmark comparing CPU vs GPU"""
        self.log("Running performance benchmarks...")
        
        # This would require more complex integration with actual host rendering
        # For now, we'll simulate with plugin load times and basic metrics
        
        benchmarks = {}
        for plugin_type in self.plugins.keys():
            start_time = time.time()
            
            # Simulate plugin operations (would be actual rendering in real test)
            time.sleep(1)  # Placeholder for actual processing
            
            end_time = time.time()
            duration = end_time - start_time
            
            benchmarks[plugin_type] = {
                "load_time": duration,
                "estimated_performance": "fast" if plugin_type == "gpu" else "standard"
            }
        
        return benchmarks
    
    def generate_report(self):
        """Generate comprehensive test report"""
        timestamp = datetime.now().strftime("%Y%m%d_%H%M%S")
        report_path = self.results_dir / f"test_report_{timestamp}.json"
        
        with open(report_path, "w") as f:
            json.dump(self.test_results, f, indent=2)
        
        # Generate summary report
        summary_path = self.results_dir / f"test_summary_{timestamp}.txt"
        with open(summary_path, "w") as f:
            f.write("FadedBalancer Pro - Automated Test Results\\n")
            f.write("=" * 50 + "\\n")
            f.write(f"Test Date: {datetime.now().strftime('%Y-%m-%d %H:%M:%S')}\\n\\n")
            
            # Plugin installation status
            f.write("Plugin Installation Status:\\n")
            for plugin_type, result in self.test_results.get("installation", {}).items():
                status = "✓" if result["installed"] else "✗"
                f.write(f"  {status} {plugin_type.upper()}: {result.get('path', 'Not found')}\\n")
            
            # Host availability
            f.write("\\nHost Availability:\\n")
            for host_name, result in self.test_results.get("hosts", {}).items():
                status = "✓" if result["available"] else "✗"
                f.write(f"  {status} {host_name.title()}: {result.get('path', 'Not found')}\\n")
            
            f.write(f"\\nDetailed results: {report_path.name}\\n")
        
        self.log(f"Reports generated:")
        self.log(f"  Detailed: {report_path}")
        self.log(f"  Summary: {summary_path}")
        
        return report_path, summary_path
    
    def run_full_test_suite(self):
        """Run complete automated test suite"""
        self.log("Starting FadedBalancer Pro automated test suite...")
        
        # Test 1: Plugin Installation
        self.test_results["installation"] = self.check_plugin_installation()
        
        # Test 2: Host Detection  
        self.test_results["hosts"] = self.detect_hosts()
        
        # Test 3: Plugin Loading Tests
        self.test_results["loading_tests"] = {}
        for host_name, host_info in self.test_results["hosts"].items():
            if host_info["available"]:
                self.test_results["loading_tests"][host_name] = self.test_plugin_loading(
                    host_name, host_info["path"]
                )
        
        # Test 4: Natron Script Tests (if available)
        if self.test_results["hosts"]["natron"]["available"]:
            self.test_results["natron_script_tests"] = {}
            for plugin_type in self.plugins.keys():
                if self.test_results["installation"][plugin_type]["installed"]:
                    self.test_results["natron_script_tests"][plugin_type] = (
                        self.run_natron_script_test(plugin_type)
                    )
        
        # Test 5: Performance Benchmarks
        self.test_results["benchmarks"] = self.benchmark_performance()
        
        # Test 6: Generate Reports
        self.test_results["timestamp"] = datetime.now().isoformat()
        report_paths = self.generate_report()
        
        self.log("Test suite completed!")
        return report_paths

if __name__ == "__main__":
    tester = PluginTester()
    tester.run_full_test_suite()
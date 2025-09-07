#!/usr/bin/env python3
"""
Master Test Runner for FadedBalancer Pro
Orchestrates all testing components based on the professional OFX testing guide
CI/CD Ready with comprehensive reporting
"""

import os
import sys
import json
import time
import subprocess
from pathlib import Path
from datetime import datetime
import argparse

class MasterTestRunner:
    def __init__(self):
        self.project_root = Path(__file__).parent.parent.parent
        self.tests_dir = Path(__file__).parent
        self.results_dir = self.tests_dir.parent / "results"
        self.results_dir.mkdir(exist_ok=True)
        
        self.test_results = {}
        self.start_time = datetime.now()
    
    def log(self, message, level="INFO"):
        """Structured logging"""
        timestamp = datetime.now().strftime("%H:%M:%S")
        print(f"[{timestamp}] [{level}] {message}")
    
    def run_test_script(self, script_name, description, timeout=300):
        """Run a test script and capture results"""
        self.log(f"Running {description}...")
        
        script_path = self.tests_dir / script_name
        if not script_path.exists():
            return {"success": False, "error": f"Script not found: {script_name}"}
        
        try:
            start_time = time.time()
            result = subprocess.run([
                sys.executable, str(script_path)
            ], capture_output=True, text=True, timeout=timeout)
            
            duration = time.time() - start_time
            
            success = result.returncode == 0
            
            return {
                "success": success,
                "return_code": result.returncode,
                "duration": duration,
                "stdout": result.stdout,
                "stderr": result.stderr,
                "script": script_name
            }
            
        except subprocess.TimeoutExpired:
            return {
                "success": False,
                "error": "Test timed out",
                "timeout": timeout,
                "script": script_name
            }
        except Exception as e:
            return {
                "success": False,
                "error": str(e),
                "script": script_name
            }
    
    def run_external_host_test(self, host_name, command, description):
        """Run test in external host application"""
        self.log(f"Running {description}...")
        
        try:
            if host_name == "nuke":
                # Check if Nuke is available
                nuke_paths = [
                    "/Applications/Nuke13.2v6/Nuke13.2v6.app/Contents/MacOS/Nuke13.2v6",
                    "/Applications/Nuke12.2v7/Nuke12.2v7.app/Contents/MacOS/Nuke12.2v7",
                    "/usr/local/Nuke*/Nuke*"
                ]
                
                nuke_path = None
                for path in nuke_paths:
                    if Path(path).exists():
                        nuke_path = path
                        break
                
                if not nuke_path:
                    return {
                        "success": False,
                        "error": "Nuke not found",
                        "host": host_name
                    }
                
                # Run Nuke in headless mode
                result = subprocess.run([
                    nuke_path, "-t", str(self.tests_dir / "nuke_headless_test.py")
                ], capture_output=True, text=True, timeout=180)
                
            elif host_name == "natron":
                natron_path = "/Applications/Natron.app/Contents/MacOS/Natron"
                if not Path(natron_path).exists():
                    return {
                        "success": False,
                        "error": "Natron not found",
                        "host": host_name
                    }
                
                # Run Natron in headless mode
                result = subprocess.run([
                    natron_path, "-t", str(self.tests_dir / "natron_headless_test.py")
                ], capture_output=True, text=True, timeout=120)
            
            else:
                return {
                    "success": False,
                    "error": f"Unknown host: {host_name}",
                    "host": host_name
                }
            
            return {
                "success": result.returncode == 0,
                "return_code": result.returncode,
                "stdout": result.stdout,
                "stderr": result.stderr,
                "host": host_name
            }
            
        except subprocess.TimeoutExpired:
            return {
                "success": False,
                "error": f"{host_name} test timed out",
                "host": host_name
            }
        except Exception as e:
            return {
                "success": False,
                "error": str(e),
                "host": host_name
            }
    
    def run_basic_validation(self):
        """Run basic plugin validation tests"""
        self.log("=" * 50)
        self.log("PHASE 1: Basic Plugin Validation")
        self.log("=" * 50)
        
        # Test 1: Quick validation
        self.test_results["quick_validation"] = self.run_test_script(
            "quick_test.py",
            "Quick plugin and host validation",
            timeout=60
        )
        
        # Test 2: Binary validation
        self.test_results["binary_validation"] = self.run_test_script(
            "binary_validator.py", 
            "Plugin binary validation",
            timeout=30
        )
        
        # Summary
        basic_success = (
            self.test_results["quick_validation"]["success"] and
            self.test_results["binary_validation"]["success"]
        )
        
        self.log(f"Basic validation: {'✅ PASSED' if basic_success else '❌ FAILED'}")
        return basic_success
    
    def run_host_rendering_tests(self):
        """Run headless rendering tests in available hosts"""
        self.log("=" * 50)
        self.log("PHASE 2: Host Rendering Tests")
        self.log("=" * 50)
        
        # Test Nuke (if available)
        self.test_results["nuke_rendering"] = self.run_external_host_test(
            "nuke", None, "Nuke headless rendering test"
        )
        
        # Test Natron (if available)  
        self.test_results["natron_rendering"] = self.run_external_host_test(
            "natron", None, "Natron headless rendering test"
        )
        
        # Summary
        rendering_tests = ["nuke_rendering", "natron_rendering"]
        successful_hosts = sum(1 for test in rendering_tests 
                             if self.test_results[test]["success"])
        
        self.log(f"Host rendering tests: {successful_hosts}/{len(rendering_tests)} hosts successful")
        return successful_hosts > 0
    
    def run_advanced_tests(self):
        """Run advanced testing components"""
        self.log("=" * 50)
        self.log("PHASE 3: Advanced Tests")  
        self.log("=" * 50)
        
        # Test 1: Render comparison
        self.test_results["render_comparison"] = self.run_test_script(
            "render_comparison.py",
            "CPU vs GPU render comparison",
            timeout=60
        )
        
        # Test 2: Resolve Fusion setup
        self.test_results["resolve_fusion"] = self.run_test_script(
            "resolve_fusion_test.py",
            "DaVinci Resolve Fusion composition setup",
            timeout=30
        )
        
        # Test 3: UI Automation (if permissions available)
        self.test_results["ui_automation"] = self.run_test_script(
            "ui_automation_test.py", 
            "UI automation testing",
            timeout=120
        )
        
        # Summary
        advanced_tests = ["render_comparison", "resolve_fusion", "ui_automation"]
        successful_advanced = sum(1 for test in advanced_tests
                                if self.test_results[test]["success"])
        
        self.log(f"Advanced tests: {successful_advanced}/{len(advanced_tests)} successful")
        return successful_advanced >= 1  # At least one advanced test should pass
    
    def generate_comprehensive_report(self):
        """Generate comprehensive test report"""
        self.log("=" * 50)
        self.log("GENERATING COMPREHENSIVE REPORT")
        self.log("=" * 50)
        
        end_time = datetime.now()
        total_duration = (end_time - self.start_time).total_seconds()
        
        # Categorize results
        phases = {
            "Basic Validation": ["quick_validation", "binary_validation"],
            "Host Rendering": ["nuke_rendering", "natron_rendering"],
            "Advanced Testing": ["render_comparison", "resolve_fusion", "ui_automation"]
        }
        
        phase_results = {}
        for phase_name, tests in phases.items():
            successful = sum(1 for test in tests if self.test_results.get(test, {}).get("success", False))
            phase_results[phase_name] = {
                "successful": successful,
                "total": len(tests),
                "success_rate": successful / len(tests) if tests else 0
            }
        
        # Overall assessment
        total_tests = len(self.test_results)
        successful_tests = sum(1 for result in self.test_results.values() if result.get("success", False))
        overall_success_rate = successful_tests / total_tests if total_tests else 0
        
        # Critical tests (must pass for CI)
        critical_tests = ["quick_validation", "binary_validation"]
        critical_passed = all(self.test_results.get(test, {}).get("success", False) for test in critical_tests)
        
        # Generate report
        timestamp = datetime.now().strftime("%Y%m%d_%H%M%S")
        report = {
            "test_session": {
                "timestamp": self.start_time.isoformat(),
                "duration_seconds": total_duration,
                "platform": "macOS",
                "project": "FadedBalancer Pro"
            },
            "summary": {
                "total_tests": total_tests,
                "successful_tests": successful_tests,
                "success_rate": overall_success_rate,
                "critical_tests_passed": critical_passed,
                "phases": phase_results
            },
            "detailed_results": self.test_results,
            "recommendations": self._generate_recommendations(),
            "ci_status": "PASS" if critical_passed else "FAIL"
        }
        
        # Save reports
        json_report = self.results_dir / f"master_test_report_{timestamp}.json"
        with open(json_report, 'w') as f:
            json.dump(report, f, indent=2)
        
        # Human-readable summary
        summary_report = self.results_dir / f"test_summary_{timestamp}.txt"
        with open(summary_report, 'w') as f:
            f.write("FadedBalancer Pro - Comprehensive Test Report\\n")
            f.write("=" * 60 + "\\n")
            f.write(f"Test Date: {self.start_time.strftime('%Y-%m-%d %H:%M:%S')}\\n")
            f.write(f"Duration: {total_duration:.1f} seconds\\n")
            f.write(f"Platform: macOS\\n\\n")
            
            f.write("PHASE RESULTS:\\n")
            f.write("-" * 20 + "\\n")
            for phase_name, results in phase_results.items():
                status = "✅" if results["success_rate"] > 0.5 else "❌"
                f.write(f"{status} {phase_name}: {results['successful']}/{results['total']} tests passed\\n")
            
            f.write(f"\\nOVERALL: {successful_tests}/{total_tests} tests successful ({overall_success_rate:.1%})\\n")
            f.write(f"CI STATUS: {'✅ PASS' if critical_passed else '❌ FAIL'}\\n")
            
            if not critical_passed:
                f.write("\\nCRITICAL ISSUES:\\n")
                for test in critical_tests:
                    if not self.test_results.get(test, {}).get("success", False):
                        f.write(f"  • {test} failed\\n")
        
        # Console output
        self.log(f"Test session completed in {total_duration:.1f}s")
        self.log(f"Results: {successful_tests}/{total_tests} tests successful")
        self.log(f"CI Status: {'✅ PASS' if critical_passed else '❌ FAIL'}")
        self.log(f"JSON Report: {json_report}")
        self.log(f"Summary: {summary_report}")
        
        return report, critical_passed
    
    def _generate_recommendations(self):
        """Generate recommendations based on test results"""
        recommendations = []
        
        # Check basic validation
        if not self.test_results.get("quick_validation", {}).get("success"):
            recommendations.append("Fix plugin installation - plugins not detected properly")
        
        if not self.test_results.get("binary_validation", {}).get("success"):
            recommendations.append("Check plugin binary integrity and OFX symbols")
        
        # Check host tests
        if not self.test_results.get("nuke_rendering", {}).get("success"):
            recommendations.append("Test plugin manually in Nuke or verify Nuke installation")
            
        if not self.test_results.get("natron_rendering", {}).get("success"):
            recommendations.append("Test plugin manually in Natron - good for debugging")
        
        # Check advanced tests
        if not self.test_results.get("render_comparison", {}).get("success"):
            recommendations.append("Run rendering tests first to generate comparison data")
        
        if not self.test_results.get("ui_automation", {}).get("success"):
            recommendations.append("Enable macOS accessibility permissions for UI automation")
        
        # General recommendations
        recommendations.extend([
            "Run manual tests in DaVinci Resolve (most important target)",
            "Compare CPU vs GPU performance and output quality",
            "Test all 59 parameters and 10 presets functionality",
            "Verify universal binary compatibility on both Intel and Apple Silicon"
        ])
        
        return recommendations
    
    def run_comprehensive_test_suite(self, skip_hosts=False, skip_advanced=False):
        """Run the complete test suite"""
        self.log("🚀 Starting FadedBalancer Pro Comprehensive Test Suite")
        self.log(f"Project: {self.project_root}")
        self.log(f"Results: {self.results_dir}")
        
        # Phase 1: Basic validation (always required)
        basic_success = self.run_basic_validation()
        
        if not basic_success:
            self.log("❌ Basic validation failed - stopping test suite")
            report, success = self.generate_comprehensive_report()
            return success
        
        # Phase 2: Host rendering tests
        if not skip_hosts:
            self.run_host_rendering_tests()
        else:
            self.log("⏩ Skipping host rendering tests")
        
        # Phase 3: Advanced tests  
        if not skip_advanced:
            self.run_advanced_tests()
        else:
            self.log("⏩ Skipping advanced tests")
        
        # Generate final report
        report, success = self.generate_comprehensive_report()
        
        return success

def main():
    """Main entry point with command line options"""
    parser = argparse.ArgumentParser(description="FadedBalancer Pro Comprehensive Test Suite")
    parser.add_argument("--skip-hosts", action="store_true", 
                       help="Skip host application tests (Nuke, Natron)")
    parser.add_argument("--skip-advanced", action="store_true",
                       help="Skip advanced tests (UI automation, etc.)")
    parser.add_argument("--basic-only", action="store_true",
                       help="Run only basic validation tests")
    
    args = parser.parse_args()
    
    if args.basic_only:
        args.skip_hosts = True
        args.skip_advanced = True
    
    runner = MasterTestRunner()
    success = runner.run_comprehensive_test_suite(
        skip_hosts=args.skip_hosts,
        skip_advanced=args.skip_advanced
    )
    
    # Exit with appropriate code for CI/CD
    sys.exit(0 if success else 1)

if __name__ == "__main__":
    main()
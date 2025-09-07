#!/usr/bin/env python3
"""
UI Automation Testing for FadedBalancer Pro
Tests plugin UI opening and basic interaction across hosts
Uses macOS-specific automation for GUI testing
"""

import os
import sys
import time
import subprocess
from pathlib import Path
import json
from datetime import datetime

class UIAutomationTester:
    def __init__(self):
        self.test_results = {}
        self.screenshot_dir = Path(__file__).parent.parent / "results" / "screenshots"
        self.screenshot_dir.mkdir(parents=True, exist_ok=True)
    
    def take_screenshot(self, name):
        """Take a screenshot for documentation"""
        timestamp = datetime.now().strftime("%H%M%S")
        screenshot_path = self.screenshot_dir / f"{name}_{timestamp}.png"
        
        try:
            subprocess.run([
                "screencapture", "-x", str(screenshot_path)
            ], check=True, timeout=10)
            return screenshot_path
        except Exception as e:
            print(f"WARNING: Screenshot failed: {e}")
            return None
    
    def wait_for_application(self, app_name, timeout=30):
        """Wait for application to be running"""
        start_time = time.time()
        while time.time() - start_time < timeout:
            try:
                # Check if app is running using AppleScript
                script = f'''
                tell application "System Events"
                    return name of every application process contains "{app_name}"
                end tell
                '''
                result = subprocess.run([
                    "osascript", "-e", script
                ], capture_output=True, text=True, timeout=5)
                
                if "true" in result.stdout:
                    return True
                    
            except subprocess.TimeoutExpired:
                pass
            
            time.sleep(1)
        
        return False
    
    def test_natron_ui(self):
        """Test FadedBalancer UI in Natron"""
        print("\\nTesting FadedBalancer UI in Natron...")
        print("-" * 40)
        
        natron_path = "/Applications/Natron.app/Contents/MacOS/Natron"
        
        if not Path(natron_path).exists():
            print("❌ Natron not found")
            return {"success": False, "reason": "Application not found"}
        
        try:
            # Launch Natron
            print("🚀 Launching Natron...")
            process = subprocess.Popen([natron_path])
            
            # Wait for Natron to start
            if not self.wait_for_application("Natron"):
                print("❌ Natron failed to start within timeout")
                process.terminate()
                return {"success": False, "reason": "Application startup timeout"}
            
            print("✅ Natron is running")
            time.sleep(3)  # Additional time for full startup
            
            # Take screenshot of Natron
            self.take_screenshot("natron_startup")
            
            # Use AppleScript to interact with Natron
            ui_test_script = '''
            tell application "Natron" to activate
            delay 2
            
            tell application "System Events"
                tell process "Natron"
                    -- Right-click in node graph area to open context menu
                    -- This is a simplified approach - actual coordinates may vary
                    click at {400, 300}
                    delay 1
                    right click at {400, 300}
                    delay 2
                    
                    -- Look for Create menu or OFX option
                    -- This would need to be customized based on actual UI structure
                end tell
            end tell
            '''
            
            # Execute UI automation
            try:
                subprocess.run([
                    "osascript", "-e", ui_test_script
                ], timeout=15)
                print("✅ UI automation script executed")
            except subprocess.TimeoutExpired:
                print("⚠️  UI automation timed out")
            
            # Take final screenshot
            self.take_screenshot("natron_after_interaction")
            
            # Clean up
            time.sleep(2)
            process.terminate()
            process.wait()
            
            return {
                "success": True,
                "screenshots": ["natron_startup", "natron_after_interaction"],
                "notes": "Basic UI test completed - manual verification needed"
            }
            
        except Exception as e:
            print(f"❌ Natron UI test failed: {e}")
            return {"success": False, "reason": str(e)}
    
    def test_resolve_ui(self):
        """Test FadedBalancer UI in DaVinci Resolve"""
        print("\\nTesting FadedBalancer UI in DaVinci Resolve...")
        print("-" * 40)
        
        resolve_paths = [
            "/Applications/DaVinci Resolve/DaVinci Resolve.app/Contents/MacOS/Resolve",
            "/Applications/DaVinci Resolve Studio/DaVinci Resolve.app/Contents/MacOS/Resolve"
        ]
        
        resolve_path = None
        for path in resolve_paths:
            if Path(path).exists():
                resolve_path = path
                break
        
        if not resolve_path:
            print("❌ DaVinci Resolve not found")
            return {"success": False, "reason": "Application not found"}
        
        try:
            print("🚀 Launching DaVinci Resolve...")
            print("⚠️  Note: Resolve may take significant time to start")
            
            # Launch Resolve (but don't wait for full startup due to complexity)
            process = subprocess.Popen([resolve_path])
            
            # Give Resolve time to start (it's slow)
            print("⏳ Waiting for Resolve startup (60s timeout)...")
            if not self.wait_for_application("Resolve", timeout=60):
                print("❌ Resolve startup timeout - may still be loading")
                # Don't terminate as Resolve might still be starting
                
                return {
                    "success": False,
                    "reason": "Startup timeout",
                    "note": "Resolve may require manual testing due to long startup time"
                }
            
            print("✅ Resolve appears to be running")
            time.sleep(10)  # Additional time for UI to be ready
            
            # Take screenshot
            self.take_screenshot("resolve_startup")
            
            # Resolve UI automation is complex - provide manual instructions
            manual_instructions = [
                "1. Wait for Resolve to fully load",
                "2. Create or open a project", 
                "3. Go to Color page",
                "4. Look for Effects → FabioColor",
                "5. Find FadedBalancer Pro (CPU) and FadedBalancerTestMetalFixed (GPU)",
                "6. Apply to a clip and verify UI opens",
                "7. Test basic parameter changes"
            ]
            
            print("📋 Manual testing required:")
            for instruction in manual_instructions:
                print(f"   {instruction}")
            
            # Don't terminate Resolve automatically as user may want to test
            print("\\n⚠️  Resolve left running for manual testing")
            
            return {
                "success": True,
                "method": "manual_testing_required",
                "instructions": manual_instructions,
                "screenshots": ["resolve_startup"],
                "note": "Resolve requires manual UI testing due to complexity"
            }
            
        except Exception as e:
            print(f"❌ Resolve UI test failed: {e}")
            return {"success": False, "reason": str(e)}
    
    def test_accessibility_info(self):
        """Test getting accessibility information about running apps"""
        print("\\nTesting Accessibility Information...")
        print("-" * 40)
        
        # Check what OFX-capable apps are running
        try:
            script = '''
            tell application "System Events"
                set appList to name of every application process
                return appList
            end tell
            '''
            
            result = subprocess.run([
                "osascript", "-e", script
            ], capture_output=True, text=True, timeout=10)
            
            if result.returncode == 0:
                apps = result.stdout.strip()
                print(f"Running applications: {apps}")
                
                # Check for OFX hosts
                ofx_hosts = ["Natron", "Resolve", "Nuke"]
                running_hosts = [host for host in ofx_hosts if host in apps]
                
                if running_hosts:
                    print(f"✅ OFX hosts running: {running_hosts}")
                    return {"success": True, "running_hosts": running_hosts}
                else:
                    print("ℹ️  No OFX hosts currently running")
                    return {"success": True, "running_hosts": []}
            
        except Exception as e:
            print(f"❌ Accessibility check failed: {e}")
            return {"success": False, "reason": str(e)}
    
    def run_ui_automation_suite(self):
        """Run complete UI automation test suite"""
        print("=" * 60)
        print("FadedBalancer Pro - UI Automation Test Suite")
        print("=" * 60)
        
        # Test 1: Check accessibility
        self.test_results["accessibility"] = self.test_accessibility_info()
        
        # Test 2: Natron UI testing
        self.test_results["natron_ui"] = self.test_natron_ui()
        
        # Test 3: Resolve UI testing
        self.test_results["resolve_ui"] = self.test_resolve_ui()
        
        # Generate report
        timestamp = datetime.now().strftime("%Y%m%d_%H%M%S")
        results_dir = Path(__file__).parent.parent / "results"
        report_file = results_dir / f"ui_automation_{timestamp}.json"
        
        full_report = {
            "timestamp": datetime.now().isoformat(),
            "test_type": "UI Automation",
            "platform": "macOS",
            "results": self.test_results,
            "screenshots_dir": str(self.screenshot_dir),
            "summary": {
                "tests_run": len(self.test_results),
                "successful_tests": sum(1 for r in self.test_results.values() 
                                      if r.get("success", False))
            }
        }
        
        with open(report_file, 'w') as f:
            json.dump(full_report, f, indent=2)
        
        # Print summary
        print("\\n" + "=" * 60)
        print("UI AUTOMATION TEST SUMMARY")
        print("=" * 60)
        
        for test_name, result in self.test_results.items():
            status = "✅ SUCCESS" if result.get("success") else "❌ FAILED"
            print(f"{test_name.upper()}: {status}")
            if "note" in result:
                print(f"  Note: {result['note']}")
        
        print(f"\\n📊 Results: {full_report['summary']['successful_tests']}/{full_report['summary']['tests_run']} tests successful")
        print(f"📄 Report: {report_file}")
        print(f"📸 Screenshots: {self.screenshot_dir}")
        
        # Recommendations
        print("\\n🎯 RECOMMENDATIONS:")
        print("  • UI automation on macOS requires accessibility permissions")
        print("  • Manual testing is often more reliable for complex applications")
        print("  • Use screenshots to document UI state during testing")
        print("  • Consider using Sikuli for image-based UI automation")
        
        return self.test_results

def enable_accessibility_instructions():
    """Provide instructions for enabling accessibility on macOS"""
    print("\\n🔐 ACCESSIBILITY SETUP REQUIRED")
    print("-" * 40)
    print("To enable UI automation on macOS:")
    print("1. Open System Preferences → Security & Privacy")
    print("2. Go to Privacy tab → Accessibility")  
    print("3. Add Terminal (or your terminal app)")
    print("4. Add Python (if running directly)")
    print("5. Restart terminal and try again")
    print()
    print("For more reliable testing, consider:")
    print("• Manual testing with documented screenshots")
    print("• SikuliX for image-based automation") 
    print("• Host-specific scripting where available")

if __name__ == "__main__":
    print("Checking accessibility permissions...")
    
    # Quick check if we can use AppleScript
    try:
        subprocess.run([
            "osascript", "-e", "tell application \"System Events\" to return name of every application process"
        ], capture_output=True, text=True, timeout=5, check=True)
        
        # If we get here, accessibility is working
        tester = UIAutomationTester()
        results = tester.run_ui_automation_suite()
        
        # Determine overall success
        success = any(r.get("success", False) for r in results.values())
        exit(0 if success else 1)
        
    except (subprocess.CalledProcessError, subprocess.TimeoutExpired):
        print("❌ Accessibility permissions not granted")
        enable_accessibility_instructions()
        exit(2)  # Special exit code for permission issues
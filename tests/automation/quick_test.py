#!/usr/bin/env python3
"""
Quick Plugin Test - Simplified version for immediate results
"""

import os
import subprocess
import json
from datetime import datetime
from pathlib import Path

def check_plugin_binaries():
    """Check if plugin binaries exist and have correct structure"""
    plugins_dir = Path.home() / "Library" / "OFX" / "Plugins"
    
    plugins = {
        "FadedBalancerPro.ofx.bundle": "CPU Version",
        "FadedBalancerMetalTest.ofx.bundle": "GPU Version"  
    }
    
    results = {}
    print("🔍 Checking Plugin Installation...")
    print("-" * 40)
    
    for bundle_name, description in plugins.items():
        bundle_path = plugins_dir / bundle_name
        binary_path = bundle_path / "Contents" / "MacOS"
        
        if bundle_path.exists():
            print(f"✓ {description}: FOUND")
            
            # Check for binary file
            binary_files = list(binary_path.glob("*.ofx")) if binary_path.exists() else []
            if binary_files:
                binary_file = binary_files[0]
                file_size = binary_file.stat().st_size
                print(f"  Binary: {binary_file.name} ({file_size:,} bytes)")
                
                # Check architecture
                try:
                    arch_result = subprocess.run(
                        ["file", str(binary_file)], 
                        capture_output=True, text=True, timeout=10
                    )
                    if "universal binary" in arch_result.stdout.lower():
                        print(f"  Architecture: Universal (arm64 + x86_64)")
                    else:
                        print(f"  Architecture: {arch_result.stdout.split()[-1] if arch_result.stdout else 'Unknown'}")
                    
                    results[bundle_name] = {
                        "exists": True,
                        "binary_size": file_size,
                        "architecture": "universal" if "universal" in arch_result.stdout.lower() else "single"
                    }
                except Exception as e:
                    print(f"  Architecture check failed: {e}")
                    results[bundle_name] = {"exists": True, "error": str(e)}
            else:
                print(f"  ❌ No binary file found")
                results[bundle_name] = {"exists": True, "binary_found": False}
        else:
            print(f"✗ {description}: NOT FOUND")
            results[bundle_name] = {"exists": False}
    
    return results

def check_host_applications():
    """Check for available OFX host applications"""
    hosts = {
        "DaVinci Resolve": [
            "/Applications/DaVinci Resolve/DaVinci Resolve.app/Contents/MacOS/Resolve",
            "/Applications/DaVinci Resolve Studio/DaVinci Resolve.app/Contents/MacOS/Resolve"
        ],
        "Natron": [
            "/Applications/Natron.app/Contents/MacOS/Natron"
        ]
    }
    
    results = {}
    print("\\n🎬 Checking Host Applications...")
    print("-" * 40)
    
    for host_name, paths in hosts.items():
        found = False
        for path in paths:
            if Path(path).exists():
                print(f"✓ {host_name}: FOUND at {path}")
                results[host_name] = {"available": True, "path": path}
                found = True
                break
        
        if not found:
            print(f"✗ {host_name}: NOT FOUND")
            results[host_name] = {"available": False}
    
    return results

def run_basic_tests():
    """Run basic plugin and host detection tests"""
    print("=" * 50)
    print("FadedBalancer Pro - Quick Test Suite")
    print("=" * 50)
    
    # Test plugin installation
    plugin_results = check_plugin_binaries()
    
    # Test host availability  
    host_results = check_host_applications()
    
    # Generate summary
    print("\\n📊 Test Summary")
    print("-" * 40)
    
    installed_plugins = sum(1 for r in plugin_results.values() if r.get("exists", False))
    available_hosts = sum(1 for r in host_results.values() if r.get("available", False))
    
    print(f"Plugins installed: {installed_plugins}/2")
    print(f"Hosts available: {available_hosts}/{len(host_results)}")
    
    # Save results
    results_dir = Path(__file__).parent.parent / "results"
    results_dir.mkdir(exist_ok=True)
    
    timestamp = datetime.now().strftime("%Y%m%d_%H%M%S")
    results_file = results_dir / f"quick_test_{timestamp}.json"
    
    full_results = {
        "timestamp": datetime.now().isoformat(),
        "plugins": plugin_results,
        "hosts": host_results,
        "summary": {
            "plugins_installed": installed_plugins,
            "hosts_available": available_hosts
        }
    }
    
    with open(results_file, "w") as f:
        json.dump(full_results, f, indent=2)
    
    print(f"\\n📄 Results saved to: {results_file}")
    
    if installed_plugins == 2 and available_hosts > 0:
        print("\\n🎉 Ready for manual testing in host applications!")
        print("\\nNext steps:")
        for host_name, info in host_results.items():
            if info.get("available"):
                print(f"  • Launch {host_name}")
                print(f"  • Look for plugins in Effects → FabioColor")
                print(f"  • Test basic functionality")
    else:
        print("\\n⚠️  Setup issues detected - check installation")
    
    return full_results

if __name__ == "__main__":
    run_basic_tests()
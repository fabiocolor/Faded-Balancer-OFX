#!/usr/bin/env python3
"""
Binary Validation Tool for OpenFX Plugins
Validates plugin binaries for proper OFX symbols and architecture
"""

import os
import subprocess
import json
from pathlib import Path

class BinaryValidator:
    def __init__(self):
        self.required_symbols = [
            "_OfxGetNumberOfPlugins",
            "_OfxGetPlugin", 
            "_OfxSetHost"
        ]
    
    def validate_macos_binary(self, bundle_path):
        """Validate macOS OFX bundle structure and symbols"""
        results = {
            "bundle_structure": False,
            "binary_exists": False,
            "architectures": [],
            "ofx_symbols": [],
            "frameworks": [],
            "valid": False
        }
        
        bundle = Path(bundle_path)
        if not bundle.exists():
            return results
        
        # Check bundle structure
        contents_dir = bundle / "Contents"
        macos_dir = contents_dir / "MacOS"
        
        if contents_dir.exists() and macos_dir.exists():
            results["bundle_structure"] = True
        
        # Find binary file
        binary_files = list(macos_dir.glob("*.ofx")) if macos_dir.exists() else []
        if not binary_files:
            return results
        
        binary_path = binary_files[0]
        results["binary_exists"] = True
        
        try:
            # Check architectures
            arch_result = subprocess.run(
                ["file", str(binary_path)], 
                capture_output=True, text=True
            )
            
            if "universal binary" in arch_result.stdout.lower():
                results["architectures"] = ["universal", "arm64", "x86_64"]
            elif "arm64" in arch_result.stdout:
                results["architectures"] = ["arm64"]
            elif "x86_64" in arch_result.stdout:
                results["architectures"] = ["x86_64"]
            
            # Check for OFX symbols
            nm_result = subprocess.run(
                ["nm", "-D", str(binary_path)], 
                capture_output=True, text=True
            )
            
            for symbol in self.required_symbols:
                if symbol in nm_result.stdout:
                    results["ofx_symbols"].append(symbol)
            
            # Check framework dependencies
            otool_result = subprocess.run(
                ["otool", "-L", str(binary_path)], 
                capture_output=True, text=True
            )
            
            for line in otool_result.stdout.split("\\n"):
                line = line.strip()
                if ".framework" in line or ".dylib" in line:
                    results["frameworks"].append(line.split()[0])
            
            # Determine if valid
            results["valid"] = (
                results["bundle_structure"] and 
                results["binary_exists"] and
                len(results["ofx_symbols"]) >= 2 and  # At least 2 key symbols
                len(results["architectures"]) > 0
            )
            
        except subprocess.CalledProcessError as e:
            print(f"Error validating binary: {e}")
        
        return results
    
    def validate_all_plugins(self, plugins_dir):
        """Validate all OFX plugins in directory"""
        plugins_dir = Path(plugins_dir)
        results = {}
        
        for bundle in plugins_dir.glob("*.ofx.bundle"):
            plugin_name = bundle.name
            print(f"Validating {plugin_name}...")
            results[plugin_name] = self.validate_macos_binary(bundle)
        
        return results

if __name__ == "__main__":
    validator = BinaryValidator()
    
    # Test both user and system plugin directories
    test_dirs = [
        Path.home() / "Library" / "OFX" / "Plugins",
        Path("/Library/OFX/Plugins")
    ]
    
    for plugins_dir in test_dirs:
        if plugins_dir.exists():
            print(f"\\nValidating plugins in: {plugins_dir}")
            results = validator.validate_all_plugins(plugins_dir)
            
            for plugin, validation in results.items():
                status = "✓" if validation["valid"] else "✗"
                print(f"{status} {plugin}")
                if validation["architectures"]:
                    print(f"  Architectures: {', '.join(validation['architectures'])}")
                print(f"  OFX Symbols: {len(validation['ofx_symbols'])}/3")
#!/usr/bin/env python3
"""
Render Comparison Framework for FadedBalancer Pro
Compares outputs between CPU and GPU versions to detect differences
"""

import os
import sys
import json
import numpy as np
from pathlib import Path
from datetime import datetime

try:
    from PIL import Image
    PILLOW_AVAILABLE = True
except ImportError:
    PILLOW_AVAILABLE = False
    print("WARNING: Pillow not available. Image comparison will be limited.")

def load_image_data(image_path):
    """Load image data for comparison"""
    image_path = Path(image_path)
    
    if not image_path.exists():
        return None, f"File not found: {image_path}"
    
    try:
        if PILLOW_AVAILABLE:
            # Use Pillow for common formats
            with Image.open(image_path) as img:
                # Convert to RGB if necessary
                if img.mode != 'RGB':
                    img = img.convert('RGB')
                return np.array(img), None
        else:
            # Fallback: try to read as raw data
            with open(image_path, 'rb') as f:
                data = f.read()
                return len(data), None  # Return file size as basic comparison
    
    except Exception as e:
        return None, f"Failed to load image: {str(e)}"

def compare_images(image1_path, image2_path, tolerance=0.01):
    """Compare two images and return difference metrics"""
    data1, error1 = load_image_data(image1_path)
    data2, error2 = load_image_data(image2_path)
    
    if error1 or error2:
        return {
            "error": error1 or error2,
            "comparison_possible": False
        }
    
    if data1 is None or data2 is None:
        return {
            "error": "Could not load image data",
            "comparison_possible": False
        }
    
    try:
        if PILLOW_AVAILABLE and isinstance(data1, np.ndarray):
            # Full image comparison with Pillow
            if data1.shape != data2.shape:
                return {
                    "error": f"Image dimensions differ: {data1.shape} vs {data2.shape}",
                    "comparison_possible": False
                }
            
            # Calculate pixel differences
            diff = np.abs(data1.astype(float) - data2.astype(float))
            max_diff = np.max(diff)
            mean_diff = np.mean(diff)
            
            # Normalize to 0-1 range
            max_diff_normalized = max_diff / 255.0
            mean_diff_normalized = mean_diff / 255.0
            
            # Check if images are identical within tolerance
            identical = max_diff_normalized < tolerance
            
            return {
                "comparison_possible": True,
                "identical": identical,
                "max_difference": float(max_diff_normalized),
                "mean_difference": float(mean_diff_normalized),
                "tolerance": tolerance,
                "pixel_count": data1.size,
                "image_shape": data1.shape
            }
        else:
            # Basic file size comparison
            size_diff = abs(data1 - data2)
            size_ratio = min(data1, data2) / max(data1, data2) if max(data1, data2) > 0 else 0
            
            return {
                "comparison_possible": True,
                "identical": size_diff == 0,
                "size_difference": size_diff,
                "size_ratio": size_ratio,
                "file1_size": data1,
                "file2_size": data2,
                "method": "file_size_comparison"
            }
    
    except Exception as e:
        return {
            "error": f"Comparison failed: {str(e)}",
            "comparison_possible": False
        }

def find_render_files():
    """Find rendered output files from previous tests"""
    results_dir = Path(__file__).parent.parent / "results" / "renders"
    
    render_files = {
        "nuke": {
            "cpu": [],
            "gpu": []
        },
        "natron": {
            "cpu": [],
            "gpu": []
        }
    }
    
    if not results_dir.exists():
        return render_files, "No render results directory found"
    
    # Look for Nuke renders
    nuke_dir = results_dir
    for file_path in nuke_dir.glob("*.exr"):
        filename = file_path.name.lower()
        if "cpu" in filename or "pro" in filename:
            render_files["nuke"]["cpu"].append(file_path)
        elif "gpu" in filename or "metal" in filename:
            render_files["nuke"]["gpu"].append(file_path)
    
    # Look for Natron renders
    natron_dir = results_dir / "natron"
    if natron_dir.exists():
        for file_path in natron_dir.glob("*.exr"):
            filename = file_path.name.lower()
            if "cpu" in filename:
                render_files["natron"]["cpu"].append(file_path)
            elif "gpu" in filename:
                render_files["natron"]["gpu"].append(file_path)
    
    return render_files, None

def compare_cpu_vs_gpu_renders():
    """Compare CPU vs GPU render outputs"""
    print("=" * 60)
    print("FadedBalancer Pro - Render Comparison Analysis")
    print("=" * 60)
    
    # Find render files
    render_files, error = find_render_files()
    if error:
        print(f"ERROR: {error}")
        return False
    
    comparison_results = {}
    
    # Compare within each host
    for host, versions in render_files.items():
        cpu_files = versions["cpu"]
        gpu_files = versions["gpu"]
        
        if not cpu_files or not gpu_files:
            print(f"\\n{host.upper()}: Insufficient render files for comparison")
            print(f"  CPU files: {len(cpu_files)}")
            print(f"  GPU files: {len(gpu_files)}")
            continue
        
        print(f"\\n{host.upper()} Comparison:")
        print("-" * 30)
        
        host_results = []
        
        # Compare first available files from each version
        for i, (cpu_file, gpu_file) in enumerate(zip(cpu_files[:3], gpu_files[:3])):
            print(f"\\nComparing pair {i+1}:")
            print(f"  CPU: {cpu_file.name}")
            print(f"  GPU: {gpu_file.name}")
            
            comparison = compare_images(cpu_file, gpu_file)
            host_results.append({
                "cpu_file": str(cpu_file),
                "gpu_file": str(gpu_file),
                "comparison": comparison
            })
            
            if comparison.get("comparison_possible"):
                if comparison.get("identical"):
                    print("  Result: ✅ IDENTICAL")
                else:
                    if "max_difference" in comparison:
                        print(f"  Result: ⚠️  DIFFERENT (max: {comparison['max_difference']:.4f})")
                        print(f"    Mean difference: {comparison['mean_difference']:.4f}")
                    else:
                        print(f"  Result: ⚠️  DIFFERENT (size: {comparison.get('size_difference', 'unknown')})")
            else:
                print(f"  Result: ❌ COMPARISON FAILED - {comparison.get('error', 'Unknown error')}")
        
        comparison_results[host] = host_results
    
    # Cross-host comparison (if files available)
    if "nuke" in render_files and "natron" in render_files:
        print("\\nCROSS-HOST Comparison:")
        print("-" * 30)
        
        # Compare Nuke CPU vs Natron CPU
        nuke_cpu = render_files["nuke"]["cpu"]
        natron_cpu = render_files["natron"]["cpu"]
        
        if nuke_cpu and natron_cpu:
            print("\\nNuke CPU vs Natron CPU:")
            comparison = compare_images(nuke_cpu[0], natron_cpu[0])
            if comparison.get("identical"):
                print("  Result: ✅ CONSISTENT across hosts")
            else:
                print("  Result: ⚠️  DIFFERENT between hosts")
    
    # Generate summary report
    results_dir = Path(__file__).parent.parent / "results"
    timestamp = datetime.now().strftime("%Y%m%d_%H%M%S")
    report_file = results_dir / f"render_comparison_{timestamp}.json"
    
    report_data = {
        "timestamp": datetime.now().isoformat(),
        "comparison_results": comparison_results,
        "files_found": {host: {ver: len(files) for ver, files in versions.items()} 
                       for host, versions in render_files.items()},
        "pillow_available": PILLOW_AVAILABLE,
        "summary": {
            "hosts_tested": len(comparison_results),
            "total_comparisons": sum(len(results) for results in comparison_results.values())
        }
    }
    
    with open(report_file, 'w') as f:
        json.dump(report_data, f, indent=2)
    
    print(f"\\n📊 SUMMARY")
    print("-" * 20)
    print(f"Hosts tested: {len(comparison_results)}")
    print(f"Total comparisons: {sum(len(results) for results in comparison_results.values())}")
    print(f"Report saved: {report_file}")
    
    # Overall assessment
    if comparison_results:
        print("\\n🎯 RECOMMENDATIONS:")
        print("  • Run rendering tests first (nuke_headless_test.py, natron_headless_test.py)")
        print("  • Compare outputs manually if automated comparison shows differences")
        print("  • GPU version should produce very similar results to CPU version")
        return True
    else:
        print("\\n⚠️  No render files found for comparison")
        print("  • Run rendering tests first to generate comparison data")
        return False

def create_test_images():
    """Create simple test images for comparison testing"""
    if not PILLOW_AVAILABLE:
        print("Cannot create test images without Pillow")
        return
    
    test_dir = Path(__file__).parent.parent / "assets" / "test_images"
    test_dir.mkdir(parents=True, exist_ok=True)
    
    # Create a simple gradient test image
    width, height = 512, 512
    image = Image.new('RGB', (width, height))
    pixels = []
    
    for y in range(height):
        for x in range(width):
            r = int(255 * x / width)
            g = int(255 * y / height) 
            b = int(255 * (x + y) / (width + height))
            pixels.append((r, g, b))
    
    image.putdata(pixels)
    test_image_path = test_dir / "gradient_test.png"
    image.save(test_image_path)
    
    print(f"Created test image: {test_image_path}")
    return test_image_path

if __name__ == "__main__":
    success = compare_cpu_vs_gpu_renders()
    
    if not success:
        print("\\n🔧 Creating test assets...")
        if PILLOW_AVAILABLE:
            create_test_images()
    
    exit(0 if success else 1)
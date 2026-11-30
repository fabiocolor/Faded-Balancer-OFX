#!/usr/bin/env python3
"""Small deterministic checks for the v1.7 recovery contract and backend parity."""

from __future__ import annotations

import math
import statistics
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]


def reference_value(sample: tuple[float, float, float], target: int, reference: int) -> float:
    explicit = reference - 1
    if 0 <= explicit <= 2 and explicit != target:
        return sample[explicit]
    peers = [sample[index] for index in range(3) if index != target]
    return sum(peers) * 0.5


def recover(
    pixel: tuple[float, float, float],
    dark: tuple[float, float, float],
    bright: tuple[float, float, float],
    target: int,
    reference: int = 0,
    strength: float = 1.0,
    max_gain: float = 4.0,
) -> tuple[float, float, float]:
    reference_black = reference_value(dark, target, reference)
    offset = reference_black - dark[target]
    mapped = pixel[target] + offset
    if bright != (1.0, 1.0, 1.0):
        reference_white = reference_value(bright, target, reference)
        target_span = bright[target] + offset - reference_black
        reference_span = reference_white - reference_black
        if target_span <= 1e-6 or reference_span <= 1e-6:
            return pixel
        gain = min(reference_span / target_span, max(1.0, min(max_gain, 8.0)))
        mapped = reference_black + (mapped - reference_black) * gain
    result = list(pixel)
    result[target] += max(0.0, min(strength, 1.0)) * (mapped - result[target])
    return tuple(result)


def assert_close(actual: float, expected: float) -> None:
    if not math.isclose(actual, expected, rel_tol=1e-6, abs_tol=1e-6):
        raise AssertionError(f"expected {expected}, got {actual}")


def analyze_frame(pixels: list[tuple[float, float, float]]) -> tuple[int | None, float]:
    """Portable mirror of the OFX neutral-evidence channel detector."""
    candidates: list[tuple[float, int]] = []
    for target in range(3):
        peer_a = 1 if target == 0 else 0
        peer_b = 1 if target == 2 else 2
        pairs = []
        for pixel in pixels:
            reference = 0.5 * (pixel[peer_a] + pixel[peer_b])
            if abs(pixel[peer_a] - pixel[peer_b]) / max(0.05, abs(reference)) <= 0.10:
                pairs.append((pixel[target], reference))
        if len(pairs) < 256:
            continue
        pairs.sort(key=lambda pair: pair[1])

        def endpoint(lower: float, upper: float) -> tuple[float, float]:
            begin = int(lower * len(pairs))
            end = max(begin + 1, int(upper * len(pairs)))
            band = pairs[begin:end]
            return statistics.median(pair[0] for pair in band), statistics.median(
                pair[1] for pair in band
            )

        target_dark, reference_dark = endpoint(0.10, 0.30)
        target_bright, reference_bright = endpoint(0.70, 0.90)
        target_span = target_bright - target_dark
        reference_span = reference_bright - reference_dark
        if target_span <= 1e-5 or reference_span <= 1e-5:
            continue
        residual = statistics.median(abs(target_value - reference) for target_value, reference in pairs)
        residual /= max(0.05, reference_span)
        offset = abs(reference_dark - target_dark) / max(0.05, reference_span)
        gain = max(0.125, min(8.0, reference_span / target_span))
        candidates.append((offset + abs(math.log(gain)) + residual, target))

    if not candidates:
        return None, 0.0
    candidates.sort(reverse=True)
    best_score, best_channel = candidates[0]
    second_score = candidates[1][0] if len(candidates) > 1 else 0.0
    uniqueness = max(0.0, (best_score - second_score) / best_score) if best_score else 0.0
    if best_score < 0.12 or uniqueness < 0.18:
        return None, uniqueness
    return best_channel, uniqueness


def test_math() -> None:
    dark_only = recover((0.20, 0.30, 0.40), (0.10, 0.20, 0.20), (1.0, 1.0, 1.0), 0)
    assert_close(dark_only[0], 0.30)

    full = recover((0.30, 0.50, 0.50), (0.10, 0.20, 0.20), (0.60, 0.90, 0.90), 0)
    assert_close(full[0], 0.48)

    limited = recover((0.30, 0.50, 0.50), (0.10, 0.20, 0.20), (0.30, 0.90, 0.90), 0, max_gain=2.0)
    assert_close(limited[0], 0.60)

    peer_mean = recover((0.30, 0.50, 0.10), (0.10, 0.20, 0.00), (0.60, 0.90, 0.40), 0)
    green_only = recover((0.30, 0.50, 0.10), (0.10, 0.20, 0.00), (0.60, 0.90, 0.40), 0, reference=2)
    if math.isclose(peer_mean[0], green_only[0], abs_tol=1e-6):
        raise AssertionError("explicit recovery reference should alter the endpoint mapping")


def test_current_frame_analysis() -> None:
    neutral = []
    damaged_red = []
    for index in range(4096):
        reference = 0.02 + 0.96 * (index / 4095.0)
        neutral.append((reference, reference, reference))
        damaged_red.append((0.08 + 0.46 * reference, reference, reference))

    channel, _ = analyze_frame(neutral)
    if channel is not None:
        raise AssertionError("balanced neutral frame must fail closed")

    channel, uniqueness = analyze_frame(damaged_red)
    if channel != 0 or uniqueness < 0.18:
        raise AssertionError("compressed and lifted red record was not uniquely detected")


def test_backend_markers() -> None:
    paths = [
        ROOT / "src/FadedBalancerPro_Unified.cpp",
        ROOT / "src/FadedBalancerCUDA.cu",
        ROOT / "src/FadedBalancerOpenCL.cl",
        ROOT / "src/FadedBalancerMetal_Kernel.h",
    ]
    required = [
        "rangeRecoveryReference",
        "applyRangeRecovery",
        "safeSignedPow",
        "mixingTonalMask",
        "diagnosticLogPreview",
    ]
    for path in paths:
        text = path.read_text(encoding="utf-8")
        missing = [marker for marker in required if marker not in text]
        if missing:
            raise AssertionError(f"{path.name} is missing: {', '.join(missing)}")


def test_processing_contract() -> None:
    source = (ROOT / "src/FadedBalancerPro_Unified.cpp").read_text(encoding="utf-8")
    exact_labels = [
        "Recovery Target",
        "Analyze Current Frame",
        "Analysis Status",
        "Step 1 Dark Neutral",
        "Step 2 Bright Neutral",
        "Recovery Strength",
        "Recovery Max Gain",
        "Global Lift",
        "Global Gamma",
        "Global Gain",
        "Red Lift",
        "Red Gamma",
        "Red Gain",
        "Green Lift",
        "Green Gamma",
        "Green Gain",
        "Blue Lift",
        "Blue Gamma",
        "Blue Gain",
        "Preserve Luminance",
        "Red from G",
        "Red from B",
        "Green from R",
        "Green from B",
        "Blue from R",
        "Blue from G",
        "Mixing Shadows",
        "Mixing Highlights",
        "Donor Luminance",
        "Red Darken",
        "Red Lighten",
        "Green Darken",
        "Green Lighten",
        "Blue Darken",
        "Blue Lighten",
        "Replace Red",
        "Replace Green",
        "Replace Blue",
        "Channel Removal",
        "Channel Preview",
        "Diagnostic Log Preview",
        "Preset Tonal Only",
        "Preset",
    ]
    missing = [label for label in exact_labels if f'"{label}"' not in source]
    if missing:
        raise AssertionError(f"DCTL-aligned UI labels missing: {', '.join(missing)}")

    forbidden = ["detectBestBackend", "class OpenCLContext", "processWithOpenCL"]
    present = [marker for marker in forbidden if marker in source]
    if present:
        raise AssertionError(f"inactive backend paths remain: {', '.join(present)}")

    for bit_depth in ["eBitDepthUByte", "eBitDepthUShort", "eBitDepthFloat"]:
        if f"addSupportedBitDepth({bit_depth})" not in source:
            raise AssertionError(f"host-memory GPU bridge must advertise {bit_depth}")
    if "#define kSupportsMultipleClipDepths false" not in source:
        raise AssertionError("matching source/output depths must remain the host contract")
    if source.count("addSupportedComponent(ePixelComponentRGB)") < 2:
        raise AssertionError("source and output clips must accept three-component RGB buffers")
    if source.count("addSupportedComponent(ePixelComponentRGBA)") < 2:
        raise AssertionError("source and output clips must accept four-component RGBA buffers")
    if "s_OpenCLKernelCache[key] = {program, kernel" in source:
        raise AssertionError("mutable OpenCL kernels must not be shared across concurrent renders")
    if source.count("purgeOpenCLProgramCache();") < 2:
        raise AssertionError("OpenCL program cache must be released on OFX purge and unload")
    bridge_markers = [
        "FADED_BALANCER_GPU_BRIDGE",
        "processHostMemoryCUDA",
        "processHostMemoryOpenCL",
        "[GPUBridge][CUDA] COMPLETED",
        "[GPUBridge][OpenCL] COMPLETED",
        "packHostImageWindow",
        "unpackHostImageWindow",
        "readHostPixelAsFloat",
        "writeHostPixelFromFloat",
        "PluginMutex",
        "InitializeSRWLock",
    ]
    missing_bridge = [marker for marker in bridge_markers if marker not in source]
    if missing_bridge:
        raise AssertionError(
            f"host-memory GPU bridge markers missing: {', '.join(missing_bridge)}"
        )
    if source.count("clReleaseKernel(kernel)") < 5:
        raise AssertionError("per-render OpenCL kernels are not released on every render exit")
    if "const bool completed = RunMetalKernel" not in source or "MTLCommandBufferStatusError" not in source:
        raise AssertionError("Metal failures are not propagated to the OFX render")
    analyzer_start = source.find("FadedBalancerUnified::analyzeCurrentFrame")
    analyzer_end = source.find("void FadedBalancerUnified::applyCurrentFrameAnalysis")
    analyzer_source = source[analyzer_start:analyzer_end]
    for marker in [
        "eBitDepthUByte",
        "eBitDepthUShort",
        "eBitDepthFloat",
        "readHostPixelAsFloat",
    ]:
        if marker not in analyzer_source:
            raise AssertionError(
                f"current-frame analyzer lacks host-format support marker: {marker}"
            )
    analysis_markers = [
        "analyzeCurrentFrame",
        "No clear single-channel imbalance detected",
        "Peer agreement identifies pixels",
        "analysis.targetChannel + 2",
    ]
    missing_analysis = [marker for marker in analysis_markers if marker not in source]
    if missing_analysis:
        raise AssertionError(f"current-frame analyzer markers missing: {', '.join(missing_analysis)}")
    # Pro is the automatic edition: manual DCTL-edition controls are hidden
    # (secret) but stay defined with their IDs so older projects still load.
    if "param->setIsSecret(true);" not in source or "beginHidden();" not in source:
        raise AssertionError("Pro must hide the manual DCTL-edition controls, not delete them")
    if "usesTabbedPages" in source or 'definePageParam("Expert")' in source:
        raise AssertionError("Pro uses one page in every host; no Expert tab")
    if "doubleParam->setDigits(3);" not in source:
        raise AssertionError(
            "OFX double parameters must request three-decimal display precision"
        )
    if "Normalized DIAMANT inclusive render window" not in source:
        raise AssertionError("DIAMANT full-frame renders must include the last row and column")
    for host in ["Nuke", "Phoenix", "DIAMANT", "Dustbuster"]:
        if f'.find("{host}")' not in source:
            raise AssertionError(f"plain-label compatibility handling missing for {host}")


def test_release_contract() -> None:
    cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
    if 'CMAKE_OSX_ARCHITECTURES "arm64;x86_64"' not in cmake:
        raise AssertionError("macOS production bundle must cover native Apple Silicon and Intel hosts")
    if 'set(CMAKE_CUDA_ARCHITECTURES "all-major"' not in cmake:
        raise AssertionError("fresh CUDA release builds must target all supported major architectures")
    if "option(BUILD_GPU_TESTS" not in cmake or "test_gpu_backends" not in cmake:
        raise AssertionError("native CUDA/OpenCL production-kernel validation target is missing")
    release_files = [
        ROOT / "packaging/windows/FadedBalancerPro.iss",
        ROOT / "packaging/macos/create_combined_pkg.sh",
        ROOT / "packaging/README.md",
        ROOT / ".github/workflows/release-macos.yml",
    ]
    stale = [path.name for path in release_files if "1.6.0" in path.read_text(encoding="utf-8")]
    if stale:
        raise AssertionError(f"stale release version remains in: {', '.join(stale)}")
    image_support = (ROOT / "lib/ofxsImageEffect.cpp").read_text(encoding="utf-8")
    if "static_cast<ptrdiff_t>(y - _bounds.y1) * _rowBytes" not in image_support:
        raise AssertionError("negative OFX row strides are not handled safely")


def test_active_source_layout() -> None:
    retired = [
        "FadedBalancerParams.h",
        "FadedBalancerPro_CPU.cpp",
        "FadedBalancerPro_CUDA.cpp",
        "FadedBalancerPro_OpenCL.cpp",
        "FadedBalancerPro_Metal.cpp",
        "FadedBalancerMetal.metal",
    ]
    still_present = [name for name in retired if (ROOT / "src" / name).exists()]
    if still_present:
        raise AssertionError(f"retired duplicate sources remain: {', '.join(still_present)}")
    cuda_header = ROOT / "src/FadedBalancerCUDA.h"
    if not cuda_header.exists() or "RunCUDAKernel" not in cuda_header.read_text(encoding="utf-8"):
        raise AssertionError("shared CUDA host/kernel ABI declaration is missing")


def test_stage_order() -> None:
    backends = {
        "CUDA": (
            ROOT / "src/FadedBalancerCUDA.cu",
            "__global__ void FadedBalancerKernel",
            ["applyRangeRecovery", "applyLGGO", "applyFadeCorrection", "applyChannelMixer", "applyEnhancedMixing", "applyChannelReplacement", "applyChannelRemoval", "applyChannelIsolation", "diagnosticLogPreviewRGB"],
        ),
        "OpenCL": (
            ROOT / "src/FadedBalancerOpenCL.cl",
            "__kernel void FadedBalancerKernel",
            ["applyRangeRecovery", "applyLGGO", "applyFadeCorrection", "applyChannelMixer", "applyEnhancedMixing", "applyChannelReplacement", "applyChannelRemoval", "applyChannelIsolation", "diagnosticLogPreviewRGB"],
        ),
        "Metal": (
            ROOT / "src/FadedBalancerMetal_Kernel.h",
            "kernel void FadedBalancerKernel",
            ["applyRangeRecovery", "applyLGGO", "applyFadeCorrection", "applyChannelMixer", "applyEnhancedMixing", "applyReplacement", "channelRemovalMode", "channelIsolation", "diagnosticLogPreview"],
        ),
    }
    for name, (path, entry, stages) in backends.items():
        text = path.read_text(encoding="utf-8")
        body = text[text.index(entry) :]
        positions = [body.index(stage) for stage in stages]
        if positions != sorted(positions):
            raise AssertionError(f"{name} processing stages are out of order")


def main() -> None:
    test_math()
    test_current_frame_analysis()
    test_backend_markers()
    test_processing_contract()
    test_release_contract()
    test_active_source_layout()
    test_stage_order()
    print("v1.7 recovery, frame analysis, naming, source layout, failure handling, and backend stage order: OK")


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""Deterministic checks for v1.8 optical-density unfading, guardrails, diagnostics, and backend parity."""

from __future__ import annotations

import math
import shutil
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def intensity_to_density(v: float) -> float:
    eps = 1e-4
    inv_ln10 = 0.4342944819
    if v > eps:
        return -math.log10(v)
    return 4.0 - (v - eps) * (inv_ln10 / eps)


def density_to_intensity(d: float) -> float:
    eps = 1e-4
    ln10 = 2.302585093
    if d < 4.0:
        return 10.0 ** (-d)
    return eps - (d - 4.0) * (eps * ln10)


def smoothstep01(e0: float, e1: float, x: float) -> float:
    span = e1 - e0
    if span <= 1e-7:
        return 1.0 if x >= e1 else 0.0
    t = max(0.0, min((x - e0) / span, 1.0))
    return t * t * (3.0 - 2.0 * t)


def apply_crosstalk(d1: tuple[float, float, float], k: float) -> tuple[float, float, float]:
    if k <= 1e-6:
        return d1
    r = (d1[0] - k * (0.30 * d1[1] + 0.05 * d1[2])) / (1.0 - k * 0.35)
    g = (d1[1] - k * (0.45 * d1[0] + 0.25 * d1[2])) / (1.0 - k * 0.70)
    b = (d1[2] - k * (0.10 * d1[0] + 0.65 * d1[1])) / (1.0 - k * 0.75)
    return (r, g, b)


def test_density_roundtrip_full_float() -> None:
    """Optical density conversion must be C1 continuous and lossless across negative, SDR, and HDR float."""
    for v in [-1.5, -0.05, 0.0, 1e-4, 0.01, 0.18, 0.5, 1.0, 2.5, 12.0]:
        d = intensity_to_density(v)
        back = density_to_intensity(d)
        if not math.isclose(back, v, rel_tol=1e-5, abs_tol=1e-5):
            raise AssertionError(f"density roundtrip failed for {v}: d={d}, back={back}")


def test_crosstalk_neutral_invariance() -> None:
    """Neutral greys must remain strictly achromatic under dye crosstalk unmixing."""
    for d in [0.05, 0.3, 0.8, 1.5, 2.4]:
        for k in [0.02, 0.08, 0.15]:
            out = apply_crosstalk((d, d, d), k)
            for c in out:
                if not math.isclose(c, d, rel_tol=1e-6, abs_tol=1e-6):
                    raise AssertionError(f"crosstalk broke neutral invariance: {out} vs {d}")


def test_cast_invariant_neutral_spine_two_channel_fade() -> None:
    """Standardized density z-scores must recover neutral spine even under simultaneous 2-channel fade."""
    # Simulate Eastman pink fade: Cyan(R) 40% surviving + base shift, Yellow(B) 65% surviving + stain
    neutral_d = [0.15 + 1.45 * (i / 199.0) for i in range(200)]
    pixels_d = []
    for d in neutral_d:
        pixels_d.append((0.12 + 0.40 * d, d, 0.22 + 0.65 * d))

    # Standardize per channel
    meds = []
    iqrs = []
    for c in range(3):
        vals = sorted(p[c] for p in pixels_d)
        meds.append(vals[len(vals) // 2])
        iqrs.append(max(0.06, vals[(3 * len(vals)) // 4] - vals[len(vals) // 4]))

    max_spread = 0.0
    for p in pixels_d:
        zs = [(p[c] - meds[c]) / iqrs[c] for c in range(3)]
        max_spread = max(max_spread, max(zs) - min(zs))
    if max_spread > 1e-4:
        raise AssertionError(f"neutral spine did not cancel 2-channel linear fade: max_spread={max_spread}")


def test_exact_source_luma_contract() -> None:
    """Additive Rec.709 Y re-anchoring must preserve source luma exactly without shadow blowup."""
    weights = (0.2126, 0.7152, 0.0722)
    cases = [
        ((0.002, 0.001, 0.003), (0.010, 0.020, 0.015)),
        ((0.45, 0.22, 0.30), (0.35, 0.34, 0.33)),
        ((-0.05, 0.10, 1.80), (0.20, 0.25, 1.50)),
    ]
    for orig, proc in cases:
        orig_y = sum(a * b for a, b in zip(orig, weights))
        cur_y = sum(a * b for a, b in zip(proc, weights))
        delta = orig_y - cur_y
        locked = tuple(c + delta for c in proc)
        out_y = sum(a * b for a, b in zip(locked, weights))
        if not math.isclose(out_y, orig_y, rel_tol=1e-6, abs_tol=1e-6):
            raise AssertionError(f"exact source luma failed: {out_y} vs {orig_y}")


def test_shadow_floor_cleanup() -> None:
    """Shadow & Noise Guard neutralizes the deepest shadows instead of restoring the stained source."""
    guard = 0.5
    floor_thresh = 0.015 + 0.105 * guard
    desat_black = min(1.0, 2.0 * guard) * (1.0 - smoothstep01(0.0, floor_thresh, 0.0))
    desat_mid = min(1.0, 2.0 * guard) * (1.0 - smoothstep01(0.0, floor_thresh, 0.35))
    if desat_black != 1.0 or desat_mid != 0.0:
        raise AssertionError(f"shadow cleanup weights wrong: black={desat_black}, mid={desat_mid}")
    backends = [
        ROOT / "src/FadedBalancerDensitySolver.h",
        ROOT / "src/FadedBalancerCUDA.cu",
        ROOT / "src/FadedBalancerOpenCL.cl",
        ROOT / "src/FadedBalancerMetal_Kernel.h",
    ]
    for path in backends:
        text = path.read_text(encoding="utf-8")
        for marker in ("densityCurve(", "2.0f * guard", "(1.0f - shadowWeight)", "effectiveBlend"):
            present = marker in text
            if (marker == "effectiveBlend") == present:
                raise AssertionError(f"{path.name}: density stage out of sync ({marker})")


def test_compiled_density_solver() -> None:
    """Compile the shared solver test: faded greys must come back neutral at white, mid and black."""
    compiler = shutil.which("clang++") or shutil.which("g++")
    if not compiler:
        print("density solver compile test skipped: no C++ compiler")
        return
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "test_density_solver"
        subprocess.run([compiler, "-std=c++17", "-O2", "-I", str(ROOT / "src"),
                        str(ROOT / "tests/test_density_solver.cpp"), "-o", str(exe)],
                       check=True)
        subprocess.run([str(exe)], check=True)


def test_one_click_defaults_apply_full_solution() -> None:
    text = (ROOT / "src/FadedBalancerPro_Unified.cpp").read_text(encoding="utf-8")
    for pid in ("castNeutrality", "dyeRecoveryAmount"):
        block = text[text.index(f'defineDoubleParam("{pid}")'):][:600]
        if "setDefault(1.0)" not in block:
            raise AssertionError(f"{pid} must default to 1.0 so Analyze applies the full solve")


def test_v180_backend_parity_and_version_alignment() -> None:
    backends = [
        ROOT / "src/FadedBalancerPro_Unified.cpp",
        ROOT / "src/FadedBalancerCUDA.cu",
        ROOT / "src/FadedBalancerOpenCL.cl",
        ROOT / "src/FadedBalancerMetal_Kernel.h",
    ]
    required = [
        "intensityToDensity",
        "densityToIntensity",
        "effectiveDensityGain",
        "applyDensityUnfade",
        "applyExactSourceLuma",
        "workflowMode",
        "exactSourceLuma",
        "shadowNoiseGuard",
        "densityCrosstalk",
        "dyeHealthR",
        "splitWipePos",
        "applyNeutralEndpoints",
    ]
    for path in backends:
        text = path.read_text(encoding="utf-8")
        missing = [m for m in required if m not in text]
        if missing:
            raise AssertionError(f"{path.name} missing v1.8 markers: {', '.join(missing)}")

    # Stage order in GPU kernels: applyDensityUnfade before applyRangeRecovery,
    # applyExactSourceLuma after removal and before isolation/diagnosticLogPreview
    kernel_checks = {
        "CUDA": (
            ROOT / "src/FadedBalancerCUDA.cu",
            "__global__ void FadedBalancerKernel",
            ["applyDensityUnfade", "applyNeutralEndpoints", "matchKey = rgb", "applyRangeRecovery", "applyChannelRemoval", "applyExactSourceLuma", "applyChannelIsolation", "diagnosticLogPreviewRGB"],
        ),
        "OpenCL": (
            ROOT / "src/FadedBalancerOpenCL.cl",
            "__kernel void FadedBalancerKernel",
            ["applyDensityUnfade", "applyNeutralEndpoints", "matchKey = rgb", "applyRangeRecovery", "applyChannelRemoval", "applyExactSourceLuma", "applyChannelIsolation", "diagnosticLogPreviewRGB"],
        ),
        "Metal": (
            ROOT / "src/FadedBalancerMetal_Kernel.h",
            "kernel void FadedBalancerKernel",
            ["applyDensityUnfade", "applyNeutralEndpoints", "matchKey = rgb", "applyRangeRecovery", "channelRemovalMode", "applyExactSourceLuma", "channelIsolation", "diagnosticLogPreview"],
        ),
    }
    for name, (path, entry, stages) in kernel_checks.items():
        text = path.read_text(encoding="utf-8")
        body = text[text.index(entry):]
        positions = [body.index(s) for s in stages]
        if positions != sorted(positions):
            raise AssertionError(f"{name} v1.8 stage order invalid")

    # Version alignment across plugin, About, CMake, packaging, and workflow
    version_checks = [
        (ROOT / "src/FadedBalancerPro_Unified.cpp", "#define kPluginVersionMinor 9"),
        (ROOT / "src/FadedBalancerPro_Unified.cpp", 'v->setDefault("v1.9.0")'),
        (ROOT / "CMakeLists.txt", 'set(PLUGIN_VERSION "1.9.0")'),
        (ROOT / "packaging/windows/FadedBalancerPro.iss", '#define MyAppVersion "1.9.0"'),
        (ROOT / "packaging/macos/create_combined_pkg.sh", 'VERSION="${1:-1.9.0}"'),
        (ROOT / ".github/workflows/release-macos.yml", 'echo "value=1.9.0"'),
    ]
    for path, needle in version_checks:
        if needle not in path.read_text(encoding="utf-8"):
            raise AssertionError(f"version alignment missing '{needle}' in {path}")


def test_tone_balance_contract() -> None:
    """1.9 tone balance: one shared curve, carried by every backend struct
    right after the Neutral Black & White block, applied inside the density
    stage, and every value Auto Balance writes exposed on the Balance page."""
    import re
    structs = [
        ROOT / "src/FadedBalancerCUDA.h",
        ROOT / "src/FadedBalancerOpenCL.cl",
        ROOT / "src/FadedBalancerMetal_Kernel.h",
        ROOT / "tests/test_gpu_backends.cu",
        ROOT / "src/FadedBalancerPro_Unified.cpp",
    ]
    for path in structs:
        text = path.read_text(encoding="utf-8")
        if not re.search(r"NeutralEndpoints balance;\s*\n\s*ToneBalance tone;\s*\n\s*ReferenceMatch reference;", text):
            raise AssertionError(f"{path.name}: ToneBalance must follow NeutralEndpoints in the param struct")
    for path in [ROOT / "src/FadedBalancerCUDA.cu", ROOT / "src/FadedBalancerOpenCL.cl",
                 ROOT / "src/FadedBalancerMetal_Kernel.h", ROOT / "src/FadedBalancerDensitySolver.h"]:
        text = path.read_text(encoding="utf-8")
        body = text[text.index("applyDensityUnfade("):]
        if "applyToneBalance(" not in body[:6000]:
            raise AssertionError(f"{path.name}: density stage must call the shared applyToneBalance")
    inc = (ROOT / "src/FadedBalancerMatch.inc").read_text(encoding="utf-8")
    if "FB_INLINE MatchPixel applyToneBalance(" not in inc:
        raise AssertionError("applyToneBalance must live in the shared FadedBalancerMatch.inc")
    cpp = (ROOT / "src/FadedBalancerPro_Unified.cpp").read_text(encoding="utf-8")
    layout = cpp[cpp.index("========== AUTO BALANCE =========="):]
    sections = ["quickRestoreGroup", "targetMatchGroup", "referenceStillGroup",
                "reelSettingsGroup", "exportGroup"]
    bounds = [layout.index(f'beginGroup("{name}"') for name in sections]
    # DustBuster hides reel-wide analysis. The shared manual section starts after export.
    bounds.append(layout.index("beginHidden();", bounds[-1]))
    assert bounds == sorted(bounds)
    expected = [
        ["autoBalanceFrame", "analysisStatus", "autoUnfadeStrength", "compareBalance",
         "neutralPosition", "sampleNeutralPosition", "resetAutoUnfade"],
        ["matchPatch1TargetPreset", "autoDetectMatchPatch", "matchPatch1Mode",
         "matchPatch1Strength", "matchCoverage"],
        ["referenceFile", "chooseReferenceStill", "referenceEncoding", "captureFrameMatch", "frameMatchEnabled",
         "frameMatchStrength", "referenceStatus"],
        ["analysisScope", "reelName", "clearReelMemory"],
        ["referenceCubePath", "chooseCubePath", "exportMatchCube"],
    ]
    for start, end, ids in zip(bounds, bounds[1:], expected):
        section = layout[start:end]
        positions = [section.index(f'"{pid}"') for pid in ids]
        assert positions == sorted(positions), ids
    hidden = layout[bounds[-1]:layout.index("endHidden();", bounds[-1])]
    for pid in ["toneWhite", "toneHighlights", "toneMids", "toneShadows", "toneBlack",
                "toneChromaLimit", "neutralPick2", "channelIsolation", "clearManualSettings"]:
        assert f'"{pid}"' in hidden
    # Manual DCTL-edition and expert controls: still defined (old projects),
    # never shown.
    for pid in ["toneEndpoints", "workflowMode", "fadeArchetype", "castNeutrality",
                "neutralEndpoints", "outputToCineon", "referenceMix", "matchKeepOthers", "rangeRecoveryMode",
                "analyzeFrame", "fadeCorrection", "globalOffset", "redShadows",
                "redOutGreenIn", "redDarkenWith", "copyRedSource", "channelRemovalMode",
                "presetMode", "saveTemplate", "densityDyeGain"]:
        if f'"{pid}"' not in hidden:
            raise AssertionError(f"{pid} must stay defined but hidden in Pro")
    if '"aboutVersion"' not in layout[layout.index("endHidden();"):]:
        raise AssertionError("About must stay visible after the hidden controls")
    if "_neutralEndpoints->setValue(e.endpoints.on" in cpp:
        raise AssertionError("Balance must not switch Neutral black & white on")
    reel = (ROOT / "src/FadedBalancerReelMemory.h").read_text(encoding="utf-8")
    for needle in ["kMinPeers = 3", "kSamplesPerShot = 4000", "kMaxShotsPerReel = 400",
                   "std::max(15.0f, 3.0f * pc.typical)", "detail::renameFile(tmp, file)"]:
        if needle not in reel:
            raise AssertionError(f"reel memory contract missing: {needle}")
    for src_file in (ROOT / "src").iterdir():
        if src_file.suffix in {".h", ".cpp", ".mm"} and "#include <filesystem>" in src_file.read_text(encoding="utf-8"):
            raise AssertionError(f"{src_file.name} must not include <filesystem> (Linux Resolve libProResRAW ABI collision)")
    if "fbreel::checkAgainstReel(" not in cpp or "store.add(reel" not in cpp:
        raise AssertionError("Auto must save the shot and check it against the reel")
    # Whole-reel hosts (Natron, Nuke): the shot is blended with the whole clip
    # at equal weight before the reel route; whole-clip analysis reads 96 frames;
    # shot membership uses the density-profile test.
    for needle in ["Clip + shot balance", "if (!hostClipIsShot() && clipCheck(false, std::string()))",
                   "const int kReelSamples = 96;", "kShotProfileLimit = 0.06"]:
        if needle not in cpp:
            raise AssertionError(f"shot/clip analysis contract missing: {needle}")
    cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
    if "NAME reel_memory" not in cmake or "PLUGIN_BUNDLE_NAME_OVERRIDE" not in cmake:
        raise AssertionError("CMake must build the reel memory test and offer a test bundle name")


def main() -> None:
    test_density_roundtrip_full_float()
    test_crosstalk_neutral_invariance()
    test_cast_invariant_neutral_spine_two_channel_fade()
    test_exact_source_luma_contract()
    test_shadow_floor_cleanup()
    test_compiled_density_solver()
    test_one_click_defaults_apply_full_solution()
    test_v180_backend_parity_and_version_alignment()
    test_tone_balance_contract()
    print("v1.8 optical-density unfading, guardrails, diagnostics, backend parity, version alignment, 1.9 tone balance and reel memory contract: OK")


if __name__ == "__main__":
    main()

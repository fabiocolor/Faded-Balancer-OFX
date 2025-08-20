# MAINTAINER ONLY: This document contains DCTL helper snippets that serve as a reference for the C++ OFX plugin implementation.

**Note:** The DCTL code in this file is for reference only and is not directly used in the C++ OFX plugin. It provides a clear implementation of the image processing algorithms that are being ported to C++.
# MAINTAINER ONLY: This document contains maintainer-facing helper snippets and
implementation notes. Public-facing docs must not link to this file. For
user-facing guidance, please use `README.md` and `docs/*` or contact
info@fabiocolor.com.

Private collection of small, safe DCTL helper snippets and usage notes for
maintainers. This file is intentionally private and should remain inside
`internal/` (see `.gitignore`). Keep examples minimal and vendor-safe.

## Goals
- Provide copy-paste-ready, vendor-safe snippets for common operations used in
  `FadedBalancerOFX.dctl`.
- Emphasize domain guards, float `f` suffix, and use only vendor intrinsics.

## safe_pow (domain-guarded power)
Use this whenever you call `_powf` on potentially small or zero bases.

```c
// safe_pow: clamp base to a small positive epsilon to avoid NaNs on GPU
__DEVICE__ float safe_pow(float base, float exp) {
    return _powf(_fmaxf(base, 1e-9f), exp);
}

// Vector variant
__DEVICE__ float3 safe_pow3(float3 base, float3 exp) {
    return (float3)(safe_pow(base.x, exp.x), safe_pow(base.y, exp.y), safe_pow(base.z, exp.z));
}
```

Notes:
- Always pass `f` suffixed literals, e.g. `1e-9f`, `0.001f`.

## applyLGGH (Offset  Shadows  Midtones  Highlights)
Encapsulates the common LGGH pattern. Keep behavior deterministic and side-effect free.

```c
// applyLGGH: applies a four-stage per-channel adjustment to a single channel
// Accepts: value in linear [unclamped], offset, shadows, midtones(gamma), highlights
__DEVICE__ float applyLGGH(float v, float offset, float shadows, float midtones, float highlights) {
    // Offset (additive)
    float out = v + offset;

    // Shadows: gentle lift implemented as a small soft knee blend
    // Keep it simple and cheap: use a scalable lerp-like shape with _clampf
    float shadowFactor = _clampf(shadows + 0.5f, 0.0f, 1.0f); // example mapping
    out = out + (shadowFactor - 0.5f) * 0.1f; // small influence, domain-specific

    // Midtones as gamma: use safe_pow with exponent 1.0f / midtones
    float midExp = 1.0f / midtones;
    out = safe_pow(out, midExp);

    // Highlights: small contrast/gain for highlights; mapped similarly to shadows
    float highlightFactor = _clampf(highlights, 0.1f, 3.0f);
    out = out * highlightFactor;

    return out;
}

// Apply per-channel using float3 inputs
__DEVICE__ float3 applyLGGH3(float3 c, float3 offset, float3 shadows, float3 midtones, float3 highlights) {
    return (float3)(applyLGGH(c.x, offset.x, shadows.x, midtones.x, highlights.x),
                    applyLGGH(c.y, offset.y, shadows.y, midtones.y, highlights.y),
                    applyLGGH(c.z, offset.z, shadows.z, midtones.z, highlights.z));
}
```

Notes:
- This snippet is intentionally conservative. When porting into `FadedBalancerOFX.dctl`, match the existing `applyLGGO` behavior exactly.

## linearToCineon (per-channel inspection mapping)
Simple, non-destructive mapping to a Cineon-like log for inspection scopes. This should
only be used for the `outputToCineon` inspection mode and not as a final clamp.

```c
// linearToCineon: tiny, monotonic encode. Clamp negatives to 0.0f before log.
__DEVICE__ float linearToCineon(float x) {
    float v = _fmaxf(x, 0.0f);
    // A simple log-like mapping; keep constants conservative and documented
    // Cineon-like: y = a * log10(b * v + 1)  (example form)
    const float a = 1.0f;
    const float b = 10.0f;
    return a * _log10f(b * v + 1.0f);
}

__DEVICE__ float3 linearToCineon3(float3 c) {
    return (float3)(linearToCineon(c.x), linearToCineon(c.y), linearToCineon(c.z));
}
```

Notes:
- This is an inspection mapping only. Do not use as a final clamp. Implementation in `FadedBalancerOFX.dctl` should mirror the vendor-approved encoding when present.

## Safe min/max mixing helpers
Use vendor intrinsics for deterministic Darken/Lighten (min/max) operations.

```c
__DEVICE__ float3 darkenWith(float3 a, float3 b) { return (float3)(_fminf(a.x, b.x), _fminf(a.y, b.y), _fminf(a.z, b.z)); }
__DEVICE__ float3 lightenWith(float3 a, float3 b) { return (float3)(_fmaxf(a.x, b.x), _fmaxf(a.y, b.y), _fmaxf(a.z, b.z)); }
```

## Quick usage & tests (manual in Resolve)
- Copy these helpers into `FadedBalancerOFX.dctl` inside a helper section above `transform()`.
- Verify identity: include helpers but keep default UI values; output must ≈ input.
- Verify safe_pow: pass small positives (1e-6f) and ensure no NaNs on GPU backends.

## Notes & constraints
- Use only vendor intrinsics (`_powf`, `_fminf`, `_fmaxf`, `_clampf`, `_log10f`, etc.).
- Always suffix float literals with `f`.
- Keep helpers pure and side-effect free (no textures, no global state).
- When migrating snippets into the main DCTL, match existing naming and semantics (especially the `applyLGGO` helper used by the current DCTL).

End of helpers.

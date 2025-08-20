MAINTAINER ONLY: This document is an archive of the original DCTL development guidelines and is intended for maintainers only. Public-facing documentation must not link to files under `internal/`.

**Note:** The information in this file is obsolete and does not apply to the current C++ OFX plugin development. It is kept for historical reference only. For current guidelines, see the main `SPECIFICATION.md` and C++ coding best practices.

# Internal archive: DCTL Developer docs (consolidated)

This file consolidates the developer-facing documentation that was previously
published under `docs/`. These notes are intended for maintainers and
contributors and are intentionally kept private. The public repository now
exposes only the minimal docs required for users: `README.md`, `docs/API.md`,
and `docs/SPECIFICATION.md`. Keep this file inside `internal/` and do not
publish it.

---

## Coding Guide (extracted)

Concise coding rules and safe examples for editing `FadedBalancerOFX.dctl`.

Core rules
- Keep the transform pure and per-pixel: no global state or cross-pixel communication.
- Use only supported intrinsics: `_powf`, `_fminf`, `_fmaxf`, `_clampf`, `_mix`, `_log10f`, etc.
- Avoid loops with variable bounds; prefer branching and vector math.
- Float literals must use the `f` suffix (e.g., `0.5f`).
- Do not change the pipeline order without owner approval — see `docs/SPECIFICATION.md#authoritative-pipeline`.

Entry function (vendor requirement)
- A DCTL must implement one of the exact `transform()` signatures supported by Resolve (float3/float4 and texture variants). Use the exact parameter names/types.

Helpers & patterns
- `safe_pow`: clamp small bases and call `_powf`.
- `applyLGGO`: pattern for Offset -> Shadows -> Midtones -> Highlights.
- Mixing: use `_fminf` / `_fmaxf` for darken/lighten composites.
- Preserve Luminance: compute Rec.709 Y before per-channel edits and rescale after when enabled.

Pre-review checklist
- `DEFINE_UI_PARAMS` names used in `transform()`.
- Pipeline order preserved.
- Float literals use `f` suffix.
- Mix uses `_fminf`/`_fmaxf` and no final global clamp.

---

## Edge Cases & Rules (extracted)

- Pipeline is canonical; see `docs/SPECIFICATION.md#authoritative-pipeline`.
- Preserve Luminance only applies after per-channel adjustments.
- Midtones must be constrained to a safe range (~0.1f..3.0f).
- No final global clamp: outputs may lie outside [0.0f, 1.0f] by design.
- If both Copy (Replace) and Remove are active for the same channel, Removal takes precedence.
- Replace should be implemented with a fixed order to avoid recursive sourcing.
- Mixing uses pure `_fminf` / `_fmaxf` operations; no blending weights.

---

## Tests & Acceptance (extracted)

Quick verify (30s)
1. Install the DCTL and restart Resolve.
2. Identity check: default UI on neutral patch → output ≈ input.
3. Simple correction: nudge `blueHighlights` +0.10 on a faded image → RGB parade moves toward neutral.

Key tests
- Identity (smoke)
- Preserve Luminance behavior
- Darken/Lighten composites numeric checks
- Replace then Removal ordering
- Cineon output mapping

Notes: Tests are manual using Resolve scopes. Automated tests require external harnesses.

---

## PR/Review checklist (extracted)

- Title follow conventional commit styles.
- Summary describes behavior changes and acceptance tests performed.
- Attach before/after images and scope screenshots when applicable.
- DCTL checks: pipeline order, `DEFINE_UI_PARAMS` names, `f` suffix usage, supported intrinsics only, midtones as gamma, mix operations as min/max, Preserve Luminance verification, no final global clamp.

---

## PRD & Roadmap (short)

Keep PRD succinct in public; longer roadmap items and experimental features are in `internal/ROADMAP_PRIVATE.md`. Background on film fading is available in the public companion doc `docs/BACKGROUND_FILM_FADING.md`.

---

End of internal archive.

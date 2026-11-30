# Repository Guidelines

## Project Structure
- `FadedBalancerOFX.dctl`, `FadedBalancerOFX_Experimental.dctl`: main DCTLs.
- `previous_versions/`: archive prior `.dctl` before major edits.
- `docs/`: public docs (background, presets, FAQ). Do not link `internal/` here.
- `tools/`: Python helpers (`verify_vendor_readme.py`, `validate_presets.py`).
- `.github/`: agent docs. `.githooks/`: optional local hooks.

## Build, Run, Validate
- No build: `.dctl` is the deliverable (used directly in Resolve).
- Vendor check: `python3 tools/verify_vendor_readme.py` (run locally).
- Preset validation (if present): `python3 tools/validate_presets.py presets/presets_auto.json` (or a local JSON).
- Optional hook: `git config core.hooksPath .githooks` to run vendor check on commit.

## Installation (Resolve)
- Copy `FadedBalancerOFX.dctl` (or the experimental file) to your LUT folder:
  - macOS: `/Library/Application Support/Blackmagic Design/DaVinci Resolve/LUT/`
  - Windows: `C:\\ProgramData\\Blackmagic Design\\DaVinci Resolve\\Support\\LUT\\`
- Restart DaVinci Resolve → Color page → add “DCTL” effect → select `FadedBalancerOFX`.

## Coding Conventions (DCTL)
- Floats: always `f` suffixed (e.g., `1.0f`). Use only intrinsics: `_powf`, `_fminf`, `_fmaxf`, `_clampf`, `_mix`, `_log10f`.
- Helpers: pure, above `transform()` (e.g., `safe_pow`, `applyFadeCorrection`, `linearToCineon`).
- UI params: group in `DEFINE_UI_PARAMS`; append without reordering. Combo enums: value and label counts must match.
- Presets: non‑destructive; modify only local `p_` variables.
- Pipeline (do not reorder): presets → global → fadeCorrection → per‑channel (+ optional luminance preserve) → mixer → mixing (min/max) → replace → removal → optional Cineon output. New logic belongs in the correct stage, not between preset and global.
- Luminance: preserve step rescales only after per‑channel stage; keep pre/post capture pattern intact. Float step granularity: `0.001f`.

## Testing & Safety
- Identity: defaults with preset=None yield output ≈ input.
- Presets: selecting a preset then toggling back to None restores baseline.
- NaN prevention: clamp inputs in pow/log with `safe_pow` (epsilon `1e-9f`).
- If a change modifies `internal/docs/vendor/bmd-dctl/README.md`, say so in the PR and use the `vendor-docs-update` label. Do not add a GitHub Action to enforce this.
- PR body should note vendor status: `Vendor check: OK` (or list newly verified intrinsics).

## Commits & PRs
- Conventional Commits (e.g., `feat:`, `docs:`, `chore(release):`).
- Versioning: bump header in `.dctl`; copy previous file into `previous_versions/`.
- Docs: update `README.md` and `docs/` for user‑facing changes; never expose raw `internal/` content in public docs.
- PR checklist: version bumped + archived; pipeline order unchanged; no `internal/` leakage; enums aligned; identity/preset behavior preserved; vendor README unchanged or labeled.

## Authoritative Vendor Reference
- Consult `internal/docs/vendor/bmd-dctl/` before proposing/implementing DCTL changes. Do not quote vendor text in public files; apply constraints only. When uncertain about intrinsics/macros, stop and ask in the PR.

## Examples
- Safe gamma change: `col.x = safe_pow(col.x, 1.0f / midtones.x);`
- Preset tweak pattern: `if (presetMode == PRESET_EASTMAN11) { preset_applied = 1; p_globalOffset = ...; }`

## Out of Scope
- No external deps or multi‑file refactors; keep single‑file DCTL portability.

## GitHub Actions
- No GitHub Actions or any CI workflows. Never add `.github/workflows`. Releases for every platform are built locally by Fabio.

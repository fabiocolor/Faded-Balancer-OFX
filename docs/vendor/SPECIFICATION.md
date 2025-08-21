# MAINTAINER ONLY — Specification: Faded Balancer PRO

MAINTAINER ONLY: This specification is intended for maintainers and internal reviewers. Public-facing documentation must not link to files under `internal/`. For user-facing guidance, see `README.md` and `docs/*`.

# Specification — Faded Balancer PRO

This file is the authoritative specification for maintainers. It contains the detailed pipeline order, constraints, and acceptance cues used to validate the behavior of the C++ OFX plugin.

## Purpose
Provide a deterministic, per-pixel, standalone OFX plugin to correct faded film scans and rebalance RGB channels. The plugin is designed to be cross-platform and compatible with OFX hosts like DaVinci Resolve.

## Core Component
The plugin is a C++ project that builds into a `.ofx.bundle`. The image processing logic is a direct port of the algorithms from the reference `.dctl` files.

## Authoritative Pipeline (do not reorder)
The C++ implementation must follow this pipeline, derived from the original DCTL:
1.  Preset application
2.  Global controls (Offset, Shadows, Midtones, Highlights)
3.  Fade Correction (scalar)
4.  Per-channel controls (R/G/B) → optional Preserve Luminance
5.  Channel Mixer
6.  Mixing (Darken = min, Lighten = max)
7.  Replace (copy channel sources)
8.  Removal (zero channels)
9.  Output (optional per-channel Linear → Cineon log)

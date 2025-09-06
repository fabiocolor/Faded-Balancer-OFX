# FadedBalancer Pro - Gemini AI Guide

Status: PRODUCTION READY v1.4.0 + Metal GPU
Updated: August 21, 2025

Professional OFX plugin for film restoration in DaVinci Resolve.

## Current State
- v1.4.0 CPU: Complete - All 59 parameters, 10 presets, real-time
- Metal GPU: Working - Acceleration with zero warnings
- Build: Universal macOS binary, production ready
- Location: DaVinci Resolve → Color → Effects → FabioColor → FadedBalancer Pro

## Metal GPU Achievement (Aug 21, 2025)
- Solution: Use host-provided Metal command queue
- Pattern: Academy Software Foundation GPUGain reference
- Fix: fastMathEnabled → mathMode with runtime detection
- Result: Zero deprecation warnings, working acceleration

## Key Files
```
src/FadedBalancerPro_CPU.cpp              Main production version
src/FadedBalancerPro_Metal_Test.cpp       GPU version (working)
dctl_reference/FadedBalancerOFXv1.4.0.dctl Algorithm reference
docs/development/ROADMAP.md               Future plans
```

## Development Rules
1. Algorithm changes must match DCTL reference exactly
2. Check OpenFX documentation first: docs/development/reference/openfx-main/
3. GPU work follows Academy patterns only
4. Maintain production quality

## Build & Install
```bash
cd build && make
./tools/install_plugin.sh
```

## Future Roadmap
- v1.5.0: Enhanced presets (UI updates, custom presets)
- v2.0.0: AI-powered restoration (docs ready)

Key Point: Production software used by professional colorists. Quality first.

Docs: docs/development/INDEX.md
Planning: docs/development/ROADMAP.md

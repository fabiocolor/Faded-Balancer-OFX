# FadedBalancer Pro - AI Agent Instructions

Status: PRODUCTION READY v1.4.0 + Metal GPU
Updated: August 21, 2025

Professional OFX plugin for film restoration. Used by colorists in DaVinci Resolve.

## Current State
- v1.4.0 CPU: COMPLETE - All 59 parameters, 10 presets, real-time processing
- Metal GPU: WORKING - Acceleration achieved, deprecation warnings fixed
- Build: Universal macOS binary, zero warnings, production ready
- DaVinci Resolve: Color → Effects → FabioColor → FadedBalancer Pro

## Key Files
```
src/FadedBalancerPro_CPU.cpp              Main production version
src/FadedBalancerPro_Metal_Test.cpp       GPU version (working structure)
dctl_reference/FadedBalancerOFXv1.4.0.dctl Algorithm reference
docs/development/ROADMAP.md               Future versions (v1.5.0, v2.0.0)
```

## Metal GPU Breakthrough (Aug 21, 2025)
- Solution: Use host-provided Metal command queue (not custom device)
- Pattern: Official Academy Software Foundation GPUGain example
- Deprecation Fix: fastMathEnabled → mathMode with runtime detection
- Status: Zero warnings, working in DaVinci Resolve

## Development Rules
1. Algorithm Changes: Must match dctl_reference/FadedBalancerOFXv1.4.0.dctl exactly
2. OpenFX Work: Always check docs/development/reference/openfx-main/ first
3. GPU Implementation: Follow official GPUGain patterns only
4. Quality: This is production software - maintain precision

## Build & Install
```bash
cd build && make
./tools/install_plugin.sh
```

## Future Roadmap
- v1.5.0: Enhanced preset system (UI updates, custom presets)
- v2.0.0: AI-powered color restoration (comprehensive docs ready)

Key Point: Production-ready plugin used by professional colorists. Focus on maintaining quality while advancing capabilities.

Full docs: docs/development/INDEX.md
Planning: docs/development/ROADMAP.md

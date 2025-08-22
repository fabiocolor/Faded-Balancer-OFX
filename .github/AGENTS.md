# Agent Guide - FadedBalancer Pro v1.4.0 + Metal GPU

Status: PRODUCTION READY + Metal GPU Working
Updated: August 21, 2025

Professional OFX plugin for film restoration. Used by colorists in DaVinci Resolve.

## Current State
- v1.4.0 CPU: COMPLETE - src/FadedBalancerPro_CPU.cpp (all 59 parameters)
- Metal GPU: WORKING - src/FadedBalancerPro_Metal_Test.cpp (basic features)
- Build: Universal macOS binary, zero warnings, production ready
- DaVinci Resolve: Color → Effects → FabioColor → FadedBalancer Pro

## Metal GPU Breakthrough (Aug 21, 2025)
- Fixed: Use host-provided Metal command queue (not custom device)
- Pattern: Official Academy Software Foundation GPUGain example
- Deprecation: fastMathEnabled → mathMode with runtime detection
- Result: Zero warnings, working acceleration

## Complete v1.4.0 Implementation
- 59 Parameters: Core, per-channel LGGO, mixing, operations
- 10 Film Stock Presets: Professional restoration corrections
- 7-Stage Pipeline: Complete processing from presets to output
- Real-time: Confirmed on HD footage in production workflows

## Development Guidelines
1. Algorithm: Must match dctl_reference/FadedBalancerOFXv1.4.0.dctl exactly
2. OpenFX: Always reference docs/development/reference/openfx-main/ first
3. GPU: Follow official Academy patterns only
4. Quality: Production software - maintain precision

## Build & Test
```bash
cd build && make
./tools/install_plugin.sh
```

## Future Versions
- v1.5.0: Enhanced preset system (UI updates, custom presets)
- v2.0.0: AI-powered color restoration (comprehensive docs ready)

Key Point: This is production-ready software used by professional colorists. Focus on maintaining quality while advancing capabilities.

Complete docs: docs/development/INDEX.md
Roadmap: docs/development/ROADMAP.md

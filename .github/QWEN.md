# FadedBalancer Pro - Qwen AI Guide

Status: PRODUCTION READY v1.4.0 + Metal GPU
Updated: August 21, 2025

Professional OFX plugin for film restoration. Used in DaVinci Resolve.

## Current Implementation
- v1.4.0 CPU: Complete - 59 parameters, 10 presets, real-time processing
- Metal GPU: Working - GPU acceleration with zero warnings
- Build System: Universal macOS binary, production ready
- Integration: DaVinci Resolve → Color → Effects → FabioColor → FadedBalancer Pro

## Metal GPU Success (Aug 21, 2025)
- Fixed: Host-provided Metal command queue (not custom device)
- Reference: Academy Software Foundation GPUGain patterns
- Deprecation: fastMathEnabled → mathMode with runtime detection
- Outcome: Zero warnings, functional acceleration

## Architecture
```
src/FadedBalancerPro_CPU.cpp              Production version (complete)
src/FadedBalancerPro_Metal_Test.cpp       GPU version (working structure)
dctl_reference/FadedBalancerOFXv1.4.0.dctl Algorithm authority
docs/development/ROADMAP.md               Future development
```

## Development Principles
1. Algorithm accuracy: Must match DCTL reference exactly
2. OpenFX compliance: Reference docs/development/reference/openfx-main/
3. GPU implementation: Academy patterns only
4. Quality standard: Professional production software

## Build Process
```bash
cd build && make
./tools/install_plugin.sh
```

## Development Roadmap
- v1.5.0: Enhanced preset system (UI improvements, custom presets)
- v2.0.0: AI-powered color restoration (comprehensive planning complete)

Core Principle: Professional tool for colorists. Maintain precision and reliability.

Documentation: docs/development/INDEX.md
Roadmap: docs/development/ROADMAP.md

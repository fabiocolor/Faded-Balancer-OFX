# Implementation Plan: FadedBalancer OpenFX Plugin

**Branch**: `001-fadedbalancer-ofx` | **Date**: 2025-09-07 | **Spec**: [spec.md](./spec.md)
**Input**: Feature specification from `/specs/001-fadedbalancer-ofx/spec.md`

## Execution Flow (/plan command scope)
```
1. Load feature spec from Input path
   → If not found: ERROR "No feature spec at {path}"
2. Fill Technical Context (scan for NEEDS CLARIFICATION)
   → Detect Project Type from context (web=frontend+backend, mobile=app+api)
   → Set Structure Decision based on project type
3. Evaluate Constitution Check section below
   → If violations exist: Document in Complexity Tracking
   → If no justification possible: ERROR "Simplify approach first"
   → Update Progress Tracking: Initial Constitution Check
4. Execute Phase 0 → research.md
   → If NEEDS CLARIFICATION remain: ERROR "Resolve unknowns"
5. Execute Phase 1 → contracts, data-model.md, quickstart.md, agent-specific template file (e.g., `CLAUDE.md` for Claude Code, `.github/copilot-instructions.md` for GitHub Copilot, or `GEMINI.md` for Gemini CLI).
6. Re-evaluate Constitution Check section
   → If new violations: Refactor design, return to Phase 1
   → Update Progress Tracking: Post-Design Constitution Check
7. Plan Phase 2 → Describe task generation approach (DO NOT create tasks.md)
8. STOP - Ready for /tasks command
```

## Summary
The goal is to deliver a production-ready OFX plug-in that faithfully implements the Faded-Balancer-DCTL feature set (v1.4.0). The technical approach focuses on a C/C++ implementation using 32-bit float precision, with strict OpenFX C ABI compliance, and a robust testing harness to ensure 1:1 parity with the DCTL reference.

## Technical Context
**Language/Version**: C++, C, Metal, CUDA, OpenCL
**Primary Dependencies**: OpenFX 1.4 API, CMake, GoogleTest/Catch2
**Storage**: JSON for preset serialization
**Testing**: Parity harness (custom CLI + Resolve automation), GoogleTest/Catch2 for unit tests, host-specific integration scripts (Nuke, Natron)
**Target Platform**: macOS (Monterey+), Windows 11, CentOS/Rocky Linux (Resolve-compatible)
**Project Type**: Single project (OFX Plugin)
**Performance Goals**: Real-time 4K float throughput on supported GPUs.
**Constraints**: Strict DCTL parity (per-pixel delta ≤ 1e-6), no global mutable state, C ABI at the boundary, no exceptions crossing the boundary, no extended parameter ranges.

## Constitution Check
*GATE: Must pass before Phase 0 research. Re-check after Phase 1 design.*

The project's `constitution.md` is a template and not yet ratified. However, the plan aligns with the template's principles of library-centric architecture and test-first development.

## Project Structure

### Documentation (this feature)
```
specs/001-fadedbalancer-ofx/
├── plan.md              # This file (/plan command output)
├── research.md          # Phase 0 output (/plan command)
├── data-model.md        # Phase 1 output (/plan command)
├── quickstart.md        # Phase 1 output (/plan command)
├── contracts/           # Phase 1 output (/plan command)
└── tasks.md             # Phase 2 output (/tasks command - NOT created by /plan)
```

### Source Code (repository root)
```
# Option 1: Single project (DEFAULT)
src/
├── FadedBalancerPro_CPU.cpp
├── FadedBalancerPro_Metal.metal
├── core/
├── gpu/
└── common/

tests/
├── parity/
├── unit/
└── integration/
```

**Structure Decision**: Option 1: Single project.

## Phase 0: Outline & Research
All open questions from the specification have been resolved. This phase will confirm the decisions.

**Output**: `research.md` with all questions answered.

## Phase 1: Design & Contracts
*Prerequisites: research.md complete*

1. **Extract entities from feature spec** → `data-model.md`: Define the complete parameter model.
2. **Generate API contracts** → `/contracts/`: Create C++ header files for OFX properties and parameters.
3. **Generate contract tests**: Stub out unit tests for the core math functions.
4. **Extract test scenarios**: Define the fixture images and host automation scripts for the parity harness.

**Output**: `data-model.md`, `/contracts/ofx_properties.h`, `/contracts/ofx_parameters.h`, `quickstart.md`.

## Phase 2: Task Planning Approach
*This section describes what the /tasks command will do - DO NOT execute during /plan*

**Task Generation Strategy**:
- Decompose the implementation into fine-grained tasks based on the design artifacts from Phase 1.

**Ordering Strategy**:
- TDD order: Parity tests will be written first, and they will fail until the implementation is correct.
- Dependency order: Core math library → CPU implementation → GPU backends → UI and presets.

**Estimated Output**: A detailed `tasks.md` file with ~25-35 ordered tasks.

## Progress Tracking
*This checklist is updated during execution flow*

**Phase Status**:
- [x] Phase 0: Research complete (/plan command)
- [ ] Phase 1: Design complete (/plan command)
- [ ] Phase 2: Task planning complete (/plan command - describe approach only)

**Gate Status**:
- [x] Initial Constitution Check: PASS
- [ ] Post-Design Constitution Check: PENDING
- [x] All NEEDS CLARIFICATION resolved
- [ ] Complexity deviations documented: N/A

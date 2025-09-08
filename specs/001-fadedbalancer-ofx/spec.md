# Feature Specification: FadedBalancer OpenFX Plugin

**Feature Branch**: `001-fadedbalancer-ofx`  
**Created**: 2025-09-07  
**Status**: Draft  
**Input**: User description: "Project: FadedBalancer OpenFX (OFX 1.4 reference; audit 1.5 deltas) — cross-host color restoration plugin..."

## Execution Flow (main)
```
1. Parse user description from Input
   → If empty: ERROR "No feature description provided"
2. Extract key concepts from description
   → Identify: actors, actions, data, constraints
3. For each unclear aspect:
   → Mark with [NEEDS CLARIFICATION: specific question]
4. Fill User Scenarios & Testing section
   → If no clear user flow: ERROR "Cannot determine user scenarios"
5. Generate Functional Requirements
   → Each requirement must be testable
   → Mark ambiguous requirements
6. Identify Key Entities (if data involved)
7. Run Review Checklist
   → If any [NEEDS CLARIFICATION]: WARN "Spec has uncertainties"
   → If implementation details found: ERROR "Remove tech details"
8. Return: SUCCESS (spec ready for planning)
```

---

## ⚡ Quick Guidelines
- ✅ Focus on WHAT users need and WHY
- ❌ Avoid HOW to implement (no tech stack, APIs, code structure)
- 👥 Written for business stakeholders, not developers

### Section Requirements
- **Mandatory sections**: Must be completed for every feature
- **Optional sections**: Include only when relevant to the feature
- When a section doesn't apply, remove it entirely (don't leave as "N/A")

### For AI Generation
When creating this spec from a user prompt:
1. **Mark all ambiguities**: Use [NEEDS CLARIFICATION: specific question] for any assumption you'd need to make
2. **Don't guess**: If the prompt doesn't specify something (e.g., "login system" without auth method), mark it
3. **Think like a tester**: Every vague requirement should fail the "testable and unambiguous" checklist item
4. **Common underspecified areas**:
   - User types and permissions
   - Data retention/deletion policies  
   - Performance targets and scale
   - Error handling behaviors
   - Integration requirements
   - Security/compliance needs

---

## User Scenarios & Testing *(mandatory)*

### Primary User Story
A colorist using a host application like DaVinci Resolve needs to restore faded film or video footage. They apply the FadedBalancer OFX plugin to a clip, which provides a set of intuitive controls organized into logical sections ("Channel Balance," "Channel Copy," "Channel Removal"). The colorist adjusts per-channel lift, gamma, gain, and offset sliders, observing the restored image in real-time. They can save a complex set of adjustments as a named preset and later apply it to other clips to ensure consistency. For creative tasks, they can optionally enable an AI mode that provides automated chroma enhancement.

### Acceptance Scenarios
1. **Given** a canonical faded image clip loaded in a supported host (e.g., DaVinci Resolve), **When** the FadedBalancer OFX plugin is applied in CPU mode with a specific set of parameters, **Then** the resulting output image is per-pixel identical (within a float precision tolerance of ≤ 1e-6) to the output of the reference Faded-Balancer-DCTL script processed with the exact same settings.
2. **Given** the plugin has parameters set to non-default values, including values outside the standard UI slider range ("extended range"), **When** the user saves the state as a new preset, **Then** loading that preset on a different clip restores the exact same parameter values without any silent clamping or data loss.
3. **Given** the plugin is running on a system with a supported GPU (Metal, CUDA, or OpenCL), **When** GPU acceleration is enabled, **Then** processing throughput for 4K footage meets the documented performance target, and the visual output is identical to the CPU fallback implementation.
4. **Given** a processing section like "Channel Balance" is disabled via its toggle, **When** the plugin processes a frame, **Then** the output is byte-for-byte identical to the input frame, confirming a true bypass.

### Edge Cases
- What happens when a preset containing extended-range values is loaded in a host application that does not support them?
- How does the plugin handle a missing or invalid API key when the AI feature is activated?
- What is the plugin's behavior when applied to unsupported image formats or color spaces?

## Requirements *(mandatory)*

### Functional Requirements
- **FR-001**: The plugin MUST implement all color processing features from the baseline Faded-Balancer-DCTL, including Channel Balance (per-channel lift, gamma, gain, offset), Channel Copy, and Channel Removal.
- **FR-002**: The plugin's user interface MUST replicate the DCTL's parameter grouping, labels, and default slider ranges (–1.0 to +1.0) to ensure a familiar user experience.
- **FR-003**: The plugin MUST provide hardware-accelerated GPU paths for Metal, CUDA, and OpenCL, with a fully functional and equivalent CPU fallback.
- **FR-004**: The plugin MUST provide a preset system allowing users to save, load, and manage custom parameter states.
- **FR-005**: The plugin MUST offer an optional, chroma-only AI enhancement feature with two modes: "Creative" (model-driven) and "Reference" (user-guided).
- **FR-006**: The CPU implementation's output MUST be verifiably equivalent to the DCTL reference, with a maximum per-pixel float delta of 1e-6.
- **FR-007**: All section toggles and the global bypass MUST act as true identity functions, passing the image data through unmodified when disabled.

### Technical Specifications
- **DCTL Parity Baseline**: The behavior and output of this plugin will be matched against the `v1.4.0` release of the `Faded-Balancer-DCTL` project. ([Link](https://github.com/fabiocolor/Faded-Balancer-DCTL/releases/tag/v1.4.0))
- **Precision**: All internal calculations and parameter storage will use 32-bit floating-point precision.
- **Linearization**: The plugin will assume that the host application provides image data that is already in a linear color space. Future versions may include toggles to handle non-linear (logarithmic) sources.
- **Target Platforms**:
  - **macOS**: Monterey or the version officially supported by the latest DaVinci Resolve release.
  - **Windows**: Windows 11.
  - **Linux**: The CentOS or Rocky Linux version officially supported by the latest DaVinci Resolve release.

### Key Entities *(include if feature involves data)*
- **Preset**: A user-savable asset representing the complete state of all plugin parameters.
- **AI Chroma Model**: An external service, accessed via a user-provided API key, that performs chroma-only analysis and enhancement on a per-frame basis.

---

## Review & Acceptance Checklist
*GATE: Automated checks run during main() execution*

### Content Quality
- [ ] No implementation details (languages, frameworks, APIs)
- [ ] Focused on user value and business needs
- [ ] Written for non-technical stakeholders
- [ ] All mandatory sections completed

### Requirement Completeness
- [ ] No [NEEDS CLARIFICATION] markers remain
- [ ] Requirements are testable and unambiguous  
- [ ] Success criteria are measurable
- [ ] Scope is clearly bounded
- [ ] Dependencies and assumptions identified

---

## Execution Status
*Updated by main() during processing*

- [x] User description parsed
- [x] Key concepts extracted
- [x] Ambiguities marked
- [x] User scenarios defined
- [x] Requirements generated
- [x] Entities identified
- [ ] Review checklist passed

---
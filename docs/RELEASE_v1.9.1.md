Fixes from the AMIA 2026 workshop (1 December 2026), where Faded Balancer Pro
1.9.0 was demonstrated live in DaVinci Resolve on faded Eastmancolor prints.

### Fixed

- **White titles over a faded print no longer turn mint green.** On pink-faded
  prints the red record never gets clearer than its stained base. Auto
  Balance's highlight extension (added in 1.9.0 for night shots) predicted a
  red clearer than any pixel in the frame, which pushed superimposed white
  titles green-cyan. The extension now stops at the clearest density each
  record actually reaches. On the workshop's *Obsession* trailer title
  frames, the title cast dropped from R−G −0.14 to about −0.04 in display
  values, and frames without the problem are unchanged.
- **Reference matching no longer stretches colour that barely survives.** An
  aligned reference still could raise a hue's chroma up to 3.3×, even when
  the scan kept only a trace of that hue, which mostly amplified grain. The
  ceiling now rises with the colour that survives in each hue sector: 1.25×
  for a trace, the full 3.3× for healthy colour. The Reference Status reports
  how many sectors were held back.

### Documentation

- New [Workflow 7](WORKFLOWS.md#workflow-7-decide-balance-then-check-amia-2026-workshop):
  choosing between reel, isolated shot and reference; when to use Current
  Frame; intentional tints; titles; and a reel QC checklist.

### Unchanged

Parameter IDs, presets, processing order and GPU kernels are unchanged from
1.9.0. Both fixes run in the CPU-side analysis, so every backend renders the
new values the same way. Saved projects keep their stored balance until
**Auto Balance** or **Match Whole Frame** is pressed again.

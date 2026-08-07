# Faded Balancer Pro v1.7.0

v1.7.0 brings the DCTL's progressive two-point channel recovery and processing fixes to the OFX plugin, then extends it with image-aware current-frame analysis.

- Added **Analyze Current Frame** and an image-aware Auto mode. The OFX samples the source frame, detects a uniquely imbalanced RGB channel from its two agreeing peers, derives robust dark/bright endpoints, and reports confidence visibly.
- Added Off/Red/Green/Blue recovery with neutral dark and bright RGB samples, strength, and gain limiting. Successful Auto analysis resolves to an explicit target so the result is inspectable.
- Added an OFX-only donor reference selector and animatable recovery samples.
- Applied shadow/highlight weighting and donor luminance consistently to matrix and min/max mixing.
- Made simultaneous channel replacements deterministic.
- Preserved negative and super-white values through signed gamma and removed the final 0..4 clamp.
- Scoped Preserve Luminance to the per-channel stage.
- Renamed the legacy Cineon control to Diagnostic Log Preview and replaced it with a monotonic inspection curve.
- Added Preset Tonal Only for using built-in tonal recipes without optional Blue Darken assistance.
- Exposed the complete Pro control surface in every host layout and added plain-label handling for Nuke, Phoenix, and DIAMANT.
- Updated release packaging to 1.7.0 and verified the macOS bundle as universal arm64+x86_64 for native Apple Silicon and Intel/Rosetta OFX hosts.

The legacy parameter ID `outputToCineon` remains unchanged so existing projects continue to load the stored switch state.

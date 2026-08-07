# Progressive Two-Point Channel Recovery

Faded Balancer Pro v1.7 adds a first-stage recovery tool for film scans where one RGB record still contains texture but has a shifted black point, a reduced range, or both.

## Workflow

1. Set Preset to None while evaluating the endpoints.
2. Park on a representative frame, then select Recovery Target: Auto or click Analyze Current Frame.
3. Read Analysis Status. A successful analysis resolves Auto to Red, Green, or Blue and fills Step 1 Dark Neutral and Step 2 Bright Neutral with inspectable endpoint estimates.
4. Check Channel Preview and scopes. Refine the generated samples manually if the shot needs a more selective match.
5. Reduce Recovery Strength if the match is excessive. Lower Recovery Max Gain if grain, noise, or banding becomes prominent.
6. Continue with a preset or manual grading controls. Every later stage sees the recovered image.

The samples describe the image entering the OFX. Use points under the same illumination and avoid colored shadows, clipped highlights, specular reflections, or strongly colored objects.

## Automatic OFX analysis

Unlike the DCTL's parameter-only Auto selection, the OFX can request the current source image from the host and analyze its pixels. It uniformly samples the full frame, up to an interactive working set, and evaluates each possible target channel only where the other two channels agree closely. Those pixels provide neutral evidence without requiring the suspected target to be balanced already.

For each candidate, the analyzer uses robust dark and bright bands rather than individual extreme pixels. It scores black-point displacement, range compression/expansion, and the median target-to-reference residual. Correction is configured only when one channel has meaningful damage evidence and wins clearly over the other candidates. Otherwise Recovery Target returns to Off and Analysis Status reports that no clear single-channel imbalance was detected.

On success the result is intentionally transparent: Auto resolves to an explicit Red, Green, or Blue target, Recovery Reference becomes Average Other Channels, Recovery Strength becomes 1, and the generated sample values remain editable. Analyze Current Frame can be clicked again on another representative frame. The operation is a snapshot analysis; it does not silently change on every rendered frame.

## Other OFX extensions

The DCTL reference uses the average of the two peer records. The OFX adds Recovery Reference so you can instead choose one trusted donor channel when the other peer is contaminated or faded too. Selecting the target itself safely falls back to the average of its two peers.

OFX RGB sample parameters can also be animated. For a shot with changing illumination or scanner drift, keyframe the dark and bright samples instead of splitting the shot into many nodes. Whether a host exposes an eyedropper and how it keyframes RGB parameters is host-specific.

The parameter ranges accept negative and super-white sample values, and processing remains full-float. Display-range and color-picker behavior still depends on the host.

## Fail-closed behavior

Current-frame analysis requires a float RGB/RGBA source image, at least 256 accepted neutral-evidence samples for a candidate, meaningful damage severity, and a unique best channel. Balanced frames, strongly colored frames without enough peer agreement, or multi-channel ambiguity leave recovery Off.

Recovery also returns identity when samples are non-finite, reversed, flat, still at their reset sentinels (black for Dark, white for Bright), or would produce a non-positive or non-finite gain. Explicit target selection bypasses analysis ambiguity, but not sample validation.

Statistical channel agreement cannot prove whether a difference comes from dye fading, scene color, scanner response, filtration, or mixed illumination. Verify the result on scopes and across the shot. Recovery is an endpoint-matching tool, not a semantic damage classifier, and it cannot recreate detail that was clipped or lost.

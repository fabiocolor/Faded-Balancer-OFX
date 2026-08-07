#ifndef FADED_BALANCER_METAL_KERNEL_H
#define FADED_BALANCER_METAL_KERNEL_H

#if defined(WITH_METAL) && defined(__APPLE__)

static const char *kernelSourceMetal = R"METAL(
#include <metal_stdlib>
using namespace metal;

struct FadedBalancerParams {
    int rangeRecoveryMode;
    int rangeRecoveryReference;
    float rangeRecoveryDarkR, rangeRecoveryDarkG, rangeRecoveryDarkB;
    float rangeRecoveryBrightR, rangeRecoveryBrightG, rangeRecoveryBrightB;
    float rangeRecoveryStrength, rangeRecoveryMaxGain;
    float fadeCorrection;
    float globalOffset, globalShadows, globalMidtones, globalHighlights;
    float redOffset, redShadows, redMidtones, redHighlights;
    float greenOffset, greenShadows, greenMidtones, greenHighlights;
    float blueOffset, blueShadows, blueMidtones, blueHighlights;
    int preset;
    int preserveLuminance;
    float redOutGreenIn, redOutBlueIn, greenOutRedIn;
    float greenOutBlueIn, blueOutRedIn, blueOutGreenIn;
    int redDarkenWith, redLightenWith, greenDarkenWith, greenLightenWith;
    int blueDarkenWith, blueLightenWith;
    int copyRedSource, copyGreenSource, copyBlueSource;
    int channelRemovalMode;
    int channelIsolation;
    float mixingShadowsStrength, mixingHighlightsStrength, donorLuminanceAdjust;
    int outputToCineon;
    float gain;
};

float safeSignedPow(float value, float exponent) {
    if (!isfinite(value) || !isfinite(exponent) || abs(exponent - 1.0f) <= 1e-7f)
        return value;
    float magnitude = pow(abs(value), exponent);
    if (!isfinite(magnitude)) return value;
    return value < 0.0f ? -magnitude : magnitude;
}

float recoveryChannelValue(float3 value, int channel) {
    return channel == 0 ? value.r : (channel == 1 ? value.g : value.b);
}

float recoveryReferenceValue(float3 value, int channel, int reference) {
    int explicitChannel = reference - 1;
    if (explicitChannel >= 0 && explicitChannel <= 2 && explicitChannel != channel)
        return recoveryChannelValue(value, explicitChannel);
    if (channel == 0) return 0.5f * (value.g + value.b);
    if (channel == 1) return 0.5f * (value.r + value.b);
    return 0.5f * (value.r + value.g);
}

int recoveryTargetChannel(float3 darkSample, float3 brightSample,
                          int mode, int reference, bool brightReady) {
    if (mode >= 2 && mode <= 4) return mode - 2;
    if (mode != 1) return -1;
    float dark[3] = {darkSample.r, darkSample.g, darkSample.b};
    float bright[3] = {brightSample.r, brightSample.g, brightSample.b};
    float scores[3] = {0.0f, 0.0f, 0.0f};
    for (int channel = 0; channel < 3; ++channel) {
        int peerA = channel == 0 ? 1 : 0;
        int peerB = channel == 2 ? 1 : 2;
        if (channel == 1) peerB = 2;
        if (!brightReady) {
            float peerMin = min(dark[peerA], dark[peerB]);
            float peerMax = max(dark[peerA], dark[peerB]);
            scores[channel] = max(0.0f,
                max(peerMin - dark[channel], dark[channel] - peerMax));
        } else {
            float spans[3] = {bright[0] - dark[0], bright[1] - dark[1],
                              bright[2] - dark[2]};
            float referenceSpan = recoveryReferenceValue(brightSample, channel, reference) -
                                  recoveryReferenceValue(darkSample, channel, reference);
            if (spans[channel] <= 1e-6f || referenceSpan <= 1e-6f) continue;
            float spanMargin = (min(spans[peerA], spans[peerB]) - spans[channel]) /
                               referenceSpan;
            float darkMargin = (min(dark[peerA], dark[peerB]) - dark[channel]) /
                               referenceSpan;
            float brightMargin = (min(bright[peerA], bright[peerB]) - bright[channel]) /
                                 referenceSpan;
            scores[channel] = max(0.0f,
                max(spanMargin, min(darkMargin, brightMargin)));
        }
    }
    for (int channel = 0; channel < 3; ++channel) {
        if (scores[channel] > 0.02f &&
            scores[channel] > scores[(channel + 1) % 3] + 1e-6f &&
            scores[channel] > scores[(channel + 2) % 3] + 1e-6f)
            return channel;
    }
    return -1;
}

float3 applyRangeRecovery(float3 color, constant FadedBalancerParams &params) {
    if (params.rangeRecoveryMode == 0 || params.rangeRecoveryStrength <= 0.0f ||
        !isfinite(params.rangeRecoveryStrength) ||
        !isfinite(params.rangeRecoveryMaxGain)) return color;
    float3 darkSample = float3(params.rangeRecoveryDarkR,
        params.rangeRecoveryDarkG, params.rangeRecoveryDarkB);
    float3 brightSample = float3(params.rangeRecoveryBrightR,
        params.rangeRecoveryBrightG, params.rangeRecoveryBrightB);
    if (!all(isfinite(darkSample)) || !all(isfinite(brightSample))) return color;
    float darkDistance = max(abs(darkSample.r),
        max(abs(darkSample.g), abs(darkSample.b)));
    if (darkDistance <= 1e-6f) return color;
    float brightDistance = max(abs(brightSample.r - 1.0f),
        max(abs(brightSample.g - 1.0f), abs(brightSample.b - 1.0f)));
    bool brightReady = brightDistance > 1e-6f;
    if (brightReady && (brightSample.r <= darkSample.r + 1e-6f ||
        brightSample.g <= darkSample.g + 1e-6f ||
        brightSample.b <= darkSample.b + 1e-6f)) return color;
    int channel = recoveryTargetChannel(darkSample, brightSample,
        params.rangeRecoveryMode, params.rangeRecoveryReference, brightReady);
    if (channel < 0) return color;
    float input = recoveryChannelValue(color, channel);
    float referenceBlack = recoveryReferenceValue(
        darkSample, channel, params.rangeRecoveryReference);
    float darkOffset = referenceBlack - recoveryChannelValue(darkSample, channel);
    float mapped = input + darkOffset;
    if (brightReady) {
        float referenceWhite = recoveryReferenceValue(
            brightSample, channel, params.rangeRecoveryReference);
        float targetSpan = recoveryChannelValue(brightSample, channel) +
                           darkOffset - referenceBlack;
        float referenceSpan = referenceWhite - referenceBlack;
        if (targetSpan <= 1e-6f || referenceSpan <= 1e-6f) return color;
        float rawGain = referenceSpan / targetSpan;
        if (!isfinite(rawGain) || rawGain <= 0.0f) return color;
        float gain = min(rawGain, max(1.0f,
            min(params.rangeRecoveryMaxGain, 8.0f)));
        mapped = referenceBlack + (mapped - referenceBlack) * gain;
    }
    float strength = clamp(params.rangeRecoveryStrength, 0.0f, 1.0f);
    float output = input + strength * (mapped - input);
    if (!isfinite(output) && isfinite(input)) return color;
    if (channel == 0) color.r = output;
    else if (channel == 1) color.g = output;
    else color.b = output;
    return color;
}

float3 applyLGGO(float3 rgb, float3 offset, float3 lift,
                 float3 gamma, float3 gain) {
    rgb += offset;
    rgb += lift;
    rgb.r = safeSignedPow(rgb.r, 1.0f / gamma.r);
    rgb.g = safeSignedPow(rgb.g, 1.0f / gamma.g);
    rgb.b = safeSignedPow(rgb.b, 1.0f / gamma.b);
    return rgb * gain;
}

float3 applyFadeCorrection(float3 rgb, float fadeCorrection) {
    if (fadeCorrection <= 0.0f || !isfinite(fadeCorrection)) return rgb;
    float amount = clamp(fadeCorrection, 0.0f, 1.0f);
    float luma = dot(rgb, float3(0.2126f, 0.7152f, 0.0722f));
    float boundedLuma = clamp(luma, 0.0f, 1.0f);
    float contrasted = boundedLuma * boundedLuma * (3.0f - 2.0f * boundedLuma);
    float finalLuma = mix(luma, luma + contrasted - boundedLuma, amount);
    float3 adjusted = float3(luma) + (rgb - float3(luma)) *
                      (1.0f + amount * amount);
    float newLuma = dot(adjusted, float3(0.2126f, 0.7152f, 0.0722f));
    if (abs(newLuma) > 1e-9f) adjusted *= finalLuma / newLuma;
    return adjusted;
}

float mixingTonalMask(float3 rgb, float shadowStrength, float highlightStrength) {
    float luma = dot(rgb, float3(0.2126f, 0.7152f, 0.0722f));
    float bounded = clamp(luma, 0.0f, 1.0f);
    float highlightMask = bounded * bounded;
    return clamp((1.0f - highlightMask) * shadowStrength +
                 highlightMask * highlightStrength, 0.0f, 1.0f);
}

float3 applyChannelMixer(float3 rgb, constant FadedBalancerParams &params,
                         float mask) {
    float3 candidate;
    candidate.r = rgb.r + (rgb.g * params.redOutGreenIn +
                           rgb.b * params.redOutBlueIn) * params.donorLuminanceAdjust;
    candidate.g = rgb.g + (rgb.r * params.greenOutRedIn +
                           rgb.b * params.greenOutBlueIn) * params.donorLuminanceAdjust;
    candidate.b = rgb.b + (rgb.r * params.blueOutRedIn +
                           rgb.g * params.blueOutGreenIn) * params.donorLuminanceAdjust;
    return mix(rgb, candidate, mask);
}

float3 applyEnhancedMixing(float3 rgb, constant FadedBalancerParams &params) {
    float mask = mixingTonalMask(rgb, params.mixingShadowsStrength,
                                 params.mixingHighlightsStrength);
    float3 candidate = rgb;
    float3 donors = rgb * params.donorLuminanceAdjust;
    if (params.redDarkenWith == 1) candidate.r = min(candidate.r, donors.g);
    else if (params.redDarkenWith == 2) candidate.r = min(candidate.r, donors.b);
    if (params.redLightenWith == 1) candidate.r = max(candidate.r, donors.g);
    else if (params.redLightenWith == 2) candidate.r = max(candidate.r, donors.b);
    if (params.greenDarkenWith == 1) candidate.g = min(candidate.g, donors.r);
    else if (params.greenDarkenWith == 2) candidate.g = min(candidate.g, donors.b);
    if (params.greenLightenWith == 1) candidate.g = max(candidate.g, donors.r);
    else if (params.greenLightenWith == 2) candidate.g = max(candidate.g, donors.b);
    if (params.blueDarkenWith == 1) candidate.b = min(candidate.b, donors.r);
    else if (params.blueDarkenWith == 2) candidate.b = min(candidate.b, donors.g);
    if (params.blueLightenWith == 1) candidate.b = max(candidate.b, donors.r);
    else if (params.blueLightenWith == 2) candidate.b = max(candidate.b, donors.g);
    return mix(rgb, candidate, mask);
}

float3 applyReplacement(float3 rgb, constant FadedBalancerParams &params) {
    float3 result = rgb;
    if (params.copyRedSource == 1) result.r = rgb.g;
    else if (params.copyRedSource == 2) result.r = rgb.b;
    if (params.copyGreenSource == 1) result.g = rgb.r;
    else if (params.copyGreenSource == 2) result.g = rgb.b;
    if (params.copyBlueSource == 1) result.b = rgb.r;
    else if (params.copyBlueSource == 2) result.b = rgb.g;
    return result;
}

float diagnosticLogPreview(float value) {
    if (isnan(value) || value <= 0.0f) return 0.0f;
    if (isinf(value)) return 1.0f;
    return 1.0f - 1.0f / (1.0f + value);
}

kernel void FadedBalancerKernel(
    constant int &width [[buffer(11)]],
    constant int &height [[buffer(12)]],
    constant FadedBalancerParams &params [[buffer(13)]],
    const device float *input [[buffer(0)]],
    device float *output [[buffer(8)]],
    uint2 id [[thread_position_in_grid]]) {
    if (id.x >= uint(width) || id.y >= uint(height)) return;
    int index = (int(id.y) * width + int(id.x)) * 4;
    float3 rgb = float3(input[index], input[index + 1], input[index + 2]);
    float alpha = input[index + 3];

    rgb = applyRangeRecovery(rgb, params);
    rgb = applyLGGO(rgb, float3(params.globalOffset),
        float3(params.globalShadows), float3(params.globalMidtones),
        float3(params.globalHighlights));
    rgb = applyFadeCorrection(rgb, params.fadeCorrection);
    float preChannelLuma = dot(rgb, float3(0.2126f, 0.7152f, 0.0722f));
    rgb = applyLGGO(rgb,
        float3(params.redOffset, params.greenOffset, params.blueOffset),
        float3(params.redShadows, params.greenShadows, params.blueShadows),
        float3(params.redMidtones, params.greenMidtones, params.blueMidtones),
        float3(params.redHighlights, params.greenHighlights, params.blueHighlights));
    if (params.preserveLuminance != 0) {
        float postChannelLuma = dot(rgb, float3(0.2126f, 0.7152f, 0.0722f));
        if (abs(postChannelLuma) > 1e-9f) rgb *= preChannelLuma / postChannelLuma;
    }
    float matrixMask = mixingTonalMask(rgb, params.mixingShadowsStrength,
                                       params.mixingHighlightsStrength);
    rgb = applyChannelMixer(rgb, params, matrixMask);
    rgb = applyEnhancedMixing(rgb, params);
    rgb = applyReplacement(rgb, params);
    if (params.channelRemovalMode == 1 || params.channelRemovalMode == 4) rgb.r = 0.0f;
    if (params.channelRemovalMode == 2 || params.channelRemovalMode == 4) rgb.g = 0.0f;
    if (params.channelRemovalMode == 3 || params.channelRemovalMode == 4) rgb.b = 0.0f;
    if (params.channelIsolation == 1) rgb = float3(rgb.r);
    else if (params.channelIsolation == 2) rgb = float3(rgb.g);
    else if (params.channelIsolation == 3) rgb = float3(rgb.b);
    if (params.outputToCineon != 0) {
        rgb = float3(diagnosticLogPreview(rgb.r),
                     diagnosticLogPreview(rgb.g),
                     diagnosticLogPreview(rgb.b));
    }
    output[index] = rgb.r;
    output[index + 1] = rgb.g;
    output[index + 2] = rgb.b;
    output[index + 3] = alpha;
}
)METAL";

#endif
#endif

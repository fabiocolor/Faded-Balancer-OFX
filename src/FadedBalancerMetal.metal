//
//  FadedBalancerMetal.metal
//  Metal shader implementation for FadedBalancer Pro
//
//  Based on FadedBalancerOFXv1.5.0.dctl
//

#include <metal_stdlib>
using namespace metal;

struct FadedBalancerParams {
    float fadeCorrection;
    float globalOffset, globalShadows, globalMidtones, globalHighlights;
    float redOffset, redShadows, redMidtones, redHighlights;
    float greenOffset, greenShadows, greenMidtones, greenHighlights;
    float blueOffset, blueShadows, blueMidtones, blueHighlights;
    int preset;
    bool preserveLuminance;
    float redOutGreenIn, redOutBlueIn, greenOutRedIn;
    float greenOutBlueIn, blueOutRedIn, blueOutGreenIn;
    int redDarkenWith, redLightenWith, greenDarkenWith, greenLightenWith;
    int blueDarkenWith, blueLightenWith;
    int copyRedSource, copyGreenSource, copyBlueSource;
    int channelRemovalMode;
    bool outputToCineon;
    float gain;
};

// Safe power function to prevent NaN/infinite values
float safe_pow(float x, float y) {
    return pow(max(x, 1e-9f), y);
}

// LGGO processing (Lift, Gamma, Gain, Offset)
float3 applyLGGO(float3 rgb, 
                 float3 offset, float3 shadows, float3 midtones, float3 highlights) {
    // Apply offset (lift)
    rgb += offset;
    
    // Apply shadows (lift in shadows)
    rgb += shadows;
    
    // Apply midtones (gamma) - exact DCTL match (no additional clamping)
    rgb.r = safe_pow(rgb.r, 1.0f / midtones.r);
    rgb.g = safe_pow(rgb.g, 1.0f / midtones.g);
    rgb.b = safe_pow(rgb.b, 1.0f / midtones.b);
    
    // Apply highlights (gain)
    rgb *= highlights;
    
    return rgb;
}

// Fade correction algorithm - corrected to match DCTL linear interpolation
float3 applyFadeCorrection(float3 rgb, float fadeCorrection) {
    if (fadeCorrection <= 0.0f) return rgb;

    float luma = rgb.r * 0.2126f + rgb.g * 0.7152f + rgb.b * 0.0722f;
    // Smooth contrast curve (ease-in/out)
    float contrastedLuma = luma * luma * (3.0f - 2.0f * luma);
    float finalLuma = luma + (contrastedLuma - luma) * fadeCorrection; // Linear interpolation

    // Saturation: scale chroma with proper linear interpolation matching DCTL
    float satScale = 1.0f + fadeCorrection;
    float3 newRgb = float3(luma) + (rgb - float3(luma)) * satScale;

    // Apply saturation with linear interpolation (matching DCTL _mix behavior)
    rgb = rgb + (newRgb - rgb) * fadeCorrection;

    // Preserve luminance
    float newLuma = rgb.r * 0.2126f + rgb.g * 0.7152f + rgb.b * 0.0722f;
    if (newLuma > 1e-9f) {
        float lumaScale = finalLuma / newLuma;
        rgb *= lumaScale;
    }

    return rgb;
}

// v1.5.0 Channel Mixer - RGB matrix transformation for highlight recovery
float3 applyChannelMixer(float3 rgb,
                        float redOutGreenIn, float redOutBlueIn, float greenOutRedIn,
                        float greenOutBlueIn, float blueOutRedIn, float blueOutGreenIn) {
    float3 newRgb;
    newRgb.r = rgb.r * 1.0f + rgb.g * redOutGreenIn + rgb.b * redOutBlueIn;
    newRgb.g = rgb.r * greenOutRedIn + rgb.g * 1.0f + rgb.b * greenOutBlueIn;
    newRgb.b = rgb.r * blueOutRedIn + rgb.g * blueOutGreenIn + rgb.b * 1.0f;
    return newRgb;
}

// Channel mixing operations
float3 applyChannelMixing(float3 rgb, 
                         int redDarkenWith, int redLightenWith,
                         int greenDarkenWith, int greenLightenWith,
                         int blueDarkenWith, int blueLightenWith) {
    // Red channel mixing
    if (redDarkenWith == 1) rgb.r = min(rgb.r, rgb.g); // With Green
    else if (redDarkenWith == 2) rgb.r = min(rgb.r, rgb.b); // With Blue
    
    if (redLightenWith == 1) rgb.r = max(rgb.r, rgb.g); // With Green
    else if (redLightenWith == 2) rgb.r = max(rgb.r, rgb.b); // With Blue
    
    // Green channel mixing
    if (greenDarkenWith == 1) rgb.g = min(rgb.g, rgb.r); // With Red
    else if (greenDarkenWith == 2) rgb.g = min(rgb.g, rgb.b); // With Blue
    
    if (greenLightenWith == 1) rgb.g = max(rgb.g, rgb.r); // With Red
    else if (greenLightenWith == 2) rgb.g = max(rgb.g, rgb.b); // With Blue
    
    // Blue channel mixing  
    if (blueDarkenWith == 1) rgb.b = min(rgb.b, rgb.r); // With Red
    else if (blueDarkenWith == 2) rgb.b = min(rgb.b, rgb.g); // With Green
    
    if (blueLightenWith == 1) rgb.b = max(rgb.b, rgb.r); // With Red
    else if (blueLightenWith == 2) rgb.b = max(rgb.b, rgb.g); // With Green
    
    return rgb;
}

// Channel replacement operations
float3 applyChannelReplacement(float3 rgb, 
                              int copyRedSource, int copyGreenSource, int copyBlueSource) {
    // Replace Red
    if (copyRedSource == 1) rgb.r = rgb.g; // With Green
    else if (copyRedSource == 2) rgb.r = rgb.b; // With Blue
    
    // Replace Green
    if (copyGreenSource == 1) rgb.g = rgb.r; // With Red
    else if (copyGreenSource == 2) rgb.g = rgb.b; // With Blue
    
    // Replace Blue
    if (copyBlueSource == 1) rgb.b = rgb.r; // With Red
    else if (copyBlueSource == 2) rgb.b = rgb.g; // With Green
    
    return rgb;
}

// Channel removal for analysis
float3 applyChannelRemoval(float3 rgb, int channelRemovalMode) {
    if (channelRemovalMode == 1) rgb.r = 0.0f; // Remove Red
    else if (channelRemovalMode == 2) rgb.g = 0.0f; // Remove Green
    else if (channelRemovalMode == 3) rgb.b = 0.0f; // Remove Blue
    else if (channelRemovalMode == 4) rgb = float3(0.0f); // Remove All
    
    return rgb;
}

// Linear to Cineon Log conversion - exact match from CPU implementation
float linearToCineon(float linear) {
    if (linear <= 0.0f) return 0.0f;
    float mapped = (1023.0f * (0.30102999566f * log10(linear * 0.9f) + 0.66666666667f)) / 1023.0f;
    return max(0.0f, min(mapped, 1.0f));
}

float3 linearToCineonRGB(float3 linear) {
    return float3(linearToCineon(linear.r), 
                  linearToCineon(linear.g), 
                  linearToCineon(linear.b));
}

// Apply film stock presets (from v1.4.0 DCTL) - exact match from CPU implementation
void applyPreset(int preset, thread FadedBalancerParams& params) {
    if (preset == 0) return; // None
    
    // Apply preset definitions from v1.4.0 DCTL - exact implementation
    switch (preset) {
        case 1: // Red Compress Mid
            params.globalOffset = 0.090f; params.globalShadows = 0.0f; 
            params.globalMidtones = 1.0f; params.globalHighlights = 0.920f;
            params.redOffset = 0.0f; params.redShadows = 0.0f;
            params.redMidtones = 0.437f; params.redHighlights = 1.426f;
            params.greenOffset = 0.0f; params.greenShadows = 0.0f;
            params.greenMidtones = 1.0f; params.greenHighlights = 1.0f;
            params.blueOffset = 0.0f; params.blueShadows = 0.0f;
            params.blueMidtones = 1.0f; params.blueHighlights = 1.0f;
            params.blueDarkenWith = 2; // BDW_GREEN
            break;
            
        case 2: // Balanced Aggregate
            params.globalOffset = 0.035f; params.globalShadows = 0.0f;
            params.globalMidtones = 1.0f; params.globalHighlights = 1.0f;
            params.redOffset = 0.0f; params.redShadows = 0.0f;
            params.redMidtones = 0.325f; params.redHighlights = 1.269f;
            params.greenOffset = 0.0f; params.greenShadows = 0.0f;
            params.greenMidtones = 1.0f; params.greenHighlights = 1.0f;
            params.blueOffset = 0.0f; params.blueShadows = 0.0f;
            params.blueMidtones = 1.0f; params.blueHighlights = 1.0f;
            params.blueDarkenWith = 2; // BDW_GREEN
            break;
            
        case 3: // Red Compress Hi Lift
            params.globalOffset = 0.043f; params.globalShadows = 0.0f;
            params.globalMidtones = 1.0f; params.globalHighlights = 1.112f;
            params.redOffset = 0.0f; params.redShadows = 0.0f;
            params.redMidtones = 0.212f; params.redHighlights = 1.269f;
            params.greenOffset = 0.0f; params.greenShadows = 0.0f;
            params.greenMidtones = 1.0f; params.greenHighlights = 1.0f;
            params.blueOffset = 0.0f; params.blueShadows = 0.0f;
            params.blueMidtones = 1.0f; params.blueHighlights = 1.0f;
            params.blueDarkenWith = 2; // BDW_GREEN
            break;
            
        case 4: // Red Comp Blue Tweak
            params.globalOffset = 0.0f; params.globalShadows = 0.0f;
            params.globalMidtones = 1.0f; params.globalHighlights = 1.089f;
            params.redOffset = 0.0f; params.redShadows = 0.0f;
            params.redMidtones = 0.280f; params.redHighlights = 1.224f;
            params.greenOffset = 0.0f; params.greenShadows = 0.0f;
            params.greenMidtones = 1.0f; params.greenHighlights = 1.0f;
            params.blueOffset = 0.0f; params.blueShadows = -0.050f;
            params.blueMidtones = 1.0f; params.blueHighlights = 1.0f;
            break;
            
        case 5: // Heavy Red Crush
            params.globalOffset = 0.074f; params.globalShadows = 0.0f;
            params.globalMidtones = 1.0f; params.globalHighlights = 0.887f;
            params.redOffset = -0.229f; params.redShadows = -0.500f;
            params.redMidtones = 1.471f; params.redHighlights = 3.000f;
            params.greenOffset = 0.0f; params.greenShadows = 0.0f;
            params.greenMidtones = 1.0f; params.greenHighlights = 0.954f;
            params.blueOffset = 0.0f; params.blueShadows = 0.0f;
            params.blueMidtones = 1.0f; params.blueHighlights = 1.0f;
            params.blueDarkenWith = 2; // BDW_GREEN
            break;
            
        case 6: // Mild Corrective
            params.globalOffset = 0.097f; params.globalShadows = 0.0f;
            params.globalMidtones = 1.0f; params.globalHighlights = 0.842f;
            params.redOffset = 0.0f; params.redShadows = 0.0f;
            params.redMidtones = 0.325f; params.redHighlights = 1.0f;
            params.greenOffset = 0.0f; params.greenShadows = 0.0f;
            params.greenMidtones = 1.0f; params.greenHighlights = 1.0f;
            params.blueOffset = 0.0f; params.blueShadows = 0.0f;
            params.blueMidtones = 1.0f; params.blueHighlights = 1.067f;
            params.blueDarkenWith = 2; // BDW_GREEN
            break;
            
        case 7: // Neutral Red Mid Tweak
            params.globalOffset = -0.043f; params.globalShadows = 0.0f;
            params.globalMidtones = 1.0f; params.globalHighlights = 1.0f;
            params.redOffset = 0.0f; params.redShadows = 0.0f;
            params.redMidtones = 0.617f; params.redHighlights = 1.224f;
            params.greenOffset = 0.0f; params.greenShadows = 0.0f;
            params.greenMidtones = 1.0f; params.greenHighlights = 1.0f;
            params.blueOffset = 0.0f; params.blueShadows = 0.0f;
            params.blueMidtones = 1.0f; params.blueHighlights = 1.0f;
            break;
            
        case 8: // Strong Red Compress
            params.globalOffset = 0.120f; params.globalShadows = 0.0f;
            params.globalMidtones = 1.0f; params.globalHighlights = 0.864f;
            params.redOffset = 0.0f; params.redShadows = 0.004f;
            params.redMidtones = 0.235f; params.redHighlights = 1.426f;
            params.greenOffset = 0.0f; params.greenShadows = 0.0f;
            params.greenMidtones = 1.0f; params.greenHighlights = 1.0f;
            params.blueOffset = 0.0f; params.blueShadows = 0.0f;
            params.blueMidtones = 1.0f; params.blueHighlights = 1.0f;
            params.blueDarkenWith = 2; // BDW_GREEN
            break;
            
        case 9: // Neg Offset Blue Cut
            params.globalOffset = -0.167f; params.globalShadows = 0.0f;
            params.globalMidtones = 1.0f; params.globalHighlights = 1.067f;
            params.redOffset = 0.0f; params.redShadows = 0.0f;
            params.redMidtones = 0.235f; params.redHighlights = 1.629f;
            params.greenOffset = 0.0f; params.greenShadows = 0.0f;
            params.greenMidtones = 1.0f; params.greenHighlights = 1.0f;
            params.blueOffset = 0.0f; params.blueShadows = -0.260f;
            params.blueMidtones = 1.0f; params.blueHighlights = 1.179f;
            params.blueDarkenWith = 2; // BDW_GREEN
            break;
            
        case 10: // Highlight Lift Blue Shadow
            params.globalOffset = 0.035f; params.globalShadows = 0.0f;
            params.globalMidtones = 1.0f; params.globalHighlights = 1.200f;
            params.redOffset = 0.0f; params.redShadows = 0.0f;
            params.redMidtones = 1.0f; params.redHighlights = 1.0f;
            params.greenOffset = 0.0f; params.greenShadows = 0.0f;
            params.greenMidtones = 1.0f; params.greenHighlights = 1.0f;
            params.blueOffset = 0.0f; params.blueShadows = -0.080f;
            params.blueMidtones = 1.0f; params.blueHighlights = 1.060f;
            params.blueDarkenWith = 2; // BDW_GREEN
            break;
    }
}

// Main Metal kernel
kernel void fadedBalancerMetal(texture2d<float, access::read> srcTexture [[texture(0)]],
                              texture2d<float, access::write> dstTexture [[texture(1)]],
                              constant FadedBalancerParams& params [[buffer(0)]],
                              uint2 gid [[thread_position_in_grid]]) {
    
    if (gid.x >= srcTexture.get_width() || gid.y >= srcTexture.get_height()) {
        return;
    }
    
    // Read input pixel
    float4 srcPixel = srcTexture.read(gid);
    float3 rgb = srcPixel.rgb;
    
    // Apply preset (non-destructive local modification)
    FadedBalancerParams localParams = params;
    applyPreset(localParams.preset, localParams);
    
    // Store original luminance for optional preservation - use Rec.709 weights
    float preChannelLuma = rgb.r * 0.2126f + rgb.g * 0.7152f + rgb.b * 0.0722f;
    
    // === v1.5.0 PROCESSING PIPELINE ===
    
    // 1. Global adjustments
    float3 globalOffset = float3(localParams.globalOffset);
    float3 globalShadows = float3(localParams.globalShadows);
    float3 globalMidtones = float3(localParams.globalMidtones);
    float3 globalHighlights = float3(localParams.globalHighlights);
    
    rgb = applyLGGO(rgb, globalOffset, globalShadows, globalMidtones, globalHighlights);
    
    // 2. Fade correction
    rgb = applyFadeCorrection(rgb, localParams.fadeCorrection);
    
    // 3. Per-channel processing
    rgb = applyLGGO(rgb, 
                   float3(localParams.redOffset, localParams.greenOffset, localParams.blueOffset),
                   float3(localParams.redShadows, localParams.greenShadows, localParams.blueShadows),
                   float3(localParams.redMidtones, localParams.greenMidtones, localParams.blueMidtones),
                   float3(localParams.redHighlights, localParams.greenHighlights, localParams.blueHighlights));
    
    // 4. Luminance preservation (optional) - exact match from CPU
    if (localParams.preserveLuminance) {
        float postChannelLuma = rgb.r * 0.2126f + rgb.g * 0.7152f + rgb.b * 0.0722f;
        if (postChannelLuma > 1e-9f) {
            float lumaScale = preChannelLuma / postChannelLuma;
            rgb *= lumaScale;
        }
    }

    // 5. Channel Mixer - v1.5.0 RGB matrix transformation for highlight recovery
    rgb = applyChannelMixer(rgb,
                           params.redOutGreenIn, params.redOutBlueIn, params.greenOutRedIn,
                           params.greenOutBlueIn, params.blueOutRedIn, params.blueOutGreenIn);

    // 6. Channel mixing (using local preset modified blueDarkenWith)
    int blueDarkenWith_l = params.blueDarkenWith; // Keep original for non-preset changes
    if (localParams.preset >= 1 && localParams.preset <= 10) {
        blueDarkenWith_l = localParams.blueDarkenWith; // Use preset-modified value
    }
    
    rgb = applyChannelMixing(rgb, 
                           params.redDarkenWith, params.redLightenWith,
                           params.greenDarkenWith, params.greenLightenWith,
                           blueDarkenWith_l, params.blueLightenWith);
    
    // 7. Channel replacement
    rgb = applyChannelReplacement(rgb, 
                                localParams.copyRedSource, localParams.copyGreenSource, localParams.copyBlueSource);
    
    // 8. Channel removal
    rgb = applyChannelRemoval(rgb, localParams.channelRemovalMode);
    
    // 9. Optional Cineon log output
    if (localParams.outputToCineon) {
        rgb = linearToCineonRGB(rgb);
    }
    
    // 9. Apply gain
    rgb *= localParams.gain;
    
    // Clamp to valid range (match CPU implementation)
    rgb = clamp(rgb, 0.0f, 4.0f);
    
    // Write output
    dstTexture.write(float4(rgb, srcPixel.a), gid);
}

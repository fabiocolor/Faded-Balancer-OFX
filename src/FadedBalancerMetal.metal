//
//  FadedBalancerMetal.metal
//  Metal shader implementation for FadedBalancer Pro
//
//  Based on FadedBalancerOFXv1.4.0.dctl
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
    
    // Apply midtones (gamma)
    rgb.r = safe_pow(rgb.r, 1.0f / max(midtones.r, 1e-6f));
    rgb.g = safe_pow(rgb.g, 1.0f / max(midtones.g, 1e-6f));
    rgb.b = safe_pow(rgb.b, 1.0f / max(midtones.b, 1e-6f));
    
    // Apply highlights (gain)
    rgb *= highlights;
    
    return rgb;
}

// Fade correction algorithm
float3 applyFadeCorrection(float3 rgb, float fadeCorrection) {
    if (fadeCorrection <= 0.0f) return rgb;
    
    // Gentle contrast curve for faded film
    float contrastAmount = fadeCorrection * 0.3f;
    rgb = (rgb - 0.5f) * (1.0f + contrastAmount) + 0.5f;
    
    // Saturation restoration
    float luma = dot(rgb, float3(0.299f, 0.587f, 0.114f));
    rgb = mix(float3(luma), rgb, 1.0f + fadeCorrection * 0.2f);
    
    return rgb;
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

// Linear to Cineon Log conversion
float linearToCineon(float linear) {
    return (log10(linear * 685.0f + 95.0f) - 1.685f) / 0.301f;
}

float3 linearToCineonRGB(float3 linear) {
    return float3(linearToCineon(linear.r), 
                  linearToCineon(linear.g), 
                  linearToCineon(linear.b));
}

// Apply film stock presets (from v1.4.0 DCTL)
void applyPreset(int preset, thread FadedBalancerParams& params) {
    if (preset == 0) return; // None
    
    // Apply preset definitions from v1.4.0 DCTL - exact implementation
    switch (preset) {
        case 1: // Red Compress Mid
            params.fadeCorrection = 0.0f;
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
            params.fadeCorrection = 0.0f;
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
            params.fadeCorrection = 0.0f;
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
            params.fadeCorrection = 0.0f;
            params.globalOffset = 0.0f; params.globalShadows = 0.0f;
            params.globalMidtones = 1.0f; params.globalHighlights = 1.089f;
            params.redOffset = 0.0f; params.redShadows = 0.0f;
            params.redMidtones = 0.280f; params.redHighlights = 1.224f;
            params.greenOffset = 0.0f; params.greenShadows = 0.0f;
            params.greenMidtones = 1.0f; params.greenHighlights = 1.0f;
            params.blueOffset = 0.0f; params.blueShadows = -0.050f;
            params.blueMidtones = 1.0f; params.blueHighlights = 1.0f;
            params.blueDarkenWith = 0; // BDW_NONE
            break;
            
        case 5: // Heavy Red Crush
            params.fadeCorrection = 0.0f;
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
            params.fadeCorrection = 0.0f;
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
            params.fadeCorrection = 0.0f;
            params.globalOffset = -0.043f; params.globalShadows = 0.0f;
            params.globalMidtones = 1.0f; params.globalHighlights = 1.0f;
            params.redOffset = 0.0f; params.redShadows = 0.0f;
            params.redMidtones = 0.617f; params.redHighlights = 1.224f;
            params.greenOffset = 0.0f; params.greenShadows = 0.0f;
            params.greenMidtones = 1.0f; params.greenHighlights = 1.0f;
            params.blueOffset = 0.0f; params.blueShadows = 0.0f;
            params.blueMidtones = 1.0f; params.blueHighlights = 1.0f;
            params.blueDarkenWith = 0; // BDW_NONE
            break;
            
        case 8: // Strong Red Compress
            params.fadeCorrection = 0.0f;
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
            params.fadeCorrection = 0.0f;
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
            params.fadeCorrection = 0.0f;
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
    
    // Store original luminance for optional preservation
    float originalLuma = dot(rgb, float3(0.299f, 0.587f, 0.114f));
    
    // === v1.4.0 PROCESSING PIPELINE ===
    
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
    
    // 4. Luminance preservation (optional)
    if (localParams.preserveLuminance) {
        float newLuma = dot(rgb, float3(0.299f, 0.587f, 0.114f));
        if (newLuma > 1e-6f) {
            rgb *= (originalLuma / newLuma);
        }
    }
    
    // 5. Channel mixing
    rgb = applyChannelMixing(rgb, 
                           localParams.redDarkenWith, localParams.redLightenWith,
                           localParams.greenDarkenWith, localParams.greenLightenWith,
                           localParams.blueDarkenWith, localParams.blueLightenWith);
    
    // 6. Channel replacement
    rgb = applyChannelReplacement(rgb, 
                                localParams.copyRedSource, localParams.copyGreenSource, localParams.copyBlueSource);
    
    // 7. Channel removal
    rgb = applyChannelRemoval(rgb, localParams.channelRemovalMode);
    
    // 8. Optional Cineon log output
    if (localParams.outputToCineon) {
        rgb = linearToCineonRGB(rgb);
    }
    
    // 9. Apply gain
    rgb *= localParams.gain;
    
    // Clamp to valid range
    rgb = clamp(rgb, 0.0f, 1.0f);
    
    // Write output
    dstTexture.write(float4(rgb, srcPixel.a), gid);
}

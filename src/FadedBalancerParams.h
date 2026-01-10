/*
 * FadedBalancerParams.h
 * Shared parameter definitions for FadedBalancer PRO
 * Copyright (c) 2024 Fabio Color. All rights reserved.
 *
 * This header ensures parameter consistency across all implementations:
 * - CPU, CUDA, OpenCL, Metal, and Unified versions
 * - All platforms: Windows, Linux, macOS
 */

#ifndef FADED_BALANCER_PARAMS_H
#define FADED_BALANCER_PARAMS_H

#include "ofxsImageEffect.h"

////////////////////////////////////////////////////////////////////////////////
// PLUGIN METADATA
////////////////////////////////////////////////////////////////////////////////

#define kPluginGrouping "Fabio Color/Faded Balancer"
#define kPluginVersionMajor 1
#define kPluginVersionMinor 6

#define kSupportsTiles false
#define kSupportsMultiResolution true
#define kSupportsMultipleClipPARs false

////////////////////////////////////////////////////////////////////////////////
// PARAMETER STRUCT (for GPU kernels)
////////////////////////////////////////////////////////////////////////////////

// This struct is used for passing parameters to GPU kernels
// Must match exactly across all GPU implementations
struct FadedBalancerParams {
    float fadeCorrection;

    // Global LGGO (Lift, Gamma, Gain, Offset)
    float globalOffset, globalShadows, globalMidtones, globalHighlights;

    // Per-channel LGGO
    float redOffset, redShadows, redMidtones, redHighlights;
    float greenOffset, greenShadows, greenMidtones, greenHighlights;
    float blueOffset, blueShadows, blueMidtones, blueHighlights;

    // Preset system
    int preset;
    bool preserveLuminance;

    // Channel mixing (v1.5.0)
    float redOutGreenIn, redOutBlueIn;
    float greenOutRedIn, greenOutBlueIn;
    float blueOutRedIn, blueOutGreenIn;

    // Channel operations
    int redDarkenWith, redLightenWith;
    int greenDarkenWith, greenLightenWith;
    int blueDarkenWith, blueLightenWith;

    // Channel replacement
    int copyRedSource, copyGreenSource, copyBlueSource;

    // Analysis tools
    int channelRemovalMode;
    int channelIsolation;

    // Advanced mixing (v1.6.0)
    float mixingShadowsStrength;
    float mixingHighlightsStrength;
    float donorLuminanceAdjust;

    // Output options
    bool outputToCineon;
    float gain;
};

////////////////////////////////////////////////////////////////////////////////
// PARAMETER NAME CONSTANTS
////////////////////////////////////////////////////////////////////////////////

// Main controls
#define kParamFadeCorrection "fadeCorrection"
#define kParamFadeCorrectionLabel "Fade Correction"
#define kParamFadeCorrectionHint "Strength of fade correction (0.0 to 1.0)"

#define kParamMixingShadowsStrength "mixingShadowsStrength"
#define kParamMixingShadowsStrengthLabel "Mixing Shadows Strength"
#define kParamMixingShadowsStrengthHint "Strength of channel mixing in shadow areas (0.0 to 1.0)"

#define kParamMixingHighlightsStrength "mixingHighlightsStrength"
#define kParamMixingHighlightsStrengthLabel "Mixing Highlights Strength"
#define kParamMixingHighlightsStrengthHint "Strength of channel mixing in highlight areas (0.0 to 1.0)"

#define kParamDonorLuminanceAdjust "donorLuminanceAdjust"
#define kParamDonorLuminanceAdjustLabel "Donor Luminance Adjust"
#define kParamDonorLuminanceAdjustHint "Adjust luminance of donor channels for mixing"

// Global LGGO
#define kParamGlobalOffset "globalOffset"
#define kParamGlobalOffsetLabel "Global Offset (Lift)"
#define kParamGlobalOffsetHint "Global offset applied to all channels"

#define kParamGlobalShadows "globalShadows"
#define kParamGlobalShadowsLabel "Global Shadows"
#define kParamGlobalShadowsHint "Global shadows adjustment"

#define kParamGlobalMidtones "globalMidtones"
#define kParamGlobalMidtonesLabel "Global Midtones (Gamma)"
#define kParamGlobalMidtonesHint "Global midtones adjustment"

#define kParamGlobalHighlights "globalHighlights"
#define kParamGlobalHighlightsLabel "Global Highlights (Gain)"
#define kParamGlobalHighlightsHint "Global highlights adjustment"

// Red channel LGGO
#define kParamRedOffset "redOffset"
#define kParamRedOffsetLabel "Red Offset (Lift)"
#define kParamRedOffsetHint "Red channel offset"

#define kParamRedShadows "redShadows"
#define kParamRedShadowsLabel "Red Shadows"
#define kParamRedShadowsHint "Red channel shadows"

#define kParamRedMidtones "redMidtones"
#define kParamRedMidtonesLabel "Red Midtones (Gamma)"
#define kParamRedMidtonesHint "Red channel midtones"

#define kParamRedHighlights "redHighlights"
#define kParamRedHighlightsLabel "Red Highlights (Gain)"
#define kParamRedHighlightsHint "Red channel highlights"

// Green channel LGGO
#define kParamGreenOffset "greenOffset"
#define kParamGreenOffsetLabel "Green Offset (Lift)"
#define kParamGreenOffsetHint "Green channel offset"

#define kParamGreenShadows "greenShadows"
#define kParamGreenShadowsLabel "Green Shadows"
#define kParamGreenShadowsHint "Green channel shadows"

#define kParamGreenMidtones "greenMidtones"
#define kParamGreenMidtonesLabel "Green Midtones (Gamma)"
#define kParamGreenMidtonesHint "Green channel midtones"

#define kParamGreenHighlights "greenHighlights"
#define kParamGreenHighlightsLabel "Green Highlights (Gain)"
#define kParamGreenHighlightsHint "Green channel highlights"

// Blue channel LGGO
#define kParamBlueOffset "blueOffset"
#define kParamBlueOffsetLabel "Blue Offset (Lift)"
#define kParamBlueOffsetHint "Blue channel offset"

#define kParamBlueShadows "blueShadows"
#define kParamBlueShadowsLabel "Blue Shadows"
#define kParamBlueShadowsHint "Blue channel shadows"

#define kParamBlueMidtones "blueMidtones"
#define kParamBlueMidtonesLabel "Blue Midtones (Gamma)"
#define kParamBlueMidtonesHint "Blue channel midtones"

#define kParamBlueHighlights "blueHighlights"
#define kParamBlueHighlightsLabel "Blue Highlights (Gain)"
#define kParamBlueHighlightsHint "Blue channel highlights"

// Channel mixer
#define kParamRedOutGreenIn "redOutGreenIn"
#define kParamRedOutGreenInLabel "Red <- Green"
#define kParamRedOutGreenInHint "Mix green channel into red"

#define kParamRedOutBlueIn "redOutBlueIn"
#define kParamRedOutBlueInLabel "Red <- Blue"
#define kParamRedOutBlueInHint "Mix blue channel into red"

#define kParamGreenOutRedIn "greenOutRedIn"
#define kParamGreenOutRedInLabel "Green <- Red"
#define kParamGreenOutRedInHint "Mix red channel into green"

#define kParamGreenOutBlueIn "greenOutBlueIn"
#define kParamGreenOutBlueInLabel "Green <- Blue"
#define kParamGreenOutBlueInHint "Mix blue channel into green"

#define kParamBlueOutRedIn "blueOutRedIn"
#define kParamBlueOutRedInLabel "Blue <- Red"
#define kParamBlueOutRedInHint "Mix red channel into blue"

#define kParamBlueOutGreenIn "blueOutGreenIn"
#define kParamBlueOutGreenInLabel "Blue <- Green"
#define kParamBlueOutGreenInHint "Mix green channel into blue"

// Channel darken/lighten
#define kParamRedDarkenWith "redDarkenWith"
#define kParamRedDarkenWithLabel "Red Darken With"
#define kParamRedDarkenWithHint "Choose channel to darken red with"

#define kParamRedLightenWith "redLightenWith"
#define kParamRedLightenWithLabel "Red Lighten With"
#define kParamRedLightenWithHint "Choose channel to lighten red with"

#define kParamGreenDarkenWith "greenDarkenWith"
#define kParamGreenDarkenWithLabel "Green Darken With"
#define kParamGreenDarkenWithHint "Choose channel to darken green with"

#define kParamGreenLightenWith "greenLightenWith"
#define kParamGreenLightenWithLabel "Green Lighten With"
#define kParamGreenLightenWithHint "Choose channel to lighten green with"

#define kParamBlueDarkenWith "blueDarkenWith"
#define kParamBlueDarkenWithLabel "Blue Darken With"
#define kParamBlueDarkenWithHint "Choose channel to darken blue with"

#define kParamBlueLightenWith "blueLightenWith"
#define kParamBlueLightenWithLabel "Blue Lighten With"
#define kParamBlueLightenWithHint "Choose channel to lighten blue with"

// Channel replacement
#define kParamCopyRedSource "copyRedSource"
#define kParamCopyRedSourceLabel "Copy Red From"
#define kParamCopyRedSourceHint "Replace red channel with another channel"

#define kParamCopyGreenSource "copyGreenSource"
#define kParamCopyGreenSourceLabel "Copy Green From"
#define kParamCopyGreenSourceHint "Replace green channel with another channel"

#define kParamCopyBlueSource "copyBlueSource"
#define kParamCopyBlueSourceLabel "Copy Blue From"
#define kParamCopyBlueSourceHint "Replace blue channel with another channel"

// Analysis tools
#define kParamChannelRemoval "channelRemoval"
#define kParamChannelRemovalLabel "Channel Removal"
#define kParamChannelRemovalHint "Remove specific channels for analysis"

#define kParamChannelIsolation "channelIsolation"
#define kParamChannelIsolationLabel "Channel Isolation"
#define kParamChannelIsolationHint "Isolate a single channel for preview"

// Preset system
#define kParamPreset "preset"
#define kParamPresetLabel "Preset"
#define kParamPresetHint "Select a film restoration preset"

#define kParamPreserveLuminance "preserveLuminance"
#define kParamPreserveLuminanceLabel "Preserve Luminance"
#define kParamPreserveLuminanceHint "Maintain original luminance during color correction"

// Output options
#define kParamOutputToCineon "outputToCineon"
#define kParamOutputToCineonLabel "Output to Cineon Log"
#define kParamOutputToCineonHint "Convert output to Cineon log encoding"

#define kParamGain "gain"
#define kParamGainLabel "Gain"
#define kParamGainHint "Final output gain adjustment"

// Template system
#define kParamSaveTemplate "saveTemplate"
#define kParamSaveTemplateLabel "Save Template"
#define kParamSaveTemplateHint "Save current settings as a template"

#define kParamTemplateName "templateName"
#define kParamTemplateNameLabel "Template Name"
#define kParamTemplateNameHint "Enter a name for the template"

#define kParamTemplateDescription "templateDescription"
#define kParamTemplateDescriptionLabel "Template Description"
#define kParamTemplateDescriptionHint "Enter a description for the template"

#define kParamLoadTemplate "loadTemplate"
#define kParamLoadTemplateLabel "Load Template"
#define kParamLoadTemplateHint "Select a template to load"

#define kParamRefreshTemplates "refreshTemplates"
#define kParamRefreshTemplatesLabel "Refresh Template List"
#define kParamRefreshTemplatesHint "Refresh the list of available templates"

////////////////////////////////////////////////////////////////////////////////
// CHOICE PARAMETER OPTIONS
////////////////////////////////////////////////////////////////////////////////

// Channel selection options (0 = None, 1 = Red, 2 = Green, 3 = Blue)
#define kChannelNone 0
#define kChannelRed 1
#define kChannelGreen 2
#define kChannelBlue 3

// Channel removal options
#define kChannelRemovalNone 0
#define kChannelRemovalRed 1
#define kChannelRemovalGreen 2
#define kChannelRemovalBlue 3
#define kChannelRemovalAll 4

// Preset names
static const char* kPresetNames[] = {
    "None",
    "Red Compress Mid",
    "Balanced Aggregate",
    "Red Compress Hi Lift",
    "Red Comp Blue Tweak",
    "Heavy Red Crush",
    "Mild Corrective",
    "Neutral Red Mid Tweak",
    "Strong Red Compress",
    "Neg Offset Blue Cut",
    "Highlight Lift Blue Shadow"
};

#define kPresetCount 11

////////////////////////////////////////////////////////////////////////////////
// PARAMETER DEFAULTS
////////////////////////////////////////////////////////////////////////////////

// Main controls defaults
#define kDefaultFadeCorrection 0.0
#define kDefaultMixingShadowsStrength 0.0
#define kDefaultMixingHighlightsStrength 0.0
#define kDefaultDonorLuminanceAdjust 1.0

// Global LGGO defaults
#define kDefaultGlobalOffset 0.0
#define kDefaultGlobalShadows 0.0
#define kDefaultGlobalMidtones 1.0
#define kDefaultGlobalHighlights 1.0

// Channel LGGO defaults
#define kDefaultChannelOffset 0.0
#define kDefaultChannelShadows 0.0
#define kDefaultChannelMidtones 1.0
#define kDefaultChannelHighlights 1.0

// Channel mixer defaults
#define kDefaultChannelMix 0.0

// Channel operation defaults
#define kDefaultChannelOperation 0  // None

// Preset defaults
#define kDefaultPreset 0  // None
#define kDefaultPreserveLuminance false

// Output defaults
#define kDefaultOutputToCineon false
#define kDefaultGain 1.0

////////////////////////////////////////////////////////////////////////////////
// PARAMETER RANGES
////////////////////////////////////////////////////////////////////////////////

// Main controls ranges
#define kMinFadeCorrection 0.0
#define kMaxFadeCorrection 1.0

#define kMinMixingStrength 0.0
#define kMaxMixingStrength 1.0

#define kMinDonorLuminance 0.0
#define kMaxDonorLuminance 2.0

// LGGO ranges
#define kMinOffset -1.0
#define kMaxOffset 1.0

#define kMinShadows -1.0
#define kMaxShadows 1.0

#define kMinMidtones 0.1
#define kMaxMidtones 3.0

#define kMinHighlights 0.0
#define kMaxHighlights 3.0

// Channel mixer ranges
#define kMinChannelMix -1.0
#define kMaxChannelMix 1.0

// Gain range
#define kMinGain 0.0
#define kMaxGain 4.0

#endif // FADED_BALANCER_PARAMS_H

// Parameter definitions and helpers for FadedBalancerPro
#pragma once

#include <string>
#include <vector>

// Use OFX-provided types
#include "ofxImageEffect.h"
#include "ofxParam.h"
#include "ofxProperty.h"

namespace fbofx {

// Canonical parameter names (flat, host-friendly)
namespace Param {
// General
static constexpr const char* kEnable = "Enable";

// Fade Correction
static constexpr const char* kFadeCorrection = "FadeCorrection";

// Global (RGB triples)
static constexpr const char* kGlobalOffset = "Global.Offset";
static constexpr const char* kGlobalShadows = "Global.Shadows";
static constexpr const char* kGlobalMidtones = "Global.Midtones";
static constexpr const char* kGlobalHighlights = "Global.Highlights";

// Per-channel
static constexpr const char* kRedOffset = "Red.Offset";
static constexpr const char* kRedShadows = "Red.Shadows";
static constexpr const char* kRedMidtones = "Red.Midtones";
static constexpr const char* kRedHighlights = "Red.Highlights";

static constexpr const char* kGreenOffset = "Green.Offset";
static constexpr const char* kGreenShadows = "Green.Shadows";
static constexpr const char* kGreenMidtones = "Green.Midtones";
static constexpr const char* kGreenHighlights = "Green.Highlights";

static constexpr const char* kBlueOffset = "Blue.Offset";
static constexpr const char* kBlueShadows = "Blue.Shadows";
static constexpr const char* kBlueMidtones = "Blue.Midtones";
static constexpr const char* kBlueHighlights = "Blue.Highlights";

// Preserve Luminance
static constexpr const char* kPreserveLuma = "PreserveLuma";

// Mixer (3x3) flattened
static constexpr const char* kMixRR = "Mixer.RR";
static constexpr const char* kMixRG = "Mixer.RG";
static constexpr const char* kMixRB = "Mixer.RB";
static constexpr const char* kMixGR = "Mixer.GR";
static constexpr const char* kMixGG = "Mixer.GG";
static constexpr const char* kMixGB = "Mixer.GB";
static constexpr const char* kMixBR = "Mixer.BR";
static constexpr const char* kMixBG = "Mixer.BG";
static constexpr const char* kMixBB = "Mixer.BB";

// Mixing
static constexpr const char* kMixingMode = "Mixing.Mode";
static constexpr const char* kMixingTarget = "Mixing.Target";
static constexpr const char* kMixingSource = "Mixing.Source";

// Replace
static constexpr const char* kReplaceTarget = "Replace.Target";
static constexpr const char* kReplaceSource = "Replace.Source";

// Removal
static constexpr const char* kRemovalChannel = "Removal.Channel";

// Output
static constexpr const char* kOutputCineonLog = "Output.CineonLog";
} // namespace Param

// Define all public parameters on the effect instance
void defineParameters(OfxImageEffectHandle effect,
                      OfxImageEffectSuiteV1* effectSuite,
                      OfxParameterSuiteV1* paramSuite,
                      OfxPropertySuiteV1* propSuite);

} // namespace fbofx

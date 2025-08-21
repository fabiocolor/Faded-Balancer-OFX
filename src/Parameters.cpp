#include "Parameters.h"

#include "ofxParam.h"
#include "ofxProperty.h"

namespace fbofx {

static void defineBool(OfxParameterSuiteV1* ps, OfxPropertySuiteV1* props,
                       OfxParamSetHandle paramSet,
                       const char* name, bool def)
{
  OfxPropertySetHandle paramProps = nullptr;
  ps->paramDefine(paramSet, kOfxParamTypeBoolean, name, &paramProps);
  if (paramProps) {
    props->propSetInt(paramProps, kOfxParamPropDefault, 0, def ? 1 : 0);
  }
}

static void defineDouble(OfxParameterSuiteV1* ps, OfxPropertySuiteV1* props,
                         OfxParamSetHandle paramSet,
                         const char* name, double def, double minV, double maxV)
{
  OfxPropertySetHandle paramProps = nullptr;
  ps->paramDefine(paramSet, kOfxParamTypeDouble, name, &paramProps);
  if (paramProps) {
    props->propSetDouble(paramProps, kOfxParamPropDefault, 0, def);
    props->propSetDouble(paramProps, kOfxParamPropMin, 0, minV);
    props->propSetDouble(paramProps, kOfxParamPropMax, 0, maxV);
    props->propSetDouble(paramProps, kOfxParamPropDisplayMin, 0, minV);
    props->propSetDouble(paramProps, kOfxParamPropDisplayMax, 0, maxV);
  }
}

static void defineDouble3(OfxParameterSuiteV1* ps, OfxPropertySuiteV1* props,
                          OfxParamSetHandle paramSet,
                          const char* name, double d0, double d1, double d2,
                          double minV, double maxV)
{
  OfxPropertySetHandle paramProps = nullptr;
  ps->paramDefine(paramSet, kOfxParamTypeDouble3D, name, &paramProps);
  if (paramProps) {
    props->propSetDouble(paramProps, kOfxParamPropDefault, 0, d0);
    props->propSetDouble(paramProps, kOfxParamPropDefault, 1, d1);
    props->propSetDouble(paramProps, kOfxParamPropDefault, 2, d2);
    props->propSetDouble(paramProps, kOfxParamPropMin, 0, minV);
    props->propSetDouble(paramProps, kOfxParamPropMin, 1, minV);
    props->propSetDouble(paramProps, kOfxParamPropMin, 2, minV);
    props->propSetDouble(paramProps, kOfxParamPropMax, 0, maxV);
    props->propSetDouble(paramProps, kOfxParamPropMax, 1, maxV);
    props->propSetDouble(paramProps, kOfxParamPropMax, 2, maxV);
    props->propSetDouble(paramProps, kOfxParamPropDisplayMin, 0, minV);
    props->propSetDouble(paramProps, kOfxParamPropDisplayMin, 1, minV);
    props->propSetDouble(paramProps, kOfxParamPropDisplayMin, 2, minV);
    props->propSetDouble(paramProps, kOfxParamPropDisplayMax, 0, maxV);
    props->propSetDouble(paramProps, kOfxParamPropDisplayMax, 1, maxV);
    props->propSetDouble(paramProps, kOfxParamPropDisplayMax, 2, maxV);
  }
}

static void defineChoice(OfxParameterSuiteV1* ps, OfxPropertySuiteV1* props,
                         OfxParamSetHandle paramSet,
                         const char* name, const std::vector<std::string>& options,
                         int defIdx)
{
  OfxPropertySetHandle paramProps = nullptr;
  ps->paramDefine(paramSet, kOfxParamTypeChoice, name, &paramProps);
  if (paramProps) {
    for (int i = 0; i < (int)options.size(); ++i) {
      props->propSetString(paramProps, kOfxParamPropChoiceOption, i, options[i].c_str());
    }
    props->propSetInt(paramProps, kOfxParamPropDefault, 0, defIdx);
  }
}

void defineParameters(OfxImageEffectHandle effect,
                      OfxImageEffectSuiteV1* effectSuite,
                      OfxParameterSuiteV1* paramSuite,
                      OfxPropertySuiteV1* propSuite)
{
  using namespace Param;
  OfxParamSetHandle paramSet = nullptr;
  effectSuite->getParamSet(effect, &paramSet);

  // General
  defineBool(paramSuite, propSuite, paramSet, kEnable, true);

  // Fade Correction
  defineDouble(paramSuite, propSuite, paramSet, kFadeCorrection, 0.0, -1.0, 1.0);

  // Global
  defineDouble3(paramSuite, propSuite, paramSet, kGlobalOffset, 0, 0, 0, -1.0, 1.0);
  defineDouble3(paramSuite, propSuite, paramSet, kGlobalShadows, 0, 0, 0, -1.0, 1.0);
  defineDouble3(paramSuite, propSuite, paramSet, kGlobalMidtones, 0, 0, 0, -1.0, 1.0);
  defineDouble3(paramSuite, propSuite, paramSet, kGlobalHighlights, 0, 0, 0, -1.0, 1.0);

  // Per-channel
  defineDouble(paramSuite, propSuite, paramSet, kRedOffset, 0.0, -1.0, 1.0);
  defineDouble(paramSuite, propSuite, paramSet, kRedShadows, 0.0, -1.0, 1.0);
  defineDouble(paramSuite, propSuite, paramSet, kRedMidtones, 0.0, -1.0, 1.0);
  defineDouble(paramSuite, propSuite, paramSet, kRedHighlights, 0.0, -1.0, 1.0);

  defineDouble(paramSuite, propSuite, paramSet, kGreenOffset, 0.0, -1.0, 1.0);
  defineDouble(paramSuite, propSuite, paramSet, kGreenShadows, 0.0, -1.0, 1.0);
  defineDouble(paramSuite, propSuite, paramSet, kGreenMidtones, 0.0, -1.0, 1.0);
  defineDouble(paramSuite, propSuite, paramSet, kGreenHighlights, 0.0, -1.0, 1.0);

  defineDouble(paramSuite, propSuite, paramSet, kBlueOffset, 0.0, -1.0, 1.0);
  defineDouble(paramSuite, propSuite, paramSet, kBlueShadows, 0.0, -1.0, 1.0);
  defineDouble(paramSuite, propSuite, paramSet, kBlueMidtones, 0.0, -1.0, 1.0);
  defineDouble(paramSuite, propSuite, paramSet, kBlueHighlights, 0.0, -1.0, 1.0);

  // Preserve Luminance
  defineBool(paramSuite, propSuite, paramSet, kPreserveLuma, false);

  // Channel Mixer 3x3 defaults to identity
  defineDouble(paramSuite, propSuite, paramSet, kMixRR, 1.0, -10.0, 10.0);
  defineDouble(paramSuite, propSuite, paramSet, kMixRG, 0.0, -10.0, 10.0);
  defineDouble(paramSuite, propSuite, paramSet, kMixRB, 0.0, -10.0, 10.0);
  defineDouble(paramSuite, propSuite, paramSet, kMixGR, 0.0, -10.0, 10.0);
  defineDouble(paramSuite, propSuite, paramSet, kMixGG, 1.0, -10.0, 10.0);
  defineDouble(paramSuite, propSuite, paramSet, kMixGB, 0.0, -10.0, 10.0);
  defineDouble(paramSuite, propSuite, paramSet, kMixBR, 0.0, -10.0, 10.0);
  defineDouble(paramSuite, propSuite, paramSet, kMixBG, 0.0, -10.0, 10.0);
  defineDouble(paramSuite, propSuite, paramSet, kMixBB, 1.0, -10.0, 10.0);

  // Mixing/Replace/Removal choices
  defineChoice(paramSuite, propSuite, paramSet, kMixingMode, {"None","Darken","Lighten"}, 0);
  defineChoice(paramSuite, propSuite, paramSet, kMixingTarget, {"R","G","B"}, 0);
  defineChoice(paramSuite, propSuite, paramSet, kMixingSource, {"R","G","B"}, 1);

  defineChoice(paramSuite, propSuite, paramSet, kReplaceTarget, {"None","R","G","B"}, 0);
  defineChoice(paramSuite, propSuite, paramSet, kReplaceSource, {"R","G","B"}, 1);

  defineChoice(paramSuite, propSuite, paramSet, kRemovalChannel, {"None","R","G","B","RG","RB","GB","RGB"}, 0);

  // Output
  defineBool(paramSuite, propSuite, paramSet, kOutputCineonLog, false);
}

} // namespace fbofx

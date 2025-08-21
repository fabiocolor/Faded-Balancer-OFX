// Minimal OFX test plugin for DaVinci Resolve visibility testing
// This is a simplified version to test basic plugin recognition

#include "ofxImageEffect.h"
#include "ofxCore.h"
#include "ofxProperty.h"
#include <cstring>
#include "ofxParam.h"

static OfxHost* gHost = nullptr;
static OfxPropertySuiteV1* gPropSuite = nullptr;
static OfxImageEffectSuiteV1* gEffectSuite = nullptr;
static OfxParameterSuiteV1* gParamSuite = nullptr;

static const char* kPluginID = "com.fabiocolor.TestMinimal";
static const char* kPluginLabel = "Test Minimal";

static void setHostFunc(OfxHost* host) { gHost = host; }

static OfxStatus onDescribe(OfxImageEffectHandle effect)
{
  OfxPropertySetHandle effectProps = nullptr;
  gEffectSuite->getPropertySet(effect, &effectProps);

  gPropSuite->propSetString(effectProps, kOfxPropLabel, 0, kPluginLabel);
  gPropSuite->propSetString(effectProps, kOfxImageEffectPluginPropGrouping, 0, "Test");
  gPropSuite->propSetString(effectProps, kOfxImageEffectPropSupportedContexts, 0, kOfxImageEffectContextFilter);
  
  // Support common pixel depths
  gPropSuite->propSetString(effectProps, kOfxImageEffectPropSupportedPixelDepths, 0, kOfxBitDepthFloat);
  gPropSuite->propSetString(effectProps, kOfxImageEffectPropSupportedPixelDepths, 1, kOfxBitDepthShort);
  gPropSuite->propSetString(effectProps, kOfxImageEffectPropSupportedPixelDepths, 2, kOfxBitDepthByte);
  
  gPropSuite->propSetInt(effectProps, kOfxImageEffectPropSupportsTiles, 0, 1);
  gPropSuite->propSetString(effectProps, kOfxImageEffectPluginRenderThreadSafety, 0, kOfxImageEffectRenderFullySafe);

  return kOfxStatOK;
}

static OfxStatus onDescribeInContext(OfxImageEffectHandle effect)
{
  // Define clips
  OfxPropertySetHandle srcClipProps = nullptr;
  gEffectSuite->clipDefine(effect, "Source", &srcClipProps);
  if (srcClipProps) {
    gPropSuite->propSetString(srcClipProps, kOfxImageEffectPropSupportedComponents, 0, kOfxImageComponentRGBA);
    gPropSuite->propSetString(srcClipProps, kOfxImageEffectPropSupportedComponents, 1, kOfxImageComponentRGB);
  }

  OfxPropertySetHandle dstClipProps = nullptr;
  gEffectSuite->clipDefine(effect, "Output", &dstClipProps);
  if (dstClipProps) {
    gPropSuite->propSetString(dstClipProps, kOfxImageEffectPropSupportedComponents, 0, kOfxImageComponentRGBA);
    gPropSuite->propSetString(dstClipProps, kOfxImageEffectPropSupportedComponents, 1, kOfxImageComponentRGB);
  }

  // Single test parameter
  OfxParamSetHandle paramSet = nullptr;
  gEffectSuite->getParamSet(effect, &paramSet);
  
  OfxPropertySetHandle paramProps = nullptr;
  gParamSuite->paramDefine(paramSet, kOfxParamTypeDouble, "testParam", &paramProps);
  if (paramProps) {
    gPropSuite->propSetString(paramProps, kOfxPropLabel, 0, "Test Parameter");
    gPropSuite->propSetDouble(paramProps, kOfxParamPropDefault, 0, 0.0);
    gPropSuite->propSetDouble(paramProps, kOfxParamPropMin, 0, -1.0);
    gPropSuite->propSetDouble(paramProps, kOfxParamPropMax, 0, 1.0);
  }

  return kOfxStatOK;
}

static OfxStatus onRender(OfxImageEffectHandle instance, OfxPropertySetHandle inArgs)
{
  // Simple pass-through render for testing
  return kOfxStatOK;
}

static OfxStatus pluginMain(const char* action, const void* handle, OfxPropertySetHandle inArgs, OfxPropertySetHandle outArgs)
{
  if (std::strcmp(action, kOfxActionLoad) == 0) {
    if (!gHost) return kOfxStatFailed;
    gPropSuite = (OfxPropertySuiteV1*)gHost->fetchSuite(gHost->host, kOfxPropertySuite, 1);
    gEffectSuite = (OfxImageEffectSuiteV1*)gHost->fetchSuite(gHost->host, kOfxImageEffectSuite, 1);
    gParamSuite = (OfxParameterSuiteV1*)gHost->fetchSuite(gHost->host, kOfxParameterSuite, 1);
    return kOfxStatOK;
  }
  if (std::strcmp(action, kOfxActionDescribe) == 0) return onDescribe((OfxImageEffectHandle)handle);
  if (std::strcmp(action, kOfxImageEffectActionDescribeInContext) == 0) return onDescribeInContext((OfxImageEffectHandle)handle);
  if (std::strcmp(action, kOfxImageEffectActionRender) == 0) return onRender((OfxImageEffectHandle)handle, inArgs);
  return kOfxStatReplyDefault;
}

extern "C" {

__attribute__((visibility("default"))) int OfxGetNumberOfPlugins(void) { return 1; }

__attribute__((visibility("default"))) OfxPlugin* OfxGetPlugin(int nth)
{
  static OfxPlugin plugin = { kOfxImageEffectPluginApi, 1, kPluginID, 1, 0, setHostFunc, pluginMain };
  return nth == 0 ? &plugin : nullptr;
}

__attribute__((visibility("default"))) OfxStatus OfxSetHost(const OfxHost* host) 
{ 
  setHostFunc(const_cast<OfxHost*>(host)); 
  return kOfxStatOK; 
}
}

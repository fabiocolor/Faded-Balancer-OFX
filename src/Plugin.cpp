#include "ofxImageEffect.h"
#include "ofxProperty.h"
#include "ofxParam.h"
#include "ofxMessage.h"
#include "ofxMultiThread.h"

#include <cstring>

#include "Parameters.h"
#include "Processor.h"

// Global suite pointers
static OfxHost* gHost = nullptr;
static OfxPropertySuiteV1* gPropSuite = nullptr;
static OfxImageEffectSuiteV1* gEffectSuite = nullptr;
static OfxParameterSuiteV1* gParamSuite = nullptr;
static OfxMessageSuiteV1* gMessageSuite = nullptr;
static OfxMultiThreadSuiteV1* gThreadSuite = nullptr;

// Clip names
static const char* kClipSource = "Source";
static const char* kClipOutput = "Output";

// Plugin identifiers
static const char* kPluginID = "com.fabiocolor.FadedBalancerPro";
static const char* kPluginLabel = "Faded Balancer PRO";
static const int kPluginVersionMajor = 1;
static const int kPluginVersionMinor = 0;

// Entry point forward
static OfxStatus pluginMain(const char* action,
                            const void* handle,
                            OfxPropertySetHandle inArgs,
                            OfxPropertySetHandle outArgs);

static void setHostFunc(OfxHost* host)
{
  gHost = host;
}

// Describe plugin capabilities
static OfxStatus onDescribe(OfxImageEffectHandle effect)
{
  OfxPropertySetHandle effectProps = nullptr;
  gEffectSuite->getPropertySet(effect, &effectProps);

  // Basic labels and contexts
  gPropSuite->propSetString(effectProps, kOfxPropLabel, 0, kPluginLabel);
  gPropSuite->propSetString(effectProps, kOfxPropShortLabel, 0, kPluginLabel);
  gPropSuite->propSetString(effectProps, kOfxPropLongLabel, 0, "Faded Balancer PRO — RGB rebalance for faded film");
  // Grouping controls how hosts categorize plugins in their UI
  gPropSuite->propSetString(effectProps, kOfxImageEffectPluginPropGrouping, 0, "Fabiocolor");
  // Optional description shown by some hosts in tooltips or inspectors
  gPropSuite->propSetString(effectProps, kOfxPropPluginDescription, 0, "Faded Balancer PRO: balance faded film colors with global/per‑channel controls and optional luma preservation.");
  // Advertise only Filter context to ensure Resolve lists the effect
  gPropSuite->propSetString(effectProps, kOfxImageEffectPropSupportedContexts, 0, kOfxImageEffectContextFilter);

  // Pixel depths supported
  gPropSuite->propSetString(effectProps, kOfxImageEffectPropSupportedPixelDepths, 0, kOfxBitDepthFloat);
  // Tiles and temporal access flags
  gPropSuite->propSetInt(effectProps, kOfxImageEffectPropSupportsTiles, 0, 1);
  gPropSuite->propSetInt(effectProps, kOfxImageEffectPropTemporalClipAccess, 0, 0);

  // Plugin flags: instance safe rendering ok
  gPropSuite->propSetString(effectProps, kOfxImageEffectPluginRenderThreadSafety, 0, kOfxImageEffectRenderInstanceSafe);
  // Version
  int ver[2] = {kPluginVersionMajor, kPluginVersionMinor};
  gPropSuite->propSetIntN(effectProps, kOfxPropVersion, 2, ver);
  return kOfxStatOK;
}

// Define clips and parameters for the Filter context
static OfxStatus onDescribeInContext(OfxImageEffectHandle effect)
{
  OfxPropertySetHandle srcClipProps = nullptr;
  gEffectSuite->clipDefine(effect, kClipSource, &srcClipProps);
  if (srcClipProps) {
    // Support both RGBA and RGB components to match host pipelines
    gPropSuite->propSetString(srcClipProps, kOfxImageEffectPropSupportedComponents, 0, kOfxImageComponentRGBA);
    gPropSuite->propSetString(srcClipProps, kOfxImageEffectPropSupportedComponents, 1, kOfxImageComponentRGB);
    gPropSuite->propSetInt(srcClipProps, kOfxImageClipPropOptional, 0, 0);
  }

  OfxPropertySetHandle dstClipProps = nullptr;
  gEffectSuite->clipDefine(effect, kClipOutput, &dstClipProps);
  if (dstClipProps) {
    // Mirror component support on output
    gPropSuite->propSetString(dstClipProps, kOfxImageEffectPropSupportedComponents, 0, kOfxImageComponentRGBA);
    gPropSuite->propSetString(dstClipProps, kOfxImageEffectPropSupportedComponents, 1, kOfxImageComponentRGB);
  }

  // Define parameters according to spec
  fbofx::defineParameters(effect, gEffectSuite, gParamSuite, gPropSuite);

  return kOfxStatOK;
}

// Simple render: copy source to output for the requested window
static OfxStatus onRender(OfxImageEffectHandle instance,
                          OfxPropertySetHandle inArgs)
{
  // Get time and render window
  OfxTime time = 0.0;
  gPropSuite->propGetDouble(inArgs, kOfxPropTime, 0, &time);

  int window[4] = {0,0,0,0};
  gPropSuite->propGetIntN(inArgs, kOfxImageEffectPropRenderWindow, 4, window);

  // Get clips
  OfxImageClipHandle srcClip = nullptr;
  OfxPropertySetHandle srcClipProps = nullptr;
  gEffectSuite->clipGetHandle(instance, kClipSource, &srcClip, &srcClipProps);

  OfxImageClipHandle dstClip = nullptr;
  OfxPropertySetHandle dstClipProps = nullptr;
  gEffectSuite->clipGetHandle(instance, kClipOutput, &dstClip, &dstClipProps);

  // Fetch images; let host choose optimal region (NULL region)
  OfxPropertySetHandle srcImg = nullptr;
  OfxPropertySetHandle dstImg = nullptr;
  gEffectSuite->clipGetImage(srcClip, time, nullptr, &srcImg);
  gEffectSuite->clipGetImage(dstClip, time, nullptr, &dstImg);

  if (!srcImg || !dstImg) {
    if (srcImg) gEffectSuite->clipReleaseImage(srcImg);
    if (dstImg) gEffectSuite->clipReleaseImage(dstImg);
    return kOfxStatFailed;
  }

  // Build runtime params from OFX parameters
  fbofx::Params P;
  OfxParamSetHandle paramSet = nullptr;
  gEffectSuite->getParamSet(instance, &paramSet);
  auto getHandle = [&](const char* name){ OfxParamHandle h=nullptr; gParamSuite->paramGetHandle(paramSet, name, &h, nullptr); return h; };

  // Enable
  if (auto h = getHandle(fbofx::Param::kEnable)) { int v=1; gParamSuite->paramGetValueAtTime(h, time, &v); P.enable = (v!=0); }

  // Fade correction
  if (auto h = getHandle(fbofx::Param::kFadeCorrection)) { double v=0; gParamSuite->paramGetValueAtTime(h,time,&v); P.fade=v; }

  // Global Offset
  if (auto h = getHandle(fbofx::Param::kGlobalOffset)) { double x=0,y=0,z=0; gParamSuite->paramGetValueAtTime(h, time, &x,&y,&z); P.gOffset[0]=x; P.gOffset[1]=y; P.gOffset[2]=z; }
  if (auto h = getHandle(fbofx::Param::kGlobalShadows)) { double x=0,y=0,z=0; gParamSuite->paramGetValueAtTime(h,time,&x,&y,&z); P.gShadows[0]=x; P.gShadows[1]=y; P.gShadows[2]=z; }
  if (auto h = getHandle(fbofx::Param::kGlobalMidtones)) { double x=0,y=0,z=0; gParamSuite->paramGetValueAtTime(h,time,&x,&y,&z); P.gMidtones[0]=x; P.gMidtones[1]=y; P.gMidtones[2]=z; }
  if (auto h = getHandle(fbofx::Param::kGlobalHighlights)) { double x=0,y=0,z=0; gParamSuite->paramGetValueAtTime(h,time,&x,&y,&z); P.gHighlights[0]=x; P.gHighlights[1]=y; P.gHighlights[2]=z; }

  // Per-channel Offsets
  if (auto h = getHandle(fbofx::Param::kRedOffset))   { double v=0; gParamSuite->paramGetValueAtTime(h,time,&v); P.rOffset=v; }
  if (auto h = getHandle(fbofx::Param::kGreenOffset)) { double v=0; gParamSuite->paramGetValueAtTime(h,time,&v); P.gOffsetC=v; }
  if (auto h = getHandle(fbofx::Param::kBlueOffset))  { double v=0; gParamSuite->paramGetValueAtTime(h,time,&v); P.bOffset=v; }
  if (auto h = getHandle(fbofx::Param::kRedShadows)) { double v=0; gParamSuite->paramGetValueAtTime(h,time,&v); P.rShadows=v; }
  if (auto h = getHandle(fbofx::Param::kRedMidtones)) { double v=0; gParamSuite->paramGetValueAtTime(h,time,&v); P.rMidtones=v; }
  if (auto h = getHandle(fbofx::Param::kRedHighlights)) { double v=0; gParamSuite->paramGetValueAtTime(h,time,&v); P.rHighlights=v; }
  if (auto h = getHandle(fbofx::Param::kGreenShadows)) { double v=0; gParamSuite->paramGetValueAtTime(h,time,&v); P.gShadowsC=v; }
  if (auto h = getHandle(fbofx::Param::kGreenMidtones)) { double v=0; gParamSuite->paramGetValueAtTime(h,time,&v); P.gMidtonesC=v; }
  if (auto h = getHandle(fbofx::Param::kGreenHighlights)) { double v=0; gParamSuite->paramGetValueAtTime(h,time,&v); P.gHighlightsC=v; }
  if (auto h = getHandle(fbofx::Param::kBlueShadows)) { double v=0; gParamSuite->paramGetValueAtTime(h,time,&v); P.bShadows=v; }
  if (auto h = getHandle(fbofx::Param::kBlueMidtones)) { double v=0; gParamSuite->paramGetValueAtTime(h,time,&v); P.bMidtones=v; }
  if (auto h = getHandle(fbofx::Param::kBlueHighlights)) { double v=0; gParamSuite->paramGetValueAtTime(h,time,&v); P.bHighlights=v; }

  // Preserve Luma
  if (auto h = getHandle(fbofx::Param::kPreserveLuma)) { int v=0; gParamSuite->paramGetValueAtTime(h,time,&v); P.preserveLuma = (v!=0); }

  // Mixer 3x3
  auto getD = [&](const char* name){ if (auto h = getHandle(name)) { double v=0; gParamSuite->paramGetValueAtTime(h,time,&v); return v; } return 0.0; };
  P.m[0]=getD(fbofx::Param::kMixRR); P.m[1]=getD(fbofx::Param::kMixRG); P.m[2]=getD(fbofx::Param::kMixRB);
  P.m[3]=getD(fbofx::Param::kMixGR); P.m[4]=getD(fbofx::Param::kMixGG); P.m[5]=getD(fbofx::Param::kMixGB);
  P.m[6]=getD(fbofx::Param::kMixBR); P.m[7]=getD(fbofx::Param::kMixBG); P.m[8]=getD(fbofx::Param::kMixBB);

  // Mixing
  if (auto h = getHandle(fbofx::Param::kMixingMode))   { int v=0; gParamSuite->paramGetValueAtTime(h,time,&v); P.mixingMode = v; }
  if (auto h = getHandle(fbofx::Param::kMixingTarget)) { int v=0; gParamSuite->paramGetValueAtTime(h,time,&v); P.mixingTarget = v; }
  if (auto h = getHandle(fbofx::Param::kMixingSource)) { int v=0; gParamSuite->paramGetValueAtTime(h,time,&v); P.mixingSource = v; }

  // Replace
  if (auto h = getHandle(fbofx::Param::kReplaceTarget)) { int v=0; gParamSuite->paramGetValueAtTime(h,time,&v); P.replaceTarget = v; }
  if (auto h = getHandle(fbofx::Param::kReplaceSource)) { int v=1; gParamSuite->paramGetValueAtTime(h,time,&v); P.replaceSource = v; }

  // Removal
  if (auto h = getHandle(fbofx::Param::kRemovalChannel)) { int v=0; gParamSuite->paramGetValueAtTime(h,time,&v); P.removal = v; }

  // Output
  if (auto h = getHandle(fbofx::Param::kOutputCineonLog)) { int v=0; gParamSuite->paramGetValueAtTime(h,time,&v); P.cineonLog = (v!=0); }

  // Premult state from source clip
  char* premultStr = (char*)kOfxImagePreMultiplied; // default fallback
  if (srcClipProps) {
    gPropSuite->propGetString(srcClipProps, kOfxImageEffectPropPreMultiplication, 0, &premultStr);
  }

  // Process block
  fbofx::Processor::processRegion(gPropSuite, srcImg, dstImg, window[0], window[1], window[2], window[3], P, premultStr);

  // Release
  gEffectSuite->clipReleaseImage(srcImg);
  gEffectSuite->clipReleaseImage(dstImg);
  return kOfxStatOK;
}

// Region of definition: by default, same as source
static OfxStatus onGetRegionOfDefinition(OfxImageEffectHandle instance,
                                         OfxPropertySetHandle inArgs,
                                         OfxPropertySetHandle outArgs)
{
  OfxImageClipHandle srcClip = nullptr;
  gEffectSuite->clipGetHandle(instance, kClipSource, &srcClip, nullptr);
  if (!srcClip) return kOfxStatFailed;
  OfxTime time = 0.0;
  gPropSuite->propGetDouble(inArgs, kOfxPropTime, 0, &time);
  OfxRectD rod{0,0,0,0};
  gEffectSuite->clipGetRegionOfDefinition(srcClip, time, &rod);
  gPropSuite->propSetDoubleN(outArgs, kOfxImageEffectPropRegionOfDefinition, 4,
                             &rod.x1 /* contiguous layout matches x1,y1,x2,y2 */);
  return kOfxStatOK;
}

// Dispatch
static OfxStatus pluginMain(const char* action,
                            const void* handle,
                            OfxPropertySetHandle inArgs,
                            OfxPropertySetHandle outArgs)
{
  if (std::strcmp(action, kOfxActionLoad) == 0) {
    // Fetch suites now (safe per spec)
    if (!gHost) return kOfxStatFailed;
    gPropSuite = (OfxPropertySuiteV1*)gHost->fetchSuite(gHost->host, kOfxPropertySuite, 1);
    gEffectSuite = (OfxImageEffectSuiteV1*)gHost->fetchSuite(gHost->host, kOfxImageEffectSuite, 1);
    gParamSuite = (OfxParameterSuiteV1*)gHost->fetchSuite(gHost->host, kOfxParameterSuite, 1);
    gMessageSuite = (OfxMessageSuiteV1*)gHost->fetchSuite(gHost->host, kOfxMessageSuite, 1);
    gThreadSuite = (OfxMultiThreadSuiteV1*)gHost->fetchSuite(gHost->host, kOfxMultiThreadSuite, 1);
    return kOfxStatOK;
  }
  if (std::strcmp(action, kOfxActionUnload) == 0) {
    return kOfxStatOK;
  }
  if (std::strcmp(action, kOfxActionDescribe) == 0) {
    return onDescribe((OfxImageEffectHandle)handle);
  }
  if (std::strcmp(action, kOfxImageEffectActionDescribeInContext) == 0) {
    return onDescribeInContext((OfxImageEffectHandle)handle);
  }
  if (std::strcmp(action, kOfxImageEffectActionRender) == 0) {
    return onRender((OfxImageEffectHandle)handle, inArgs);
  }
  if (std::strcmp(action, kOfxImageEffectActionIsIdentity) == 0) {
    // If disabled or all params are identity, report identity to Source
    OfxImageEffectHandle inst = (OfxImageEffectHandle)handle;
    OfxParamSetHandle paramSet = nullptr; gEffectSuite->getParamSet(inst, &paramSet);
    auto getHandle = [&](const char* name){ OfxParamHandle h=nullptr; gParamSuite->paramGetHandle(paramSet, name, &h, nullptr); return h; };
    OfxTime t=0.0; gPropSuite->propGetDouble(inArgs, kOfxPropTime, 0, &t);
    auto isZero = [](double v){ return v==0.0; };
    int enableI=1; if (auto h=getHandle(fbofx::Param::kEnable)) gParamSuite->paramGetValueAtTime(h,t,&enableI);
    bool enable = (enableI!=0);
    double zeros3[3]={0,0,0}; double v0=0;
    auto eq3 = [&](const char* n){ double x=0,y=0,z=0; if (auto h=getHandle(n)) gParamSuite->paramGetValueAtTime(h,t,&x,&y,&z); return x==0.0 && y==0.0 && z==0.0; };
    auto eq1 = [&](const char* n){ double x=0; if (auto h=getHandle(n)) gParamSuite->paramGetValueAtTime(h,t,&x); return x==0.0; };
    auto eqChoice = [&](const char* n,int def){ int v=def; if (auto h=getHandle(n)) gParamSuite->paramGetValueAtTime(h,t,&v); return v==def; };
    bool identity = true;
    identity &= enable; // only identity when enabled? treat disabled as identity pass-through
    // treat disabled as identity too
    if (!enable) identity = true;
    identity &= eq1(fbofx::Param::kFadeCorrection);
    identity &= eq3(fbofx::Param::kGlobalOffset) && eq3(fbofx::Param::kGlobalShadows) && eq3(fbofx::Param::kGlobalMidtones) && eq3(fbofx::Param::kGlobalHighlights);
    identity &= eq1(fbofx::Param::kRedOffset) && eq1(fbofx::Param::kRedShadows) && eq1(fbofx::Param::kRedMidtones) && eq1(fbofx::Param::kRedHighlights);
    identity &= eq1(fbofx::Param::kGreenOffset) && eq1(fbofx::Param::kGreenShadows) && eq1(fbofx::Param::kGreenMidtones) && eq1(fbofx::Param::kGreenHighlights);
    identity &= eq1(fbofx::Param::kBlueOffset) && eq1(fbofx::Param::kBlueShadows) && eq1(fbofx::Param::kBlueMidtones) && eq1(fbofx::Param::kBlueHighlights);
    identity &= eqChoice(fbofx::Param::kMixingMode, 0);
    identity &= eqChoice(fbofx::Param::kReplaceTarget, 0);
    identity &= eqChoice(fbofx::Param::kRemovalChannel, 0);
    int preserve=0; if (auto h=getHandle(fbofx::Param::kPreserveLuma)) gParamSuite->paramGetValueAtTime(h,t,&preserve); identity &= (preserve==0);
    int cine=0; if (auto h=getHandle(fbofx::Param::kOutputCineonLog)) gParamSuite->paramGetValueAtTime(h,t,&cine); identity &= (cine==0);
    // Mixer all identity
    auto eqMixer = [&](){
      auto getD=[&](const char* name){ double v=0; if (auto h=getHandle(name)) gParamSuite->paramGetValueAtTime(h,t,&v); return v; };
      double mrr=getD(fbofx::Param::kMixRR), mrg=getD(fbofx::Param::kMixRG), mrb=getD(fbofx::Param::kMixRB);
      double mgr=getD(fbofx::Param::kMixGR), mgg=getD(fbofx::Param::kMixGG), mgb=getD(fbofx::Param::kMixGB);
      double mbr=getD(fbofx::Param::kMixBR), mbg=getD(fbofx::Param::kMixBG), mbb=getD(fbofx::Param::kMixBB);
      return mrr==1.0 && mgg==1.0 && mbb==1.0 && mrg==0.0 && mrb==0.0 && mgr==0.0 && mgb==0.0 && mbr==0.0 && mbg==0.0;
    }();
    identity &= eqMixer;

    if (identity) {
      gPropSuite->propSetString(outArgs, kOfxPropName, 0, kClipSource);
      gPropSuite->propSetDouble(outArgs, kOfxPropTime, 0, t);
      return kOfxStatOK;
    }
    return kOfxStatReplyDefault;
  }
  if (std::strcmp(action, kOfxImageEffectActionGetRegionOfDefinition) == 0) {
    return onGetRegionOfDefinition((OfxImageEffectHandle)handle, inArgs, outArgs);
  }
  if (std::strcmp(action, kOfxActionCreateInstance) == 0) {
    return kOfxStatOK;
  }
  if (std::strcmp(action, kOfxActionDestroyInstance) == 0) {
    return kOfxStatOK;
  }
  // Unhandled actions fall back to default
  return kOfxStatReplyDefault;
}

// Exported plugin API
extern "C" {

OfxExport int OfxGetNumberOfPlugins(void) { return 1; }

OfxExport OfxPlugin* OfxGetPlugin(int nth)
{
  static OfxPlugin plugin = {
    kOfxImageEffectPluginApi,
    1, // api version major
    kPluginID,
    kPluginVersionMajor,
    kPluginVersionMinor,
    setHostFunc,
    pluginMain
  };
  return nth == 0 ? &plugin : nullptr;
}

// Optional early host setter for hosts that call it
OfxExport OfxStatus OfxSetHost(const OfxHost* host)
{
  setHostFunc(const_cast<OfxHost*>(host));
  return kOfxStatOK;
}

} // extern "C"

// Faded Balancer Pro v1.4.0 - OFX Plugin for DaVinci Resolve
// Based on the reference DCTL implementation (v1.4.0)
// Film restoration plugin for chromogenic dye fading correction

#include <stdio.h>
#include <cmath>
#include <algorithm>
#include <vector>

#include "ofxsImageEffect.h"
#include "ofxsMultiThread.h" 
#include "ofxsProcessing.h"
#include "ofxsLog.h"

#define kPluginName "FadedBalancerPro"
#define kPluginGrouping "Color"
#define kPluginDescription "Professional film restoration for chromogenic dye fading correction with RGB channel adjustments"
#define kPluginIdentifier "com.fabiocolor.FadedBalancer"
#define kPluginVersionMajor 1
#define kPluginVersionMinor 4

#define kSupportsTiles false
#define kSupportsMultiResolution false
#define kSupportsMultipleClipPARs false

////////////////////////////////////////////////////////////////////////////////

// -----------------------------------------------------------------------------
// Processing
// -----------------------------------------------------------------------------

struct Params
{
    // Global
    double fadeCorrection = 0.0;
    double globalOffset = 0.0;
    double globalShadows = 0.0;
    double globalMidtones = 1.0;
    double globalHighlights = 1.0;
    bool preserveLuminance = false;

    // Per-channel
    double redOffset = 0.0, redShadows = 0.0, redMidtones = 1.0, redHighlights = 1.0;
    double greenOffset = 0.0, greenShadows = 0.0, greenMidtones = 1.0, greenHighlights = 1.0;
    double blueOffset = 0.0, blueShadows = 0.0, blueMidtones = 1.0, blueHighlights = 1.0;

    // Channel mixing (darken/lighten)
    int redDarkenWith = 0;   // 0: none, 1: with green, 2: with blue
    int redLightenWith = 0;  // 0: none, 1: with green, 2: with blue
    int greenDarkenWith = 0; // 0: none, 1: with red,   2: with blue
    int greenLightenWith = 0;// 0: none, 1: with red,   2: with blue
    int blueDarkenWith = 0;  // 0: none, 1: with red,   2: with green
    int blueLightenWith = 0; // 0: none, 1: with red,   2: with green

    // Replace and removal
    int copyRedSource = 0;   // 0: none, 1: from G, 2: from B
    int copyGreenSource = 0; // 0: none, 1: from R, 2: from B
    int copyBlueSource = 0;  // 0: none, 1: from R, 2: from G
    int channelRemovalMode = 0; // 0: none, 1: remove R, 2: remove G, 3: remove B, 4: remove all

    bool outputToCineon = false;

    // Preset application (pre-transform)
    bool presetApplied = false;
    double p_globalOffset = 0.0;
    double p_globalShadows = 0.0;
    double p_globalMidtones = 1.0;
    double p_globalHighlights = 1.0;
    double p_redOffset = 0.0, p_redShadows = 0.0, p_redMidtones = 1.0, p_redHighlights = 1.0;
    double p_greenOffset = 0.0, p_greenShadows = 0.0, p_greenMidtones = 1.0, p_greenHighlights = 1.0;
    double p_blueOffset = 0.0, p_blueShadows = 0.0, p_blueMidtones = 1.0, p_blueHighlights = 1.0;
    int p_blueDarkenWith = 0; // suggestion
};

static inline float safe_pow(float x, float y)
{
    const float xx = std::max(x, 1e-9f);
    return std::pow(xx, y);
}

static inline float luminance(float r, float g, float b)
{
    return r * 0.2126f + g * 0.7152f + b * 0.0722f;
}

static inline void applyLGGO(float& r, float& g, float& b,
                             float off, float sh, float mid, float hi)
{
    // Global LGGO for all channels equally
    r = (r + (float)off) + (float)sh;
    g = (g + (float)off) + (float)sh;
    b = (b + (float)off) + (float)sh;
    const float invGamma = 1.0f / std::max(1e-6f, (float)mid);
    r = safe_pow(r, invGamma);
    g = safe_pow(g, invGamma);
    b = safe_pow(b, invGamma);
    r *= (float)hi; g *= (float)hi; b *= (float)hi;
}

static inline void applyLGGO_perChannel(float& r, float& g, float& b,
                                        const Params& p)
{
    // Offsets (lift-like)
    r += (float)p.redOffset;   g += (float)p.greenOffset;  b += (float)p.blueOffset;
    // Shadows (additive)
    r += (float)p.redShadows;  g += (float)p.greenShadows; b += (float)p.blueShadows;
    // Midtones (gamma)
    r = safe_pow(r, 1.0f / std::max(1e-6f, (float)p.redMidtones));
    g = safe_pow(g, 1.0f / std::max(1e-6f, (float)p.greenMidtones));
    b = safe_pow(b, 1.0f / std::max(1e-6f, (float)p.blueMidtones));
    // Highlights (gain)
    r *= (float)p.redHighlights; g *= (float)p.greenHighlights; b *= (float)p.blueHighlights;
}

static inline void applyFadeCorrection(float& r, float& g, float& b, float t)
{
    if (t <= 0.0f) return;
    const float l = luminance(r,g,b);
    const float s = l * l * (3.0f - 2.0f * l); // smoothstep-like S-curve
    const float targetL = l * (1.0f - t) + s * t;
    // saturation push
    const float satScale = 1.0f + t;
    const float ir = r - l, ig = g - l, ib = b - l;
    r = l + ir * satScale;
    g = l + ig * satScale;
    b = l + ib * satScale;
    // re-normalize to target luminance
    const float newL = std::max(1e-9f, luminance(r,g,b));
    const float m = targetL / newL;
    r *= m; g *= m; b *= m;
}

static inline float linearToCineon(float linear)
{
    if (linear <= 0.0f) return 0.0f;
    float mapped = (1023.0f * (0.30102999566f * std::log10(linear * 0.9f) + 0.66666666667f)) / 1023.0f;
    if (mapped < 0.0f) mapped = 0.0f;
    if (mapped > 1.0f) mapped = 1.0f;
    return mapped;
}

class ImageScaler : public OFX::ImageProcessor
{
public:
    explicit ImageScaler(OFX::ImageEffect& p_Instance);

    virtual void processImagesCUDA();
    virtual void processImagesOpenCL();
    virtual void processImagesMetal();
    virtual void multiThreadProcessImages(OfxRectI p_ProcWindow);

    void setSrcImg(OFX::Image* p_SrcImg);
    void setParams(const Params& p);

private:
    OFX::Image* _srcImg;
    Params _params;
};

ImageScaler::ImageScaler(OFX::ImageEffect& p_Instance)
    : OFX::ImageProcessor(p_Instance)
{
}

#ifndef __APPLE__
extern void RunCudaKernel(void* p_Stream, int p_Width, int p_Height, float* p_Gain, const float* p_Input, float* p_Output);
#endif

void ImageScaler::processImagesCUDA()
{
    OFX::throwSuiteStatusException(kOfxStatErrUnsupported);
}

#ifdef __APPLE__
extern void RunMetalKernel(void* p_CmdQ, int p_Width, int p_Height, float* p_Gain, const float* p_Input, float* p_Output);
#endif

void ImageScaler::processImagesMetal()
{
    OFX::throwSuiteStatusException(kOfxStatErrUnsupported);
}

extern void RunOpenCLKernel(void* p_CmdQ, int p_Width, int p_Height, float* p_Gain, const float* p_Input, float* p_Output);

void ImageScaler::processImagesOpenCL()
{
    OFX::throwSuiteStatusException(kOfxStatErrUnsupported);
}

void ImageScaler::multiThreadProcessImages(OfxRectI p_ProcWindow)
{
    for (int y = p_ProcWindow.y1; y < p_ProcWindow.y2; ++y)
    {
        if (_effect.abort()) break;

        float* dstPix = static_cast<float*>(_dstImg->getPixelAddress(p_ProcWindow.x1, y));

        for (int x = p_ProcWindow.x1; x < p_ProcWindow.x2; ++x)
        {
            float* srcPix = static_cast<float*>(_srcImg ? _srcImg->getPixelAddress(x, y) : 0);

            if (srcPix)
            {
                float r = srcPix[0];
                float g = srcPix[1];
                float b = srcPix[2];
                float a = srcPix[3];

                // Working in float linear domain, protect against negatives
                r = std::max(r, 0.0f); g = std::max(g, 0.0f); b = std::max(b, 0.0f);

                // Preset pre-transform (global and per-channel) if any
                if (_params.presetApplied)
                {
                    // global
                    applyLGGO(r,g,b,
                              (float)_params.p_globalOffset,
                              (float)_params.p_globalShadows,
                              (float)_params.p_globalMidtones,
                              (float)_params.p_globalHighlights);
                    // per-channel
                    float pr=r, pg=g, pb=b;
                    // reuse per-channel function by loading p_ values
                    float rr=r, gg=g, bb=b;
                    // Emulate per-channel LGGO with p_ values
                    rr += (float)_params.p_redOffset;   gg += (float)_params.p_greenOffset;  bb += (float)_params.p_blueOffset;
                    rr += (float)_params.p_redShadows;  gg += (float)_params.p_greenShadows; bb += (float)_params.p_blueShadows;
                    rr = safe_pow(rr, 1.0f / std::max(1e-6f, (float)_params.p_redMidtones));
                    gg = safe_pow(gg, 1.0f / std::max(1e-6f, (float)_params.p_greenMidtones));
                    bb = safe_pow(bb, 1.0f / std::max(1e-6f, (float)_params.p_blueMidtones));
                    rr *= (float)_params.p_redHighlights; gg *= (float)_params.p_greenHighlights; bb *= (float)_params.p_blueHighlights;
                    r = rr; g = gg; b = bb;
                }

                // 1) Global
                applyLGGO(r,g,b,
                          (float)_params.globalOffset,
                          (float)_params.globalShadows,
                          (float)_params.globalMidtones,
                          (float)_params.globalHighlights);

                // 2) Fade correction
                applyFadeCorrection(r,g,b, (float)_params.fadeCorrection);

                // 3) Per-channel with optional luminance preservation
                float preLuma = 0.0f;
                if (_params.preserveLuminance) preLuma = luminance(r,g,b);
                applyLGGO_perChannel(r,g,b, _params);
                if (_params.preserveLuminance)
                {
                    const float newL = std::max(1e-9f, luminance(r,g,b));
                    const float m = preLuma / newL;
                    r *= m; g *= m; b *= m;
                }

                // 4) Channel mixing (darken/lighten)
                if (_params.redDarkenWith == 1) r = std::min(r, g); else if (_params.redDarkenWith == 2) r = std::min(r, b);
                if (_params.redLightenWith == 1) r = std::max(r, g); else if (_params.redLightenWith == 2) r = std::max(r, b);
                if (_params.greenDarkenWith == 1) g = std::min(g, r); else if (_params.greenDarkenWith == 2) g = std::min(g, b);
                if (_params.greenLightenWith == 1) g = std::max(g, r); else if (_params.greenLightenWith == 2) g = std::max(g, b);
                if (_params.blueDarkenWith == 1) b = std::min(b, r); else if (_params.blueDarkenWith == 2) b = std::min(b, g);
                if (_params.blueLightenWith == 1) b = std::max(b, r); else if (_params.blueLightenWith == 2) b = std::max(b, g);

                // 5) Replace operations
                if (_params.copyRedSource == 1) r = g; else if (_params.copyRedSource == 2) r = b;
                if (_params.copyGreenSource == 1) g = r; else if (_params.copyGreenSource == 2) g = b;
                if (_params.copyBlueSource == 1) b = r; else if (_params.copyBlueSource == 2) b = g;

                // 6) Channel removal
                switch (_params.channelRemovalMode)
                {
                    case 1: r = 0.0f; break;
                    case 2: g = 0.0f; break;
                    case 3: b = 0.0f; break;
                    case 4: r = g = b = 0.0f; break;
                    default: break;
                }

                // 7) Optional Cineon output (for inspection)
                if (_params.outputToCineon)
                {
                    r = linearToCineon(r);
                    g = linearToCineon(g);
                    b = linearToCineon(b);
                }

                dstPix[0] = r; dstPix[1] = g; dstPix[2] = b; dstPix[3] = a;
            }
            else
            {
                dstPix[0] = dstPix[1] = dstPix[2] = 0.0f; dstPix[3] = 0.0f;
            }

            dstPix += 4;
        }
    }
}

void ImageScaler::setSrcImg(OFX::Image* p_SrcImg)
{
    _srcImg = p_SrcImg;
}

void ImageScaler::setParams(const Params& p)
{
    _params = p;
}

////////////////////////////////////////////////////////////////////////////////
/** @brief The plugin that does our work */
// -----------------------------------------------------------------------------
// Plugin
// -----------------------------------------------------------------------------

class FadedBalancerPlugin : public OFX::ImageEffect
{
public:
    explicit FadedBalancerPlugin(OfxImageEffectHandle p_Handle);

    /* Override the render */
    virtual void render(const OFX::RenderArguments& p_Args);

    /* Override is identity */
    virtual bool isIdentity(const OFX::IsIdentityArguments& p_Args, OFX::Clip*& p_IdentityClip, double& p_IdentityTime);

    /* Override changedParam */
    virtual void changedParam(const OFX::InstanceChangedArgs& p_Args, const std::string& p_ParamName);

    /* Override changed clip */
    virtual void changedClip(const OFX::InstanceChangedArgs& p_Args, const std::string& p_ClipName);

    /* Set the enabledness of the component scale params depending on the type of input image and the state of the scaleComponents param */
    void setEnabledness();

    /* Set up and run a processor */
    void setupAndProcess(ImageScaler &p_ImageScaler, const OFX::RenderArguments& p_Args);

private:
    // Does not own the following pointers
    OFX::Clip* m_DstClip;
    OFX::Clip* m_SrcClip;

    // Simplified controls for testing
    OFX::DoubleParam* m_FadeCorrection;
    OFX::DoubleParam* m_GlobalOffset;
    OFX::DoubleParam* m_GlobalMidtones;
    OFX::DoubleParam* m_RedMidtones;
    OFX::ChoiceParam* m_PresetMode;

    // Unused params (set to nullptr in constructor)
    OFX::DoubleParam* m_GlobalShadows;
    OFX::DoubleParam* m_GlobalHighlights;
    OFX::BooleanParam* m_PreserveLuminance;
    OFX::DoubleParam* m_RedOffset;     OFX::DoubleParam* m_RedShadows;     OFX::DoubleParam* m_RedHighlights;
    OFX::DoubleParam* m_GreenOffset;   OFX::DoubleParam* m_GreenShadows;   OFX::DoubleParam* m_GreenMidtones;   OFX::DoubleParam* m_GreenHighlights;
    OFX::DoubleParam* m_BlueOffset;    OFX::DoubleParam* m_BlueShadows;    OFX::DoubleParam* m_BlueMidtones;    OFX::DoubleParam* m_BlueHighlights;
    OFX::ChoiceParam* m_RedDarkenWith;
    OFX::ChoiceParam* m_RedLightenWith;
    OFX::ChoiceParam* m_GreenDarkenWith;
    OFX::ChoiceParam* m_GreenLightenWith;
    OFX::ChoiceParam* m_BlueDarkenWith;
    OFX::ChoiceParam* m_BlueLightenWith;
    OFX::ChoiceParam* m_CopyRedSource;
    OFX::ChoiceParam* m_CopyGreenSource;
    OFX::ChoiceParam* m_CopyBlueSource;
    OFX::ChoiceParam* m_ChannelRemovalMode;
    OFX::BooleanParam* m_OutputToCineon;
};

FadedBalancerPlugin::FadedBalancerPlugin(OfxImageEffectHandle p_Handle)
    : ImageEffect(p_Handle)
{
    m_DstClip = fetchClip(kOfxImageEffectOutputClipName);
    m_SrcClip = fetchClip(kOfxImageEffectSimpleSourceClipName);

    // Fetch simplified params
    m_FadeCorrection   = fetchDoubleParam("fadeCorrection");
    m_GlobalOffset     = fetchDoubleParam("globalOffset");
    m_GlobalMidtones   = fetchDoubleParam("globalMidtones");
    m_RedMidtones      = fetchDoubleParam("redMidtones");
    m_PresetMode       = fetchChoiceParam("presetMode");

    // Set defaults for unused params to avoid null pointer issues
    m_GlobalShadows = nullptr;
    m_GlobalHighlights = nullptr;
    m_PreserveLuminance = nullptr;
    m_RedOffset = nullptr;
    m_RedShadows = nullptr;
    m_RedHighlights = nullptr;
    m_GreenOffset = nullptr;
    m_GreenShadows = nullptr;
    m_GreenMidtones = nullptr;
    m_GreenHighlights = nullptr;
    m_BlueOffset = nullptr;
    m_BlueShadows = nullptr;
    m_BlueMidtones = nullptr;
    m_BlueHighlights = nullptr;
    m_RedDarkenWith = nullptr;
    m_RedLightenWith = nullptr;
    m_GreenDarkenWith = nullptr;
    m_GreenLightenWith = nullptr;
    m_BlueDarkenWith = nullptr;
    m_BlueLightenWith = nullptr;
    m_CopyRedSource = nullptr;
    m_CopyGreenSource = nullptr;
    m_CopyBlueSource = nullptr;
    m_ChannelRemovalMode = nullptr;
    m_OutputToCineon = nullptr;
}

void FadedBalancerPlugin::render(const OFX::RenderArguments& p_Args)
{
    if ((m_DstClip->getPixelDepth() == OFX::eBitDepthFloat) && (m_DstClip->getPixelComponents() == OFX::ePixelComponentRGBA))
    {
        ImageScaler imageScaler(*this);
        setupAndProcess(imageScaler, p_Args);
    }
    else
    {
        OFX::throwSuiteStatusException(kOfxStatErrUnsupported);
    }
}

bool FadedBalancerPlugin::isIdentity(const OFX::IsIdentityArguments& p_Args, OFX::Clip*& p_IdentityClip, double& p_IdentityTime)
{
    // Simple identity check for simplified parameters
    double fc = 0.0, go = 0.0, gm = 1.0, rm = 1.0;
    m_FadeCorrection->getValueAtTime(p_Args.time, fc);
    m_GlobalOffset->getValueAtTime(p_Args.time, go);
    m_GlobalMidtones->getValueAtTime(p_Args.time, gm);
    m_RedMidtones->getValueAtTime(p_Args.time, rm);

    int preset = 0; 
    m_PresetMode->getValueAtTime(p_Args.time, preset);

    const bool identity = (preset == 0 && fc == 0.0 && go == 0.0 && gm == 1.0 && rm == 1.0);

    if (identity)
    {
        p_IdentityClip = m_SrcClip;
        p_IdentityTime = p_Args.time;
        return true;
    }
    return false;
}

void FadedBalancerPlugin::changedParam(const OFX::InstanceChangedArgs& p_Args, const std::string& p_ParamName)
{
    // No dynamic enablement needed in the simplified flat UI
}

void FadedBalancerPlugin::changedClip(const OFX::InstanceChangedArgs& p_Args, const std::string& p_ClipName)
{
    (void)p_Args; (void)p_ClipName;
}

void FadedBalancerPlugin::setEnabledness() {}

void FadedBalancerPlugin::setupAndProcess(ImageScaler& p_ImageScaler, const OFX::RenderArguments& p_Args)
{
    // Get the dst image
    std::unique_ptr<OFX::Image> dst(m_DstClip->fetchImage(p_Args.time));
    OFX::BitDepthEnum dstBitDepth = dst->getPixelDepth();
    OFX::PixelComponentEnum dstComponents = dst->getPixelComponents();

    // Get the src image
    std::unique_ptr<OFX::Image> src(m_SrcClip->fetchImage(p_Args.time));
    OFX::BitDepthEnum srcBitDepth = src->getPixelDepth();
    OFX::PixelComponentEnum srcComponents = src->getPixelComponents();

    // Check to see if the bit depth and number of components are the same
    if ((srcBitDepth != dstBitDepth) || (srcComponents != dstComponents))
    {
        OFX::throwSuiteStatusException(kOfxStatErrValue);
    }

    // Pack simplified params from UI
    Params par;
    m_FadeCorrection->getValueAtTime(p_Args.time, par.fadeCorrection);
    m_GlobalOffset->getValueAtTime(p_Args.time, par.globalOffset);
    m_GlobalMidtones->getValueAtTime(p_Args.time, par.globalMidtones);
    m_RedMidtones->getValueAtTime(p_Args.time, par.redMidtones);

    // Set defaults for other parameters
    par.globalShadows = 0.0;
    par.globalHighlights = 1.0;
    par.preserveLuminance = false;
    par.redOffset = 0.0;
    par.redShadows = 0.0;
    par.redHighlights = 1.0;
    par.greenOffset = 0.0;
    par.greenShadows = 0.0;
    par.greenMidtones = 1.0;
    par.greenHighlights = 1.0;
    par.blueOffset = 0.0;
    par.blueShadows = 0.0;
    par.blueMidtones = 1.0;
    par.blueHighlights = 1.0;
    par.redDarkenWith = 0;
    par.redLightenWith = 0;
    par.greenDarkenWith = 0;
    par.greenLightenWith = 0;
    par.blueDarkenWith = 0;
    par.blueLightenWith = 0;
    par.copyRedSource = 0;
    par.copyGreenSource = 0;
    par.copyBlueSource = 0;
    par.channelRemovalMode = 0;
    par.outputToCineon = false;

    // Simplified preset handling
    int preset = 0;
    m_PresetMode->getValueAtTime(p_Args.time, preset);
    if (preset == 1) // Red Compress Mid
    {
        par.presetApplied = true;
        par.p_globalOffset = 0.090; 
        par.p_globalHighlights = 0.920;
        par.p_redMidtones = 0.437; 
        par.p_redHighlights = 1.426;
    }
    else if (preset == 2) // Balanced Aggregate
    {
        par.presetApplied = true;
        par.p_globalOffset = 0.035; 
        par.p_globalHighlights = 1.000; 
        par.p_redMidtones = 0.325; 
        par.p_redHighlights = 1.269;
    }

    // Set the images
    p_ImageScaler.setDstImg(dst.get());
    p_ImageScaler.setSrcImg(src.get());

    // Setup OpenCL and CUDA Render arguments
    p_ImageScaler.setGPURenderArgs(p_Args);

    // Set the render window
    p_ImageScaler.setRenderWindow(p_Args.renderWindow);

    // Set params
    p_ImageScaler.setParams(par);

    // Call the base class process member, this will call the derived templated process code
    p_ImageScaler.process();
}

////////////////////////////////////////////////////////////////////////////////

// No overlay interact

class FadedBalancerPluginFactory : public OFX::PluginFactoryHelper<FadedBalancerPluginFactory>
{
public:
    FadedBalancerPluginFactory();
    virtual void describe(OFX::ImageEffectDescriptor &desc);
    virtual void describeInContext(OFX::ImageEffectDescriptor &desc, OFX::ContextEnum context);
    virtual OFX::ImageEffect* createInstance(OfxImageEffectHandle handle, OFX::ContextEnum context);
};

////////////////////////////////////////////////////////////////////////////////

using namespace OFX;

FadedBalancerPluginFactory::FadedBalancerPluginFactory()
    : OFX::PluginFactoryHelper<FadedBalancerPluginFactory>(kPluginIdentifier, kPluginVersionMajor, kPluginVersionMinor)
{
}

void FadedBalancerPluginFactory::describe(OFX::ImageEffectDescriptor& p_Desc)
{
    // Basic labels
    p_Desc.setLabels(kPluginName, kPluginName, kPluginName);
    p_Desc.setPluginGrouping(kPluginGrouping);
    p_Desc.setPluginDescription(kPluginDescription);

    // Add the supported contexts
    p_Desc.addSupportedContext(eContextFilter);
    p_Desc.addSupportedContext(eContextGeneral);

    // Add supported pixel depths
    p_Desc.addSupportedBitDepth(eBitDepthFloat);

    // Set a few flags
    p_Desc.setSingleInstance(false);
    p_Desc.setHostFrameThreading(false);
    p_Desc.setSupportsMultiResolution(kSupportsMultiResolution);
    p_Desc.setSupportsTiles(kSupportsTiles);
    p_Desc.setTemporalClipAccess(false);
    p_Desc.setRenderTwiceAlways(false);
    p_Desc.setSupportsMultipleClipPARs(kSupportsMultipleClipPARs);

    // GPU flags disabled (CPU path implemented)
    p_Desc.setSupportsOpenCLRender(false);

    // Setup CUDA render capability flags on non-Apple system
#ifndef __APPLE__
    p_Desc.setSupportsCudaRender(false);
    p_Desc.setSupportsCudaStream(false);
#endif

    // Setup Metal render capability flags only on Apple system
#ifdef __APPLE__
    p_Desc.setSupportsMetalRender(false);
#endif

    // Indicates that the plugin output does not depend on location or neighbours of a given pixel.
    // Therefore, this plugin could be executed during LUT generation.
    p_Desc.setNoSpatialAwareness(true);

    // No overlay interact
}

static DoubleParamDescriptor* defineDouble(OFX::ImageEffectDescriptor& d, const std::string& name, const std::string& label,
                                           const std::string& hint, double def, double minV, double maxV, double inc=0.001)
{
    DoubleParamDescriptor* p = d.defineDoubleParam(name);
    p->setLabels(label, label, label);
    p->setScriptName(name);
    p->setHint(hint);
    p->setDefault(def);
    p->setRange(minV, maxV);
    p->setIncrement(inc);
    p->setDisplayRange(minV, maxV);
    return p;
}

static ChoiceParamDescriptor* defineChoice(OFX::ImageEffectDescriptor& d, const std::string& name, const std::string& label,
                                           const std::vector<std::string>& options, int defIndex=0)
{
    ChoiceParamDescriptor* c = d.defineChoiceParam(name);
    c->setLabels(label, label, label);
    for (size_t i=0;i<options.size();++i) c->appendOption(options[i]);
    c->setDefault(defIndex);
    return c;
}


void FadedBalancerPluginFactory::describeInContext(OFX::ImageEffectDescriptor& p_Desc, OFX::ContextEnum /*p_Context*/)
{
    // Source clip only in the filter context
    // Create the mandated source clip
    ClipDescriptor* srcClip = p_Desc.defineClip(kOfxImageEffectSimpleSourceClipName);
    srcClip->addSupportedComponent(ePixelComponentRGBA);
    srcClip->setTemporalClipAccess(false);
    srcClip->setSupportsTiles(kSupportsTiles);
    srcClip->setIsMask(false);

    // Create the mandated output clip
    ClipDescriptor* dstClip = p_Desc.defineClip(kOfxImageEffectOutputClipName);
    dstClip->addSupportedComponent(ePixelComponentRGBA);
    dstClip->addSupportedComponent(ePixelComponentAlpha);
    dstClip->setSupportsTiles(kSupportsTiles);

    // Make some pages and to things in
    PageParamDescriptor* page = p_Desc.definePageParam("Controls");

    // Fade Correction - the main control
    {
        DoubleParamDescriptor* param = p_Desc.defineDoubleParam("fadeCorrection");
        param->setLabels("Fade Correction", "Fade Correction", "Fade Correction");
        param->setScriptName("fadeCorrection");
        param->setHint("Adaptive contrast and saturation boost for faded film");
        param->setDefault(0.0);
        param->setRange(0.0, 1.0);
        param->setIncrement(0.001);
        param->setDisplayRange(0.0, 1.0);
        page->addChild(*param);
    }

    // Global Offset 
    {
        DoubleParamDescriptor* param = p_Desc.defineDoubleParam("globalOffset");
        param->setLabels("Global Offset", "Global Offset", "Global Offset");
        param->setScriptName("globalOffset");
        param->setHint("Overall lift/offset");
        param->setDefault(0.0);
        param->setRange(-0.5, 0.5);
        param->setIncrement(0.001);
        param->setDisplayRange(-0.5, 0.5);
        page->addChild(*param);
    }

    // Global Midtones
    {
        DoubleParamDescriptor* param = p_Desc.defineDoubleParam("globalMidtones");
        param->setLabels("Global Midtones", "Global Midtones", "Global Midtones");
        param->setScriptName("globalMidtones");
        param->setHint("Midtone gamma");
        param->setDefault(1.0);
        param->setRange(0.1, 3.0);
        param->setIncrement(0.001);
        param->setDisplayRange(0.1, 3.0);
        page->addChild(*param);
    }

    // Red Midtones
    {
        DoubleParamDescriptor* param = p_Desc.defineDoubleParam("redMidtones");
        param->setLabels("Red Midtones", "Red Midtones", "Red Midtones");
        param->setScriptName("redMidtones");
        param->setHint("Red gamma");
        param->setDefault(1.0);
        param->setRange(0.1, 3.0);
        param->setIncrement(0.001);
        param->setDisplayRange(0.1, 3.0);
        page->addChild(*param);
    }

    // Preset selector - simplified
    {
        ChoiceParamDescriptor* param = p_Desc.defineChoiceParam("presetMode");
        param->setLabels("Preset", "Preset", "Preset");
        param->appendOption("None");
        param->appendOption("Red Compress Mid");
        param->appendOption("Balanced Aggregate");
        param->setDefault(0);
        page->addChild(*param);
    }
}

ImageEffect* FadedBalancerPluginFactory::createInstance(OfxImageEffectHandle p_Handle, ContextEnum /*p_Context*/)
{
    return new FadedBalancerPlugin(p_Handle);
}

void OFX::Plugin::getPluginIDs(PluginFactoryArray& p_FactoryArray)
{
    static FadedBalancerPluginFactory factory;
    p_FactoryArray.push_back(&factory);
}

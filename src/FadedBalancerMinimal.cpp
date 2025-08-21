// Minimal test version of Faded Balancer to isolate UI issues
#include <stdio.h>
#include <cmath>
#include <algorithm>

#include "ofxsImageEffect.h"
#include "ofxsMultiThread.h" 
#include "ofxsProcessing.h"
#include "ofxsLog.h"

#define kPluginName "FadedBalancerPro"
#define kPluginGrouping "FabioColor"
#define kPluginDescription "Professional film restoration for chromogenic dye fading correction"
#define kPluginIdentifier "com.fabiocolor.FadedBalancer"
#define kPluginVersionMajor 1
#define kPluginVersionMinor 4

////////////////////////////////////////////////////////////////////////////////

class ImageScaler : public OFX::ImageProcessor
{
public:
    explicit ImageScaler(OFX::ImageEffect& p_Instance);
    virtual void multiThreadProcessImages(OfxRectI p_ProcWindow);
    void setSrcImg(OFX::Image* p_SrcImg);
    void setGainValue(float gain);
    void setFilmParams(float fadeCorrection, float globalOffset, float globalShadows, float globalMidtones, float globalHighlights,
                      float redOffset, float redShadows, float redMidtones, float redHighlights,
                      float greenOffset, float greenShadows, float greenMidtones, float greenHighlights,
                      float blueOffset, float blueShadows, float blueMidtones, float blueHighlights,
                      int preset, bool preserveLuminance);

private:
    OFX::Image* _srcImg;
    float _gain;
    
    // Film restoration parameters - expanded v1.4.0 set
    float _fadeCorrection;
    float _globalOffset, _globalShadows, _globalMidtones, _globalHighlights;
    float _redOffset, _redShadows, _redMidtones, _redHighlights;
    float _greenOffset, _greenShadows, _greenMidtones, _greenHighlights;
    float _blueOffset, _blueShadows, _blueMidtones, _blueHighlights;
    int _preset;
    bool _preserveLuminance;
};

ImageScaler::ImageScaler(OFX::ImageEffect& p_Instance)
    : OFX::ImageProcessor(p_Instance), _srcImg(nullptr), _gain(1.0f),
      _fadeCorrection(0.0f), 
      _globalOffset(0.0f), _globalShadows(0.0f), _globalMidtones(1.0f), _globalHighlights(1.0f),
      _redOffset(0.0f), _redShadows(0.0f), _redMidtones(1.0f), _redHighlights(1.0f),
      _greenOffset(0.0f), _greenShadows(0.0f), _greenMidtones(1.0f), _greenHighlights(1.0f),
      _blueOffset(0.0f), _blueShadows(0.0f), _blueMidtones(1.0f), _blueHighlights(1.0f),
      _preset(0), _preserveLuminance(false)
{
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

                // Apply preset adjustments
                if (_preset == 1) // Red Compress Mid
                {
                    r = std::pow(std::max(r, 1e-9f), 1.0f / std::max(0.437f, 1e-6f)) * 1.426f;
                }
                else if (_preset == 2) // Balanced Aggregate
                {
                    r = std::pow(std::max(r, 1e-9f), 1.0f / std::max(0.325f, 1e-6f)) * 1.269f;
                }

                // Apply fade correction (simple saturation boost)
                if (_fadeCorrection > 0.0f)
                {
                    float luma = r * 0.2126f + g * 0.7152f + b * 0.0722f;
                    float satScale = 1.0f + _fadeCorrection;
                    r = luma + (r - luma) * satScale;
                    g = luma + (g - luma) * satScale;
                    b = luma + (b - luma) * satScale;
                }

                // Apply global adjustments
                r += _globalOffset; g += _globalOffset; b += _globalOffset;
                if (_globalMidtones != 1.0f)
                {
                    r = std::pow(std::max(r, 1e-9f), 1.0f / std::max(_globalMidtones, 1e-6f));
                    g = std::pow(std::max(g, 1e-9f), 1.0f / std::max(_globalMidtones, 1e-6f));
                    b = std::pow(std::max(b, 1e-9f), 1.0f / std::max(_globalMidtones, 1e-6f));
                }

                // Apply red channel adjustments
                if (_redMidtones != 1.0f)
                    r = std::pow(std::max(r, 1e-9f), 1.0f / std::max(_redMidtones, 1e-6f));
                r *= _redHighlights;

                // Apply test gain (for validation)
                r *= _gain; g *= _gain; b *= _gain;

                // Clamp to valid range
                r = std::max(0.0f, std::min(r, 4.0f));
                g = std::max(0.0f, std::min(g, 4.0f));
                b = std::max(0.0f, std::min(b, 4.0f));

                dstPix[0] = r; dstPix[1] = g; dstPix[2] = b; dstPix[3] = a;
            }
            else
            {
                dstPix[0] = dstPix[1] = dstPix[2] = dstPix[3] = 0.0f;
            }

            dstPix += 4;
        }
    }
}

void ImageScaler::setSrcImg(OFX::Image* p_SrcImg)
{
    _srcImg = p_SrcImg;
}

void ImageScaler::setGainValue(float gain)
{
    _gain = gain;
}

void ImageScaler::setFilmParams(float fadeCorrection, float globalOffset, float globalShadows, float globalMidtones, float globalHighlights,
                               float redOffset, float redShadows, float redMidtones, float redHighlights,
                               float greenOffset, float greenShadows, float greenMidtones, float greenHighlights,
                               float blueOffset, float blueShadows, float blueMidtones, float blueHighlights,
                               int preset, bool preserveLuminance)
{
    _fadeCorrection = fadeCorrection;
    _globalOffset = globalOffset;
    _globalShadows = globalShadows;
    _globalMidtones = globalMidtones;
    _globalHighlights = globalHighlights;
    _redOffset = redOffset;
    _redShadows = redShadows;
    _redMidtones = redMidtones;
    _redHighlights = redHighlights;
    _greenOffset = greenOffset;
    _greenShadows = greenShadows;
    _greenMidtones = greenMidtones;
    _greenHighlights = greenHighlights;
    _blueOffset = blueOffset;
    _blueShadows = blueShadows;
    _blueMidtones = blueMidtones;
    _blueHighlights = blueHighlights;
    _preset = preset;
    _preserveLuminance = preserveLuminance;
}

////////////////////////////////////////////////////////////////////////////////

class FadedBalancerPlugin : public OFX::ImageEffect
{
public:
    explicit FadedBalancerPlugin(OfxImageEffectHandle p_Handle);
    virtual void render(const OFX::RenderArguments& p_Args);
    virtual bool isIdentity(const OFX::IsIdentityArguments& p_Args, OFX::Clip*& p_IdentityClip, double& p_IdentityTime);
    void setupAndProcess(ImageScaler &p_ImageScaler, const OFX::RenderArguments& p_Args);

private:
    OFX::Clip* m_DstClip;
    OFX::Clip* m_SrcClip;
    
    // Film restoration parameters
    OFX::ChoiceParam* m_PresetMode;
    OFX::DoubleParam* m_FadeCorrection;
    OFX::DoubleParam* m_GlobalOffset;
    OFX::DoubleParam* m_GlobalMidtones;
    OFX::DoubleParam* m_RedMidtones;
    OFX::DoubleParam* m_RedHighlights;
    
    // Keep test gain for validation
    OFX::DoubleParam* m_Gain;
};

FadedBalancerPlugin::FadedBalancerPlugin(OfxImageEffectHandle p_Handle)
    : ImageEffect(p_Handle)
{
    m_DstClip = fetchClip(kOfxImageEffectOutputClipName);
    m_SrcClip = fetchClip(kOfxImageEffectSimpleSourceClipName);
    
    // Fetch film restoration parameters
    m_PresetMode = fetchChoiceParam("presetMode");
    m_FadeCorrection = fetchDoubleParam("fadeCorrection");
    m_GlobalOffset = fetchDoubleParam("globalOffset");
    m_GlobalMidtones = fetchDoubleParam("globalMidtones");
    m_RedMidtones = fetchDoubleParam("redMidtones");
    m_RedHighlights = fetchDoubleParam("redHighlights");
    
    // Keep test gain
    m_Gain = fetchDoubleParam("gain");
}

void FadedBalancerPlugin::render(const OFX::RenderArguments& p_Args)
{
    // Support multiple bit depths like working OFX plugins
    if (m_DstClip->getPixelComponents() == OFX::ePixelComponentRGBA ||
        m_DstClip->getPixelComponents() == OFX::ePixelComponentRGB ||
        m_DstClip->getPixelComponents() == OFX::ePixelComponentAlpha)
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
    double gain = 1.0;
    m_Gain->getValueAtTime(p_Args.time, gain);

    if (gain == 1.0)
    {
        p_IdentityClip = m_SrcClip;
        p_IdentityTime = p_Args.time;
        return true;
    }
    return false;
}

void FadedBalancerPlugin::setupAndProcess(ImageScaler& p_ImageScaler, const OFX::RenderArguments& p_Args)
{
    std::unique_ptr<OFX::Image> dst(m_DstClip->fetchImage(p_Args.time));
    std::unique_ptr<OFX::Image> src(m_SrcClip->fetchImage(p_Args.time));

    // More flexible validation - don't require exact match
    if (!src.get() || !dst.get()) {
        OFX::throwSuiteStatusException(kOfxStatErrValue);
        return;
    }

    // Get all parameter values
    double gain = 1.0;
    double fadeCorrection = 0.0;
    double globalOffset = 0.0;
    double globalMidtones = 1.0;
    double redMidtones = 1.0;
    double redHighlights = 1.0;
    int preset = 0;

    m_Gain->getValueAtTime(p_Args.time, gain);
    m_FadeCorrection->getValueAtTime(p_Args.time, fadeCorrection);
    m_GlobalOffset->getValueAtTime(p_Args.time, globalOffset);
    m_GlobalMidtones->getValueAtTime(p_Args.time, globalMidtones);
    m_RedMidtones->getValueAtTime(p_Args.time, redMidtones);
    m_RedHighlights->getValueAtTime(p_Args.time, redHighlights);
    m_PresetMode->getValueAtTime(p_Args.time, preset);

    p_ImageScaler.setDstImg(dst.get());
    p_ImageScaler.setSrcImg(src.get());
    p_ImageScaler.setGainValue((float)gain);
    p_ImageScaler.setFilmParams((float)fadeCorrection, (float)globalOffset, 0.0f, (float)globalMidtones, 1.0f,
                               0.0f, 0.0f, (float)redMidtones, (float)redHighlights,
                               0.0f, 0.0f, 1.0f, 1.0f,  // green defaults
                               0.0f, 0.0f, 1.0f, 1.0f,  // blue defaults
                               preset, false);
    p_ImageScaler.setRenderWindow(p_Args.renderWindow);
    p_ImageScaler.process();
}

////////////////////////////////////////////////////////////////////////////////

class FadedBalancerPluginFactory : public OFX::PluginFactoryHelper<FadedBalancerPluginFactory>
{
public:
    FadedBalancerPluginFactory();
    virtual void describe(OFX::ImageEffectDescriptor &desc);
    virtual void describeInContext(OFX::ImageEffectDescriptor &desc, OFX::ContextEnum context);
    virtual OFX::ImageEffect* createInstance(OfxImageEffectHandle handle, OFX::ContextEnum context);
};

FadedBalancerPluginFactory::FadedBalancerPluginFactory()
    : OFX::PluginFactoryHelper<FadedBalancerPluginFactory>(kPluginIdentifier, kPluginVersionMajor, kPluginVersionMinor)
{
}

void FadedBalancerPluginFactory::describe(OFX::ImageEffectDescriptor& p_Desc)
{
    p_Desc.setLabels(kPluginName, kPluginName, kPluginName);
    p_Desc.setPluginGrouping(kPluginGrouping);
    p_Desc.setPluginDescription(kPluginDescription);

    // Add multiple contexts for better compatibility
    p_Desc.addSupportedContext(OFX::eContextFilter);
    p_Desc.addSupportedContext(OFX::eContextGeneral);
    
    // Add multiple bit depths
    p_Desc.addSupportedBitDepth(OFX::eBitDepthUByte);
    p_Desc.addSupportedBitDepth(OFX::eBitDepthUShort);
    p_Desc.addSupportedBitDepth(OFX::eBitDepthFloat);
    
    p_Desc.setSingleInstance(false);
    p_Desc.setHostFrameThreading(false);
    p_Desc.setSupportsMultiResolution(true);
    p_Desc.setSupportsTiles(true);
    p_Desc.setTemporalClipAccess(false);
    p_Desc.setRenderTwiceAlways(false);
    p_Desc.setSupportsMultipleClipPARs(false);
    
    // GPU support flags
    p_Desc.setSupportsOpenCLRender(false);
#ifndef __APPLE__
    p_Desc.setSupportsCudaRender(false);
#endif
#ifdef __APPLE__
    p_Desc.setSupportsMetalRender(false);
#endif
}

void FadedBalancerPluginFactory::describeInContext(OFX::ImageEffectDescriptor& p_Desc, OFX::ContextEnum /*p_Context*/)
{
    OFX::ClipDescriptor* srcClip = p_Desc.defineClip(kOfxImageEffectSimpleSourceClipName);
    srcClip->addSupportedComponent(OFX::ePixelComponentRGBA);
    srcClip->addSupportedComponent(OFX::ePixelComponentRGB);
    srcClip->addSupportedComponent(OFX::ePixelComponentAlpha);
    srcClip->setTemporalClipAccess(false);
    srcClip->setSupportsTiles(true);
    srcClip->setIsMask(false);

    OFX::ClipDescriptor* dstClip = p_Desc.defineClip(kOfxImageEffectOutputClipName);
    dstClip->addSupportedComponent(OFX::ePixelComponentRGBA);
    dstClip->addSupportedComponent(OFX::ePixelComponentRGB);
    dstClip->addSupportedComponent(OFX::ePixelComponentAlpha);
    dstClip->setSupportsTiles(true);

    OFX::PageParamDescriptor* page = p_Desc.definePageParam("Controls");

    // Preset selector (proven working pattern)
    {
        OFX::ChoiceParamDescriptor* param = p_Desc.defineChoiceParam("presetMode");
        param->setLabels("Preset", "Preset", "Preset");
        param->appendOption("None");
        param->appendOption("Red Compress Mid");
        param->appendOption("Balanced Aggregate");
        param->appendOption("Red Compress Hi Lift");
        param->setDefault(0);
        page->addChild(*param);
    }

    // Fade Correction - main feature
    {
        OFX::DoubleParamDescriptor* param = p_Desc.defineDoubleParam("fadeCorrection");
        param->setLabels("Fade Correction", "Fade Correction", "Fade Correction");
        param->setScriptName("fadeCorrection");
        param->setHint("Adaptive contrast and saturation boost for faded film");
        param->setDefault(0.0);
        param->setRange(0.0, 1.0);
        param->setIncrement(0.001);
        param->setDisplayRange(0.0, 1.0);
        page->addChild(*param);
    }

    // Global controls
    {
        OFX::DoubleParamDescriptor* param = p_Desc.defineDoubleParam("globalOffset");
        param->setLabels("Global Offset", "Global Offset", "Global Offset");
        param->setScriptName("globalOffset");
        param->setHint("Overall lift/offset");
        param->setDefault(0.0);
        param->setRange(-0.5, 0.5);
        param->setIncrement(0.001);
        param->setDisplayRange(-0.5, 0.5);
        page->addChild(*param);
    }

    {
        OFX::DoubleParamDescriptor* param = p_Desc.defineDoubleParam("globalMidtones");
        param->setLabels("Global Midtones", "Global Midtones", "Global Midtones");
        param->setScriptName("globalMidtones");
        param->setHint("Midtone gamma");
        param->setDefault(1.0);
        param->setRange(0.1, 3.0);
        param->setIncrement(0.001);
        param->setDisplayRange(0.1, 3.0);
        page->addChild(*param);
    }

    // Red channel controls
    {
        OFX::DoubleParamDescriptor* param = p_Desc.defineDoubleParam("redMidtones");
        param->setLabels("Red Midtones", "Red Midtones", "Red Midtones");
        param->setScriptName("redMidtones");
        param->setHint("Red gamma");
        param->setDefault(1.0);
        param->setRange(0.1, 3.0);
        param->setIncrement(0.001);
        param->setDisplayRange(0.1, 3.0);
        page->addChild(*param);
    }

    {
        OFX::DoubleParamDescriptor* param = p_Desc.defineDoubleParam("redHighlights");
        param->setLabels("Red Highlights", "Red Highlights", "Red Highlights");
        param->setScriptName("redHighlights");
        param->setHint("Red gain");
        param->setDefault(1.0);
        param->setRange(0.1, 3.0);
        param->setIncrement(0.001);
        param->setDisplayRange(0.1, 3.0);
        page->addChild(*param);
    }

    // Keep the working gain for testing
    {
        OFX::DoubleParamDescriptor* param = p_Desc.defineDoubleParam("gain");
        param->setLabels("Test Gain", "Test Gain", "Test Gain");
        param->setScriptName("gain");
        param->setHint("Test multiplier (keep for validation)");
        param->setDefault(1.0);
        param->setRange(0.0, 4.0);
        param->setIncrement(0.01);
        param->setDisplayRange(0.0, 4.0);
        page->addChild(*param);
    }
}

OFX::ImageEffect* FadedBalancerPluginFactory::createInstance(OfxImageEffectHandle p_Handle, OFX::ContextEnum /*p_Context*/)
{
    return new FadedBalancerPlugin(p_Handle);
}

void OFX::Plugin::getPluginIDs(OFX::PluginFactoryArray& p_FactoryArray)
{
    static FadedBalancerPluginFactory factory;
    p_FactoryArray.push_back(&factory);
}

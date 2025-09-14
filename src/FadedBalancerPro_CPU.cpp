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
#define kPluginVersionMinor 5

////////////////////////////////////////////////////////////////////////////////

class ImageScaler : public OFX::ImageProcessor
{
public:
    explicit ImageScaler(OFX::ImageEffect& p_Instance);
    virtual void multiThreadProcessImages(OfxRectI p_ProcWindow);
    void setSrcImg(OFX::Image* p_SrcImg);
    void setFilmParams(float fadeCorrection, float globalOffset, float globalShadows, float globalMidtones, float globalHighlights,
                      float redOffset, float redShadows, float redMidtones, float redHighlights,
                      float greenOffset, float greenShadows, float greenMidtones, float greenHighlights,
                      float blueOffset, float blueShadows, float blueMidtones, float blueHighlights,
                      int preset, bool preserveLuminance,
                      float redOutGreenIn, float redOutBlueIn, float greenOutRedIn,
                      float greenOutBlueIn, float blueOutRedIn, float blueOutGreenIn,
                      int redDarkenWith, int redLightenWith, int greenDarkenWith, int greenLightenWith,
                      int blueDarkenWith, int blueLightenWith,
                      int copyRedSource, int copyGreenSource, int copyBlueSource,
                      int channelRemovalMode, bool outputToCineon);

private:
    OFX::Image* _srcImg;
    
    // Film restoration parameters - complete v1.4.0 set
    float _fadeCorrection;
    float _globalOffset, _globalShadows, _globalMidtones, _globalHighlights;
    float _redOffset, _redShadows, _redMidtones, _redHighlights;
    float _greenOffset, _greenShadows, _greenMidtones, _greenHighlights;
    float _blueOffset, _blueShadows, _blueMidtones, _blueHighlights;
    int _preset;
    bool _preserveLuminance;

    // Channel mixer parameters - v1.5.0 RGB matrix
    float _redOutGreenIn, _redOutBlueIn, _greenOutRedIn;
    float _greenOutBlueIn, _blueOutRedIn, _blueOutGreenIn;

    // Channel mixing and processing
    int _redDarkenWith, _redLightenWith, _greenDarkenWith, _greenLightenWith;
    int _blueDarkenWith, _blueLightenWith;
    int _copyRedSource, _copyGreenSource, _copyBlueSource;
    int _channelRemovalMode;
    bool _outputToCineon;
    
    // Helper functions from v1.5.0 DCTL
    float safe_pow(float x, float y);
    void applyLGGO(float& r, float& g, float& b, float offsetR, float offsetG, float offsetB,
                   float shadowsR, float shadowsG, float shadowsB,
                   float midtonesR, float midtonesG, float midtonesB,
                   float highlightsR, float highlightsG, float highlightsB);
    void applyFadeCorrection(float& r, float& g, float& b, float fadeCorrection);
    void applyChannelMixer(float& r, float& g, float& b,
                          float redOutGreenIn, float redOutBlueIn, float greenOutRedIn,
                          float greenOutBlueIn, float blueOutRedIn, float blueOutGreenIn);
    float linearToCineon(float linear);
};

ImageScaler::ImageScaler(OFX::ImageEffect& p_Instance)
    : OFX::ImageProcessor(p_Instance), _srcImg(nullptr),
      _fadeCorrection(0.0f), 
      _globalOffset(0.0f), _globalShadows(0.0f), _globalMidtones(1.0f), _globalHighlights(1.0f),
      _redOffset(0.0f), _redShadows(0.0f), _redMidtones(1.0f), _redHighlights(1.0f),
      _greenOffset(0.0f), _greenShadows(0.0f), _greenMidtones(1.0f), _greenHighlights(1.0f),
      _blueOffset(0.0f), _blueShadows(0.0f), _blueMidtones(1.0f), _blueHighlights(1.0f),
      _preset(0), _preserveLuminance(false),
      _redOutGreenIn(0.0f), _redOutBlueIn(0.0f), _greenOutRedIn(0.0f),
      _greenOutBlueIn(0.0f), _blueOutRedIn(0.0f), _blueOutGreenIn(0.0f),
      _redDarkenWith(0), _redLightenWith(0), _greenDarkenWith(0), _greenLightenWith(0),
      _blueDarkenWith(0), _blueLightenWith(0),
      _copyRedSource(0), _copyGreenSource(0), _copyBlueSource(0),
      _channelRemovalMode(0), _outputToCineon(false)
{
}

// Helper functions from v1.4.0 DCTL
float ImageScaler::safe_pow(float x, float y) {
    return std::pow(std::max(x, 1e-9f), y);
}

void ImageScaler::applyLGGO(float& r, float& g, float& b, 
                           float offsetR, float offsetG, float offsetB,
                           float shadowsR, float shadowsG, float shadowsB,
                           float midtonesR, float midtonesG, float midtonesB,
                           float highlightsR, float highlightsG, float highlightsB) {
    // Apply offset
    r += offsetR; g += offsetG; b += offsetB;
    // Apply shadows
    r += shadowsR; g += shadowsG; b += shadowsB;
    // Apply midtones (gamma) - exact DCTL match (no additional clamping)
    r = safe_pow(r, 1.0f / midtonesR);
    g = safe_pow(g, 1.0f / midtonesG);
    b = safe_pow(b, 1.0f / midtonesB);
    // Apply highlights (gain)
    r *= highlightsR; g *= highlightsG; b *= highlightsB;
}

void ImageScaler::applyFadeCorrection(float& r, float& g, float& b, float fadeCorrection) {
    if (fadeCorrection > 0.0f) {
        float luma = r * 0.2126f + g * 0.7152f + b * 0.0722f;
        // Smooth contrast curve (ease-in/out)
        float contrastedLuma = luma * luma * (3.0f - 2.0f * luma);
        float finalLuma = luma + (contrastedLuma - luma) * fadeCorrection; // Linear interpolation

        // Saturation: scale chroma with proper linear interpolation matching DCTL
        float satScale = 1.0f + fadeCorrection;
        float newR = luma + (r - luma) * satScale;
        float newG = luma + (g - luma) * satScale;
        float newB = luma + (b - luma) * satScale;

        // Apply saturation with linear interpolation (matching DCTL _mix behavior)
        r = r + (newR - r) * fadeCorrection;
        g = g + (newG - g) * fadeCorrection;
        b = b + (newB - b) * fadeCorrection;

        // Preserve luminance
        float newLuma = r * 0.2126f + g * 0.7152f + b * 0.0722f;
        if (newLuma > 1e-9f) {
            float lumaScale = finalLuma / newLuma;
            r *= lumaScale;
            g *= lumaScale;
            b *= lumaScale;
        }
    }
}

// v1.5.0 Channel Mixer - RGB matrix transformation for highlight recovery
void ImageScaler::applyChannelMixer(float& r, float& g, float& b,
                                   float redOutGreenIn, float redOutBlueIn, float greenOutRedIn,
                                   float greenOutBlueIn, float blueOutRedIn, float blueOutGreenIn) {
    // Apply RGB matrix transformation
    float newR = r * 1.0f + g * redOutGreenIn + b * redOutBlueIn;
    float newG = r * greenOutRedIn + g * 1.0f + b * greenOutBlueIn;
    float newB = r * blueOutRedIn + g * blueOutGreenIn + b * 1.0f;

    r = newR;
    g = newG;
    b = newB;
}

float ImageScaler::linearToCineon(float linear) {
    if (linear <= 0.0f) return 0.0f;
    float mapped = (1023.0f * (0.30102999566f * std::log10(linear * 0.9f) + 0.66666666667f)) / 1023.0f;
    return std::max(0.0f, std::min(mapped, 1.0f));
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

                // === v1.5.0 PROCESSING PIPELINE ===
                
                // Local parameter copies for preset application
                float fadeCorrection_l = _fadeCorrection;
                float globalOffset_l = _globalOffset;
                float globalShadows_l = _globalShadows;
                float globalMidtones_l = _globalMidtones;
                float globalHighlights_l = _globalHighlights;
                
                float redOffset_l = _redOffset; float redShadows_l = _redShadows; 
                float redMidtones_l = _redMidtones; float redHighlights_l = _redHighlights;
                float greenOffset_l = _greenOffset; float greenShadows_l = _greenShadows;
                float greenMidtones_l = _greenMidtones; float greenHighlights_l = _greenHighlights;
                float blueOffset_l = _blueOffset; float blueShadows_l = _blueShadows;
                float blueMidtones_l = _blueMidtones; float blueHighlights_l = _blueHighlights;
                
                int blueDarkenWith_l = _blueDarkenWith;
                
                // PRESET APPLICATION (non-destructive local modification)
                if (_preset >= 1 && _preset <= 10) {
                    float p_globalOffset = 0.0f, p_globalShadows = 0.0f, p_globalMidtones = 1.0f, p_globalHighlights = 1.0f;
                    float p_redOffset = 0.0f, p_redShadows = 0.0f, p_redMidtones = 1.0f, p_redHighlights = 1.0f;
                    float p_greenOffset = 0.0f, p_greenShadows = 0.0f, p_greenMidtones = 1.0f, p_greenHighlights = 1.0f;
                    float p_blueOffset = 0.0f, p_blueShadows = 0.0f, p_blueMidtones = 1.0f, p_blueHighlights = 1.0f;
                    int p_blueDarkenWith = 0; // BDW_NONE
                    
                    // Apply preset definitions from v1.4.0 DCTL
                    if (_preset == 1) { // Red Compress Mid
                        p_globalOffset = 0.090f; p_globalHighlights = 0.920f;
                        p_redMidtones = 0.437f; p_redHighlights = 1.426f;
                        p_blueDarkenWith = 2; // BDW_GREEN
                    }
                    else if (_preset == 2) { // Balanced Aggregate
                        p_globalOffset = 0.035f;
                        p_redMidtones = 0.325f; p_redHighlights = 1.269f;
                        p_blueDarkenWith = 2; // BDW_GREEN
                    }
                    else if (_preset == 3) { // Red Compress Hi Lift
                        p_globalOffset = 0.043f; p_globalHighlights = 1.112f;
                        p_redMidtones = 0.212f; p_redHighlights = 1.269f;
                        p_blueDarkenWith = 2; // BDW_GREEN
                    }
                    else if (_preset == 4) { // Red Comp Blue Tweak
                        p_globalHighlights = 1.089f;
                        p_redMidtones = 0.280f; p_redHighlights = 1.224f;
                        p_blueShadows = -0.050f;
                    }
                    else if (_preset == 5) { // Heavy Red Crush
                        p_globalOffset = 0.074f; p_globalHighlights = 0.887f;
                        p_redOffset = -0.229f; p_redShadows = -0.500f; p_redMidtones = 1.471f; p_redHighlights = 3.000f;
                        p_greenHighlights = 0.954f;
                        p_blueDarkenWith = 2; // BDW_GREEN
                    }
                    else if (_preset == 6) { // Mild Corrective
                        p_globalOffset = 0.097f; p_globalHighlights = 0.842f;
                        p_redMidtones = 0.325f; p_redHighlights = 1.000f;
                        p_blueHighlights = 1.067f;
                        p_blueDarkenWith = 2; // BDW_GREEN
                    }
                    else if (_preset == 7) { // Neutral Red Mid Tweak
                        p_globalOffset = -0.043f;
                        p_redMidtones = 0.617f; p_redHighlights = 1.224f;
                    }
                    else if (_preset == 8) { // Strong Red Compress
                        p_globalOffset = 0.120f; p_globalHighlights = 0.864f;
                        p_redShadows = 0.004f; p_redMidtones = 0.235f; p_redHighlights = 1.426f;
                        p_blueDarkenWith = 2; // BDW_GREEN
                    }
                    else if (_preset == 9) { // Neg Offset Blue Cut
                        p_globalOffset = -0.167f; p_globalHighlights = 1.067f;
                        p_redMidtones = 0.235f; p_redHighlights = 1.629f;
                        p_blueShadows = -0.260f; p_blueHighlights = 1.179f;
                        p_blueDarkenWith = 2; // BDW_GREEN
                    }
                    else if (_preset == 10) { // Highlight Lift Blue Shadow
                        p_globalOffset = 0.035f; p_globalHighlights = 1.200f;
                        p_blueShadows = -0.080f; p_blueHighlights = 1.060f;
                        p_blueDarkenWith = 2; // BDW_GREEN
                    }
                    
                    // Apply preset transformations
                    applyLGGO(r, g, b, p_globalOffset, p_globalOffset, p_globalOffset,
                              p_globalShadows, p_globalShadows, p_globalShadows,
                              p_globalMidtones, p_globalMidtones, p_globalMidtones,
                              p_globalHighlights, p_globalHighlights, p_globalHighlights);
                              
                    applyLGGO(r, g, b, p_redOffset, p_greenOffset, p_blueOffset,
                              p_redShadows, p_greenShadows, p_blueShadows,
                              p_redMidtones, p_greenMidtones, p_blueMidtones,
                              p_redHighlights, p_greenHighlights, p_blueHighlights);
                              
                    if (p_blueDarkenWith != 0) blueDarkenWith_l = p_blueDarkenWith;
                }
                
                // 1. Global Adjustments
                applyLGGO(r, g, b, globalOffset_l, globalOffset_l, globalOffset_l,
                          globalShadows_l, globalShadows_l, globalShadows_l,
                          globalMidtones_l, globalMidtones_l, globalMidtones_l,
                          globalHighlights_l, globalHighlights_l, globalHighlights_l);
                
                // 2. Fade Correction
                applyFadeCorrection(r, g, b, fadeCorrection_l);
                
                // 3. Per-Channel (with optional luminance preservation)
                float preChannelLuma = r * 0.2126f + g * 0.7152f + b * 0.0722f;
                applyLGGO(r, g, b, redOffset_l, greenOffset_l, blueOffset_l,
                          redShadows_l, greenShadows_l, blueShadows_l,
                          redMidtones_l, greenMidtones_l, blueMidtones_l,
                          redHighlights_l, greenHighlights_l, blueHighlights_l);
                          
                if (_preserveLuminance) {
                    float postChannelLuma = r * 0.2126f + g * 0.7152f + b * 0.0722f;
                    if (postChannelLuma > 1e-9f) {
                        float lumaScale = preChannelLuma / postChannelLuma;
                        r *= lumaScale; g *= lumaScale; b *= lumaScale;
                    }
                }

                // 4. Channel Mixer - v1.5.0 RGB matrix transformation for highlight recovery
                applyChannelMixer(r, g, b, _redOutGreenIn, _redOutBlueIn, _greenOutRedIn,
                                 _greenOutBlueIn, _blueOutRedIn, _blueOutGreenIn);

                // 5. Channel Mixing (Darken/Lighten)
                if (_redDarkenWith == 1) r = std::min(r, g); // With Green
                else if (_redDarkenWith == 2) r = std::min(r, b); // With Blue
                if (_redLightenWith == 1) r = std::max(r, g); // With Green
                else if (_redLightenWith == 2) r = std::max(r, b); // With Blue
                
                if (_greenDarkenWith == 1) g = std::min(g, r); // With Red
                else if (_greenDarkenWith == 2) g = std::min(g, b); // With Blue
                if (_greenLightenWith == 1) g = std::max(g, r); // With Red
                else if (_greenLightenWith == 2) g = std::max(g, b); // With Blue
                
                if (blueDarkenWith_l == 1) b = std::min(b, r); // With Red
                else if (blueDarkenWith_l == 2) b = std::min(b, g); // With Green
                if (_blueLightenWith == 1) b = std::max(b, r); // With Red
                else if (_blueLightenWith == 2) b = std::max(b, g); // With Green
                
                // 5. Channel Replacement
                if (_copyRedSource == 1) r = g; // From Green
                else if (_copyRedSource == 2) r = b; // From Blue
                if (_copyGreenSource == 1) g = r; // From Red
                else if (_copyGreenSource == 2) g = b; // From Blue
                if (_copyBlueSource == 1) b = r; // From Red
                else if (_copyBlueSource == 2) b = g; // From Green
                
                // 6. Channel Removal
                if (_channelRemovalMode == 1 || _channelRemovalMode == 4) r = 0.0f; // Remove Red or All
                if (_channelRemovalMode == 2 || _channelRemovalMode == 4) g = 0.0f; // Remove Green or All
                if (_channelRemovalMode == 3 || _channelRemovalMode == 4) b = 0.0f; // Remove Blue or All
                
                // 7. Output Transform
                if (_outputToCineon) {
                    r = linearToCineon(r);
                    g = linearToCineon(g);
                    b = linearToCineon(b);
                }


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


void ImageScaler::setFilmParams(float fadeCorrection, float globalOffset, float globalShadows, float globalMidtones, float globalHighlights,
                               float redOffset, float redShadows, float redMidtones, float redHighlights,
                               float greenOffset, float greenShadows, float greenMidtones, float greenHighlights,
                               float blueOffset, float blueShadows, float blueMidtones, float blueHighlights,
                               int preset, bool preserveLuminance,
                               float redOutGreenIn, float redOutBlueIn, float greenOutRedIn,
                               float greenOutBlueIn, float blueOutRedIn, float blueOutGreenIn,
                               int redDarkenWith, int redLightenWith, int greenDarkenWith, int greenLightenWith,
                               int blueDarkenWith, int blueLightenWith,
                               int copyRedSource, int copyGreenSource, int copyBlueSource,
                               int channelRemovalMode, bool outputToCineon)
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

    // v1.5.0 channel mixer parameters
    _redOutGreenIn = redOutGreenIn;
    _redOutBlueIn = redOutBlueIn;
    _greenOutRedIn = greenOutRedIn;
    _greenOutBlueIn = greenOutBlueIn;
    _blueOutRedIn = blueOutRedIn;
    _blueOutGreenIn = blueOutGreenIn;

    _redDarkenWith = redDarkenWith;
    _redLightenWith = redLightenWith;
    _greenDarkenWith = greenDarkenWith;
    _greenLightenWith = greenLightenWith;
    _blueDarkenWith = blueDarkenWith;
    _blueLightenWith = blueLightenWith;
    _copyRedSource = copyRedSource;
    _copyGreenSource = copyGreenSource;
    _copyBlueSource = copyBlueSource;
    _channelRemovalMode = channelRemovalMode;
    _outputToCineon = outputToCineon;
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
    
    // Complete v1.4.0 parameter set
    OFX::ChoiceParam* m_PresetMode;
    OFX::DoubleParam* m_FadeCorrection;
    OFX::DoubleParam* m_GlobalOffset;
    OFX::DoubleParam* m_GlobalShadows;
    OFX::DoubleParam* m_GlobalMidtones;
    OFX::DoubleParam* m_GlobalHighlights;
    OFX::BooleanParam* m_PreserveLuminance;

    // v1.5.0 Channel mixer parameters
    OFX::DoubleParam* m_RedOutGreenIn;
    OFX::DoubleParam* m_RedOutBlueIn;
    OFX::DoubleParam* m_GreenOutRedIn;
    OFX::DoubleParam* m_GreenOutBlueIn;
    OFX::DoubleParam* m_BlueOutRedIn;
    OFX::DoubleParam* m_BlueOutGreenIn;

    // Per-channel controls
    OFX::DoubleParam* m_RedOffset;
    OFX::DoubleParam* m_RedShadows;
    OFX::DoubleParam* m_RedMidtones;
    OFX::DoubleParam* m_RedHighlights;
    OFX::DoubleParam* m_GreenOffset;
    OFX::DoubleParam* m_GreenShadows;
    OFX::DoubleParam* m_GreenMidtones;
    OFX::DoubleParam* m_GreenHighlights;
    OFX::DoubleParam* m_BlueOffset;
    OFX::DoubleParam* m_BlueShadows;
    OFX::DoubleParam* m_BlueMidtones;
    OFX::DoubleParam* m_BlueHighlights;
    
    // Channel mixing
    OFX::ChoiceParam* m_RedDarkenWith;
    OFX::ChoiceParam* m_RedLightenWith;
    OFX::ChoiceParam* m_GreenDarkenWith;
    OFX::ChoiceParam* m_GreenLightenWith;
    OFX::ChoiceParam* m_BlueDarkenWith;
    OFX::ChoiceParam* m_BlueLightenWith;
    
    // Channel operations
    OFX::ChoiceParam* m_CopyRedSource;
    OFX::ChoiceParam* m_CopyGreenSource;
    OFX::ChoiceParam* m_CopyBlueSource;
    OFX::ChoiceParam* m_ChannelRemovalMode;
    OFX::BooleanParam* m_OutputToCineon;
    
    // Keep test gain for validation
};

FadedBalancerPlugin::FadedBalancerPlugin(OfxImageEffectHandle p_Handle)
    : ImageEffect(p_Handle)
{
    m_DstClip = fetchClip(kOfxImageEffectOutputClipName);
    m_SrcClip = fetchClip(kOfxImageEffectSimpleSourceClipName);
    
    // Fetch all v1.4.0 parameters
    m_PresetMode = fetchChoiceParam("presetMode");
    m_FadeCorrection = fetchDoubleParam("fadeCorrection");
    m_GlobalOffset = fetchDoubleParam("globalOffset");
    m_GlobalShadows = fetchDoubleParam("globalShadows");
    m_GlobalMidtones = fetchDoubleParam("globalMidtones");
    m_GlobalHighlights = fetchDoubleParam("globalHighlights");
    m_PreserveLuminance = fetchBooleanParam("preserveLuminance");

    // v1.5.0 Channel mixer parameters
    m_RedOutGreenIn = fetchDoubleParam("redOutGreenIn");
    m_RedOutBlueIn = fetchDoubleParam("redOutBlueIn");
    m_GreenOutRedIn = fetchDoubleParam("greenOutRedIn");
    m_GreenOutBlueIn = fetchDoubleParam("greenOutBlueIn");
    m_BlueOutRedIn = fetchDoubleParam("blueOutRedIn");
    m_BlueOutGreenIn = fetchDoubleParam("blueOutGreenIn");

    // Per-channel controls
    m_RedOffset = fetchDoubleParam("redOffset");
    m_RedShadows = fetchDoubleParam("redShadows");
    m_RedMidtones = fetchDoubleParam("redMidtones");
    m_RedHighlights = fetchDoubleParam("redHighlights");
    m_GreenOffset = fetchDoubleParam("greenOffset");
    m_GreenShadows = fetchDoubleParam("greenShadows");
    m_GreenMidtones = fetchDoubleParam("greenMidtones");
    m_GreenHighlights = fetchDoubleParam("greenHighlights");
    m_BlueOffset = fetchDoubleParam("blueOffset");
    m_BlueShadows = fetchDoubleParam("blueShadows");
    m_BlueMidtones = fetchDoubleParam("blueMidtones");
    m_BlueHighlights = fetchDoubleParam("blueHighlights");
    
    // Channel mixing
    m_RedDarkenWith = fetchChoiceParam("redDarkenWith");
    m_RedLightenWith = fetchChoiceParam("redLightenWith");
    m_GreenDarkenWith = fetchChoiceParam("greenDarkenWith");
    m_GreenLightenWith = fetchChoiceParam("greenLightenWith");
    m_BlueDarkenWith = fetchChoiceParam("blueDarkenWith");
    m_BlueLightenWith = fetchChoiceParam("blueLightenWith");
    
    // Channel operations
    m_CopyRedSource = fetchChoiceParam("copyRedSource");
    m_CopyGreenSource = fetchChoiceParam("copyGreenSource");
    m_CopyBlueSource = fetchChoiceParam("copyBlueSource");
    m_ChannelRemovalMode = fetchChoiceParam("channelRemovalMode");
    m_OutputToCineon = fetchBooleanParam("outputToCineon");
    
    // Keep test gain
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
    // Plugin always processes - return false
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

    // Get all parameter values from v1.5.0 set
    double fadeCorrection = 0.0;
    double globalOffset = 0.0, globalShadows = 0.0, globalMidtones = 1.0, globalHighlights = 1.0;
    double redOffset = 0.0, redShadows = 0.0, redMidtones = 1.0, redHighlights = 1.0;
    double greenOffset = 0.0, greenShadows = 0.0, greenMidtones = 1.0, greenHighlights = 1.0;
    double blueOffset = 0.0, blueShadows = 0.0, blueMidtones = 1.0, blueHighlights = 1.0;
    int preset = 0;
    bool preserveLuminance = false;

    // v1.5.0 Channel mixer parameters
    double redOutGreenIn = 0.0, redOutBlueIn = 0.0, greenOutRedIn = 0.0;
    double greenOutBlueIn = 0.0, blueOutRedIn = 0.0, blueOutGreenIn = 0.0;

    int redDarkenWith = 0, redLightenWith = 0, greenDarkenWith = 0, greenLightenWith = 0;
    int blueDarkenWith = 0, blueLightenWith = 0;
    int copyRedSource = 0, copyGreenSource = 0, copyBlueSource = 0;
    int channelRemovalMode = 0;
    bool outputToCineon = false;

    // Fetch all values at current time
    m_FadeCorrection->getValueAtTime(p_Args.time, fadeCorrection);
    m_GlobalOffset->getValueAtTime(p_Args.time, globalOffset);
    m_GlobalShadows->getValueAtTime(p_Args.time, globalShadows);
    m_GlobalMidtones->getValueAtTime(p_Args.time, globalMidtones);
    m_GlobalHighlights->getValueAtTime(p_Args.time, globalHighlights);
    m_PreserveLuminance->getValueAtTime(p_Args.time, preserveLuminance);

    // v1.5.0 Channel mixer parameters
    m_RedOutGreenIn->getValueAtTime(p_Args.time, redOutGreenIn);
    m_RedOutBlueIn->getValueAtTime(p_Args.time, redOutBlueIn);
    m_GreenOutRedIn->getValueAtTime(p_Args.time, greenOutRedIn);
    m_GreenOutBlueIn->getValueAtTime(p_Args.time, greenOutBlueIn);
    m_BlueOutRedIn->getValueAtTime(p_Args.time, blueOutRedIn);
    m_BlueOutGreenIn->getValueAtTime(p_Args.time, blueOutGreenIn);

    m_RedOffset->getValueAtTime(p_Args.time, redOffset);
    m_RedShadows->getValueAtTime(p_Args.time, redShadows);
    m_RedMidtones->getValueAtTime(p_Args.time, redMidtones);
    m_RedHighlights->getValueAtTime(p_Args.time, redHighlights);
    m_GreenOffset->getValueAtTime(p_Args.time, greenOffset);
    m_GreenShadows->getValueAtTime(p_Args.time, greenShadows);
    m_GreenMidtones->getValueAtTime(p_Args.time, greenMidtones);
    m_GreenHighlights->getValueAtTime(p_Args.time, greenHighlights);
    m_BlueOffset->getValueAtTime(p_Args.time, blueOffset);
    m_BlueShadows->getValueAtTime(p_Args.time, blueShadows);
    m_BlueMidtones->getValueAtTime(p_Args.time, blueMidtones);
    m_BlueHighlights->getValueAtTime(p_Args.time, blueHighlights);
    
    m_RedDarkenWith->getValueAtTime(p_Args.time, redDarkenWith);
    m_RedLightenWith->getValueAtTime(p_Args.time, redLightenWith);
    m_GreenDarkenWith->getValueAtTime(p_Args.time, greenDarkenWith);
    m_GreenLightenWith->getValueAtTime(p_Args.time, greenLightenWith);
    m_BlueDarkenWith->getValueAtTime(p_Args.time, blueDarkenWith);
    m_BlueLightenWith->getValueAtTime(p_Args.time, blueLightenWith);
    
    m_CopyRedSource->getValueAtTime(p_Args.time, copyRedSource);
    m_CopyGreenSource->getValueAtTime(p_Args.time, copyGreenSource);
    m_CopyBlueSource->getValueAtTime(p_Args.time, copyBlueSource);
    m_ChannelRemovalMode->getValueAtTime(p_Args.time, channelRemovalMode);
    m_OutputToCineon->getValueAtTime(p_Args.time, outputToCineon);
    m_PresetMode->getValueAtTime(p_Args.time, preset);

    p_ImageScaler.setDstImg(dst.get());
    p_ImageScaler.setSrcImg(src.get());
    p_ImageScaler.setFilmParams((float)fadeCorrection,
                               (float)globalOffset, (float)globalShadows, (float)globalMidtones, (float)globalHighlights,
                               (float)redOffset, (float)redShadows, (float)redMidtones, (float)redHighlights,
                               (float)greenOffset, (float)greenShadows, (float)greenMidtones, (float)greenHighlights,
                               (float)blueOffset, (float)blueShadows, (float)blueMidtones, (float)blueHighlights,
                               preset, preserveLuminance,
                               (float)redOutGreenIn, (float)redOutBlueIn, (float)greenOutRedIn,
                               (float)greenOutBlueIn, (float)blueOutRedIn, (float)blueOutGreenIn,
                               redDarkenWith, redLightenWith, greenDarkenWith, greenLightenWith,
                               blueDarkenWith, blueLightenWith,
                               copyRedSource, copyGreenSource, copyBlueSource,
                               channelRemovalMode, outputToCineon);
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

    // Preset selector - complete v1.4.0 set
    {
        OFX::ChoiceParamDescriptor* param = p_Desc.defineChoiceParam("presetMode");
        param->setLabels("Preset", "Preset", "Preset");
        param->appendOption("None");
        param->appendOption("Red Compress Mid");
        param->appendOption("Balanced Aggregate");
        param->appendOption("Red Compress Hi Lift");
        param->appendOption("Red Comp Blue Tweak");
        param->appendOption("Heavy Red Crush");
        param->appendOption("Mild Corrective");
        param->appendOption("Neutral Red Mid Tweak");
        param->appendOption("Strong Red Compress");
        param->appendOption("Neg Offset Blue Cut");
        param->appendOption("Highlight Lift Blue Shadow");
        param->setDefault(0);
        param->setHint("Starting looks for faded film");
        page->addChild(*param);
    }

    // Main controls
    {
        OFX::DoubleParamDescriptor* param = p_Desc.defineDoubleParam("fadeCorrection");
        param->setLabels("✨ Fade Correction", "✨ Fade Correction", "✨ Fade Correction");
        param->setScriptName("fadeCorrection");
        param->setHint("Restore contrast & color fade");
        param->setDefault(0.0);
        param->setRange(0.0, 1.0);
        param->setIncrement(0.001);
        param->setDisplayRange(0.0, 1.0);
        page->addChild(*param);
    }

    // Global controls
    {
        OFX::DoubleParamDescriptor* param = p_Desc.defineDoubleParam("globalOffset");
        param->setLabels("🌐 Global Offset", "🌐 Global Offset", "🌐 Global Offset");
        param->setScriptName("globalOffset");
        param->setHint("Raise or lower whole image");
        param->setDefault(0.0);
        param->setRange(-0.5, 0.5);
        param->setIncrement(0.001);
        param->setDisplayRange(-0.5, 0.5);
        page->addChild(*param);
    }

    {
        OFX::DoubleParamDescriptor* param = p_Desc.defineDoubleParam("globalShadows");
        param->setLabels("🌑 Global Shadows", "🌑 Global Shadows", "🌑 Global Shadows");
        param->setScriptName("globalShadows");
        param->setHint("Lift or deepen shadows");
        param->setDefault(0.0);
        param->setRange(-0.5, 0.5);
        param->setIncrement(0.001);
        param->setDisplayRange(-0.5, 0.5);
        page->addChild(*param);
    }

    {
        OFX::DoubleParamDescriptor* param = p_Desc.defineDoubleParam("globalMidtones");
        param->setLabels("🌓 Global Midtones", "🌓 Global Midtones", "🌓 Global Midtones");
        param->setScriptName("globalMidtones");
        param->setHint("Adjust mid contrast");
        param->setDefault(1.0);
        param->setRange(0.1, 3.0);
        param->setIncrement(0.001);
        param->setDisplayRange(0.1, 3.0);
        page->addChild(*param);
    }

    {
        OFX::DoubleParamDescriptor* param = p_Desc.defineDoubleParam("globalHighlights");
        param->setLabels("🌕 Global Highlights", "🌕 Global Highlights", "🌕 Global Highlights");
        param->setScriptName("globalHighlights");
        param->setHint("Lift or tame highlights");
        param->setDefault(1.0);
        param->setRange(0.1, 3.0);
        param->setIncrement(0.001);
        param->setDisplayRange(0.1, 3.0);
        page->addChild(*param);
    }

    {
        OFX::BooleanParamDescriptor* param = p_Desc.defineBooleanParam("preserveLuminance");
        param->setLabels("⚖️ Preserve Luminance", "⚖️ Preserve Luminance", "⚖️ Preserve Luminance");
        param->setScriptName("preserveLuminance");
        param->setHint("Keep overall brightness");
        param->setDefault(false);
        page->addChild(*param);
    }

    // Red channel controls
    {
        OFX::DoubleParamDescriptor* param = p_Desc.defineDoubleParam("redOffset");
        param->setLabels("🔴 Red Offset", "🔴 Red Offset", "🔴 Red Offset");
        param->setScriptName("redOffset");
        param->setHint("Shift red overall");
        param->setDefault(0.0);
        param->setRange(-0.5, 0.5);
        param->setIncrement(0.001);
        param->setDisplayRange(-0.5, 0.5);
        page->addChild(*param);
    }

    {
        OFX::DoubleParamDescriptor* param = p_Desc.defineDoubleParam("redShadows");
        param->setLabels("🔴 Red Shadows", "🔴 Red Shadows", "🔴 Red Shadows");
        param->setScriptName("redShadows");
        param->setHint("Correct red in shadows");
        param->setDefault(0.0);
        param->setRange(-0.5, 0.5);
        param->setIncrement(0.001);
        param->setDisplayRange(-0.5, 0.5);
        page->addChild(*param);
    }

    {
        OFX::DoubleParamDescriptor* param = p_Desc.defineDoubleParam("redMidtones");
        param->setLabels("🔴 Red Midtones", "🔴 Red Midtones", "🔴 Red Midtones");
        param->setScriptName("redMidtones");
        param->setHint("Compress / expand red mids");
        param->setDefault(1.0);
        param->setRange(0.1, 3.0);
        param->setIncrement(0.001);
        param->setDisplayRange(0.1, 3.0);
        page->addChild(*param);
    }

    {
        OFX::DoubleParamDescriptor* param = p_Desc.defineDoubleParam("redHighlights");
        param->setLabels("🔴 Red Highlights", "🔴 Red Highlights", "🔴 Red Highlights");
        param->setScriptName("redHighlights");
        param->setHint("Adjust red in highlights");
        param->setDefault(1.0);
        param->setRange(0.1, 3.0);
        param->setIncrement(0.001);
        param->setDisplayRange(0.1, 3.0);
        page->addChild(*param);
    }

    // Green channel controls
    {
        OFX::DoubleParamDescriptor* param = p_Desc.defineDoubleParam("greenOffset");
        param->setLabels("🟢 Green Offset", "🟢 Green Offset", "🟢 Green Offset");
        param->setScriptName("greenOffset");
        param->setHint("Shift green overall");
        param->setDefault(0.0);
        param->setRange(-0.5, 0.5);
        param->setIncrement(0.001);
        param->setDisplayRange(-0.5, 0.5);
        page->addChild(*param);
    }

    {
        OFX::DoubleParamDescriptor* param = p_Desc.defineDoubleParam("greenShadows");
        param->setLabels("🟢 Green Shadows", "🟢 Green Shadows", "🟢 Green Shadows");
        param->setScriptName("greenShadows");
        param->setHint("Correct green in shadows");
        param->setDefault(0.0);
        param->setRange(-0.5, 0.5);
        param->setIncrement(0.001);
        param->setDisplayRange(-0.5, 0.5);
        page->addChild(*param);
    }

    {
        OFX::DoubleParamDescriptor* param = p_Desc.defineDoubleParam("greenMidtones");
        param->setLabels("🟢 Green Midtones", "🟢 Green Midtones", "🟢 Green Midtones");
        param->setScriptName("greenMidtones");
        param->setHint("Adjust green mids");
        param->setDefault(1.0);
        param->setRange(0.1, 3.0);
        param->setIncrement(0.001);
        param->setDisplayRange(0.1, 3.0);
        page->addChild(*param);
    }

    {
        OFX::DoubleParamDescriptor* param = p_Desc.defineDoubleParam("greenHighlights");
        param->setLabels("🟢 Green Highlights", "🟢 Green Highlights", "🟢 Green Highlights");
        param->setScriptName("greenHighlights");
        param->setHint("Adjust green highlights");
        param->setDefault(1.0);
        param->setRange(0.1, 3.0);
        param->setIncrement(0.001);
        param->setDisplayRange(0.1, 3.0);
        page->addChild(*param);
    }

    // Blue channel controls
    {
        OFX::DoubleParamDescriptor* param = p_Desc.defineDoubleParam("blueOffset");
        param->setLabels("🔵 Blue Offset", "🔵 Blue Offset", "🔵 Blue Offset");
        param->setScriptName("blueOffset");
        param->setHint("Shift blue overall");
        param->setDefault(0.0);
        param->setRange(-0.5, 0.5);
        param->setIncrement(0.001);
        param->setDisplayRange(-0.5, 0.5);
        page->addChild(*param);
    }

    {
        OFX::DoubleParamDescriptor* param = p_Desc.defineDoubleParam("blueShadows");
        param->setLabels("🔵 Blue Shadows", "🔵 Blue Shadows", "🔵 Blue Shadows");
        param->setScriptName("blueShadows");
        param->setHint("Correct blue in shadows");
        param->setDefault(0.0);
        param->setRange(-0.5, 0.5);
        param->setIncrement(0.001);
        param->setDisplayRange(-0.5, 0.5);
        page->addChild(*param);
    }

    {
        OFX::DoubleParamDescriptor* param = p_Desc.defineDoubleParam("blueMidtones");
        param->setLabels("🔵 Blue Midtones", "🔵 Blue Midtones", "🔵 Blue Midtones");
        param->setScriptName("blueMidtones");
        param->setHint("Adjust blue mids");
        param->setDefault(1.0);
        param->setRange(0.1, 3.0);
        param->setIncrement(0.001);
        param->setDisplayRange(0.1, 3.0);
        page->addChild(*param);
    }

    {
        OFX::DoubleParamDescriptor* param = p_Desc.defineDoubleParam("blueHighlights");
        param->setLabels("🔵 Blue Highlights", "🔵 Blue Highlights", "🔵 Blue Highlights");
        param->setScriptName("blueHighlights");
        param->setHint("Adjust blue highlights");
        param->setDefault(1.0);
        param->setRange(0.1, 3.0);
        param->setIncrement(0.001);
        param->setDisplayRange(0.1, 3.0);
        page->addChild(*param);
    }

    // v1.5.0 Channel Mixer - RGB matrix for highlight recovery
    {
        OFX::DoubleParamDescriptor* param = p_Desc.defineDoubleParam("redOutGreenIn");
        param->setLabels("🔴📈 Red from G", "🔴📈 Red from G", "🔴📈 Red from G");
        param->setScriptName("redOutGreenIn");
        param->setHint("Boost red highlights using green");
        param->setDefault(0.0);
        param->setRange(-2.0, 2.0);
        param->setIncrement(0.001);
        param->setDisplayRange(-2.0, 2.0);
        page->addChild(*param);
    }
    {
        OFX::DoubleParamDescriptor* param = p_Desc.defineDoubleParam("redOutBlueIn");
        param->setLabels("🔴📈 Red from B", "🔴📈 Red from B", "🔴📈 Red from B");
        param->setScriptName("redOutBlueIn");
        param->setHint("Boost red highlights using blue");
        param->setDefault(0.0);
        param->setRange(-2.0, 2.0);
        param->setIncrement(0.001);
        param->setDisplayRange(-2.0, 2.0);
        page->addChild(*param);
    }
    {
        OFX::DoubleParamDescriptor* param = p_Desc.defineDoubleParam("greenOutRedIn");
        param->setLabels("🟢📈 Green from R", "🟢📈 Green from R", "🟢📈 Green from R");
        param->setScriptName("greenOutRedIn");
        param->setHint("Boost green highlights using red");
        param->setDefault(0.0);
        param->setRange(-2.0, 2.0);
        param->setIncrement(0.001);
        param->setDisplayRange(-2.0, 2.0);
        page->addChild(*param);
    }
    {
        OFX::DoubleParamDescriptor* param = p_Desc.defineDoubleParam("greenOutBlueIn");
        param->setLabels("🟢📈 Green from B", "🟢📈 Green from B", "🟢📈 Green from B");
        param->setScriptName("greenOutBlueIn");
        param->setHint("Boost green highlights using blue");
        param->setDefault(0.0);
        param->setRange(-2.0, 2.0);
        param->setIncrement(0.001);
        param->setDisplayRange(-2.0, 2.0);
        page->addChild(*param);
    }
    {
        OFX::DoubleParamDescriptor* param = p_Desc.defineDoubleParam("blueOutRedIn");
        param->setLabels("🔵📈 Blue from R", "🔵📈 Blue from R", "🔵📈 Blue from R");
        param->setScriptName("blueOutRedIn");
        param->setHint("Boost blue highlights using red");
        param->setDefault(0.0);
        param->setRange(-2.0, 2.0);
        param->setIncrement(0.001);
        param->setDisplayRange(-2.0, 2.0);
        page->addChild(*param);
    }
    {
        OFX::DoubleParamDescriptor* param = p_Desc.defineDoubleParam("blueOutGreenIn");
        param->setLabels("🔵📈 Blue from G", "🔵📈 Blue from G", "🔵📈 Blue from G");
        param->setScriptName("blueOutGreenIn");
        param->setHint("Boost blue highlights using green");
        param->setDefault(0.0);
        param->setRange(-2.0, 2.0);
        param->setIncrement(0.001);
        param->setDisplayRange(-2.0, 2.0);
        page->addChild(*param);
    }

    {
        OFX::BooleanParamDescriptor* param = p_Desc.defineBooleanParam("preserveLuminance");
        param->setLabels("⚖️ Preserve Luminance", "⚖️ Preserve Luminance", "⚖️ Preserve Luminance");
        param->setScriptName("preserveLuminance");
        param->setHint("Keep overall brightness");
        param->setDefault(false);
        page->addChild(*param);
    }

    // Channel mixing controls
    {
        OFX::ChoiceParamDescriptor* param = p_Desc.defineChoiceParam("redDarkenWith");
        param->setLabels("🔴🌙 Red Darken", "🔴🌙 Red Darken", "🔴🌙 Red Darken");
        param->setScriptName("redDarkenWith");
        param->appendOption("None");
        param->appendOption("With Green");
        param->appendOption("With Blue");
        param->setDefault(0);
        param->setHint("Red takes darker value");
        page->addChild(*param);
    }

    {
        OFX::ChoiceParamDescriptor* param = p_Desc.defineChoiceParam("redLightenWith");
        param->setLabels("🔴☀️ Red Lighten", "🔴☀️ Red Lighten", "🔴☀️ Red Lighten");
        param->setScriptName("redLightenWith");
        param->appendOption("None");
        param->appendOption("With Green");
        param->appendOption("With Blue");
        param->setDefault(0);
        param->setHint("Red takes lighter value");
        page->addChild(*param);
    }

    {
        OFX::ChoiceParamDescriptor* param = p_Desc.defineChoiceParam("greenDarkenWith");
        param->setLabels("🟢🌙 Green Darken", "🟢🌙 Green Darken", "🟢🌙 Green Darken");
        param->setScriptName("greenDarkenWith");
        param->appendOption("None");
        param->appendOption("With Red");
        param->appendOption("With Blue");
        param->setDefault(0);
        param->setHint("Green takes darker value");
        page->addChild(*param);
    }

    {
        OFX::ChoiceParamDescriptor* param = p_Desc.defineChoiceParam("greenLightenWith");
        param->setLabels("🟢☀️ Green Lighten", "🟢☀️ Green Lighten", "🟢☀️ Green Lighten");
        param->setScriptName("greenLightenWith");
        param->appendOption("None");
        param->appendOption("With Red");
        param->appendOption("With Blue");
        param->setDefault(0);
        param->setHint("Green takes lighter value");
        page->addChild(*param);
    }

    {
        OFX::ChoiceParamDescriptor* param = p_Desc.defineChoiceParam("blueDarkenWith");
        param->setLabels("🔵🌙 Blue Darken", "🔵🌙 Blue Darken", "🔵🌙 Blue Darken");
        param->setScriptName("blueDarkenWith");
        param->appendOption("None");
        param->appendOption("With Red");
        param->appendOption("With Green");
        param->setDefault(0);
        param->setHint("Blue takes darker value");
        page->addChild(*param);
    }

    {
        OFX::ChoiceParamDescriptor* param = p_Desc.defineChoiceParam("blueLightenWith");
        param->setLabels("🔵☀️ Blue Lighten", "🔵☀️ Blue Lighten", "🔵☀️ Blue Lighten");
        param->setScriptName("blueLightenWith");
        param->appendOption("None");
        param->appendOption("With Red");
        param->appendOption("With Green");
        param->setDefault(0);
        param->setHint("Blue takes lighter value");
        page->addChild(*param);
    }

    // Channel operations
    {
        OFX::ChoiceParamDescriptor* param = p_Desc.defineChoiceParam("copyRedSource");
        param->setLabels("🔴↔ Replace Red", "🔴↔ Replace Red", "🔴↔ Replace Red");
        param->setScriptName("copyRedSource");
        param->appendOption("None");
        param->appendOption("With Green");
        param->appendOption("With Blue");
        param->setDefault(0);
        param->setHint("Copy other channel into red");
        page->addChild(*param);
    }

    {
        OFX::ChoiceParamDescriptor* param = p_Desc.defineChoiceParam("copyGreenSource");
        param->setLabels("🟢↔ Replace Green", "🟢↔ Replace Green", "🟢↔ Replace Green");
        param->setScriptName("copyGreenSource");
        param->appendOption("None");
        param->appendOption("With Red");
        param->appendOption("With Blue");
        param->setDefault(0);
        param->setHint("Copy other channel into green");
        page->addChild(*param);
    }

    {
        OFX::ChoiceParamDescriptor* param = p_Desc.defineChoiceParam("copyBlueSource");
        param->setLabels("🔵↔ Replace Blue", "🔵↔ Replace Blue", "🔵↔ Replace Blue");
        param->setScriptName("copyBlueSource");
        param->appendOption("None");
        param->appendOption("With Red");
        param->appendOption("With Green");
        param->setDefault(0);
        param->setHint("Copy other channel into blue");
        page->addChild(*param);
    }

    {
        OFX::ChoiceParamDescriptor* param = p_Desc.defineChoiceParam("channelRemovalMode");
        param->setLabels("🗑️ Channel Removal", "🗑️ Channel Removal", "🗑️ Channel Removal");
        param->setScriptName("channelRemovalMode");
        param->appendOption("None");
        param->appendOption("Remove Red");
        param->appendOption("Remove Green");
        param->appendOption("Remove Blue");
        param->appendOption("Remove All");
        param->setDefault(0);
        param->setHint("Mute channel(s) for check");
        page->addChild(*param);
    }

    {
        OFX::BooleanParamDescriptor* param = p_Desc.defineBooleanParam("outputToCineon");
        param->setLabels("🎞️ Output to Cineon Log", "🎞️ Output to Cineon Log", "🎞️ Output to Cineon Log");
        param->setScriptName("outputToCineon");
        param->setHint("View in Cineon log space");
        param->setDefault(false);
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

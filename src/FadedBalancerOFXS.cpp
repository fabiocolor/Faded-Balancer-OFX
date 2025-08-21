#include <cstring>
#include <cmath>
#include <algorithm>
#include "ofxImageEffect.h"
#include "ofxCore.h"

#define kPluginName "Faded Balancer"
#define kPluginGrouping "Color"
#define kPluginDescription "DaVinci DCTL-based RGB rebalance for faded film scans"
#define kPluginIdentifier "com.fabiocolor.FadedBalancer"
#define kPluginVersionMajor 2
#define kPluginVersionMinor 0

// DCTL Algorithm Helper Functions
inline float safe_pow(float x, float y) {
    return powf(std::max(x, 1e-9f), y);
}

struct float3 {
    float x, y, z;
    float3(float _x = 0.0f, float _y = 0.0f, float _z = 0.0f) : x(_x), y(_y), z(_z) {}
    float3 operator+(const float3& other) const { return float3(x + other.x, y + other.y, z + other.z); }
    float3 operator*(const float3& other) const { return float3(x * other.x, y * other.y, z * other.z); }
    float3 operator*(float s) const { return float3(x * s, y * s, z * s); }
    float3& operator+=(const float3& other) { x += other.x; y += other.y; z += other.z; return *this; }
    float3& operator*=(const float3& other) { x *= other.x; y *= other.y; z *= other.z; return *this; }
    float3& operator*=(float s) { x *= s; y *= s; z *= s; return *this; }
};

inline float3 applyLGGO(float3 col, float3 offset, float3 shadows, float3 midtones, float3 highlights) {
    col += offset;
    col += shadows;
    col.x = safe_pow(col.x, 1.0f / midtones.x);
    col.y = safe_pow(col.y, 1.0f / midtones.y);
    col.z = safe_pow(col.z, 1.0f / midtones.z);
    col *= highlights;
    return col;
}

inline float3 applyFadeCorrection(float3 col, float fadeCorrection) {
    if (fadeCorrection > 0.0f) {
        float luma = col.x * 0.2126f + col.y * 0.7152f + col.z * 0.0722f;
        float contrastedLuma = luma * luma * (3.0f - 2.0f * luma);
        float finalLuma = luma + (contrastedLuma - luma) * fadeCorrection;
        float3 lumaColor(luma, luma, luma);
        float satScale = 1.0f + fadeCorrection;
        float3 saturatedCol = lumaColor + (col + lumaColor * (-1.0f)) * satScale;
        col = col + (saturatedCol + col * (-1.0f)) * fadeCorrection;
        float newLuma = col.x * 0.2126f + col.y * 0.7152f + col.z * 0.0722f;
        if (newLuma > 1e-9f) col *= finalLuma / newLuma;
    }
    return col;
}

// Main DCTL transform implementation (simplified for core functionality)
float3 transform(float3 rgb, float fadeCorrection, float redMidtones, float redHighlights, 
                float globalOffset, float globalHighlights, bool blueDarkenWithGreen) {
    
    // 1. Global Adjust
    rgb = applyLGGO(rgb, float3(globalOffset), float3(0.0f), float3(1.0f), float3(globalHighlights));
    
    // 2. Fade Correction
    rgb = applyFadeCorrection(rgb, fadeCorrection);
    
    // 3. Red channel per-channel adjust (key for film restoration)
    float3 redAdjustment = applyLGGO(rgb, float3(0.0f), float3(0.0f), 
                                    float3(redMidtones, 1.0f, 1.0f), 
                                    float3(redHighlights, 1.0f, 1.0f));
    rgb.x = redAdjustment.x;
    
    // 4. Blue darken with green (common preset operation)
    if (blueDarkenWithGreen) {
        rgb.z = std::min(rgb.z, rgb.y);
    }
    
    return rgb;
}

// Global suites
OfxHost *gHost = nullptr;
OfxPropertySuiteV1 *gPropertySuite = nullptr;
OfxImageEffectSuiteV1 *gImageEffectSuite = nullptr;

// Main plugin functions
static OfxStatus createInstance(OfxImageEffectHandle instance) {
    return kOfxStatOK;
}

static OfxStatus destroyInstance(OfxImageEffectHandle instance) {
    return kOfxStatOK;
}

static OfxStatus render(OfxImageEffectHandle instance, OfxPropertySetHandle inArgs, OfxPropertySetHandle outArgs) {
    // Get the render window and time
    double time;
    OfxRectI renderWindow;
    gPropertySuite->propGetDouble(inArgs, kOfxPropTime, 0, &time);
    gPropertySuite->propGetIntN(inArgs, kOfxImageEffectPropRenderWindow, 4, &renderWindow.x1);
    
    // Get clips
    OfxImageClipHandle sourceClip, outputClip;
    gImageEffectSuite->clipGetHandle(instance, kOfxImageEffectSimpleSourceClipName, &sourceClip, nullptr);
    gImageEffectSuite->clipGetHandle(instance, kOfxImageEffectOutputClipName, &outputClip, nullptr);
    
    // Get images
    OfxPropertySetHandle sourceImg = nullptr, outputImg = nullptr;
    gImageEffectSuite->clipGetImage(sourceClip, time, nullptr, &sourceImg);
    gImageEffectSuite->clipGetImage(outputClip, time, nullptr, &outputImg);
    
    if (!sourceImg || !outputImg) {
        return kOfxStatFailed;
    }
    
    // Get image data
    void *srcPtr, *dstPtr;
    OfxRectI srcBounds, dstBounds;
    int srcRowBytes, dstRowBytes;
    
    gPropertySuite->propGetPointer(sourceImg, kOfxImagePropData, 0, &srcPtr);
    gPropertySuite->propGetPointer(outputImg, kOfxImagePropData, 0, &dstPtr);
    gPropertySuite->propGetIntN(sourceImg, kOfxImagePropBounds, 4, &srcBounds.x1);
    gPropertySuite->propGetIntN(outputImg, kOfxImagePropBounds, 4, &dstBounds.x1);
    gPropertySuite->propGetInt(sourceImg, kOfxImagePropRowBytes, 0, &srcRowBytes);
    gPropertySuite->propGetInt(outputImg, kOfxImagePropRowBytes, 0, &dstRowBytes);
    
    // Get parameters
    OfxParamSetHandle paramSet;
    gImageEffectSuite->getParamSet(instance, &paramSet);
    
    OfxParamHandle fadeParam, redMidParam, redHiParam, globalOffsetParam, globalHiParam, blueParam;
    gImageEffectSuite->paramGetHandle(paramSet, "fadeCorrection", &fadeParam, nullptr);
    gImageEffectSuite->paramGetHandle(paramSet, "redMidtones", &redMidParam, nullptr);
    gImageEffectSuite->paramGetHandle(paramSet, "redHighlights", &redHiParam, nullptr);
    gImageEffectSuite->paramGetHandle(paramSet, "globalOffset", &globalOffsetParam, nullptr);
    gImageEffectSuite->paramGetHandle(paramSet, "globalHighlights", &globalHiParam, nullptr);
    gImageEffectSuite->paramGetHandle(paramSet, "blueDarkenWithGreen", &blueParam, nullptr);
    
    double fadeCorrection = 0.0, redMidtones = 1.0, redHighlights = 1.0;
    double globalOffset = 0.0, globalHighlights = 1.0;
    int blueDarken = 0;
    
    if (fadeParam) gImageEffectSuite->paramGetValueAtTime(fadeParam, time, &fadeCorrection);
    if (redMidParam) gImageEffectSuite->paramGetValueAtTime(redMidParam, time, &redMidtones);
    if (redHiParam) gImageEffectSuite->paramGetValueAtTime(redHiParam, time, &redHighlights);
    if (globalOffsetParam) gImageEffectSuite->paramGetValueAtTime(globalOffsetParam, time, &globalOffset);
    if (globalHiParam) gImageEffectSuite->paramGetValueAtTime(globalHiParam, time, &globalHighlights);
    if (blueParam) gImageEffectSuite->paramGetValueAtTime(blueParam, time, &blueDarken);
    
    // Process pixels
    for (int y = renderWindow.y1; y < renderWindow.y2; y++) {
        float* srcRow = (float*)((char*)srcPtr + (y - srcBounds.y1) * srcRowBytes);
        float* dstRow = (float*)((char*)dstPtr + (y - dstBounds.y1) * dstRowBytes);
        
        for (int x = renderWindow.x1; x < renderWindow.x2; x++) {
            int pixelIndex = (x - srcBounds.x1) * 4;
            
            float3 rgb(srcRow[pixelIndex], srcRow[pixelIndex + 1], srcRow[pixelIndex + 2]);
            float alpha = srcRow[pixelIndex + 3];
            
            // Apply DCTL transform
            rgb = transform(rgb, fadeCorrection, redMidtones, redHighlights, 
                          globalOffset, globalHighlights, blueDarken > 0);
            
            // Clamp and output
            int dstPixelIndex = (x - dstBounds.x1) * 4;
            dstRow[dstPixelIndex] = std::max(0.0f, std::min(1.0f, rgb.x));
            dstRow[dstPixelIndex + 1] = std::max(0.0f, std::min(1.0f, rgb.y));
            dstRow[dstPixelIndex + 2] = std::max(0.0f, std::min(1.0f, rgb.z));
            dstRow[dstPixelIndex + 3] = alpha;
        }
    }
    
    // Release images
    gImageEffectSuite->clipReleaseImage(sourceImg);
    gImageEffectSuite->clipReleaseImage(outputImg);
    
    return kOfxStatOK;
}

static OfxStatus describe(OfxImageEffectHandle descriptor) {
    // Set plugin properties
    gPropertySuite->propSetString(descriptor, kOfxPropLabel, 0, kPluginName);
    gPropertySuite->propSetString(descriptor, kOfxImageEffectPluginPropGrouping, 0, kPluginGrouping);
    gPropertySuite->propSetString(descriptor, kOfxPropPluginDescription, 0, kPluginDescription);
    
    // Set supported contexts
    gPropertySuite->propSetString(descriptor, kOfxImageEffectPropSupportedContexts, 0, kOfxImageEffectContextFilter);
    
    // Set supported pixel depths
    gPropertySuite->propSetString(descriptor, kOfxImageEffectPropSupportedPixelDepths, 0, kOfxBitDepthFloat);
    gPropertySuite->propSetString(descriptor, kOfxImageEffectPropSupportedPixelDepths, 1, kOfxBitDepthUShort);
    gPropertySuite->propSetString(descriptor, kOfxImageEffectPropSupportedPixelDepths, 2, kOfxBitDepthUByte);
    
    return kOfxStatOK;
}

static OfxStatus describeInContext(OfxImageEffectHandle descriptor, const char* context) {
    // Define source clip
    OfxPropertySetHandle sourceClip;
    gImageEffectSuite->clipDefine(descriptor, kOfxImageEffectSimpleSourceClipName, &sourceClip);
    gPropertySuite->propSetString(sourceClip, kOfxImageEffectPropSupportedComponents, 0, kOfxImageComponentRGBA);
    gPropertySuite->propSetString(sourceClip, kOfxImageEffectPropSupportedComponents, 1, kOfxImageComponentRGB);
    
    // Define output clip
    OfxPropertySetHandle outputClip;
    gImageEffectSuite->clipDefine(descriptor, kOfxImageEffectOutputClipName, &outputClip);
    gPropertySuite->propSetString(outputClip, kOfxImageEffectPropSupportedComponents, 0, kOfxImageComponentRGBA);
    gPropertySuite->propSetString(outputClip, kOfxImageEffectPropSupportedComponents, 1, kOfxImageComponentRGB);
    
    // Define parameters
    OfxParamSetHandle paramSet;
    gImageEffectSuite->getParamSet(descriptor, &paramSet);
    
    // Fade Correction
    OfxPropertySetHandle fadeParam;
    gImageEffectSuite->paramDefine(paramSet, kOfxParamTypeDouble, "fadeCorrection", &fadeParam);
    gPropertySuite->propSetString(fadeParam, kOfxPropLabel, 0, "✨ Fade Correction");
    gPropertySuite->propSetDouble(fadeParam, kOfxParamPropDefault, 0, 0.0);
    gPropertySuite->propSetDouble(fadeParam, kOfxParamPropMin, 0, 0.0);
    gPropertySuite->propSetDouble(fadeParam, kOfxParamPropMax, 0, 1.0);
    gPropertySuite->propSetDouble(fadeParam, kOfxParamPropIncrement, 0, 0.001);
    
    // Red Midtones
    OfxPropertySetHandle redMidParam;
    gImageEffectSuite->paramDefine(paramSet, kOfxParamTypeDouble, "redMidtones", &redMidParam);
    gPropertySuite->propSetString(redMidParam, kOfxPropLabel, 0, "🔴 Red Midtones");
    gPropertySuite->propSetDouble(redMidParam, kOfxParamPropDefault, 0, 1.0);
    gPropertySuite->propSetDouble(redMidParam, kOfxParamPropMin, 0, 0.1);
    gPropertySuite->propSetDouble(redMidParam, kOfxParamPropMax, 0, 3.0);
    gPropertySuite->propSetDouble(redMidParam, kOfxParamPropIncrement, 0, 0.001);
    
    // Red Highlights
    OfxPropertySetHandle redHiParam;
    gImageEffectSuite->paramDefine(paramSet, kOfxParamTypeDouble, "redHighlights", &redHiParam);
    gPropertySuite->propSetString(redHiParam, kOfxPropLabel, 0, "🔴 Red Highlights");
    gPropertySuite->propSetDouble(redHiParam, kOfxParamPropDefault, 0, 1.0);
    gPropertySuite->propSetDouble(redHiParam, kOfxParamPropMin, 0, 0.1);
    gPropertySuite->propSetDouble(redHiParam, kOfxParamPropMax, 0, 3.0);
    gPropertySuite->propSetDouble(redHiParam, kOfxParamPropIncrement, 0, 0.001);
    
    // Global Offset
    OfxPropertySetHandle globalOffsetParam;
    gImageEffectSuite->paramDefine(paramSet, kOfxParamTypeDouble, "globalOffset", &globalOffsetParam);
    gPropertySuite->propSetString(globalOffsetParam, kOfxPropLabel, 0, "🌐 Global Offset");
    gPropertySuite->propSetDouble(globalOffsetParam, kOfxParamPropDefault, 0, 0.0);
    gPropertySuite->propSetDouble(globalOffsetParam, kOfxParamPropMin, 0, -0.5);
    gPropertySuite->propSetDouble(globalOffsetParam, kOfxParamPropMax, 0, 0.5);
    gPropertySuite->propSetDouble(globalOffsetParam, kOfxParamPropIncrement, 0, 0.001);
    
    // Global Highlights
    OfxPropertySetHandle globalHiParam;
    gImageEffectSuite->paramDefine(paramSet, kOfxParamTypeDouble, "globalHighlights", &globalHiParam);
    gPropertySuite->propSetString(globalHiParam, kOfxPropLabel, 0, "🌕 Global Highlights");
    gPropertySuite->propSetDouble(globalHiParam, kOfxParamPropDefault, 0, 1.0);
    gPropertySuite->propSetDouble(globalHiParam, kOfxParamPropMin, 0, 0.1);
    gPropertySuite->propSetDouble(globalHiParam, kOfxParamPropMax, 0, 3.0);
    gPropertySuite->propSetDouble(globalHiParam, kOfxParamPropIncrement, 0, 0.001);
    
    // Blue Darken with Green
    OfxPropertySetHandle blueParam;
    gImageEffectSuite->paramDefine(paramSet, kOfxParamTypeBoolean, "blueDarkenWithGreen", &blueParam);
    gPropertySuite->propSetString(blueParam, kOfxPropLabel, 0, "🔵🌙 Blue Darken with Green");
    gPropertySuite->propSetInt(blueParam, kOfxParamPropDefault, 0, 0);
    
    return kOfxStatOK;
}

// Main plugin entry point
static OfxStatus pluginMain(const char *action, const void *handle, OfxPropertySetHandle inArgs, OfxPropertySetHandle outArgs) {
    if (!strcmp(action, kOfxActionLoad)) {
        return kOfxStatOK;
    } else if (!strcmp(action, kOfxActionUnload)) {
        return kOfxStatOK;
    } else if (!strcmp(action, kOfxActionDescribe)) {
        return describe((OfxImageEffectHandle)handle);
    } else if (!strcmp(action, kOfxImageEffectActionDescribeInContext)) {
        char *context;
        gPropertySuite->propGetString(inArgs, kOfxImageEffectPropContext, 0, &context);
        return describeInContext((OfxImageEffectHandle)handle, context);
    } else if (!strcmp(action, kOfxActionCreateInstance)) {
        return createInstance((OfxImageEffectHandle)handle);
    } else if (!strcmp(action, kOfxActionDestroyInstance)) {
        return destroyInstance((OfxImageEffectHandle)handle);
    } else if (!strcmp(action, kOfxImageEffectActionRender)) {
        return render((OfxImageEffectHandle)handle, inArgs, outArgs);
    }
    
    return kOfxStatReplyDefault;
}

static void setHost(OfxHost *host) {
    gHost = host;
    gHost->fetchSuite(gHost->host, kOfxPropertySuite, 1, (void**)&gPropertySuite);
    gHost->fetchSuite(gHost->host, kOfxImageEffectSuite, 1, (void**)&gImageEffectSuite);
}

// Plugin definition
static OfxPlugin gFadedBalancerPlugin = {
    kOfxImageEffectPluginApi,
    1,
    kPluginIdentifier,
    kPluginVersionMajor,
    kPluginVersionMinor,
    setHost,
    pluginMain
};

// Export functions
extern "C" {
    OfxExport int OfxGetNumberOfPlugins(void) {
        return 1;
    }
    
    OfxExport OfxPlugin* OfxGetPlugin(int nth) {
        if (nth == 0) return &gFadedBalancerPlugin;
        return nullptr;
    }
}

class FadedBalancerProcessor : public ImageProcessor
{
public:
    explicit FadedBalancerProcessor(ImageEffect& p_Instance);
    
    virtual void multiThreadProcessImages(OfxRectI p_ProcWindow);
    
    void setSrcImg(Image* p_SrcImg);
    void setParams(
        // Preset
        int presetMode,
        // Global controls
        float fadeCorrection, float globalOffset, float globalShadows, float globalMidtones, float globalHighlights,
        bool preserveLuminance,
        // Per-channel controls
        float redOffset, float redShadows, float redMidtones, float redHighlights,
        float greenOffset, float greenShadows, float greenMidtones, float greenHighlights,
        float blueOffset, float blueShadows, float blueMidtones, float blueHighlights,
        // Channel mixer
        float redOutRedIn, float redOutGreenIn, float redOutBlueIn,
        float greenOutRedIn, float greenOutGreenIn, float greenOutBlueIn,
        float blueOutRedIn, float blueOutGreenIn, float blueOutBlueIn,
        // Darken/Lighten
        int redDarkenWith, int redLightenWith, int greenDarkenWith, int greenLightenWith,
        int blueDarkenWith, int blueLightenWith,
        // Replace/Remove/Output
        int copyRedSource, int copyGreenSource, int copyBlueSource,
        int channelRemovalMode, bool outputToCineon
    );

private:
    Image* _srcImg;
    
    // Preset
    int _presetMode;
    
    // Global controls
    float _fadeCorrection, _globalOffset, _globalShadows, _globalMidtones, _globalHighlights;
    bool _preserveLuminance;
    
    // Per-channel controls
    float _redOffset, _redShadows, _redMidtones, _redHighlights;
    float _greenOffset, _greenShadows, _greenMidtones, _greenHighlights;
    float _blueOffset, _blueShadows, _blueMidtones, _blueHighlights;
    
    // Channel mixer
    float _redOutRedIn, _redOutGreenIn, _redOutBlueIn;
    float _greenOutRedIn, _greenOutGreenIn, _greenOutBlueIn;
    float _blueOutRedIn, _blueOutGreenIn, _blueOutBlueIn;
    
    // Darken/Lighten
    int _redDarkenWith, _redLightenWith, _greenDarkenWith, _greenLightenWith;
    int _blueDarkenWith, _blueLightenWith;
    
    // Replace/Remove/Output
    int _copyRedSource, _copyGreenSource, _copyBlueSource;
    int _channelRemovalMode;
    bool _outputToCineon;
    
    // DCTL transform implementation
    float3 transform(float3 rgb);
    void applyPreset(float3& rgb, int presetMode, int& blueDarkenWith_l);
};

FadedBalancerProcessor::FadedBalancerProcessor(ImageEffect& p_Instance)
    : ImageProcessor(p_Instance)
    , _srcImg(nullptr)
    , _presetMode(0)
    , _fadeCorrection(0.0f), _globalOffset(0.0f), _globalShadows(0.0f), _globalMidtones(1.0f), _globalHighlights(1.0f)
    , _preserveLuminance(false)
    , _redOffset(0.0f), _redShadows(0.0f), _redMidtones(1.0f), _redHighlights(1.0f)
    , _greenOffset(0.0f), _greenShadows(0.0f), _greenMidtones(1.0f), _greenHighlights(1.0f)
    , _blueOffset(0.0f), _blueShadows(0.0f), _blueMidtones(1.0f), _blueHighlights(1.0f)
    , _redOutRedIn(1.0f), _redOutGreenIn(0.0f), _redOutBlueIn(0.0f)
    , _greenOutRedIn(0.0f), _greenOutGreenIn(1.0f), _greenOutBlueIn(0.0f)
    , _blueOutRedIn(0.0f), _blueOutGreenIn(0.0f), _blueOutBlueIn(1.0f)
    , _redDarkenWith(0), _redLightenWith(0), _greenDarkenWith(0), _greenLightenWith(0)
    , _blueDarkenWith(0), _blueLightenWith(0)
    , _copyRedSource(0), _copyGreenSource(0), _copyBlueSource(0)
    , _channelRemovalMode(0), _outputToCineon(false)
{
}

void FadedBalancerProcessor::setSrcImg(Image* p_SrcImg)
{
    _srcImg = p_SrcImg;
}

void FadedBalancerProcessor::setParams(
    int presetMode,
    float fadeCorrection, float globalOffset, float globalShadows, float globalMidtones, float globalHighlights,
    bool preserveLuminance,
    float redOffset, float redShadows, float redMidtones, float redHighlights,
    float greenOffset, float greenShadows, float greenMidtones, float greenHighlights,
    float blueOffset, float blueShadows, float blueMidtones, float blueHighlights,
    float redOutRedIn, float redOutGreenIn, float redOutBlueIn,
    float greenOutRedIn, float greenOutGreenIn, float greenOutBlueIn,
    float blueOutRedIn, float blueOutGreenIn, float blueOutBlueIn,
    int redDarkenWith, int redLightenWith, int greenDarkenWith, int greenLightenWith,
    int blueDarkenWith, int blueLightenWith,
    int copyRedSource, int copyGreenSource, int copyBlueSource,
    int channelRemovalMode, bool outputToCineon
) {
    _presetMode = presetMode;
    _fadeCorrection = fadeCorrection; _globalOffset = globalOffset; _globalShadows = globalShadows;
    _globalMidtones = globalMidtones; _globalHighlights = globalHighlights;
    _preserveLuminance = preserveLuminance;
    _redOffset = redOffset; _redShadows = redShadows; _redMidtones = redMidtones; _redHighlights = redHighlights;
    _greenOffset = greenOffset; _greenShadows = greenShadows; _greenMidtones = greenMidtones; _greenHighlights = greenHighlights;
    _blueOffset = blueOffset; _blueShadows = blueShadows; _blueMidtones = blueMidtones; _blueHighlights = blueHighlights;
    _redOutRedIn = redOutRedIn; _redOutGreenIn = redOutGreenIn; _redOutBlueIn = redOutBlueIn;
    _greenOutRedIn = greenOutRedIn; _greenOutGreenIn = greenOutGreenIn; _greenOutBlueIn = greenOutBlueIn;
    _blueOutRedIn = blueOutRedIn; _blueOutGreenIn = blueOutGreenIn; _blueOutBlueIn = blueOutBlueIn;
    _redDarkenWith = redDarkenWith; _redLightenWith = redLightenWith;
    _greenDarkenWith = greenDarkenWith; _greenLightenWith = greenLightenWith;
    _blueDarkenWith = blueDarkenWith; _blueLightenWith = blueLightenWith;
    _copyRedSource = copyRedSource; _copyGreenSource = copyGreenSource; _copyBlueSource = copyBlueSource;
    _channelRemovalMode = channelRemovalMode; _outputToCineon = outputToCineon;
}

void FadedBalancerProcessor::applyPreset(float3& rgb, int presetMode, int& blueDarkenWith_l) {
    if (presetMode == PRESET_NONE) return;
    
    float3 p_globalOffset(0.0f), p_globalShadows(0.0f), p_globalMidtones(1.0f), p_globalHighlights(1.0f);
    float3 p_redOffset(0.0f), p_redShadows(0.0f), p_redMidtones(1.0f), p_redHighlights(1.0f);
    float3 p_greenOffset(0.0f), p_greenShadows(0.0f), p_greenMidtones(1.0f), p_greenHighlights(1.0f);
    float3 p_blueOffset(0.0f), p_blueShadows(0.0f), p_blueMidtones(1.0f), p_blueHighlights(1.0f);
    int p_blueDarkenWith = 0;
    
    switch (presetMode) {
        case PRESET_EASTMAN1: // Red Compress Mid
            p_globalOffset = float3(0.090f); p_globalHighlights = float3(0.920f);
            p_redMidtones = float3(0.437f); p_redHighlights = float3(1.426f);
            p_blueDarkenWith = 2; // With Green
            break;
        case PRESET_EASTMAN2: // Balanced Aggregate
            p_globalOffset = float3(0.035f);
            p_redMidtones = float3(0.325f); p_redHighlights = float3(1.269f);
            p_blueDarkenWith = 2;
            break;
        case PRESET_EASTMAN3: // Red Compress Hi Lift
            p_globalOffset = float3(0.043f); p_globalHighlights = float3(1.112f);
            p_redMidtones = float3(0.212f); p_redHighlights = float3(1.269f);
            p_blueDarkenWith = 2;
            break;
        case PRESET_EASTMAN4: // Red Comp Blue Tweak
            p_globalHighlights = float3(1.089f);
            p_redMidtones = float3(0.280f); p_redHighlights = float3(1.224f);
            p_blueShadows = float3(-0.050f);
            break;
        case PRESET_EASTMAN5: // Heavy Red Crush
            p_globalOffset = float3(0.074f); p_globalHighlights = float3(0.887f);
            p_redOffset = float3(-0.229f); p_redShadows = float3(-0.500f);
            p_redMidtones = float3(1.471f); p_redHighlights = float3(3.000f);
            p_greenHighlights = float3(0.954f);
            p_blueDarkenWith = 2;
            break;
        case PRESET_EASTMAN6: // Mild Corrective
            p_globalOffset = float3(0.097f); p_globalHighlights = float3(0.842f);
            p_redMidtones = float3(0.325f);
            p_blueHighlights = float3(1.067f);
            p_blueDarkenWith = 2;
            break;
        case PRESET_EASTMAN7: // Neutral Red Mid Tweak
            p_globalOffset = float3(-0.043f);
            p_redMidtones = float3(0.617f); p_redHighlights = float3(1.224f);
            break;
        case PRESET_EASTMAN8: // Strong Red Compress
            p_globalOffset = float3(0.120f); p_globalHighlights = float3(0.864f);
            p_redShadows = float3(0.004f); p_redMidtones = float3(0.235f); p_redHighlights = float3(1.426f);
            p_blueDarkenWith = 2;
            break;
        case PRESET_EASTMAN9: // Neg Offset Blue Cut
            p_globalOffset = float3(-0.167f); p_globalHighlights = float3(1.067f);
            p_redMidtones = float3(0.235f); p_redHighlights = float3(1.629f);
            p_blueShadows = float3(-0.260f); p_blueHighlights = float3(1.179f);
            p_blueDarkenWith = 2;
            break;
        case PRESET_EASTMAN10: // Highlight Lift Blue Shadow
            p_globalOffset = float3(0.035f); p_globalHighlights = float3(1.200f);
            p_blueShadows = float3(-0.080f); p_blueHighlights = float3(1.060f);
            p_blueDarkenWith = 2;
            break;
    }
    
    // Apply global preset pass
    rgb = applyLGGO(rgb, p_globalOffset, p_globalShadows, p_globalMidtones, p_globalHighlights);
    
    // Apply per-channel preset pass
    rgb = applyLGGO(rgb,
        float3(p_redOffset.x, p_greenOffset.x, p_blueOffset.x),
        float3(p_redShadows.x, p_greenShadows.x, p_blueShadows.x),
        float3(p_redMidtones.x, p_greenMidtones.x, p_blueMidtones.x),
        float3(p_redHighlights.x, p_greenHighlights.x, p_blueHighlights.x));
    
    // Apply preset channel suggestions
    if (p_blueDarkenWith != 0) blueDarkenWith_l = p_blueDarkenWith;
}

float3 FadedBalancerProcessor::transform(float3 rgb) {
    // Local copies for preset modification
    int blueDarkenWith_l = _blueDarkenWith;
    int redDarkenWith_l = _redDarkenWith;
    int redLightenWith_l = _redLightenWith;
    int greenDarkenWith_l = _greenDarkenWith;
    int greenLightenWith_l = _greenLightenWith;
    int blueLightenWith_l = _blueLightenWith;
    
    // Apply presets
    applyPreset(rgb, _presetMode, blueDarkenWith_l);
    
    // 1. Global Adjust
    rgb = applyLGGO(rgb,
        float3(_globalOffset), float3(_globalShadows),
        float3(_globalMidtones), float3(_globalHighlights));
    
    // 2. Fade Correction
    rgb = applyFadeCorrection(rgb, _fadeCorrection);
    
    // Capture luma before per-channel adjustments
    float preChannelLuma = rgb.x * 0.2126f + rgb.y * 0.7152f + rgb.z * 0.0722f;
    
    // 3. Per-Channel Adjust
    rgb = applyLGGO(rgb,
        float3(_redOffset, _greenOffset, _blueOffset),
        float3(_redShadows, _greenShadows, _blueShadows),
        float3(_redMidtones, _greenMidtones, _blueMidtones),
        float3(_redHighlights, _greenHighlights, _blueHighlights));
    
    if (_preserveLuminance) {
        float postChannelLuma = rgb.x * 0.2126f + rgb.y * 0.7152f + rgb.z * 0.0722f;
        if (postChannelLuma > 1e-9f) rgb *= preChannelLuma / postChannelLuma;
    }
    
    // 4. Channel Mixer
    float3 mixed_rgb;
    mixed_rgb.x = rgb.x * _redOutRedIn + rgb.y * _redOutGreenIn + rgb.z * _redOutBlueIn;
    mixed_rgb.y = rgb.x * _greenOutRedIn + rgb.y * _greenOutGreenIn + rgb.z * _greenOutBlueIn;
    mixed_rgb.z = rgb.x * _blueOutRedIn + rgb.y * _blueOutGreenIn + rgb.z * _blueOutBlueIn;
    rgb = mixed_rgb;
    
    // 5. Mixing (Darken/Lighten)
    if (redDarkenWith_l == 2) rgb.x = std::min(rgb.x, rgb.y); // With Green
    else if (redDarkenWith_l == 3) rgb.x = std::min(rgb.x, rgb.z); // With Blue
    if (redLightenWith_l == 2) rgb.x = std::max(rgb.x, rgb.y);
    else if (redLightenWith_l == 3) rgb.x = std::max(rgb.x, rgb.z);
    
    if (greenDarkenWith_l == 1) rgb.y = std::min(rgb.y, rgb.x); // With Red
    else if (greenDarkenWith_l == 3) rgb.y = std::min(rgb.y, rgb.z); // With Blue
    if (greenLightenWith_l == 1) rgb.y = std::max(rgb.y, rgb.x);
    else if (greenLightenWith_l == 3) rgb.y = std::max(rgb.y, rgb.z);
    
    if (blueDarkenWith_l == 1) rgb.z = std::min(rgb.z, rgb.x); // With Red
    else if (blueDarkenWith_l == 2) rgb.z = std::min(rgb.z, rgb.y); // With Green
    if (blueLightenWith_l == 1) rgb.z = std::max(rgb.z, rgb.x);
    else if (blueLightenWith_l == 2) rgb.z = std::max(rgb.z, rgb.y);
    
    // 6. Copy/Replace
    if (_copyRedSource == 2) rgb.x = rgb.y; // From Green
    else if (_copyRedSource == 3) rgb.x = rgb.z; // From Blue
    if (_copyGreenSource == 1) rgb.y = rgb.x; // From Red
    else if (_copyGreenSource == 3) rgb.y = rgb.z; // From Blue
    if (_copyBlueSource == 1) rgb.z = rgb.x; // From Red
    else if (_copyBlueSource == 2) rgb.z = rgb.y; // From Green
    
    // 7. Removal
    if (_channelRemovalMode == REM_RED || _channelRemovalMode == REM_ALL) rgb.x = 0.0f;
    if (_channelRemovalMode == REM_GREEN || _channelRemovalMode == REM_ALL) rgb.y = 0.0f;
    if (_channelRemovalMode == REM_BLUE || _channelRemovalMode == REM_ALL) rgb.z = 0.0f;
    
    // 8. Output
    if (_outputToCineon) {
        rgb.x = linearToCineon(rgb.x);
        rgb.y = linearToCineon(rgb.y);
        rgb.z = linearToCineon(rgb.z);
    }
    
    return rgb;
}

void FadedBalancerProcessor::multiThreadProcessImages(OfxRectI p_ProcWindow)
{
    for (int y = p_ProcWindow.y1; y < p_ProcWindow.y2; ++y) {
        if (_effect.abort()) break;
        
        float* dstPix = static_cast<float*>(_dstImg->getPixelAddress(p_ProcWindow.x1, y));
        const float* srcPix = static_cast<const float*>(_srcImg->getPixelAddress(p_ProcWindow.x1, y));
        
        for (int x = p_ProcWindow.x1; x < p_ProcWindow.x2; ++x) {
            float3 rgb(srcPix[0], srcPix[1], srcPix[2]);
            float alpha = srcPix[3];
            
            // Apply DCTL transform
            rgb = transform(rgb);
            
            // Clamp to valid range
            rgb.x = std::max(0.0f, std::min(1.0f, rgb.x));
            rgb.y = std::max(0.0f, std::min(1.0f, rgb.y));
            rgb.z = std::max(0.0f, std::min(1.0f, rgb.z));
            
            dstPix[0] = rgb.x;
            dstPix[1] = rgb.y;
            dstPix[2] = rgb.z;
            dstPix[3] = alpha;
            
            srcPix += 4;
            dstPix += 4;
        }
    }
}

class FadedBalancerPlugin : public ImageEffect
{
public:
    explicit FadedBalancerPlugin(OfxImageEffectHandle p_Handle);
    
    virtual void render(const RenderArguments& p_Args);
    virtual bool isIdentity(const IsIdentityArguments& p_Args, Clip*& p_IdentityClip, double& p_IdentityTime);
    virtual void changedParam(const InstanceChangedArgs& p_Args, const std::string& p_ParamName);

private:
    Clip* _dstClip;
    Clip* _srcClip;
    
    // Preset
    ChoiceParam* _presetMode;
    
    // Global controls
    DoubleParam* _fadeCorrection;
    DoubleParam* _globalOffset;
    DoubleParam* _globalShadows;
    DoubleParam* _globalMidtones;
    DoubleParam* _globalHighlights;
    BooleanParam* _preserveLuminance;
    
    // Per-channel controls - Red
    DoubleParam* _redOffset;
    DoubleParam* _redShadows;
    DoubleParam* _redMidtones;
    DoubleParam* _redHighlights;
    
    // Per-channel controls - Green
    DoubleParam* _greenOffset;
    DoubleParam* _greenShadows;
    DoubleParam* _greenMidtones;
    DoubleParam* _greenHighlights;
    
    // Per-channel controls - Blue
    DoubleParam* _blueOffset;
    DoubleParam* _blueShadows;
    DoubleParam* _blueMidtones;
    DoubleParam* _blueHighlights;
    
    // Channel mixer
    DoubleParam* _redOutRedIn;
    DoubleParam* _redOutGreenIn;
    DoubleParam* _redOutBlueIn;
    DoubleParam* _greenOutRedIn;
    DoubleParam* _greenOutGreenIn;
    DoubleParam* _greenOutBlueIn;
    DoubleParam* _blueOutRedIn;
    DoubleParam* _blueOutGreenIn;
    DoubleParam* _blueOutBlueIn;
    
    // Darken/Lighten
    ChoiceParam* _redDarkenWith;
    ChoiceParam* _redLightenWith;
    ChoiceParam* _greenDarkenWith;
    ChoiceParam* _greenLightenWith;
    ChoiceParam* _blueDarkenWith;
    ChoiceParam* _blueLightenWith;
    
    // Replace/Remove/Output
    ChoiceParam* _copyRedSource;
    ChoiceParam* _copyGreenSource;
    ChoiceParam* _copyBlueSource;
    ChoiceParam* _channelRemovalMode;
    BooleanParam* _outputToCineon;
};

FadedBalancerPlugin::FadedBalancerPlugin(OfxImageEffectHandle p_Handle)
    : ImageEffect(p_Handle)
    , _dstClip(nullptr), _srcClip(nullptr)
    , _presetMode(nullptr)
    , _fadeCorrection(nullptr), _globalOffset(nullptr), _globalShadows(nullptr)
    , _globalMidtones(nullptr), _globalHighlights(nullptr), _preserveLuminance(nullptr)
    , _redOffset(nullptr), _redShadows(nullptr), _redMidtones(nullptr), _redHighlights(nullptr)
    , _greenOffset(nullptr), _greenShadows(nullptr), _greenMidtones(nullptr), _greenHighlights(nullptr)
    , _blueOffset(nullptr), _blueShadows(nullptr), _blueMidtones(nullptr), _blueHighlights(nullptr)
    , _redOutRedIn(nullptr), _redOutGreenIn(nullptr), _redOutBlueIn(nullptr)
    , _greenOutRedIn(nullptr), _greenOutGreenIn(nullptr), _greenOutBlueIn(nullptr)
    , _blueOutRedIn(nullptr), _blueOutGreenIn(nullptr), _blueOutBlueIn(nullptr)
    , _redDarkenWith(nullptr), _redLightenWith(nullptr), _greenDarkenWith(nullptr)
    , _greenLightenWith(nullptr), _blueDarkenWith(nullptr), _blueLightenWith(nullptr)
    , _copyRedSource(nullptr), _copyGreenSource(nullptr), _copyBlueSource(nullptr)
    , _channelRemovalMode(nullptr), _outputToCineon(nullptr)
{
    _dstClip = fetchClip(kOfxImageEffectOutputClipName);
    _srcClip = fetchClip(kOfxImageEffectSimpleSourceClipName);
    
    // Preset
    _presetMode = fetchChoiceParam("presetMode");
    
    // Global controls
    _fadeCorrection = fetchDoubleParam("fadeCorrection");
    _globalOffset = fetchDoubleParam("globalOffset");
    _globalShadows = fetchDoubleParam("globalShadows");
    _globalMidtones = fetchDoubleParam("globalMidtones");
    _globalHighlights = fetchDoubleParam("globalHighlights");
    _preserveLuminance = fetchBooleanParam("preserveLuminance");
    
    // Per-channel controls
    _redOffset = fetchDoubleParam("redOffset");
    _redShadows = fetchDoubleParam("redShadows");
    _redMidtones = fetchDoubleParam("redMidtones");
    _redHighlights = fetchDoubleParam("redHighlights");
    
    _greenOffset = fetchDoubleParam("greenOffset");
    _greenShadows = fetchDoubleParam("greenShadows");
    _greenMidtones = fetchDoubleParam("greenMidtones");
    _greenHighlights = fetchDoubleParam("greenHighlights");
    
    _blueOffset = fetchDoubleParam("blueOffset");
    _blueShadows = fetchDoubleParam("blueShadows");
    _blueMidtones = fetchDoubleParam("blueMidtones");
    _blueHighlights = fetchDoubleParam("blueHighlights");
    
    // Channel mixer
    _redOutRedIn = fetchDoubleParam("redOutRedIn");
    _redOutGreenIn = fetchDoubleParam("redOutGreenIn");
    _redOutBlueIn = fetchDoubleParam("redOutBlueIn");
    
    _greenOutRedIn = fetchDoubleParam("greenOutRedIn");
    _greenOutGreenIn = fetchDoubleParam("greenOutGreenIn");
    _greenOutBlueIn = fetchDoubleParam("greenOutBlueIn");
    
    _blueOutRedIn = fetchDoubleParam("blueOutRedIn");
    _blueOutGreenIn = fetchDoubleParam("blueOutGreenIn");
    _blueOutBlueIn = fetchDoubleParam("blueOutBlueIn");
    
    // Darken/Lighten
    _redDarkenWith = fetchChoiceParam("redDarkenWith");
    _redLightenWith = fetchChoiceParam("redLightenWith");
    _greenDarkenWith = fetchChoiceParam("greenDarkenWith");
    _greenLightenWith = fetchChoiceParam("greenLightenWith");
    _blueDarkenWith = fetchChoiceParam("blueDarkenWith");
    _blueLightenWith = fetchChoiceParam("blueLightenWith");
    
    // Replace/Remove/Output
    _copyRedSource = fetchChoiceParam("copyRedSource");
    _copyGreenSource = fetchChoiceParam("copyGreenSource");
    _copyBlueSource = fetchChoiceParam("copyBlueSource");
    _channelRemovalMode = fetchChoiceParam("channelRemovalMode");
    _outputToCineon = fetchBooleanParam("outputToCineon");
}

void FadedBalancerPlugin::render(const RenderArguments& p_Args)
{
    auto_ptr<Image> dst(_dstClip->fetchImage(p_Args.time));
    auto_ptr<Image> src(_srcClip->fetchImage(p_Args.time));
    
    if (!dst.get() || !src.get()) {
        throwSuiteStatusException(kOfxStatFailed);
        return;
    }
    
    checkBadRenderScaleOrField(dst, p_Args);
    checkBadRenderScaleOrField(src, p_Args);
    
    FadedBalancerProcessor processor(*this);
    processor.setDstImg(dst.get());
    processor.setSrcImg(src.get());
    
    // Get all parameters
    int presetMode = _presetMode->getValueAtTime(p_Args.time);
    
    double fadeCorrection = _fadeCorrection->getValueAtTime(p_Args.time);
    double globalOffset = _globalOffset->getValueAtTime(p_Args.time);
    double globalShadows = _globalShadows->getValueAtTime(p_Args.time);
    double globalMidtones = _globalMidtones->getValueAtTime(p_Args.time);
    double globalHighlights = _globalHighlights->getValueAtTime(p_Args.time);
    bool preserveLuminance = _preserveLuminance->getValueAtTime(p_Args.time);
    
    double redOffset = _redOffset->getValueAtTime(p_Args.time);
    double redShadows = _redShadows->getValueAtTime(p_Args.time);
    double redMidtones = _redMidtones->getValueAtTime(p_Args.time);
    double redHighlights = _redHighlights->getValueAtTime(p_Args.time);
    
    double greenOffset = _greenOffset->getValueAtTime(p_Args.time);
    double greenShadows = _greenShadows->getValueAtTime(p_Args.time);
    double greenMidtones = _greenMidtones->getValueAtTime(p_Args.time);
    double greenHighlights = _greenHighlights->getValueAtTime(p_Args.time);
    
    double blueOffset = _blueOffset->getValueAtTime(p_Args.time);
    double blueShadows = _blueShadows->getValueAtTime(p_Args.time);
    double blueMidtones = _blueMidtones->getValueAtTime(p_Args.time);
    double blueHighlights = _blueHighlights->getValueAtTime(p_Args.time);
    
    double redOutRedIn = _redOutRedIn->getValueAtTime(p_Args.time);
    double redOutGreenIn = _redOutGreenIn->getValueAtTime(p_Args.time);
    double redOutBlueIn = _redOutBlueIn->getValueAtTime(p_Args.time);
    
    double greenOutRedIn = _greenOutRedIn->getValueAtTime(p_Args.time);
    double greenOutGreenIn = _greenOutGreenIn->getValueAtTime(p_Args.time);
    double greenOutBlueIn = _greenOutBlueIn->getValueAtTime(p_Args.time);
    
    double blueOutRedIn = _blueOutRedIn->getValueAtTime(p_Args.time);
    double blueOutGreenIn = _blueOutGreenIn->getValueAtTime(p_Args.time);
    double blueOutBlueIn = _blueOutBlueIn->getValueAtTime(p_Args.time);
    
    int redDarkenWith = _redDarkenWith->getValueAtTime(p_Args.time);
    int redLightenWith = _redLightenWith->getValueAtTime(p_Args.time);
    int greenDarkenWith = _greenDarkenWith->getValueAtTime(p_Args.time);
    int greenLightenWith = _greenLightenWith->getValueAtTime(p_Args.time);
    int blueDarkenWith = _blueDarkenWith->getValueAtTime(p_Args.time);
    int blueLightenWith = _blueLightenWith->getValueAtTime(p_Args.time);
    
    int copyRedSource = _copyRedSource->getValueAtTime(p_Args.time);
    int copyGreenSource = _copyGreenSource->getValueAtTime(p_Args.time);
    int copyBlueSource = _copyBlueSource->getValueAtTime(p_Args.time);
    int channelRemovalMode = _channelRemovalMode->getValueAtTime(p_Args.time);
    bool outputToCineon = _outputToCineon->getValueAtTime(p_Args.time);
    
    processor.setParams(
        presetMode,
        fadeCorrection, globalOffset, globalShadows, globalMidtones, globalHighlights,
        preserveLuminance,
        redOffset, redShadows, redMidtones, redHighlights,
        greenOffset, greenShadows, greenMidtones, greenHighlights,
        blueOffset, blueShadows, blueMidtones, blueHighlights,
        redOutRedIn, redOutGreenIn, redOutBlueIn,
        greenOutRedIn, greenOutGreenIn, greenOutBlueIn,
        blueOutRedIn, blueOutGreenIn, blueOutBlueIn,
        redDarkenWith, redLightenWith, greenDarkenWith, greenLightenWith,
        blueDarkenWith, blueLightenWith,
        copyRedSource, copyGreenSource, copyBlueSource,
        channelRemovalMode, outputToCineon
    );
    
    processor.setRenderWindow(p_Args.renderWindow);
    processor.process();
}

bool FadedBalancerPlugin::isIdentity(const IsIdentityArguments& p_Args, Clip*& p_IdentityClip, double& p_IdentityTime)
{
    // Check if all parameters are at default values
    int presetMode = _presetMode->getValueAtTime(p_Args.time);
    double fadeCorrection = _fadeCorrection->getValueAtTime(p_Args.time);
    double globalOffset = _globalOffset->getValueAtTime(p_Args.time);
    double globalShadows = _globalShadows->getValueAtTime(p_Args.time);
    double globalMidtones = _globalMidtones->getValueAtTime(p_Args.time);
    double globalHighlights = _globalHighlights->getValueAtTime(p_Args.time);
    
    if (presetMode == 0 && fadeCorrection == 0.0 && globalOffset == 0.0 &&
        globalShadows == 0.0 && globalMidtones == 1.0 && globalHighlights == 1.0) {
        // Check other parameters for defaults too...
        p_IdentityClip = _srcClip;
        p_IdentityTime = p_Args.time;
        return true;
    }
    
    return false;
}

void FadedBalancerPlugin::changedParam(const InstanceChangedArgs& p_Args, const std::string& p_ParamName)
{
    clearPersistentMessage();
}

class FadedBalancerPluginFactory : public PluginFactoryHelper<FadedBalancerPluginFactory>
{
public:
    virtual void describe(ImageEffectDescriptor& p_Desc);
    virtual void describeInContext(ImageEffectDescriptor& p_Desc, ContextEnum p_Context);
    virtual ImageEffect* createInstance(OfxImageEffectHandle p_Handle, ContextEnum p_Context);
};

void FadedBalancerPluginFactory::describe(ImageEffectDescriptor& p_Desc)
{
    p_Desc.setLabels(kPluginName, kPluginName, kPluginName);
    p_Desc.setPluginGrouping(kPluginGrouping);
    p_Desc.setPluginDescription(kPluginDescription);
    
    p_Desc.addSupportedContext(eContextFilter);
    p_Desc.addSupportedContext(eContextGeneral);
    
    p_Desc.addSupportedPixelDepth(eBitDepthFloat);
    p_Desc.addSupportedPixelDepth(eBitDepthUShort);
    p_Desc.addSupportedPixelDepth(eBitDepthUByte);
    
    p_Desc.setSingleInstance(false);
    p_Desc.setHostFrameThreading(false);
    p_Desc.setSupportsMultiResolution(kSupportsMultiResolution);
    p_Desc.setSupportsTiles(kSupportsTiles);
    p_Desc.setTemporalClipAccess(false);
    p_Desc.setRenderTwiceAlways(false);
    p_Desc.setSupportsMultipleClipPARs(kSupportsMultipleClipPARs);
    
    p_Desc.setOverlayInteractDescriptor(nullptr);
}

void FadedBalancerPluginFactory::describeInContext(ImageEffectDescriptor& p_Desc, ContextEnum p_Context)
{
    ClipDescriptor* srcClip = p_Desc.defineClip(kOfxImageEffectSimpleSourceClipName);
    srcClip->addSupportedComponent(ePixelComponentRGBA);
    srcClip->addSupportedComponent(ePixelComponentRGB);
    srcClip->setTemporalClipAccess(false);
    srcClip->setSupportsTiles(kSupportsTiles);
    srcClip->setIsMask(false);
    
    ClipDescriptor* dstClip = p_Desc.defineClip(kOfxImageEffectOutputClipName);
    dstClip->addSupportedComponent(ePixelComponentRGBA);
    dstClip->addSupportedComponent(ePixelComponentRGB);
    dstClip->setSupportsTiles(kSupportsTiles);
    
    // Main Controls Page
    PageParamDescriptor* page = p_Desc.definePageParam("Controls");
    
    // Preset Selection
    {
        ChoiceParamDescriptor* param = p_Desc.defineChoiceParam("presetMode");
        param->setLabels("Preset", "Preset", "Preset");
        param->setScriptName("presetMode");
        param->setHint("Starting looks for faded film");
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
        page->addChild(*param);
    }
    
    // Global Controls Group
    {
        GroupParamDescriptor* group = p_Desc.defineGroupParam("globalGroup");
        group->setLabels("Global Controls", "Global Controls", "Global Controls");
        group->setHint("Overall image adjustments that affect all channels equally");
        page->addChild(*group);
        
        {
            DoubleParamDescriptor* param = p_Desc.defineDoubleParam("fadeCorrection");
            param->setLabels("✨ Fade Correction", "✨ Fade Correction", "✨ Fade Correction");
            param->setScriptName("fadeCorrection");
            param->setHint("Restore contrast & color fade");
            param->setDefault(0.0);
            param->setRange(0.0, 1.0);
            param->setIncrement(0.001);
            param->setDisplayRange(0.0, 1.0);
            param->setParent(*group);
            page->addChild(*param);
        }
        
        {
            DoubleParamDescriptor* param = p_Desc.defineDoubleParam("globalOffset");
            param->setLabels("🌐 Global Offset", "🌐 Global Offset", "🌐 Global Offset");
            param->setScriptName("globalOffset");
            param->setHint("Raise or lower whole image");
            param->setDefault(0.0);
            param->setRange(-0.5, 0.5);
            param->setIncrement(0.001);
            param->setDisplayRange(-0.5, 0.5);
            param->setParent(*group);
            page->addChild(*param);
        }
        
        {
            DoubleParamDescriptor* param = p_Desc.defineDoubleParam("globalShadows");
            param->setLabels("🌑 Global Shadows", "🌑 Global Shadows", "🌑 Global Shadows");
            param->setScriptName("globalShadows");
            param->setHint("Lift or deepen shadows");
            param->setDefault(0.0);
            param->setRange(-0.5, 0.5);
            param->setIncrement(0.001);
            param->setDisplayRange(-0.5, 0.5);
            param->setParent(*group);
            page->addChild(*param);
        }
        
        {
            DoubleParamDescriptor* param = p_Desc.defineDoubleParam("globalMidtones");
            param->setLabels("🌓 Global Midtones", "🌓 Global Midtones", "🌓 Global Midtones");
            param->setScriptName("globalMidtones");
            param->setHint("Adjust mid contrast");
            param->setDefault(1.0);
            param->setRange(0.1, 3.0);
            param->setIncrement(0.001);
            param->setDisplayRange(0.1, 3.0);
            param->setParent(*group);
            page->addChild(*param);
        }
        
        {
            DoubleParamDescriptor* param = p_Desc.defineDoubleParam("globalHighlights");
            param->setLabels("🌕 Global Highlights", "🌕 Global Highlights", "🌕 Global Highlights");
            param->setScriptName("globalHighlights");
            param->setHint("Lift or tame highlights");
            param->setDefault(1.0);
            param->setRange(0.1, 3.0);
            param->setIncrement(0.001);
            param->setDisplayRange(0.1, 3.0);
            param->setParent(*group);
            page->addChild(*param);
        }
        
        {
            BooleanParamDescriptor* param = p_Desc.defineBooleanParam("preserveLuminance");
            param->setLabels("⚖️ Preserve Luminance", "⚖️ Preserve Luminance", "⚖️ Preserve Luminance");
            param->setScriptName("preserveLuminance");
            param->setHint("Keep overall brightness");
            param->setDefault(false);
            param->setParent(*group);
            page->addChild(*param);
        }
    }
    
    // Red Channel Group
    {
        GroupParamDescriptor* group = p_Desc.defineGroupParam("redGroup");
        group->setLabels("🔴 Red Channel", "🔴 Red Channel", "🔴 Red Channel");
        group->setHint("Red channel specific adjustments");
        page->addChild(*group);
        
        {
            DoubleParamDescriptor* param = p_Desc.defineDoubleParam("redOffset");
            param->setLabels("🔴 Red Offset", "🔴 Red Offset", "🔴 Red Offset");
            param->setScriptName("redOffset");
            param->setHint("Shift red overall");
            param->setDefault(0.0);
            param->setRange(-0.5, 0.5);
            param->setIncrement(0.001);
            param->setDisplayRange(-0.5, 0.5);
            param->setParent(*group);
            page->addChild(*param);
        }
        
        {
            DoubleParamDescriptor* param = p_Desc.defineDoubleParam("redShadows");
            param->setLabels("🔴 Red Shadows", "🔴 Red Shadows", "🔴 Red Shadows");
            param->setScriptName("redShadows");
            param->setHint("Correct red in shadows");
            param->setDefault(0.0);
            param->setRange(-0.5, 0.5);
            param->setIncrement(0.001);
            param->setDisplayRange(-0.5, 0.5);
            param->setParent(*group);
            page->addChild(*param);
        }
        
        {
            DoubleParamDescriptor* param = p_Desc.defineDoubleParam("redMidtones");
            param->setLabels("🔴 Red Midtones", "🔴 Red Midtones", "🔴 Red Midtones");
            param->setScriptName("redMidtones");
            param->setHint("Compress / expand red mids");
            param->setDefault(1.0);
            param->setRange(0.1, 3.0);
            param->setIncrement(0.001);
            param->setDisplayRange(0.1, 3.0);
            param->setParent(*group);
            page->addChild(*param);
        }
        
        {
            DoubleParamDescriptor* param = p_Desc.defineDoubleParam("redHighlights");
            param->setLabels("🔴 Red Highlights", "🔴 Red Highlights", "🔴 Red Highlights");
            param->setScriptName("redHighlights");
            param->setHint("Adjust red in highlights");
            param->setDefault(1.0);
            param->setRange(0.1, 3.0);
            param->setIncrement(0.001);
            param->setDisplayRange(0.1, 3.0);
            param->setParent(*group);
            page->addChild(*param);
        }
    }
    
    // Green Channel Group
    {
        GroupParamDescriptor* group = p_Desc.defineGroupParam("greenGroup");
        group->setLabels("🟢 Green Channel", "🟢 Green Channel", "🟢 Green Channel");
        group->setHint("Green channel specific adjustments");
        page->addChild(*group);
        
        {
            DoubleParamDescriptor* param = p_Desc.defineDoubleParam("greenOffset");
            param->setLabels("🟢 Green Offset", "🟢 Green Offset", "🟢 Green Offset");
            param->setScriptName("greenOffset");
            param->setHint("Shift green overall");
            param->setDefault(0.0);
            param->setRange(-0.5, 0.5);
            param->setIncrement(0.001);
            param->setDisplayRange(-0.5, 0.5);
            param->setParent(*group);
            page->addChild(*param);
        }
        
        {
            DoubleParamDescriptor* param = p_Desc.defineDoubleParam("greenShadows");
            param->setLabels("🟢 Green Shadows", "🟢 Green Shadows", "🟢 Green Shadows");
            param->setScriptName("greenShadows");
            param->setHint("Correct green in shadows");
            param->setDefault(0.0);
            param->setRange(-0.5, 0.5);
            param->setIncrement(0.001);
            param->setDisplayRange(-0.5, 0.5);
            param->setParent(*group);
            page->addChild(*param);
        }
        
        {
            DoubleParamDescriptor* param = p_Desc.defineDoubleParam("greenMidtones");
            param->setLabels("🟢 Green Midtones", "🟢 Green Midtones", "🟢 Green Midtones");
            param->setScriptName("greenMidtones");
            param->setHint("Adjust green mids");
            param->setDefault(1.0);
            param->setRange(0.1, 3.0);
            param->setIncrement(0.001);
            param->setDisplayRange(0.1, 3.0);
            param->setParent(*group);
            page->addChild(*param);
        }
        
        {
            DoubleParamDescriptor* param = p_Desc.defineDoubleParam("greenHighlights");
            param->setLabels("🟢 Green Highlights", "🟢 Green Highlights", "🟢 Green Highlights");
            param->setScriptName("greenHighlights");
            param->setHint("Adjust green highlights");
            param->setDefault(1.0);
            param->setRange(0.1, 3.0);
            param->setIncrement(0.001);
            param->setDisplayRange(0.1, 3.0);
            param->setParent(*group);
            page->addChild(*param);
        }
    }
    
    // Blue Channel Group
    {
        GroupParamDescriptor* group = p_Desc.defineGroupParam("blueGroup");
        group->setLabels("🔵 Blue Channel", "🔵 Blue Channel", "🔵 Blue Channel");
        group->setHint("Blue channel specific adjustments");
        page->addChild(*group);
        
        {
            DoubleParamDescriptor* param = p_Desc.defineDoubleParam("blueOffset");
            param->setLabels("🔵 Blue Offset", "🔵 Blue Offset", "🔵 Blue Offset");
            param->setScriptName("blueOffset");
            param->setHint("Shift blue overall");
            param->setDefault(0.0);
            param->setRange(-0.5, 0.5);
            param->setIncrement(0.001);
            param->setDisplayRange(-0.5, 0.5);
            param->setParent(*group);
            page->addChild(*param);
        }
        
        {
            DoubleParamDescriptor* param = p_Desc.defineDoubleParam("blueShadows");
            param->setLabels("🔵 Blue Shadows", "🔵 Blue Shadows", "🔵 Blue Shadows");
            param->setScriptName("blueShadows");
            param->setHint("Correct blue in shadows");
            param->setDefault(0.0);
            param->setRange(-0.5, 0.5);
            param->setIncrement(0.001);
            param->setDisplayRange(-0.5, 0.5);
            param->setParent(*group);
            page->addChild(*param);
        }
        
        {
            DoubleParamDescriptor* param = p_Desc.defineDoubleParam("blueMidtones");
            param->setLabels("🔵 Blue Midtones", "🔵 Blue Midtones", "🔵 Blue Midtones");
            param->setScriptName("blueMidtones");
            param->setHint("Adjust blue mids");
            param->setDefault(1.0);
            param->setRange(0.1, 3.0);
            param->setIncrement(0.001);
            param->setDisplayRange(0.1, 3.0);
            param->setParent(*group);
            page->addChild(*param);
        }
        
        {
            DoubleParamDescriptor* param = p_Desc.defineDoubleParam("blueHighlights");
            param->setLabels("🔵 Blue Highlights", "🔵 Blue Highlights", "🔵 Blue Highlights");
            param->setScriptName("blueHighlights");
            param->setHint("Adjust blue highlights");
            param->setDefault(1.0);
            param->setRange(0.1, 3.0);
            param->setIncrement(0.001);
            param->setDisplayRange(0.1, 3.0);
            param->setParent(*group);
            page->addChild(*param);
        }
    }
    
    // Advanced Page
    PageParamDescriptor* advancedPage = p_Desc.definePageParam("Advanced");
    
    // Channel Mixer Group
    {
        GroupParamDescriptor* group = p_Desc.defineGroupParam("channelMixerGroup");
        group->setLabels("Channel Mixer", "Channel Mixer", "Channel Mixer");
        group->setHint("Advanced channel mixing matrix");
        advancedPage->addChild(*group);
        
        // Red Output
        {
            DoubleParamDescriptor* param = p_Desc.defineDoubleParam("redOutRedIn");
            param->setLabels("🔴➡️R Red In", "🔴➡️R Red In", "🔴➡️R Red In");
            param->setScriptName("redOutRedIn");
            param->setHint("Red output from Red input");
            param->setDefault(1.0);
            param->setRange(-2.0, 2.0);
            param->setIncrement(0.001);
            param->setDisplayRange(-2.0, 2.0);
            param->setParent(*group);
            advancedPage->addChild(*param);
        }
        
        {
            DoubleParamDescriptor* param = p_Desc.defineDoubleParam("redOutGreenIn");
            param->setLabels("🔴➡️R Green In", "🔴➡️R Green In", "🔴➡️R Green In");
            param->setScriptName("redOutGreenIn");
            param->setHint("Red output from Green input");
            param->setDefault(0.0);
            param->setRange(-2.0, 2.0);
            param->setIncrement(0.001);
            param->setDisplayRange(-2.0, 2.0);
            param->setParent(*group);
            advancedPage->addChild(*param);
        }
        
        {
            DoubleParamDescriptor* param = p_Desc.defineDoubleParam("redOutBlueIn");
            param->setLabels("🔴➡️R Blue In", "🔴➡️R Blue In", "🔴➡️R Blue In");
            param->setScriptName("redOutBlueIn");
            param->setHint("Red output from Blue input");
            param->setDefault(0.0);
            param->setRange(-2.0, 2.0);
            param->setIncrement(0.001);
            param->setDisplayRange(-2.0, 2.0);
            param->setParent(*group);
            advancedPage->addChild(*param);
        }
        
        // Green Output
        {
            DoubleParamDescriptor* param = p_Desc.defineDoubleParam("greenOutRedIn");
            param->setLabels("🟢➡️G Red In", "🟢➡️G Red In", "🟢➡️G Red In");
            param->setScriptName("greenOutRedIn");
            param->setHint("Green output from Red input");
            param->setDefault(0.0);
            param->setRange(-2.0, 2.0);
            param->setIncrement(0.001);
            param->setDisplayRange(-2.0, 2.0);
            param->setParent(*group);
            advancedPage->addChild(*param);
        }
        
        {
            DoubleParamDescriptor* param = p_Desc.defineDoubleParam("greenOutGreenIn");
            param->setLabels("🟢➡️G Green In", "🟢➡️G Green In", "🟢➡️G Green In");
            param->setScriptName("greenOutGreenIn");
            param->setHint("Green output from Green input");
            param->setDefault(1.0);
            param->setRange(-2.0, 2.0);
            param->setIncrement(0.001);
            param->setDisplayRange(-2.0, 2.0);
            param->setParent(*group);
            advancedPage->addChild(*param);
        }
        
        {
            DoubleParamDescriptor* param = p_Desc.defineDoubleParam("greenOutBlueIn");
            param->setLabels("🟢➡️G Blue In", "🟢➡️G Blue In", "🟢➡️G Blue In");
            param->setScriptName("greenOutBlueIn");
            param->setHint("Green output from Blue input");
            param->setDefault(0.0);
            param->setRange(-2.0, 2.0);
            param->setIncrement(0.001);
            param->setDisplayRange(-2.0, 2.0);
            param->setParent(*group);
            advancedPage->addChild(*param);
        }
        
        // Blue Output
        {
            DoubleParamDescriptor* param = p_Desc.defineDoubleParam("blueOutRedIn");
            param->setLabels("🔵➡️B Red In", "🔵➡️B Red In", "🔵➡️B Red In");
            param->setScriptName("blueOutRedIn");
            param->setHint("Blue output from Red input");
            param->setDefault(0.0);
            param->setRange(-2.0, 2.0);
            param->setIncrement(0.001);
            param->setDisplayRange(-2.0, 2.0);
            param->setParent(*group);
            advancedPage->addChild(*param);
        }
        
        {
            DoubleParamDescriptor* param = p_Desc.defineDoubleParam("blueOutGreenIn");
            param->setLabels("🔵➡️B Green In", "🔵➡️B Green In", "🔵➡️B Green In");
            param->setScriptName("blueOutGreenIn");
            param->setHint("Blue output from Green input");
            param->setDefault(0.0);
            param->setRange(-2.0, 2.0);
            param->setIncrement(0.001);
            param->setDisplayRange(-2.0, 2.0);
            param->setParent(*group);
            advancedPage->addChild(*param);
        }
        
        {
            DoubleParamDescriptor* param = p_Desc.defineDoubleParam("blueOutBlueIn");
            param->setLabels("🔵➡️B Blue In", "🔵➡️B Blue In", "🔵➡️B Blue In");
            param->setScriptName("blueOutBlueIn");
            param->setHint("Blue output from Blue input");
            param->setDefault(1.0);
            param->setRange(-2.0, 2.0);
            param->setIncrement(0.001);
            param->setDisplayRange(-2.0, 2.0);
            param->setParent(*group);
            advancedPage->addChild(*param);
        }
    }
    
    // Darken/Lighten Group
    {
        GroupParamDescriptor* group = p_Desc.defineGroupParam("darkenLightenGroup");
        group->setLabels("Darken/Lighten Mixing", "Darken/Lighten Mixing", "Darken/Lighten Mixing");
        group->setHint("Channel mixing using darken/lighten blend modes");
        advancedPage->addChild(*group);
        
        {
            ChoiceParamDescriptor* param = p_Desc.defineChoiceParam("redDarkenWith");
            param->setLabels("🔴🌙 Red Darken", "🔴🌙 Red Darken", "🔴🌙 Red Darken");
            param->setScriptName("redDarkenWith");
            param->setHint("Red takes darker value");
            param->appendOption("None");
            param->appendOption("With Green");
            param->appendOption("With Blue");
            param->setDefault(0);
            param->setParent(*group);
            advancedPage->addChild(*param);
        }
        
        {
            ChoiceParamDescriptor* param = p_Desc.defineChoiceParam("redLightenWith");
            param->setLabels("🔴☀️ Red Lighten", "🔴☀️ Red Lighten", "🔴☀️ Red Lighten");
            param->setScriptName("redLightenWith");
            param->setHint("Red takes lighter value");
            param->appendOption("None");
            param->appendOption("With Green");
            param->appendOption("With Blue");
            param->setDefault(0);
            param->setParent(*group);
            advancedPage->addChild(*param);
        }
        
        {
            ChoiceParamDescriptor* param = p_Desc.defineChoiceParam("greenDarkenWith");
            param->setLabels("🟢🌙 Green Darken", "🟢🌙 Green Darken", "🟢🌙 Green Darken");
            param->setScriptName("greenDarkenWith");
            param->setHint("Green takes darker value");
            param->appendOption("None");
            param->appendOption("With Red");
            param->appendOption("With Blue");
            param->setDefault(0);
            param->setParent(*group);
            advancedPage->addChild(*param);
        }
        
        {
            ChoiceParamDescriptor* param = p_Desc.defineChoiceParam("greenLightenWith");
            param->setLabels("🟢☀️ Green Lighten", "🟢☀️ Green Lighten", "🟢☀️ Green Lighten");
            param->setScriptName("greenLightenWith");
            param->setHint("Green takes lighter value");
            param->appendOption("None");
            param->appendOption("With Red");
            param->appendOption("With Blue");
            param->setDefault(0);
            param->setParent(*group);
            advancedPage->addChild(*param);
        }
        
        {
            ChoiceParamDescriptor* param = p_Desc.defineChoiceParam("blueDarkenWith");
            param->setLabels("🔵🌙 Blue Darken", "🔵🌙 Blue Darken", "🔵🌙 Blue Darken");
            param->setScriptName("blueDarkenWith");
            param->setHint("Blue takes darker value");
            param->appendOption("None");
            param->appendOption("With Red");
            param->appendOption("With Green");
            param->setDefault(0);
            param->setParent(*group);
            advancedPage->addChild(*param);
        }
        
        {
            ChoiceParamDescriptor* param = p_Desc.defineChoiceParam("blueLightenWith");
            param->setLabels("🔵☀️ Blue Lighten", "🔵☀️ Blue Lighten", "🔵☀️ Blue Lighten");
            param->setScriptName("blueLightenWith");
            param->setHint("Blue takes lighter value");
            param->appendOption("None");
            param->appendOption("With Red");
            param->appendOption("With Green");
            param->setDefault(0);
            param->setParent(*group);
            advancedPage->addChild(*param);
        }
    }
    
    // Replace/Remove/Output Group
    {
        GroupParamDescriptor* group = p_Desc.defineGroupParam("utilityGroup");
        group->setLabels("Utility Controls", "Utility Controls", "Utility Controls");
        group->setHint("Channel replacement, removal, and output options");
        advancedPage->addChild(*group);
        
        {
            ChoiceParamDescriptor* param = p_Desc.defineChoiceParam("copyRedSource");
            param->setLabels("🔴↔ Replace Red", "🔴↔ Replace Red", "🔴↔ Replace Red");
            param->setScriptName("copyRedSource");
            param->setHint("Copy other channel into red");
            param->appendOption("None");
            param->appendOption("With Green");
            param->appendOption("With Blue");
            param->setDefault(0);
            param->setParent(*group);
            advancedPage->addChild(*param);
        }
        
        {
            ChoiceParamDescriptor* param = p_Desc.defineChoiceParam("copyGreenSource");
            param->setLabels("🟢↔ Replace Green", "🟢↔ Replace Green", "🟢↔ Replace Green");
            param->setScriptName("copyGreenSource");
            param->setHint("Copy other channel into green");
            param->appendOption("None");
            param->appendOption("With Red");
            param->appendOption("With Blue");
            param->setDefault(0);
            param->setParent(*group);
            advancedPage->addChild(*param);
        }
        
        {
            ChoiceParamDescriptor* param = p_Desc.defineChoiceParam("copyBlueSource");
            param->setLabels("🔵↔ Replace Blue", "🔵↔ Replace Blue", "🔵↔ Replace Blue");
            param->setScriptName("copyBlueSource");
            param->setHint("Copy other channel into blue");
            param->appendOption("None");
            param->appendOption("With Red");
            param->appendOption("With Green");
            param->setDefault(0);
            param->setParent(*group);
            advancedPage->addChild(*param);
        }
        
        {
            ChoiceParamDescriptor* param = p_Desc.defineChoiceParam("channelRemovalMode");
            param->setLabels("🗑️ Channel Removal", "🗑️ Channel Removal", "🗑️ Channel Removal");
            param->setScriptName("channelRemovalMode");
            param->setHint("Mute channel(s) for check");
            param->appendOption("None");
            param->appendOption("Remove Red");
            param->appendOption("Remove Green");
            param->appendOption("Remove Blue");
            param->appendOption("Remove All");
            param->setDefault(0);
            param->setParent(*group);
            advancedPage->addChild(*param);
        }
        
        {
            BooleanParamDescriptor* param = p_Desc.defineBooleanParam("outputToCineon");
            param->setLabels("🎞️ Output to Cineon Log", "🎞️ Output to Cineon Log", "🎞️ Output to Cineon Log");
            param->setScriptName("outputToCineon");
            param->setHint("View in Cineon log space");
            param->setDefault(false);
            param->setParent(*group);
            advancedPage->addChild(*param);
        }
    }
}

ImageEffect* FadedBalancerPluginFactory::createInstance(OfxImageEffectHandle p_Handle, ContextEnum /*p_Context*/)
{
    return new FadedBalancerPlugin(p_Handle);
}

void OFX::Plugin::getPluginIDs(PluginFactoryArray& p_FactoryArray)
{
    static FadedBalancerPluginFactory fadedBalancerPlugin;
    p_FactoryArray.push_back(&fadedBalancerPlugin);
}

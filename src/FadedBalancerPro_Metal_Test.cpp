// CORRECTED Metal Test Implementation - Following Official GPUGain Pattern EXACTLY
// The previous version crashed because we managed Metal resources incorrectly

#include <stdio.h>
#include <cmath>

#ifdef __APPLE__
#import <Metal/Metal.h>
#include <unordered_map>
#include <mutex>
#endif

#include "ofxsImageEffect.h"
#include "ofxsMultiThread.h"
#include "ofxsProcessing.h"
#include "ofxsLog.h"

#define kPluginName "FadedBalancer Test Metal Fixed"
#define kPluginGrouping "FabioColor"
#define kPluginDescription "Corrected Metal test following official GPUGain pattern exactly"
#define kPluginIdentifier "com.fabiocolor.FadedBalancerTestMetalFixed"
#define kPluginVersionMajor 1
#define kPluginVersionMinor 0

#define kSupportsTiles false
#define kSupportsMultiResolution false
#define kSupportsMultipleClipPARs false

////////////////////////////////////////////////////////////////////////////////
// METAL KERNEL - Exact copy of official GPUGain pattern
////////////////////////////////////////////////////////////////////////////////

#ifdef __APPLE__

const char* kernelSource = 
"#include <metal_stdlib>\n"
"using namespace metal;\n"
"kernel void TestKernel(constant int& p_Width [[buffer (11)]], constant int& p_Height [[buffer (12)]], constant float& p_GainR [[buffer (13)]],\n"
"                       constant float& p_GainG [[buffer (14)]], constant float& p_GainB [[buffer (15)]], constant float& p_Offset [[buffer (16)]],\n"
"                       const device float* p_Input [[buffer (0)]], device float* p_Output [[buffer (8)]], uint2 id [[ thread_position_in_grid ]])\n"
"{\n"
"   if ((id.x < p_Width) && (id.y < p_Height))\n"
"   {\n"
"       const int index = ((id.y * p_Width) + id.x) * 4;\n"
"       p_Output[index + 0] = p_Input[index + 0] * p_GainR + p_Offset;\n"
"       p_Output[index + 1] = p_Input[index + 1] * p_GainG + p_Offset;\n"
"       p_Output[index + 2] = p_Input[index + 2] * p_GainB + p_Offset;\n"
"       p_Output[index + 3] = p_Input[index + 3];\n"
"   }\n"
"}\n";

// CRITICAL: Use per-queue pipeline caching like official example
std::mutex s_PipelineQueueMutex;
typedef std::unordered_map<id<MTLCommandQueue>, id<MTLComputePipelineState>> PipelineQueueMap;
PipelineQueueMap s_PipelineQueueMap;

// CRITICAL: Follow official RunMetalKernel signature and implementation exactly
void RunMetalKernel(void* p_CmdQ, int p_Width, int p_Height, float* p_Gain, const float* p_Input, float* p_Output)
{
    const char* kernelName = "TestKernel";

    id<MTLCommandQueue>            queue = static_cast<id<MTLCommandQueue>>(p_CmdQ);
    id<MTLDevice>                  device = queue.device;  // Use host's device!
    id<MTLLibrary>                 metalLibrary;
    id<MTLFunction>                kernelFunction;
    id<MTLComputePipelineState>    pipelineState;
    NSError* err;

    std::unique_lock<std::mutex> lock(s_PipelineQueueMutex);

    const auto it = s_PipelineQueueMap.find(queue);
    if (it == s_PipelineQueueMap.end())
    {
        MTLCompileOptions* options = [MTLCompileOptions new];
        if (@available(macOS 15.0, iOS 18.0, *)) {
            options.mathMode = MTLMathModeFast;
        } else {
            #pragma clang diagnostic push
            #pragma clang diagnostic ignored "-Wdeprecated-declarations"
            options.fastMathEnabled = YES;
            #pragma clang diagnostic pop
        }
        if (!(metalLibrary = [device newLibraryWithSource:@(kernelSource) options:options error:&err]))
        {
            fprintf(stderr, "Failed to load metal library, %s\n", err.localizedDescription.UTF8String);
            [options release];
            return;
        }
        [options release];
        if (!(kernelFunction = [metalLibrary newFunctionWithName:[NSString stringWithUTF8String:kernelName]]))
        {
            fprintf(stderr, "Failed to retrieve kernel\n");
            [metalLibrary release];
            return;
        }
        if (!(pipelineState = [device newComputePipelineStateWithFunction:kernelFunction error:&err]))
        {
            fprintf(stderr, "Unable to compile, %s\n", err.localizedDescription.UTF8String);
            [metalLibrary release];
            [kernelFunction release];
            return;
        }

        s_PipelineQueueMap[queue] = pipelineState;

        [metalLibrary release];
        [kernelFunction release];
    }
    else
    {
        pipelineState = it->second;
    }

    // CRITICAL: Use host-provided buffers, not our own textures!
    id<MTLBuffer> srcDeviceBuf = reinterpret_cast<id<MTLBuffer>>(const_cast<float *>(p_Input));
    id<MTLBuffer> dstDeviceBuf = reinterpret_cast<id<MTLBuffer>>(p_Output);

    id<MTLCommandBuffer> commandBuffer = [queue commandBuffer];
    commandBuffer.label = [NSString stringWithFormat:@"TestKernel"];

    id<MTLComputeCommandEncoder> computeEncoder = [commandBuffer computeCommandEncoder];
    [computeEncoder setComputePipelineState:pipelineState];

    int exeWidth = [pipelineState threadExecutionWidth];
    MTLSize threadGroupCount = MTLSizeMake(exeWidth, 1, 1);
    MTLSize threadGroups = MTLSizeMake((p_Width + exeWidth - 1)/exeWidth, p_Height, 1);

    // CRITICAL: Use exact buffer indices from official example
    [computeEncoder setBuffer:srcDeviceBuf offset:0 atIndex:0];
    [computeEncoder setBuffer:dstDeviceBuf offset:0 atIndex:8];
    [computeEncoder setBytes:&p_Width length:sizeof(int) atIndex:11];
    [computeEncoder setBytes:&p_Height length:sizeof(int) atIndex:12];
    [computeEncoder setBytes:&p_Gain[0] length:sizeof(float) atIndex:13];
    [computeEncoder setBytes:&p_Gain[1] length:sizeof(float) atIndex:14];
    [computeEncoder setBytes:&p_Gain[2] length:sizeof(float) atIndex:15];
    [computeEncoder setBytes:&p_Gain[3] length:sizeof(float) atIndex:16];

    [computeEncoder dispatchThreadgroups:threadGroups threadsPerThreadgroup:threadGroupCount];

    [computeEncoder endEncoding];
    [commandBuffer commit];
}

#endif // __APPLE__

////////////////////////////////////////////////////////////////////////////////
// IMAGE PROCESSOR - Following official GainExample pattern exactly
////////////////////////////////////////////////////////////////////////////////

class TestProcessorFixed : public OFX::ImageProcessor
{
public:
    explicit TestProcessorFixed(OFX::ImageEffect& p_Instance);
    
    virtual void processImagesMetal();
    virtual void multiThreadProcessImages(OfxRectI p_ProcWindow);
    
    void setSrcImg(OFX::Image* p_SrcImg);
    void setScales(float p_ScaleR, float p_ScaleG, float p_ScaleB, float p_Offset);

private:
    OFX::Image* _srcImg;
    float _scales[4];
};

TestProcessorFixed::TestProcessorFixed(OFX::ImageEffect& p_Instance)
    : OFX::ImageProcessor(p_Instance)
    , _srcImg(nullptr)
{
    _scales[0] = 1.0f;
    _scales[1] = 1.0f;
    _scales[2] = 1.0f;
    _scales[3] = 0.0f;
}

void TestProcessorFixed::processImagesMetal()
{
#ifdef __APPLE__
    // CRITICAL: Follow official GainExample::processImagesMetal() exactly
    const OfxRectI& bounds = _srcImg->getBounds();
    const int width = bounds.x2 - bounds.x1;
    const int height = bounds.y2 - bounds.y1;

    float* input = static_cast<float*>(_srcImg->getPixelData());
    float* output = static_cast<float*>(_dstImg->getPixelData());

    // CRITICAL: Use host's Metal command queue, don't create our own!
    RunMetalKernel(_pMetalCmdQ, width, height, _scales, input, output);
#endif
}

void TestProcessorFixed::multiThreadProcessImages(OfxRectI p_ProcWindow)
{
    // CPU fallback (safe and simple)
    for (int y = p_ProcWindow.y1; y < p_ProcWindow.y2; ++y) {
        if (_effect.abort()) break;
        
        float* dstPix = static_cast<float*>(_dstImg->getPixelAddress(p_ProcWindow.x1, y));
        
        for (int x = p_ProcWindow.x1; x < p_ProcWindow.x2; ++x) {
            float* srcPix = static_cast<float*>(_srcImg ? _srcImg->getPixelAddress(x, y) : nullptr);
            
            if (srcPix) {
                dstPix[0] = std::max(0.0f, std::min(1.0f, srcPix[0] * _scales[0] + _scales[3])); // R
                dstPix[1] = std::max(0.0f, std::min(1.0f, srcPix[1] * _scales[1] + _scales[3])); // G
                dstPix[2] = std::max(0.0f, std::min(1.0f, srcPix[2] * _scales[2] + _scales[3])); // B
                dstPix[3] = srcPix[3]; // A
            } else {
                dstPix[0] = dstPix[1] = dstPix[2] = dstPix[3] = 0.0f;
            }
            
            dstPix += 4;
        }
    }
}

void TestProcessorFixed::setSrcImg(OFX::Image* p_SrcImg)
{
    _srcImg = p_SrcImg;
}

void TestProcessorFixed::setScales(float p_ScaleR, float p_ScaleG, float p_ScaleB, float p_Offset)
{
    _scales[0] = p_ScaleR;
    _scales[1] = p_ScaleG;
    _scales[2] = p_ScaleB;
    _scales[3] = p_Offset;
}

////////////////////////////////////////////////////////////////////////////////
// PLUGIN CLASS - Following official GPUGain pattern exactly
////////////////////////////////////////////////////////////////////////////////

class FadedBalancerTestMetalFixed : public OFX::ImageEffect
{
public:
    explicit FadedBalancerTestMetalFixed(OfxImageEffectHandle p_Handle);
    
    virtual void render(const OFX::RenderArguments& p_Args);
    virtual bool isIdentity(const OFX::IsIdentityArguments& p_Args, OFX::Clip*& p_IdentityClip, double& p_IdentityTime);
    
    void setupAndProcess(TestProcessorFixed& p_Processor, const OFX::RenderArguments& p_Args);

private:
    OFX::Clip* m_DstClip;
    OFX::Clip* m_SrcClip;
    
    OFX::DoubleParam* m_GainR;
    OFX::DoubleParam* m_GainG;
    OFX::DoubleParam* m_GainB;
    OFX::DoubleParam* m_Offset;
};

FadedBalancerTestMetalFixed::FadedBalancerTestMetalFixed(OfxImageEffectHandle p_Handle)
    : ImageEffect(p_Handle)
{
    m_DstClip = fetchClip(kOfxImageEffectOutputClipName);
    m_SrcClip = fetchClip(kOfxImageEffectSimpleSourceClipName);
    
    m_GainR = fetchDoubleParam("gainR");
    m_GainG = fetchDoubleParam("gainG");
    m_GainB = fetchDoubleParam("gainB");
    m_Offset = fetchDoubleParam("offset");
}

void FadedBalancerTestMetalFixed::render(const OFX::RenderArguments& p_Args)
{
    if ((m_DstClip->getPixelDepth() == OFX::eBitDepthFloat) && 
        (m_DstClip->getPixelComponents() == OFX::ePixelComponentRGBA)) {
        
        TestProcessorFixed processor(*this);
        setupAndProcess(processor, p_Args);
    } else {
        OFX::throwSuiteStatusException(kOfxStatErrUnsupported);
    }
}

bool FadedBalancerTestMetalFixed::isIdentity(const OFX::IsIdentityArguments& p_Args, OFX::Clip*& p_IdentityClip, double& p_IdentityTime)
{
    double gainR = m_GainR->getValueAtTime(p_Args.time);
    double gainG = m_GainG->getValueAtTime(p_Args.time);
    double gainB = m_GainB->getValueAtTime(p_Args.time);
    double offset = m_Offset->getValueAtTime(p_Args.time);
    
    if ((gainR == 1.0) && (gainG == 1.0) && (gainB == 1.0) && (offset == 0.0)) {
        p_IdentityClip = m_SrcClip;
        p_IdentityTime = p_Args.time;
        return true;
    }
    
    return false;
}

void FadedBalancerTestMetalFixed::setupAndProcess(TestProcessorFixed& p_Processor, const OFX::RenderArguments& p_Args)
{
    // CRITICAL: Follow official GPUGain::setupAndProcess exactly
    std::unique_ptr<OFX::Image> dst(m_DstClip->fetchImage(p_Args.time));
    std::unique_ptr<OFX::Image> src(m_SrcClip->fetchImage(p_Args.time));
    
    if (!src.get() || !dst.get()) {
        return;
    }
    
    if ((src->getPixelDepth() != dst->getPixelDepth()) || 
        (src->getPixelComponents() != dst->getPixelComponents())) {
        OFX::throwSuiteStatusException(kOfxStatErrValue);
    }
    
    double gainR = m_GainR->getValueAtTime(p_Args.time);
    double gainG = m_GainG->getValueAtTime(p_Args.time);
    double gainB = m_GainB->getValueAtTime(p_Args.time);
    double offset = m_Offset->getValueAtTime(p_Args.time);
    
    p_Processor.setDstImg(dst.get());
    p_Processor.setSrcImg(src.get());
    
    // CRITICAL: Setup GPU render arguments exactly like official example
    p_Processor.setGPURenderArgs(p_Args);
    
    p_Processor.setRenderWindow(p_Args.renderWindow);
    p_Processor.setScales(gainR, gainG, gainB, offset);
    
    p_Processor.process();
}

////////////////////////////////////////////////////////////////////////////////
// PLUGIN FACTORY - Following official GPUGain pattern exactly
////////////////////////////////////////////////////////////////////////////////

using namespace OFX;

class FadedBalancerTestMetalFixedFactory : public OFX::PluginFactoryHelper<FadedBalancerTestMetalFixedFactory>
{
public:
    FadedBalancerTestMetalFixedFactory();
    virtual void describe(OFX::ImageEffectDescriptor& p_Desc);
    virtual void describeInContext(OFX::ImageEffectDescriptor& p_Desc, OFX::ContextEnum p_Context);
    virtual ImageEffect* createInstance(OfxImageEffectHandle p_Handle, ContextEnum p_Context);
};

FadedBalancerTestMetalFixedFactory::FadedBalancerTestMetalFixedFactory()
    : OFX::PluginFactoryHelper<FadedBalancerTestMetalFixedFactory>(kPluginIdentifier, kPluginVersionMajor, kPluginVersionMinor)
{
}

void FadedBalancerTestMetalFixedFactory::describe(OFX::ImageEffectDescriptor& p_Desc)
{
    p_Desc.setLabels(kPluginName, kPluginName, kPluginName);
    p_Desc.setPluginGrouping(kPluginGrouping);
    p_Desc.setPluginDescription(kPluginDescription);
    
    p_Desc.addSupportedContext(eContextFilter);
    p_Desc.addSupportedContext(eContextGeneral);
    
    p_Desc.addSupportedBitDepth(eBitDepthFloat);
    
    p_Desc.setSingleInstance(false);
    p_Desc.setHostFrameThreading(false);
    p_Desc.setSupportsMultiResolution(kSupportsMultiResolution);
    p_Desc.setSupportsTiles(kSupportsTiles);
    p_Desc.setTemporalClipAccess(false);
    p_Desc.setRenderTwiceAlways(false);
    p_Desc.setSupportsMultipleClipPARs(kSupportsMultipleClipPARs);
    
    // CRITICAL: GPU flags exactly like official GPUGain
#ifdef __APPLE__
    p_Desc.setSupportsMetalRender(true);
#endif
    
    p_Desc.setSupportsOpenCLRender(false);
    p_Desc.setSupportsCudaRender(false);
}

void FadedBalancerTestMetalFixedFactory::describeInContext(OFX::ImageEffectDescriptor& p_Desc, OFX::ContextEnum p_Context)
{
    // CRITICAL: Clip setup exactly like official example
    ClipDescriptor* srcClip = p_Desc.defineClip(kOfxImageEffectSimpleSourceClipName);
    srcClip->addSupportedComponent(ePixelComponentRGBA);
    srcClip->setTemporalClipAccess(false);
    srcClip->setSupportsTiles(kSupportsTiles);
    srcClip->setIsMask(false);
    
    ClipDescriptor* dstClip = p_Desc.defineClip(kOfxImageEffectOutputClipName);
    dstClip->addSupportedComponent(ePixelComponentRGBA);
    dstClip->setSupportsTiles(kSupportsTiles);
    
    PageParamDescriptor* page = p_Desc.definePageParam("Controls");
    
    // Simple parameters
    {
        DoubleParamDescriptor* param = p_Desc.defineDoubleParam("gainR");
        param->setLabels("Red Gain", "Red Gain", "Red Gain");
        param->setDefault(1.0);
        param->setRange(0.0, 4.0);
        param->setIncrement(0.01);
        param->setDisplayRange(0.0, 2.0);
        param->setDoubleType(eDoubleTypeScale);
        page->addChild(*param);
    }
    
    {
        DoubleParamDescriptor* param = p_Desc.defineDoubleParam("gainG");
        param->setLabels("Green Gain", "Green Gain", "Green Gain");
        param->setDefault(1.0);
        param->setRange(0.0, 4.0);
        param->setIncrement(0.01);
        param->setDisplayRange(0.0, 2.0);
        param->setDoubleType(eDoubleTypeScale);
        page->addChild(*param);
    }
    
    {
        DoubleParamDescriptor* param = p_Desc.defineDoubleParam("gainB");
        param->setLabels("Blue Gain", "Blue Gain", "Blue Gain");
        param->setDefault(1.0);
        param->setRange(0.0, 4.0);
        param->setIncrement(0.01);
        param->setDisplayRange(0.0, 2.0);
        param->setDoubleType(eDoubleTypeScale);
        page->addChild(*param);
    }
    
    {
        DoubleParamDescriptor* param = p_Desc.defineDoubleParam("offset");
        param->setLabels("Offset", "Offset", "Offset");
        param->setDefault(0.0);
        param->setRange(-1.0, 1.0);
        param->setIncrement(0.001);
        param->setDisplayRange(-0.2, 0.2);
        param->setDoubleType(eDoubleTypePlain);
        page->addChild(*param);
    }
}

ImageEffect* FadedBalancerTestMetalFixedFactory::createInstance(OfxImageEffectHandle p_Handle, ContextEnum p_Context)
{
    return new FadedBalancerTestMetalFixed(p_Handle);
}

////////////////////////////////////////////////////////////////////////////////
// PLUGIN REGISTRATION
////////////////////////////////////////////////////////////////////////////////

void OFX::Plugin::getPluginIDs(PluginFactoryArray& p_FactoryArray)
{
    static FadedBalancerTestMetalFixedFactory testMetalFixedPlugin;
    p_FactoryArray.push_back(&testMetalFixedPlugin);
}

# FadedBalancer v2.0: AI-Powered Architecture Plan

**Date:** August 21, 2025  
**Target Release:** v2.0  
**Status:** 🚧 ARCHITECTURE PLANNING

## 🎯 Vision Statement

Transform FadedBalancer from algorithmic color correction to AI-powered color restoration, enabling:
- **Creative Mode**: AI predicts original colors from faded footage alone  
- **Reference Mode**: AI transfers colors from reference material to high-quality source
- **Strict Preservation**: Only chrominance modified, spatial/resolution data untouched

## 🏗️ Technical Architecture

### **Core Design Principles**
1. **Chrominance-Only Processing** → Preserve all spatial and luminance information
2. **API-First Design** → Support multiple inference providers (OpenRouter, local OLAMA)
3. **OFX Pipeline Integration** → Seamless integration with existing v1.4.0 codebase
4. **Real-Time Preview** → Fast inference for interactive workflows
5. **Quality Preservation** → No upscaling, denoising, or spatial modifications

### **Processing Pipeline v2.0**

```
Input Frame(s)
    ↓
Frame Preprocessing
    ├── Resolution Detection
    ├── Color Space Validation  
    ├── Chrominance Extraction (optional)
    └── Quality Assessment
    ↓
AI Mode Selection
    ├── Creative Mode (single frame)
    ├── Reference Mode (frame + reference)
    └── Legacy Mode (v1.4.0 fallback)
    ↓
API Inference Call
    ├── OpenRouter API (cloud)
    ├── OLAMA API (local)
    └── Error Handling & Fallback
    ↓
Result Processing
    ├── Chrominance Isolation
    ├── Spatial Data Preservation
    ├── Quality Validation
    └── Seamless Compositing
    ↓
Output Frame
```

### **Inference Providers**

#### **Cloud APIs (OpenRouter)**
```cpp
struct CloudInferenceConfig {
    std::string apiKey;
    std::string baseURL = "https://openrouter.ai/api/v1";
    std::string model = "stability-ai/stable-diffusion-3"; // or runway-ml
    int timeout = 30; // seconds
    bool fallbackEnabled = true;
};
```

#### **Local Server (OLAMA)**
```cpp
struct LocalInferenceConfig {
    std::string serverURL = "http://localhost:11434";
    std::string model = "llava:13b"; // or custom vision model
    int timeout = 60; // seconds for local processing
    bool gpuAcceleration = true;
};
```

### **Data Flow Architecture**

#### **Creative Mode Processing**
```cpp
struct CreativeModeRequest {
    // Input
    cv::Mat fadedFrame;           // Source faded image
    std::string prompt = "restore original colors, preserve detail";
    float creativeStrength = 0.8; // How much AI can interpret
    
    // Processing constraints
    bool preserveSpatial = true;
    bool preserveResolution = true;
    bool chrominanceOnly = true;
    
    // Output
    cv::Mat restoredFrame;
    float confidence;             // AI confidence score
    std::string processingLog;    // What the AI attempted
};
```

#### **Reference Mode Processing**
```cpp
struct ReferenceModeRequest {
    // Input
    cv::Mat fadedFrame;           // High-quality faded source
    cv::Mat referenceFrame;       // Lower-quality correct colors
    std::string transferMode = "chrominance_only";
    
    // Processing options
    bool temporalConsistency = true;  // For video sequences
    float blendStrength = 1.0;        // How much to trust reference
    
    // Output
    cv::Mat correctedFrame;
    cv::Mat confidenceMap;            // Per-pixel confidence
    std::string analysisReport;       // Color transfer analysis
};
```

### **Chrominance Preservation System**

#### **Color Space Operations**
```cpp
class ChrominancePreserver {
public:
    // Separate chrominance from luminance
    void separateChannels(const cv::Mat& input, 
                         cv::Mat& luminance, 
                         cv::Mat& chrominance);
    
    // Apply AI-corrected chrominance to original luminance
    cv::Mat combineChannels(const cv::Mat& originalLuminance,
                           const cv::Mat& aiChrominance);
    
    // Validate that only chrominance was modified
    bool validateChrominanceOnly(const cv::Mat& original, 
                                const cv::Mat& processed);
    
    // Extract chrominance diff for debugging
    cv::Mat extractChrominanceDiff(const cv::Mat& before, 
                                  const cv::Mat& after);
};
```

#### **Quality Validation Pipeline**
```cpp
struct QualityMetrics {
    float spatialSimilarity;      // SSIM for spatial preservation
    float resolutionMatch;        // Exact resolution preservation
    float luminancePreservation;  // How much luma was changed
    float chrominanceChange;      // How much chroma was modified
    bool hasArtifacts;           // Artifact detection
    std::string validationLog;   // Detailed quality report
};
```

## 🔌 OFX Integration Architecture

### **Extended ImageScaler Class**
```cpp
class AIImageScaler : public ImageScaler {
private:
    // AI Processing components
    std::unique_ptr<AIInferenceEngine> aiEngine;
    std::unique_ptr<ChrominancePreserver> chromaProcessor;
    std::unique_ptr<QualityValidator> qualityChecker;
    
    // Processing modes
    enum ProcessingMode {
        LEGACY_V1_4_0,      // Original algorithmic processing
        AI_CREATIVE,        // Single frame AI restoration
        AI_REFERENCE,       // Reference-guided restoration
        AI_HYBRID          // AI + algorithmic combination
    };
    
    ProcessingMode currentMode;
    
public:
    // Extended processing pipeline
    void multiThreadProcessImages(OfxRectI p_ProcWindow) override;
    
    // AI-specific methods
    void setAIMode(ProcessingMode mode);
    void setInferenceConfig(const InferenceConfig& config);
    void setReferenceFrame(const cv::Mat& reference);
    
    // Quality control
    QualityMetrics getLastProcessingMetrics();
    bool enableFallbackToLegacy(bool enable);
};
```

### **Parameter Extensions**
```cpp
// New v2.0 parameters (in addition to existing 59)
enum AIParameters {
    AI_MODE,                    // Creative/Reference/Legacy
    AI_PROVIDER,               // OpenRouter/OLAMA/Disabled
    AI_MODEL_SELECTION,        // Model choice per provider
    AI_CREATIVE_STRENGTH,      // How much AI can interpret
    AI_REFERENCE_BLEND,        // Reference influence strength
    AI_FALLBACK_ENABLED,       // Auto-fallback to legacy mode
    AI_QUALITY_THRESHOLD,      // Minimum quality for AI results
    AI_TEMPORAL_CONSISTENCY,   // For video processing
    AI_DEBUG_MODE,            // Show confidence maps/metrics
    AI_PROCESSING_TIMEOUT     // Max time per frame
};
```

## 🌐 Network Architecture

### **Inference Engine Interface**
```cpp
class AIInferenceEngine {
public:
    virtual ~AIInferenceEngine() = default;
    
    // Core inference methods
    virtual InferenceResult processCreative(const CreativeModeRequest& request) = 0;
    virtual InferenceResult processReference(const ReferenceModeRequest& request) = 0;
    
    // Configuration
    virtual bool configure(const InferenceConfig& config) = 0;
    virtual bool testConnection() = 0;
    virtual std::string getModelInfo() = 0;
    
    // Performance monitoring
    virtual PerformanceMetrics getMetrics() = 0;
    virtual void resetMetrics() = 0;
};
```

### **OpenRouter Implementation**
```cpp
class OpenRouterEngine : public AIInferenceEngine {
private:
    std::string apiKey;
    std::string selectedModel;
    HttpClient httpClient;
    
public:
    InferenceResult processCreative(const CreativeModeRequest& request) override {
        // Convert image to base64
        std::string imageData = encodeBase64(request.fadedFrame);
        
        // Build API request
        json apiRequest = {
            {"model", selectedModel},
            {"prompt", "Restore original colors of this faded film frame. "
                      "Preserve all spatial detail and resolution. "
                      "Only modify chrominance information."},
            {"image", imageData},
            {"parameters", {
                {"preserve_detail", true},
                {"chrominance_only", true},
                {"strength", request.creativeStrength}
            }}
        };
        
        // Send request and process response
        return processAPIResponse(httpClient.post("/inference", apiRequest));
    }
};
```

### **OLAMA Local Implementation**
```cpp
class OLAMAEngine : public AIInferenceEngine {
private:
    std::string serverURL;
    std::string selectedModel;
    bool gpuAcceleration;
    
public:
    InferenceResult processReference(const ReferenceModeRequest& request) override {
        // Prepare local inference request
        json localRequest = {
            {"model", selectedModel},
            {"task", "color_transfer"},
            {"source_image", encodeBase64(request.fadedFrame)},
            {"reference_image", encodeBase64(request.referenceFrame)},
            {"constraints", {
                {"preserve_spatial", true},
                {"preserve_resolution", true},
                {"transfer_mode", "chrominance_only"}
            }}
        };
        
        // Local server communication
        return processLocalResponse(sendToOLAMA(localRequest));
    }
};
```

## 🔧 Implementation Phases

### **Phase 1: Foundation (v2.0.0-alpha)**
- [ ] Extend OFX parameter system for AI controls
- [ ] Implement ChrominancePreserver class
- [ ] Create AIInferenceEngine interface
- [ ] Add basic OpenRouter connectivity
- [ ] Implement quality validation system

### **Phase 2: Core AI Integration (v2.0.0-beta)**
- [ ] Complete OpenRouter implementation
- [ ] Add OLAMA local server support
- [ ] Implement Creative Mode processing
- [ ] Add Reference Mode processing
- [ ] Create fallback mechanisms

### **Phase 3: Production Hardening (v2.0.0-rc)**
- [ ] Performance optimization
- [ ] Error handling and recovery
- [ ] User experience polish
- [ ] Comprehensive testing
- [ ] Documentation completion

### **Phase 4: Advanced Features (v2.0.1+)**
- [ ] Temporal consistency for video
- [ ] Custom model training workflows
- [ ] Batch processing capabilities
- [ ] Advanced quality metrics
- [ ] HDR/extended gamut support

## 🧪 Model Integration Strategy

### **Recommended Models**

#### **For Creative Mode (Single Frame)**
- **Stability AI SD3.5** → Good spatial preservation
- **RunwayML Gen-3** → Video-aware processing
- **FLUX.1 Pro** → High-quality image translation

#### **For Reference Mode (Color Transfer)**
- **LLaVA 13B** → Local vision-language model
- **CogVLM** → Strong color understanding
- **Custom Fine-tuned Models** → Trained on film restoration datasets

### **Prompt Engineering**
```cpp
struct PromptTemplates {
    // Creative mode prompts
    static const std::string CREATIVE_RESTORE = 
        "Restore the original colors of this faded film frame. "
        "The image has chromogenic dye fading typical of {film_stock}. "
        "Preserve all spatial details, resolution, and grain structure. "
        "Only modify color information, do not denoise or upscale. "
        "Maintain natural film characteristics.";
    
    // Reference mode prompts  
    static const std::string REFERENCE_TRANSFER =
        "Transfer the color palette from the reference image to the source image. "
        "The source has higher resolution but faded colors. "
        "The reference has correct colors but lower quality. "
        "Preserve all spatial detail from the source. "
        "Only transfer chrominance information.";
};
```

## 🔒 Quality Control & Validation

### **Mandatory Checks**
1. **Spatial Preservation** → SSIM > 0.95 vs original
2. **Resolution Match** → Exact pixel dimensions maintained  
3. **Luminance Preservation** → Optional but configurable
4. **Artifact Detection** → No AI hallucinations in detail areas
5. **Color Space Validity** → Output within expected gamut

### **Fallback Mechanisms**
```cpp
class QualityController {
public:
    bool validateAIResult(const cv::Mat& original, 
                         const cv::Mat& aiProcessed,
                         const QualityThresholds& thresholds);
    
    cv::Mat applyFallbackStrategy(const cv::Mat& original,
                                 const cv::Mat& failedAI,
                                 FallbackMode mode);
    
    enum FallbackMode {
        RETRY_LOWER_STRENGTH,    // Reduce AI influence
        HYBRID_AI_ALGORITHMIC,   // Blend AI + v1.4.0
        PURE_LEGACY_V1_4_0,     // Fall back to algorithmic
        USER_INTERVENTION        // Stop and ask user
    };
};
```

## 💡 Implementation Benefits

### **For Users**
- **Intelligent Restoration** → AI understands film characteristics
- **Reference-Based Precision** → Transfer colors from known good source
- **Quality Guarantee** → Strict preservation of spatial information
- **Workflow Integration** → Works within existing Resolve timeline

### **For Colorists**
- **Creative Starting Point** → AI provides intelligent first pass
- **Manual Refinement** → Can adjust AI results with v1.4.0 tools
- **Quality Control** → Built-in validation and fallback options
- **Time Savings** → Faster than manual color matching

### **For Post Houses**
- **Scalable Processing** → Cloud APIs for heavy workloads
- **Local Control** → OLAMA for sensitive content
- **Cost Management** → Configurable API usage limits
- **Quality Assurance** → Automated validation workflows

## 🚀 Next Steps for Development

1. **Research Phase** → Test model capabilities with sample faded footage
2. **Prototype Development** → Build basic OpenRouter integration
3. **Quality Testing** → Validate chrominance-only preservation
4. **User Testing** → Get feedback from professional colorists
5. **Production Implementation** → Integrate with v1.4.0 codebase

---

This architecture provides a solid foundation for AI-powered color restoration while maintaining the quality and reliability that makes FadedBalancer trusted by colorists worldwide.

// Minimal test version of Faded Balancer to isolate UI issues
#include <algorithm>
#include <cmath>
#include <stdio.h>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <map>

#ifdef __APPLE__
#include <sys/stat.h>
#include <pwd.h>
#include <unistd.h>
#include <dirent.h>
#endif

#ifdef _WIN32
#include <windows.h>
#include <shlobj.h>
#include <direct.h>
#endif

#include "ofxsImageEffect.h"
#include "ofxsLog.h"
#include "ofxsMultiThread.h"
#include "ofxsProcessing.h"

#define kPluginName "FadedBalancerPro"
#define kPluginGrouping "FabioColor"
#define kPluginDescription                                                     \
  "Professional film restoration for chromogenic dye fading correction"
#define kPluginIdentifier "com.fabiocolor.FadedBalancer"
#define kPluginVersionMajor 1
#define kPluginVersionMinor 6

////////////////////////////////////////////////////////////////////////////////
// TEMPLATE MANAGER (shared with Metal version)
////////////////////////////////////////////////////////////////////////////////

struct TemplateData {
  std::string name;
  std::string description;
  std::map<std::string, double> doubleParams;
  std::map<std::string, int> intParams;
  std::map<std::string, bool> boolParams;
};

class TemplateManager {
public:
  static std::string getTemplatesDirectory() {
#ifdef __APPLE__
    const char* home = getenv("HOME");
    if (!home) {
      struct passwd* pw = getpwuid(getuid());
      if (pw) home = pw->pw_dir;
    }
    if (home) {
      std::string dir = std::string(home) + "/Documents/FadedBalancerPro/Templates";
      struct stat info;
      if (stat(dir.c_str(), &info) != 0) {
        mkdir((std::string(home) + "/Documents").c_str(), 0755);
        mkdir((std::string(home) + "/Documents/FadedBalancerPro").c_str(), 0755);
        mkdir(dir.c_str(), 0755);
      }
      return dir;
    }
#elif defined(_WIN32)
    char path[MAX_PATH];
    if (SUCCEEDED(SHGetFolderPathA(NULL, CSIDL_MYDOCUMENTS, NULL, SHGFP_TYPE_CURRENT, path))) {
      std::string dir = std::string(path) + "\\FadedBalancerPro\\Templates";
      _mkdir((std::string(path) + "\\FadedBalancerPro").c_str());
      _mkdir(dir.c_str());
      return dir;
    }
#else
    const char* home = getenv("HOME");
    if (home) {
      std::string dir = std::string(home) + "/Documents/FadedBalancerPro/Templates";
      mkdir((std::string(home) + "/Documents").c_str(), 0755);
      mkdir((std::string(home) + "/Documents/FadedBalancerPro").c_str(), 0755);
      mkdir(dir.c_str(), 0755);
      return dir;
    }
#endif
    return "./Templates";
  }

  static std::string sanitizeFileName(const std::string& name) {
    std::string sanitized = name;
    for (size_t i = 0; i < sanitized.length(); ++i) {
      char c = sanitized[i];
      if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || 
          c == '"' || c == '<' || c == '>' || c == '|') {
        sanitized[i] = '_';
      }
    }
    return sanitized;
  }

  static std::string escapeJson(const std::string& str) {
    std::string escaped;
    for (char c : str) {
      if (c == '"') escaped += "\\\"";
      else if (c == '\\') escaped += "\\\\";
      else if (c == '\n') escaped += "\\n";
      else if (c == '\r') escaped += "\\r";
      else if (c == '\t') escaped += "\\t";
      else escaped += c;
    }
    return escaped;
  }

  static bool saveTemplate(const TemplateData& templateData, std::string& errorMsg) {
    OFX::Log::print("[TemplateManager] saveTemplate: Starting save for template '%s'", templateData.name.c_str());
    try {
      std::string dir = getTemplatesDirectory();
      OFX::Log::print("[TemplateManager] saveTemplate: Templates directory: %s", dir.c_str());
      std::string filename = sanitizeFileName(templateData.name) + ".json";
#ifdef _WIN32
      std::string filepath = dir + "\\" + filename;
#else
      std::string filepath = dir + "/" + filename;
#endif
      OFX::Log::print("[TemplateManager] saveTemplate: Full filepath: %s", filepath.c_str());

      std::ofstream file(filepath);
      if (!file.is_open()) {
        errorMsg = "Failed to create template file";
        OFX::Log::error(true, "[TemplateManager] saveTemplate: Failed to open file for writing: %s", filepath.c_str());
        return false;
      }
      OFX::Log::print("[TemplateManager] saveTemplate: File opened successfully, writing %zu double params, %zu int params, %zu bool params", 
                      templateData.doubleParams.size(), templateData.intParams.size(), templateData.boolParams.size());

      file << "{\n";
      file << "  \"version\": \"1.0\",\n";
      file << "  \"name\": \"" << escapeJson(templateData.name) << "\",\n";
      file << "  \"description\": \"" << escapeJson(templateData.description) << "\",\n";
      file << "  \"parameters\": {\n";

      bool first = true;
      for (const auto& p : templateData.doubleParams) {
        if (!first) file << ",\n";
        file << "    \"" << escapeJson(p.first) << "\": " << p.second;
        first = false;
      }
      for (const auto& p : templateData.intParams) {
        if (!first) file << ",\n";
        file << "    \"" << escapeJson(p.first) << "\": " << p.second;
        first = false;
      }
      for (const auto& p : templateData.boolParams) {
        if (!first) file << ",\n";
        file << "    \"" << escapeJson(p.first) << "\": " << (p.second ? "true" : "false");
        first = false;
      }

      file << "\n  }\n";
      file << "}\n";
      file.close();
      OFX::Log::print("[TemplateManager] saveTemplate: Successfully saved template '%s' to %s", templateData.name.c_str(), filepath.c_str());
      return true;
    } catch (const std::exception& e) {
      errorMsg = std::string("Exception during save: ") + e.what();
      OFX::Log::error(true, "[TemplateManager] saveTemplate: Exception caught: %s", e.what());
      return false;
    } catch (...) {
      errorMsg = "Unknown exception during save";
      OFX::Log::error(true, "[TemplateManager] saveTemplate: Unknown exception caught");
      return false;
    }
  }

  static bool loadTemplate(const std::string& filepath, TemplateData& templateData, std::string& errorMsg) {
    OFX::Log::print("[TemplateManager] loadTemplate: Starting load from: %s", filepath.c_str());
    try {
      std::ifstream file(filepath);
      if (!file.is_open()) {
        errorMsg = "Failed to open template file";
        OFX::Log::error(true, "[TemplateManager] loadTemplate: Failed to open file: %s", filepath.c_str());
        return false;
      }
      OFX::Log::print("[TemplateManager] loadTemplate: File opened successfully, reading content...");

      std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
      file.close();
      OFX::Log::print("[TemplateManager] loadTemplate: Read %zu bytes from file", content.length());

      size_t namePos = content.find("\"name\"");
      if (namePos != std::string::npos) {
        size_t colonPos = content.find(':', namePos);
        size_t startQuote = content.find('"', colonPos);
        size_t endQuote = content.find('"', startQuote + 1);
        if (startQuote != std::string::npos && endQuote != std::string::npos) {
          templateData.name = content.substr(startQuote + 1, endQuote - startQuote - 1);
        }
      }

      size_t descPos = content.find("\"description\"");
      if (descPos != std::string::npos) {
        size_t colonPos = content.find(':', descPos);
        size_t startQuote = content.find('"', colonPos);
        size_t endQuote = content.find('"', startQuote + 1);
        if (startQuote != std::string::npos && endQuote != std::string::npos) {
          templateData.description = content.substr(startQuote + 1, endQuote - startQuote - 1);
        }
      }

      size_t paramsStart = content.find("\"parameters\"");
      if (paramsStart != std::string::npos) {
        size_t openBrace = content.find('{', paramsStart);
        size_t closeBrace = content.rfind('}');
        if (openBrace != std::string::npos && closeBrace != std::string::npos) {
          std::string paramsSection = content.substr(openBrace + 1, closeBrace - openBrace - 1);
          parseParameters(paramsSection, templateData);
        }
      }

      OFX::Log::print("[TemplateManager] loadTemplate: Successfully loaded template '%s' with %zu double params, %zu int params, %zu bool params",
                      templateData.name.c_str(), templateData.doubleParams.size(), templateData.intParams.size(), templateData.boolParams.size());
      return true;
    } catch (const std::exception& e) {
      errorMsg = std::string("Exception during load: ") + e.what();
      OFX::Log::error(true, "[TemplateManager] loadTemplate: Exception caught: %s", e.what());
      return false;
    } catch (...) {
      errorMsg = "Unknown exception during load";
      OFX::Log::error(true, "[TemplateManager] loadTemplate: Unknown exception caught");
      return false;
    }
  }

  static void parseParameters(const std::string& paramsSection, TemplateData& templateData) {
    std::istringstream iss(paramsSection);
    std::string line;
    while (std::getline(iss, line)) {
      line.erase(0, line.find_first_not_of(" \t"));
      if (line.empty() || line[0] == '}' || line[0] == '{') continue;

      size_t quoteStart = line.find('"');
      if (quoteStart == std::string::npos) continue;
      size_t quoteEnd = line.find('"', quoteStart + 1);
      if (quoteEnd == std::string::npos) continue;
      std::string key = line.substr(quoteStart + 1, quoteEnd - quoteStart - 1);

      size_t colonPos = line.find(':', quoteEnd);
      if (colonPos == std::string::npos) continue;
      std::string valueStr = line.substr(colonPos + 1);
      valueStr.erase(0, valueStr.find_first_not_of(" \t"));
      valueStr.erase(valueStr.find_last_not_of(" \t,") + 1);

      if (valueStr == "true") {
        templateData.boolParams[key] = true;
      } else if (valueStr == "false") {
        templateData.boolParams[key] = false;
      } else {
        char* end;
        double dval = strtod(valueStr.c_str(), &end);
        if (*end == '\0' || *end == ',' || *end == ' ') {
          templateData.doubleParams[key] = dval;
        } else {
          int ival = strtol(valueStr.c_str(), &end, 10);
          if (*end == '\0' || *end == ',' || *end == ' ') {
            templateData.intParams[key] = ival;
          }
        }
      }
    }
  }

  static std::vector<std::string> listCustomTemplates() {
    OFX::Log::print("[TemplateManager] listCustomTemplates: Starting template enumeration");
    std::vector<std::string> templates;
    try {
      std::string dir = getTemplatesDirectory();
      OFX::Log::print("[TemplateManager] listCustomTemplates: Scanning directory: %s", dir.c_str());
#ifdef __APPLE__
      DIR* d = opendir(dir.c_str());
      if (d) {
        struct dirent* entry;
        while ((entry = readdir(d)) != nullptr) {
          std::string filename = entry->d_name;
          if (filename.length() > 5 && filename.substr(filename.length() - 5) == ".json") {
            std::string name = filename.substr(0, filename.length() - 5);
            templates.push_back(name);
          }
        }
        closedir(d);
      }
#elif defined(_WIN32)
      WIN32_FIND_DATAA findData;
      HANDLE hFind = FindFirstFileA((dir + "\\*.json").c_str(), &findData);
      if (hFind != INVALID_HANDLE_VALUE) {
        do {
          std::string filename = findData.cFileName;
          if (filename.length() > 5) {
            std::string name = filename.substr(0, filename.length() - 5);
            templates.push_back(name);
          }
        } while (FindNextFileA(hFind, &findData));
        FindClose(hFind);
      }
#else
      DIR* d = opendir(dir.c_str());
      if (d) {
        struct dirent* entry;
        while ((entry = readdir(d)) != nullptr) {
          std::string filename = entry->d_name;
          if (filename.length() > 5 && filename.substr(filename.length() - 5) == ".json") {
            std::string name = filename.substr(0, filename.length() - 5);
            templates.push_back(name);
          }
        }
        closedir(d);
      }
#endif
      OFX::Log::print("[TemplateManager] listCustomTemplates: Found %zu templates", templates.size());
    } catch (const std::exception& e) {
      OFX::Log::error(true, "[TemplateManager] listCustomTemplates: Exception caught: %s", e.what());
    } catch (...) {
      OFX::Log::error(true, "[TemplateManager] listCustomTemplates: Unknown exception caught");
    }
    return templates;
  }

  static bool deleteTemplate(const std::string& name, std::string& errorMsg) {
    OFX::Log::print("[TemplateManager] deleteTemplate: Attempting to delete template '%s'", name.c_str());
    try {
      std::string dir = getTemplatesDirectory();
      std::string filename = sanitizeFileName(name) + ".json";
#ifdef _WIN32
      std::string filepath = dir + "\\" + filename;
#else
      std::string filepath = dir + "/" + filename;
#endif
      OFX::Log::print("[TemplateManager] deleteTemplate: Deleting file: %s", filepath.c_str());
      
      if (remove(filepath.c_str()) == 0) {
        OFX::Log::print("[TemplateManager] deleteTemplate: Successfully deleted template '%s'", name.c_str());
        return true;
      } else {
        errorMsg = "Failed to delete template file";
        OFX::Log::error(true, "[TemplateManager] deleteTemplate: remove() failed for %s", filepath.c_str());
        return false;
      }
    } catch (const std::exception& e) {
      errorMsg = std::string("Exception during delete: ") + e.what();
      OFX::Log::error(true, "[TemplateManager] deleteTemplate: Exception caught: %s", e.what());
      return false;
    } catch (...) {
      errorMsg = "Unknown exception during delete";
      OFX::Log::error(true, "[TemplateManager] deleteTemplate: Unknown exception caught");
      return false;
    }
  }
};

////////////////////////////////////////////////////////////////////////////////

class ImageScaler : public OFX::ImageProcessor {
public:
  explicit ImageScaler(OFX::ImageEffect &p_Instance);
  virtual void multiThreadProcessImages(OfxRectI p_ProcWindow);
  void setSrcImg(OFX::Image *p_SrcImg);
  void
  setFilmParams(float fadeCorrection, float globalOffset, float globalShadows,
                float globalMidtones, float globalHighlights, float redOffset,
                float redShadows, float redMidtones, float redHighlights,
                float greenOffset, float greenShadows, float greenMidtones,
                float greenHighlights, float blueOffset, float blueShadows,
                float blueMidtones, float blueHighlights, int preset,
                bool preserveLuminance, float redOutGreenIn, float redOutBlueIn,
                float greenOutRedIn, float greenOutBlueIn, float blueOutRedIn,
                float blueOutGreenIn, int redDarkenWith, int redLightenWith,
                int greenDarkenWith, int greenLightenWith, int blueDarkenWith,
                int blueLightenWith, float mixingShadowsStrength,
                float mixingHighlightsStrength, float donorLuminanceAdjust,
                int copyRedSource, int copyGreenSource, int copyBlueSource,
                int channelRemovalMode, int channelIsolation,
                bool outputToCineon);

private:
  OFX::Image *_srcImg;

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
  float _mixingShadowsStrength, _mixingHighlightsStrength,
      _donorLuminanceAdjust;
  int _copyRedSource, _copyGreenSource, _copyBlueSource;
  int _channelRemovalMode;
  int _channelIsolation;
  bool _outputToCineon;

  // Helper functions from v1.5.0 DCTL
  float safe_pow(float x, float y);
  void applyLGGO(float &r, float &g, float &b, float offsetR, float offsetG,
                 float offsetB, float shadowsR, float shadowsG, float shadowsB,
                 float midtonesR, float midtonesG, float midtonesB,
                 float highlightsR, float highlightsG, float highlightsB);
  void applyFadeCorrection(float &r, float &g, float &b, float fadeCorrection);
  void applyChannelMixer(float &r, float &g, float &b, float redOutGreenIn,
                         float redOutBlueIn, float greenOutRedIn,
                         float greenOutBlueIn, float blueOutRedIn,
                         float blueOutGreenIn);
  float linearToCineon(float linear);
};

ImageScaler::ImageScaler(OFX::ImageEffect &p_Instance)
    : OFX::ImageProcessor(p_Instance), _srcImg(nullptr), _fadeCorrection(0.0f),
      _globalOffset(0.0f), _globalShadows(0.0f), _globalMidtones(1.0f),
      _globalHighlights(1.0f), _redOffset(0.0f), _redShadows(0.0f),
      _redMidtones(1.0f), _redHighlights(1.0f), _greenOffset(0.0f),
      _greenShadows(0.0f), _greenMidtones(1.0f), _greenHighlights(1.0f),
      _blueOffset(0.0f), _blueShadows(0.0f), _blueMidtones(1.0f),
      _blueHighlights(1.0f), _preset(0), _preserveLuminance(false),
      _redOutGreenIn(0.0f), _redOutBlueIn(0.0f), _greenOutRedIn(0.0f),
      _greenOutBlueIn(0.0f), _blueOutRedIn(0.0f), _blueOutGreenIn(0.0f),
      _redDarkenWith(0), _redLightenWith(0), _greenDarkenWith(0),
      _greenLightenWith(0), _blueDarkenWith(0), _blueLightenWith(0),
      _mixingShadowsStrength(1.0f), _mixingHighlightsStrength(1.0f),
      _donorLuminanceAdjust(1.0f), _copyRedSource(0), _copyGreenSource(0),
      _copyBlueSource(0), _channelRemovalMode(0), _channelIsolation(0),
      _outputToCineon(false) {}

// Helper functions from v1.4.0 DCTL
float ImageScaler::safe_pow(float x, float y) {
  return std::pow(std::max(x, 1e-9f), y);
}

void ImageScaler::applyLGGO(float &r, float &g, float &b, float offsetR,
                            float offsetG, float offsetB, float shadowsR,
                            float shadowsG, float shadowsB, float midtonesR,
                            float midtonesG, float midtonesB, float highlightsR,
                            float highlightsG, float highlightsB) {
  // Apply offset
  r += offsetR;
  g += offsetG;
  b += offsetB;
  // Apply shadows
  r += shadowsR;
  g += shadowsG;
  b += shadowsB;
  // Apply midtones (gamma) - exact DCTL match (no additional clamping)
  r = safe_pow(r, 1.0f / midtonesR);
  g = safe_pow(g, 1.0f / midtonesG);
  b = safe_pow(b, 1.0f / midtonesB);
  // Apply highlights (gain)
  r *= highlightsR;
  g *= highlightsG;
  b *= highlightsB;
}

void ImageScaler::applyFadeCorrection(float &r, float &g, float &b,
                                      float fadeCorrection) {
  if (fadeCorrection > 0.0f) {
    float luma = r * 0.2126f + g * 0.7152f + b * 0.0722f;
    // Smooth contrast curve (ease-in/out)
    float contrastedLuma = luma * luma * (3.0f - 2.0f * luma);
    float finalLuma =
        luma + (contrastedLuma - luma) * fadeCorrection; // Linear interpolation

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
void ImageScaler::applyChannelMixer(float &r, float &g, float &b,
                                    float redOutGreenIn, float redOutBlueIn,
                                    float greenOutRedIn, float greenOutBlueIn,
                                    float blueOutRedIn, float blueOutGreenIn) {
  // Apply RGB matrix transformation
  float newR = r * 1.0f + g * redOutGreenIn + b * redOutBlueIn;
  float newG = r * greenOutRedIn + g * 1.0f + b * greenOutBlueIn;
  float newB = r * blueOutRedIn + g * blueOutGreenIn + b * 1.0f;

  r = newR;
  g = newG;
  b = newB;
}

float ImageScaler::linearToCineon(float linear) {
  if (linear <= 0.0f)
    return 0.0f;
  float mapped = (1023.0f * (0.30102999566f * std::log10(linear * 0.9f) +
                             0.66666666667f)) /
                 1023.0f;
  return std::max(0.0f, std::min(mapped, 1.0f));
}

void ImageScaler::multiThreadProcessImages(OfxRectI p_ProcWindow) {
  for (int y = p_ProcWindow.y1; y < p_ProcWindow.y2; ++y) {
    if (_effect.abort())
      break;

    float *dstPix =
        static_cast<float *>(_dstImg->getPixelAddress(p_ProcWindow.x1, y));

    for (int x = p_ProcWindow.x1; x < p_ProcWindow.x2; ++x) {
      float *srcPix =
          static_cast<float *>(_srcImg ? _srcImg->getPixelAddress(x, y) : 0);

      if (srcPix) {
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

        float redOffset_l = _redOffset;
        float redShadows_l = _redShadows;
        float redMidtones_l = _redMidtones;
        float redHighlights_l = _redHighlights;
        float greenOffset_l = _greenOffset;
        float greenShadows_l = _greenShadows;
        float greenMidtones_l = _greenMidtones;
        float greenHighlights_l = _greenHighlights;
        float blueOffset_l = _blueOffset;
        float blueShadows_l = _blueShadows;
        float blueMidtones_l = _blueMidtones;
        float blueHighlights_l = _blueHighlights;

        int blueDarkenWith_l = _blueDarkenWith;

        // PRESET APPLICATION (non-destructive local modification)
        if (_preset >= 1 && _preset <= 10) {
          float p_globalOffset = 0.0f, p_globalShadows = 0.0f,
                p_globalMidtones = 1.0f, p_globalHighlights = 1.0f;
          float p_redOffset = 0.0f, p_redShadows = 0.0f, p_redMidtones = 1.0f,
                p_redHighlights = 1.0f;
          float p_greenOffset = 0.0f, p_greenShadows = 0.0f,
                p_greenMidtones = 1.0f, p_greenHighlights = 1.0f;
          float p_blueOffset = 0.0f, p_blueShadows = 0.0f,
                p_blueMidtones = 1.0f, p_blueHighlights = 1.0f;
          int p_blueDarkenWith = 0; // BDW_NONE

          // Apply preset definitions from v1.4.0 DCTL
          if (_preset == 1) { // Red Compress Mid
            p_globalOffset = 0.090f;
            p_globalHighlights = 0.920f;
            p_redMidtones = 0.437f;
            p_redHighlights = 1.426f;
            p_blueDarkenWith = 2;    // BDW_GREEN
          } else if (_preset == 2) { // Balanced Aggregate
            p_globalOffset = 0.035f;
            p_redMidtones = 0.325f;
            p_redHighlights = 1.269f;
            p_blueDarkenWith = 2;    // BDW_GREEN
          } else if (_preset == 3) { // Red Compress Hi Lift
            p_globalOffset = 0.043f;
            p_globalHighlights = 1.112f;
            p_redMidtones = 0.212f;
            p_redHighlights = 1.269f;
            p_blueDarkenWith = 2;    // BDW_GREEN
          } else if (_preset == 4) { // Red Comp Blue Tweak
            p_globalHighlights = 1.089f;
            p_redMidtones = 0.280f;
            p_redHighlights = 1.224f;
            p_blueShadows = -0.050f;
          } else if (_preset == 5) { // Heavy Red Crush
            p_globalOffset = 0.074f;
            p_globalHighlights = 0.887f;
            p_redOffset = -0.229f;
            p_redShadows = -0.500f;
            p_redMidtones = 1.471f;
            p_redHighlights = 3.000f;
            p_greenHighlights = 0.954f;
            p_blueDarkenWith = 2;    // BDW_GREEN
          } else if (_preset == 6) { // Mild Corrective
            p_globalOffset = 0.097f;
            p_globalHighlights = 0.842f;
            p_redMidtones = 0.325f;
            p_redHighlights = 1.000f;
            p_blueHighlights = 1.067f;
            p_blueDarkenWith = 2;    // BDW_GREEN
          } else if (_preset == 7) { // Neutral Red Mid Tweak
            p_globalOffset = -0.043f;
            p_redMidtones = 0.617f;
            p_redHighlights = 1.224f;
          } else if (_preset == 8) { // Strong Red Compress
            p_globalOffset = 0.120f;
            p_globalHighlights = 0.864f;
            p_redShadows = 0.004f;
            p_redMidtones = 0.235f;
            p_redHighlights = 1.426f;
            p_blueDarkenWith = 2;    // BDW_GREEN
          } else if (_preset == 9) { // Neg Offset Blue Cut
            p_globalOffset = -0.167f;
            p_globalHighlights = 1.067f;
            p_redMidtones = 0.235f;
            p_redHighlights = 1.629f;
            p_blueShadows = -0.260f;
            p_blueHighlights = 1.179f;
            p_blueDarkenWith = 2;     // BDW_GREEN
          } else if (_preset == 10) { // Highlight Lift Blue Shadow
            p_globalOffset = 0.035f;
            p_globalHighlights = 1.200f;
            p_blueShadows = -0.080f;
            p_blueHighlights = 1.060f;
            p_blueDarkenWith = 2; // BDW_GREEN
          }

          // Apply preset transformations
          applyLGGO(r, g, b, p_globalOffset, p_globalOffset, p_globalOffset,
                    p_globalShadows, p_globalShadows, p_globalShadows,
                    p_globalMidtones, p_globalMidtones, p_globalMidtones,
                    p_globalHighlights, p_globalHighlights, p_globalHighlights);

          applyLGGO(r, g, b, p_redOffset, p_greenOffset, p_blueOffset,
                    p_redShadows, p_greenShadows, p_blueShadows, p_redMidtones,
                    p_greenMidtones, p_blueMidtones, p_redHighlights,
                    p_greenHighlights, p_blueHighlights);

          if (p_blueDarkenWith != 0)
            blueDarkenWith_l = p_blueDarkenWith;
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
                  redShadows_l, greenShadows_l, blueShadows_l, redMidtones_l,
                  greenMidtones_l, blueMidtones_l, redHighlights_l,
                  greenHighlights_l, blueHighlights_l);

        if (_preserveLuminance) {
          float postChannelLuma = r * 0.2126f + g * 0.7152f + b * 0.0722f;
          if (postChannelLuma > 1e-9f) {
            float lumaScale = preChannelLuma / postChannelLuma;
            r *= lumaScale;
            g *= lumaScale;
            b *= lumaScale;
          }
        }

        // 4. Channel Mixer - v1.5.0 RGB matrix transformation for highlight
        // recovery
        applyChannelMixer(r, g, b, _redOutGreenIn, _redOutBlueIn,
                          _greenOutRedIn, _greenOutBlueIn, _blueOutRedIn,
                          _blueOutGreenIn);

        // 5. Enhanced Mixing - v1.6.0
        // Logic: Blend between original and mixed based on tonal mask

        // Calculate luminance for tonal range detection
        float luma = r * 0.2126f + g * 0.7152f + b * 0.0722f;

        // Create smooth shadow/highlight masks
        float shadowMask = 1.0f - luma * luma; // Stronger in shadows
        float highlightMask = luma * luma;     // Stronger in highlights

        // Apply user control
        shadowMask *= _mixingShadowsStrength;
        highlightMask *= _mixingHighlightsStrength;

        // Calculate total mixing mask
        float mixingMask =
            std::max(0.0f, std::min(1.0f, shadowMask + highlightMask));

        // Prepare blending values
        float origR = r;
        float origG = g;
        float origB = b;

        float mixR = r;
        float mixG = g;
        float mixB = b;

        // Create luminance-adjusted donor channels
        float donorR = r * _donorLuminanceAdjust;
        float donorG = g * _donorLuminanceAdjust;
        float donorB = b * _donorLuminanceAdjust;

        // Apply mixing operations with adjusted donors
        if (_redDarkenWith == 1)
          mixR = std::min(mixR, donorG); // With Green
        else if (_redDarkenWith == 2)
          mixR = std::min(mixR, donorB); // With Blue
        if (_redLightenWith == 1)
          mixR = std::max(mixR, donorG); // With Green
        else if (_redLightenWith == 2)
          mixR = std::max(mixR, donorB); // With Blue

        if (_greenDarkenWith == 1)
          mixG = std::min(mixG, donorR); // With Red
        else if (_greenDarkenWith == 2)
          mixG = std::min(mixG, donorB); // With Blue
        if (_greenLightenWith == 1)
          mixG = std::max(mixG, donorR); // With Red
        else if (_greenLightenWith == 2)
          mixG = std::max(mixG, donorB); // With Blue

        if (blueDarkenWith_l == 1)
          mixB = std::min(mixB, donorR); // With Red
        else if (blueDarkenWith_l == 2)
          mixB = std::min(mixB, donorG); // With Green
        if (_blueLightenWith == 1)
          mixB = std::max(mixB, donorR); // With Red
        else if (_blueLightenWith == 2)
          mixB = std::max(mixB, donorG); // With Green

        // Blend based on mask
        r = origR * (1.0f - mixingMask) + mixR * mixingMask;
        g = origG * (1.0f - mixingMask) + mixG * mixingMask;
        b = origB * (1.0f - mixingMask) + mixB * mixingMask;

        // 5. Channel Replacement
        if (_copyRedSource == 1)
          r = g; // From Green
        else if (_copyRedSource == 2)
          r = b; // From Blue
        if (_copyGreenSource == 1)
          g = r; // From Red
        else if (_copyGreenSource == 2)
          g = b; // From Blue
        if (_copyBlueSource == 1)
          b = r; // From Red
        else if (_copyBlueSource == 2)
          b = g; // From Green

        // 6. Channel Removal
        if (_channelRemovalMode == 1 || _channelRemovalMode == 4)
          r = 0.0f; // Remove Red or All
        if (_channelRemovalMode == 2 || _channelRemovalMode == 4)
          g = 0.0f; // Remove Green or All
        if (_channelRemovalMode == 3 || _channelRemovalMode == 4)
          b = 0.0f; // Remove Blue or All

        // 7. Channel Isolation - v1.6.0
        if (_channelIsolation == 1) { // ISO_RED
          g = b = r;
        } else if (_channelIsolation == 2) { // ISO_GREEN
          r = b = g;
        } else if (_channelIsolation == 3) { // ISO_BLUE
          r = g = b;
        }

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

        dstPix[0] = r;
        dstPix[1] = g;
        dstPix[2] = b;
        dstPix[3] = a;
      } else {
        dstPix[0] = dstPix[1] = dstPix[2] = dstPix[3] = 0.0f;
      }

      dstPix += 4;
    }
  }
}

void ImageScaler::setSrcImg(OFX::Image *p_SrcImg) { _srcImg = p_SrcImg; }

void ImageScaler::setFilmParams(
    float fadeCorrection, float globalOffset, float globalShadows,
    float globalMidtones, float globalHighlights, float redOffset,
    float redShadows, float redMidtones, float redHighlights, float greenOffset,
    float greenShadows, float greenMidtones, float greenHighlights,
    float blueOffset, float blueShadows, float blueMidtones,
    float blueHighlights, int preset, bool preserveLuminance,
    float redOutGreenIn, float redOutBlueIn, float greenOutRedIn,
    float greenOutBlueIn, float blueOutRedIn, float blueOutGreenIn,
    int redDarkenWith, int redLightenWith, int greenDarkenWith,
    int greenLightenWith, int blueDarkenWith, int blueLightenWith,
    float mixingShadowsStrength, float mixingHighlightsStrength,
    float donorLuminanceAdjust, int copyRedSource, int copyGreenSource,
    int copyBlueSource, int channelRemovalMode, int channelIsolation,
    bool outputToCineon) {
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
  _mixingShadowsStrength = mixingShadowsStrength;
  _mixingHighlightsStrength = mixingHighlightsStrength;
  _donorLuminanceAdjust = donorLuminanceAdjust;

  _copyRedSource = copyRedSource;
  _copyGreenSource = copyGreenSource;
  _copyBlueSource = copyBlueSource;
  _channelRemovalMode = channelRemovalMode;
  _channelIsolation = channelIsolation;
  _outputToCineon = outputToCineon;
}

////////////////////////////////////////////////////////////////////////////////

class FadedBalancerPlugin : public OFX::ImageEffect {
public:
  explicit FadedBalancerPlugin(OfxImageEffectHandle p_Handle);
  virtual void render(const OFX::RenderArguments &p_Args) override;
  virtual bool isIdentity(const OFX::IsIdentityArguments &p_Args,
                          OFX::Clip *&p_IdentityClip, double &p_IdentityTime) override;
  void setupAndProcess(ImageScaler &p_ImageScaler,
                       const OFX::RenderArguments &p_Args);

private:
  OFX::Clip *m_DstClip;
  OFX::Clip *m_SrcClip;

  // Complete v1.4.0 parameter set
  OFX::ChoiceParam *m_PresetMode;
  OFX::DoubleParam *m_FadeCorrection;
  OFX::DoubleParam *m_GlobalOffset;
  OFX::DoubleParam *m_GlobalShadows;
  OFX::DoubleParam *m_GlobalMidtones;
  OFX::DoubleParam *m_GlobalHighlights;
  OFX::BooleanParam *m_PreserveLuminance;

  // v1.5.0 Channel mixer parameters
  OFX::DoubleParam *m_RedOutGreenIn;
  OFX::DoubleParam *m_RedOutBlueIn;
  OFX::DoubleParam *m_GreenOutRedIn;
  OFX::DoubleParam *m_GreenOutBlueIn;
  OFX::DoubleParam *m_BlueOutRedIn;
  OFX::DoubleParam *m_BlueOutGreenIn;

  // Per-channel controls
  OFX::DoubleParam *m_RedOffset;
  OFX::DoubleParam *m_RedShadows;
  OFX::DoubleParam *m_RedMidtones;
  OFX::DoubleParam *m_RedHighlights;
  OFX::DoubleParam *m_GreenOffset;
  OFX::DoubleParam *m_GreenShadows;
  OFX::DoubleParam *m_GreenMidtones;
  OFX::DoubleParam *m_GreenHighlights;
  OFX::DoubleParam *m_BlueOffset;
  OFX::DoubleParam *m_BlueShadows;
  OFX::DoubleParam *m_BlueMidtones;
  OFX::DoubleParam *m_BlueHighlights;

  // Channel mixing
  OFX::ChoiceParam *m_RedDarkenWith;
  OFX::ChoiceParam *m_RedLightenWith;
  OFX::ChoiceParam *m_GreenDarkenWith;
  OFX::ChoiceParam *m_GreenLightenWith;
  OFX::ChoiceParam *m_BlueDarkenWith;
  OFX::ChoiceParam *m_BlueLightenWith;

  // v1.6.0 Enhanced mixing controls
  OFX::DoubleParam *m_MixingShadowsStrength;
  OFX::DoubleParam *m_MixingHighlightsStrength;
  OFX::DoubleParam *m_DonorLuminanceAdjust;

  // Channel operations
  OFX::ChoiceParam *m_CopyRedSource;
  OFX::ChoiceParam *m_CopyGreenSource;
  OFX::ChoiceParam *m_CopyBlueSource;
  OFX::ChoiceParam *m_ChannelRemovalMode;
  OFX::ChoiceParam *m_ChannelIsolation;
  OFX::BooleanParam *m_OutputToCineon;

  // Template management parameters
  OFX::StringParam *m_SaveTemplateName;
  OFX::PushButtonParam *m_SaveTemplate;

  // Template state
  int m_LastPresetIndex;
  bool m_IsApplyingTemplate;

  // Helper methods
  void collectAllParameters(TemplateData& templateData, double time);
  void applyTemplate(const TemplateData& templateData, double time);
  void updatePresetDropdown();
  void applyBuiltInPreset(int presetIndex, double time);
  virtual void changedParam(const OFX::InstanceChangedArgs &args, const std::string &paramName) override;
};

FadedBalancerPlugin::FadedBalancerPlugin(OfxImageEffectHandle p_Handle)
    : ImageEffect(p_Handle) {
  // Initialize logging - use environment variable if set, otherwise default name
  const char* logFile = getenv("OFX_PLUGIN_LOGFILE");
  if (logFile) {
    OFX::Log::setFileName(logFile);
  } else {
    OFX::Log::setFileName("FadedBalancerPro_CPU.log");
  }
  OFX::Log::open();
  OFX::Log::print("[FadedBalancerPlugin] Constructor: Plugin instance created");
  
  m_DstClip = fetchClip(kOfxImageEffectOutputClipName);
  m_SrcClip = fetchClip(kOfxImageEffectSimpleSourceClipName);
  OFX::Log::print("[FadedBalancerPlugin] Constructor: Clips fetched successfully");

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

  m_MixingShadowsStrength = fetchDoubleParam("mixingShadowsStrength");
  m_MixingHighlightsStrength = fetchDoubleParam("mixingHighlightsStrength");
  m_DonorLuminanceAdjust = fetchDoubleParam("donorLuminanceAdjust");

  // Channel operations
  m_CopyRedSource = fetchChoiceParam("copyRedSource");
  m_CopyGreenSource = fetchChoiceParam("copyGreenSource");
  m_CopyBlueSource = fetchChoiceParam("copyBlueSource");
  m_ChannelRemovalMode = fetchChoiceParam("channelRemovalMode");
  m_ChannelIsolation = fetchChoiceParam("channelIsolation");
  m_OutputToCineon = fetchBooleanParam("outputToCineon");

  // Template management parameters
  m_SaveTemplateName = fetchStringParam("saveTemplateName");
  m_SaveTemplate = fetchPushButtonParam("saveTemplate");

  // Initialize template state
  m_LastPresetIndex = 0;
  m_IsApplyingTemplate = false;
  
  // Update preset dropdown with custom templates
  updatePresetDropdown();
  
  OFX::Log::print("[FadedBalancerPlugin] Constructor: Initialization complete, template system ready");
}

void FadedBalancerPlugin::collectAllParameters(TemplateData& templateData, double time) {
  OFX::Log::print("[FadedBalancerPlugin] collectAllParameters: Starting parameter collection at time %f", time);
  double val;
  m_FadeCorrection->getValueAtTime(time, val);
  templateData.doubleParams["fadeCorrection"] = val;
  m_GlobalOffset->getValueAtTime(time, val);
  templateData.doubleParams["globalOffset"] = val;
  m_GlobalShadows->getValueAtTime(time, val);
  templateData.doubleParams["globalShadows"] = val;
  m_GlobalMidtones->getValueAtTime(time, val);
  templateData.doubleParams["globalMidtones"] = val;
  m_GlobalHighlights->getValueAtTime(time, val);
  templateData.doubleParams["globalHighlights"] = val;
  m_RedOffset->getValueAtTime(time, val);
  templateData.doubleParams["redOffset"] = val;
  m_RedShadows->getValueAtTime(time, val);
  templateData.doubleParams["redShadows"] = val;
  m_RedMidtones->getValueAtTime(time, val);
  templateData.doubleParams["redMidtones"] = val;
  m_RedHighlights->getValueAtTime(time, val);
  templateData.doubleParams["redHighlights"] = val;
  m_GreenOffset->getValueAtTime(time, val);
  templateData.doubleParams["greenOffset"] = val;
  m_GreenShadows->getValueAtTime(time, val);
  templateData.doubleParams["greenShadows"] = val;
  m_GreenMidtones->getValueAtTime(time, val);
  templateData.doubleParams["greenMidtones"] = val;
  m_GreenHighlights->getValueAtTime(time, val);
  templateData.doubleParams["greenHighlights"] = val;
  m_BlueOffset->getValueAtTime(time, val);
  templateData.doubleParams["blueOffset"] = val;
  m_BlueShadows->getValueAtTime(time, val);
  templateData.doubleParams["blueShadows"] = val;
  m_BlueMidtones->getValueAtTime(time, val);
  templateData.doubleParams["blueMidtones"] = val;
  m_BlueHighlights->getValueAtTime(time, val);
  templateData.doubleParams["blueHighlights"] = val;
  m_RedOutGreenIn->getValueAtTime(time, val);
  templateData.doubleParams["redOutGreenIn"] = val;
  m_RedOutBlueIn->getValueAtTime(time, val);
  templateData.doubleParams["redOutBlueIn"] = val;
  m_GreenOutRedIn->getValueAtTime(time, val);
  templateData.doubleParams["greenOutRedIn"] = val;
  m_GreenOutBlueIn->getValueAtTime(time, val);
  templateData.doubleParams["greenOutBlueIn"] = val;
  m_BlueOutRedIn->getValueAtTime(time, val);
  templateData.doubleParams["blueOutRedIn"] = val;
  m_BlueOutGreenIn->getValueAtTime(time, val);
  templateData.doubleParams["blueOutGreenIn"] = val;
  m_MixingShadowsStrength->getValueAtTime(time, val);
  templateData.doubleParams["mixingShadowsStrength"] = val;
  m_MixingHighlightsStrength->getValueAtTime(time, val);
  templateData.doubleParams["mixingHighlightsStrength"] = val;
  m_DonorLuminanceAdjust->getValueAtTime(time, val);
  templateData.doubleParams["donorLuminanceAdjust"] = val;

  int ival;
  m_RedDarkenWith->getValueAtTime(time, ival);
  templateData.intParams["redDarkenWith"] = ival;
  m_RedLightenWith->getValueAtTime(time, ival);
  templateData.intParams["redLightenWith"] = ival;
  m_GreenDarkenWith->getValueAtTime(time, ival);
  templateData.intParams["greenDarkenWith"] = ival;
  m_GreenLightenWith->getValueAtTime(time, ival);
  templateData.intParams["greenLightenWith"] = ival;
  m_BlueDarkenWith->getValueAtTime(time, ival);
  templateData.intParams["blueDarkenWith"] = ival;
  m_BlueLightenWith->getValueAtTime(time, ival);
  templateData.intParams["blueLightenWith"] = ival;
  m_CopyRedSource->getValueAtTime(time, ival);
  templateData.intParams["copyRedSource"] = ival;
  m_CopyGreenSource->getValueAtTime(time, ival);
  templateData.intParams["copyGreenSource"] = ival;
  m_CopyBlueSource->getValueAtTime(time, ival);
  templateData.intParams["copyBlueSource"] = ival;
  m_ChannelRemovalMode->getValueAtTime(time, ival);
  templateData.intParams["channelRemovalMode"] = ival;
  m_ChannelIsolation->getValueAtTime(time, ival);
  templateData.intParams["channelIsolation"] = ival;

  bool bval;
  m_PreserveLuminance->getValueAtTime(time, bval);
  templateData.boolParams["preserveLuminance"] = bval;
  m_OutputToCineon->getValueAtTime(time, bval);
  templateData.boolParams["outputToCineon"] = bval;
  
  OFX::Log::print("[FadedBalancerPlugin] collectAllParameters: Collected %zu double, %zu int, %zu bool parameters",
                  templateData.doubleParams.size(), templateData.intParams.size(), templateData.boolParams.size());
}

void FadedBalancerPlugin::applyTemplate(const TemplateData& templateData, double time) {
  OFX::Log::print("[FadedBalancerPlugin] applyTemplate: Applying template '%s' at time %f", templateData.name.c_str(), time);
  m_IsApplyingTemplate = true;

  // Apply double parameters (use setValue to avoid creating keyframes)
  for (const auto& p : templateData.doubleParams) {
    if (p.first == "fadeCorrection") m_FadeCorrection->setValue(p.second);
    else if (p.first == "globalOffset") m_GlobalOffset->setValue(p.second);
    else if (p.first == "globalShadows") m_GlobalShadows->setValue(p.second);
    else if (p.first == "globalMidtones") m_GlobalMidtones->setValue(p.second);
    else if (p.first == "globalHighlights") m_GlobalHighlights->setValue(p.second);
    else if (p.first == "redOffset") m_RedOffset->setValue(p.second);
    else if (p.first == "redShadows") m_RedShadows->setValue(p.second);
    else if (p.first == "redMidtones") m_RedMidtones->setValue(p.second);
    else if (p.first == "redHighlights") m_RedHighlights->setValue(p.second);
    else if (p.first == "greenOffset") m_GreenOffset->setValue(p.second);
    else if (p.first == "greenShadows") m_GreenShadows->setValue(p.second);
    else if (p.first == "greenMidtones") m_GreenMidtones->setValue(p.second);
    else if (p.first == "greenHighlights") m_GreenHighlights->setValue(p.second);
    else if (p.first == "blueOffset") m_BlueOffset->setValue(p.second);
    else if (p.first == "blueShadows") m_BlueShadows->setValue(p.second);
    else if (p.first == "blueMidtones") m_BlueMidtones->setValue(p.second);
    else if (p.first == "blueHighlights") m_BlueHighlights->setValue(p.second);
    else if (p.first == "redOutGreenIn") m_RedOutGreenIn->setValue(p.second);
    else if (p.first == "redOutBlueIn") m_RedOutBlueIn->setValue(p.second);
    else if (p.first == "greenOutRedIn") m_GreenOutRedIn->setValue(p.second);
    else if (p.first == "greenOutBlueIn") m_GreenOutBlueIn->setValue(p.second);
    else if (p.first == "blueOutRedIn") m_BlueOutRedIn->setValue(p.second);
    else if (p.first == "blueOutGreenIn") m_BlueOutGreenIn->setValue(p.second);
    else if (p.first == "mixingShadowsStrength") m_MixingShadowsStrength->setValue(p.second);
    else if (p.first == "mixingHighlightsStrength") m_MixingHighlightsStrength->setValue(p.second);
    else if (p.first == "donorLuminanceAdjust") m_DonorLuminanceAdjust->setValue(p.second);
  }

  // Apply int parameters (use setValue to avoid creating keyframes)
  for (const auto& p : templateData.intParams) {
    if (p.first == "redDarkenWith") m_RedDarkenWith->setValue(p.second);
    else if (p.first == "redLightenWith") m_RedLightenWith->setValue(p.second);
    else if (p.first == "greenDarkenWith") m_GreenDarkenWith->setValue(p.second);
    else if (p.first == "greenLightenWith") m_GreenLightenWith->setValue(p.second);
    else if (p.first == "blueDarkenWith") m_BlueDarkenWith->setValue(p.second);
    else if (p.first == "blueLightenWith") m_BlueLightenWith->setValue(p.second);
    else if (p.first == "copyRedSource") m_CopyRedSource->setValue(p.second);
    else if (p.first == "copyGreenSource") m_CopyGreenSource->setValue(p.second);
    else if (p.first == "copyBlueSource") m_CopyBlueSource->setValue(p.second);
    else if (p.first == "channelRemovalMode") m_ChannelRemovalMode->setValue(p.second);
    else if (p.first == "channelIsolation") m_ChannelIsolation->setValue(p.second);
  }

  // Apply boolean parameters (use setValue to avoid creating keyframes)
  for (const auto& p : templateData.boolParams) {
    if (p.first == "preserveLuminance") m_PreserveLuminance->setValue(p.second);
    else if (p.first == "outputToCineon") m_OutputToCineon->setValue(p.second);
  }

  m_IsApplyingTemplate = false;
  OFX::Log::print("[FadedBalancerPlugin] applyTemplate: Template application complete");
}

void FadedBalancerPlugin::updatePresetDropdown() {
  OFX::Log::print("[FadedBalancerPlugin] updatePresetDropdown: Updating preset dropdown");
}

void FadedBalancerPlugin::applyBuiltInPreset(int presetIndex, double time) {
  // presetIndex is 1-10 for built-in presets (mapped from UI index 2-11)
  OFX::Log::print("[FadedBalancerPlugin] applyBuiltInPreset: Applying preset %d at time %f", presetIndex, time);
  m_IsApplyingTemplate = true;
  
  // Reset all parameters to defaults first (use setValue to avoid keyframes)
  m_GlobalOffset->setValue(0.0);
  m_GlobalShadows->setValue(0.0);
  m_GlobalMidtones->setValue(1.0);
  m_GlobalHighlights->setValue(1.0);
  m_RedOffset->setValue(0.0);
  m_RedShadows->setValue(0.0);
  m_RedMidtones->setValue(1.0);
  m_RedHighlights->setValue(1.0);
  m_GreenOffset->setValue(0.0);
  m_GreenShadows->setValue(0.0);
  m_GreenMidtones->setValue(1.0);
  m_GreenHighlights->setValue(1.0);
  m_BlueOffset->setValue(0.0);
  m_BlueShadows->setValue(0.0);
  m_BlueMidtones->setValue(1.0);
  m_BlueHighlights->setValue(1.0);
  m_BlueDarkenWith->setValue(0);
  
  // Apply preset-specific values (use setValue to avoid keyframes)
  if (presetIndex == 1) { // Red Compress Mid
    m_GlobalOffset->setValue(0.090);
    m_GlobalHighlights->setValue(0.920);
    m_RedMidtones->setValue(0.437);
    m_RedHighlights->setValue(1.426);
    m_BlueDarkenWith->setValue(2);
  } else if (presetIndex == 2) { // Balanced Aggregate
    m_GlobalOffset->setValue(0.035);
    m_RedMidtones->setValue(0.325);
    m_RedHighlights->setValue(1.269);
    m_BlueDarkenWith->setValue(2);
  } else if (presetIndex == 3) { // Red Compress Hi Lift
    m_GlobalOffset->setValue(0.043);
    m_GlobalHighlights->setValue(1.112);
    m_RedMidtones->setValue(0.212);
    m_RedHighlights->setValue(1.269);
    m_BlueDarkenWith->setValue(2);
  } else if (presetIndex == 4) { // Red Comp Blue Tweak
    m_GlobalHighlights->setValue(1.089);
    m_RedMidtones->setValue(0.280);
    m_RedHighlights->setValue(1.224);
    m_BlueShadows->setValue(-0.050);
  } else if (presetIndex == 5) { // Heavy Red Crush
    m_GlobalOffset->setValue(0.074);
    m_GlobalHighlights->setValue(0.887);
    m_RedOffset->setValue(-0.229);
    m_RedShadows->setValue(-0.500);
    m_RedMidtones->setValue(1.471);
    m_RedHighlights->setValue(3.000);
    m_GreenHighlights->setValue(0.954);
    m_BlueDarkenWith->setValue(2);
  } else if (presetIndex == 6) { // Mild Corrective
    m_GlobalOffset->setValue(0.097);
    m_GlobalHighlights->setValue(0.842);
    m_RedMidtones->setValue(0.325);
    m_RedHighlights->setValue(1.000);
    m_BlueHighlights->setValue(1.067);
    m_BlueDarkenWith->setValue(2);
  } else if (presetIndex == 7) { // Neutral Red Mid Tweak
    m_GlobalOffset->setValue(-0.043);
    m_RedMidtones->setValue(0.617);
    m_RedHighlights->setValue(1.224);
  } else if (presetIndex == 8) { // Strong Red Compress
    m_GlobalOffset->setValue(0.120);
    m_GlobalHighlights->setValue(0.864);
    m_RedShadows->setValue(0.004);
    m_RedMidtones->setValue(0.235);
    m_RedHighlights->setValue(1.426);
    m_BlueDarkenWith->setValue(2);
  } else if (presetIndex == 9) { // Neg Offset Blue Cut
    m_GlobalOffset->setValue(-0.167);
    m_GlobalHighlights->setValue(1.067);
    m_RedMidtones->setValue(0.235);
    m_RedHighlights->setValue(1.629);
    m_BlueShadows->setValue(-0.260);
    m_BlueHighlights->setValue(1.179);
    m_BlueDarkenWith->setValue(2);
  } else if (presetIndex == 10) { // Highlight Lift Blue Shadow
    m_GlobalOffset->setValue(0.035);
    m_GlobalHighlights->setValue(1.200);
    m_BlueShadows->setValue(-0.080);
    m_BlueHighlights->setValue(1.060);
    m_BlueDarkenWith->setValue(2);
  }
  
  m_IsApplyingTemplate = false;
  OFX::Log::print("[FadedBalancerPlugin] applyBuiltInPreset: Preset %d applied successfully", presetIndex);
}

void FadedBalancerPlugin::changedParam(const OFX::InstanceChangedArgs &args, const std::string &paramName) {
  OFX::Log::print("[FadedBalancerPlugin] changedParam: Parameter '%s' changed at time %f, reason=%d", 
                  paramName.c_str(), args.time, (int)args.reason);
  if (m_IsApplyingTemplate) {
    OFX::Log::print("[FadedBalancerPlugin] changedParam: Ignoring change during template application");
    return;
  }
  // Handle save preset button
  if (paramName == "saveTemplate") {
    std::string name;
    m_SaveTemplateName->getValue(name);

    if (name.empty()) {
      OFX::Log::error(true, "Preset name cannot be empty");
      return;
    }

    TemplateData templateData;
    templateData.name = name;
    templateData.description = ""; // No description field anymore
    collectAllParameters(templateData, args.time);

    std::string errorMsg;
    if (TemplateManager::saveTemplate(templateData, errorMsg)) {
      m_SaveTemplateName->setValue("");
      OFX::Log::print("Preset '%s' saved successfully to Templates folder. Reload plugin to see it in the Preset dropdown.", name.c_str());
    } else {
      OFX::Log::error(true, "Failed to save preset: %s", errorMsg.c_str());
    }
    return;
  }
  if (paramName == "presetMode") {
    int presetIndex;
    m_PresetMode->getValue(presetIndex);
    m_LastPresetIndex = presetIndex;
    
    // Handle built-in presets (indices 2-11 map to preset values 1-10)
    if (presetIndex >= 2 && presetIndex <= 11) {
      int actualPreset = presetIndex - 1; // Map UI index 2-11 to preset 1-10
      applyBuiltInPreset(actualPreset, args.time);
    }
    // Handle custom templates (indices 12+)
    else if (presetIndex >= 12) {
      std::vector<std::string> templates = TemplateManager::listCustomTemplates();
      int templateIndex = presetIndex - 12;
      if (templateIndex >= 0 && templateIndex < (int)templates.size()) {
        std::string templateName = templates[templateIndex];
        std::string dir = TemplateManager::getTemplatesDirectory();
#ifdef _WIN32
        std::string filepath = dir + "\\" + TemplateManager::sanitizeFileName(templateName) + ".json";
#else
        std::string filepath = dir + "/" + TemplateManager::sanitizeFileName(templateName) + ".json";
#endif
        TemplateData templateData;
        std::string errorMsg;
        if (TemplateManager::loadTemplate(filepath, templateData, errorMsg)) {
          applyTemplate(templateData, args.time);
          OFX::Log::print("[FadedBalancerPlugin] changedParam: Custom preset '%s' loaded and applied", templateName.c_str());
        } else {
          OFX::Log::error(true, "Failed to load preset: %s", errorMsg.c_str());
        }
      }
    }
    // Index 0 = Custom, Index 1 = None - do nothing, user is editing manually
    return;
  }
  
  // When user adjusts any parameter, switch to Custom (index 0) but KEEP current values
  // This allows users to build on top of a preset and then save it as a new custom preset
  if (paramName != "presetMode" && paramName != "saveTemplate" && paramName != "saveTemplateName") {
    int currentPreset;
    m_PresetMode->getValue(currentPreset);
    // Only switch to Custom if we're currently on a preset (not already Custom or None)
    if (currentPreset != 0 && currentPreset != 1) {
      // Switch to Custom WITHOUT changing any parameter values
      m_PresetMode->setValue(0); // Use setValue (not setValueAtTime) to avoid keyframe
      m_LastPresetIndex = 0;
      OFX::Log::print("[FadedBalancerPlugin] changedParam: Switched to Custom preset after user adjustment");
    }
  }
}

void FadedBalancerPlugin::render(const OFX::RenderArguments &p_Args) {
  OFX::Log::print("[FadedBalancerPlugin] render: Starting render at time %f, window (%d,%d)-(%d,%d)",
                  p_Args.time, p_Args.renderWindow.x1, p_Args.renderWindow.y1, 
                  p_Args.renderWindow.x2, p_Args.renderWindow.y2);
  
  // Support multiple bit depths like working OFX plugins
  if (m_DstClip->getPixelComponents() == OFX::ePixelComponentRGBA ||
      m_DstClip->getPixelComponents() == OFX::ePixelComponentRGB ||
      m_DstClip->getPixelComponents() == OFX::ePixelComponentAlpha) {
    try {
      ImageScaler imageScaler(*this);
      setupAndProcess(imageScaler, p_Args);
      OFX::Log::print("[FadedBalancerPlugin] render: Render completed successfully");
    } catch (const std::exception& e) {
      OFX::Log::error(true, "[FadedBalancerPlugin] render: Exception during render: %s", e.what());
      throw;
    } catch (...) {
      OFX::Log::error(true, "[FadedBalancerPlugin] render: Unknown exception during render");
      throw;
    }
  } else {
    OFX::Log::error(true, "[FadedBalancerPlugin] render: Unsupported pixel format - components=%d",
                    (int)m_DstClip->getPixelComponents());
    OFX::throwSuiteStatusException(kOfxStatErrUnsupported);
  }
}

bool FadedBalancerPlugin::isIdentity(const OFX::IsIdentityArguments &p_Args,
                                     OFX::Clip *&p_IdentityClip,
                                     double &p_IdentityTime) {
  // Plugin always processes - return false
  return false;
}

void FadedBalancerPlugin::setupAndProcess(ImageScaler &p_ImageScaler,
                                          const OFX::RenderArguments &p_Args) {
  OFX::Log::print("[FadedBalancerPlugin] setupAndProcess: Setting up processor");
  std::unique_ptr<OFX::Image> dst(m_DstClip->fetchImage(p_Args.time));
  std::unique_ptr<OFX::Image> src(m_SrcClip->fetchImage(p_Args.time));

  // More flexible validation - don't require exact match
  if (!src.get() || !dst.get()) {
    OFX::Log::error(true, "[FadedBalancerPlugin] setupAndProcess: Failed to fetch images - src=%p, dst=%p", 
                    src.get(), dst.get());
    OFX::throwSuiteStatusException(kOfxStatErrValue);
    return;
  }
  OFX::Log::print("[FadedBalancerPlugin] setupAndProcess: Images fetched - src bounds (%d,%d)-(%d,%d), dst bounds (%d,%d)-(%d,%d)",
                  src->getBounds().x1, src->getBounds().y1, src->getBounds().x2, src->getBounds().y2,
                  dst->getBounds().x1, dst->getBounds().y1, dst->getBounds().x2, dst->getBounds().y2);

  // Get all parameter values from v1.5.0 set
  double fadeCorrection = 0.0;
  double globalOffset = 0.0, globalShadows = 0.0, globalMidtones = 1.0,
         globalHighlights = 1.0;
  double redOffset = 0.0, redShadows = 0.0, redMidtones = 1.0,
         redHighlights = 1.0;
  double greenOffset = 0.0, greenShadows = 0.0, greenMidtones = 1.0,
         greenHighlights = 1.0;
  double blueOffset = 0.0, blueShadows = 0.0, blueMidtones = 1.0,
         blueHighlights = 1.0;
  int preset = 0;
  bool preserveLuminance = false;

  // v1.5.0 Channel mixer parameters
  double redOutGreenIn = 0.0, redOutBlueIn = 0.0, greenOutRedIn = 0.0;
  double greenOutBlueIn = 0.0, blueOutRedIn = 0.0, blueOutGreenIn = 0.0;

  int redDarkenWith = 0, redLightenWith = 0, greenDarkenWith = 0,
      greenLightenWith = 0;
  int blueDarkenWith = 0, blueLightenWith = 0;

  double mixingShadowsStrength = 1.0, mixingHighlightsStrength = 1.0,
         donorLuminanceAdjust = 1.0;

  int copyRedSource = 0, copyGreenSource = 0, copyBlueSource = 0;
  int channelRemovalMode = 0;
  int channelIsolation = 0;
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

  m_MixingShadowsStrength->getValueAtTime(p_Args.time, mixingShadowsStrength);
  m_MixingHighlightsStrength->getValueAtTime(p_Args.time,
                                             mixingHighlightsStrength);
  m_DonorLuminanceAdjust->getValueAtTime(p_Args.time, donorLuminanceAdjust);

  m_CopyRedSource->getValueAtTime(p_Args.time, copyRedSource);
  m_CopyGreenSource->getValueAtTime(p_Args.time, copyGreenSource);
  m_CopyBlueSource->getValueAtTime(p_Args.time, copyBlueSource);
  m_ChannelRemovalMode->getValueAtTime(p_Args.time, channelRemovalMode);
  m_ChannelIsolation->getValueAtTime(p_Args.time, channelIsolation);
  m_OutputToCineon->getValueAtTime(p_Args.time, outputToCineon);
  m_PresetMode->getValueAtTime(p_Args.time, preset);

  // Since preset values are now applied directly to parameters when preset is selected,
  // we always pass preset=0 to the processor (no additional preset transformation)
  // The parameters already contain the preset values, so users can see and adjust them
  int actualPreset = 0;
  OFX::Log::print("[FadedBalancerPlugin] setupAndProcess: Preset values applied to parameters, using preset=0 for rendering");

  p_ImageScaler.setDstImg(dst.get());
  p_ImageScaler.setSrcImg(src.get());
  
  OFX::Log::print("[FadedBalancerPlugin] setupAndProcess: Calling setFilmParams with fadeCorrection=%.3f, preset=%d", 
                  fadeCorrection, actualPreset);
  p_ImageScaler.setFilmParams(
      (float)fadeCorrection, (float)globalOffset, (float)globalShadows,
      (float)globalMidtones, (float)globalHighlights, (float)redOffset,
      (float)redShadows, (float)redMidtones, (float)redHighlights,
      (float)greenOffset, (float)greenShadows, (float)greenMidtones,
      (float)greenHighlights, (float)blueOffset, (float)blueShadows,
      (float)blueMidtones, (float)blueHighlights, actualPreset, preserveLuminance,
      (float)redOutGreenIn, (float)redOutBlueIn, (float)greenOutRedIn,
      (float)greenOutBlueIn, (float)blueOutRedIn, (float)blueOutGreenIn,
      redDarkenWith, redLightenWith, greenDarkenWith, greenLightenWith,
      blueDarkenWith, blueLightenWith, (float)mixingShadowsStrength,
      (float)mixingHighlightsStrength, (float)donorLuminanceAdjust,
      copyRedSource, copyGreenSource, copyBlueSource, channelRemovalMode,
      channelIsolation, outputToCineon);
  p_ImageScaler.setRenderWindow(p_Args.renderWindow);
  
  OFX::Log::print("[FadedBalancerPlugin] setupAndProcess: Starting processor execution");
  p_ImageScaler.process();
  OFX::Log::print("[FadedBalancerPlugin] setupAndProcess: Processor execution complete");
}

////////////////////////////////////////////////////////////////////////////////

class FadedBalancerPluginFactory
    : public OFX::PluginFactoryHelper<FadedBalancerPluginFactory> {
public:
  FadedBalancerPluginFactory();
  virtual void describe(OFX::ImageEffectDescriptor &desc);
  virtual void describeInContext(OFX::ImageEffectDescriptor &desc,
                                 OFX::ContextEnum context);
  virtual OFX::ImageEffect *createInstance(OfxImageEffectHandle handle,
                                           OFX::ContextEnum context);
};

FadedBalancerPluginFactory::FadedBalancerPluginFactory()
    : OFX::PluginFactoryHelper<FadedBalancerPluginFactory>(
          kPluginIdentifier, kPluginVersionMajor, kPluginVersionMinor) {}

void FadedBalancerPluginFactory::describe(OFX::ImageEffectDescriptor &p_Desc) {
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

void FadedBalancerPluginFactory::describeInContext(
    OFX::ImageEffectDescriptor &p_Desc, OFX::ContextEnum /*p_Context*/) {
  OFX::ClipDescriptor *srcClip =
      p_Desc.defineClip(kOfxImageEffectSimpleSourceClipName);
  srcClip->addSupportedComponent(OFX::ePixelComponentRGBA);
  srcClip->addSupportedComponent(OFX::ePixelComponentRGB);
  srcClip->addSupportedComponent(OFX::ePixelComponentAlpha);
  srcClip->setTemporalClipAccess(false);
  srcClip->setSupportsTiles(true);
  srcClip->setIsMask(false);

  OFX::ClipDescriptor *dstClip =
      p_Desc.defineClip(kOfxImageEffectOutputClipName);
  dstClip->addSupportedComponent(OFX::ePixelComponentRGBA);
  dstClip->addSupportedComponent(OFX::ePixelComponentRGB);
  dstClip->addSupportedComponent(OFX::ePixelComponentAlpha);
  dstClip->setSupportsTiles(true);

  OFX::PageParamDescriptor *page = p_Desc.definePageParam("Controls");

  // Main controls
  {
    OFX::DoubleParamDescriptor *param =
        p_Desc.defineDoubleParam("fadeCorrection");
    param->setLabels("✨ Fade Correction", "✨ Fade Correction",
                     "✨ Fade Correction");
    param->setScriptName("fadeCorrection");
    param->setHint("Restore contrast & color fade");
    param->setDefault(0.0);
    param->setRange(0.0, 1.0);
    param->setIncrement(0.001);
    param->setDisplayRange(0.0, 1.0);
    page->addChild(*param);
  }

  // Enhanced mixing controls (new in v1.6.0)
  {
    OFX::DoubleParamDescriptor *param =
        p_Desc.defineDoubleParam("mixingShadowsStrength");
    param->setLabels("🎭 Mixing Shadows", "🎭 Mixing Shadows",
                     "🎭 Mixing Shadows");
    param->setScriptName("mixingShadowsStrength");
    param->setHint("Apply darken/lighten only in shadows");
    param->setDefault(1.0);
    param->setRange(0.0, 1.0);
    param->setIncrement(0.001);
    param->setDisplayRange(0.0, 1.0);
    page->addChild(*param);
  }

  {
    OFX::DoubleParamDescriptor *param =
        p_Desc.defineDoubleParam("mixingHighlightsStrength");
    param->setLabels("🎭 Mixing Highlights", "🎭 Mixing Highlights",
                     "🎭 Mixing Highlights");
    param->setScriptName("mixingHighlightsStrength");
    param->setHint("Apply darken/lighten only in highlights");
    param->setDefault(1.0);
    param->setRange(0.0, 1.0);
    param->setIncrement(0.001);
    param->setDisplayRange(0.0, 1.0);
    page->addChild(*param);
  }

  {
    OFX::DoubleParamDescriptor *param =
        p_Desc.defineDoubleParam("donorLuminanceAdjust");
    param->setLabels("🎭 Donor Luminance", "🎭 Donor Luminance",
                     "🎭 Donor Luminance");
    param->setScriptName("donorLuminanceAdjust");
    param->setHint("Adjust brightness of donor channel before mixing");
    param->setDefault(1.0);
    param->setRange(0.1, 3.0);
    param->setIncrement(0.001);
    param->setDisplayRange(0.1, 3.0);
    page->addChild(*param);
  }

  // Channel Isolation (new in v1.6.0)
  {
    OFX::ChoiceParamDescriptor *param =
        p_Desc.defineChoiceParam("channelIsolation");
    param->setLabels("👁️ Channel Preview", "👁️ Channel Preview",
                     "Channel Preview");
    param->setScriptName("channelIsolation");
    param->appendOption("Normal");
    param->appendOption("Red Only");
    param->appendOption("Green Only");
    param->appendOption("Blue Only");
    param->setDefault(0);
    param->setHint("Isolate single channel for preview");
    page->addChild(*param);
  }

  // Global controls
  {
    OFX::DoubleParamDescriptor *param =
        p_Desc.defineDoubleParam("globalOffset");
    param->setLabels("🌐 Global Offset", "🌐 Global Offset",
                     "🌐 Global Offset");
    param->setScriptName("globalOffset");
    param->setHint("Raise or lower whole image");
    param->setDefault(0.0);
    param->setRange(-0.5, 0.5);
    param->setIncrement(0.001);
    param->setDisplayRange(-0.5, 0.5);
    page->addChild(*param);
  }

  {
    OFX::DoubleParamDescriptor *param =
        p_Desc.defineDoubleParam("globalShadows");
    param->setLabels("🌑 Global Shadows", "🌑 Global Shadows",
                     "🌑 Global Shadows");
    param->setScriptName("globalShadows");
    param->setHint("Lift or deepen shadows");
    param->setDefault(0.0);
    param->setRange(-0.5, 0.5);
    param->setIncrement(0.001);
    param->setDisplayRange(-0.5, 0.5);
    page->addChild(*param);
  }

  {
    OFX::DoubleParamDescriptor *param =
        p_Desc.defineDoubleParam("globalMidtones");
    param->setLabels("🌓 Global Midtones", "🌓 Global Midtones",
                     "🌓 Global Midtones");
    param->setScriptName("globalMidtones");
    param->setHint("Adjust mid contrast");
    param->setDefault(1.0);
    param->setRange(0.1, 3.0);
    param->setIncrement(0.001);
    param->setDisplayRange(0.1, 3.0);
    page->addChild(*param);
  }

  {
    OFX::DoubleParamDescriptor *param =
        p_Desc.defineDoubleParam("globalHighlights");
    param->setLabels("🌕 Global Highlights", "🌕 Global Highlights",
                     "🌕 Global Highlights");
    param->setScriptName("globalHighlights");
    param->setHint("Lift or tame highlights");
    param->setDefault(1.0);
    param->setRange(0.1, 3.0);
    param->setIncrement(0.001);
    param->setDisplayRange(0.1, 3.0);
    page->addChild(*param);
  }

  {
    OFX::BooleanParamDescriptor *param =
        p_Desc.defineBooleanParam("preserveLuminance");
    param->setLabels("⚖️ Preserve Luminance", "⚖️ Preserve Luminance",
                     "⚖️ Preserve Luminance");
    param->setScriptName("preserveLuminance");
    param->setHint("Keep overall brightness");
    param->setDefault(false);
    page->addChild(*param);
  }

  // Red channel controls
  {
    OFX::DoubleParamDescriptor *param = p_Desc.defineDoubleParam("redOffset");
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
    OFX::DoubleParamDescriptor *param = p_Desc.defineDoubleParam("redShadows");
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
    OFX::DoubleParamDescriptor *param = p_Desc.defineDoubleParam("redMidtones");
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
    OFX::DoubleParamDescriptor *param =
        p_Desc.defineDoubleParam("redHighlights");
    param->setLabels("🔴 Red Highlights", "🔴 Red Highlights",
                     "🔴 Red Highlights");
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
    OFX::DoubleParamDescriptor *param = p_Desc.defineDoubleParam("greenOffset");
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
    OFX::DoubleParamDescriptor *param =
        p_Desc.defineDoubleParam("greenShadows");
    param->setLabels("🟢 Green Shadows", "🟢 Green Shadows",
                     "🟢 Green Shadows");
    param->setScriptName("greenShadows");
    param->setHint("Correct green in shadows");
    param->setDefault(0.0);
    param->setRange(-0.5, 0.5);
    param->setIncrement(0.001);
    param->setDisplayRange(-0.5, 0.5);
    page->addChild(*param);
  }

  {
    OFX::DoubleParamDescriptor *param =
        p_Desc.defineDoubleParam("greenMidtones");
    param->setLabels("🟢 Green Midtones", "🟢 Green Midtones",
                     "🟢 Green Midtones");
    param->setScriptName("greenMidtones");
    param->setHint("Adjust green mids");
    param->setDefault(1.0);
    param->setRange(0.1, 3.0);
    param->setIncrement(0.001);
    param->setDisplayRange(0.1, 3.0);
    page->addChild(*param);
  }

  {
    OFX::DoubleParamDescriptor *param =
        p_Desc.defineDoubleParam("greenHighlights");
    param->setLabels("🟢 Green Highlights", "🟢 Green Highlights",
                     "🟢 Green Highlights");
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
    OFX::DoubleParamDescriptor *param = p_Desc.defineDoubleParam("blueOffset");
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
    OFX::DoubleParamDescriptor *param = p_Desc.defineDoubleParam("blueShadows");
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
    OFX::DoubleParamDescriptor *param =
        p_Desc.defineDoubleParam("blueMidtones");
    param->setLabels("🔵 Blue Midtones", "🔵 Blue Midtones",
                     "🔵 Blue Midtones");
    param->setScriptName("blueMidtones");
    param->setHint("Adjust blue mids");
    param->setDefault(1.0);
    param->setRange(0.1, 3.0);
    param->setIncrement(0.001);
    param->setDisplayRange(0.1, 3.0);
    page->addChild(*param);
  }

  {
    OFX::DoubleParamDescriptor *param =
        p_Desc.defineDoubleParam("blueHighlights");
    param->setLabels("🔵 Blue Highlights", "🔵 Blue Highlights",
                     "🔵 Blue Highlights");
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
    OFX::DoubleParamDescriptor *param =
        p_Desc.defineDoubleParam("redOutGreenIn");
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
    OFX::DoubleParamDescriptor *param =
        p_Desc.defineDoubleParam("redOutBlueIn");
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
    OFX::DoubleParamDescriptor *param =
        p_Desc.defineDoubleParam("greenOutRedIn");
    param->setLabels("🟢📈 Green from R", "🟢📈 Green from R",
                     "🟢📈 Green from R");
    param->setScriptName("greenOutRedIn");
    param->setHint("Boost green highlights using red");
    param->setDefault(0.0);
    param->setRange(-2.0, 2.0);
    param->setIncrement(0.001);
    param->setDisplayRange(-2.0, 2.0);
    page->addChild(*param);
  }
  {
    OFX::DoubleParamDescriptor *param =
        p_Desc.defineDoubleParam("greenOutBlueIn");
    param->setLabels("🟢📈 Green from B", "🟢📈 Green from B",
                     "🟢📈 Green from B");
    param->setScriptName("greenOutBlueIn");
    param->setHint("Boost green highlights using blue");
    param->setDefault(0.0);
    param->setRange(-2.0, 2.0);
    param->setIncrement(0.001);
    param->setDisplayRange(-2.0, 2.0);
    page->addChild(*param);
  }
  {
    OFX::DoubleParamDescriptor *param =
        p_Desc.defineDoubleParam("blueOutRedIn");
    param->setLabels("🔵📈 Blue from R", "🔵📈 Blue from R",
                     "🔵📈 Blue from R");
    param->setScriptName("blueOutRedIn");
    param->setHint("Boost blue highlights using red");
    param->setDefault(0.0);
    param->setRange(-2.0, 2.0);
    param->setIncrement(0.001);
    param->setDisplayRange(-2.0, 2.0);
    page->addChild(*param);
  }
  {
    OFX::DoubleParamDescriptor *param =
        p_Desc.defineDoubleParam("blueOutGreenIn");
    param->setLabels("🔵📈 Blue from G", "🔵📈 Blue from G",
                     "🔵📈 Blue from G");
    param->setScriptName("blueOutGreenIn");
    param->setHint("Boost blue highlights using green");
    param->setDefault(0.0);
    param->setRange(-2.0, 2.0);
    param->setIncrement(0.001);
    param->setDisplayRange(-2.0, 2.0);
    page->addChild(*param);
  }

  {
    OFX::BooleanParamDescriptor *param =
        p_Desc.defineBooleanParam("preserveLuminance");
    param->setLabels("⚖️ Preserve Luminance", "⚖️ Preserve Luminance",
                     "⚖️ Preserve Luminance");
    param->setScriptName("preserveLuminance");
    param->setHint("Keep overall brightness");
    param->setDefault(false);
    page->addChild(*param);
  }

  // Channel mixing controls
  {
    OFX::ChoiceParamDescriptor *param =
        p_Desc.defineChoiceParam("redDarkenWith");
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
    OFX::ChoiceParamDescriptor *param =
        p_Desc.defineChoiceParam("redLightenWith");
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
    OFX::ChoiceParamDescriptor *param =
        p_Desc.defineChoiceParam("greenDarkenWith");
    param->setLabels("🟢🌙 Green Darken", "🟢🌙 Green Darken",
                     "🟢🌙 Green Darken");
    param->setScriptName("greenDarkenWith");
    param->appendOption("None");
    param->appendOption("With Red");
    param->appendOption("With Blue");
    param->setDefault(0);
    param->setHint("Green takes darker value");
    page->addChild(*param);
  }

  {
    OFX::ChoiceParamDescriptor *param =
        p_Desc.defineChoiceParam("greenLightenWith");
    param->setLabels("🟢☀️ Green Lighten", "🟢☀️ Green Lighten",
                     "🟢☀️ Green Lighten");
    param->setScriptName("greenLightenWith");
    param->appendOption("None");
    param->appendOption("With Red");
    param->appendOption("With Blue");
    param->setDefault(0);
    param->setHint("Green takes lighter value");
    page->addChild(*param);
  }

  {
    OFX::ChoiceParamDescriptor *param =
        p_Desc.defineChoiceParam("blueDarkenWith");
    param->setLabels("🔵🌙 Blue Darken", "🔵🌙 Blue Darken",
                     "🔵🌙 Blue Darken");
    param->setScriptName("blueDarkenWith");
    param->appendOption("None");
    param->appendOption("With Red");
    param->appendOption("With Green");
    param->setDefault(0);
    param->setHint("Blue takes darker value");
    page->addChild(*param);
  }

  {
    OFX::ChoiceParamDescriptor *param =
        p_Desc.defineChoiceParam("blueLightenWith");
    param->setLabels("🔵☀️ Blue Lighten", "🔵☀️ Blue Lighten",
                     "🔵☀️ Blue Lighten");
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
    OFX::ChoiceParamDescriptor *param =
        p_Desc.defineChoiceParam("copyRedSource");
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
    OFX::ChoiceParamDescriptor *param =
        p_Desc.defineChoiceParam("copyGreenSource");
    param->setLabels("🟢↔ Replace Green", "🟢↔ Replace Green",
                     "🟢↔ Replace Green");
    param->setScriptName("copyGreenSource");
    param->appendOption("None");
    param->appendOption("With Red");
    param->appendOption("With Blue");
    param->setDefault(0);
    param->setHint("Copy other channel into green");
    page->addChild(*param);
  }

  {
    OFX::ChoiceParamDescriptor *param =
        p_Desc.defineChoiceParam("copyBlueSource");
    param->setLabels("🔵↔ Replace Blue", "🔵↔ Replace Blue",
                     "🔵↔ Replace Blue");
    param->setScriptName("copyBlueSource");
    param->appendOption("None");
    param->appendOption("With Red");
    param->appendOption("With Green");
    param->setDefault(0);
    param->setHint("Copy other channel into blue");
    page->addChild(*param);
  }

  {
    OFX::ChoiceParamDescriptor *param =
        p_Desc.defineChoiceParam("channelRemovalMode");
    param->setLabels("🗑️ Channel Removal", "🗑️ Channel Removal",
                     "🗑️ Channel Removal");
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
    OFX::BooleanParamDescriptor *param =
        p_Desc.defineBooleanParam("outputToCineon");
    param->setLabels("🎞️ Output to Cineon Log", "🎞️ Output to Cineon Log",
                     "🎞️ Output to Cineon Log");
    param->setScriptName("outputToCineon");
    param->setHint("View in Cineon log space");
    param->setDefault(false);
    page->addChild(*param);
  }

  // Presets Section (grouped together at bottom)
  // Preset selector - Includes built-in presets and custom presets
  {
    OFX::ChoiceParamDescriptor *param = p_Desc.defineChoiceParam("presetMode");
    param->setLabels("🎨 Preset", "🎨 Preset", "🎨 Preset");
    param->appendOption("Custom"); // Index 0 - Custom (user-modified settings)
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
    
    // Add custom presets dynamically
    std::vector<std::string> customTemplates = TemplateManager::listCustomTemplates();
    for (const auto& templateName : customTemplates) {
      param->appendOption(templateName);
    }
    
    param->setDefault(1); // Default to "None" (was 0, now 1 since Custom is 0)
    param->setHint("Select a preset. Built-in presets and custom saved presets are listed together.");
    page->addChild(*param);
  }

  // Preset Management Section
  {
    OFX::StringParamDescriptor *param =
        p_Desc.defineStringParam("saveTemplateName");
    param->setLabels("💾 Preset Name", "💾 Preset Name", "💾 Preset Name");
    param->setScriptName("saveTemplateName");
    param->setHint("Name for saving current settings as a custom preset");
    param->setDefault("");
    param->setStringType(OFX::eStringTypeSingleLine);
    page->addChild(*param);
  }

  {
    OFX::PushButtonParamDescriptor *param =
        p_Desc.definePushButtonParam("saveTemplate");
    param->setLabels("💾 Save Preset", "💾 Save Preset", "💾 Save Preset");
    param->setScriptName("saveTemplate");
    param->setHint("Save current settings as a custom preset. The preset will appear in the main Preset dropdown above after reloading the plugin.");
    page->addChild(*param);
  }
}

OFX::ImageEffect *
FadedBalancerPluginFactory::createInstance(OfxImageEffectHandle p_Handle,
                                           OFX::ContextEnum /*p_Context*/) {
  return new FadedBalancerPlugin(p_Handle);
}

void OFX::Plugin::getPluginIDs(OFX::PluginFactoryArray &p_FactoryArray) {
  static FadedBalancerPluginFactory factory;
  p_FactoryArray.push_back(&factory);
}

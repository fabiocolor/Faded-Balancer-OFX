/*
 FadedBalancerPro_Unified.cpp
 Faded Balancer PRO - Unified Multi-GPU Implementation
 Supports: CUDA, Metal, OpenCL, and CPU fallback
 Copyright (c) 2024 Fabio Color. All rights reserved.
*/

// Prevent Windows min/max macro conflicts
#define NOMINMAX

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
#include <map>
#include <mutex>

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

// Some OFX hosts ship an older app-local MSVC runtime. std::mutex crosses into
// that runtime and can crash even before the first render. SRWLOCK is provided
// by Windows itself and keeps the plug-in binary-compatible with those hosts.
class PluginMutex {
public:
  PluginMutex() noexcept { InitializeSRWLock(&_lock); }
  void lock() noexcept { AcquireSRWLockExclusive(&_lock); }
  void unlock() noexcept { ReleaseSRWLockExclusive(&_lock); }

private:
  SRWLOCK _lock;
};
#else
using PluginMutex = std::mutex;
#endif

#include "ofxsImageEffect.h"
#include "ofxsLog.h"
#include "ofxsMultiThread.h"
#include "ofxsProcessing.h"

// OpenFX GPU support
#include "ofxGPURender.h"

// GPU acceleration headers (conditional)
#ifdef WITH_CUDA
#include <cuda_runtime.h>
#include "FadedBalancerCUDA.h"
#endif

#ifdef WITH_OPENCL
#ifdef __APPLE__
#include <OpenCL/opencl.h>
#include <mach-o/dyld.h>
#else
#include <CL/cl.h>
#endif
#endif

#ifdef WITH_METAL
#ifdef __APPLE__
#import <Metal/Metal.h>
#include <mutex>
#include <unordered_map>
#endif
#endif

#ifdef FADED_BALANCER_PLUGIN_NAME
#define kPluginName FADED_BALANCER_PLUGIN_NAME
#else
#define kPluginName "Faded Balancer Pro"
#endif
#define kPluginGrouping "Fabio Color"
#define kPluginDescription                                                     \
  "Professional film restoration with progressive RGB channel recovery.\n"    \
  "Uses the GPU render backend supplied by the OFX host (CUDA, Metal, or "      \
  "OpenCL), or a self-managed CUDA/OpenCL bridge when the host supplies CPU "  \
  "image buffers."
#ifdef FADED_BALANCER_PLUGIN_IDENTIFIER
#define kPluginIdentifier FADED_BALANCER_PLUGIN_IDENTIFIER
#else
#define kPluginIdentifier "com.fabiocolor.FadedBalancer"
#endif
#define kPluginVersionMajor 1
#define kPluginVersionMinor 7

#define kSupportsTiles false
#define kSupportsMultiResolution true
#define kSupportsMultipleClipPARs false
// Source and output are both forced to float in getClipPreferences().  Claiming
// support for clips with different depths is both unnecessary and causes strict
// hosts such as Nuke to reject the plug-in during OFX description.
#define kSupportsMultipleClipDepths false

static void configureLogFile() {
  if (const char *path = getenv("OFX_PLUGIN_LOGFILE")) {
    OFX::Log::setFileName(path);
    return;
  }

#ifdef _WIN32
  const char *temp = getenv("TEMP");
  const std::string directory = temp ? temp : ".";
  OFX::Log::setFileName(directory + "\\FadedBalancerPro_Unified.log");
#else
  const char *temp = getenv("TMPDIR");
  std::string directory = temp ? temp : "/tmp";
  if (!directory.empty() && directory.back() != '/') directory += '/';
  OFX::Log::setFileName(directory + "FadedBalancerPro_Unified.log");
#endif
}

////////////////////////////////////////////////////////////////////////////////
// TEMPLATE MANAGER (shared with Metal/CPU versions)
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
    try {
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
          // Try to create directories, but don't fail if it doesn't work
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
        // Try to create directories, but don't fail if it doesn't work
        _mkdir((std::string(path) + "\\FadedBalancerPro").c_str());
        _mkdir(dir.c_str());
        return dir;
      }
#else
      const char* home = getenv("HOME");
      if (home) {
        std::string dir = std::string(home) + "/Documents/FadedBalancerPro/Templates";
        // Try to create directories, but don't fail if it doesn't work
        mkdir((std::string(home) + "/Documents").c_str(), 0755);
        mkdir((std::string(home) + "/Documents/FadedBalancerPro").c_str(), 0755);
        mkdir(dir.c_str(), 0755);
        return dir;
      }
#endif
    } catch (...) {
      // If directory creation fails, return fallback path
      OFX::Log::print("[TemplateManager] getTemplatesDirectory: Exception during directory setup, using fallback path");
    }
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
// CUDA KERNEL DECLARATION (CONDITIONAL)
////////////////////////////////////////////////////////////////////////////////

////////////////////////////////////////////////////////////////////////////////
// OPENCL SUPPORT (CONDITIONAL)
////////////////////////////////////////////////////////////////////////////////

#ifdef WITH_OPENCL

static const char* getOpenCLErrorString(cl_int error) {
  switch(error) {
    case CL_SUCCESS: return "Success";
    case CL_DEVICE_NOT_FOUND: return "Device not found";
    case CL_DEVICE_NOT_AVAILABLE: return "Device not available";
    case CL_COMPILER_NOT_AVAILABLE: return "Compiler not available";
    case CL_MEM_OBJECT_ALLOCATION_FAILURE: return "Memory object allocation failure";
    case CL_OUT_OF_RESOURCES: return "Out of resources";
    case CL_OUT_OF_HOST_MEMORY: return "Out of host memory";
    case CL_PROFILING_INFO_NOT_AVAILABLE: return "Profiling info not available";
    case CL_MEM_COPY_OVERLAP: return "Memory copy overlap";
    case CL_IMAGE_FORMAT_MISMATCH: return "Image format mismatch";
    case CL_IMAGE_FORMAT_NOT_SUPPORTED: return "Image format not supported";
    case CL_BUILD_PROGRAM_FAILURE: return "Build program failure";
    case CL_MAP_FAILURE: return "Map failure";
    case CL_INVALID_VALUE: return "Invalid value";
    case CL_INVALID_DEVICE_TYPE: return "Invalid device type";
    case CL_INVALID_PLATFORM: return "Invalid platform";
    case CL_INVALID_DEVICE: return "Invalid device";
    case CL_INVALID_CONTEXT: return "Invalid context";
    case CL_INVALID_QUEUE_PROPERTIES: return "Invalid queue properties";
    case CL_INVALID_COMMAND_QUEUE: return "Invalid command queue";
    case CL_INVALID_HOST_PTR: return "Invalid host pointer";
    case CL_INVALID_MEM_OBJECT: return "Invalid memory object";
    case CL_INVALID_IMAGE_FORMAT_DESCRIPTOR: return "Invalid image format descriptor";
    case CL_INVALID_IMAGE_SIZE: return "Invalid image size";
    case CL_INVALID_SAMPLER: return "Invalid sampler";
    case CL_INVALID_BINARY: return "Invalid binary";
    case CL_INVALID_BUILD_OPTIONS: return "Invalid build options";
    case CL_INVALID_PROGRAM: return "Invalid program";
    case CL_INVALID_PROGRAM_EXECUTABLE: return "Invalid program executable";
    case CL_INVALID_KERNEL_NAME: return "Invalid kernel name";
    case CL_INVALID_KERNEL_DEFINITION: return "Invalid kernel definition";
    case CL_INVALID_KERNEL: return "Invalid kernel";
    case CL_INVALID_ARG_INDEX: return "Invalid argument index";
    case CL_INVALID_ARG_VALUE: return "Invalid argument value";
    case CL_INVALID_ARG_SIZE: return "Invalid argument size";
    case CL_INVALID_KERNEL_ARGS: return "Invalid kernel arguments";
    case CL_INVALID_WORK_DIMENSION: return "Invalid work dimension";
    case CL_INVALID_WORK_GROUP_SIZE: return "Invalid work group size";
    case CL_INVALID_WORK_ITEM_SIZE: return "Invalid work item size";
    case CL_INVALID_GLOBAL_OFFSET: return "Invalid global offset";
    case CL_INVALID_EVENT_WAIT_LIST: return "Invalid event wait list";
    case CL_INVALID_EVENT: return "Invalid event";
    case CL_INVALID_OPERATION: return "Invalid operation";
    case CL_INVALID_GL_OBJECT: return "Invalid GL object";
    case CL_INVALID_BUFFER_SIZE: return "Invalid buffer size";
    case CL_INVALID_MIP_LEVEL: return "Invalid mip level";
    case CL_INVALID_GLOBAL_WORK_SIZE: return "Invalid global work size";
    default: return "Unknown error";
  }
}

static std::string getBundleDirectory() {
#ifdef __APPLE__
  char path[1024];
  uint32_t size = sizeof(path);
  if (_NSGetExecutablePath(path, &size) == 0) {
    // Path is like: /path/to/FadedBalancerPro.ofx.bundle/Contents/MacOS/FadedBalancerPro.ofx
    std::string execPath(path);
    size_t pos = execPath.find(".ofx.bundle");
    if (pos != std::string::npos) {
      return execPath.substr(0, pos + 11); // Include .ofx.bundle
    }
  }
  return "";
#elif defined(_WIN32)
  HMODULE hModule = NULL;
  GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                     GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                     (LPCSTR)&getBundleDirectory, &hModule);
  if (hModule != NULL) {
    char path[MAX_PATH];
    GetModuleFileNameA(hModule, path, MAX_PATH);
    std::string dllPath(path);
    size_t pos = dllPath.find_last_of("\\/");
    if (pos != std::string::npos) {
      return dllPath.substr(0, pos);
    }
  }
  return "";
#else
  // Linux
  char path[1024];
  ssize_t len = readlink("/proc/self/exe", path, sizeof(path) - 1);
  if (len != -1) {
    path[len] = '\0';
    std::string execPath(path);
    size_t pos = execPath.find_last_of("/");
    if (pos != std::string::npos) {
      return execPath.substr(0, pos);
    }
  }
  return "";
#endif
}

static std::string loadKernelSource(const std::string& filename) {
  std::string bundleDir = getBundleDirectory();
  std::vector<std::string> searchPaths;

#ifdef __APPLE__
  if (!bundleDir.empty()) {
    searchPaths.push_back(bundleDir + "/Contents/Resources/" + filename);
  }
  searchPaths.push_back("./Contents/Resources/" + filename);
#elif defined(_WIN32)
  if (!bundleDir.empty()) {
    searchPaths.push_back(bundleDir + "\\Contents\\Win64\\" + filename);
    searchPaths.push_back(bundleDir + "\\" + filename);
  }
  searchPaths.push_back(".\\Contents\\Win64\\" + filename);
  searchPaths.push_back(".\\" + filename);
#else
  if (!bundleDir.empty()) {
    searchPaths.push_back(bundleDir + "/Contents/Linux-x86-64/" + filename);
    searchPaths.push_back(bundleDir + "/" + filename);
  }
  searchPaths.push_back("./Contents/Linux-x86-64/" + filename);
  searchPaths.push_back("./" + filename);
#endif

  for (const auto& path : searchPaths) {
    std::ifstream file(path);
    if (file.is_open()) {
      std::string content((std::istreambuf_iterator<char>(file)),
                          std::istreambuf_iterator<char>());
      file.close();
      OFX::Log::print("[OpenCL] Loaded kernel from: %s (%zu bytes)", path.c_str(), content.length());
      return content;
    }
  }

  OFX::Log::error(true, "[OpenCL] Failed to load kernel file '%s' from any search path", filename.c_str());
  return "";
}

////////////////////////////////////////////////////////////////////////////////
// OPENCL KERNEL WRAPPER
////////////////////////////////////////////////////////////////////////////////

// OpenCL kernel parameter structure matching the .cl file
struct FadedBalancerParams {
  cl_int rangeRecoveryMode;
  cl_int rangeRecoveryReference;
  cl_float rangeRecoveryDarkR, rangeRecoveryDarkG, rangeRecoveryDarkB;
  cl_float rangeRecoveryBrightR, rangeRecoveryBrightG, rangeRecoveryBrightB;
  cl_float rangeRecoveryStrength, rangeRecoveryMaxGain;
  cl_float fadeCorrection;
  cl_float globalOffset, globalShadows, globalMidtones, globalHighlights;
  cl_float redOffset, redShadows, redMidtones, redHighlights;
  cl_float greenOffset, greenShadows, greenMidtones, greenHighlights;
  cl_float blueOffset, blueShadows, blueMidtones, blueHighlights;
  cl_int preset;
  cl_int preserveLuminance;
  cl_float redOutGreenIn, redOutBlueIn, greenOutRedIn;
  cl_float greenOutBlueIn, blueOutRedIn, blueOutGreenIn;
  cl_int redDarkenWith, redLightenWith, greenDarkenWith, greenLightenWith;
  cl_int blueDarkenWith, blueLightenWith;
  cl_int copyRedSource, copyGreenSource, copyBlueSource;
  cl_int channelRemovalMode;
  cl_int channelIsolation;
  cl_float mixingShadowsStrength, mixingHighlightsStrength, donorLuminanceAdjust;
  cl_int outputToCineon;
  cl_float gain;
};

struct OpenCLKernelKey {
  cl_context context;
  cl_device_id device;
  bool operator<(const OpenCLKernelKey& other) const {
    if (context != other.context) {
      return std::less<cl_context>{}(context, other.context);
    }
    return std::less<cl_device_id>{}(device, other.device);
  }
};

struct OpenCLKernelCacheEntry {
  cl_program program;
  cl_device_id device;
};

static PluginMutex s_OpenCLKernelMutex;
static std::map<OpenCLKernelKey, OpenCLKernelCacheEntry> s_OpenCLKernelCache;
static PluginMutex s_SelfManagedOpenCLMutex;
static cl_context s_SelfManagedOpenCLContext = nullptr;
static cl_device_id s_SelfManagedOpenCLDevice = nullptr;

static void purgeOpenCLProgramCache() {
  std::lock_guard<PluginMutex> lock(s_OpenCLKernelMutex);
  for (const auto& entry : s_OpenCLKernelCache) {
    clReleaseProgram(entry.second.program);
  }
  s_OpenCLKernelCache.clear();
}

static bool getSelfManagedOpenCLContext(cl_context &context,
                                        cl_device_id &device) {
  std::lock_guard<PluginMutex> lock(s_SelfManagedOpenCLMutex);
  if (s_SelfManagedOpenCLContext && s_SelfManagedOpenCLDevice) {
    context = s_SelfManagedOpenCLContext;
    device = s_SelfManagedOpenCLDevice;
    return true;
  }

  cl_uint platformCount = 0;
  cl_int err = clGetPlatformIDs(0, nullptr, &platformCount);
  if (err != CL_SUCCESS || platformCount == 0)
    return false;
  std::vector<cl_platform_id> platforms(platformCount);
  err = clGetPlatformIDs(platformCount, platforms.data(), nullptr);
  if (err != CL_SUCCESS)
    return false;

  for (cl_platform_id platform : platforms) {
    cl_uint deviceCount = 0;
    if (clGetDeviceIDs(platform, CL_DEVICE_TYPE_GPU, 0, nullptr,
                       &deviceCount) != CL_SUCCESS ||
        deviceCount == 0)
      continue;
    std::vector<cl_device_id> devices(deviceCount);
    if (clGetDeviceIDs(platform, CL_DEVICE_TYPE_GPU, deviceCount,
                       devices.data(), nullptr) != CL_SUCCESS)
      continue;
    cl_device_id candidate = devices.front();
    cl_context candidateContext =
        clCreateContext(nullptr, 1, &candidate, nullptr, nullptr, &err);
    if (err != CL_SUCCESS || !candidateContext)
      continue;
    s_SelfManagedOpenCLContext = candidateContext;
    s_SelfManagedOpenCLDevice = candidate;
    context = candidateContext;
    device = candidate;

    size_t nameSize = 0;
    clGetDeviceInfo(candidate, CL_DEVICE_NAME, 0, nullptr, &nameSize);
    std::vector<char> name(nameSize + 1, '\0');
    if (nameSize)
      clGetDeviceInfo(candidate, CL_DEVICE_NAME, nameSize, name.data(), nullptr);
    OFX::Log::print("[GPUBridge][OpenCL] Selected device: %s", name.data());
    return true;
  }
  return false;
}

static void releaseSelfManagedOpenCLContext() {
  std::lock_guard<PluginMutex> lock(s_SelfManagedOpenCLMutex);
  if (s_SelfManagedOpenCLContext)
    clReleaseContext(s_SelfManagedOpenCLContext);
  s_SelfManagedOpenCLContext = nullptr;
  s_SelfManagedOpenCLDevice = nullptr;
}

static cl_kernel getKernelForQueue(cl_command_queue queue) {
  if (!queue) {
    OFX::Log::error(true, "[OpenCL] getKernelForQueue: NULL command queue");
    return nullptr;
  }

  cl_context context = nullptr;
  cl_device_id device = nullptr;
  cl_int err = clGetCommandQueueInfo(queue, CL_QUEUE_CONTEXT, sizeof(context), &context, nullptr);
  if (err != CL_SUCCESS || !context) {
    OFX::Log::error(true, "[OpenCL] getKernelForQueue: Failed to get queue context: %s",
                    getOpenCLErrorString(err));
    return nullptr;
  }
  err = clGetCommandQueueInfo(queue, CL_QUEUE_DEVICE, sizeof(device), &device, nullptr);
  if (err != CL_SUCCESS || !device) {
    OFX::Log::error(true, "[OpenCL] getKernelForQueue: Failed to get queue device: %s",
                    getOpenCLErrorString(err));
    return nullptr;
  }

  OpenCLKernelKey key{context, device};
  std::lock_guard<PluginMutex> lock(s_OpenCLKernelMutex);
  auto cached = s_OpenCLKernelCache.find(key);
  if (cached != s_OpenCLKernelCache.end()) {
    cl_kernel kernel = clCreateKernel(cached->second.program,
                                      "FadedBalancerKernel", &err);
    if (err != CL_SUCCESS) {
      OFX::Log::error(true, "[OpenCL] getKernelForQueue: Failed to create per-render kernel: %s",
                      getOpenCLErrorString(err));
      return nullptr;
    }
    return kernel;
  }

  std::string kernelSource = loadKernelSource("FadedBalancerOpenCL.cl");
  if (kernelSource.empty()) {
    OFX::Log::error(true, "[OpenCL] getKernelForQueue: Failed to load kernel source");
    return nullptr;
  }

  const char* sourcePtr = kernelSource.c_str();
  size_t sourceSize = kernelSource.length();
  cl_program program = clCreateProgramWithSource(context, 1, &sourcePtr, &sourceSize, &err);
  if (err != CL_SUCCESS) {
    OFX::Log::error(true, "[OpenCL] getKernelForQueue: Failed to create program: %s",
                    getOpenCLErrorString(err));
    return nullptr;
  }

  err = clBuildProgram(program, 1, &device, nullptr, nullptr, nullptr);
  if (err != CL_SUCCESS) {
    OFX::Log::error(true, "[OpenCL] getKernelForQueue: Failed to build program: %s",
                    getOpenCLErrorString(err));

    size_t logSize = 0;
    clGetProgramBuildInfo(program, device, CL_PROGRAM_BUILD_LOG, 0, nullptr, &logSize);
    if (logSize > 0) {
      std::vector<char> buildLog(logSize);
      clGetProgramBuildInfo(program, device, CL_PROGRAM_BUILD_LOG, logSize, buildLog.data(), nullptr);
      OFX::Log::error(true, "[OpenCL] getKernelForQueue: Build log:\n%s", buildLog.data());
    }

    clReleaseProgram(program);
    return nullptr;
  }

  cl_kernel kernel = clCreateKernel(program, "FadedBalancerKernel", &err);
  if (err != CL_SUCCESS) {
    OFX::Log::error(true, "[OpenCL] getKernelForQueue: Failed to create kernel: %s",
                    getOpenCLErrorString(err));
    clReleaseProgram(program);
    return nullptr;
  }

  // Cache immutable programs, not mutable cl_kernel objects.  Hosts may render
  // several frames concurrently and clSetKernelArg mutates kernel state.
  s_OpenCLKernelCache[key] = {program, device};

  return kernel;
}

#endif // WITH_OPENCL

////////////////////////////////////////////////////////////////////////////////
// METAL SUPPORT (CONDITIONAL - macOS only)
////////////////////////////////////////////////////////////////////////////////

#ifdef WITH_METAL
#ifdef __APPLE__

// Include Metal kernel source
#include "FadedBalancerMetal_Kernel.h"

// Metal pipeline management - singleton pattern for caching compiled kernels
std::mutex s_PipelineQueueMutex;
typedef std::unordered_map<id<MTLCommandQueue>, id<MTLComputePipelineState>> PipelineQueueMap;
PipelineQueueMap s_PipelineQueueMap;

bool RunMetalKernel(
    void *p_CmdQ, int p_Width, int p_Height, float fadeCorrection,
    int rangeRecoveryMode, int rangeRecoveryReference,
    float rangeRecoveryDarkR, float rangeRecoveryDarkG,
    float rangeRecoveryDarkB, float rangeRecoveryBrightR,
    float rangeRecoveryBrightG, float rangeRecoveryBrightB,
    float rangeRecoveryStrength, float rangeRecoveryMaxGain,
    float globalOffset, float globalShadows, float globalMidtones,
    float globalHighlights, float redOffset, float redShadows,
    float redMidtones, float redHighlights, float greenOffset,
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
    bool outputToCineon, float gain, const float *p_Input, float *p_Output) {

  const char *kernelName = "FadedBalancerKernel";

  id<MTLCommandQueue> queue = static_cast<id<MTLCommandQueue>>(p_CmdQ);
  id<MTLDevice> device = queue.device;
  id<MTLLibrary> metalLibrary;
  id<MTLFunction> kernelFunction;
  id<MTLComputePipelineState> pipelineState;
  NSError *err;

  std::unique_lock<std::mutex> lock(s_PipelineQueueMutex);

  // Check if we already have a compiled pipeline for this queue
  const auto it = s_PipelineQueueMap.find(queue);
  if (it == s_PipelineQueueMap.end()) {
    // Compile Metal kernel from source
    MTLCompileOptions *options = [MTLCompileOptions new];
    if (@available(macOS 15.0, iOS 18.0, *)) {
      options.mathMode = MTLMathModeFast;
    } else {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
      options.fastMathEnabled = YES;
#pragma clang diagnostic pop
    }

    if (!(metalLibrary = [device newLibraryWithSource:@(kernelSourceMetal)
                                              options:options
                                                error:&err])) {
      OFX::Log::error(true, "[Metal] Failed to load metal library: %s",
                      err.localizedDescription.UTF8String);
      [options release];
      return false;
    }
    [options release];

    if (!(kernelFunction = [metalLibrary
              newFunctionWithName:[NSString stringWithUTF8String:kernelName]])) {
      OFX::Log::error(true, "[Metal] Failed to retrieve kernel function");
      [metalLibrary release];
      return false;
    }

    if (!(pipelineState = [device newComputePipelineStateWithFunction:kernelFunction
                                                                 error:&err])) {
      OFX::Log::error(true, "[Metal] Unable to compile pipeline: %s",
                      err.localizedDescription.UTF8String);
      [metalLibrary release];
      [kernelFunction release];
      return false;
    }

    s_PipelineQueueMap[queue] = pipelineState;
    [metalLibrary release];
    [kernelFunction release];
  } else {
    pipelineState = it->second;
  }
  lock.unlock();

  // Prepare parameters struct
  struct FadedBalancerParams {
    int rangeRecoveryMode;
    int rangeRecoveryReference;
    float rangeRecoveryDarkR, rangeRecoveryDarkG, rangeRecoveryDarkB;
    float rangeRecoveryBrightR, rangeRecoveryBrightG, rangeRecoveryBrightB;
    float rangeRecoveryStrength, rangeRecoveryMaxGain;
    float fadeCorrection;
    float globalOffset, globalShadows, globalMidtones, globalHighlights;
    float redOffset, redShadows, redMidtones, redHighlights;
    float greenOffset, greenShadows, greenMidtones, greenHighlights;
    float blueOffset, blueShadows, blueMidtones, blueHighlights;
    int preset;
    int preserveLuminance;
    float redOutGreenIn, redOutBlueIn, greenOutRedIn;
    float greenOutBlueIn, blueOutRedIn, blueOutGreenIn;
    int redDarkenWith, redLightenWith, greenDarkenWith, greenLightenWith;
    int blueDarkenWith, blueLightenWith;
    int copyRedSource, copyGreenSource, copyBlueSource;
    int channelRemovalMode;
    int channelIsolation;
    float mixingShadowsStrength, mixingHighlightsStrength, donorLuminanceAdjust;
    int outputToCineon;
    float gain;
  } params;

  params.rangeRecoveryMode = rangeRecoveryMode;
  params.rangeRecoveryReference = rangeRecoveryReference;
  params.rangeRecoveryDarkR = rangeRecoveryDarkR;
  params.rangeRecoveryDarkG = rangeRecoveryDarkG;
  params.rangeRecoveryDarkB = rangeRecoveryDarkB;
  params.rangeRecoveryBrightR = rangeRecoveryBrightR;
  params.rangeRecoveryBrightG = rangeRecoveryBrightG;
  params.rangeRecoveryBrightB = rangeRecoveryBrightB;
  params.rangeRecoveryStrength = rangeRecoveryStrength;
  params.rangeRecoveryMaxGain = rangeRecoveryMaxGain;
  params.fadeCorrection = fadeCorrection;
  params.globalOffset = globalOffset;
  params.globalShadows = globalShadows;
  params.globalMidtones = globalMidtones;
  params.globalHighlights = globalHighlights;
  params.redOffset = redOffset;
  params.redShadows = redShadows;
  params.redMidtones = redMidtones;
  params.redHighlights = redHighlights;
  params.greenOffset = greenOffset;
  params.greenShadows = greenShadows;
  params.greenMidtones = greenMidtones;
  params.greenHighlights = greenHighlights;
  params.blueOffset = blueOffset;
  params.blueShadows = blueShadows;
  params.blueMidtones = blueMidtones;
  params.blueHighlights = blueHighlights;
  params.preset = preset;
  params.preserveLuminance = preserveLuminance;
  params.redOutGreenIn = redOutGreenIn;
  params.redOutBlueIn = redOutBlueIn;
  params.greenOutRedIn = greenOutRedIn;
  params.greenOutBlueIn = greenOutBlueIn;
  params.blueOutRedIn = blueOutRedIn;
  params.blueOutGreenIn = blueOutGreenIn;
  params.redDarkenWith = redDarkenWith;
  params.redLightenWith = redLightenWith;
  params.greenDarkenWith = greenDarkenWith;
  params.greenLightenWith = greenLightenWith;
  params.blueDarkenWith = blueDarkenWith;
  params.blueLightenWith = blueLightenWith;
  params.copyRedSource = copyRedSource;
  params.copyGreenSource = copyGreenSource;
  params.copyBlueSource = copyBlueSource;
  params.channelRemovalMode = channelRemovalMode;
  params.channelIsolation = channelIsolation;
  params.mixingShadowsStrength = mixingShadowsStrength;
  params.mixingHighlightsStrength = mixingHighlightsStrength;
  params.donorLuminanceAdjust = donorLuminanceAdjust;
  params.outputToCineon = outputToCineon;
  params.gain = gain;

  id<MTLBuffer> srcDeviceBuf = reinterpret_cast<id<MTLBuffer>>(const_cast<float *>(p_Input));
  id<MTLBuffer> dstDeviceBuf = reinterpret_cast<id<MTLBuffer>>(p_Output);

  id<MTLCommandBuffer> commandBuffer = [queue commandBuffer];
  if (!commandBuffer) {
    OFX::Log::error(true, "[Metal] Failed to create command buffer");
    return false;
  }
  commandBuffer.label = @"FadedBalancerKernel";

  id<MTLComputeCommandEncoder> commandEncoder = [commandBuffer computeCommandEncoder];
  if (!commandEncoder) {
    OFX::Log::error(true, "[Metal] Failed to create compute command encoder");
    return false;
  }
  [commandEncoder setComputePipelineState:pipelineState];

  int exeWidth = [pipelineState threadExecutionWidth];
  MTLSize threadGroupsCount = MTLSizeMake(exeWidth, 1, 1);
  MTLSize threadGroups = MTLSizeMake((p_Width + exeWidth - 1) / exeWidth, p_Height, 1);

  [commandEncoder setBuffer:srcDeviceBuf offset:0 atIndex:0];
  [commandEncoder setBytes:&p_Width length:sizeof(int) atIndex:11];
  [commandEncoder setBytes:&p_Height length:sizeof(int) atIndex:12];
  [commandEncoder setBytes:&params length:sizeof(params) atIndex:13];
  [commandEncoder setBuffer:dstDeviceBuf offset:0 atIndex:8];
  [commandEncoder dispatchThreadgroups:threadGroups threadsPerThreadgroup:threadGroupsCount];
  [commandEncoder endEncoding];

  [commandBuffer commit];
  [commandBuffer waitUntilCompleted];
  if (commandBuffer.status == MTLCommandBufferStatusError) {
    OFX::Log::error(true, "[Metal] Command buffer failed: %s",
                    commandBuffer.error.localizedDescription.UTF8String);
    return false;
  }
  return true;
}

#endif // __APPLE__
#endif // WITH_METAL

////////////////////////////////////////////////////////////////////////////////
// IMAGE PROCESSOR
////////////////////////////////////////////////////////////////////////////////

enum class HostMemoryGPUResult { Unavailable, Succeeded, Failed };

static std::string requestedHostMemoryGPUBackend() {
  const char *value = std::getenv("FADED_BALANCER_GPU_BRIDGE");
  std::string backend = value ? value : "AUTO";
  std::transform(backend.begin(), backend.end(), backend.begin(),
                 [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
  if (backend != "AUTO" && backend != "CUDA" && backend != "OPENCL" &&
      backend != "OFF") {
    OFX::Log::error(true,
                    "[FadedBalancerUnifiedProcessor] Unknown FADED_BALANCER_GPU_BRIDGE=%s; using AUTO",
                    backend.c_str());
    backend = "AUTO";
  }
  return backend;
}

static bool validateHostMemoryWindow(OFX::Image *src, OFX::Image *dst,
                                     const OfxRectI &window) {
  if (!src || !dst || window.x1 >= window.x2 || window.y1 >= window.y2)
    return false;
  const OFX::BitDepthEnum srcDepth = src->getPixelDepth();
  const OFX::BitDepthEnum dstDepth = dst->getPixelDepth();
  const OFX::PixelComponentEnum srcComponents = src->getPixelComponents();
  const OFX::PixelComponentEnum dstComponents = dst->getPixelComponents();
  if (srcDepth != dstDepth ||
      (srcDepth != OFX::eBitDepthUByte &&
       srcDepth != OFX::eBitDepthUShort &&
       srcDepth != OFX::eBitDepthFloat) ||
      srcComponents != dstComponents ||
      (srcComponents != OFX::ePixelComponentRGB &&
       srcComponents != OFX::ePixelComponentRGBA))
    return false;
  return true;
}

static bool readHostPixelAsFloat(const void *source, OFX::BitDepthEnum depth,
                                 OFX::PixelComponentEnum components,
                                 float (&rgba)[4]) {
  if (!source)
    return false;
  const int componentCount = components == OFX::ePixelComponentRGBA ? 4 :
                             components == OFX::ePixelComponentRGB ? 3 : 0;
  if (componentCount == 0)
    return false;
  rgba[0] = rgba[1] = rgba[2] = 0.0f;
  rgba[3] = 1.0f;
  switch (depth) {
  case OFX::eBitDepthUByte: {
    const unsigned char *pixel = static_cast<const unsigned char *>(source);
    for (int channel = 0; channel < componentCount; ++channel)
      rgba[channel] = static_cast<float>(pixel[channel]) / 255.0f;
    return true;
  }
  case OFX::eBitDepthUShort: {
    const unsigned short *pixel = static_cast<const unsigned short *>(source);
    for (int channel = 0; channel < componentCount; ++channel)
      rgba[channel] = static_cast<float>(pixel[channel]) / 65535.0f;
    return true;
  }
  case OFX::eBitDepthFloat: {
    const float *pixel = static_cast<const float *>(source);
    std::copy(pixel, pixel + componentCount, rgba);
    return true;
  }
  default:
    return false;
  }
}

static bool writeHostPixelFromFloat(void *destination, OFX::BitDepthEnum depth,
                                    OFX::PixelComponentEnum components,
                                    const float (&rgba)[4]) {
  if (!destination)
    return false;
  const int componentCount = components == OFX::ePixelComponentRGBA ? 4 :
                             components == OFX::ePixelComponentRGB ? 3 : 0;
  if (componentCount == 0)
    return false;
  switch (depth) {
  case OFX::eBitDepthUByte: {
    unsigned char *pixel = static_cast<unsigned char *>(destination);
    for (int channel = 0; channel < componentCount; ++channel) {
      const float value = std::max(0.0f, std::min(1.0f, rgba[channel]));
      pixel[channel] = static_cast<unsigned char>(value * 255.0f + 0.5f);
    }
    return true;
  }
  case OFX::eBitDepthUShort: {
    unsigned short *pixel = static_cast<unsigned short *>(destination);
    for (int channel = 0; channel < componentCount; ++channel) {
      const float value = std::max(0.0f, std::min(1.0f, rgba[channel]));
      pixel[channel] = static_cast<unsigned short>(value * 65535.0f + 0.5f);
    }
    return true;
  }
  case OFX::eBitDepthFloat: {
    float *pixel = static_cast<float *>(destination);
    std::copy(rgba, rgba + componentCount, pixel);
    return true;
  }
  default:
    return false;
  }
}

static bool packHostImageWindow(OFX::Image *src, const OfxRectI &window,
                                std::vector<float> &pixels) {
  const int width = window.x2 - window.x1;
  const int height = window.y2 - window.y1;
  if (width <= 0 || height <= 0 ||
      static_cast<size_t>(width) >
          std::numeric_limits<size_t>::max() /
              (static_cast<size_t>(height) * 4u))
    return false;
  pixels.assign(static_cast<size_t>(width) * height * 4u, 0.0f);
  for (int row = 0; row < height; ++row) {
    for (int column = 0; column < width; ++column) {
      const void *source =
          src->getPixelAddress(window.x1 + column, window.y1 + row);
      float rgba[4];
      if (!readHostPixelAsFloat(source, src->getPixelDepth(),
                                src->getPixelComponents(), rgba))
        return false;
      std::copy(rgba, rgba + 4,
                pixels.data() +
                    (static_cast<size_t>(row) * width + column) * 4u);
    }
  }
  return true;
}

static bool unpackHostImageWindow(OFX::Image *dst, const OfxRectI &window,
                                  const std::vector<float> &pixels) {
  const int width = window.x2 - window.x1;
  const int height = window.y2 - window.y1;
  const size_t expected = static_cast<size_t>(width) * height * 4u;
  if (width <= 0 || height <= 0 || pixels.size() != expected)
    return false;
  for (int row = 0; row < height; ++row) {
    for (int column = 0; column < width; ++column) {
      void *destination =
          dst->getPixelAddress(window.x1 + column, window.y1 + row);
      const float *packed =
          pixels.data() +
          (static_cast<size_t>(row) * width + column) * 4u;
      float rgba[4] = {packed[0], packed[1], packed[2], packed[3]};
      if (!writeHostPixelFromFloat(destination, dst->getPixelDepth(),
                                   dst->getPixelComponents(), rgba))
        return false;
    }
  }
  return true;
}

class FadedBalancerUnifiedProcessor : public OFX::ImageProcessor {
public:
  explicit FadedBalancerUnifiedProcessor(OFX::ImageEffect &p_Instance);

  void process() override;

#ifdef WITH_CUDA
  void processImagesCUDA();
  HostMemoryGPUResult processHostMemoryCUDA();
#endif
#ifdef WITH_METAL
  void processImagesMetal() override;
#endif
#ifdef WITH_OPENCL
  void processImagesOpenCL() override;
  HostMemoryGPUResult processHostMemoryOpenCL();
#endif
  virtual void multiThreadProcessImages(OfxRectI p_ProcWindow) override;

  void setSrcImg(OFX::Image *p_SrcImg);
  void
  setFilmParams(float fadeCorrection, int rangeRecoveryMode,
                int rangeRecoveryReference, float rangeRecoveryDarkR,
                float rangeRecoveryDarkG, float rangeRecoveryDarkB,
                float rangeRecoveryBrightR, float rangeRecoveryBrightG,
                float rangeRecoveryBrightB, float rangeRecoveryStrength,
                float rangeRecoveryMaxGain, float globalOffset, float globalShadows,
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
                bool outputToCineon, float gain);

  // Note: GPU properties (_pCudaStream, _isEnabledCudaRender) are inherited from ImageProcessor base class
  // and automatically populated via setGPURenderArgs()

private:
  OFX::Image *_srcImg;

#ifdef WITH_CUDA
  cudaError_t invokeCUDAKernel(void *stream, int width, int height,
                               const float *input, float *output);
#endif
#ifdef WITH_OPENCL
  FadedBalancerParams makeOpenCLParams() const;
#endif

  // Complete parameter set
  int _rangeRecoveryMode, _rangeRecoveryReference;
  float _rangeRecoveryDarkR, _rangeRecoveryDarkG, _rangeRecoveryDarkB;
  float _rangeRecoveryBrightR, _rangeRecoveryBrightG, _rangeRecoveryBrightB;
  float _rangeRecoveryStrength, _rangeRecoveryMaxGain;
  float _fadeCorrection;
  float _globalOffset, _globalShadows, _globalMidtones, _globalHighlights;
  float _redOffset, _redShadows, _redMidtones, _redHighlights;
  float _greenOffset, _greenShadows, _greenMidtones, _greenHighlights;
  float _blueOffset, _blueShadows, _blueMidtones, _blueHighlights;
  int _preset;
  bool _preserveLuminance;
  float _redOutGreenIn, _redOutBlueIn, _greenOutRedIn;
  float _greenOutBlueIn, _blueOutRedIn, _blueOutGreenIn;
  int _redDarkenWith, _redLightenWith, _greenDarkenWith, _greenLightenWith;
  int _blueDarkenWith, _blueLightenWith;
  float _mixingShadowsStrength, _mixingHighlightsStrength,
      _donorLuminanceAdjust;
  int _copyRedSource, _copyGreenSource, _copyBlueSource;
  int _channelRemovalMode;
  int _channelIsolation;
  bool _outputToCineon;
  float _gain;

  // CPU fallback functions
  float safeSignedPow(float x, float y);
  float recoveryChannelValue(float r, float g, float b, int channel) const;
  float recoveryReferenceValue(float r, float g, float b, int channel) const;
  int recoveryTargetChannel(bool brightReady) const;
  void applyRangeRecovery(float &r, float &g, float &b) const;
  float mixingTonalMask(float r, float g, float b) const;
  void applyLGGO(float &r, float &g, float &b, float offsetR, float offsetG,
                 float offsetB, float shadowsR, float shadowsG, float shadowsB,
                 float midtonesR, float midtonesG, float midtonesB,
                 float highlightsR, float highlightsG, float highlightsB);
  void applyFadeCorrection(float &r, float &g, float &b, float fadeCorrection);
  float diagnosticLogPreview(float value);
};

FadedBalancerUnifiedProcessor::FadedBalancerUnifiedProcessor(
    OFX::ImageEffect &p_Instance)
    : OFX::ImageProcessor(p_Instance), _srcImg(nullptr),
      _rangeRecoveryMode(0), _rangeRecoveryReference(0),
      _rangeRecoveryDarkR(0.0f), _rangeRecoveryDarkG(0.0f),
      _rangeRecoveryDarkB(0.0f), _rangeRecoveryBrightR(1.0f),
      _rangeRecoveryBrightG(1.0f), _rangeRecoveryBrightB(1.0f),
      _rangeRecoveryStrength(1.0f), _rangeRecoveryMaxGain(4.0f),
      _fadeCorrection(0.0f), _globalOffset(0.0f), _globalShadows(0.0f),
      _globalMidtones(1.0f), _globalHighlights(1.0f), _redOffset(0.0f),
      _redShadows(0.0f), _redMidtones(1.0f), _redHighlights(1.0f),
      _greenOffset(0.0f), _greenShadows(0.0f), _greenMidtones(1.0f),
      _greenHighlights(1.0f), _blueOffset(0.0f), _blueShadows(0.0f),
      _blueMidtones(1.0f), _blueHighlights(1.0f), _preset(0),
      _preserveLuminance(false), _redOutGreenIn(0.0f), _redOutBlueIn(0.0f),
      _greenOutRedIn(0.0f), _greenOutBlueIn(0.0f), _blueOutRedIn(0.0f),
      _blueOutGreenIn(0.0f), _redDarkenWith(0), _redLightenWith(0),
      _greenDarkenWith(0), _greenLightenWith(0), _blueDarkenWith(0),
      _blueLightenWith(0), _mixingShadowsStrength(1.0f),
      _mixingHighlightsStrength(1.0f), _donorLuminanceAdjust(1.0f),
      _copyRedSource(0), _copyGreenSource(0), _copyBlueSource(0),
      _channelRemovalMode(0), _channelIsolation(0), _outputToCineon(false),
      _gain(1.0f) {}

void FadedBalancerUnifiedProcessor::process() {
  // Preserve zero-copy dispatch whenever the host supplies a real GPU buffer
  // and queue/stream. Hosts such as Nuke and Phoenix omit those OFX extensions;
  // for their ordinary CPU images, use a self-managed upload/render/download
  // bridge before considering the slow CPU implementation.
  const bool floatGPUImages =
      _srcImg && _dstImg &&
      _srcImg->getPixelDepth() == OFX::eBitDepthFloat &&
      _dstImg->getPixelDepth() == OFX::eBitDepthFloat &&
      _srcImg->getPixelComponents() == OFX::ePixelComponentRGBA &&
      _dstImg->getPixelComponents() == OFX::ePixelComponentRGBA;
  if ((_isEnabledCudaRender || _isEnabledOpenCLRender ||
       _isEnabledMetalRender) && floatGPUImages) {
    OFX::ImageProcessor::process();
    return;
  }
  if ((_isEnabledCudaRender || _isEnabledOpenCLRender ||
       _isEnabledMetalRender) && !floatGPUImages) {
    OFX::Log::print("[FadedBalancerUnifiedProcessor] Integer host images cannot use float zero-copy kernels; using the host-memory GPU bridge");
  }

  const std::string requested = requestedHostMemoryGPUBackend();
  if (requested == "OFF") {
    OFX::Log::print("[FadedBalancerUnifiedProcessor] Host-memory GPU bridge disabled by environment");
    OFX::ImageProcessor::process();
    return;
  }

  OFX::Log::print("[FadedBalancerUnifiedProcessor] Host supplied CPU images; GPU bridge request=%s",
                  requested.c_str());

#ifdef WITH_CUDA
  if (requested == "AUTO" || requested == "CUDA") {
    const HostMemoryGPUResult result = processHostMemoryCUDA();
    if (result == HostMemoryGPUResult::Succeeded)
      return;
    if (requested == "CUDA") {
      OFX::Log::error(true, "[FadedBalancerUnifiedProcessor] Forced CUDA bridge did not complete");
      OFX::throwSuiteStatusException(kOfxStatFailed);
    }
  }
#else
  if (requested == "CUDA") {
    OFX::Log::error(true, "[FadedBalancerUnifiedProcessor] Forced CUDA bridge is not compiled");
    OFX::throwSuiteStatusException(kOfxStatErrUnsupported);
  }
#endif

#ifdef WITH_OPENCL
  if (requested == "AUTO" || requested == "OPENCL") {
    const HostMemoryGPUResult result = processHostMemoryOpenCL();
    if (result == HostMemoryGPUResult::Succeeded)
      return;
    if (requested == "OPENCL") {
      OFX::Log::error(true, "[FadedBalancerUnifiedProcessor] Forced OpenCL bridge did not complete");
      OFX::throwSuiteStatusException(kOfxStatFailed);
    }
  }
#else
  if (requested == "OPENCL") {
    OFX::Log::error(true, "[FadedBalancerUnifiedProcessor] Forced OpenCL bridge is not compiled");
    OFX::throwSuiteStatusException(kOfxStatErrUnsupported);
  }
#endif

  OFX::Log::error(true,
                  "[FadedBalancerUnifiedProcessor] No host-memory GPU bridge was available; using CPU fallback");
  OFX::ImageProcessor::process();
}

////////////////////////////////////////////////////////////////////////////////
// CUDA GPU PROCESSING
////////////////////////////////////////////////////////////////////////////////

#ifdef WITH_CUDA
cudaError_t FadedBalancerUnifiedProcessor::invokeCUDAKernel(
    void *stream, int width, int height, const float *input, float *output) {
  return RunCUDAKernel(
      stream, width, height, _fadeCorrection, _rangeRecoveryMode,
      _rangeRecoveryReference, _rangeRecoveryDarkR, _rangeRecoveryDarkG,
      _rangeRecoveryDarkB, _rangeRecoveryBrightR, _rangeRecoveryBrightG,
      _rangeRecoveryBrightB, _rangeRecoveryStrength, _rangeRecoveryMaxGain,
      _globalOffset, _globalShadows, _globalMidtones, _globalHighlights,
      _redOffset, _redShadows, _redMidtones, _redHighlights, _greenOffset,
      _greenShadows, _greenMidtones, _greenHighlights, _blueOffset,
      _blueShadows, _blueMidtones, _blueHighlights, _preset,
      _preserveLuminance, _redOutGreenIn, _redOutBlueIn, _greenOutRedIn,
      _greenOutBlueIn, _blueOutRedIn, _blueOutGreenIn, _redDarkenWith,
      _redLightenWith, _greenDarkenWith, _greenLightenWith, _blueDarkenWith,
      _blueLightenWith, _mixingShadowsStrength, _mixingHighlightsStrength,
      _donorLuminanceAdjust, _copyRedSource, _copyGreenSource,
      _copyBlueSource, _channelRemovalMode, _channelIsolation,
      _outputToCineon, 1.0f, input, output);
}

void FadedBalancerUnifiedProcessor::processImagesCUDA() {
  OFX::Log::print("[FadedBalancerUnifiedProcessor] processImagesCUDA: Starting CUDA processing");

  if (!_srcImg || !_dstImg) {
    OFX::Log::error(true, "[FadedBalancerUnifiedProcessor] processImagesCUDA: NULL image pointers - srcImg=%p, dstImg=%p", _srcImg, _dstImg);
    OFX::throwSuiteStatusException(kOfxStatFailed);
  }

  const OfxRectI &bounds = _srcImg->getBounds();
  const int width = bounds.x2 - bounds.x1;
  const int height = bounds.y2 - bounds.y1;

  OFX::Log::print("[FadedBalancerUnifiedProcessor] processImagesCUDA: Image dimensions: %dx%d, bounds=(%d,%d)->(%d,%d)",
                  width, height, bounds.x1, bounds.y1, bounds.x2, bounds.y2);

  // In standard OpenFX CUDA render, these pointers are Device Pointers
  const float *input = static_cast<const float *>(_srcImg->getPixelData());
  float *output = static_cast<float *>(_dstImg->getPixelData());

  if (!input || !output) {
    OFX::Log::error(true, "[FadedBalancerUnifiedProcessor] processImagesCUDA: NULL pixel data pointers - input=%p, output=%p", input, output);
    OFX::throwSuiteStatusException(kOfxStatFailed);
  }

  OFX::Log::print("[FadedBalancerUnifiedProcessor] processImagesCUDA: Calling CUDA kernel with stream=%p, input=%p, output=%p",
                  _pCudaStream, input, output);
  OFX::Log::print("[FadedBalancerUnifiedProcessor] processImagesCUDA: Parameters - fadeCorrection=%.3f", _fadeCorrection);
  OFX::Log::print("[FadedBalancerUnifiedProcessor] processImagesCUDA: Global - offset=%.3f, shadows=%.3f, midtones=%.3f, highlights=%.3f",
                  _globalOffset, _globalShadows, _globalMidtones, _globalHighlights);
  OFX::Log::print("[FadedBalancerUnifiedProcessor] processImagesCUDA: Red - offset=%.3f, shadows=%.3f, midtones=%.3f, highlights=%.3f",
                  _redOffset, _redShadows, _redMidtones, _redHighlights);
  OFX::Log::print("[FadedBalancerUnifiedProcessor] processImagesCUDA: Green - offset=%.3f, shadows=%.3f, midtones=%.3f, highlights=%.3f",
                  _greenOffset, _greenShadows, _greenMidtones, _greenHighlights);
  OFX::Log::print("[FadedBalancerUnifiedProcessor] processImagesCUDA: Blue - offset=%.3f, shadows=%.3f, midtones=%.3f, highlights=%.3f",
                  _blueOffset, _blueShadows, _blueMidtones, _blueHighlights);

  const cudaError_t launchStatus =
      invokeCUDAKernel(_pCudaStream, width, height, input, output);

  if (launchStatus != cudaSuccess) {
    OFX::Log::error(true, "[FadedBalancerUnifiedProcessor] processImagesCUDA: Kernel launch failed: %s",
                    cudaGetErrorString(launchStatus));
    OFX::throwSuiteStatusException(kOfxStatFailed);
  }

  OFX::Log::print("[FadedBalancerUnifiedProcessor] processImagesCUDA: CUDA kernel completed");

  // Synchronize CUDA stream to ensure GPU work completes before host accesses results
  if (_pCudaStream) {
    cudaError_t err = cudaStreamSynchronize((cudaStream_t)_pCudaStream);
    if (err != cudaSuccess) {
      OFX::Log::error(true, "[FadedBalancerUnifiedProcessor] processImagesCUDA: cudaStreamSynchronize failed: %s",
                      cudaGetErrorString(err));
      OFX::throwSuiteStatusException(kOfxStatFailed);
    } else {
      OFX::Log::print("[FadedBalancerUnifiedProcessor] processImagesCUDA: CUDA stream synchronized");
    }
  }
}

HostMemoryGPUResult FadedBalancerUnifiedProcessor::processHostMemoryCUDA() {
  if (!validateHostMemoryWindow(_srcImg, _dstImg, _renderWindow)) {
    OFX::Log::error(true,
                    "[GPUBridge][CUDA] Requires non-empty matching byte, short, or float RGB/RGBA CPU images");
    return HostMemoryGPUResult::Failed;
  }

  int deviceCount = 0;
  cudaError_t status = cudaGetDeviceCount(&deviceCount);
  if (status != cudaSuccess || deviceCount == 0) {
    OFX::Log::print("[GPUBridge][CUDA] CUDA unavailable: %s",
                    status == cudaSuccess ? "no devices" : cudaGetErrorString(status));
    cudaGetLastError();
    return HostMemoryGPUResult::Unavailable;
  }

  const int width = _renderWindow.x2 - _renderWindow.x1;
  const int height = _renderWindow.y2 - _renderWindow.y1;
  std::vector<float> hostInput;
  std::vector<float> hostOutput;
  if (!packHostImageWindow(_srcImg, _renderWindow, hostInput)) {
    OFX::Log::error(true, "[GPUBridge][CUDA] Failed to pack the host source window");
    return HostMemoryGPUResult::Failed;
  }
  hostOutput.resize(hostInput.size());
  const size_t bytes = hostInput.size() * sizeof(float);

  cudaStream_t stream = nullptr;
  float *deviceInput = nullptr;
  float *deviceOutput = nullptr;
  auto cleanup = [&]() {
    if (deviceOutput)
      cudaFree(deviceOutput);
    if (deviceInput)
      cudaFree(deviceInput);
    if (stream)
      cudaStreamDestroy(stream);
  };
  auto fail = [&](const char *stage, cudaError_t error) {
    OFX::Log::error(true, "[GPUBridge][CUDA] %s failed: %s", stage,
                    cudaGetErrorString(error));
    cleanup();
    return HostMemoryGPUResult::Failed;
  };

  const auto started = std::chrono::steady_clock::now();
  status = cudaStreamCreateWithFlags(&stream, cudaStreamNonBlocking);
  if (status != cudaSuccess)
    return fail("cudaStreamCreateWithFlags", status);
  status = cudaMalloc(reinterpret_cast<void **>(&deviceInput), bytes);
  if (status != cudaSuccess)
    return fail("cudaMalloc(input)", status);
  status = cudaMalloc(reinterpret_cast<void **>(&deviceOutput), bytes);
  if (status != cudaSuccess)
    return fail("cudaMalloc(output)", status);
  status = cudaMemcpyAsync(deviceInput, hostInput.data(), bytes,
                           cudaMemcpyHostToDevice, stream);
  if (status != cudaSuccess)
    return fail("host-to-device copy", status);
  status = invokeCUDAKernel(stream, width, height, deviceInput, deviceOutput);
  if (status != cudaSuccess)
    return fail("kernel launch", status);
  status = cudaMemcpyAsync(hostOutput.data(), deviceOutput, bytes,
                           cudaMemcpyDeviceToHost, stream);
  if (status != cudaSuccess)
    return fail("device-to-host copy", status);
  status = cudaStreamSynchronize(stream);
  if (status != cudaSuccess)
    return fail("stream synchronization", status);

  cleanup();
  if (!unpackHostImageWindow(_dstImg, _renderWindow, hostOutput)) {
    OFX::Log::error(true, "[GPUBridge][CUDA] Failed to unpack the host destination window");
    return HostMemoryGPUResult::Failed;
  }
  const double milliseconds = std::chrono::duration<double, std::milli>(
                                  std::chrono::steady_clock::now() - started)
                                  .count();
  OFX::Log::print(
      "[GPUBridge][CUDA] COMPLETED %dx%d host-memory render in %.3f ms",
      width, height, milliseconds);
  return HostMemoryGPUResult::Succeeded;
}
#endif

////////////////////////////////////////////////////////////////////////////////
// METAL GPU PROCESSING
////////////////////////////////////////////////////////////////////////////////

#ifdef WITH_METAL
void FadedBalancerUnifiedProcessor::processImagesMetal() {
  OFX::Log::print("[FadedBalancerUnifiedProcessor] processImagesMetal: Starting Metal processing");

  if (!_srcImg || !_dstImg) {
    OFX::Log::error(true, "[FadedBalancerUnifiedProcessor] processImagesMetal: NULL image pointers - srcImg=%p, dstImg=%p", _srcImg, _dstImg);
    OFX::throwSuiteStatusException(kOfxStatFailed);
  }

  const OfxRectI &bounds = _srcImg->getBounds();
  const int width = bounds.x2 - bounds.x1;
  const int height = bounds.y2 - bounds.y1;

  OFX::Log::print("[FadedBalancerUnifiedProcessor] processImagesMetal: Image dimensions: %dx%d, bounds=(%d,%d)->(%d,%d)",
                  width, height, bounds.x1, bounds.y1, bounds.x2, bounds.y2);

  // For Metal rendering, these pointers are Metal buffer device pointers
  const float *input = static_cast<const float *>(_srcImg->getPixelData());
  float *output = static_cast<float *>(_dstImg->getPixelData());

  if (!input || !output) {
    OFX::Log::error(true, "[FadedBalancerUnifiedProcessor] processImagesMetal: NULL pixel data pointers - input=%p, output=%p", input, output);
    OFX::throwSuiteStatusException(kOfxStatFailed);
  }

  // _pMetalCmdQ is set via setGPURenderArgs() in the base ImageProcessor class
  void* metalCmdQueue = _pMetalCmdQ;
  if (!metalCmdQueue) {
    OFX::Log::error(true, "[FadedBalancerUnifiedProcessor] processImagesMetal: NULL Metal command queue");
    OFX::throwSuiteStatusException(kOfxStatFailed);
  }

  OFX::Log::print("[FadedBalancerUnifiedProcessor] processImagesMetal: Calling Metal kernel with queue=%p, input=%p, output=%p",
                  metalCmdQueue, input, output);

  const bool completed = RunMetalKernel(
      metalCmdQueue, width, height, _fadeCorrection, _rangeRecoveryMode,
      _rangeRecoveryReference, _rangeRecoveryDarkR, _rangeRecoveryDarkG,
      _rangeRecoveryDarkB, _rangeRecoveryBrightR, _rangeRecoveryBrightG,
      _rangeRecoveryBrightB, _rangeRecoveryStrength, _rangeRecoveryMaxGain,
      _globalOffset,
      _globalShadows, _globalMidtones, _globalHighlights, _redOffset,
      _redShadows, _redMidtones, _redHighlights, _greenOffset, _greenShadows,
      _greenMidtones, _greenHighlights, _blueOffset, _blueShadows,
      _blueMidtones, _blueHighlights, _preset, _preserveLuminance,
      _redOutGreenIn, _redOutBlueIn, _greenOutRedIn, _greenOutBlueIn,
      _blueOutRedIn, _blueOutGreenIn, _redDarkenWith, _redLightenWith,
      _greenDarkenWith, _greenLightenWith, _blueDarkenWith, _blueLightenWith,
      _mixingShadowsStrength, _mixingHighlightsStrength, _donorLuminanceAdjust,
      _copyRedSource, _copyGreenSource, _copyBlueSource, _channelRemovalMode,
      _channelIsolation, _outputToCineon, _gain, input, output);

  if (!completed) {
    OFX::Log::error(true, "[FadedBalancerUnifiedProcessor] processImagesMetal: Metal kernel failed");
    OFX::throwSuiteStatusException(kOfxStatFailed);
  }

  OFX::Log::print("[FadedBalancerUnifiedProcessor] processImagesMetal: Metal kernel completed");
}
#endif

////////////////////////////////////////////////////////////////////////////////
// CPU FALLBACK PROCESSING
////////////////////////////////////////////////////////////////////////////////

// CPU fallback. These helpers mirror the CUDA, Metal, and OpenCL kernels.
float FadedBalancerUnifiedProcessor::safeSignedPow(float value, float exponent) {
  if (!std::isfinite(value) || !std::isfinite(exponent) ||
      std::abs(exponent - 1.0f) <= 1e-7f)
    return value;
  float magnitude = std::pow(std::abs(value), exponent);
  if (!std::isfinite(magnitude))
    return value;
  return value < 0.0f ? -magnitude : magnitude;
}

float FadedBalancerUnifiedProcessor::recoveryChannelValue(
    float r, float g, float b, int channel) const {
  return channel == 0 ? r : (channel == 1 ? g : b);
}

float FadedBalancerUnifiedProcessor::recoveryReferenceValue(
    float r, float g, float b, int channel) const {
  int explicitChannel = _rangeRecoveryReference - 1;
  if (explicitChannel >= 0 && explicitChannel <= 2 &&
      explicitChannel != channel)
    return recoveryChannelValue(r, g, b, explicitChannel);
  if (channel == 0) return 0.5f * (g + b);
  if (channel == 1) return 0.5f * (r + b);
  return 0.5f * (r + g);
}

int FadedBalancerUnifiedProcessor::recoveryTargetChannel(bool brightReady) const {
  if (_rangeRecoveryMode >= 2 && _rangeRecoveryMode <= 4)
    return _rangeRecoveryMode - 2;
  if (_rangeRecoveryMode != 1)
    return -1;

  float scores[3] = {0.0f, 0.0f, 0.0f};
  const float dark[3] = {
      _rangeRecoveryDarkR, _rangeRecoveryDarkG, _rangeRecoveryDarkB};
  const float bright[3] = {
      _rangeRecoveryBrightR, _rangeRecoveryBrightG, _rangeRecoveryBrightB};

  for (int channel = 0; channel < 3; ++channel) {
    int peerA = channel == 0 ? 1 : 0;
    int peerB = channel == 2 ? 1 : 2;
    if (channel == 1) peerB = 2;
    if (!brightReady) {
      float peerMin = std::min(dark[peerA], dark[peerB]);
      float peerMax = std::max(dark[peerA], dark[peerB]);
      scores[channel] = std::max(0.0f,
          std::max(peerMin - dark[channel], dark[channel] - peerMax));
      continue;
    }
    float span[3] = {bright[0] - dark[0], bright[1] - dark[1],
                     bright[2] - dark[2]};
    float referenceSpan = recoveryReferenceValue(
        bright[0], bright[1], bright[2], channel) -
        recoveryReferenceValue(dark[0], dark[1], dark[2], channel);
    if (span[channel] <= 1e-6f || referenceSpan <= 1e-6f)
      continue;
    float spanMargin = (std::min(span[peerA], span[peerB]) - span[channel]) /
                       referenceSpan;
    float darkMargin = (std::min(dark[peerA], dark[peerB]) - dark[channel]) /
                       referenceSpan;
    float brightMargin =
        (std::min(bright[peerA], bright[peerB]) - bright[channel]) /
        referenceSpan;
    scores[channel] = std::max(0.0f,
        std::max(spanMargin, std::min(darkMargin, brightMargin)));
  }

  const float threshold = 0.02f;
  const float margin = 1e-6f;
  for (int channel = 0; channel < 3; ++channel) {
    if (scores[channel] > threshold &&
        scores[channel] > scores[(channel + 1) % 3] + margin &&
        scores[channel] > scores[(channel + 2) % 3] + margin)
      return channel;
  }
  return -1;
}

void FadedBalancerUnifiedProcessor::applyRangeRecovery(
    float &r, float &g, float &b) const {
  if (_rangeRecoveryMode == 0 || _rangeRecoveryStrength <= 0.0f ||
      !std::isfinite(_rangeRecoveryStrength) ||
      !std::isfinite(_rangeRecoveryMaxGain))
    return;
  const float dark[3] = {
      _rangeRecoveryDarkR, _rangeRecoveryDarkG, _rangeRecoveryDarkB};
  const float bright[3] = {
      _rangeRecoveryBrightR, _rangeRecoveryBrightG, _rangeRecoveryBrightB};
  for (int i = 0; i < 3; ++i) {
    if (!std::isfinite(dark[i]) || !std::isfinite(bright[i])) return;
  }
  float darkDistance = std::max(std::abs(dark[0]),
      std::max(std::abs(dark[1]), std::abs(dark[2])));
  if (darkDistance <= 1e-6f) return;
  float brightDistance = std::max(std::abs(bright[0] - 1.0f),
      std::max(std::abs(bright[1] - 1.0f), std::abs(bright[2] - 1.0f)));
  bool brightReady = brightDistance > 1e-6f;
  if (brightReady && (bright[0] <= dark[0] + 1e-6f ||
      bright[1] <= dark[1] + 1e-6f || bright[2] <= dark[2] + 1e-6f))
    return;

  int channel = recoveryTargetChannel(brightReady);
  if (channel < 0) return;
  float input = recoveryChannelValue(r, g, b, channel);
  float targetBlack = dark[channel];
  float referenceBlack = recoveryReferenceValue(
      dark[0], dark[1], dark[2], channel);
  float darkOffset = referenceBlack - targetBlack;
  float mapped = input + darkOffset;
  if (brightReady) {
    float targetWhite = bright[channel];
    float referenceWhite = recoveryReferenceValue(
        bright[0], bright[1], bright[2], channel);
    float targetSpan = targetWhite + darkOffset - referenceBlack;
    float referenceSpan = referenceWhite - referenceBlack;
    if (targetSpan <= 1e-6f || referenceSpan <= 1e-6f) return;
    float rawGain = referenceSpan / targetSpan;
    if (!std::isfinite(rawGain) || rawGain <= 0.0f) return;
    float gain = std::min(rawGain,
        std::max(1.0f, std::min(_rangeRecoveryMaxGain, 8.0f)));
    mapped = referenceBlack + (mapped - referenceBlack) * gain;
  }
  float strength = std::max(0.0f, std::min(_rangeRecoveryStrength, 1.0f));
  float output = input + strength * (mapped - input);
  if (!std::isfinite(output) && std::isfinite(input)) return;
  if (channel == 0) r = output;
  else if (channel == 1) g = output;
  else b = output;
}

void FadedBalancerUnifiedProcessor::applyLGGO(
    float &r, float &g, float &b, float offsetR, float offsetG, float offsetB,
    float shadowsR, float shadowsG, float shadowsB, float midtonesR,
    float midtonesG, float midtonesB, float highlightsR, float highlightsG,
    float highlightsB) {
  r += offsetR;
  g += offsetG;
  b += offsetB;
  r += shadowsR;
  g += shadowsG;
  b += shadowsB;
  r = safeSignedPow(r, 1.0f / midtonesR);
  g = safeSignedPow(g, 1.0f / midtonesG);
  b = safeSignedPow(b, 1.0f / midtonesB);
  r *= highlightsR;
  g *= highlightsG;
  b *= highlightsB;
}

void FadedBalancerUnifiedProcessor::applyFadeCorrection(float &r, float &g,
                                                     float &b,
                                                     float fadeCorrection) {
  if (fadeCorrection > 0.0f && std::isfinite(fadeCorrection)) {
    float amount = std::max(0.0f, std::min(fadeCorrection, 1.0f));
    float luma = r * 0.2126f + g * 0.7152f + b * 0.0722f;
    float boundedLuma = std::max(0.0f, std::min(luma, 1.0f));
    float boundedContrast = boundedLuma * boundedLuma *
                            (3.0f - 2.0f * boundedLuma);
    float finalLuma = luma + (boundedContrast - boundedLuma) * amount;

    float satScale = 1.0f + amount * amount;
    float newR = luma + (r - luma) * satScale;
    float newG = luma + (g - luma) * satScale;
    float newB = luma + (b - luma) * satScale;

    float newLuma = newR * 0.2126f + newG * 0.7152f + newB * 0.0722f;
    if (std::abs(newLuma) > 1e-9f) {
      float lumaScale = finalLuma / newLuma;
      r = newR * lumaScale;
      g = newG * lumaScale;
      b = newB * lumaScale;
    }
  }
}

float FadedBalancerUnifiedProcessor::diagnosticLogPreview(float value) {
  if (std::isnan(value) || value <= 0.0f) return 0.0f;
  if (std::isinf(value)) return 1.0f;
  return 1.0f - 1.0f / (1.0f + value);
}

float FadedBalancerUnifiedProcessor::mixingTonalMask(
    float r, float g, float b) const {
  float luma = r * 0.2126f + g * 0.7152f + b * 0.0722f;
  float bounded = std::max(0.0f, std::min(luma, 1.0f));
  float highlight = bounded * bounded;
  return std::max(0.0f, std::min(1.0f,
      (1.0f - highlight) * _mixingShadowsStrength +
      highlight * _mixingHighlightsStrength));
}


#ifdef WITH_OPENCL
FadedBalancerParams FadedBalancerUnifiedProcessor::makeOpenCLParams() const {
  FadedBalancerParams params{};
  params.rangeRecoveryMode = _rangeRecoveryMode;
  params.rangeRecoveryReference = _rangeRecoveryReference;
  params.rangeRecoveryDarkR = _rangeRecoveryDarkR;
  params.rangeRecoveryDarkG = _rangeRecoveryDarkG;
  params.rangeRecoveryDarkB = _rangeRecoveryDarkB;
  params.rangeRecoveryBrightR = _rangeRecoveryBrightR;
  params.rangeRecoveryBrightG = _rangeRecoveryBrightG;
  params.rangeRecoveryBrightB = _rangeRecoveryBrightB;
  params.rangeRecoveryStrength = _rangeRecoveryStrength;
  params.rangeRecoveryMaxGain = _rangeRecoveryMaxGain;
  params.fadeCorrection = _fadeCorrection;
  params.globalOffset = _globalOffset;
  params.globalShadows = _globalShadows;
  params.globalMidtones = _globalMidtones;
  params.globalHighlights = _globalHighlights;
  params.redOffset = _redOffset;
  params.redShadows = _redShadows;
  params.redMidtones = _redMidtones;
  params.redHighlights = _redHighlights;
  params.greenOffset = _greenOffset;
  params.greenShadows = _greenShadows;
  params.greenMidtones = _greenMidtones;
  params.greenHighlights = _greenHighlights;
  params.blueOffset = _blueOffset;
  params.blueShadows = _blueShadows;
  params.blueMidtones = _blueMidtones;
  params.blueHighlights = _blueHighlights;
  params.preset = _preset;
  params.preserveLuminance = _preserveLuminance ? 1 : 0;
  params.redOutGreenIn = _redOutGreenIn;
  params.redOutBlueIn = _redOutBlueIn;
  params.greenOutRedIn = _greenOutRedIn;
  params.greenOutBlueIn = _greenOutBlueIn;
  params.blueOutRedIn = _blueOutRedIn;
  params.blueOutGreenIn = _blueOutGreenIn;
  params.redDarkenWith = _redDarkenWith;
  params.redLightenWith = _redLightenWith;
  params.greenDarkenWith = _greenDarkenWith;
  params.greenLightenWith = _greenLightenWith;
  params.blueDarkenWith = _blueDarkenWith;
  params.blueLightenWith = _blueLightenWith;
  params.copyRedSource = _copyRedSource;
  params.copyGreenSource = _copyGreenSource;
  params.copyBlueSource = _copyBlueSource;
  params.channelRemovalMode = _channelRemovalMode;
  params.channelIsolation = _channelIsolation;
  params.mixingShadowsStrength = _mixingShadowsStrength;
  params.mixingHighlightsStrength = _mixingHighlightsStrength;
  params.donorLuminanceAdjust = _donorLuminanceAdjust;
  params.outputToCineon = _outputToCineon ? 1 : 0;
  params.gain = 1.0f;
  return params;
}

void FadedBalancerUnifiedProcessor::processImagesOpenCL() {
  OFX::Log::print("[FadedBalancerUnifiedProcessor] processImagesOpenCL: Starting OpenCL render");

  if (!_srcImg || !_dstImg) {
    OFX::Log::error(true, "[FadedBalancerUnifiedProcessor] processImagesOpenCL: NULL image pointers - srcImg=%p, dstImg=%p", _srcImg, _dstImg);
    OFX::throwSuiteStatusException(kOfxStatFailed);
  }

  cl_command_queue queue = static_cast<cl_command_queue>(_pOpenCLCmdQ);
  if (!queue) {
    OFX::Log::error(true, "[FadedBalancerUnifiedProcessor] processImagesOpenCL: NULL OpenCL command queue");
    OFX::throwSuiteStatusException(kOfxStatFailed);
  }

  cl_context context = nullptr;
  cl_device_id device = nullptr;
  cl_int err = clGetCommandQueueInfo(queue, CL_QUEUE_CONTEXT, sizeof(context), &context, nullptr);
  err |= clGetCommandQueueInfo(queue, CL_QUEUE_DEVICE, sizeof(device), &device, nullptr);
  if (err != CL_SUCCESS || !context || !device) {
    OFX::Log::error(true, "[FadedBalancerUnifiedProcessor] processImagesOpenCL: Failed to query queue context/device: %s",
                    getOpenCLErrorString(err));
    OFX::throwSuiteStatusException(kOfxStatFailed);
  }

  cl_kernel kernel = getKernelForQueue(queue);
  if (!kernel) {
    OFX::Log::error(true, "[FadedBalancerUnifiedProcessor] processImagesOpenCL: Failed to get OpenCL kernel for host queue");
    OFX::throwSuiteStatusException(kOfxStatFailed);
  }

  const OfxRectI &bounds = _srcImg->getBounds();
  const int width = bounds.x2 - bounds.x1;
  const int height = bounds.y2 - bounds.y1;

  cl_mem input = static_cast<cl_mem>(_srcImg->getPixelData());
  cl_mem output = static_cast<cl_mem>(_dstImg->getPixelData());

  if (!input || !output) {
    OFX::Log::error(true, "[FadedBalancerUnifiedProcessor] processImagesOpenCL: NULL OpenCL buffers - input=%p, output=%p", input, output);
    OFX::throwSuiteStatusException(kOfxStatFailed);
  }

  FadedBalancerParams params = makeOpenCLParams();

  cl_mem paramsBuffer = clCreateBuffer(context, CL_MEM_READ_ONLY | CL_MEM_COPY_HOST_PTR,
                                       sizeof(FadedBalancerParams), &params, &err);
  if (err != CL_SUCCESS) {
    OFX::Log::error(true, "[FadedBalancerUnifiedProcessor] processImagesOpenCL: Failed to create params buffer: %s",
                    getOpenCLErrorString(err));
    clReleaseKernel(kernel);
    OFX::throwSuiteStatusException(kOfxStatFailed);
  }

  err = clSetKernelArg(kernel, 0, sizeof(cl_mem), &input);
  err |= clSetKernelArg(kernel, 1, sizeof(cl_mem), &output);
  err |= clSetKernelArg(kernel, 2, sizeof(cl_int), &width);
  err |= clSetKernelArg(kernel, 3, sizeof(cl_int), &height);
  err |= clSetKernelArg(kernel, 4, sizeof(cl_mem), &paramsBuffer);
  if (err != CL_SUCCESS) {
    OFX::Log::error(true, "[FadedBalancerUnifiedProcessor] processImagesOpenCL: Failed to set kernel arguments: %s",
                    getOpenCLErrorString(err));
    clReleaseMemObject(paramsBuffer);
    clReleaseKernel(kernel);
    OFX::throwSuiteStatusException(kOfxStatFailed);
  }

  size_t globalWorkSize[2] = { static_cast<size_t>(width), static_cast<size_t>(height) };
  err = clEnqueueNDRangeKernel(queue, kernel, 2, nullptr, globalWorkSize, nullptr, 0, nullptr, nullptr);
  if (err != CL_SUCCESS) {
    OFX::Log::error(true, "[FadedBalancerUnifiedProcessor] processImagesOpenCL: Failed to enqueue kernel: %s",
                    getOpenCLErrorString(err));
    clReleaseMemObject(paramsBuffer);
    clReleaseKernel(kernel);
    OFX::throwSuiteStatusException(kOfxStatFailed);
  }

  err = clFinish(queue);
  if (err != CL_SUCCESS) {
    OFX::Log::error(true, "[FadedBalancerUnifiedProcessor] processImagesOpenCL: clFinish failed: %s",
                    getOpenCLErrorString(err));
    clReleaseMemObject(paramsBuffer);
    clReleaseKernel(kernel);
    OFX::throwSuiteStatusException(kOfxStatFailed);
  }

  clReleaseMemObject(paramsBuffer);
  clReleaseKernel(kernel);
  OFX::Log::print("[FadedBalancerUnifiedProcessor] processImagesOpenCL: OpenCL render complete");
}

HostMemoryGPUResult FadedBalancerUnifiedProcessor::processHostMemoryOpenCL() {
  if (!validateHostMemoryWindow(_srcImg, _dstImg, _renderWindow)) {
    OFX::Log::error(true,
                    "[GPUBridge][OpenCL] Requires non-empty matching byte, short, or float RGB/RGBA CPU images");
    return HostMemoryGPUResult::Failed;
  }

  cl_context context = nullptr;
  cl_device_id device = nullptr;
  if (!getSelfManagedOpenCLContext(context, device)) {
    OFX::Log::print("[GPUBridge][OpenCL] No OpenCL GPU device is available");
    return HostMemoryGPUResult::Unavailable;
  }

  const int width = _renderWindow.x2 - _renderWindow.x1;
  const int height = _renderWindow.y2 - _renderWindow.y1;
  std::vector<float> hostInput;
  std::vector<float> hostOutput;
  if (!packHostImageWindow(_srcImg, _renderWindow, hostInput)) {
    OFX::Log::error(true, "[GPUBridge][OpenCL] Failed to pack the host source window");
    return HostMemoryGPUResult::Failed;
  }
  hostOutput.resize(hostInput.size());
  const size_t bytes = hostInput.size() * sizeof(float);

  cl_int err = CL_SUCCESS;
  cl_command_queue queue = clCreateCommandQueue(context, device, 0, &err);
  cl_kernel kernel = nullptr;
  cl_mem input = nullptr;
  cl_mem output = nullptr;
  cl_mem paramsBuffer = nullptr;
  auto cleanup = [&]() {
    if (paramsBuffer)
      clReleaseMemObject(paramsBuffer);
    if (output)
      clReleaseMemObject(output);
    if (input)
      clReleaseMemObject(input);
    if (kernel)
      clReleaseKernel(kernel);
    if (queue)
      clReleaseCommandQueue(queue);
  };
  auto fail = [&](const char *stage, cl_int error) {
    OFX::Log::error(true, "[GPUBridge][OpenCL] %s failed: %s", stage,
                    getOpenCLErrorString(error));
    cleanup();
    return HostMemoryGPUResult::Failed;
  };

  const auto started = std::chrono::steady_clock::now();
  if (err != CL_SUCCESS || !queue)
    return fail("clCreateCommandQueue", err);
  kernel = getKernelForQueue(queue);
  if (!kernel)
    return fail("kernel creation", CL_INVALID_KERNEL);
  input = clCreateBuffer(context, CL_MEM_READ_ONLY | CL_MEM_COPY_HOST_PTR,
                         bytes, hostInput.data(), &err);
  if (err != CL_SUCCESS || !input)
    return fail("input buffer creation", err);
  output = clCreateBuffer(context, CL_MEM_WRITE_ONLY, bytes, nullptr, &err);
  if (err != CL_SUCCESS || !output)
    return fail("output buffer creation", err);
  FadedBalancerParams params = makeOpenCLParams();
  paramsBuffer = clCreateBuffer(
      context, CL_MEM_READ_ONLY | CL_MEM_COPY_HOST_PTR,
      sizeof(FadedBalancerParams), &params, &err);
  if (err != CL_SUCCESS || !paramsBuffer)
    return fail("parameter buffer creation", err);

  if ((err = clSetKernelArg(kernel, 0, sizeof(input), &input)) != CL_SUCCESS ||
      (err = clSetKernelArg(kernel, 1, sizeof(output), &output)) != CL_SUCCESS ||
      (err = clSetKernelArg(kernel, 2, sizeof(width), &width)) != CL_SUCCESS ||
      (err = clSetKernelArg(kernel, 3, sizeof(height), &height)) != CL_SUCCESS ||
      (err = clSetKernelArg(kernel, 4, sizeof(paramsBuffer), &paramsBuffer)) !=
          CL_SUCCESS)
    return fail("kernel argument setup", err);

  const size_t workSize[2] = {static_cast<size_t>(width),
                              static_cast<size_t>(height)};
  err = clEnqueueNDRangeKernel(queue, kernel, 2, nullptr, workSize, nullptr, 0,
                               nullptr, nullptr);
  if (err != CL_SUCCESS)
    return fail("kernel enqueue", err);
  err = clEnqueueReadBuffer(queue, output, CL_TRUE, 0, bytes,
                            hostOutput.data(), 0, nullptr, nullptr);
  if (err != CL_SUCCESS)
    return fail("device-to-host copy", err);

  cleanup();
  if (!unpackHostImageWindow(_dstImg, _renderWindow, hostOutput)) {
    OFX::Log::error(true,
                    "[GPUBridge][OpenCL] Failed to unpack the host destination window");
    return HostMemoryGPUResult::Failed;
  }
  const double milliseconds = std::chrono::duration<double, std::milli>(
                                  std::chrono::steady_clock::now() - started)
                                  .count();
  OFX::Log::print(
      "[GPUBridge][OpenCL] COMPLETED %dx%d host-memory render in %.3f ms",
      width, height, milliseconds);
  return HostMemoryGPUResult::Succeeded;
}

#endif

void FadedBalancerUnifiedProcessor::multiThreadProcessImages(
    OfxRectI p_ProcWindow) {
  // CPU-only implementation. GPU paths are handled by ImageProcessor::process()
  // based on the host-provided GPU render flags and buffers.
  OFX::Log::print("[FadedBalancerUnifiedProcessor] multiThreadProcessImages: CPU fallback active for window (%d,%d)->(%d,%d)",
                  p_ProcWindow.x1, p_ProcWindow.y1, p_ProcWindow.x2, p_ProcWindow.y2);

  OFX::BitDepthEnum srcBitDepth = _srcImg->getPixelDepth();
  OFX::BitDepthEnum dstBitDepth = _dstImg->getPixelDepth();
  OFX::PixelComponentEnum srcComponents = _srcImg->getPixelComponents();
  OFX::PixelComponentEnum dstComponents = _dstImg->getPixelComponents();
  if (srcBitDepth != dstBitDepth ||
      (srcBitDepth != OFX::eBitDepthUByte &&
       srcBitDepth != OFX::eBitDepthUShort &&
       srcBitDepth != OFX::eBitDepthFloat) ||
      srcComponents != dstComponents ||
      (srcComponents != OFX::ePixelComponentRGB &&
       srcComponents != OFX::ePixelComponentRGBA)) {
    OFX::Log::error(true, "[FadedBalancerUnifiedProcessor] CPU render requires matching byte, short, or float RGB/RGBA images (source depth=%d, destination depth=%d, source components=%d, destination components=%d)",
                    (int)srcBitDepth, (int)dstBitDepth,
                    (int)srcComponents, (int)dstComponents);
    OFX::throwSuiteStatusException(kOfxStatErrUnsupported);
  }

  for (int y = p_ProcWindow.y1; y < p_ProcWindow.y2; ++y) {
    if (_effect.abort())
      break;

    for (int x = p_ProcWindow.x1; x < p_ProcWindow.x2; ++x) {
      void *srcPixPtr = _srcImg ? _srcImg->getPixelAddress(x, y) : nullptr;
      void *dstPixPtr = _dstImg->getPixelAddress(x, y);

      if (srcPixPtr && dstPixPtr) {
        float r, g, b, a;
        float sourceRGBA[4];
        if (!readHostPixelAsFloat(srcPixPtr, srcBitDepth, srcComponents,
                                  sourceRGBA))
          OFX::throwSuiteStatusException(kOfxStatErrUnsupported);
        r = sourceRGBA[0];
        g = sourceRGBA[1];
        b = sourceRGBA[2];
        a = sourceRGBA[3];

        // Stage 0: progressive two-point recovery in the input domain.
        applyRangeRecovery(r, g, b);

        // Step 1: Global LGGO
        applyLGGO(r, g, b, _globalOffset, _globalOffset, _globalOffset,
                  _globalShadows, _globalShadows, _globalShadows,
                  _globalMidtones, _globalMidtones, _globalMidtones,
                  _globalHighlights, _globalHighlights, _globalHighlights);

        // Step 2: Fade correction
        applyFadeCorrection(r, g, b, _fadeCorrection);

        // Preserve Luminance is scoped to the per-channel stage only.
        float preChannelLuma = r * 0.2126f + g * 0.7152f + b * 0.0722f;

        // Step 3: Per-channel LGGO
        applyLGGO(r, g, b, _redOffset, _greenOffset, _blueOffset,
                  _redShadows, _greenShadows, _blueShadows,
                  _redMidtones, _greenMidtones, _blueMidtones,
                  _redHighlights, _greenHighlights, _blueHighlights);

        // Step 4: Luminance preservation (optional)
        if (_preserveLuminance) {
          float luma = r * 0.2126f + g * 0.7152f + b * 0.0722f;
          if (std::abs(luma) > 1e-9f) {
            float scale = preChannelLuma / luma;
            r *= scale;
            g *= scale;
            b *= scale;
          }
        }

        // One bounded tonal mask drives both matrix and min/max mixing.
        float mixingMask = mixingTonalMask(r, g, b);

        // Step 5: Channel Mixer. Donor luminance and tonal targeting apply to
        // matrix mixing as well as to the min/max operations below.
        {
          float newR = r + (g * _redOutGreenIn + b * _redOutBlueIn) *
                             _donorLuminanceAdjust;
          float newG = g + (r * _greenOutRedIn + b * _greenOutBlueIn) *
                             _donorLuminanceAdjust;
          float newB = b + (r * _blueOutRedIn + g * _blueOutGreenIn) *
                             _donorLuminanceAdjust;
          r += (newR - r) * mixingMask;
          g += (newG - g) * mixingMask;
          b += (newB - b) * mixingMask;
        }
        // Step 6: Enhanced Mixing
        {
          mixingMask = mixingTonalMask(r, g, b);
          float origR = r;
          float origG = g;
          float origB = b;

          float mixR = r;
          float mixG = g;
          float mixB = b;

          float donorR = r * _donorLuminanceAdjust;
          float donorG = g * _donorLuminanceAdjust;
          float donorB = b * _donorLuminanceAdjust;

          if (_redDarkenWith == 1)
            mixR = std::min(mixR, donorG);
          else if (_redDarkenWith == 2)
            mixR = std::min(mixR, donorB);
          if (_redLightenWith == 1)
            mixR = std::max(mixR, donorG);
          else if (_redLightenWith == 2)
            mixR = std::max(mixR, donorB);

          if (_greenDarkenWith == 1)
            mixG = std::min(mixG, donorR);
          else if (_greenDarkenWith == 2)
            mixG = std::min(mixG, donorB);
          if (_greenLightenWith == 1)
            mixG = std::max(mixG, donorR);
          else if (_greenLightenWith == 2)
            mixG = std::max(mixG, donorB);

          if (_blueDarkenWith == 1)
            mixB = std::min(mixB, donorR);
          else if (_blueDarkenWith == 2)
            mixB = std::min(mixB, donorG);
          if (_blueLightenWith == 1)
            mixB = std::max(mixB, donorR);
          else if (_blueLightenWith == 2)
            mixB = std::max(mixB, donorG);

          r = origR * (1.0f - mixingMask) + mixR * mixingMask;
          g = origG * (1.0f - mixingMask) + mixG * mixingMask;
          b = origB * (1.0f - mixingMask) + mixB * mixingMask;
        }

        // Step 7: Channel Replacement
        float replacementR = r;
        float replacementG = g;
        float replacementB = b;
        if (_copyRedSource == 1) replacementR = g;
        else if (_copyRedSource == 2) replacementR = b;
        if (_copyGreenSource == 1) replacementG = r;
        else if (_copyGreenSource == 2) replacementG = b;
        if (_copyBlueSource == 1) replacementB = r;
        else if (_copyBlueSource == 2) replacementB = g;
        r = replacementR;
        g = replacementG;
        b = replacementB;

        // Step 8: Channel Removal
        if (_channelRemovalMode == 1 || _channelRemovalMode == 4)
          r = 0.0f;
        if (_channelRemovalMode == 2 || _channelRemovalMode == 4)
          g = 0.0f;
        if (_channelRemovalMode == 3 || _channelRemovalMode == 4)
          b = 0.0f;

        // Step 9: Channel Isolation
        if (_channelIsolation == 1) {
          g = b = r;
        } else if (_channelIsolation == 2) {
          r = b = g;
        } else if (_channelIsolation == 3) {
          r = g = b;
        }

        // Step 10: diagnostic display compression (legacy parameter ID kept).
        if (_outputToCineon) {
          r = diagnosticLogPreview(r);
          g = diagnosticLogPreview(g);
          b = diagnosticLogPreview(b);
        }

        const float destinationRGBA[4] = {r, g, b, a};
        if (!writeHostPixelFromFloat(dstPixPtr, dstBitDepth, dstComponents,
                                     destinationRGBA))
          OFX::throwSuiteStatusException(kOfxStatErrUnsupported);
      } else if (dstPixPtr) {
        const float zero[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        writeHostPixelFromFloat(dstPixPtr, dstBitDepth, dstComponents, zero);
      }
    }
  }

  OFX::Log::print("[FadedBalancerUnifiedProcessor] multiThreadProcessImages: CPU fallback completed");
}

void FadedBalancerUnifiedProcessor::setSrcImg(OFX::Image *p_SrcImg) {
  _srcImg = p_SrcImg;
}

void FadedBalancerUnifiedProcessor::setFilmParams(
    float fadeCorrection, int rangeRecoveryMode, int rangeRecoveryReference,
    float rangeRecoveryDarkR, float rangeRecoveryDarkG,
    float rangeRecoveryDarkB, float rangeRecoveryBrightR,
    float rangeRecoveryBrightG, float rangeRecoveryBrightB,
    float rangeRecoveryStrength, float rangeRecoveryMaxGain,
    float globalOffset, float globalShadows,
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
    bool outputToCineon, float gain) {
  _fadeCorrection = fadeCorrection;
  _rangeRecoveryMode = rangeRecoveryMode;
  _rangeRecoveryReference = rangeRecoveryReference;
  _rangeRecoveryDarkR = rangeRecoveryDarkR;
  _rangeRecoveryDarkG = rangeRecoveryDarkG;
  _rangeRecoveryDarkB = rangeRecoveryDarkB;
  _rangeRecoveryBrightR = rangeRecoveryBrightR;
  _rangeRecoveryBrightG = rangeRecoveryBrightG;
  _rangeRecoveryBrightB = rangeRecoveryBrightB;
  _rangeRecoveryStrength = rangeRecoveryStrength;
  _rangeRecoveryMaxGain = rangeRecoveryMaxGain;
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
  _gain = gain;
}

////////////////////////////////////////////////////////////////////////////////
// PLUGIN DEFINITION
////////////////////////////////////////////////////////////////////////////////

class FadedBalancerUnified : public OFX::ImageEffect {
public:
  explicit FadedBalancerUnified(OfxImageEffectHandle p_Handle);

  // OFX required virtual functions
  virtual void render(const OFX::RenderArguments &p_Args);
  virtual bool isIdentity(const OFX::IsIdentityArguments &p_Args, OFX::Clip *&identityClip, double &identityTime);
  virtual void changedParam(const OFX::InstanceChangedArgs &p_Args,
                            const std::string &p_ParamName);
  virtual void getClipPreferences(OFX::ClipPreferencesSetter &p_Args);
  virtual void beginSequenceRender(const OFX::BeginSequenceRenderArguments &p_Args);
  virtual void endSequenceRender(const OFX::EndSequenceRenderArguments &p_Args);
  virtual void purgeCaches();

private:
  struct FrameAnalysisResult {
    bool detected = false;
    int targetChannel = -1;
    double dark[3] = {0.0, 0.0, 0.0};
    double bright[3] = {1.0, 1.0, 1.0};
    double severity = 0.0;
    double confidence = 0.0;
    size_t acceptedSamples = 0;
    std::string message;
  };

  OFX::ChoiceParam *_rangeRecoveryMode, *_rangeRecoveryReference;
  OFX::RGBParam *_rangeRecoveryDark, *_rangeRecoveryBright;
  OFX::DoubleParam *_rangeRecoveryStrength, *_rangeRecoveryMaxGain;
  OFX::PushButtonParam *_analyzeFrame;
  OFX::StringParam *_analysisStatus;
  OFX::DoubleParam *_fadeCorrection;
  OFX::DoubleParam *_globalOffset, *_globalShadows, *_globalMidtones,
      *_globalHighlights;
  OFX::DoubleParam *_redOffset, *_redShadows, *_redMidtones, *_redHighlights;
  OFX::DoubleParam *_greenOffset, *_greenShadows, *_greenMidtones,
      *_greenHighlights;
  OFX::DoubleParam *_blueOffset, *_blueShadows, *_blueMidtones,
      *_blueHighlights;
  OFX::BooleanParam *_preserveLuminance;

  // New params
  OFX::DoubleParam *_redOutGreenIn, *_redOutBlueIn, *_greenOutRedIn;
  OFX::DoubleParam *_greenOutBlueIn, *_blueOutRedIn, *_blueOutGreenIn;
  OFX::ChoiceParam *_redDarkenWith, *_redLightenWith, *_greenDarkenWith,
      *_greenLightenWith;
  OFX::ChoiceParam *_blueDarkenWith, *_blueLightenWith;
  OFX::DoubleParam *_mixingShadowsStrength, *_mixingHighlightsStrength,
      *_donorLuminanceAdjust;
  OFX::ChoiceParam *_copyRedSource, *_copyGreenSource, *_copyBlueSource;
  OFX::ChoiceParam *_channelRemovalMode;
  OFX::ChoiceParam *_channelIsolation;
  OFX::BooleanParam *_outputToCineon;
  OFX::BooleanParam *_presetTonalOnly;

  // Template management parameters
  OFX::StringParam *_saveTemplateName;
  OFX::PushButtonParam *_saveTemplate;
  OFX::ChoiceParam *_presetMode;

  // Template state
  int _lastPresetIndex;
  bool _isApplyingTemplate;
  bool _isAnalyzingFrame;

  OFX::Clip *_srcClip;
  OFX::Clip *_dstClip;

  // Helper methods
  void collectAllParameters(TemplateData& templateData, double time);
  void applyTemplate(const TemplateData& templateData, double time);
  void updatePresetDropdown();
  void applyBuiltInPreset(int presetIndex, double time);
  FrameAnalysisResult analyzeCurrentFrame(double time);
  void applyCurrentFrameAnalysis(double time);
};

using namespace OFX;

namespace {
  bool usesCompatibilityLayout();

  // Rotating About message: one per instance (Peruvian / Arequipeño / Event Horizon / Org XIII / Luis Miguel)
  const char* aboutMessageForInstance(OfxImageEffectHandle handle) {
    static const char* const messages[] = {
      "Ceviche.",
      "Lomo saltado.",
      "Rocoto relleno.",
      "Chupe de camarones.",
      "Adobo arequipeño.",
      "Ocopa.",
      "Liberate tutame ex inferis.",
      "Where we're going we don't need eyes to see.",
      "Hell is just a word. The reality is much worse.",
      "Got it memorized?",
      "My summer vacation is over.",
      "The Keyblade chose you.",
      "La Incondicional.",
      "Ahora Te Puedes Marchar.",
      "No Sé Tú.",
      "Será Que No Me Amas.",
      "Hasta Que Me Olvides.",
      "Por Debajo de la Mesa.",
    };
    const int n = static_cast<int>(sizeof(messages) / sizeof(messages[0]));
    size_t h = reinterpret_cast<size_t>(handle);
    return messages[static_cast<int>(h % n)];
  }
}

FadedBalancerUnified::FadedBalancerUnified(OfxImageEffectHandle p_Handle)
    : ImageEffect(p_Handle) {
  // Ensure logging is initialized (may have been initialized in getPluginIDs or load)
  if (!OFX::Log::isOpen()) {
    configureLogFile();
    OFX::Log::open();
  }

  OFX::Log::print("[FadedBalancerUnified] Constructor - Plugin instance construction started");
  OFX::Log::print("[FadedBalancerUnified] Constructor - Fetching clips...");

  _srcClip = fetchClip(kOfxImageEffectSimpleSourceClipName);
  _dstClip = fetchClip(kOfxImageEffectOutputClipName);

  if (_srcClip && _dstClip) {
    OFX::Log::print("[FadedBalancerUnified] Constructor - Clips fetched successfully");
  } else {
    OFX::Log::error(true, "[FadedBalancerUnified] Constructor - Failed to fetch clips");
  }

  OFX::Log::print("[FadedBalancerUnified] Constructor - Fetching parameters...");

  _rangeRecoveryMode = fetchChoiceParam("rangeRecoveryMode");
  _rangeRecoveryReference = fetchChoiceParam("rangeRecoveryReference");
  _rangeRecoveryDark = fetchRGBParam("rangeRecoveryDark");
  _rangeRecoveryBright = fetchRGBParam("rangeRecoveryBright");
  _rangeRecoveryStrength = fetchDoubleParam("rangeRecoveryStrength");
  _rangeRecoveryMaxGain = fetchDoubleParam("rangeRecoveryMaxGain");
  _analyzeFrame = fetchPushButtonParam("analyzeFrame");
  _analysisStatus = fetchStringParam("analysisStatus");
  _fadeCorrection = fetchDoubleParam("fadeCorrection");
  _globalOffset = fetchDoubleParam("globalOffset");
  _globalShadows = fetchDoubleParam("globalShadows");
  _globalMidtones = fetchDoubleParam("globalMidtones");
  _globalHighlights = fetchDoubleParam("globalHighlights");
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
  _preserveLuminance = fetchBooleanParam("preserveLuminance");

  _redOutGreenIn = fetchDoubleParam("redOutGreenIn");
  _redOutBlueIn = fetchDoubleParam("redOutBlueIn");
  _greenOutRedIn = fetchDoubleParam("greenOutRedIn");
  _greenOutBlueIn = fetchDoubleParam("greenOutBlueIn");
  _blueOutRedIn = fetchDoubleParam("blueOutRedIn");
  _blueOutGreenIn = fetchDoubleParam("blueOutGreenIn");

  _redDarkenWith = fetchChoiceParam("redDarkenWith");
  _redLightenWith = fetchChoiceParam("redLightenWith");
  _greenDarkenWith = fetchChoiceParam("greenDarkenWith");
  _greenLightenWith = fetchChoiceParam("greenLightenWith");
  _blueDarkenWith = fetchChoiceParam("blueDarkenWith");
  _blueLightenWith = fetchChoiceParam("blueLightenWith");

  _mixingShadowsStrength = fetchDoubleParam("mixingShadowsStrength");
  _mixingHighlightsStrength = fetchDoubleParam("mixingHighlightsStrength");
  _donorLuminanceAdjust = fetchDoubleParam("donorLuminanceAdjust");

  _copyRedSource = fetchChoiceParam("copyRedSource");
  _copyGreenSource = fetchChoiceParam("copyGreenSource");
  _copyBlueSource = fetchChoiceParam("copyBlueSource");

  _channelRemovalMode = fetchChoiceParam("channelRemovalMode");
  _channelIsolation = fetchChoiceParam("channelIsolation");
  _outputToCineon = fetchBooleanParam("outputToCineon");
  _presetTonalOnly = fetchBooleanParam("presetTonalOnly");

  // Validate all REQUIRED parameters were fetched successfully (before trying optional ones)
  if (!_rangeRecoveryMode || !_rangeRecoveryReference || !_rangeRecoveryDark ||
      !_rangeRecoveryBright || !_rangeRecoveryStrength || !_rangeRecoveryMaxGain ||
      !_analyzeFrame || !_analysisStatus ||
      !_fadeCorrection || !_globalOffset || !_globalShadows || !_globalMidtones ||
      !_globalHighlights || !_redOffset || !_redShadows || !_redMidtones ||
      !_redHighlights || !_greenOffset || !_greenShadows || !_greenMidtones ||
      !_greenHighlights || !_blueOffset || !_blueShadows || !_blueMidtones ||
      !_blueHighlights || !_preserveLuminance || !_redDarkenWith || !_redLightenWith ||
      !_greenDarkenWith || !_greenLightenWith || !_blueDarkenWith || !_blueLightenWith ||
      !_mixingShadowsStrength || !_mixingHighlightsStrength || !_donorLuminanceAdjust ||
      !_copyRedSource || !_copyGreenSource || !_copyBlueSource || !_channelRemovalMode ||
      !_channelIsolation || !_outputToCineon || !_presetTonalOnly ||
      !_srcClip || !_dstClip) {
    OFX::Log::error(true, "[FadedBalancerUnified] Constructor: Failed to fetch one or more required parameters");
    throw std::runtime_error("Failed to fetch required plugin parameters");
  }

  OFX::Log::print("[FadedBalancerUnified] Constructor - All required parameters fetched successfully");

  // Template management parameters - these are OPTIONAL
  // Some hosts may not support string/push button params
  // IMPORTANT: Fetch these AFTER validating required params to avoid crashes
  try {
    _presetMode = fetchChoiceParam("presetMode");
    _saveTemplateName = fetchStringParam("saveTemplateName");
    _saveTemplate = fetchPushButtonParam("saveTemplate");

    if (_presetMode && _saveTemplateName && _saveTemplate) {
      OFX::Log::print("[FadedBalancerUnified] Constructor - Template management parameters available");
    } else {
      OFX::Log::print("[FadedBalancerUnified] Constructor - Some template parameters unavailable (expected for basic hosts)");
      // Set to NULL explicitly if fetch failed
      if (!_presetMode) _presetMode = nullptr;
      if (!_saveTemplateName) _saveTemplateName = nullptr;
      if (!_saveTemplate) _saveTemplate = nullptr;
    }
  } catch (const std::exception& e) {
    OFX::Log::print("[FadedBalancerUnified] Constructor - Exception fetching template parameters (expected for basic hosts): %s", e.what());
    _presetMode = nullptr;
    _saveTemplateName = nullptr;
    _saveTemplate = nullptr;
  }

  // Initialize template state
  _lastPresetIndex = 0;
  _isApplyingTemplate = false;
  _isAnalyzingFrame = false;
  OFX::Log::print("[FadedBalancerUnified] Constructor - Template state initialized");

  // Update preset dropdown with custom templates (only if template params are available)
  if (_presetMode && _saveTemplateName && _saveTemplate) {
    OFX::Log::print("[FadedBalancerUnified] Constructor - Template management parameters available, updating preset dropdown");
    try {
      updatePresetDropdown();
    } catch (const std::exception& e) {
      OFX::Log::print("[FadedBalancerUnified] Constructor - Exception in updatePresetDropdown (non-fatal): %s", e.what());
    }
  } else {
    OFX::Log::print("[FadedBalancerUnified] Constructor - Template management parameters not available (may be unsupported by host)");
  }

  // Set rotating About message (per instance)
  try {
    OFX::StringParam* aboutMsg = fetchStringParam("aboutMessage");
    if (aboutMsg) {
      aboutMsg->setValue(aboutMessageForInstance(getHandle()));
    }
  } catch (...) {}

  OFX::Log::print("[FadedBalancerUnified] Constructor - Plugin instance construction completed successfully");
}


void FadedBalancerUnified::collectAllParameters(TemplateData& templateData, double time) {
  OFX::Log::print("[FadedBalancerUnified] collectAllParameters: Starting parameter collection at time %f", time);
  double val;
  double recoveryR, recoveryG, recoveryB;
  _rangeRecoveryDark->getValueAtTime(time, recoveryR, recoveryG, recoveryB);
  templateData.doubleParams["rangeRecoveryDarkR"] = recoveryR;
  templateData.doubleParams["rangeRecoveryDarkG"] = recoveryG;
  templateData.doubleParams["rangeRecoveryDarkB"] = recoveryB;
  _rangeRecoveryBright->getValueAtTime(time, recoveryR, recoveryG, recoveryB);
  templateData.doubleParams["rangeRecoveryBrightR"] = recoveryR;
  templateData.doubleParams["rangeRecoveryBrightG"] = recoveryG;
  templateData.doubleParams["rangeRecoveryBrightB"] = recoveryB;
  _rangeRecoveryStrength->getValueAtTime(time, val);
  templateData.doubleParams["rangeRecoveryStrength"] = val;
  _rangeRecoveryMaxGain->getValueAtTime(time, val);
  templateData.doubleParams["rangeRecoveryMaxGain"] = val;
  _fadeCorrection->getValueAtTime(time, val);
  templateData.doubleParams["fadeCorrection"] = val;
  _globalOffset->getValueAtTime(time, val);
  templateData.doubleParams["globalOffset"] = val;
  _globalShadows->getValueAtTime(time, val);
  templateData.doubleParams["globalShadows"] = val;
  _globalMidtones->getValueAtTime(time, val);
  templateData.doubleParams["globalMidtones"] = val;
  _globalHighlights->getValueAtTime(time, val);
  templateData.doubleParams["globalHighlights"] = val;
  _redOffset->getValueAtTime(time, val);
  templateData.doubleParams["redOffset"] = val;
  _redShadows->getValueAtTime(time, val);
  templateData.doubleParams["redShadows"] = val;
  _redMidtones->getValueAtTime(time, val);
  templateData.doubleParams["redMidtones"] = val;
  _redHighlights->getValueAtTime(time, val);
  templateData.doubleParams["redHighlights"] = val;
  _greenOffset->getValueAtTime(time, val);
  templateData.doubleParams["greenOffset"] = val;
  _greenShadows->getValueAtTime(time, val);
  templateData.doubleParams["greenShadows"] = val;
  _greenMidtones->getValueAtTime(time, val);
  templateData.doubleParams["greenMidtones"] = val;
  _greenHighlights->getValueAtTime(time, val);
  templateData.doubleParams["greenHighlights"] = val;
  _blueOffset->getValueAtTime(time, val);
  templateData.doubleParams["blueOffset"] = val;
  _blueShadows->getValueAtTime(time, val);
  templateData.doubleParams["blueShadows"] = val;
  _blueMidtones->getValueAtTime(time, val);
  templateData.doubleParams["blueMidtones"] = val;
  _blueHighlights->getValueAtTime(time, val);
  templateData.doubleParams["blueHighlights"] = val;
  _redOutGreenIn->getValueAtTime(time, val);
  templateData.doubleParams["redOutGreenIn"] = val;
  _redOutBlueIn->getValueAtTime(time, val);
  templateData.doubleParams["redOutBlueIn"] = val;
  _greenOutRedIn->getValueAtTime(time, val);
  templateData.doubleParams["greenOutRedIn"] = val;
  _greenOutBlueIn->getValueAtTime(time, val);
  templateData.doubleParams["greenOutBlueIn"] = val;
  _blueOutRedIn->getValueAtTime(time, val);
  templateData.doubleParams["blueOutRedIn"] = val;
  _blueOutGreenIn->getValueAtTime(time, val);
  templateData.doubleParams["blueOutGreenIn"] = val;
  _mixingShadowsStrength->getValueAtTime(time, val);
  templateData.doubleParams["mixingShadowsStrength"] = val;
  _mixingHighlightsStrength->getValueAtTime(time, val);
  templateData.doubleParams["mixingHighlightsStrength"] = val;
  _donorLuminanceAdjust->getValueAtTime(time, val);
  templateData.doubleParams["donorLuminanceAdjust"] = val;

  int ival;
  _rangeRecoveryMode->getValueAtTime(time, ival);
  templateData.intParams["rangeRecoveryMode"] = ival;
  _rangeRecoveryReference->getValueAtTime(time, ival);
  templateData.intParams["rangeRecoveryReference"] = ival;
  _redDarkenWith->getValueAtTime(time, ival);
  templateData.intParams["redDarkenWith"] = ival;
  _redLightenWith->getValueAtTime(time, ival);
  templateData.intParams["redLightenWith"] = ival;
  _greenDarkenWith->getValueAtTime(time, ival);
  templateData.intParams["greenDarkenWith"] = ival;
  _greenLightenWith->getValueAtTime(time, ival);
  templateData.intParams["greenLightenWith"] = ival;
  _blueDarkenWith->getValueAtTime(time, ival);
  templateData.intParams["blueDarkenWith"] = ival;
  _blueLightenWith->getValueAtTime(time, ival);
  templateData.intParams["blueLightenWith"] = ival;
  _copyRedSource->getValueAtTime(time, ival);
  templateData.intParams["copyRedSource"] = ival;
  _copyGreenSource->getValueAtTime(time, ival);
  templateData.intParams["copyGreenSource"] = ival;
  _copyBlueSource->getValueAtTime(time, ival);
  templateData.intParams["copyBlueSource"] = ival;
  _channelRemovalMode->getValueAtTime(time, ival);
  templateData.intParams["channelRemovalMode"] = ival;
  _channelIsolation->getValueAtTime(time, ival);
  templateData.intParams["channelIsolation"] = ival;

  bool bval;
  _preserveLuminance->getValueAtTime(time, bval);
  templateData.boolParams["preserveLuminance"] = bval;
  _outputToCineon->getValueAtTime(time, bval);
  templateData.boolParams["outputToCineon"] = bval;
  _presetTonalOnly->getValueAtTime(time, bval);
  templateData.boolParams["presetTonalOnly"] = bval;

  OFX::Log::print("[FadedBalancerUnified] collectAllParameters: Collected %zu double, %zu int, %zu bool parameters",
                  templateData.doubleParams.size(), templateData.intParams.size(), templateData.boolParams.size());
}

void FadedBalancerUnified::applyTemplate(const TemplateData& templateData, double time) {
  OFX::Log::print("[FadedBalancerUnified] applyTemplate: Applying template '%s' at time %f", templateData.name.c_str(), time);
  _isApplyingTemplate = true;

  double recoveryDarkR = 0.0, recoveryDarkG = 0.0, recoveryDarkB = 0.0;
  double recoveryBrightR = 1.0, recoveryBrightG = 1.0, recoveryBrightB = 1.0;
  _rangeRecoveryDark->getValue(recoveryDarkR, recoveryDarkG, recoveryDarkB);
  _rangeRecoveryBright->getValue(recoveryBrightR, recoveryBrightG, recoveryBrightB);

  // Apply double parameters (use setValue to avoid creating keyframes)
  for (const auto& p : templateData.doubleParams) {
    if (p.first == "rangeRecoveryDarkR") recoveryDarkR = p.second;
    else if (p.first == "rangeRecoveryDarkG") recoveryDarkG = p.second;
    else if (p.first == "rangeRecoveryDarkB") recoveryDarkB = p.second;
    else if (p.first == "rangeRecoveryBrightR") recoveryBrightR = p.second;
    else if (p.first == "rangeRecoveryBrightG") recoveryBrightG = p.second;
    else if (p.first == "rangeRecoveryBrightB") recoveryBrightB = p.second;
    else if (p.first == "rangeRecoveryStrength") _rangeRecoveryStrength->setValue(p.second);
    else if (p.first == "rangeRecoveryMaxGain") _rangeRecoveryMaxGain->setValue(p.second);
    else if (p.first == "fadeCorrection") _fadeCorrection->setValue(p.second);
    else if (p.first == "globalOffset") _globalOffset->setValue(p.second);
    else if (p.first == "globalShadows") _globalShadows->setValue(p.second);
    else if (p.first == "globalMidtones") _globalMidtones->setValue(p.second);
    else if (p.first == "globalHighlights") _globalHighlights->setValue(p.second);
    else if (p.first == "redOffset") _redOffset->setValue(p.second);
    else if (p.first == "redShadows") _redShadows->setValue(p.second);
    else if (p.first == "redMidtones") _redMidtones->setValue(p.second);
    else if (p.first == "redHighlights") _redHighlights->setValue(p.second);
    else if (p.first == "greenOffset") _greenOffset->setValue(p.second);
    else if (p.first == "greenShadows") _greenShadows->setValue(p.second);
    else if (p.first == "greenMidtones") _greenMidtones->setValue(p.second);
    else if (p.first == "greenHighlights") _greenHighlights->setValue(p.second);
    else if (p.first == "blueOffset") _blueOffset->setValue(p.second);
    else if (p.first == "blueShadows") _blueShadows->setValue(p.second);
    else if (p.first == "blueMidtones") _blueMidtones->setValue(p.second);
    else if (p.first == "blueHighlights") _blueHighlights->setValue(p.second);
    else if (p.first == "redOutGreenIn") _redOutGreenIn->setValue(p.second);
    else if (p.first == "redOutBlueIn") _redOutBlueIn->setValue(p.second);
    else if (p.first == "greenOutRedIn") _greenOutRedIn->setValue(p.second);
    else if (p.first == "greenOutBlueIn") _greenOutBlueIn->setValue(p.second);
    else if (p.first == "blueOutRedIn") _blueOutRedIn->setValue(p.second);
    else if (p.first == "blueOutGreenIn") _blueOutGreenIn->setValue(p.second);
    else if (p.first == "mixingShadowsStrength") _mixingShadowsStrength->setValue(p.second);
    else if (p.first == "mixingHighlightsStrength") _mixingHighlightsStrength->setValue(p.second);
    else if (p.first == "donorLuminanceAdjust") _donorLuminanceAdjust->setValue(p.second);
  }
  _rangeRecoveryDark->setValue(recoveryDarkR, recoveryDarkG, recoveryDarkB);
  _rangeRecoveryBright->setValue(recoveryBrightR, recoveryBrightG, recoveryBrightB);

  // Apply int parameters (use setValue to avoid creating keyframes)
  for (const auto& p : templateData.intParams) {
    if (p.first == "rangeRecoveryMode") _rangeRecoveryMode->setValue(p.second);
    else if (p.first == "rangeRecoveryReference") _rangeRecoveryReference->setValue(p.second);
    else if (p.first == "redDarkenWith") _redDarkenWith->setValue(p.second);
    else if (p.first == "redLightenWith") _redLightenWith->setValue(p.second);
    else if (p.first == "greenDarkenWith") _greenDarkenWith->setValue(p.second);
    else if (p.first == "greenLightenWith") _greenLightenWith->setValue(p.second);
    else if (p.first == "blueDarkenWith") _blueDarkenWith->setValue(p.second);
    else if (p.first == "blueLightenWith") _blueLightenWith->setValue(p.second);
    else if (p.first == "copyRedSource") _copyRedSource->setValue(p.second);
    else if (p.first == "copyGreenSource") _copyGreenSource->setValue(p.second);
    else if (p.first == "copyBlueSource") _copyBlueSource->setValue(p.second);
    else if (p.first == "channelRemovalMode") _channelRemovalMode->setValue(p.second);
    else if (p.first == "channelIsolation") _channelIsolation->setValue(p.second);
  }

  // Apply boolean parameters (use setValue to avoid creating keyframes)
  for (const auto& p : templateData.boolParams) {
    if (p.first == "preserveLuminance") _preserveLuminance->setValue(p.second);
    else if (p.first == "outputToCineon") _outputToCineon->setValue(p.second);
    else if (p.first == "presetTonalOnly") _presetTonalOnly->setValue(p.second);
  }

  _isApplyingTemplate = false;
  OFX::Log::print("[FadedBalancerUnified] applyTemplate: Template application complete");
}

void FadedBalancerUnified::updatePresetDropdown() {
  OFX::Log::print("[FadedBalancerUnified] updatePresetDropdown: Updating preset dropdown");
}

void FadedBalancerUnified::applyBuiltInPreset(int presetIndex, double time) {
  // presetIndex is 1-10 for built-in presets (mapped from UI index 2-11)
  OFX::Log::print("[FadedBalancerUnified] applyBuiltInPreset: Applying preset %d at time %f", presetIndex, time);
  _isApplyingTemplate = true;
  bool tonalOnly = false;
  _presetTonalOnly->getValue(tonalOnly);

  // Reset all parameters to defaults first (use setValue to avoid keyframes)
  _globalOffset->setValue(0.0);
  _globalShadows->setValue(0.0);
  _globalMidtones->setValue(1.0);
  _globalHighlights->setValue(1.0);
  _redOffset->setValue(0.0);
  _redShadows->setValue(0.0);
  _redMidtones->setValue(1.0);
  _redHighlights->setValue(1.0);
  _greenOffset->setValue(0.0);
  _greenShadows->setValue(0.0);
  _greenMidtones->setValue(1.0);
  _greenHighlights->setValue(1.0);
  _blueOffset->setValue(0.0);
  _blueShadows->setValue(0.0);
  _blueMidtones->setValue(1.0);
  _blueHighlights->setValue(1.0);
  _blueDarkenWith->setValue(0);

  // Apply preset-specific values (use setValue to avoid keyframes)
  if (presetIndex == 1) { // Red Compress Mid
    _globalOffset->setValue(0.090);
    _globalHighlights->setValue(0.920);
    _redMidtones->setValue(0.437);
    _redHighlights->setValue(1.426);
    if (!tonalOnly) _blueDarkenWith->setValue(2);
  } else if (presetIndex == 2) { // Balanced Aggregate
    _globalOffset->setValue(0.035);
    _redMidtones->setValue(0.325);
    _redHighlights->setValue(1.269);
    if (!tonalOnly) _blueDarkenWith->setValue(2);
  } else if (presetIndex == 3) { // Red Compress Hi Lift
    _globalOffset->setValue(0.043);
    _globalHighlights->setValue(1.112);
    _redMidtones->setValue(0.212);
    _redHighlights->setValue(1.269);
    if (!tonalOnly) _blueDarkenWith->setValue(2);
  } else if (presetIndex == 4) { // Red Comp Blue Tweak
    _globalHighlights->setValue(1.089);
    _redMidtones->setValue(0.280);
    _redHighlights->setValue(1.224);
    _blueShadows->setValue(-0.050);
  } else if (presetIndex == 5) { // Heavy Red Crush
    _globalOffset->setValue(0.074);
    _globalHighlights->setValue(0.887);
    _redOffset->setValue(-0.229);
    _redShadows->setValue(-0.500);
    _redMidtones->setValue(1.471);
    _redHighlights->setValue(3.000);
    _greenHighlights->setValue(0.954);
    if (!tonalOnly) _blueDarkenWith->setValue(2);
  } else if (presetIndex == 6) { // Mild Corrective
    _globalOffset->setValue(0.097);
    _globalHighlights->setValue(0.842);
    _redMidtones->setValue(0.325);
    _redHighlights->setValue(1.000);
    _blueHighlights->setValue(1.067);
    if (!tonalOnly) _blueDarkenWith->setValue(2);
  } else if (presetIndex == 7) { // Neutral Red Mid Tweak
    _globalOffset->setValue(-0.043);
    _redMidtones->setValue(0.617);
    _redHighlights->setValue(1.224);
  } else if (presetIndex == 8) { // Strong Red Compress
    _globalOffset->setValue(0.120);
    _globalHighlights->setValue(0.864);
    _redShadows->setValue(0.004);
    _redMidtones->setValue(0.235);
    _redHighlights->setValue(1.426);
    if (!tonalOnly) _blueDarkenWith->setValue(2);
  } else if (presetIndex == 9) { // Neg Offset Blue Cut
    _globalOffset->setValue(-0.167);
    _globalHighlights->setValue(1.067);
    _redMidtones->setValue(0.235);
    _redHighlights->setValue(1.629);
    _blueShadows->setValue(-0.260);
    _blueHighlights->setValue(1.179);
    if (!tonalOnly) _blueDarkenWith->setValue(2);
  } else if (presetIndex == 10) { // Highlight Lift Blue Shadow
    _globalOffset->setValue(0.035);
    _globalHighlights->setValue(1.200);
    _blueShadows->setValue(-0.080);
    _blueHighlights->setValue(1.060);
    if (!tonalOnly) _blueDarkenWith->setValue(2);
  }

  _isApplyingTemplate = false;
  OFX::Log::print("[FadedBalancerUnified] applyBuiltInPreset: Preset %d applied successfully", presetIndex);
}

void FadedBalancerUnified::render(const OFX::RenderArguments &p_Args) {
  OFX::Log::print("[FadedBalancerUnified] render: ========== RENDER START ==========");
  OFX::Log::print("[FadedBalancerUnified] render: Time: %f", p_Args.time);
  OFX::Log::print("[FadedBalancerUnified] render: Render window: (%d,%d) -> (%d,%d)",
                  p_Args.renderWindow.x1, p_Args.renderWindow.y1,
                  p_Args.renderWindow.x2, p_Args.renderWindow.y2);

  if (!_srcClip || !_dstClip) {
    OFX::Log::error(true, "[FadedBalancerUnified] render: NULL clips - srcClip=%p, dstClip=%p", _srcClip, _dstClip);
    OFX::throwSuiteStatusException(kOfxStatFailed);
  }

  OFX::Log::print("[FadedBalancerUnified] render: Fetching source and destination images...");
  std::unique_ptr<OFX::Image> srcImg(_srcClip->fetchImage(p_Args.time));
  std::unique_ptr<OFX::Image> dstImg(_dstClip->fetchImage(p_Args.time));

  if (!srcImg.get() || !dstImg.get()) {
    OFX::Log::error(true, "[FadedBalancerUnified] render: Failed to fetch images - srcImg=%p, dstImg=%p", srcImg.get(), dstImg.get());
    OFX::throwSuiteStatusException(kOfxStatFailed);
  }

  OFX::Log::print("[FadedBalancerUnified] render: Images fetched successfully");
  OFX::Log::print("[FadedBalancerUnified] render: Source image - Components: %d, BitDepth: %d, Scale: (%.2f,%.2f)",
                  (int)srcImg->getPixelComponents(), (int)srcImg->getPixelDepth(),
                  srcImg->getRenderScale().x, srcImg->getRenderScale().y);
  OFX::Log::print("[FadedBalancerUnified] render: Destination image - Components: %d, BitDepth: %d, Scale: (%.2f,%.2f)",
                  (int)dstImg->getPixelComponents(), (int)dstImg->getPixelDepth(),
                  dstImg->getRenderScale().x, dstImg->getRenderScale().y);

  // Accept proxy rendering to prevent black frames in Phoenix/Vegas Pro
  // Phoenix sends proxy renders during parameter preview/animation
  double renderScaleX = dstImg->getRenderScale().x;
  double renderScaleY = dstImg->getRenderScale().y;

  if (renderScaleX != 1.0 || renderScaleY != 1.0) {
    OFX::Log::print("[FadedBalancerUnified] render: Proxy rendering (scale: %.2f,%.2f) - processing at proxy resolution",
                    renderScaleX, renderScaleY);
    // Continue with rendering at proxy scale
  }

  // Validate render state before processing (warnings only, allow rendering to continue)
  const OfxRectI &srcBounds = srcImg->getBounds();
  const OfxRectI &dstBounds = dstImg->getBounds();

  if (srcBounds.x2 <= srcBounds.x1 || srcBounds.y2 <= srcBounds.y1) {
    OFX::Log::print("[FadedBalancerUnified] render: WARNING - Unusual source bounds (%d,%d)->(%d,%d) - attempting to render anyway",
                    srcBounds.x1, srcBounds.y1, srcBounds.x2, srcBounds.y2);
  }

  if (dstBounds.x2 <= dstBounds.x1 || dstBounds.y2 <= dstBounds.y1) {
    OFX::Log::print("[FadedBalancerUnified] render: WARNING - Unusual destination bounds (%d,%d)->(%d,%d) - attempting to render anyway",
                    dstBounds.x1, dstBounds.y1, dstBounds.x2, dstBounds.y2);
  }

  OFX::Log::print("[FadedBalancerUnified] render: Bounds check passed - srcBounds(%d,%d)->(%d,%d), dstBounds(%d,%d)->(%d,%d)",
                  srcBounds.x1, srcBounds.y1, srcBounds.x2, srcBounds.y2,
                  dstBounds.x1, dstBounds.y1, dstBounds.x2, dstBounds.y2);

  // DIAMANT 15 reports the render-action upper corner as inclusive even
  // though OfxRectI uses an exclusive upper corner. Expand only the matching
  // last row/column, and only inside the fetched image bounds, so full-frame
  // renders do not silently leave a one-pixel strip unprocessed.
  OfxRectI effectiveRenderWindow = p_Args.renderWindow;
  OFX::ImageEffectHostDescription *hostDesc =
      OFX::getImageEffectHostDescription();
  const bool isDiamantHost = hostDesc &&
      (hostDesc->hostName.find("DIAMANT") != std::string::npos ||
       hostDesc->hostName.find("Diamant") != std::string::npos ||
       hostDesc->hostName.find("Dustbuster") != std::string::npos ||
       hostDesc->hostName.find("DustBuster") != std::string::npos);
  if (isDiamantHost) {
    bool normalized = false;
    if (effectiveRenderWindow.x2 == dstBounds.x2 - 1 &&
        effectiveRenderWindow.x2 < srcBounds.x2) {
      effectiveRenderWindow.x2 = std::min(srcBounds.x2, dstBounds.x2);
      normalized = true;
    }
    if (effectiveRenderWindow.y2 == dstBounds.y2 - 1 &&
        effectiveRenderWindow.y2 < srcBounds.y2) {
      effectiveRenderWindow.y2 = std::min(srcBounds.y2, dstBounds.y2);
      normalized = true;
    }
    if (normalized) {
      OFX::Log::print(
          "[FadedBalancerUnified] render: Normalized DIAMANT inclusive render window to (%d,%d)->(%d,%d)",
          effectiveRenderWindow.x1, effectiveRenderWindow.y1,
          effectiveRenderWindow.x2, effectiveRenderWindow.y2);
    }
  }

  // OFX::ImageProcessor::process() receives the render-action GPU flags and
  // host-owned command queue/stream from the support library. It dispatches
  // the enabled Metal, CUDA, or OpenCL override, otherwise the CPU path.

  OFX::Log::print("[FadedBalancerUnified] render: Creating processor and setting up images...");
  FadedBalancerUnifiedProcessor processor(*this);
  processor.setSrcImg(srcImg.get());
  processor.setDstImg(dstImg.get());
  processor.setRenderWindow(effectiveRenderWindow);
  OFX::Log::print("[FadedBalancerUnified] render: Processor created, fetching parameter values...");

  // Fetch choice parameter values
  int redDarkenWith, redLightenWith, greenDarkenWith, greenLightenWith;
  int blueDarkenWith, blueLightenWith;
  int copyRedSource, copyGreenSource, copyBlueSource;
  int channelRemovalMode, channelIsolation;
  int rangeRecoveryMode, rangeRecoveryReference;
  double recoveryDarkR, recoveryDarkG, recoveryDarkB;
  double recoveryBrightR, recoveryBrightG, recoveryBrightB;

  _rangeRecoveryMode->getValueAtTime(p_Args.time, rangeRecoveryMode);
  _rangeRecoveryReference->getValueAtTime(p_Args.time, rangeRecoveryReference);
  _rangeRecoveryDark->getValueAtTime(
      p_Args.time, recoveryDarkR, recoveryDarkG, recoveryDarkB);
  _rangeRecoveryBright->getValueAtTime(
      p_Args.time, recoveryBrightR, recoveryBrightG, recoveryBrightB);

  _redDarkenWith->getValueAtTime(p_Args.time, redDarkenWith);
  _redLightenWith->getValueAtTime(p_Args.time, redLightenWith);
  _greenDarkenWith->getValueAtTime(p_Args.time, greenDarkenWith);
  _greenLightenWith->getValueAtTime(p_Args.time, greenLightenWith);
  _blueDarkenWith->getValueAtTime(p_Args.time, blueDarkenWith);
  _blueLightenWith->getValueAtTime(p_Args.time, blueLightenWith);
  _copyRedSource->getValueAtTime(p_Args.time, copyRedSource);
  _copyGreenSource->getValueAtTime(p_Args.time, copyGreenSource);
  _copyBlueSource->getValueAtTime(p_Args.time, copyBlueSource);
  _channelRemovalMode->getValueAtTime(p_Args.time, channelRemovalMode);
  _channelIsolation->getValueAtTime(p_Args.time, channelIsolation);

  // Parameters
  processor.setFilmParams(
      _fadeCorrection->getValueAtTime(p_Args.time),
      rangeRecoveryMode,
      rangeRecoveryReference,
      static_cast<float>(recoveryDarkR),
      static_cast<float>(recoveryDarkG),
      static_cast<float>(recoveryDarkB),
      static_cast<float>(recoveryBrightR),
      static_cast<float>(recoveryBrightG),
      static_cast<float>(recoveryBrightB),
      _rangeRecoveryStrength->getValueAtTime(p_Args.time),
      _rangeRecoveryMaxGain->getValueAtTime(p_Args.time),
      _globalOffset->getValueAtTime(p_Args.time),
      _globalShadows->getValueAtTime(p_Args.time),
      _globalMidtones->getValueAtTime(p_Args.time),
      _globalHighlights->getValueAtTime(p_Args.time),
      _redOffset->getValueAtTime(p_Args.time),
      _redShadows->getValueAtTime(p_Args.time),
      _redMidtones->getValueAtTime(p_Args.time),
      _redHighlights->getValueAtTime(p_Args.time),
      _greenOffset->getValueAtTime(p_Args.time),
      _greenShadows->getValueAtTime(p_Args.time),
      _greenMidtones->getValueAtTime(p_Args.time),
      _greenHighlights->getValueAtTime(p_Args.time),
      _blueOffset->getValueAtTime(p_Args.time),
      _blueShadows->getValueAtTime(p_Args.time),
      _blueMidtones->getValueAtTime(p_Args.time),
      _blueHighlights->getValueAtTime(p_Args.time),
      0, // preset - not used anymore, kept for compatibility with kernel signature
      _preserveLuminance->getValueAtTime(p_Args.time),
      _redOutGreenIn->getValueAtTime(p_Args.time),
      _redOutBlueIn->getValueAtTime(p_Args.time),
      _greenOutRedIn->getValueAtTime(p_Args.time),
      _greenOutBlueIn->getValueAtTime(p_Args.time),
      _blueOutRedIn->getValueAtTime(p_Args.time),
      _blueOutGreenIn->getValueAtTime(p_Args.time),
      redDarkenWith,
      redLightenWith,
      greenDarkenWith,
      greenLightenWith,
      blueDarkenWith,
      blueLightenWith,
      _mixingShadowsStrength->getValueAtTime(p_Args.time),
      _mixingHighlightsStrength->getValueAtTime(p_Args.time),
      _donorLuminanceAdjust->getValueAtTime(p_Args.time),
      copyRedSource,
      copyGreenSource,
      copyBlueSource,
      channelRemovalMode,
      channelIsolation,
      _outputToCineon->getValueAtTime(p_Args.time),
      1.0f); // gain - default value

  // Set GPU render arguments - this populates _pCudaStream and _isEnabledCudaRender
  processor.setGPURenderArgs(p_Args);

  OFX::Log::print("[FadedBalancerUnified] render: GPU flags CUDA=%d (%p), OpenCL=%d (%p), Metal=%d (%p)",
                  p_Args.isEnabledCudaRender, p_Args.pCudaStream,
                  p_Args.isEnabledOpenCLRender, p_Args.pOpenCLCmdQ,
                  p_Args.isEnabledMetalRender, p_Args.pMetalCmdQ);
  OFX::Log::print("[FadedBalancerUnified] render: All parameters fetched, setting film parameters...");
  OFX::Log::print("[FadedBalancerUnified] render: Fade Correction: %.3f, Preset: %d",
                  _fadeCorrection->getValueAtTime(p_Args.time), 0);

  OFX::Log::print("[FadedBalancerUnified] render: Calling processor.process() - host GPU flags select Metal, CUDA, OpenCL, or CPU fallback");
  try {
    processor.process();
    OFX::Log::print("[FadedBalancerUnified] render: ========== RENDER COMPLETED SUCCESSFULLY ==========");
  } catch (const std::exception& e) {
    OFX::Log::error(true, "[FadedBalancerUnified] render: Exception during processing: %s", e.what());
    OFX::Log::print("[FadedBalancerUnified] render: ========== RENDER FAILED ==========");
    throw;
  } catch (...) {
    OFX::Log::error(true, "[FadedBalancerUnified] render: Unknown exception during processing");
    OFX::Log::print("[FadedBalancerUnified] render: ========== RENDER FAILED ==========");
    throw;
  }
}

FadedBalancerUnified::FrameAnalysisResult
FadedBalancerUnified::analyzeCurrentFrame(double time) {
  FrameAnalysisResult result;
  result.message = "Analysis could not read the current frame";

  if (!_srcClip) return result;
  std::unique_ptr<OFX::Image> image(_srcClip->fetchImage(time));
  if (!image) return result;
  const OFX::BitDepthEnum depth = image->getPixelDepth();
  if (depth != OFX::eBitDepthUByte &&
      depth != OFX::eBitDepthUShort &&
      depth != OFX::eBitDepthFloat) {
    result.message = "Analysis requires byte, short, or float source pixels";
    return result;
  }
  const OFX::PixelComponentEnum components = image->getPixelComponents();
  if (components != OFX::ePixelComponentRGB &&
      components != OFX::ePixelComponentRGBA) {
    result.message = "Analysis requires RGB or RGBA source pixels";
    return result;
  }

  struct AnalysisPair {
    float target;
    float reference;
  };
  std::vector<AnalysisPair> pairs[3];
  const OfxRectI bounds = image->getBounds();
  const int width = bounds.x2 - bounds.x1;
  const int height = bounds.y2 - bounds.y1;
  if (width <= 0 || height <= 0) {
    result.message = "Analysis received an empty frame";
    return result;
  }

  // Keep analysis interactive on UHD+ frames while sampling the whole image
  // uniformly. The retained neutral-candidate pairs are sorted below.
  const double totalPixels = static_cast<double>(width) * height;
  const int step = std::max(1, static_cast<int>(
      std::ceil(std::sqrt(totalPixels / 200000.0))));
  const size_t reserveCount = static_cast<size_t>(totalPixels /
      static_cast<double>(step * step));
  for (auto &channelPairs : pairs)
    channelPairs.reserve(reserveCount / 2);

  for (int y = bounds.y1; y < bounds.y2; y += step) {
    for (int x = bounds.x1; x < bounds.x2; x += step) {
      const void *sourcePixel = image->getPixelAddress(x, y);
      if (!sourcePixel) continue;
      float pixel[4];
      if (!readHostPixelAsFloat(sourcePixel, depth, components, pixel))
        continue;
      const float rgb[3] = {pixel[0], pixel[1], pixel[2]};
      if (!std::isfinite(rgb[0]) || !std::isfinite(rgb[1]) ||
          !std::isfinite(rgb[2])) continue;
      if (components == OFX::ePixelComponentRGBA &&
          (!std::isfinite(pixel[3]) || pixel[3] <= 1e-4f)) continue;

      for (int target = 0; target < 3; ++target) {
        const int peerA = target == 0 ? 1 : 0;
        const int peerB = target == 2 ? 1 : 2;
        const float reference = 0.5f * (rgb[peerA] + rgb[peerB]);
        const float peerScale = std::max(0.05f, std::abs(reference));
        // Peer agreement identifies pixels that are plausible neutral evidence
        // for this target without assuming the target is already balanced.
        if (std::abs(rgb[peerA] - rgb[peerB]) / peerScale > 0.10f)
          continue;
        pairs[target].push_back({rgb[target], reference});
      }
    }
  }

  struct Candidate {
    bool valid = false;
    int channel = -1;
    float targetDark = 0.0f;
    float referenceDark = 0.0f;
    float targetBright = 1.0f;
    float referenceBright = 1.0f;
    double severity = 0.0;
    size_t samples = 0;
  } candidates[3];

  auto median = [](std::vector<float> &values) -> float {
    if (values.empty()) return 0.0f;
    const size_t middle = values.size() / 2;
    std::nth_element(values.begin(), values.begin() + middle, values.end());
    return values[middle];
  };

  for (int channel = 0; channel < 3; ++channel) {
    auto &channelPairs = pairs[channel];
    if (channelPairs.size() < 256) continue;
    std::sort(channelPairs.begin(), channelPairs.end(),
              [](const AnalysisPair &a, const AnalysisPair &b) {
                return a.reference < b.reference;
              });

    auto bandEndpoint = [&](double lowerFraction, double upperFraction,
                            float &targetValue, float &referenceValue) {
      const size_t begin = static_cast<size_t>(
          lowerFraction * channelPairs.size());
      const size_t end = std::max(begin + 1, static_cast<size_t>(
          upperFraction * channelPairs.size()));
      std::vector<float> targetValues;
      std::vector<float> referenceValues;
      targetValues.reserve(end - begin);
      referenceValues.reserve(end - begin);
      for (size_t i = begin; i < end && i < channelPairs.size(); ++i) {
        targetValues.push_back(channelPairs[i].target);
        referenceValues.push_back(channelPairs[i].reference);
      }
      targetValue = median(targetValues);
      referenceValue = median(referenceValues);
    };

    Candidate &candidate = candidates[channel];
    candidate.channel = channel;
    candidate.samples = channelPairs.size();
    bandEndpoint(0.10, 0.30, candidate.targetDark,
                 candidate.referenceDark);
    bandEndpoint(0.70, 0.90, candidate.targetBright,
                 candidate.referenceBright);

    const double targetSpan = candidate.targetBright - candidate.targetDark;
    const double referenceSpan =
        candidate.referenceBright - candidate.referenceDark;
    if (!std::isfinite(targetSpan) || !std::isfinite(referenceSpan) ||
        targetSpan <= 1e-5 || referenceSpan <= 1e-5)
      continue;

    std::vector<float> residuals;
    residuals.reserve(channelPairs.size());
    for (const AnalysisPair &pair : channelPairs)
      residuals.push_back(std::abs(pair.target - pair.reference));
    const double residual = median(residuals) /
        std::max(0.05, referenceSpan);
    const double offset = std::abs(
        candidate.referenceDark - candidate.targetDark) /
        std::max(0.05, referenceSpan);
    const double gain = referenceSpan / targetSpan;
    const double boundedGain = std::max(0.125, std::min(8.0, gain));
    candidate.severity = offset + std::abs(std::log(boundedGain)) + residual;
    candidate.valid = std::isfinite(candidate.severity);
  }

  Candidate *best = nullptr;
  Candidate *second = nullptr;
  for (Candidate &candidate : candidates) {
    if (!candidate.valid) continue;
    if (!best || candidate.severity > best->severity) {
      second = best;
      best = &candidate;
    } else if (!second || candidate.severity > second->severity) {
      second = &candidate;
    }
  }

  if (!best) {
    result.message = "No usable neutral evidence in the current frame";
    return result;
  }
  const double secondSeverity = second ? second->severity : 0.0;
  const double uniqueness = best->severity > 1e-9
      ? std::max(0.0, (best->severity - secondSeverity) / best->severity)
      : 0.0;
  if (best->severity < 0.12 || uniqueness < 0.18) {
    result.severity = best->severity;
    result.confidence = uniqueness;
    result.acceptedSamples = best->samples;
    result.message = "No clear single-channel imbalance detected";
    return result;
  }

  result.detected = true;
  result.targetChannel = best->channel;
  result.severity = best->severity;
  result.confidence = std::max(0.0, std::min(1.0,
      0.5 * uniqueness + 0.5 * std::min(1.0, best->severity)));
  result.acceptedSamples = best->samples;
  for (int channel = 0; channel < 3; ++channel) {
    result.dark[channel] = best->referenceDark;
    result.bright[channel] = best->referenceBright;
  }
  result.dark[best->channel] = best->targetDark;
  result.bright[best->channel] = best->targetBright;

  const char *channelNames[] = {"Red", "Green", "Blue"};
  std::ostringstream status;
  status << "Detected " << channelNames[best->channel]
         << " imbalance - confidence "
         << static_cast<int>(std::round(result.confidence * 100.0))
         << "% (" << result.acceptedSamples << " samples)";
  result.message = status.str();
  return result;
}

void FadedBalancerUnified::applyCurrentFrameAnalysis(double time) {
  if (_isAnalyzingFrame) return;
  _isAnalyzingFrame = true;
  try {
    const FrameAnalysisResult analysis = analyzeCurrentFrame(time);
    _analysisStatus->setValue(analysis.message);
    if (analysis.detected) {
      _rangeRecoveryReference->setValue(0);
      _rangeRecoveryDark->setValue(
          analysis.dark[0], analysis.dark[1], analysis.dark[2]);
      _rangeRecoveryBright->setValue(
          analysis.bright[0], analysis.bright[1], analysis.bright[2]);
      _rangeRecoveryStrength->setValue(1.0);
      // Resolve Auto into an explicit visible channel so the correction is
      // deterministic and the user can inspect or override the result.
      _rangeRecoveryMode->setValue(analysis.targetChannel + 2);
      OFX::Log::print("[FrameAnalysis] %s", analysis.message.c_str());
    } else {
      _rangeRecoveryDark->setValue(0.0, 0.0, 0.0);
      _rangeRecoveryBright->setValue(1.0, 1.0, 1.0);
      _rangeRecoveryMode->setValue(0);
      OFX::Log::print("[FrameAnalysis] %s; correction left Off",
                      analysis.message.c_str());
    }
  } catch (const std::exception &error) {
    _analysisStatus->setValue(std::string("Analysis failed: ") + error.what());
    OFX::Log::error(true, "[FrameAnalysis] Failed: %s", error.what());
  } catch (...) {
    _analysisStatus->setValue("Analysis failed with an unknown error");
    OFX::Log::error(true, "[FrameAnalysis] Failed with an unknown error");
  }
  _isAnalyzingFrame = false;
}

void FadedBalancerUnified::changedParam(const OFX::InstanceChangedArgs &p_Args,
                                     const std::string &p_ParamName) {
  OFX::Log::print("[FadedBalancerUnified] changedParam: Parameter '%s' changed at time %f, reason=%d",
                  p_ParamName.c_str(), p_Args.time, (int)p_Args.reason);
  if (_isApplyingTemplate || _isAnalyzingFrame) {
    OFX::Log::print("[FadedBalancerUnified] changedParam: Ignoring internal parameter update");
    return;
  }

  if (p_ParamName == "analyzeFrame") {
    applyCurrentFrameAnalysis(p_Args.time);
    return;
  }
  if (p_ParamName == "rangeRecoveryMode") {
    int recoveryMode = 0;
    _rangeRecoveryMode->getValue(recoveryMode);
    if (recoveryMode == 1) {
      applyCurrentFrameAnalysis(p_Args.time);
      return;
    }
  }

  // Handle save preset button (only if template parameters are available)
  if (p_ParamName == "saveTemplate") {
    if (!_saveTemplateName || !_saveTemplate) {
      OFX::Log::print("[FadedBalancerUnified] changedParam: Template parameters not available (host doesn't support them)");
      return;
    }

    std::string name;
    _saveTemplateName->getValue(name);

    if (name.empty()) {
      OFX::Log::error(true, "Preset name cannot be empty");
      return;
    }

    TemplateData templateData;
    templateData.name = name;
    templateData.description = ""; // No description field anymore
    collectAllParameters(templateData, p_Args.time);

    std::string errorMsg;
    if (TemplateManager::saveTemplate(templateData, errorMsg)) {
      _saveTemplateName->setValue("");
      OFX::Log::print("Preset '%s' saved successfully to Templates folder. Reload plugin to see it in the Preset dropdown.", name.c_str());
    } else {
      OFX::Log::error(true, "Failed to save preset: %s", errorMsg.c_str());
    }
    return;
  }
  if (p_ParamName == "presetMode") {
    if (!_presetMode) {
      OFX::Log::print("[FadedBalancerUnified] changedParam: Preset mode parameter not available (host doesn't support it)");
      return;
    }

    int presetIndex;
    _presetMode->getValue(presetIndex);
    _lastPresetIndex = presetIndex;

    // Handle built-in presets (indices 2-11 map to preset values 1-10)
    if (presetIndex >= 2 && presetIndex <= 11) {
      int actualPreset = presetIndex - 1; // Map UI index 2-11 to preset 1-10
      applyBuiltInPreset(actualPreset, p_Args.time);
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
          applyTemplate(templateData, p_Args.time);
          OFX::Log::print("[FadedBalancerUnified] changedParam: Custom preset '%s' loaded and applied", templateName.c_str());
        } else {
          OFX::Log::error(true, "Failed to load preset: %s", errorMsg.c_str());
        }
      }
    }
    // Index 0 = Custom, Index 1 = None - do nothing, user is editing manually
    return;
  }

  if (p_ParamName == "presetTonalOnly" && _presetMode) {
    int currentPreset = 0;
    _presetMode->getValue(currentPreset);
    if (currentPreset >= 2 && currentPreset <= 11) {
      applyBuiltInPreset(currentPreset - 1, p_Args.time);
      return;
    }
  }

  // When user adjusts any parameter, switch to Custom (index 0) but KEEP current values
  // This allows users to build on top of a preset and then save it as a new custom preset
  // Only do this if preset mode is available
  if (_presetMode && p_ParamName != "presetMode" && p_ParamName != "saveTemplate" && p_ParamName != "saveTemplateName") {
    int currentPreset;
    _presetMode->getValue(currentPreset);
    // Only switch to Custom if we're currently on a preset (not already Custom or None)
    if (currentPreset != 0 && currentPreset != 1) {
      // Switch to Custom WITHOUT changing any parameter values
      _presetMode->setValue(0); // Use setValue (not setValueAtTime) to avoid keyframe
      _lastPresetIndex = 0;
      OFX::Log::print("[FadedBalancerUnified] changedParam: Switched to Custom preset after user adjustment");
    }
  }
}

void FadedBalancerUnified::getClipPreferences(OFX::ClipPreferencesSetter &p_Args) {
  p_Args.setOutputPremultiplication(OFX::eImageUnPreMultiplied);

  // Keep the host's native clip depth. Integer restoration pipelines are
  // converted to packed float by the GPU bridge and converted back on output.
  OFX::Log::print("[FadedBalancerUnified] getClipPreferences: Preserving host-native clip bit depth");
}

////////////////////////////////////////////////////////////////////////////////
// OFX COMPLIANCE: Identity Check
////////////////////////////////////////////////////////////////////////////////

bool FadedBalancerUnified::isIdentity(const OFX::IsIdentityArguments &p_Args,
                                      OFX::Clip *&identityClip,
                                      double &identityTime) {
  // An effect is identity if all controls are at their default values
  // OR if there's no source image

  int rangeRecoveryMode = 0;
  _rangeRecoveryMode->getValueAtTime(p_Args.time, rangeRecoveryMode);

  // Check if fade correction is zero (no correction)
  double fadeCorrection = _fadeCorrection->getValueAtTime(p_Args.time);

  // Check if all LGGO parameters are at defaults
  double globalOffset = _globalOffset->getValueAtTime(p_Args.time);
  double globalShadows = _globalShadows->getValueAtTime(p_Args.time);
  double globalMidtones = _globalMidtones->getValueAtTime(p_Args.time);
  double globalHighlights = _globalHighlights->getValueAtTime(p_Args.time);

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

  bool preserveLuminance = _preserveLuminance->getValueAtTime(p_Args.time);

  double redOutGreenIn = _redOutGreenIn->getValueAtTime(p_Args.time);
  double redOutBlueIn = _redOutBlueIn->getValueAtTime(p_Args.time);
  double greenOutRedIn = _greenOutRedIn->getValueAtTime(p_Args.time);
  double greenOutBlueIn = _greenOutBlueIn->getValueAtTime(p_Args.time);
  double blueOutRedIn = _blueOutRedIn->getValueAtTime(p_Args.time);
  double blueOutGreenIn = _blueOutGreenIn->getValueAtTime(p_Args.time);

  int redDarkenWith;
  _redDarkenWith->getValueAtTime(p_Args.time, redDarkenWith);
  int redLightenWith;
  _redLightenWith->getValueAtTime(p_Args.time, redLightenWith);
  int greenDarkenWith;
  _greenDarkenWith->getValueAtTime(p_Args.time, greenDarkenWith);
  int greenLightenWith;
  _greenLightenWith->getValueAtTime(p_Args.time, greenLightenWith);
  int blueDarkenWith;
  _blueDarkenWith->getValueAtTime(p_Args.time, blueDarkenWith);
  int blueLightenWith;
  _blueLightenWith->getValueAtTime(p_Args.time, blueLightenWith);

  double mixingShadowsStrength = _mixingShadowsStrength->getValueAtTime(p_Args.time);
  double mixingHighlightsStrength = _mixingHighlightsStrength->getValueAtTime(p_Args.time);
  double donorLuminanceAdjust = _donorLuminanceAdjust->getValueAtTime(p_Args.time);

  int copyRedSource;
  _copyRedSource->getValueAtTime(p_Args.time, copyRedSource);
  int copyGreenSource;
  _copyGreenSource->getValueAtTime(p_Args.time, copyGreenSource);
  int copyBlueSource;
  _copyBlueSource->getValueAtTime(p_Args.time, copyBlueSource);

  int channelRemovalMode;
  _channelRemovalMode->getValueAtTime(p_Args.time, channelRemovalMode);
  int channelIsolation;
  _channelIsolation->getValueAtTime(p_Args.time, channelIsolation);

  bool outputToCineon = _outputToCineon->getValueAtTime(p_Args.time);

  // Check if all parameters are at their defaults
  const double epsilon = 1e-6;
  if (rangeRecoveryMode == 0 &&
      std::abs(fadeCorrection) < epsilon &&
      std::abs(globalOffset) < epsilon &&
      std::abs(globalShadows) < epsilon &&
      std::abs(globalMidtones - 1.0) < epsilon &&
      std::abs(globalHighlights - 1.0) < epsilon &&
      std::abs(redOffset) < epsilon &&
      std::abs(redShadows) < epsilon &&
      std::abs(redMidtones - 1.0) < epsilon &&
      std::abs(redHighlights - 1.0) < epsilon &&
      std::abs(greenOffset) < epsilon &&
      std::abs(greenShadows) < epsilon &&
      std::abs(greenMidtones - 1.0) < epsilon &&
      std::abs(greenHighlights - 1.0) < epsilon &&
      std::abs(blueOffset) < epsilon &&
      std::abs(blueShadows) < epsilon &&
      std::abs(blueMidtones - 1.0) < epsilon &&
      std::abs(blueHighlights - 1.0) < epsilon &&
      !preserveLuminance &&
      std::abs(redOutGreenIn) < epsilon &&
      std::abs(redOutBlueIn) < epsilon &&
      std::abs(greenOutRedIn) < epsilon &&
      std::abs(greenOutBlueIn) < epsilon &&
      std::abs(blueOutRedIn) < epsilon &&
      std::abs(blueOutGreenIn) < epsilon &&
      redDarkenWith == 0 &&
      redLightenWith == 0 &&
      greenDarkenWith == 0 &&
      greenLightenWith == 0 &&
      blueDarkenWith == 0 &&
      blueLightenWith == 0 &&
      std::abs(mixingShadowsStrength - 1.0) < epsilon &&
      std::abs(mixingHighlightsStrength - 1.0) < epsilon &&
      std::abs(donorLuminanceAdjust - 1.0) < epsilon &&
      copyRedSource == 0 &&
      copyGreenSource == 0 &&
      copyBlueSource == 0 &&
      channelRemovalMode == 0 &&
      channelIsolation == 0 &&
      !outputToCineon) {
    identityClip = _srcClip;
    identityTime = p_Args.time;
    return true;
  }

  return false;
}

////////////////////////////////////////////////////////////////////////////////
// OFX COMPLIANCE: Sequence Render Hooks
////////////////////////////////////////////////////////////////////////////////

void FadedBalancerUnified::beginSequenceRender(
    const OFX::BeginSequenceRenderArguments &p_Args) {
  // Called at the beginning of a sequence render
  // Can be used for optimization (e.g., pre-allocating resources)
  OFX::Log::print("[FadedBalancerUnified] beginSequenceRender: Starting sequence at time %f",
                  p_Args.frameRange.min);
}

void FadedBalancerUnified::endSequenceRender(
    const OFX::EndSequenceRenderArguments &p_Args) {
  // Called at the end of a sequence render
  // Can be used for cleanup (e.g., deallocating resources)
  OFX::Log::print("[FadedBalancerUnified] endSequenceRender: Sequence ended");
}

////////////////////////////////////////////////////////////////////////////////
// OFX COMPLIANCE: Cache Purge Hook
////////////////////////////////////////////////////////////////////////////////

void FadedBalancerUnified::purgeCaches() {
  // Called when the host wants to free up memory
  OFX::Log::print("[FadedBalancerUnified] purgeCaches: Purging caches");

#ifdef WITH_OPENCL
  // Each in-flight cl_kernel retains its program, so dropping the cache's
  // reference is safe even if a render finishes concurrently.
  purgeOpenCLProgramCache();
#endif
}

////////////////////////////////////////////////////////////////////////////////
// FACTORY
////////////////////////////////////////////////////////////////////////////////

using namespace OFX;

// Host detection utilities for conservative, plain-label UI adaptation.
namespace {
  bool usesCompatibilityLayout() {
    OFX::ImageEffectHostDescription* hostDesc = OFX::getImageEffectHostDescription();
    if (!hostDesc) {
      OFX::Log::print("[FadedBalancerUnified] usesCompatibilityLayout: No host description available");
      return false;
    }

    std::string hostName = hostDesc->hostName;
    OFX::Log::print("[FadedBalancerUnified] usesCompatibilityLayout: Host detected: '%s'", hostName.c_str());

    const bool compatible =
        hostName.find("Phoenix") != std::string::npos ||
        hostName.find("Vegas") != std::string::npos ||
        hostName.find("VEGAS") != std::string::npos ||
        hostName.find("Nuke") != std::string::npos ||
        hostName.find("NUKE") != std::string::npos ||
        hostName.find("DIAMANT") != std::string::npos ||
        hostName.find("Diamant") != std::string::npos ||
        hostName.find("Dustbuster") != std::string::npos ||
        hostName.find("DustBuster") != std::string::npos;

    OFX::Log::print("[FadedBalancerUnified] usesCompatibilityLayout: Plain compatibility labels %s",
                    compatible ? "enabled" : "disabled");
    return compatible;
  }

  // Label helper retained for descriptors that choose their labels directly.
  void setLabels(OFX::ParamDescriptor* param, const char* cleanLabel, const char* emojiLabel) {
    bool useClean = usesCompatibilityLayout();
    const char* label = useClean ? cleanLabel : emojiLabel;
    param->setLabels(label, label, label);
  }
}

class FadedBalancerUnifiedFactory
    : public PluginFactoryHelper<FadedBalancerUnifiedFactory> {
public:
  FadedBalancerUnifiedFactory(const std::string& id, unsigned int verMaj,
                              unsigned int verMin)
      : PluginFactoryHelper<FadedBalancerUnifiedFactory>(id, verMaj, verMin) {}

  // Default constructor for backward compatibility (uses constants)
  FadedBalancerUnifiedFactory()
      : PluginFactoryHelper<FadedBalancerUnifiedFactory>(
            kPluginIdentifier, kPluginVersionMajor, kPluginVersionMinor) {}

  virtual void load() {
    // Initialize logging early for plugin load tracking
    configureLogFile();
    OFX::Log::open();
    OFX::Log::print("========================================");
    OFX::Log::print("[FadedBalancerUnified] Factory::load() - Plugin loading started");
    OFX::Log::print("[FadedBalancerUnified] Plugin ID: %s", kPluginIdentifier);
    OFX::Log::print("[FadedBalancerUnified] Version: %d.%d", kPluginVersionMajor, kPluginVersionMinor);

    // Log host information if available
    try {
      OFX::ImageEffectHostDescription* hostDesc = OFX::getImageEffectHostDescription();
      if (hostDesc) {
        OFX::Log::print("[FadedBalancerUnified] Host Information:");
        OFX::Log::print("[FadedBalancerUnified]   Host Name: %s", hostDesc->hostName.c_str());
        OFX::Log::print("[FadedBalancerUnified]   Host Label: %s", hostDesc->hostLabel.c_str());
        OFX::Log::print("[FadedBalancerUnified]   Host Version: %d.%d.%d",
                        hostDesc->versionMajor, hostDesc->versionMinor, hostDesc->versionMicro);
        if (!hostDesc->versionLabel.empty()) {
          OFX::Log::print("[FadedBalancerUnified]   Version Label: %s", hostDesc->versionLabel.c_str());
        }
        OFX::Log::print("[FadedBalancerUnified]   OFX API Version: %d.%d",
                        hostDesc->APIVersionMajor, hostDesc->APIVersionMinor);
        OFX::Log::print("[FadedBalancerUnified]   Supports Multi-Resolution: %s",
                        hostDesc->supportsMultiResolution ? "Yes" : "No");
        OFX::Log::print("[FadedBalancerUnified]   Supports Tiles: %s",
                        hostDesc->supportsTiles ? "Yes" : "No");
        OFX::Log::print("[FadedBalancerUnified]   Supports CUDA: %s",
                        hostDesc->supportsCudaRender ? "Yes" : "No");
        OFX::Log::print("[FadedBalancerUnified]   Supports Metal: %s",
                        hostDesc->supportsMetalRender ? "Yes" : "No");
        OFX::Log::print("[FadedBalancerUnified]   Supports OpenCL: %s",
                        hostDesc->supportsOpenCLRender ? "Yes" : "No");
      } else {
        OFX::Log::print("[FadedBalancerUnified] Host description not yet available");
      }
    } catch (...) {
      OFX::Log::print("[FadedBalancerUnified] Could not retrieve host information");
    }

    OFX::Log::print("[FadedBalancerUnified] Factory::load() - Plugin loading completed");
  }

  virtual void unload() {
    OFX::Log::print("[FadedBalancerUnified] Factory::unload() - Plugin unloading");
#ifdef WITH_OPENCL
    OFX::Log::print("[FadedBalancerUnified] Factory::unload() - Purging OpenCL programs");
    purgeOpenCLProgramCache();
    OFX::Log::print("[FadedBalancerUnified] Factory::unload() - OpenCL programs purged");
    releaseSelfManagedOpenCLContext();
    OFX::Log::print("[FadedBalancerUnified] Factory::unload() - OpenCL bridge context released");
#endif
    OFX::Log::print("[FadedBalancerUnified] Factory::unload() - Closing log");
    OFX::Log::close();
  }

  virtual void describe(ImageEffectDescriptor &p_Desc) {
    OFX::Log::print("[FadedBalancerUnified] Factory::describe() - Starting plugin description");

    p_Desc.setLabels(kPluginName, kPluginName, kPluginName);
    p_Desc.setPluginGrouping(kPluginGrouping);
    p_Desc.setPluginDescription(kPluginDescription);
    OFX::Log::print("[FadedBalancerUnified] Factory::describe() - Set plugin labels and description");

    // Supported contexts
    p_Desc.addSupportedContext(eContextFilter);
    p_Desc.addSupportedContext(eContextGeneral);
    OFX::Log::print("[FadedBalancerUnified] Factory::describe() - Added supported contexts (Filter, General)");

    // The kernels operate on packed float pixels. The host-memory GPU bridge
    // converts integer host images to/from float for restoration hosts such as
    // DIAMANT, while float-capable hosts retain their zero-copy GPU path.
#ifdef _WIN32
    p_Desc.addSupportedBitDepth(eBitDepthUByte);
    p_Desc.addSupportedBitDepth(eBitDepthUShort);
#endif
    p_Desc.addSupportedBitDepth(eBitDepthFloat);
    OFX::Log::print("[FadedBalancerUnified] Factory::describe() - Added supported bit depths (Byte/Short/Float on Windows; Float elsewhere)");

    // Plugin capabilities
    p_Desc.setSingleInstance(false);
    p_Desc.setHostFrameThreading(false);
    p_Desc.setSupportsMultiResolution(kSupportsMultiResolution);
    p_Desc.setSupportsTiles(kSupportsTiles);
    p_Desc.setTemporalClipAccess(false);
    p_Desc.setRenderTwiceAlways(false);
    p_Desc.setSupportsMultipleClipPARs(kSupportsMultipleClipPARs);
    p_Desc.setSupportsMultipleClipDepths(kSupportsMultipleClipDepths);
    p_Desc.setRenderThreadSafety(eRenderFullySafe);
    OFX::Log::print("[FadedBalancerUnified] Factory::describe() - Set plugin capabilities (MultiRes: %s, Tiles: %s, ThreadSafe: FullySafe)",
                    kSupportsMultiResolution ? "true" : "false", kSupportsTiles ? "true" : "false");

    // Advertise GPU support per OFX 1.5 specification
    OFX::PropertySet props = p_Desc.getPropertySet();

#ifdef WITH_CUDA
    // CUDA support (NVIDIA GPUs) - OFX 1.5 GPU Rendering Suite
    // Some hosts don't support GPU rendering props (OFX 1.4 and earlier)
    try {
      props.propSetString(kOfxImageEffectPropCudaRenderSupported, "true");
      props.propSetString(kOfxImageEffectPropCudaStreamSupported, "true");
      OFX::Log::print("[FadedBalancerUnified] Factory::describe() - CUDA support enabled");
    } catch (const std::exception& e) {
      OFX::Log::print("[FadedBalancerUnified] Factory::describe() - CUDA properties not supported by host (expected for OFX 1.4 hosts): %s", e.what());
    } catch (...) {
      OFX::Log::print("[FadedBalancerUnified] Factory::describe() - CUDA properties not supported by host (expected for OFX 1.4 hosts)");
    }
#endif

#ifdef WITH_METAL
#ifdef __APPLE__
    // Metal support (Apple GPUs) - OFX 1.5 GPU Rendering Suite
    // Some hosts don't support GPU rendering props (OFX 1.4 and earlier)
    try {
      props.propSetString(kOfxImageEffectPropMetalRenderSupported, "true");
      p_Desc.setSupportsMetalRender(true);
      OFX::Log::print("[FadedBalancerUnified] Factory::describe() - Metal support enabled");
    } catch (const std::exception& e) {
      OFX::Log::print("[FadedBalancerUnified] Factory::describe() - Metal properties not supported by host (expected for OFX 1.4 hosts): %s", e.what());
    } catch (...) {
      OFX::Log::print("[FadedBalancerUnified] Factory::describe() - Metal properties not supported by host (expected for OFX 1.4 hosts)");
    }
#endif
#endif

#ifdef WITH_OPENCL
    // OpenCL support (AMD/Intel/NVIDIA GPUs) - OFX 1.5 GPU Rendering Suite
    // Some hosts don't support GPU rendering props (OFX 1.4 and earlier)
    try {
      props.propSetString(kOfxImageEffectPropOpenCLRenderSupported, "true");
      p_Desc.setSupportsOpenCLRender(true);
      OFX::Log::print("[FadedBalancerUnified] Factory::describe() - OpenCL support enabled");
    } catch (const std::exception& e) {
      OFX::Log::print("[FadedBalancerUnified] Factory::describe() - OpenCL properties not supported by host (expected for OFX 1.4 hosts): %s", e.what());
    } catch (...) {
      OFX::Log::print("[FadedBalancerUnified] Factory::describe() - OpenCL properties not supported by host (expected for OFX 1.4 hosts)");
    }
#endif

    // The bundled OFX headers predate kOfxImageEffectPropCPURenderSupported.
    // CPU support therefore remains implicit through the always-available
    // fallback until the complete SDK contract is upgraded and revalidated.

    OFX::Log::print("[FadedBalancerUnified] Factory::describe() - Plugin description completed");
  }

  virtual void describeInContext(ImageEffectDescriptor &p_Desc,
                                 ContextEnum p_Context) {
    OFX::Log::print("[FadedBalancerUnified] Factory::describeInContext() - Starting context description");
    OFX::Log::print("[FadedBalancerUnified] Factory::describeInContext() - Context: %d", (int)p_Context);

    // Clips
    ClipDescriptor *srcClip =
        p_Desc.defineClip(kOfxImageEffectSimpleSourceClipName);
    // RGB restoration hosts are converted to packed float RGBA by the
    // host-memory bridge. RGBA float hosts retain zero-copy GPU rendering.
    srcClip->addSupportedComponent(ePixelComponentRGB);
    srcClip->addSupportedComponent(ePixelComponentRGBA);
    srcClip->setTemporalClipAccess(false);
    srcClip->setSupportsTiles(kSupportsTiles);
    srcClip->setIsMask(false);
    OFX::Log::print("[FadedBalancerUnified] Factory::describeInContext() - Source clip defined (RGB/RGBA)");

    ClipDescriptor *dstClip = p_Desc.defineClip(kOfxImageEffectOutputClipName);
    dstClip->addSupportedComponent(ePixelComponentRGB);
    dstClip->addSupportedComponent(ePixelComponentRGBA);
    dstClip->setSupportsTiles(kSupportsTiles);
    OFX::Log::print("[FadedBalancerUnified] Factory::describeInContext() - Output clip defined (RGB/RGBA)");

    // Host-adaptive UI: restoration/compositing hosts use plain labels and
    // lightweight section separators. Every Pro control remains visible.
    bool useCompatibilityLayout = usesCompatibilityLayout();

    OFX::PageParamDescriptor *page = nullptr;
    OFX::PageParamDescriptor *currentPage = nullptr;

    // All hosts: Single page (Phoenix doesn't support multi-page well)
    OFX::Log::print("[FadedBalancerUnified] Factory::describeInContext() - Creating single page layout");
    page = p_Desc.definePageParam("Controls");
    currentPage = page;

    auto addToPage = [&](OFX::ParamDescriptor *param) {
      // Request enough UI precision for the 0.001 increments used throughout
      // the effect. Some restoration hosts still impose their own editor
      // precision, but OFX-compliant hosts can now display portable grades
      // such as 0.316 without rounding them to two decimal places.
      if (OFX::BaseDoubleParamDescriptor *doubleParam =
              dynamic_cast<OFX::BaseDoubleParamDescriptor *>(param)) {
        doubleParam->setDigits(3);
      }
      if (currentPage) {
        currentPage->addChild(*param);
      }
    };

    auto setPhoenixLabel = [&](OFX::ParamDescriptor *param, const char *label) {
      if (useCompatibilityLayout) {
        param->setLabels(label, label, label);
      }
    };

    // Historical builds hid several Pro controls in Phoenix. That contradicted
    // the Pro capability contract and made grades harder to inspect across
    // hosts, so all parameters are now exposed everywhere.
    auto addProParam = [&](OFX::ParamDescriptor *param) {
      addToPage(param);
    };

    // Helper to add section labels (only in Phoenix for visual organization)
    // Uses disabled boolean parameters as visual separators since Phoenix doesn't support string labels
    int sectionCounter = 0;
    auto addSectionLabel = [&](const char *label) {
      if (useCompatibilityLayout) {
        std::string paramName = "sectionLabel" + std::to_string(sectionCounter++);
        OFX::BooleanParamDescriptor *param = p_Desc.defineBooleanParam(paramName);
        param->setLabels(label, label, label);
        param->setScriptName(paramName);
        param->setDefault(false);
        param->setEnabled(false);
        param->setEvaluateOnChange(false);
        addToPage(param);
      }
    };

    // ========== MAIN PAGE ==========
    // Primary controls: Fade Correction, Channel Preview

    // Section 1: Main Controls
    addSectionLabel("--- MAIN CONTROLS ---");

    // Progressive two-point channel recovery (v1.7.0). OFX RGB parameters
    // provide host colour pickers and can be keyframed for changing shots.
    {
      OFX::ChoiceParamDescriptor *param =
          p_Desc.defineChoiceParam("rangeRecoveryMode");
      param->setLabels("🎯 Recovery Target", "🎯 Recovery Target", "Recovery Target");
      param->setScriptName("rangeRecoveryMode");
      setPhoenixLabel(param, "Recovery Target");
      param->appendOption("Off");
      param->appendOption("Auto");
      param->appendOption("Red");
      param->appendOption("Green");
      param->appendOption("Blue");
      param->setDefault(0);
      param->setHint("Auto analyzes the current frame, resolves to the detected channel, and fills the recovery samples; Red, Green, and Blue allow manual recovery");
      addToPage(param);
    }
    {
      OFX::PushButtonParamDescriptor *param =
          p_Desc.definePushButtonParam("analyzeFrame");
      param->setLabels("🔬 Analyze Current Frame", "🔬 Analyze Current Frame", "Analyze Current Frame");
      param->setScriptName("analyzeFrame");
      setPhoenixLabel(param, "Analyze Current Frame");
      param->setHint("Analyze the current source frame, detect one imbalanced RGB channel from the two agreeing channels, and configure progressive recovery automatically");
      addToPage(param);
    }
    {
      OFX::StringParamDescriptor *param =
          p_Desc.defineStringParam("analysisStatus");
      param->setLabels("Analysis Status", "Analysis Status", "Analysis Status");
      param->setScriptName("analysisStatus");
      setPhoenixLabel(param, "Analysis Status");
      param->setStringType(OFX::eStringTypeLabel);
      param->setDefault("Not analyzed");
      param->setAnimates(false);
      param->setEnabled(false);
      param->setEvaluateOnChange(false);
      addToPage(param);
    }
    {
      OFX::ChoiceParamDescriptor *param =
          p_Desc.defineChoiceParam("rangeRecoveryReference");
      param->setLabels("🧭 Recovery Reference", "🧭 Recovery Reference", "Recovery Reference");
      param->setScriptName("rangeRecoveryReference");
      setPhoenixLabel(param, "Recovery Reference");
      param->appendOption("Average Other Channels");
      param->appendOption("Red Channel");
      param->appendOption("Green Channel");
      param->appendOption("Blue Channel");
      param->setDefault(0);
      param->setHint("OFX extension: average both surviving records or use one trusted donor channel");
      addToPage(param);
    }
    {
      OFX::RGBParamDescriptor *param =
          p_Desc.defineRGBParam("rangeRecoveryDark");
      param->setLabels("⚫ Step 1 Dark Neutral", "⚫ Step 1 Dark Neutral", "Dark Neutral");
      param->setScriptName("rangeRecoveryDark");
      setPhoenixLabel(param, "Step 1 Dark Neutral");
      param->setDefault(0.0, 0.0, 0.0);
      param->setRange(-16.0, -16.0, -16.0, 64.0, 64.0, 64.0);
      param->setDisplayRange(0.0, 0.0, 0.0, 1.0, 1.0, 1.0);
      param->setHint("Pick first; aligns the target channel at a neutral dark point");
      addToPage(param);
    }
    {
      OFX::RGBParamDescriptor *param =
          p_Desc.defineRGBParam("rangeRecoveryBright");
      param->setLabels("⚪ Step 2 Bright Neutral", "⚪ Step 2 Bright Neutral", "Bright Neutral");
      param->setScriptName("rangeRecoveryBright");
      setPhoenixLabel(param, "Step 2 Bright Neutral");
      param->setDefault(1.0, 1.0, 1.0);
      param->setRange(-16.0, -16.0, -16.0, 64.0, 64.0, 64.0);
      param->setDisplayRange(0.0, 0.0, 0.0, 1.0, 1.0, 1.0);
      param->setHint("Pick second; completes the black-anchored range stretch");
      addToPage(param);
    }
    {
      OFX::DoubleParamDescriptor *param =
          p_Desc.defineDoubleParam("rangeRecoveryStrength");
      param->setLabels("🧪 Recovery Strength", "🧪 Recovery Strength", "Recovery Strength");
      param->setScriptName("rangeRecoveryStrength");
      setPhoenixLabel(param, "Recovery Strength");
      param->setDefault(1.0);
      param->setRange(0.0, 1.0);
      param->setDisplayRange(0.0, 1.0);
      param->setIncrement(0.001);
      param->setDoubleType(OFX::eDoubleTypeScale);
      param->setHint("Blend between the original and recovered target channel");
      addToPage(param);
    }
    {
      OFX::DoubleParamDescriptor *param =
          p_Desc.defineDoubleParam("rangeRecoveryMaxGain");
      param->setLabels("🛡️ Recovery Max Gain", "🛡️ Recovery Max Gain", "Recovery Max Gain");
      param->setScriptName("rangeRecoveryMaxGain");
      setPhoenixLabel(param, "Recovery Max Gain");
      param->setDefault(4.0);
      param->setRange(1.0, 8.0);
      param->setDisplayRange(1.0, 8.0);
      param->setIncrement(0.01);
      param->setDoubleType(OFX::eDoubleTypeScale);
      param->setHint("Limit noise and grain amplification from a compacted channel");
      addToPage(param);
    }

    // Main controls
    {
      OFX::DoubleParamDescriptor *param =
          p_Desc.defineDoubleParam("fadeCorrection");
      param->setLabels("✨ Fade Correction", "✨ Fade Correction",
                       "✨ Fade Correction");
      param->setScriptName("fadeCorrection");
      setPhoenixLabel(param, "Fade Correction");
      param->setHint("Restore contrast & color fade");
      param->setDefault(0.0);
      param->setRange(0.0, 1.0);
      param->setIncrement(0.001);
      param->setDisplayRange(0.0, 1.0);
      param->setDoubleType(OFX::eDoubleTypeScale);
      addToPage(param);
    }

    // Global controls
    {
      OFX::DoubleParamDescriptor *param =
          p_Desc.defineDoubleParam("globalOffset");
      param->setLabels("🌐 Global Offset", "🌐 Global Offset",
                       "🌐 Global Offset");
      param->setScriptName("globalOffset");
      setPhoenixLabel(param, "Global Offset");
      param->setHint("Raise or lower whole image");
      param->setDefault(0.0);
      param->setRange(-0.5, 0.5);
      param->setIncrement(0.001);
      param->setDisplayRange(-0.5, 0.5);
      param->setDoubleType(OFX::eDoubleTypeScale);
      addProParam(param);
    }

    {
      OFX::DoubleParamDescriptor *param =
          p_Desc.defineDoubleParam("globalShadows");
      param->setLabels("🌑 Global Lift", "🌑 Global Lift", "🌑 Global Lift");
      param->setScriptName("globalShadows");
      setPhoenixLabel(param, "Global Lift");
      param->setHint("Legacy additive lift; retained for grade compatibility");
      param->setDefault(0.0);
      param->setRange(-0.5, 0.5);
      param->setIncrement(0.001);
      param->setDisplayRange(-0.5, 0.5);
      param->setDoubleType(OFX::eDoubleTypeScale);
      addProParam(param);
    }

    {
      OFX::DoubleParamDescriptor *param =
          p_Desc.defineDoubleParam("globalMidtones");
      param->setLabels("🌓 Global Gamma", "🌓 Global Gamma", "🌓 Global Gamma");
      param->setScriptName("globalMidtones");
      setPhoenixLabel(param, "Global Gamma");
      param->setHint("Adjust mid contrast");
      param->setDefault(1.0);
      param->setRange(0.1, 3.0);
      param->setIncrement(0.001);
      param->setDisplayRange(0.1, 3.0);
      param->setDoubleType(OFX::eDoubleTypeScale);
      addProParam(param);
    }

    {
      OFX::DoubleParamDescriptor *param =
          p_Desc.defineDoubleParam("globalHighlights");
      param->setLabels("🌕 Global Gain", "🌕 Global Gain", "🌕 Global Gain");
      param->setScriptName("globalHighlights");
      setPhoenixLabel(param, "Global Gain");
      param->setHint("Lift or tame highlights");
      param->setDefault(1.0);
      param->setRange(0.1, 3.0);
      param->setIncrement(0.001);
      param->setDisplayRange(0.1, 3.0);
      param->setDoubleType(OFX::eDoubleTypeScale);
      addProParam(param);
    }

    // ========== CHANNELS PAGE ==========
    // All RGB channel controls (Red, Green, Blue)

    // Section 2: RGB Channels
    addSectionLabel("--- RGB CHANNELS ---");

    // Red channel controls
    // Red Offset
    {
      OFX::DoubleParamDescriptor *param = p_Desc.defineDoubleParam("redOffset");
      param->setLabels("🔴 Red Offset", "🔴 Red Offset", "🔴 Red Offset");
      param->setScriptName("redOffset");
      setPhoenixLabel(param, "Red Offset");
      param->setHint("Shift red overall");
      param->setDefault(0.0);
      param->setRange(-0.5, 0.5);
      param->setIncrement(0.001);
      param->setDisplayRange(-0.5, 0.5);
      param->setDoubleType(OFX::eDoubleTypeScale);
      addProParam(param);
    }

    {
      OFX::DoubleParamDescriptor *param = p_Desc.defineDoubleParam("redShadows");
      param->setLabels("🔴 Red Lift", "🔴 Red Lift", "🔴 Red Lift");
      param->setScriptName("redShadows");
      setPhoenixLabel(param, "Red Lift");
      param->setHint("Legacy additive red lift; retained for grade compatibility");
      param->setDefault(0.0);
      param->setRange(-0.5, 0.5);
      param->setIncrement(0.001);
      param->setDisplayRange(-0.5, 0.5);
      param->setDoubleType(OFX::eDoubleTypeScale);
      addToPage(param);
    }

    {
      OFX::DoubleParamDescriptor *param = p_Desc.defineDoubleParam("redMidtones");
      param->setLabels("🔴 Red Gamma", "🔴 Red Gamma", "🔴 Red Gamma");
      param->setScriptName("redMidtones");
      setPhoenixLabel(param, "Red Gamma");
      param->setHint("Signed power adjustment for the red channel");
      param->setDefault(1.0);
      param->setRange(0.1, 3.0);
      param->setIncrement(0.001);
      param->setDisplayRange(0.1, 3.0);
      param->setDoubleType(OFX::eDoubleTypeScale);
      addToPage(param);
    }

    {
      OFX::DoubleParamDescriptor *param =
          p_Desc.defineDoubleParam("redHighlights");
      param->setLabels("🔴 Red Gain", "🔴 Red Gain", "🔴 Red Gain");
      param->setScriptName("redHighlights");
      setPhoenixLabel(param, "Red Gain");
      param->setHint("Multiply the red channel");
      param->setDefault(1.0);
      param->setRange(0.1, 3.0);
      param->setIncrement(0.001);
      param->setDisplayRange(0.1, 3.0);
      param->setDoubleType(OFX::eDoubleTypeScale);
      addToPage(param);
    }

    // Continue on Channels page - green channel

    // Green channel controls
    // Green Offset
    {
      OFX::DoubleParamDescriptor *param = p_Desc.defineDoubleParam("greenOffset");
      param->setLabels("🟢 Green Offset", "🟢 Green Offset", "🟢 Green Offset");
      param->setScriptName("greenOffset");
      setPhoenixLabel(param, "Green Offset");
      param->setHint("Shift green overall");
      param->setDefault(0.0);
      param->setRange(-0.5, 0.5);
      param->setIncrement(0.001);
      param->setDisplayRange(-0.5, 0.5);
      param->setDoubleType(OFX::eDoubleTypeScale);
      addProParam(param);
    }

    {
      OFX::DoubleParamDescriptor *param =
          p_Desc.defineDoubleParam("greenShadows");
      param->setLabels("🟢 Green Lift", "🟢 Green Lift", "🟢 Green Lift");
      param->setScriptName("greenShadows");
      setPhoenixLabel(param, "Green Lift");
      param->setHint("Legacy additive green lift; retained for grade compatibility");
      param->setDefault(0.0);
      param->setRange(-0.5, 0.5);
      param->setIncrement(0.001);
      param->setDisplayRange(-0.5, 0.5);
      param->setDoubleType(OFX::eDoubleTypeScale);
      addToPage(param);
    }

    {
      OFX::DoubleParamDescriptor *param =
          p_Desc.defineDoubleParam("greenMidtones");
      param->setLabels("🟢 Green Gamma", "🟢 Green Gamma", "🟢 Green Gamma");
      param->setScriptName("greenMidtones");
      setPhoenixLabel(param, "Green Gamma");
      param->setHint("Signed power adjustment for the green channel");
      param->setDefault(1.0);
      param->setRange(0.1, 3.0);
      param->setIncrement(0.001);
      param->setDisplayRange(0.1, 3.0);
      param->setDoubleType(OFX::eDoubleTypeScale);
      addToPage(param);
    }

    {
      OFX::DoubleParamDescriptor *param =
          p_Desc.defineDoubleParam("greenHighlights");
      param->setLabels("🟢 Green Gain", "🟢 Green Gain", "🟢 Green Gain");
      param->setScriptName("greenHighlights");
      setPhoenixLabel(param, "Green Gain");
      param->setHint("Multiply the green channel");
      param->setDefault(1.0);
      param->setRange(0.1, 3.0);
      param->setIncrement(0.001);
      param->setDisplayRange(0.1, 3.0);
      param->setDoubleType(OFX::eDoubleTypeScale);
      addToPage(param);
    }

    // Continue on Channels page - blue channel

    // Blue channel controls
    // Blue Offset
    {
      OFX::DoubleParamDescriptor *param = p_Desc.defineDoubleParam("blueOffset");
      param->setLabels("🔵 Blue Offset", "🔵 Blue Offset", "🔵 Blue Offset");
      param->setScriptName("blueOffset");
      setPhoenixLabel(param, "Blue Offset");
      param->setHint("Shift blue overall");
      param->setDefault(0.0);
      param->setRange(-0.5, 0.5);
      param->setIncrement(0.001);
      param->setDisplayRange(-0.5, 0.5);
      param->setDoubleType(OFX::eDoubleTypeScale);
      addProParam(param);
    }

    {
      OFX::DoubleParamDescriptor *param = p_Desc.defineDoubleParam("blueShadows");
      param->setLabels("🔵 Blue Lift", "🔵 Blue Lift", "🔵 Blue Lift");
      param->setScriptName("blueShadows");
      setPhoenixLabel(param, "Blue Lift");
      param->setHint("Legacy additive blue lift; retained for grade compatibility");
      param->setDefault(0.0);
      param->setRange(-0.5, 0.5);
      param->setIncrement(0.001);
      param->setDisplayRange(-0.5, 0.5);
      param->setDoubleType(OFX::eDoubleTypeScale);
      addToPage(param);
    }

    {
      OFX::DoubleParamDescriptor *param =
          p_Desc.defineDoubleParam("blueMidtones");
      param->setLabels("🔵 Blue Gamma", "🔵 Blue Gamma", "🔵 Blue Gamma");
      param->setScriptName("blueMidtones");
      setPhoenixLabel(param, "Blue Gamma");
      param->setHint("Signed power adjustment for the blue channel");
      param->setDefault(1.0);
      param->setRange(0.1, 3.0);
      param->setIncrement(0.001);
      param->setDisplayRange(0.1, 3.0);
      param->setDoubleType(OFX::eDoubleTypeScale);
      addToPage(param);
    }

    {
      OFX::DoubleParamDescriptor *param =
          p_Desc.defineDoubleParam("blueHighlights");
      param->setLabels("🔵 Blue Gain", "🔵 Blue Gain", "🔵 Blue Gain");
      param->setScriptName("blueHighlights");
      setPhoenixLabel(param, "Blue Gain");
      param->setHint("Multiply the blue channel");
      param->setDefault(1.0);
      param->setRange(0.1, 3.0);
      param->setIncrement(0.001);
      param->setDisplayRange(0.1, 3.0);
      param->setDoubleType(OFX::eDoubleTypeScale);
      addToPage(param);
    }

    // Preserve Luminance - positioned after RGB channels, before RGB mixing
    {
      OFX::BooleanParamDescriptor *param =
          p_Desc.defineBooleanParam("preserveLuminance");
      param->setLabels("⚖️ Preserve Luminance", "⚖️ Preserve Luminance",
                       "⚖️ Preserve Luminance");
      param->setScriptName("preserveLuminance");
      setPhoenixLabel(param, "Preserve Luminance");
      param->setHint("Preserve Rec.709 luma across the per-channel stage only");
      param->setDefault(false);
      addProParam(param);
    }

    // ========== MIXING PAGE ==========
    // Channel mixing matrix and operations

    // Section 3: Channel Operations
    addSectionLabel("--- CHANNEL OPERATIONS ---");

    // v1.5.0 Channel Mixer - RGB matrix for highlight recovery
    {
      OFX::DoubleParamDescriptor *param =
          p_Desc.defineDoubleParam("redOutGreenIn");
      param->setLabels("🔴📈 Red from G", "🔴📈 Red from G", "🔴📈 Red from G");
      param->setScriptName("redOutGreenIn");
      setPhoenixLabel(param, "Red from G");
      param->setHint("Add green structure into red; tonal weights and donor scale apply");
      param->setDefault(0.0);
      param->setRange(-2.0, 2.0);
      param->setIncrement(0.001);
      param->setDisplayRange(-2.0, 2.0);
      param->setDoubleType(OFX::eDoubleTypeScale);
      addToPage(param);
    }
    {
      OFX::DoubleParamDescriptor *param =
          p_Desc.defineDoubleParam("redOutBlueIn");
      param->setLabels("🔴📈 Red from B", "🔴📈 Red from B", "🔴📈 Red from B");
      param->setScriptName("redOutBlueIn");
      setPhoenixLabel(param, "Red from B");
      param->setHint("Add blue structure into red; tonal weights and donor scale apply");
      param->setDefault(0.0);
      param->setRange(-2.0, 2.0);
      param->setIncrement(0.001);
      param->setDisplayRange(-2.0, 2.0);
      param->setDoubleType(OFX::eDoubleTypeScale);
      addToPage(param);
    }
    {
      OFX::DoubleParamDescriptor *param =
          p_Desc.defineDoubleParam("greenOutRedIn");
      param->setLabels("🟢📈 Green from R", "🟢📈 Green from R",
                       "🟢📈 Green from R");
      param->setScriptName("greenOutRedIn");
      setPhoenixLabel(param, "Green from R");
      param->setHint("Add red structure into green; tonal weights and donor scale apply");
      param->setDefault(0.0);
      param->setRange(-2.0, 2.0);
      param->setIncrement(0.001);
      param->setDisplayRange(-2.0, 2.0);
      param->setDoubleType(OFX::eDoubleTypeScale);
      addToPage(param);
    }
    {
      OFX::DoubleParamDescriptor *param =
          p_Desc.defineDoubleParam("greenOutBlueIn");
      param->setLabels("🟢📈 Green from B", "🟢📈 Green from B",
                       "🟢📈 Green from B");
      param->setScriptName("greenOutBlueIn");
      setPhoenixLabel(param, "Green from B");
      param->setHint("Add blue structure into green; tonal weights and donor scale apply");
      param->setDefault(0.0);
      param->setRange(-2.0, 2.0);
      param->setIncrement(0.001);
      param->setDisplayRange(-2.0, 2.0);
      param->setDoubleType(OFX::eDoubleTypeScale);
      addToPage(param);
    }
    {
      OFX::DoubleParamDescriptor *param =
          p_Desc.defineDoubleParam("blueOutRedIn");
      param->setLabels("🔵📈 Blue from R", "🔵📈 Blue from R",
                       "🔵📈 Blue from R");
      param->setScriptName("blueOutRedIn");
      setPhoenixLabel(param, "Blue from R");
      param->setHint("Add red structure into blue; tonal weights and donor scale apply");
      param->setDefault(0.0);
      param->setRange(-2.0, 2.0);
      param->setIncrement(0.001);
      param->setDisplayRange(-2.0, 2.0);
      param->setDoubleType(OFX::eDoubleTypeScale);
      addToPage(param);
    }
    {
      OFX::DoubleParamDescriptor *param =
          p_Desc.defineDoubleParam("blueOutGreenIn");
      param->setLabels("🔵📈 Blue from G", "🔵📈 Blue from G",
                       "🔵📈 Blue from G");
      param->setScriptName("blueOutGreenIn");
      setPhoenixLabel(param, "Blue from G");
      param->setHint("Add green structure into blue; tonal weights and donor scale apply");
      param->setDefault(0.0);
      param->setRange(-2.0, 2.0);
      param->setIncrement(0.001);
      param->setDisplayRange(-2.0, 2.0);
      param->setDoubleType(OFX::eDoubleTypeScale);
      addToPage(param);
    }

    // Enhanced mixing controls (new in v1.6.0) - positioned after RGB mixing, before darken/lighten
    {
      OFX::DoubleParamDescriptor *param =
          p_Desc.defineDoubleParam("mixingShadowsStrength");
      param->setLabels("🎭 Mixing Shadows", "🎭 Mixing Shadows",
                       "🎭 Mixing Shadows");
      param->setScriptName("mixingShadowsStrength");
      setPhoenixLabel(param, "Mixing Shadows");
      param->setHint("Weight matrix and min/max mixing toward shadows");
      param->setDefault(1.0);
      param->setRange(0.0, 1.0);
      param->setIncrement(0.001);
      param->setDisplayRange(0.0, 1.0);
      param->setDoubleType(OFX::eDoubleTypeScale);
      addToPage(param);
    }

    {
      OFX::DoubleParamDescriptor *param =
          p_Desc.defineDoubleParam("mixingHighlightsStrength");
      param->setLabels("🎭 Mixing Highlights", "🎭 Mixing Highlights",
                       "🎭 Mixing Highlights");
      param->setScriptName("mixingHighlightsStrength");
      setPhoenixLabel(param, "Mixing Highlights");
      param->setHint("Weight matrix and min/max mixing toward highlights");
      param->setDefault(1.0);
      param->setRange(0.0, 1.0);
      param->setIncrement(0.001);
      param->setDisplayRange(0.0, 1.0);
      param->setDoubleType(OFX::eDoubleTypeScale);
      addToPage(param);
    }

    {
      OFX::DoubleParamDescriptor *param =
          p_Desc.defineDoubleParam("donorLuminanceAdjust");
      param->setLabels("🎭 Donor Luminance", "🎭 Donor Luminance",
                       "🎭 Donor Luminance");
      param->setScriptName("donorLuminanceAdjust");
      setPhoenixLabel(param, "Donor Luminance");
      param->setHint("Scale donor contributions in matrix and min/max mixing");
      param->setDefault(1.0);
      param->setRange(0.1, 3.0);
      param->setIncrement(0.001);
      param->setDisplayRange(0.1, 3.0);
      param->setDoubleType(OFX::eDoubleTypeScale);
      addToPage(param);
    }

    // ========== ADVANCED PAGE ==========
    // Darken/Lighten, Replace, Channel Removal, diagnostic preview

    // Channel mixing controls
    {
      OFX::ChoiceParamDescriptor *param =
          p_Desc.defineChoiceParam("redDarkenWith");
      param->setLabels("🔴🌙 Red Darken", "🔴🌙 Red Darken", "🔴🌙 Red Darken");
      param->setScriptName("redDarkenWith");
      setPhoenixLabel(param, "Red Darken");
      param->appendOption("None");
      param->appendOption("With Green");
      param->appendOption("With Blue");
      param->setDefault(0);
      param->setHint("Red takes darker value");
      addToPage(param);
    }

    {
      OFX::ChoiceParamDescriptor *param =
          p_Desc.defineChoiceParam("redLightenWith");
      param->setLabels("🔴☀️ Red Lighten", "🔴☀️ Red Lighten", "🔴☀️ Red Lighten");
      param->setScriptName("redLightenWith");
      setPhoenixLabel(param, "Red Lighten");
      param->appendOption("None");
      param->appendOption("With Green");
      param->appendOption("With Blue");
      param->setDefault(0);
      param->setHint("Red takes lighter value");
      addToPage(param);
    }

    {
      OFX::ChoiceParamDescriptor *param =
          p_Desc.defineChoiceParam("greenDarkenWith");
      param->setLabels("🟢🌙 Green Darken", "🟢🌙 Green Darken",
                       "🟢🌙 Green Darken");
      param->setScriptName("greenDarkenWith");
      setPhoenixLabel(param, "Green Darken");
      param->appendOption("None");
      param->appendOption("With Red");
      param->appendOption("With Blue");
      param->setDefault(0);
      param->setHint("Green takes darker value");
      addToPage(param);
    }

    {
      OFX::ChoiceParamDescriptor *param =
          p_Desc.defineChoiceParam("greenLightenWith");
      param->setLabels("🟢☀️ Green Lighten", "🟢☀️ Green Lighten",
                       "🟢☀️ Green Lighten");
      param->setScriptName("greenLightenWith");
      setPhoenixLabel(param, "Green Lighten");
      param->appendOption("None");
      param->appendOption("With Red");
      param->appendOption("With Blue");
      param->setDefault(0);
      param->setHint("Green takes lighter value");
      addToPage(param);
    }

    {
      OFX::ChoiceParamDescriptor *param =
          p_Desc.defineChoiceParam("blueDarkenWith");
      param->setLabels("🔵🌙 Blue Darken", "🔵🌙 Blue Darken",
                       "🔵🌙 Blue Darken");
      param->setScriptName("blueDarkenWith");
      setPhoenixLabel(param, "Blue Darken");
      param->appendOption("None");
      param->appendOption("With Red");
      param->appendOption("With Green");
      param->setDefault(0);
      param->setHint("Blue takes darker value");
      addToPage(param);
    }

    {
      OFX::ChoiceParamDescriptor *param =
          p_Desc.defineChoiceParam("blueLightenWith");
      param->setLabels("🔵☀️ Blue Lighten", "🔵☀️ Blue Lighten",
                       "🔵☀️ Blue Lighten");
      param->setScriptName("blueLightenWith");
      setPhoenixLabel(param, "Blue Lighten");
      param->appendOption("None");
      param->appendOption("With Red");
      param->appendOption("With Green");
      param->setDefault(0);
      param->setHint("Blue takes lighter value");
      addToPage(param);
    }

    // Channel operations
    {
      OFX::ChoiceParamDescriptor *param =
          p_Desc.defineChoiceParam("copyRedSource");
      param->setLabels("🔴↔ Replace Red", "🔴↔ Replace Red", "🔴↔ Replace Red");
      param->setScriptName("copyRedSource");
      setPhoenixLabel(param, "Replace Red");
      param->appendOption("None");
      param->appendOption("With Green");
      param->appendOption("With Blue");
      param->setDefault(0);
      param->setHint("Copy other channel into red");
      addToPage(param);
    }

    {
      OFX::ChoiceParamDescriptor *param =
          p_Desc.defineChoiceParam("copyGreenSource");
      param->setLabels("🟢↔ Replace Green", "🟢↔ Replace Green",
                       "🟢↔ Replace Green");
      param->setScriptName("copyGreenSource");
      setPhoenixLabel(param, "Replace Green");
      param->appendOption("None");
      param->appendOption("With Red");
      param->appendOption("With Blue");
      param->setDefault(0);
      param->setHint("Copy other channel into green");
      addToPage(param);
    }

    {
      OFX::ChoiceParamDescriptor *param =
          p_Desc.defineChoiceParam("copyBlueSource");
      param->setLabels("🔵↔ Replace Blue", "🔵↔ Replace Blue",
                       "🔵↔ Replace Blue");
      param->setScriptName("copyBlueSource");
      setPhoenixLabel(param, "Replace Blue");
      param->appendOption("None");
      param->appendOption("With Red");
      param->appendOption("With Green");
      param->setDefault(0);
      param->setHint("Copy other channel into blue");
      addToPage(param);
    }

    {
      OFX::ChoiceParamDescriptor *param =
          p_Desc.defineChoiceParam("channelRemovalMode");
      param->setLabels("🗑️ Channel Removal", "🗑️ Channel Removal",
                       "🗑️ Channel Removal");
      param->setScriptName("channelRemovalMode");
      setPhoenixLabel(param, "Channel Removal");
      param->appendOption("None");
      param->appendOption("Remove Red");
      param->appendOption("Remove Green");
      param->appendOption("Remove Blue");
      param->appendOption("Remove All");
      param->setDefault(0);
      param->setHint("Mute channel(s) for check");
      addToPage(param);
    }

    // Diagnostic log preview. The legacy parameter ID is retained for grades.
    {
      OFX::BooleanParamDescriptor *param =
          p_Desc.defineBooleanParam("outputToCineon");
      param->setLabels("🔎 Diagnostic Log Preview", "🔎 Diagnostic Log Preview",
                       "Diagnostic Log Preview");
      param->setScriptName("outputToCineon");
      setPhoenixLabel(param, "Diagnostic Log Preview");
      param->setHint("Monotonic display compression for inspection; not a delivery transform");
      param->setDefault(false);
      addProParam(param);
    }

    // Channel Isolation (new in v1.6.0) - placed at end so users can preview any setting's effect
    {
      OFX::ChoiceParamDescriptor *param =
          p_Desc.defineChoiceParam("channelIsolation");
      param->setLabels("👁️ Channel Preview", "👁️ Channel Preview",
                       "Channel Preview");
      param->setScriptName("channelIsolation");
      setPhoenixLabel(param, "Channel Preview");
      param->appendOption("Normal");
      param->appendOption("Red Only");
      param->appendOption("Green Only");
      param->appendOption("Blue Only");
      param->setDefault(0);
      param->setHint("Isolate single channel for preview");
      addToPage(param);
    }

    // ========== PRESETS PAGE ==========
    // Preset selection and management

    // Presets Section (grouped together at bottom)
    {
      OFX::BooleanParamDescriptor *param =
          p_Desc.defineBooleanParam("presetTonalOnly");
      param->setLabels("🧩 Preset Tonal Only", "🧩 Preset Tonal Only",
                       "Preset Tonal Only");
      param->setScriptName("presetTonalOnly");
      setPhoenixLabel(param, "Preset Tonal Only");
      param->setDefault(false);
      param->setHint("Keep a built-in preset's tonal recipe without its optional Blue Darken assistance");
      addToPage(param);
    }

    // Preset selector - Includes built-in presets and custom presets
    {
      OFX::ChoiceParamDescriptor *param = p_Desc.defineChoiceParam("presetMode");
      param->setLabels("Preset", "Preset", "Preset");
      setPhoenixLabel(param, "Preset");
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
      // Wrap in try-catch to prevent plugin load failures if template enumeration fails
      // (e.g., file system access issues in some hosts like Natron)
      try {
        std::vector<std::string> customTemplates = TemplateManager::listCustomTemplates();
        for (const auto& templateName : customTemplates) {
          param->appendOption(templateName);
        }
      } catch (const std::exception& e) {
        OFX::Log::print("[FadedBalancerUnified] describeInContext: Failed to enumerate custom templates during plugin load: %s. Plugin will load without custom presets.", e.what());
      } catch (...) {
        OFX::Log::print("[FadedBalancerUnified] describeInContext: Unknown error enumerating custom templates during plugin load. Plugin will load without custom presets.");
      }

      param->setDefault(1); // Default to "None" (was 0, now 1 since Custom is 0)
      param->setHint("Select a preset. Built-in presets and custom saved presets are listed together.");
      addToPage(param);
    }

    // Preset Management Section
    {
      OFX::StringParamDescriptor *param =
          p_Desc.defineStringParam("saveTemplateName");
      param->setLabels("💾 Preset Name", "💾 Preset Name", "💾 Preset Name");
      param->setScriptName("saveTemplateName");
      setPhoenixLabel(param, "Preset Name");
      param->setHint("Name for saving current settings as a custom preset");
      param->setDefault("");
      param->setStringType(OFX::eStringTypeSingleLine);
      addToPage(param);
    }

    {
      OFX::PushButtonParamDescriptor *param =
          p_Desc.definePushButtonParam("saveTemplate");
      param->setLabels("💾 Save Preset", "💾 Save Preset", "💾 Save Preset");
      param->setScriptName("saveTemplate");
      setPhoenixLabel(param, "Save Preset");
      param->setHint("Save current settings as a custom preset. The preset will appear in the main Preset dropdown above after reloading the plugin.");
      addToPage(param);
    }

    // About — version, credits, short message. Group + separate lines so hosts can show each clearly.
    {
      OFX::GroupParamDescriptor *grp = p_Desc.defineGroupParam("aboutGroup");
      grp->setLabels("About", "About", "About");
      grp->setHint("Plugin version and credits.");
      grp->setOpen(true);
      addToPage(grp);

      OFX::StringParamDescriptor *v = p_Desc.defineStringParam("aboutVersion");
      v->setParent(*grp);
      v->setLabels("Version", "Version", "Version");
      v->setScriptName("aboutVersion");
      v->setStringType(OFX::eStringTypeLabel);
      v->setDefault("v1.7.0");
      v->setAnimates(false);
      v->setEnabled(false);
      addToPage(v);

      OFX::StringParamDescriptor *by = p_Desc.defineStringParam("aboutBy");
      by->setParent(*grp);
      by->setLabels("By", "By", "By");
      by->setScriptName("aboutBy");
      by->setStringType(OFX::eStringTypeLabel);
      by->setDefault("Fabio Bedoya");
      by->setAnimates(false);
      by->setEnabled(false);
      addToPage(by);

      OFX::StringParamDescriptor *msg = p_Desc.defineStringParam("aboutMessage");
      msg->setParent(*grp);
      msg->setLabels("Message", "Message", "Message");
      msg->setScriptName("aboutMessage");
      msg->setStringType(OFX::eStringTypeLabel);
      msg->setDefault("—");  // Replaced per-instance in constructor
      msg->setAnimates(false);
      msg->setEnabled(false);
      addToPage(msg);
    }

    OFX::Log::print("[FadedBalancerUnified] Factory::describeInContext() - All parameters defined, context description completed");
  }


  virtual ImageEffect *createInstance(OfxImageEffectHandle p_Handle,
                                      ContextEnum p_Context) {
    OFX::Log::print("[FadedBalancerUnified] Factory::createInstance() - Creating plugin instance");
    OFX::Log::print("[FadedBalancerUnified] Factory::createInstance() - Context: %d", (int)p_Context);
    try {
      FadedBalancerUnified* instance = new FadedBalancerUnified(p_Handle);
      OFX::Log::print("[FadedBalancerUnified] Factory::createInstance() - Plugin instance created successfully");
      return instance;
    } catch (const std::exception& e) {
      OFX::Log::error(true, "[FadedBalancerUnified] Factory::createInstance() - Exception during instance creation: %s", e.what());
      throw;
    } catch (...) {
      OFX::Log::error(true, "[FadedBalancerUnified] Factory::createInstance() - Unknown exception during instance creation");
      throw;
    }
  }
};

void OFX::Plugin::getPluginIDs(OFX::PluginFactoryArray &p_FactoryArray) {
  // Initialize logging as early as possible
  configureLogFile();
  OFX::Log::open();
  OFX::Log::print("========================================");
  OFX::Log::print("[FadedBalancerUnified] getPluginIDs() - Plugin discovery started");
  OFX::Log::print("[FadedBalancerUnified] getPluginIDs() - Plugin ID: %s", kPluginIdentifier);
  OFX::Log::print("[FadedBalancerUnified] getPluginIDs() - Version: %d.%d", kPluginVersionMajor, kPluginVersionMinor);

  // Instantiate factory with explicit ID and version (matching Edge Hair Removal pattern)
  // This ensures proper initialization order and compatibility with all hosts
  static FadedBalancerUnifiedFactory p_Factory(
      kPluginIdentifier, kPluginVersionMajor, kPluginVersionMinor);
  p_FactoryArray.push_back(&p_Factory);

  OFX::Log::print("[FadedBalancerUnified] getPluginIDs() - Factory registered, plugin discovery completed");
}

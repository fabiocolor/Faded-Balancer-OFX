/*
 FadedBalancerPro_Unified.cpp
 Faded Balancer PRO - Unified Multi-GPU Implementation
 Supports: CUDA, Metal, OpenCL, and CPU fallback
 Copyright (c) 2024 Fabio Color. All rights reserved.
*/

// Prevent Windows min/max macro conflicts
#define NOMINMAX
#ifdef __APPLE__
#define GL_SILENCE_DEPRECATION
#endif

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <limits>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
#include <map>
#include <mutex>

#ifndef _WIN32
#include <sys/stat.h>
#include <pwd.h>
#include <unistd.h>
#include <dirent.h>
#include <dlfcn.h>
#endif

#ifdef _WIN32
#include <windows.h>
#include <shlobj.h>
#include <direct.h>

static std::wstring utf8ToWideWin(const std::string &s) {
  if (s.empty()) return {};
  const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
  if (n <= 0) return {};
  std::wstring out(size_t(n), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), out.data(), n);
  return out;
}

static std::string wideToUtf8Win(const std::wstring &w) {
  if (w.empty()) return {};
  const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
  if (n <= 0) return {};
  std::string out(size_t(n), '\0');
  WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), out.data(), n, nullptr, nullptr);
  return out;
}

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

#include "FadedBalancerDensitySolver.h"
#include "FadedBalancerReelMemory.h"

// Status suffix when the reel store could not use its file.
static std::string reelSummaryTail(const fbreel::Snapshot &snap) {
  if (!snap.persisted) return " - memory only: " + snap.note;
  if (!snap.note.empty()) return " - " + snap.note;
  return std::string();
}
#include "FadedBalancerMatch.h"
#include "FadedBalancerReferenceSampling.h"
#include "FadedBalancerShotGrade.h"
#include "FadedBalancerFileDialog.h"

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
  "Film colour balancing with targeted patches, whole-frame reference matching, and automated optical-density unfading. " \
  "Uses the GPU render backend supplied by the OFX host (CUDA, Metal, or "     \
  "OpenCL), or a self-managed CUDA/OpenCL bridge when the host supplies CPU "  \
  "image buffers."
#ifdef FADED_BALANCER_PLUGIN_IDENTIFIER
#define kPluginIdentifier FADED_BALANCER_PLUGIN_IDENTIFIER
#else
#define kPluginIdentifier "com.fabiocolor.FadedBalancer"
#endif
#define kPluginVersionMajor 1
#define kPluginVersionMinor 10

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
#ifdef FADED_BALANCER_PLUGIN_IDENTIFIER
    // Isolated host tests must not enumerate or write the operator's presets.
    if (const char *testDirectory = std::getenv("FADED_BALANCER_TEST_PRESETS"))
      if (*testDirectory) return testDirectory;
#endif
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
      wchar_t wpath[MAX_PATH];
      if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_MYDOCUMENTS, NULL, SHGFP_TYPE_CURRENT, wpath))) {
        std::wstring base(wpath);
        std::wstring parentDir = base + L"\\FadedBalancerPro";
        std::wstring dir = parentDir + L"\\Templates";
        CreateDirectoryW(parentDir.c_str(), nullptr);
        CreateDirectoryW(dir.c_str(), nullptr);
        return wideToUtf8Win(dir);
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

      std::ostringstream file;
      file.imbue(std::locale::classic());
      file.precision(std::numeric_limits<double>::max_digits10);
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
        if (templateData.doubleParams.count(p.first)) continue;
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
      const std::string jsonOut = file.str();
#ifdef _WIN32
      const std::wstring wfp = utf8ToWideWin(filepath);
      FILE *fp = wfp.empty() ? nullptr : _wfopen(wfp.c_str(), L"wb");
#else
      FILE *fp = std::fopen(filepath.c_str(), "wb");
#endif
      if (!fp) {
        errorMsg = "Failed to create template file";
        OFX::Log::error(true, "[TemplateManager] saveTemplate: Failed to open file for writing: %s", filepath.c_str());
        return false;
      }
      const bool okWrite = std::fwrite(jsonOut.data(), 1, jsonOut.size(), fp) == jsonOut.size();
      const bool okClose = std::fclose(fp) == 0;
      if (!okWrite || !okClose) {
        errorMsg = "Failed to write template file";
        OFX::Log::error(true, "[TemplateManager] saveTemplate: Write failed: %s", filepath.c_str());
        return false;
      }
      OFX::Log::print("[TemplateManager] saveTemplate: Successfully saved template '%s' to %s (%zu double, %zu int, %zu bool params)",
                      templateData.name.c_str(), filepath.c_str(),
                      templateData.doubleParams.size(), templateData.intParams.size(), templateData.boolParams.size());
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
#ifdef _WIN32
      const std::wstring wfp = utf8ToWideWin(filepath);
      FILE *fp = wfp.empty() ? nullptr : _wfopen(wfp.c_str(), L"rb");
#else
      FILE *fp = std::fopen(filepath.c_str(), "rb");
#endif
      if (!fp) {
        errorMsg = "Failed to open template file";
        OFX::Log::error(true, "[TemplateManager] loadTemplate: Failed to open file: %s", filepath.c_str());
        return false;
      }
      OFX::Log::print("[TemplateManager] loadTemplate: File opened successfully, reading content...");

      std::string content;
      char buf[4096];
      size_t nRead = 0;
      while ((nRead = std::fread(buf, 1, sizeof(buf), fp)) > 0) content.append(buf, nRead);
      std::fclose(fp);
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
      valueStr.erase(valueStr.find_last_not_of(" \t\r,") + 1);

      if (valueStr == "true") {
        templateData.boolParams[key] = true;
      } else if (valueStr == "false") {
        templateData.boolParams[key] = false;
      } else {
        std::istringstream number(valueStr);
        number.imbue(std::locale::classic());
        double value;
        if (!(number >> value) || !number.eof() || !std::isfinite(value)) continue;
        templateData.doubleParams[key] = value;
        // JSON numbers do not distinguish whole-valued sliders from choices.
        // Let the receiving OFX parameter consume the correct representation.
        if (std::trunc(value) == value &&
            value >= std::numeric_limits<int>::min() && value <= std::numeric_limits<int>::max())
          templateData.intParams[key] = static_cast<int>(value);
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
      WIN32_FIND_DATAW findData;
      const std::wstring wpat = utf8ToWideWin(dir + "\\*.json");
      HANDLE hFind = wpat.empty() ? INVALID_HANDLE_VALUE : FindFirstFileW(wpat.c_str(), &findData);
      if (hFind != INVALID_HANDLE_VALUE) {
        do {
          std::string filename = wideToUtf8Win(std::wstring(findData.cFileName));
          if (filename.length() > 5) {
            std::string name = filename.substr(0, filename.length() - 5);
            templates.push_back(name);
          }
        } while (FindNextFileW(hFind, &findData));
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

#ifdef _WIN32
      const std::wstring wfp = utf8ToWideWin(filepath);
      const bool removed = !wfp.empty() && _wremove(wfp.c_str()) == 0;
#else
      const bool removed = remove(filepath.c_str()) == 0;
#endif
      if (removed) {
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
#ifdef _WIN32
  HMODULE hModule = NULL;
  GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                     GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                     reinterpret_cast<LPCWSTR>(&getBundleDirectory), &hModule);
  if (hModule != NULL) {
    std::vector<wchar_t> wpath(32768, L'\0');
    DWORD len = GetModuleFileNameW(hModule, wpath.data(), DWORD(wpath.size()));
    if (len > 0 && len < wpath.size()) {
      std::string dllPath = wideToUtf8Win(std::wstring(wpath.data(), len));
      size_t pos = dllPath.find_last_of("\\/");
      if (pos != std::string::npos) {
        return dllPath.substr(0, pos);
      }
    }
  }
  return "";
#else
  // Resolve the path of THIS .ofx shared library (not the host executable!)
  // via dladdr so OpenCL kernels load cleanly on macOS and Linux.
  Dl_info info{};
  if (dladdr(reinterpret_cast<const void*>(&getBundleDirectory), &info) != 0 &&
      info.dli_fname && info.dli_fname[0] != '\0') {
    std::string libPath(info.dli_fname);
#ifdef __APPLE__
    size_t bpos = libPath.find(".ofx.bundle");
    if (bpos != std::string::npos) {
      return libPath.substr(0, bpos + 11);
    }
#endif
    size_t pos = libPath.find_last_of("/");
    if (pos != std::string::npos) {
      return libPath.substr(0, pos);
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
    searchPaths.push_back(bundleDir + "/" + filename);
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
#ifdef _WIN32
    const std::wstring wpath = utf8ToWideWin(path);
    FILE *fp = wpath.empty() ? nullptr : _wfopen(wpath.c_str(), L"rb");
#else
    FILE *fp = std::fopen(path.c_str(), "rb");
#endif
    if (fp) {
      std::string content;
      char buf[4096];
      size_t nRead = 0;
      while ((nRead = std::fread(buf, 1, sizeof(buf), fp)) > 0) content.append(buf, nRead);
      std::fclose(fp);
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
  // v1.8 Optical-Density Auto-Unfade, Guardrails & Diagnostics
  cl_int workflowMode;
  cl_int exactSourceLuma;
  cl_float autoUnfadeStrength;
  cl_float castNeutrality;
  cl_float dyeRecoveryAmount;
  cl_float shadowNoiseGuard;
  cl_float densityBaseR, densityBaseG, densityBaseB;
  cl_float densityGainR, densityGainG, densityGainB;
  cl_float densityGammaR, densityGammaG, densityGammaB;
  cl_float densityAnchorR, densityAnchorG, densityAnchorB;
  cl_float densityCrosstalk;
  cl_float dyeHealthR, dyeHealthG, dyeHealthB;
  cl_float splitWipePos;
  NeutralEndpoints balance;
  ToneBalance tone;
  ReferenceMatch reference;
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

struct FadedBalancerMetalParams {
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
  // v1.8 Optical-Density Auto-Unfade, Guardrails & Diagnostics
  int workflowMode;
  int exactSourceLuma;
  float autoUnfadeStrength;
  float castNeutrality;
  float dyeRecoveryAmount;
  float shadowNoiseGuard;
  float densityBaseR, densityBaseG, densityBaseB;
  float densityGainR, densityGainG, densityGainB;
  float densityGammaR, densityGammaG, densityGammaB;
  float densityAnchorR, densityAnchorG, densityAnchorB;
  float densityCrosstalk;
  float dyeHealthR, dyeHealthG, dyeHealthB;
  float splitWipePos;
  NeutralEndpoints balance;
  ToneBalance tone;
  ReferenceMatch reference;
};

bool RunMetalKernel(
    void *p_CmdQ, int p_Width, int p_Height,
    const FadedBalancerMetalParams &params,
    const float *p_Input, float *p_Output) {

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

  NeutralEndpoints balance{};

  ToneBalance tone{};

  ReferenceMatch reference{};

  bool referenceSplitActive = false;
  int referenceSplitX = 0;
  int referenceSplitWidth = 0;
  int referenceSplitHeight = 0;
  std::vector<float> referenceSplitRightRGBA;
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
  static float intensityToDensity(float value);
  static float densityToIntensity(float density);
  static float smoothstep01(float edge0, float edge1, float x);
  static float effectiveDensityGain(float solvedGain, float dyeRecoveryAmount,
                                    float shadowNoiseGuard, int workflowMode);
  void setAutoUnfadeParams(
      int workflowMode, bool exactSourceLuma, float autoUnfadeStrength,
      float castNeutrality, float dyeRecoveryAmount, float shadowNoiseGuard,
      float densityBaseR, float densityBaseG, float densityBaseB,
      float densityGainR, float densityGainG, float densityGainB,
      float densityGammaR, float densityGammaG, float densityGammaB,
      float densityAnchorR, float densityAnchorG, float densityAnchorB,
      float densityCrosstalk, float dyeHealthR, float dyeHealthG,
      float dyeHealthB, float splitWipePos);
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
  // v1.8 Optical-Density Auto-Unfade, Guardrails & Diagnostics
  int _workflowMode;
  bool _exactSourceLuma;
  float _autoUnfadeStrength;
  float _castNeutrality;
  float _dyeRecoveryAmount;
  float _shadowNoiseGuard;
  float _densityBaseR, _densityBaseG, _densityBaseB;
  float _densityGainR, _densityGainG, _densityGainB;
  float _densityGammaR, _densityGammaG, _densityGammaB;
  float _densityAnchorR, _densityAnchorG, _densityAnchorB;
  float _densityCrosstalk;
  float _dyeHealthR, _dyeHealthG, _dyeHealthB;
  float _splitWipePos;

  // CPU fallback functions
  float safeSignedPow(float x, float y);
  void applyDensityUnfade(float &r, float &g, float &b) const;
  void applyExactSourceLuma(float &r, float &g, float &b, float origLuma) const;
  void applyInspectionMode(float &r, float &g, float &b, float origR,
                           float origG, float origB, int localX,
                           int fullWidth) const;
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
      _gain(1.0f), _workflowMode(0), _exactSourceLuma(false),
      _autoUnfadeStrength(1.0f), _castNeutrality(1.0f),
      _dyeRecoveryAmount(1.0f), _shadowNoiseGuard(0.50f),
      _densityBaseR(0.0f), _densityBaseG(0.0f), _densityBaseB(0.0f),
      _densityGainR(1.0f), _densityGainG(1.0f), _densityGainB(1.0f),
      _densityGammaR(1.0f), _densityGammaG(1.0f), _densityGammaB(1.0f),
      _densityAnchorR(0.15f), _densityAnchorG(0.15f), _densityAnchorB(0.15f),
      _densityCrosstalk(0.0f), _dyeHealthR(1.0f), _dyeHealthG(1.0f),
      _dyeHealthB(1.0f), _splitWipePos(0.5f) {}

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
  // Invoke the CPU multithreaded path directly so host GPU flags on non-float
  // or RGB host images cannot re-enter zero-copy float RGBA GPU kernels.
  preProcess();
  multiThread();
  postProcess();
}

////////////////////////////////////////////////////////////////////////////////
// CUDA GPU PROCESSING
////////////////////////////////////////////////////////////////////////////////

#ifdef WITH_CUDA
cudaError_t FadedBalancerUnifiedProcessor::invokeCUDAKernel(
    void *stream, int width, int height, const float *input, float *output) {
  FadedBalancerCUDAParams params{};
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
  params.preserveLuminance = _preserveLuminance;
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
  params.outputToCineon = _outputToCineon;
  params.gain = 1.0f;
  params.workflowMode = _workflowMode;
  params.exactSourceLuma = _exactSourceLuma ? 1 : 0;
  params.autoUnfadeStrength = _autoUnfadeStrength;
  params.castNeutrality = _castNeutrality;
  params.dyeRecoveryAmount = _dyeRecoveryAmount;
  params.shadowNoiseGuard = _shadowNoiseGuard;
  params.densityBaseR = _densityBaseR;
  params.densityBaseG = _densityBaseG;
  params.densityBaseB = _densityBaseB;
  params.densityGainR = _densityGainR;
  params.densityGainG = _densityGainG;
  params.densityGainB = _densityGainB;
  params.densityGammaR = _densityGammaR;
  params.densityGammaG = _densityGammaG;
  params.densityGammaB = _densityGammaB;
  params.densityAnchorR = _densityAnchorR;
  params.densityAnchorG = _densityAnchorG;
  params.densityAnchorB = _densityAnchorB;
  params.densityCrosstalk = _densityCrosstalk;
  params.dyeHealthR = _dyeHealthR;
  params.dyeHealthG = _dyeHealthG;
  params.dyeHealthB = _dyeHealthB;
  params.splitWipePos = _splitWipePos;
  params.balance = balance;
  params.tone = tone;
  params.reference = reference;
  return RunCUDAKernel(stream, width, height, &params, input, output);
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

  if (referenceSplitActive && referenceSplitWidth > 0 &&
      referenceSplitHeight == height && referenceSplitX >= 0 &&
      referenceSplitX + referenceSplitWidth <= width &&
      referenceSplitRightRGBA.size() ==
          static_cast<size_t>(referenceSplitWidth) * static_cast<size_t>(height) * 4u) {
    const size_t dstPitch = static_cast<size_t>(width) * 4u * sizeof(float);
    const size_t srcPitch = static_cast<size_t>(referenceSplitWidth) * 4u * sizeof(float);
    cudaError_t copyErr = cudaMemcpy2DAsync(
        output + static_cast<size_t>(referenceSplitX) * 4u, dstPitch,
        referenceSplitRightRGBA.data(), srcPitch, srcPitch,
        static_cast<size_t>(height), cudaMemcpyHostToDevice,
        (cudaStream_t)_pCudaStream);
    if (copyErr != cudaSuccess) {
      OFX::Log::error(true, "[FadedBalancerUnifiedProcessor] processImagesCUDA: Reference split copy failed: %s",
                      cudaGetErrorString(copyErr));
      OFX::throwSuiteStatusException(kOfxStatFailed);
    }
  }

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
    cudaGetLastError();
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
  if (referenceSplitActive && referenceSplitWidth > 0 &&
      referenceSplitRightRGBA.size() ==
          static_cast<size_t>(referenceSplitWidth) * static_cast<size_t>(referenceSplitHeight) * 4u) {
    const OfxRectI sb = _srcImg->getBounds();
    for (int row = 0; row < height; ++row) {
      const int ly = (_renderWindow.y1 + row) - sb.y1;
      if (ly < 0 || ly >= referenceSplitHeight) continue;
      for (int col = 0; col < width; ++col) {
        const int lx = (_renderWindow.x1 + col) - sb.x1;
        if (lx < referenceSplitX || lx >= referenceSplitX + referenceSplitWidth) continue;
        const float *sp = referenceSplitRightRGBA.data() +
            (static_cast<size_t>(ly) * referenceSplitWidth + (lx - referenceSplitX)) * 4u;
        float *dp = hostOutput.data() + (static_cast<size_t>(row) * width + col) * 4u;
        dp[0] = sp[0]; dp[1] = sp[1]; dp[2] = sp[2]; dp[3] = sp[3];
      }
    }
  }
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

  FadedBalancerMetalParams params{};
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
  params.gain = _gain;
  params.workflowMode = _workflowMode;
  params.exactSourceLuma = _exactSourceLuma ? 1 : 0;
  params.autoUnfadeStrength = _autoUnfadeStrength;
  params.castNeutrality = _castNeutrality;
  params.dyeRecoveryAmount = _dyeRecoveryAmount;
  params.shadowNoiseGuard = _shadowNoiseGuard;
  params.densityBaseR = _densityBaseR;
  params.densityBaseG = _densityBaseG;
  params.densityBaseB = _densityBaseB;
  params.densityGainR = _densityGainR;
  params.densityGainG = _densityGainG;
  params.densityGainB = _densityGainB;
  params.densityGammaR = _densityGammaR;
  params.densityGammaG = _densityGammaG;
  params.densityGammaB = _densityGammaB;
  params.densityAnchorR = _densityAnchorR;
  params.densityAnchorG = _densityAnchorG;
  params.densityAnchorB = _densityAnchorB;
  params.densityCrosstalk = _densityCrosstalk;
  params.dyeHealthR = _dyeHealthR;
  params.dyeHealthG = _dyeHealthG;
  params.dyeHealthB = _dyeHealthB;
  params.splitWipePos = _splitWipePos;
  params.balance = balance;
  params.tone = tone;
  params.reference = reference;

  const bool completed = RunMetalKernel(
      metalCmdQueue, width, height, params, input, output);

  if (!completed) {
    OFX::Log::error(true, "[FadedBalancerUnifiedProcessor] processImagesMetal: Metal kernel failed");
    OFX::throwSuiteStatusException(kOfxStatFailed);
  }

  if (referenceSplitActive && referenceSplitWidth > 0 &&
      referenceSplitHeight == height && referenceSplitX >= 0 &&
      referenceSplitX + referenceSplitWidth <= width &&
      referenceSplitRightRGBA.size() ==
          static_cast<size_t>(referenceSplitWidth) * static_cast<size_t>(height) * 4u) {
    id<MTLCommandQueue> queue = static_cast<id<MTLCommandQueue>>(metalCmdQueue);
    id<MTLDevice> device = queue.device;
    id<MTLBuffer> dstDeviceBuf = reinterpret_cast<id<MTLBuffer>>(output);
    const NSUInteger totalBytes =
        static_cast<NSUInteger>(referenceSplitRightRGBA.size() * sizeof(float));
    id<MTLBuffer> staging = [device newBufferWithBytes:referenceSplitRightRGBA.data()
                                                length:totalBytes
                                               options:MTLResourceStorageModeShared];
    id<MTLCommandBuffer> blitCmd = [queue commandBuffer];
    id<MTLBlitCommandEncoder> blit = blitCmd ? [blitCmd blitCommandEncoder] : nil;
    if (staging && blitCmd && blit) {
      const NSUInteger rowBytes = static_cast<NSUInteger>(referenceSplitWidth) * 4u * sizeof(float);
      const NSUInteger dstStride = static_cast<NSUInteger>(width) * 4u * sizeof(float);
      const NSUInteger dstColOff = static_cast<NSUInteger>(referenceSplitX) * 4u * sizeof(float);
      for (int y = 0; y < height; ++y) {
        [blit copyFromBuffer:staging
                sourceOffset:static_cast<NSUInteger>(y) * rowBytes
                    toBuffer:dstDeviceBuf
           destinationOffset:static_cast<NSUInteger>(y) * dstStride + dstColOff
                        size:rowBytes];
      }
      [blit endEncoding];
      [blitCmd commit];
      [blitCmd waitUntilCompleted];
      [staging release];
      if (blitCmd.status == MTLCommandBufferStatusError) {
        OFX::Log::error(true, "[FadedBalancerUnifiedProcessor] processImagesMetal: Reference split blit failed");
        OFX::throwSuiteStatusException(kOfxStatFailed);
      }
    } else {
      if (staging) [staging release];
    }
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

float FadedBalancerUnifiedProcessor::intensityToDensity(float value) {
  return fbdensity::intensityToDensity(value);
}

float FadedBalancerUnifiedProcessor::densityToIntensity(float density) {
  return fbdensity::densityToIntensity(density);
}

float FadedBalancerUnifiedProcessor::smoothstep01(float edge0, float edge1,
                                                  float x) {
  return fbdensity::smoothstep01(edge0, edge1, x);
}

float FadedBalancerUnifiedProcessor::effectiveDensityGain(
    float solvedGain, float dyeRecoveryAmount, float shadowNoiseGuard,
    int workflowMode) {
  return fbdensity::effectiveDensityGain(solvedGain, dyeRecoveryAmount,
                                         shadowNoiseGuard, workflowMode);
}

void FadedBalancerUnifiedProcessor::applyDensityUnfade(float &r, float &g,
                                                       float &b) const {
  fbdensity::UnfadeSettings s;
  s.workflowMode = _workflowMode;
  s.strength = _autoUnfadeStrength;
  s.neutrality = _castNeutrality;
  s.recovery = _dyeRecoveryAmount;
  s.guard = _shadowNoiseGuard;
  s.base[0] = _densityBaseR; s.base[1] = _densityBaseG; s.base[2] = _densityBaseB;
  s.gain[0] = _densityGainR; s.gain[1] = _densityGainG; s.gain[2] = _densityGainB;
  s.gamma[0] = _densityGammaR; s.gamma[1] = _densityGammaG; s.gamma[2] = _densityGammaB;
  s.anchor[0] = _densityAnchorR; s.anchor[1] = _densityAnchorG; s.anchor[2] = _densityAnchorB;
  s.crosstalk = _densityCrosstalk;
  s.tone = tone;
  fbdensity::applyDensityUnfade(s, r, g, b);
}

void FadedBalancerUnifiedProcessor::applyExactSourceLuma(float &r, float &g,
                                                         float &b,
                                                         float origLuma) const {
  if (!_exactSourceLuma) return;
  float curLuma = r * 0.2126f + g * 0.7152f + b * 0.0722f;
  float deltaY = origLuma - curLuma;
  if (!std::isfinite(deltaY)) return;
  r += deltaY;
  g += deltaY;
  b += deltaY;
}

void FadedBalancerUnifiedProcessor::applyInspectionMode(
    float &r, float &g, float &b, float origR, float origG, float origB,
    int localX, int fullWidth) const {
  if (_channelIsolation == 1) {
    g = b = r;
  } else if (_channelIsolation == 2) {
    r = b = g;
  } else if (_channelIsolation == 3) {
    r = g = b;
  } else if (_channelIsolation == 4) {
    float pos = std::max(0.0f, std::min(_splitWipePos, 1.0f));
    int splitX = static_cast<int>(pos * static_cast<float>(fullWidth));
    if (std::abs(localX - splitX) <= 1) {
      r = g = b = 0.85f;
    } else if (localX < splitX) {
      r = origR;
      g = origG;
      b = origB;
    }
  } else if (_channelIsolation == 5 || _channelIsolation == 7) {
    float origLuma = origR * 0.2126f + origG * 0.7152f + origB * 0.0722f;
    float lumaRel = smoothstep01(0.01f, 0.14f, std::max(0.0f, origLuma));
    float maxChan = std::max(origR, std::max(origG, origB));
    float clipRel = 1.0f - smoothstep01(0.95f, 1.05f, maxChan);
    float minHealth = std::max(
        0.0f, std::min(1.0f, std::min(_dyeHealthR, std::min(_dyeHealthG, _dyeHealthB))));
    float rec = std::max(0.0f, std::min(_dyeRecoveryAmount, 1.5f));
    float guard = std::max(0.0f, std::min(_shadowNoiseGuard, 1.0f));
    float gR = effectiveDensityGain(_densityGainR, rec, guard, _workflowMode);
    float gG = effectiveDensityGain(_densityGainG, rec, guard, _workflowMode);
    float gB = effectiveDensityGain(_densityGainB, rec, guard, _workflowMode);
    float maxEffGain = std::max(gR, std::max(gG, gB));
    float gainRel = std::max(
        0.15f, std::min(1.0f, 1.0f / std::max(1.0f, 0.5f * (maxEffGain + 1.0f))));
    float rgSpread = std::abs(origR - origG) / std::max(0.08f, std::abs(origLuma));
    float evidence = std::max(
        0.0f, std::min(1.0f,
            lumaRel * clipRel * (0.55f * minHealth + 0.45f * gainRel) *
            (0.75f + 0.25f * std::min(1.0f, rgSpread * 2.5f))));
    if (_channelIsolation == 7) {
      r = g = b = evidence;
    } else {
      float hR, hG, hB;
      if (lumaRel < 0.25f) {
        hR = 0.12f; hG = 0.24f; hB = 0.65f;
      } else if (clipRel < 0.25f) {
        hR = 0.95f; hG = 0.25f; hB = 0.85f;
      } else if (evidence < 0.40f) {
        float t = evidence / 0.40f;
        hR = 0.88f; hG = 0.18f + 0.50f * t; hB = 0.18f - 0.04f * t;
      } else if (evidence < 0.72f) {
        float t = (evidence - 0.40f) / 0.32f;
        hR = 0.92f - 0.78f * t; hG = 0.68f + 0.10f * t; hB = 0.14f + 0.34f * t;
      } else {
        hR = 0.14f; hG = 0.78f; hB = 0.48f;
      }
      float baseLuma = std::max(0.0f, std::min(origLuma, 1.0f));
      r = baseLuma * 0.35f + hR * 0.65f;
      g = baseLuma * 0.35f + hG * 0.65f;
      b = baseLuma * 0.35f + hB * 0.65f;
    }
  } else if (_channelIsolation == 6) {
    float origLuma = origR * 0.2126f + origG * 0.7152f + origB * 0.0722f;
    float curLuma = r * 0.2126f + g * 0.7152f + b * 0.0722f;
    r = 0.5f + ((r - curLuma) - (origR - origLuma)) * 5.0f;
    g = 0.5f + ((g - curLuma) - (origG - origLuma)) * 5.0f;
    b = 0.5f + ((b - curLuma) - (origB - origLuma)) * 5.0f;
  }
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
  params.workflowMode = _workflowMode;
  params.exactSourceLuma = _exactSourceLuma ? 1 : 0;
  params.autoUnfadeStrength = _autoUnfadeStrength;
  params.castNeutrality = _castNeutrality;
  params.dyeRecoveryAmount = _dyeRecoveryAmount;
  params.shadowNoiseGuard = _shadowNoiseGuard;
  params.densityBaseR = _densityBaseR;
  params.densityBaseG = _densityBaseG;
  params.densityBaseB = _densityBaseB;
  params.densityGainR = _densityGainR;
  params.densityGainG = _densityGainG;
  params.densityGainB = _densityGainB;
  params.densityGammaR = _densityGammaR;
  params.densityGammaG = _densityGammaG;
  params.densityGammaB = _densityGammaB;
  params.densityAnchorR = _densityAnchorR;
  params.densityAnchorG = _densityAnchorG;
  params.densityAnchorB = _densityAnchorB;
  params.densityCrosstalk = _densityCrosstalk;
  params.dyeHealthR = _dyeHealthR;
  params.dyeHealthG = _dyeHealthG;
  params.dyeHealthB = _dyeHealthB;
  params.splitWipePos = _splitWipePos;
  params.balance = balance;
  params.tone = tone;
  params.reference = reference;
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

  if (referenceSplitActive && referenceSplitWidth > 0 &&
      referenceSplitHeight == height && referenceSplitX >= 0 &&
      referenceSplitX + referenceSplitWidth <= width &&
      referenceSplitRightRGBA.size() ==
          static_cast<size_t>(referenceSplitWidth) * static_cast<size_t>(height) * 4u) {
    const size_t dstOrigin[3] = {static_cast<size_t>(referenceSplitX) * 4u * sizeof(float), 0, 0};
    const size_t srcOrigin[3] = {0, 0, 0};
    const size_t region[3] = {static_cast<size_t>(referenceSplitWidth) * 4u * sizeof(float),
                              static_cast<size_t>(height), 1};
    err = clEnqueueWriteBufferRect(
        queue, output, CL_TRUE, dstOrigin, srcOrigin, region,
        static_cast<size_t>(width) * 4u * sizeof(float), 0,
        static_cast<size_t>(referenceSplitWidth) * 4u * sizeof(float), 0,
        referenceSplitRightRGBA.data(), 0, nullptr, nullptr);
    if (err != CL_SUCCESS) {
      OFX::Log::error(true, "[FadedBalancerUnifiedProcessor] processImagesOpenCL: Reference split copy failed: %s",
                      getOpenCLErrorString(err));
      clReleaseMemObject(paramsBuffer);
      clReleaseKernel(kernel);
      OFX::throwSuiteStatusException(kOfxStatFailed);
    }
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
  if (referenceSplitActive && referenceSplitWidth > 0 &&
      referenceSplitRightRGBA.size() ==
          static_cast<size_t>(referenceSplitWidth) * static_cast<size_t>(referenceSplitHeight) * 4u) {
    const OfxRectI sb = _srcImg->getBounds();
    for (int row = 0; row < height; ++row) {
      const int ly = (_renderWindow.y1 + row) - sb.y1;
      if (ly < 0 || ly >= referenceSplitHeight) continue;
      for (int col = 0; col < width; ++col) {
        const int lx = (_renderWindow.x1 + col) - sb.x1;
        if (lx < referenceSplitX || lx >= referenceSplitX + referenceSplitWidth) continue;
        const float *sp = referenceSplitRightRGBA.data() +
            (static_cast<size_t>(ly) * referenceSplitWidth + (lx - referenceSplitX)) * 4u;
        float *dp = hostOutput.data() + (static_cast<size_t>(row) * width + col) * 4u;
        dp[0] = sp[0]; dp[1] = sp[1]; dp[2] = sp[2]; dp[3] = sp[3];
      }
    }
  }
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

  const OfxRectI srcBounds = _srcImg->getBounds();
  const int fullWidth = std::max(1, srcBounds.x2 - srcBounds.x1);

  for (int y = p_ProcWindow.y1; y < p_ProcWindow.y2; ++y) {
    if (_effect.abort())
      break;

    for (int x = p_ProcWindow.x1; x < p_ProcWindow.x2; ++x) {
      void *srcPixPtr = _srcImg ? _srcImg->getPixelAddress(x, y) : nullptr;
      void *dstPixPtr = _dstImg->getPixelAddress(x, y);

      if (srcPixPtr && dstPixPtr) {
        if (referenceSplitActive) {
          const int lx = x - srcBounds.x1;
          const int ly = y - srcBounds.y1;
          if (lx >= referenceSplitX && lx < referenceSplitX + referenceSplitWidth &&
              ly >= 0 && ly < referenceSplitHeight) {
            const float *sp = referenceSplitRightRGBA.data() +
                (static_cast<size_t>(ly) * referenceSplitWidth + (lx - referenceSplitX)) * 4u;
            const float splitRGBA[4] = {sp[0], sp[1], sp[2], sp[3]};
            if (!writeHostPixelFromFloat(dstPixPtr, dstBitDepth, dstComponents, splitRGBA))
              OFX::throwSuiteStatusException(kOfxStatErrUnsupported);
            continue;
          }
        }
        float r, g, b, a;
        float sourceRGBA[4];
        if (!readHostPixelAsFloat(srcPixPtr, srcBitDepth, srcComponents,
                                  sourceRGBA))
          OFX::throwSuiteStatusException(kOfxStatErrUnsupported);
        const float origR = sourceRGBA[0];
        const float origG = sourceRGBA[1];
        const float origB = sourceRGBA[2];
        const float origLuma = origR * 0.2126f + origG * 0.7152f + origB * 0.0722f;
        r = origR;
        g = origG;
        b = origB;
        a = sourceRGBA[3];

        // Stage 0a: optical-density multi-channel unfade + guardrails.
        applyDensityUnfade(r, g, b);
        // Stage 0b: Neutral Black & White. Balance first; targeted matching
        // keys on this balanced colour.
        {
          const MatchPixel balanced = applyNeutralEndpoints(&balance, r, g, b);
          r = balanced.r;
          g = balanced.g;
          b = balanced.b;
        }
        const float keyR = r, keyG = g, keyB = b;

        // Stage 0b: progressive two-point recovery in the input domain.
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

        // Step 8b: Exact Source-Luminance Contract (optional)
        applyExactSourceLuma(r, g, b, origLuma);
        const MatchPixel matched = applyReferenceMatch(&reference, origR, origB, origLuma, keyR, keyG, keyB, r, g, b);
        r = matched.r;
        g = matched.g;
        b = matched.b;

        // Step 9: Channel Isolation & v1.8 Diagnostic Inspection Modes
        applyInspectionMode(r, g, b, origR, origG, origB,
                            x - srcBounds.x1, fullWidth);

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

void FadedBalancerUnifiedProcessor::setAutoUnfadeParams(
    int workflowMode, bool exactSourceLuma, float autoUnfadeStrength,
    float castNeutrality, float dyeRecoveryAmount, float shadowNoiseGuard,
    float densityBaseR, float densityBaseG, float densityBaseB,
    float densityGainR, float densityGainG, float densityGainB,
    float densityGammaR, float densityGammaG, float densityGammaB,
    float densityAnchorR, float densityAnchorG, float densityAnchorB,
    float densityCrosstalk, float dyeHealthR, float dyeHealthG,
    float dyeHealthB, float splitWipePos) {
  _workflowMode = workflowMode;
  _exactSourceLuma = exactSourceLuma;
  _autoUnfadeStrength = autoUnfadeStrength;
  _castNeutrality = castNeutrality;
  _dyeRecoveryAmount = dyeRecoveryAmount;
  _shadowNoiseGuard = shadowNoiseGuard;
  _densityBaseR = densityBaseR;
  _densityBaseG = densityBaseG;
  _densityBaseB = densityBaseB;
  _densityGainR = densityGainR;
  _densityGainG = densityGainG;
  _densityGainB = densityGainB;
  _densityGammaR = densityGammaR;
  _densityGammaG = densityGammaG;
  _densityGammaB = densityGammaB;
  _densityAnchorR = densityAnchorR;
  _densityAnchorG = densityAnchorG;
  _densityAnchorB = densityAnchorB;
  _densityCrosstalk = densityCrosstalk;
  _dyeHealthR = dyeHealthR;
  _dyeHealthG = dyeHealthG;
  _dyeHealthB = dyeHealthB;
  _splitWipePos = splitWipePos;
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

#include "FadedBalancerPicker.h"
#include "FadedBalancerReferenceControls.h"

class FadedBalancerUnified : public OFX::ImageEffect {
public:
  explicit FadedBalancerUnified(OfxImageEffectHandle p_Handle);

  std::shared_ptr<const fbmatch::Picker> pickerImages() const {
    return _match.images();
  }

  // OFX required virtual functions
  void render(const OFX::RenderArguments &p_Args) override;
  bool isIdentity(const OFX::IsIdentityArguments &p_Args, OFX::Clip *&identityClip, double &identityTime) override;
  void changedParam(const OFX::InstanceChangedArgs &p_Args,
                            const std::string &p_ParamName) override;
  void getClipPreferences(OFX::ClipPreferencesSetter &p_Args) override;
  void beginSequenceRender(const OFX::BeginSequenceRenderArguments &p_Args) override;
  void endSequenceRender(const OFX::EndSequenceRenderArguments &p_Args) override;
  void purgeCaches() override;
  void changedClip(const OFX::InstanceChangedArgs &,
                   const std::string &name) override {
    if (name == "Reference" || name == kOfxImageEffectSimpleSourceClipName)
      _match.closePicker();
  }
  bool getRegionOfDefinition(const OFX::RegionOfDefinitionArguments &args,
                             OfxRectD &rod) override {
    if (!_match.reference || !_srcClip->isConnected())
      return false;
    rod = _srcClip->getRegionOfDefinition(args.time);
    return true;
  }
  void getRegionsOfInterest(const OFX::RegionsOfInterestArguments &args,
                            OFX::RegionOfInterestSetter &rois) override {
    rois.setRegionOfInterest(*_srcClip, args.regionOfInterest);
    if (_match.reference)
      rois.setRegionOfInterest(*_match.reference, OfxRectD{0, 0, 0, 0});
  }
  void getFramesNeeded(const OFX::FramesNeededArguments &args,
                       OFX::FramesNeededSetter &frames) override {
    const OfxRangeD current = {args.time, args.time};
    if (_srcClip)
      frames.setFramesNeeded(*_srcClip, current);
    if (_match.reference && _match.reference->isConnected() &&
        _referenceSplitPreview && _referenceSplitPreview->getValueAtTime(args.time))
      frames.setFramesNeeded(*_match.reference, current);
  }
  bool getTimeDomain(OfxRangeD &range) override {
    if (!_match.reference || !_srcClip->isConnected())
      return false;
    range = _srcClip->getFrameRange();
    return true;
  }

private:
  fbmatch::Controls _match;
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

  using OpticalDensityAnalysisResult = fbdensity::SolverResult;


  // v1.8 Hero Auto-Restore, Guardrails & Optical-Density Solution params
  OFX::ChoiceParam *_workflowMode, *_fadeArchetype;
  OFX::PushButtonParam *_analyzeShot, *_analyzeReel, *_resetAutoUnfade;
  OFX::StringParam *_dyeHealthStatus;
  OFX::BooleanParam *_compareBalance;
  OFX::RGBParam *_neutralHint;
  OFX::DoubleParam *_autoUnfadeStrength, *_castNeutrality,
      *_dyeRecoveryAmount, *_shadowNoiseGuard, *_splitWipePos;
  OFX::BooleanParam *_exactSourceLuma;
  OFX::BooleanParam *_neutralEndpoints = nullptr;
  OFX::RGBParam *_neutralBlack = nullptr, *_neutralWhite = nullptr;
  OFX::RGBParam *_densityBaseOffset, *_densityDyeGain, *_densityMidGamma,
      *_densityAnchor, *_dyeHealthEstimate;
  OFX::DoubleParam *_densityCrosstalk;
  // 1.9 Auto Balance main page: scope, second neutral pick and the tone
  // balance values every Balance writes (all visible and editable).
  OFX::ChoiceParam *_analysisScope = nullptr;
  OFX::StringParam *_reelName = nullptr;
  OFX::RGBParam *_neutralPick2 = nullptr;
  OFX::BooleanParam *_toneBalanceOn = nullptr;
  OFX::Double2DParam *_toneEndpoints = nullptr;
  OFX::Double2DParam *_toneRows[5] = {nullptr, nullptr, nullptr, nullptr, nullptr};
  OFX::DoubleParam *_toneChromaLimit = nullptr;
  OFX::BooleanParam *_referenceSplitPreview = nullptr;

  OFX::ChoiceParam *_rangeRecoveryMode, *_rangeRecoveryReference;
  OFX::RGBParam *_rangeRecoveryDark, *_rangeRecoveryBright;
  OFX::DoubleParam *_rangeRecoveryStrength, *_rangeRecoveryMaxGain;
  OFX::PushButtonParam *_analyzeFrame;
  OFX::StringParam *_analysisStatus;
  OFX::StringParam *_shotBalance = nullptr;
  mutable PluginMutex _liveGradeMutex;
  bool _hasLiveBalance = false;
  fbshot::Balance _liveBalance{};
  std::string _liveBalanceText;
  std::string _liveBalanceBaseText;
  void solveShotBalance(double time, const fbmatch::RGB *pick = nullptr);
  void copyActiveShotBalance(double time);
  void shotGradeError(const std::string &message);
  bool savedBalanceAt(double time, fbshot::Balance &b) const {
    if (!_shotBalance) return false;
    std::string text;
    _shotBalance->getValueAtTime(time, text);
    {
      std::lock_guard<PluginMutex> lock(_liveGradeMutex);
      if (_hasLiveBalance && text == _liveBalanceBaseText) {
        b = _liveBalance;
        return true;
      }
    }
    if (text.empty()) return false;
    b = fbshot::readBalance(text);
    return true;
  }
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
  // Auto Balance settings at a time, for host-side mirrors of the kernel.
  fbdensity::UnfadeSettings densitySettingsAt(double time, float *health = nullptr) const {
    fbdensity::UnfadeSettings s;
    _workflowMode->getValueAtTime(time, s.workflowMode);
    s.strength = float(_autoUnfadeStrength->getValueAtTime(time));
    s.neutrality = float(_castNeutrality->getValueAtTime(time));
    s.recovery = float(_dyeRecoveryAmount->getValueAtTime(time));
    s.guard = float(_shadowNoiseGuard->getValueAtTime(time));
    double a, b, c;
    _densityBaseOffset->getValueAtTime(time, a, b, c);
    s.base[0] = float(a); s.base[1] = float(b); s.base[2] = float(c);
    _densityDyeGain->getValueAtTime(time, a, b, c);
    s.gain[0] = float(a); s.gain[1] = float(b); s.gain[2] = float(c);
    _densityMidGamma->getValueAtTime(time, a, b, c);
    s.gamma[0] = float(a); s.gamma[1] = float(b); s.gamma[2] = float(c);
    _densityAnchor->getValueAtTime(time, a, b, c);
    s.anchor[0] = float(a); s.anchor[1] = float(b); s.anchor[2] = float(c);
    s.crosstalk = float(_densityCrosstalk->getValueAtTime(time));
    s.tone = toneBalanceAt(time);
    s.endpoints = neutralEndpointsAt(time);
    fbshot::Balance saved;
    if (s.workflowMode != 2 && savedBalanceAt(time, saved)) {
      auto &d = saved.density;
      d.strength = s.strength;
      d.workflowMode = s.workflowMode;
      d.neutrality = s.neutrality;
      d.recovery = s.recovery;
      d.guard = s.guard;
      d.tone.limit = float(_toneChromaLimit->getValueAtTime(time));
      d.endpoints.on = s.endpoints.on;
      if (health) std::copy_n(saved.health, 3, health);
      return d;
    }
    if (_shotBalance) fbshot::restoreMissingDensityMultipliers(s);
    return s;
  }
  // Tone balance as the kernels receive it. White and black are shown as
  // green intensities and stored to the kernels as densities.
  ToneBalance toneBalanceAt(double time) const {
    ToneBalance t = {0, 0.0f, 2.0f, 3.0f, {0, 0, 0, 0, 0}, {0, 0, 0, 0, 0}};
    if (!_toneBalanceOn || !_toneEndpoints || !_toneChromaLimit) return t;
    int workflow = 0;
    _workflowMode->getValueAtTime(time, workflow);
    if (workflow == 2 || !_toneBalanceOn->getValueAtTime(time)) return t;
    double w = 1.0, b = 0.01;
    _toneEndpoints->getValueAtTime(time, w, b);
    t.white = fbdensity::intensityToDensity(float(w));
    t.black = fbdensity::intensityToDensity(float(b));
    t.limit = float(_toneChromaLimit->getValueAtTime(time));
    for (int j = 0; j < 5; ++j) {
      double warm = 0.0, tint = 0.0;
      if (_toneRows[j]) _toneRows[j]->getValueAtTime(time, warm, tint);
      t.warm[j] = float(warm);
      t.tint[j] = float(tint);
    }
    t.on = 1;
    return t;
  }
  void writeToneBalance(const ToneBalance &t) {
    _toneBalanceOn->setValue(t.on != 0);
    _toneEndpoints->setValue(fbdensity::densityToIntensity(t.white),
                             fbdensity::densityToIntensity(t.black));
    for (int j = 0; j < 5; ++j) _toneRows[j]->setValue(t.warm[j], t.tint[j]);
  }
  void clearToneBalance() {
    _toneBalanceOn->setValue(false);
    _toneEndpoints->setValue(1.0, 0.01);
    for (int j = 0; j < 5; ++j) _toneRows[j]->setValue(0.0, 0.0);
  }
  NeutralEndpoints neutralEndpointsAt(double time) const {
    NeutralEndpoints e = {0, {0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f}};
    int workflow = 0;
    _workflowMode->getValueAtTime(time, workflow);
    if (workflow == 2 || !_neutralEndpoints->getValueAtTime(time)) return e;
    double a, b, c;
    _neutralBlack->getValueAtTime(time, a, b, c);
    e.black[0] = float(a); e.black[1] = float(b); e.black[2] = float(c);
    _neutralWhite->getValueAtTime(time, a, b, c);
    e.white[0] = float(a); e.white[1] = float(b); e.white[2] = float(c);
    e.on = 1;
    return e;
  }
  // Analysis scopes on the main page: 0 Auto, 1 Current frame, 2 Shot,
  // 3 Whole clip.
  enum AnalysisScope { kScopeAuto = 0, kScopeFrame, kScopeShot, kScopeClip };
  struct BalanceAnalysis {
    OpticalDensityAnalysisResult result;
    std::string levelNote;
    std::string scopeLabel;
  };
  std::vector<double> analysisTimes(double time, int scope);
  bool gatherAnalysisFrame(double t, size_t budget,
                           std::vector<fbdensity::Sample> &samples,
                           fbdensity::NoiseAccumulator &noise);
  fbdensity::SolverInputs analysisInputs(double time);
  std::string currentReelName();
  std::string reelSummary(const std::string &reel, const fbreel::Snapshot &snap);
  BalanceAnalysis analyzeBalance(double time, int scope, const fbmatch::RGB *pick);
  void applyBalanceAnalysis(double time, int scope, const fbmatch::RGB *pick = nullptr);
  void pickNeutralAtPosition(double time);
  void resetAutoUnfadeSolution();
  // Manual (DCTL-edition) controls are hidden in Pro but still defined so
  // older projects load and render unchanged.
  std::vector<std::string> hiddenManualSettingsInUse();
  void clearHiddenManualSettings();
};

using namespace OFX;

namespace {
  bool isDiamantHost() {
    const auto *host = OFX::getImageEffectHostDescription();
    if (!host) return false;
    const auto &name = host->hostName;
    return name.find("DIAMANT") != std::string::npos || name.find("Diamant") != std::string::npos ||
           name.find("Dustbuster") != std::string::npos || name.find("DustBuster") != std::string::npos;
  }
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
    : ImageEffect(p_Handle), _match(*this) {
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

  // v1.8 Hero Auto-Restore, Guardrails & Optical-Density Solution params
  _workflowMode = fetchChoiceParam("workflowMode");
  _fadeArchetype = fetchChoiceParam("fadeArchetype");
  _analyzeShot = fetchPushButtonParam("analyzeShot");
  _analyzeReel = fetchPushButtonParam("analyzeReel");
  _resetAutoUnfade = fetchPushButtonParam("resetAutoUnfade");
  _dyeHealthStatus = fetchStringParam("dyeHealthStatus");
  _compareBalance = fetchBooleanParam("compareBalance");
  _neutralHint = fetchRGBParam("neutralHint");
  _autoUnfadeStrength = fetchDoubleParam("autoUnfadeStrength");
  _castNeutrality = fetchDoubleParam("castNeutrality");
  _dyeRecoveryAmount = fetchDoubleParam("dyeRecoveryAmount");
  _shadowNoiseGuard = fetchDoubleParam("shadowNoiseGuard");
  _exactSourceLuma = fetchBooleanParam("exactSourceLuma");
  _neutralEndpoints = fetchBooleanParam("neutralEndpoints");
  _neutralBlack = fetchRGBParam("neutralBlack");
  _neutralWhite = fetchRGBParam("neutralWhite");
  _splitWipePos = fetchDoubleParam("splitWipePos");
  _densityBaseOffset = fetchRGBParam("densityBaseOffset");
  _densityDyeGain = fetchRGBParam("densityDyeGain");
  _densityMidGamma = fetchRGBParam("densityMidGamma");
  _densityAnchor = fetchRGBParam("densityAnchor");
  _densityCrosstalk = fetchDoubleParam("densityCrosstalk");
  _analysisScope = fetchChoiceParam("analysisScope");
  _reelName = fetchStringParam("reelName");
  _neutralPick2 = fetchRGBParam("neutralPick2");
  _toneBalanceOn = fetchBooleanParam("toneBalanceOn");
  _toneEndpoints = fetchDouble2DParam("toneEndpoints");
  {
    const char *ids[5] = {"toneWhite", "toneHighlights", "toneMids", "toneShadows", "toneBlack"};
    for (int j = 0; j < 5; ++j) _toneRows[j] = fetchDouble2DParam(ids[j]);
  }
  _toneChromaLimit = fetchDoubleParam("toneChromaLimit");
  _referenceSplitPreview = fetchBooleanParam("referenceSplitPreview");
  _match.setDensitySource([this](double t) { return densitySettingsAt(t); });
  _dyeHealthEstimate = fetchRGBParam("dyeHealthEstimate");

  _rangeRecoveryMode = fetchChoiceParam("rangeRecoveryMode");
  _rangeRecoveryReference = fetchChoiceParam("rangeRecoveryReference");
  _rangeRecoveryDark = fetchRGBParam("rangeRecoveryDark");
  _rangeRecoveryBright = fetchRGBParam("rangeRecoveryBright");
  _rangeRecoveryStrength = fetchDoubleParam("rangeRecoveryStrength");
  _rangeRecoveryMaxGain = fetchDoubleParam("rangeRecoveryMaxGain");
  _analyzeFrame = fetchPushButtonParam("analyzeFrame");
  _analysisStatus = fetchStringParam("analysisStatus");
  if (isDiamantHost()) {
    _shotBalance = fetchStringParam("dustShotBalance");
    _match.setShotMatch(fetchStringParam("dustShotMatch"));
  }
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
  if (!_workflowMode || !_fadeArchetype || !_analyzeShot || !_analyzeReel || !_resetAutoUnfade ||
      !_dyeHealthStatus || !_neutralHint || !_autoUnfadeStrength ||
      !_castNeutrality || !_dyeRecoveryAmount || !_shadowNoiseGuard ||
      !_exactSourceLuma || !_splitWipePos || !_densityBaseOffset ||
      !_densityDyeGain || !_densityMidGamma || !_densityAnchor ||
      !_densityCrosstalk || !_dyeHealthEstimate || !_analysisScope || !_reelName ||
      !_neutralPick2 || !_toneBalanceOn || !_toneEndpoints || !_toneRows[0] ||
      !_toneRows[1] || !_toneRows[2] || !_toneRows[3] || !_toneRows[4] ||
      !_toneChromaLimit || !_referenceSplitPreview ||
      !_rangeRecoveryMode || !_rangeRecoveryReference || !_rangeRecoveryDark ||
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

  // A project saved with manual settings keeps rendering them; say so, since
  // those controls are no longer shown.
  try {
    const std::vector<std::string> inUse = hiddenManualSettingsInUse();
    if (!inUse.empty()) {
      std::string list;
      for (size_t i = 0; i < inUse.size() && i < 4; ++i)
        list += (i ? ", " : "") + inUse[i];
      if (inUse.size() > 4) list += ", ...";
      _analysisStatus->setValue("This project uses manual settings that are now in the DCTL edition (" +
                                list + "). Saved corrections are active.");
    }
  } catch (...) {}

  OFX::Log::print("[FadedBalancerUnified] Constructor - Plugin instance construction completed successfully");
}

namespace {
// Controls that belong to the manual DCTL edition (plus the expert solver
// guards). Pro hides them but keeps their IDs; values Auto Balance writes are
// not listed here.
const char *const kHiddenManualDoubles[] = {
    "fadeCorrection", "globalOffset", "globalShadows", "globalMidtones", "globalHighlights",
    "redOffset", "redShadows", "redMidtones", "redHighlights",
    "greenOffset", "greenShadows", "greenMidtones", "greenHighlights",
    "blueOffset", "blueShadows", "blueMidtones", "blueHighlights",
    "redOutGreenIn", "redOutBlueIn", "greenOutRedIn", "greenOutBlueIn", "blueOutRedIn",
    "blueOutGreenIn", "mixingShadowsStrength", "mixingHighlightsStrength",
    "donorLuminanceAdjust", "castNeutrality", "dyeRecoveryAmount", "shadowNoiseGuard"};
const char *const kHiddenManualChoices[] = {
    "redDarkenWith", "redLightenWith", "greenDarkenWith", "greenLightenWith",
    "blueDarkenWith", "blueLightenWith", "copyRedSource", "copyGreenSource",
    "copyBlueSource", "channelRemovalMode", "rangeRecoveryMode", "workflowMode",
    "fadeArchetype"};
const char *const kHiddenManualBooleans[] = {
    "preserveLuminance", "outputToCineon", "exactSourceLuma", "neutralEndpoints"};

bool differs(OFX::DoubleParam *p) {
  double v = 0;
  p->getValue(v);
  return p->getNumKeys() > 0 || std::fabs(v - p->getDefault()) > 1e-9;
}
bool differs(OFX::ChoiceParam *p) {
  int v = 0, d = 0;
  p->getValue(v);
  p->getDefault(d);
  return p->getNumKeys() > 0 || v != d;
}
bool differs(OFX::BooleanParam *p) {
  bool v = false;
  p->getValue(v);
  return p->getNumKeys() > 0 || v != p->getDefault();
}
void resetToDefault(OFX::DoubleParam *p) {
  p->deleteAllKeys();
  p->setValue(p->getDefault());
}
void resetToDefault(OFX::ChoiceParam *p) {
  int d = 0;
  p->getDefault(d);
  p->deleteAllKeys();
  p->setValue(d);
}
void resetToDefault(OFX::BooleanParam *p) {
  p->deleteAllKeys();
  p->setValue(p->getDefault());
}
} // namespace

std::vector<std::string> FadedBalancerUnified::hiddenManualSettingsInUse() {
  std::vector<std::string> out;
  try {
    for (const char *name : kHiddenManualDoubles)
      if (differs(fetchDoubleParam(name))) out.push_back(name);
    for (const char *name : kHiddenManualChoices)
      if (differs(fetchChoiceParam(name))) out.push_back(name);
    for (const char *name : kHiddenManualBooleans)
      if (differs(fetchBooleanParam(name))) out.push_back(name);
  } catch (...) {}
  return out;
}

void FadedBalancerUnified::clearHiddenManualSettings() {
  const std::vector<std::string> inUse = hiddenManualSettingsInUse();
  if (inUse.empty()) {
    _analysisStatus->setValue("No manual settings in use.");
    return;
  }
  _isApplyingTemplate = true;
  beginEditBlock("Clear manual settings");
  try {
    for (const char *name : kHiddenManualDoubles) resetToDefault(fetchDoubleParam(name));
    for (const char *name : kHiddenManualChoices) resetToDefault(fetchChoiceParam(name));
    for (const char *name : kHiddenManualBooleans) resetToDefault(fetchBooleanParam(name));
  } catch (...) {
    endEditBlock();
    _isApplyingTemplate = false;
    throw;
  }
  endEditBlock();
  _isApplyingTemplate = false;
  _analysisStatus->setValue("Cleared " + std::to_string(inUse.size()) +
                            " manual setting(s). Use the Faded Balancer DCTL for manual correction.");
}


void FadedBalancerUnified::collectAllParameters(TemplateData& templateData, double time) {
  _match.preset(templateData,time,false);
  OFX::Log::print("[FadedBalancerUnified] collectAllParameters: Starting parameter collection at time %f", time);
  double val;
  double recoveryR, recoveryG, recoveryB;
  // v1.8 parameters
  _autoUnfadeStrength->getValueAtTime(time, val);
  templateData.doubleParams["autoUnfadeStrength"] = val;
  _castNeutrality->getValueAtTime(time, val);
  templateData.doubleParams["castNeutrality"] = val;
  _dyeRecoveryAmount->getValueAtTime(time, val);
  templateData.doubleParams["dyeRecoveryAmount"] = val;
  _shadowNoiseGuard->getValueAtTime(time, val);
  templateData.doubleParams["shadowNoiseGuard"] = val;
  _splitWipePos->getValueAtTime(time, val);
  templateData.doubleParams["splitWipePos"] = val;
  _densityCrosstalk->getValueAtTime(time, val);
  templateData.doubleParams["densityCrosstalk"] = val;
  _neutralHint->getValueAtTime(time, recoveryR, recoveryG, recoveryB);
  templateData.doubleParams["neutralHintR"] = recoveryR;
  templateData.doubleParams["neutralHintG"] = recoveryG;
  templateData.doubleParams["neutralHintB"] = recoveryB;
  _densityBaseOffset->getValueAtTime(time, recoveryR, recoveryG, recoveryB);
  templateData.doubleParams["densityBaseR"] = recoveryR;
  templateData.doubleParams["densityBaseG"] = recoveryG;
  templateData.doubleParams["densityBaseB"] = recoveryB;
  _densityDyeGain->getValueAtTime(time, recoveryR, recoveryG, recoveryB);
  templateData.doubleParams["densityGainR"] = recoveryR;
  templateData.doubleParams["densityGainG"] = recoveryG;
  templateData.doubleParams["densityGainB"] = recoveryB;
  _densityMidGamma->getValueAtTime(time, recoveryR, recoveryG, recoveryB);
  templateData.doubleParams["densityGammaR"] = recoveryR;
  templateData.doubleParams["densityGammaG"] = recoveryG;
  templateData.doubleParams["densityGammaB"] = recoveryB;
  _densityAnchor->getValueAtTime(time, recoveryR, recoveryG, recoveryB);
  templateData.doubleParams["densityAnchorR"] = recoveryR;
  templateData.doubleParams["densityAnchorG"] = recoveryG;
  templateData.doubleParams["densityAnchorB"] = recoveryB;
  _dyeHealthEstimate->getValueAtTime(time, recoveryR, recoveryG, recoveryB);
  templateData.doubleParams["dyeHealthR"] = recoveryR;
  templateData.doubleParams["dyeHealthG"] = recoveryG;
  templateData.doubleParams["dyeHealthB"] = recoveryB;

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
  _workflowMode->getValueAtTime(time, ival);
  templateData.intParams["workflowMode"] = ival;
  _fadeArchetype->getValueAtTime(time, ival);
  templateData.intParams["fadeArchetype"] = ival;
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
  _exactSourceLuma->getValueAtTime(time, bval);
  templateData.boolParams["exactSourceLuma"] = bval;
  _neutralEndpoints->getValueAtTime(time, bval);
  templateData.boolParams["neutralEndpoints"] = bval;
  _toneBalanceOn->getValueAtTime(time, bval);
  templateData.boolParams["toneBalanceOn"] = bval;
  {
    double a = 0.0, b = 0.0;
    _toneEndpoints->getValueAtTime(time, a, b);
    templateData.doubleParams["toneEndpointsWhite"] = a;
    templateData.doubleParams["toneEndpointsBlack"] = b;
    const char *ids[5] = {"toneWhite", "toneHighlights", "toneMids", "toneShadows", "toneBlack"};
    for (int j = 0; j < 5; ++j) {
      _toneRows[j]->getValueAtTime(time, a, b);
      templateData.doubleParams[std::string(ids[j]) + "Warm"] = a;
      templateData.doubleParams[std::string(ids[j]) + "Tint"] = b;
    }
    templateData.doubleParams["toneChromaLimit"] = _toneChromaLimit->getValueAtTime(time);
    _neutralPick2->getValueAtTime(time, a, b, val);
    templateData.doubleParams["neutralPick2R"] = a;
    templateData.doubleParams["neutralPick2G"] = b;
    templateData.doubleParams["neutralPick2B"] = val;
  }
  {
    double er, eg, eb;
    _neutralBlack->getValueAtTime(time, er, eg, eb);
    templateData.doubleParams["neutralBlackR"] = er;
    templateData.doubleParams["neutralBlackG"] = eg;
    templateData.doubleParams["neutralBlackB"] = eb;
    _neutralWhite->getValueAtTime(time, er, eg, eb);
    templateData.doubleParams["neutralWhiteR"] = er;
    templateData.doubleParams["neutralWhiteG"] = eg;
    templateData.doubleParams["neutralWhiteB"] = eb;
  }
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
  TemplateData savedMatch = templateData;
  _match.preset(savedMatch,time,true);

  double recoveryDarkR = 0.0, recoveryDarkG = 0.0, recoveryDarkB = 0.0;
  double recoveryBrightR = 1.0, recoveryBrightG = 1.0, recoveryBrightB = 1.0;
  _rangeRecoveryDark->getValue(recoveryDarkR, recoveryDarkG, recoveryDarkB);
  _rangeRecoveryBright->getValue(recoveryBrightR, recoveryBrightG, recoveryBrightB);

  // Default v1.8 density solution to identity so legacy v1.7 templates load cleanly
  double hintR = 0.0, hintG = 0.0, hintB = 0.0;
  double baseR = 0.0, baseG = 0.0, baseB = 0.0;
  double dGainR = 1.0, dGainG = 1.0, dGainB = 1.0;
  double dGammaR = 1.0, dGammaG = 1.0, dGammaB = 1.0;
  double dAnchorR = 0.15, dAnchorG = 0.15, dAnchorB = 0.15;
  double dHealthR = 1.0, dHealthG = 1.0, dHealthB = 1.0;
  _densityCrosstalk->setValue(0.0);
  _exactSourceLuma->setValue(false);
  _neutralEndpoints->setValue(false);
  double nbR = 0.0, nbG = 0.0, nbB = 0.0, nwR = 1.0, nwG = 1.0, nwB = 1.0;
  // Presets saved before 1.9 carry no tone balance: load as off.
  clearToneBalance();
  double toneW = 1.0, toneB = 0.01, pick2[3] = {0.0, 0.0, 0.0};
  double toneWarm[5] = {0, 0, 0, 0, 0}, toneTint[5] = {0, 0, 0, 0, 0};
  {
    const char *ids[5] = {"toneWhite", "toneHighlights", "toneMids", "toneShadows", "toneBlack"};
    for (const auto &p : templateData.doubleParams) {
      if (p.first == "toneEndpointsWhite") toneW = p.second;
      else if (p.first == "toneEndpointsBlack") toneB = p.second;
      else if (p.first == "toneChromaLimit") _toneChromaLimit->setValue(p.second);
      else if (p.first == "neutralPick2R") pick2[0] = p.second;
      else if (p.first == "neutralPick2G") pick2[1] = p.second;
      else if (p.first == "neutralPick2B") pick2[2] = p.second;
      for (int j = 0; j < 5; ++j) {
        if (p.first == std::string(ids[j]) + "Warm") toneWarm[j] = p.second;
        else if (p.first == std::string(ids[j]) + "Tint") toneTint[j] = p.second;
      }
    }
  }
  _toneEndpoints->setValue(toneW, toneB);
  for (int j = 0; j < 5; ++j) _toneRows[j]->setValue(toneWarm[j], toneTint[j]);
  _neutralPick2->setValue(pick2[0], pick2[1], pick2[2]);

  // Apply double parameters (use setValue to avoid creating keyframes)
  for (const auto& p : templateData.doubleParams) {
    if (p.first == "autoUnfadeStrength") _autoUnfadeStrength->setValue(p.second);
    else if (p.first == "castNeutrality") _castNeutrality->setValue(p.second);
    else if (p.first == "dyeRecoveryAmount") _dyeRecoveryAmount->setValue(p.second);
    else if (p.first == "shadowNoiseGuard") _shadowNoiseGuard->setValue(p.second);
    else if (p.first == "splitWipePos") _splitWipePos->setValue(p.second);
    else if (p.first == "densityCrosstalk") _densityCrosstalk->setValue(p.second);
    else if (p.first == "neutralHintR") hintR = p.second;
    else if (p.first == "neutralHintG") hintG = p.second;
    else if (p.first == "neutralHintB") hintB = p.second;
    else if (p.first == "densityBaseR") baseR = p.second;
    else if (p.first == "densityBaseG") baseG = p.second;
    else if (p.first == "densityBaseB") baseB = p.second;
    else if (p.first == "densityGainR") dGainR = p.second;
    else if (p.first == "densityGainG") dGainG = p.second;
    else if (p.first == "densityGainB") dGainB = p.second;
    else if (p.first == "densityGammaR") dGammaR = p.second;
    else if (p.first == "densityGammaG") dGammaG = p.second;
    else if (p.first == "densityGammaB") dGammaB = p.second;
    else if (p.first == "densityAnchorR") dAnchorR = p.second;
    else if (p.first == "neutralBlackR") nbR = p.second;
    else if (p.first == "neutralBlackG") nbG = p.second;
    else if (p.first == "neutralBlackB") nbB = p.second;
    else if (p.first == "neutralWhiteR") nwR = p.second;
    else if (p.first == "neutralWhiteG") nwG = p.second;
    else if (p.first == "neutralWhiteB") nwB = p.second;
    else if (p.first == "densityAnchorG") dAnchorG = p.second;
    else if (p.first == "densityAnchorB") dAnchorB = p.second;
    else if (p.first == "dyeHealthR") dHealthR = p.second;
    else if (p.first == "dyeHealthG") dHealthG = p.second;
    else if (p.first == "dyeHealthB") dHealthB = p.second;
    else if (p.first == "rangeRecoveryDarkR") recoveryDarkR = p.second;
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
  _neutralHint->setValue(hintR, hintG, hintB);
  _densityBaseOffset->setValue(baseR, baseG, baseB);
  _densityDyeGain->setValue(dGainR, dGainG, dGainB);
  _densityMidGamma->setValue(dGammaR, dGammaG, dGammaB);
  _densityAnchor->setValue(dAnchorR, dAnchorG, dAnchorB);
  _dyeHealthEstimate->setValue(dHealthR, dHealthG, dHealthB);
  _neutralBlack->setValue(nbR, nbG, nbB);
  _neutralWhite->setValue(nwR, nwG, nwB);
  _rangeRecoveryDark->setValue(recoveryDarkR, recoveryDarkG, recoveryDarkB);
  _rangeRecoveryBright->setValue(recoveryBrightR, recoveryBrightG, recoveryBrightB);

  // Apply int parameters (use setValue to avoid creating keyframes)
  for (const auto& p : templateData.intParams) {
    if (p.first == "workflowMode") _workflowMode->setValue(p.second);
    else if (p.first == "fadeArchetype") _fadeArchetype->setValue(p.second);
    else if (p.first == "rangeRecoveryMode") _rangeRecoveryMode->setValue(p.second);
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
    if (p.first == "exactSourceLuma") _exactSourceLuma->setValue(p.second);
    else if (p.first == "neutralEndpoints") _neutralEndpoints->setValue(p.second);
    else if (p.first == "toneBalanceOn") _toneBalanceOn->setValue(p.second);
    else if (p.first == "preserveLuminance") _preserveLuminance->setValue(p.second);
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
  if (isDiamantHost()) {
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
  double hr, hg, hb;
  _dyeHealthEstimate->getValueAtTime(p_Args.time, hr, hg, hb);
  float health[3] = {float(hr), float(hg), float(hb)};
  const auto density = densitySettingsAt(p_Args.time, health);
  processor.balance = density.endpoints;
  processor.tone = density.tone;
  processor.reference = _match.settings(p_Args.time);
  if (_referenceSplitPreview && _referenceSplitPreview->getValueAtTime(p_Args.time)) {
    const int fullW = srcBounds.x2 - srcBounds.x1;
    const int fullH = srcBounds.y2 - srcBounds.y1;
    const int splitX = fullW / 2;
    int rightW = 0;
    if (fullW > 4 && fullH > 0 &&
        _match.fillReferenceSplitRightHalf(p_Args.time, fullW, fullH, splitX,
                                           processor.referenceSplitRightRGBA, rightW)) {
      processor.referenceSplitActive = true;
      processor.referenceSplitX = splitX;
      processor.referenceSplitWidth = rightW;
      processor.referenceSplitHeight = fullH;
      // Show the clean Auto-Balanced picture on the left (before targeted
      // match) so native host eyedroppers always sample the exact balanced
      // source colour on the left and the reference colour on the right.
      processor.reference = ReferenceMatch{};
    }
  }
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
  const bool comparing = _compareBalance->getValueAtTime(p_Args.time);
  if (comparing) channelIsolation = 4;

  // Fetch v1.8 Auto-Unfade, Guardrail & Diagnostic parameters
  processor.setAutoUnfadeParams(
      density.workflowMode, _exactSourceLuma->getValueAtTime(p_Args.time),
      density.strength, density.neutrality, density.recovery, density.guard,
      density.base[0], density.base[1], density.base[2],
      density.gain[0], density.gain[1], density.gain[2],
      density.gamma[0], density.gamma[1], density.gamma[2],
      density.anchor[0], density.anchor[1], density.anchor[2], density.crosstalk,
      health[0], health[1], health[2],
      comparing ? 0.5f : static_cast<float>(_splitWipePos->getValueAtTime(p_Args.time)));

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
    clearToneBalance();
    _densityBaseOffset->setValue(0,0,0);
    _densityDyeGain->setValue(1,1,1);
    _densityMidGamma->setValue(1,1,1);
    _densityCrosstalk->setValue(0);
    _dyeHealthEstimate->setValue(1,1,1);
    _dyeHealthStatus->setValue("Single-channel analysis");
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

void FadedBalancerUnified::resetAutoUnfadeSolution() {
  if (_shotBalance) {
    std::lock_guard<PluginMutex> lock(_liveGradeMutex);
    _hasLiveBalance = false;
    _liveBalanceText.clear();
    _liveBalanceBaseText.clear();
  }
  _isAnalyzingFrame = true;
  bool editOpen = false;
  try {
    beginEditBlock("Reset Balance");
    editOpen = true;
    _densityBaseOffset->setValue(0.0, 0.0, 0.0);
    _densityDyeGain->setValue(1.0, 1.0, 1.0);
    _densityMidGamma->setValue(1.0, 1.0, 1.0);
    _densityAnchor->setValue(0.15, 0.15, 0.15);
    _densityCrosstalk->setValue(0.0);
    _dyeHealthEstimate->setValue(1.0, 1.0, 1.0);
    _neutralHint->setValue(0.0, 0.0, 0.0);
    _neutralPick2->setValue(0.0, 0.0, 0.0);
    clearToneBalance();
    _neutralEndpoints->setValue(false);
    _neutralBlack->setValue(0.0, 0.0, 0.0);
    _neutralWhite->setValue(1.0, 1.0, 1.0);
    _rangeRecoveryMode->setValue(0);
    _analysisStatus->setValue("Not analyzed");
    _dyeHealthStatus->setValue("Not analyzed");
    endEditBlock();
    editOpen = false;
  } catch (...) {
    if (editOpen) endEditBlock();
  }
  _isAnalyzingFrame = false;
}

fbdensity::SolverInputs FadedBalancerUnified::analysisInputs(double time) {
  fbdensity::SolverInputs inputs;
  _workflowMode->getValueAtTime(time, inputs.workflowMode);
  _fadeArchetype->getValueAtTime(time, inputs.archetype);
  _shadowNoiseGuard->getValueAtTime(time, inputs.shadowGuard);
  _dyeRecoveryAmount->getValueAtTime(time, inputs.recovery);
  auto usable = [](double r, double g, double b) {
    return std::isfinite(r) && std::isfinite(g) && std::isfinite(b) &&
           std::max(r, std::max(g, b)) > 1e-4 && std::min(r, std::min(g, b)) > 1e-5;
  };
  double r = 0.0, g = 0.0, b = 0.0;
  _neutralHint->getValueAtTime(time, r, g, b);
  inputs.hasNeutralHint = usable(r, g, b);
  inputs.neutralHint[0] = r; inputs.neutralHint[1] = g; inputs.neutralHint[2] = b;
  _neutralPick2->getValueAtTime(time, r, g, b);
  inputs.hasPick2 = usable(r, g, b);
  inputs.pick2[0] = r; inputs.pick2[1] = g; inputs.pick2[2] = b;
  // Pre-Balance for ML keeps the legacy curve with its ML-safe gain caps.
  inputs.toneCurve = inputs.workflowMode != 1;
  inputs.chromaLimit = float(_toneChromaLimit->getValueAtTime(time));
  return inputs;
}

// Hosts that give every timeline shot its own instance and clip, so the clip
// never holds the rest of the reel.
static bool hostClipIsShot() {
  OFX::ImageEffectHostDescription* hostDesc = OFX::getImageEffectHostDescription();
  if (!hostDesc) return false;
  return hostDesc->hostName.find("Resolve") != std::string::npos;
}

std::vector<double> FadedBalancerUnified::analysisTimes(double time, int scope) {
  const bool clipIsShotHost = hostClipIsShot();
  bool multiFrame = scope == kScopeShot || scope == kScopeAuto;
  bool wholeClip = scope == kScopeClip;
  // Shot membership by colour content. Each frame is summarised by the
  // 10/25/50/75/90 % optical-density levels of every dye record (the same
  // profile the reel memory compares), from about 4,096 point samples. A
  // frame belongs to the shot while its profile stays within 0.06 D (mean
  // over the 15 values) of the median profile of the frames already
  // accepted. Grain, flicker, camera moves and titles shift luma histograms
  // a lot on faded prints but barely move these levels; a one-off change
  // (flash, blur, a passing object) is skipped, and only a change that
  // persists into the next step ends the shot. On a 48-shot faded trailer
  // this replaced a histogram test that left 30 shots with a single frame.
  struct ShotSignature {
    bool valid = false;
    double level[15]{};
  };
  auto signature = [](OFX::Image *img, ShotSignature &sig) -> bool {
    const OFX::BitDepthEnum depth = img->getPixelDepth();
    const OFX::PixelComponentEnum components = img->getPixelComponents();
    if ((depth != OFX::eBitDepthUByte && depth != OFX::eBitDepthUShort &&
         depth != OFX::eBitDepthFloat) ||
        (components != OFX::ePixelComponentRGB &&
         components != OFX::ePixelComponentRGBA))
      return false;
    const OfxRectI b = img->getBounds();
    const int w = b.x2 - b.x1;
    const int h = b.y2 - b.y1;
    if (w <= 0 || h <= 0)
      return false;
    const int step = std::max(1, static_cast<int>(std::ceil(std::sqrt(
                                     static_cast<double>(w) * h / 4096.0))));
    std::vector<float> dens[3];
    for (int y = b.y1; y < b.y2; y += step) {
      for (int x = b.x1; x < b.x2; x += step) {
        const void *ptr = img->getPixelAddress(x, y);
        if (!ptr)
          continue;
        float px[4];
        if (!readHostPixelAsFloat(ptr, depth, components, px))
          continue;
        const float luma = px[0] * 0.2126f + px[1] * 0.7152f + px[2] * 0.0722f;
        const float lo = std::min(px[0], std::min(px[1], px[2]));
        if (!std::isfinite(luma) || !(luma > 0.02f) || !(lo < 0.99f))
          continue;
        for (int c = 0; c < 3; ++c)
          dens[c].push_back(fbdensity::intensityToDensity(px[c]));
      }
    }
    if (dens[0].size() < 64)
      return true;  // too dark or flat to judge: an empty profile
    const double qs[5] = {0.10, 0.25, 0.50, 0.75, 0.90};
    for (int c = 0; c < 3; ++c)
      for (int k = 0; k < 5; ++k)
        sig.level[c * 5 + k] = fbdensity::quantileOf(dens[c], qs[k]);
    sig.valid = true;
    return true;
  };
  constexpr double kShotProfileLimit = 0.06;
  auto profileDistance = [](const ShotSignature &a, const ShotSignature &b) {
    if (!a.valid || !b.valid)
      return a.valid == b.valid ? 0.0 : 1.0;
    double d = 0.0;
    for (int k = 0; k < 15; ++k) d += std::abs(a.level[k] - b.level[k]);
    return d / 15.0;
  };
  auto medianProfile = [](const std::vector<ShotSignature> &accepted) {
    ShotSignature m;
    std::vector<double> v;
    for (int k = 0; k < 15; ++k) {
      v.clear();
      for (const auto &s : accepted)
        if (s.valid) v.push_back(s.level[k]);
      if (v.empty()) return m;
      std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end());
      m.level[k] = v[v.size() / 2];
    }
    m.valid = true;
    return m;
  };
  auto fetchSignature = [&](double t, ShotSignature &sig) {
    std::unique_ptr<OFX::Image> img(_srcClip->fetchImage(t));
    return img && signature(img.get(), sig);
  };

  std::vector<double> sampleTimes;
  sampleTimes.push_back(time);
  auto *host=OFX::getImageEffectHostDescription();
  if (!host || !host->temporalClipAccess) multiFrame=wholeClip=false;
  if (wholeClip) {
    // Reel scope: a print fades as a whole, so one solve over frames spread
    // across the entire clip is far more reliable than any single shot,
    // especially for close-ups, title cards and low-key shots that hold no
    // real neutrals. Shots without usable range drop out in the solver.
    try {
      const OfxRangeD range = _srcClip->getFrameRange();
      if (std::isfinite(range.min) && std::isfinite(range.max) &&
          range.max - range.min >= 24.0) {
        // 96 evenly spaced frames: on a 2,941-frame faded trailer, 24 frames
        // scored 7.9 / 5.4 / 5.0 against the reference grade and 96 frames
        // 7.3 / 5.1 / 4.3 (shadows / mids / highs); 144 gave no further gain.
        const int kReelSamples = 96;
        sampleTimes.clear();
        for (int k = 0; k < kReelSamples; ++k) {
          double t = range.min + (range.max - range.min) *
                                     (0.04 + 0.92 * k / (kReelSamples - 1));
          sampleTimes.push_back(std::floor(t + 0.5));
        }
      }
    } catch (...) {
      // Host denied other times: fall back to the current frame.
    }
  } else if (multiFrame) {
    try {
      const OfxRangeD range = _srcClip->getFrameRange();
      const double minT = std::max(range.min, time - 120.0);
      const double maxT = std::min(range.max, time + 120.0);
      if (std::isfinite(minT) && std::isfinite(maxT) && maxT - minT >= 4.0) {
        std::unique_ptr<OFX::Image> centerImg(_srcClip->fetchImage(time));
        ShotSignature centerHist;
        if (centerImg && signature(centerImg.get(), centerHist)) {
          // Hosts where each shot is its own clip (Resolve) serve source
          // frames across the edit and put the playhead on the shot's first
          // frame: walk forward in 4-frame steps, keep a sample every 12
          // frames (up to 8), and never read backward.
          if (clipIsShotHost) {
            std::vector<ShotSignature> accepted{centerHist};
            for (int off = 4; off <= 120 && sampleTimes.size() < 8; off += 4) {
              const double t = time + static_cast<double>(off);
              ShotSignature fHist;
              if (!fetchSignature(t, fHist)) break;
              const ShotSignature shot = medianProfile(accepted);
              if (profileDistance(shot, fHist) > kShotProfileLimit) {
                ShotSignature next;
                if (!fetchSignature(t + 4.0, next) ||
                    profileDistance(shot, next) > kShotProfileLimit)
                  break;  // the change persists: a cut
                continue;   // a one-off change: skip this frame
              }
              accepted.push_back(fHist);
              if (off % 12 == 0) sampleTimes.push_back(t);
            }
          } else {
            // Whole-reel hosts: expand forward and backward around the
            // playhead with the same test against the shot's profile.
            const int offsets[] = {12, 36, 72};
            for (int dir : {1, -1}) {
              std::vector<ShotSignature> accepted{centerHist};
              for (int off : offsets) {
                const double t = time + dir * static_cast<double>(off);
                if (t > maxT || t < minT) break;
                ShotSignature fHist;
                if (!fetchSignature(t, fHist)) break;
                if (profileDistance(medianProfile(accepted), fHist) > kShotProfileLimit)
                  break;  // cut boundary guard
                accepted.push_back(fHist);
                sampleTimes.push_back(t);
              }
            }
          }
        }
      }
    } catch (...) {
      // Gracefully retain current-frame-only sampling if host denies other times
    }
  }

  {
    // Diagnostic: which frames this analysis reads, so a host's shot
    // boundaries can be checked against them.
    std::ostringstream t;
    for (double v : sampleTimes) t << ' ' << v;
    OFX::Log::print("[AutoBalance] analysis frames (scope %d, at %.0f):%s", scope, time,
                    t.str().c_str());
  }
  return sampleTimes;
}

bool FadedBalancerUnified::gatherAnalysisFrame(double t, size_t budget,
                                               std::vector<fbdensity::Sample> &samples,
                                               fbdensity::NoiseAccumulator &noise) {
  std::unique_ptr<OFX::Image> image;
  try {
    image.reset(_srcClip->fetchImage(t));
  } catch (...) {
    return false;
  }
  if (!image) return false;
  const OFX::BitDepthEnum depth = image->getPixelDepth();
  const OFX::PixelComponentEnum components = image->getPixelComponents();
  if ((depth != OFX::eBitDepthUByte && depth != OFX::eBitDepthUShort &&
       depth != OFX::eBitDepthFloat) ||
      (components != OFX::ePixelComponentRGB &&
       components != OFX::ePixelComponentRGBA))
    return false;
  const OfxRectI bounds = image->getBounds();
  OFX::Image *img = image.get();
  auto read = [img, depth, components](int x, int y, float px[4]) -> bool {
    const void *ptr = img->getPixelAddress(x, y);
    float rgba[4];
    if (!ptr || !readHostPixelAsFloat(ptr, depth, components, rgba)) return false;
    px[0] = rgba[0]; px[1] = rgba[1]; px[2] = rgba[2]; px[3] = rgba[3];
    return true;
  };
  return fbdensity::gatherFrameSamples(read, bounds.x1, bounds.y1, bounds.x2,
                                       bounds.y2,
                                       components == OFX::ePixelComponentRGBA,
                                       budget, samples, noise);
}

// One Balance press. Auto solves the shot and, when the host gives access to
// the whole clip, also the clip and up to six single clip frames. The shot
// keeps its own solve unless it cannot be solved, or it is the odd one out:
// it disagrees with the clip by more than max(15, 3 x the clip frames'
// typical disagreement), measured as the largest per-band median CIELAB a*b*
// difference between the two renders. The status line names the level used.

FadedBalancerUnified::BalanceAnalysis
FadedBalancerUnified::analyzeBalance(double time, int scope, const fbmatch::RGB *pick) {
  BalanceAnalysis out;
  if (!_srcClip) return out;
  fbdensity::SolverInputs inputs = analysisInputs(time);
  if (pick) {
    inputs.hasNeutralHint = true;
    std::copy(pick->begin(), pick->end(), inputs.neutralHint);
  }
  fbdensity::NoiseAccumulator lastNoise;
  int lastFrames = 0;
  auto solveFrames = [&](const std::vector<double> &times,
                         std::vector<std::vector<fbdensity::Sample>> *perFrame,
                         std::vector<fbdensity::Sample> &all) {
    fbdensity::NoiseAccumulator noise;
    const size_t budget = std::max<size_t>(25000, 160000 / std::max<size_t>(1, times.size()));
    fbdensity::SolverInputs in = inputs;
    in.framesSampled = 0;
    all.clear();
    for (double t : times) {
      std::vector<fbdensity::Sample> frame;
      if (!gatherAnalysisFrame(t, budget, frame, noise)) continue;
      in.framesSampled++;
      all.insert(all.end(), frame.begin(), frame.end());
      if (perFrame) perFrame->push_back(std::move(frame));
    }
    lastNoise = noise;
    lastFrames = in.framesSampled;
    return fbdensity::solveOpticalDensity(all, noise, in);
  };
  auto settingsOf = [&](const OpticalDensityAnalysisResult &r) {
    fbdensity::UnfadeSettings s = densitySettingsAt(time);
    if (s.workflowMode == 2) s.workflowMode = 0;
    s.endpoints.on = 0;
    s.tone = r.tone;
    s.tone.on = r.detected && r.tone.on ? 1 : 0;
    for (int c = 0; c < 3; ++c) {
      s.base[c] = r.detected && !r.tone.on ? float(r.baseOffset[c]) : 0.0f;
      s.gain[c] = r.detected && !r.tone.on ? float(r.dyeGain[c]) : 1.0f;
      s.gamma[c] = r.detected && !r.tone.on ? float(r.midGamma[c]) : 1.0f;
      s.anchor[c] = r.detected ? float(r.anchorDensity[c]) : 0.15f;
    }
    s.crosstalk = r.detected && !r.tone.on ? float(r.crosstalk) : 0.0f;
    return s;
  };
  auto finish = [&](const OpticalDensityAnalysisResult &r,
                    const std::vector<fbdensity::Sample> &samples,
                    const std::string &label, const std::string &note) {
    out.scopeLabel = label;
    out.result = r;
    out.levelNote = note;
    // Neutral Black & White stays a manual Expert tool: measured, never
    // switched on by Balance.
    out.result.endpoints = fbdensity::solveNeutralEndpoints(samples, settingsOf(r));
  };
  auto fmt = [](double v) {
    std::ostringstream o;
    o << std::fixed << std::setprecision(1) << v;
    return o.str();
  };

  // Shared reel memory: every Balance saves the shot it analysed, so shots
  // balanced later on the same Reel can be checked against it (hosts such as
  // Resolve give each shot its own instance that sees only its own clip).
  const std::string reel = currentReelName();
  fbreel::Store &store = fbreel::Store::instance();
  double clipMin = time, clipMax = time;
  try {
    const OfxRangeD range = _srcClip->getFrameRange();
    if (std::isfinite(range.min) && std::isfinite(range.max)) {
      clipMin = range.min;
      clipMax = range.max;
    }
  } catch (...) {
  }
  auto entryFor = [&](const std::vector<double> &times,
                      const std::vector<fbdensity::Sample> &samples) {
    double tMin = time, tMax = time;
    for (double t : times) { tMin = std::min(tMin, t); tMax = std::max(tMax, t); }
    return fbreel::makeEntry(samples, lastNoise, lastFrames, clipMin, clipMax, tMin, tMax);
  };
  auto save = [&](const fbreel::ShotEntry &entry, fbreel::Snapshot &snap) {
    if (reel.empty()) return std::string();
    if (entry.samples.size() < 256) {
      snap = store.load(reel);
      return std::string(" | Not saved to reel '") + reel + "' (too little picture)";
    }
    snap = store.add(reel, entry);
    return std::string(" | Saved to ") + reelSummary(reel, snap);
  };
  const bool picks = inputs.hasNeutralHint || inputs.hasPick2;

  if (scope == kScopeClip && !reel.empty()) {
    fbreel::Snapshot snap = store.load(reel);
    if (snap.entries.size() >= fbreel::kMinPeers) {
      std::vector<fbdensity::Sample> pooled;
      fbdensity::NoiseAccumulator noise;
      int frames = 0;
      fbreel::poolEntries(snap.entries, pooled, noise, frames);
      fbdensity::SolverInputs in = inputs;
      in.framesSampled = std::max(2, frames);
      std::vector<fbdensity::Sample> work = pooled;
      OpticalDensityAnalysisResult r = fbdensity::solveOpticalDensity(work, noise, in);
      if (r.detected) {
        finish(r, pooled, "reel " + reel, "Whole reel '" + reel + "' (chosen): " +
                              std::to_string(snap.entries.size()) +
                              " saved shots pooled" + reelSummaryTail(snap));
        return out;
      }
    }
  }

  if (scope != kScopeAuto) {
    std::vector<fbdensity::Sample> samples;
    // Resolve: the clip is the shot, so "Whole reel/clip" without 3 saved
    // shots falls back to the shot instead of sampling a meaningless range.
    const bool clipIsShot = scope == kScopeClip && hostClipIsShot();
    const std::vector<double> times = analysisTimes(time, clipIsShot ? kScopeShot : scope);
    OpticalDensityAnalysisResult r = solveFrames(times, nullptr, samples);
    const char *level = scope == kScopeFrame ? "Current frame"
                        : scope == kScopeShot ? "Shot"
                        : clipIsShot ? "Shot (whole reel needs 3 saved shots on this Reel)"
                                     : "Whole clip";
    // Keep explicit Current Frame overrides self-contained so one unusual
    // frame never pollutes the shared Reel memory used by other shots.
    if (scope == kScopeFrame) {
      finish(r, samples, scope == kScopeFrame || r.framesSampled == 1 ? "current frame" : level, std::string(level) + " (chosen)");
      return out;
    }
    fbreel::Snapshot snap;
    const std::string saved = save(entryFor(times, samples), snap);
    finish(r, samples, scope == kScopeFrame || r.framesSampled == 1 ? "current frame" : level, std::string(level) + " (chosen)" + saved);
    return out;
  }

  std::vector<fbdensity::Sample> shotSamples;
  const std::vector<double> shotTimes = analysisTimes(time, kScopeShot);
  OpticalDensityAnalysisResult shot = solveFrames(shotTimes, nullptr, shotSamples);
  const fbreel::ShotEntry self = entryFor(shotTimes, shotSamples);
  fbreel::Snapshot snap;
  const std::string saved = save(self, snap);
  const std::vector<fbreel::ShotEntry> others = fbreel::othersThan(snap.entries, self);
  const std::string reelLabel = "reel '" + reel + "'";
  const std::string peersLabel = std::to_string(others.size()) +
                                 (others.size() == 1 ? " shot in " : " shots in ") + reelLabel;

  // Whole-clip check for hosts that give the plug-in the whole reel as one
  // clip (Natron, Nuke). The shot is solved together with the whole clip at
  // equal weight, the same per-shot blend Resolve gets from its reel: on a
  // faded trailer this scored 6.8 / 4.9 / 5.0 against the grade, where one
  // whole-clip balance stays near 7.3-7.8 in shadows. An odd-one-out shot
  // takes the clip alone; neutral picks keep the shot's own solve. With
  // final == false the check gives way to the reel route when the clip is
  // unavailable, unsolvable or no larger than the shot.
  auto clipCheck = [&](bool final, const std::string &reelNote) -> bool {
    std::vector<double> clipTimes = analysisTimes(time, kScopeClip);
    double shotSpan = 0.0;
    if (!shotTimes.empty()) {
      const auto mm = std::minmax_element(shotTimes.begin(), shotTimes.end());
      shotSpan = *mm.second - *mm.first;
    }
    const bool clipLarger = clipTimes.size() >= 2 &&
        (clipTimes.back() - clipTimes.front()) >= 4.0 * (shotSpan + 24.0);
    if (!clipLarger) {
      if (!final) return false;
      finish(shot, shotSamples, shot.framesSampled == 1 ? "current frame" : "shot", "Shot solve used" + reelNote +
                                    " (whole-clip check unavailable in this host or clip)" + saved);
      return true;
    }
    std::vector<std::vector<fbdensity::Sample>> clipFrames;
    std::vector<fbdensity::Sample> clipSamples;
    OpticalDensityAnalysisResult clip = solveFrames(clipTimes, &clipFrames, clipSamples);
    const fbdensity::NoiseAccumulator clipNoise = lastNoise;
    const int clipFrameCount = lastFrames;
    if (!clip.detected) {
      if (!final) return false;
      finish(shot, shotSamples, shot.framesSampled == 1 ? "current frame" : "shot", "Shot solve used" + reelNote +
                                    " (the whole clip could not be solved for a check)" + saved);
      return true;
    }
    if (!shot.detected && !shot.alreadyBalanced) {
      finish(clip, clipSamples, "whole clip", "Whole clip: the shot could not be solved on its own" + reelNote + saved);
      return true;
    }
    const fbdensity::UnfadeSettings shotSet = settingsOf(shot), clipSet = settingsOf(clip);
    const float shotDiff = fbdensity::solutionDisagreement(shotSamples, shotSet, clipSet);
    std::vector<float> peers;
    const size_t nPeers = std::min<size_t>(6, clipFrames.size());
    for (size_t k = 0; k < nPeers; ++k) {
      const auto &frame = clipFrames[(k * clipFrames.size()) / nPeers];
      if (frame.size() < 256) continue;
      std::vector<fbdensity::Sample> copy = frame;
      fbdensity::NoiseAccumulator noise;
      fbdensity::SolverInputs in = inputs;
      in.framesSampled = 1;
      OpticalDensityAnalysisResult r = fbdensity::solveOpticalDensity(copy, noise, in);
      if (r.detected) peers.push_back(fbdensity::solutionDisagreement(frame, settingsOf(r), clipSet));
    }
    float typical = 0.0f;
    if (!peers.empty()) {
      std::vector<float> sorted = peers;
      typical = fbdensity::quantileOf(sorted, 0.5);
    }
    const float limit = std::max(15.0f, 3.0f * typical);
    if (shotDiff > limit && !picks) {
      finish(clip, clipSamples, "whole clip",
             "Whole clip: the shot was the odd one out (differs " + fmt(shotDiff) +
                 " from the clip; clip frames typically " + fmt(typical) + ")" + reelNote + saved);
      return true;
    }
    if (shotDiff > limit) {
      finish(shot, shotSamples, shot.framesSampled == 1 ? "current frame" : "shot",
             "Shot solve kept because neutral picks are set (odd one out against the clip: differs " +
                 fmt(shotDiff) + ")" + reelNote + saved);
      return true;
    }
    if (!picks && shotSamples.size() >= 256) {
      // Equal weight: repeat (or thin) the shot's samples to match the clip's.
      std::vector<fbdensity::Sample> pooled = clipSamples;
      const size_t target = std::max<size_t>(clipSamples.size(), 256);
      pooled.reserve(pooled.size() + target);
      for (size_t i = 0; i < target; ++i)
        pooled.push_back(shotSamples[(i * shotSamples.size()) / target]);
      fbdensity::SolverInputs bin = inputs;
      bin.framesSampled = std::max(2, clipFrameCount + 1);
      std::vector<fbdensity::Sample> work = pooled;
      fbdensity::NoiseAccumulator bnoise = clipNoise;
      OpticalDensityAnalysisResult blend = fbdensity::solveOpticalDensity(work, bnoise, bin);
      if (blend.detected) {
        finish(blend, shotSamples, "shot and clip",
               "Clip + shot balance: shot solved together with the whole clip at equal "
               "weight (shot differs " + fmt(shotDiff) + " vs typical " + fmt(typical) +
                   ", limit " + fmt(limit) + ")" + reelNote + saved);
        return true;
      }
    }
    finish(shot, shotSamples, shot.framesSampled == 1 ? "current frame" : "shot",
           std::string(picks ? "Shot solve kept because neutral picks are set: agrees with the whole clip (differs "
                             : "Shot: agrees with the whole clip (differs ") +
               fmt(shotDiff) + ", limit " + fmt(limit) + ")" + reelNote + saved);
    return true;
  };
  if (!hostClipIsShot() && clipCheck(false, std::string()))
    return out;

  std::string reelNote;
  if (others.size() >= fbreel::kMinPeers) {
    fbreel::PeerCheck pc = fbreel::checkAgainstReel(shotSamples, shot, others, inputs, settingsOf);
    if (pc.checked) {
      if (pc.useReel && !(picks && shot.detected)) {
        finish(pc.reel, shotSamples, "reel " + reel,
               shot.detected || shot.alreadyBalanced
                   ? "Reel balance used: the shot was the odd one out against " +
                         peersLabel + " (differs " + fmt(pc.shotDiff) +
                         "; shots typically " + fmt(pc.typical) + ")" + saved
                   : "Reel balance used: the shot could not be solved on its own (" +
                         peersLabel + ")" + saved);
      } else if (pc.useReel) {
        finish(shot, shotSamples, shot.framesSampled == 1 ? "current frame" : "shot",
               "Shot solve kept because neutral picks are set (odd one out against " +
                   peersLabel + ": differs " + fmt(pc.shotDiff) + ")" + saved);
      } else if (pc.blended && !picks) {
        finish(pc.blend, shotSamples, "shot and reel " + reel,
               "Reel + shot balance: shot solved together with " + peersLabel +
                   " at equal weight (shot differs " + fmt(pc.shotDiff) + " vs typical " +
                   fmt(pc.typical) + ", limit " + fmt(pc.limit) + ")" + saved);
      } else {
        finish(shot, shotSamples, shot.framesSampled == 1 ? "current frame" : "shot",
               std::string(picks ? "Shot solve kept because neutral picks are set: agrees with "
                                 : "Shot solve kept: agrees with ") +
                   peersLabel + " (differs " + fmt(pc.shotDiff) + " vs typical " +
                   fmt(pc.typical) + ", limit " + fmt(pc.limit) + ")" + saved);
      }
      return out;
    }
    reelNote = "; " + reelLabel + " check skipped: " + pc.reason;
  } else {
    reelNote = "; " + reelLabel + " has " + std::to_string(others.size()) +
               (others.size() == 1 ? " other shot" : " other shots") +
               ", peer check needs " + std::to_string(fbreel::kMinPeers);
  }

  // Not enough saved shots: fall back to the host clip when it holds the
  // whole reel (Natron, Nuke), otherwise keep the shot. In Resolve each
  // timeline shot is its own clip, so a whole-clip check would only compare
  // the shot with itself.
  if (hostClipIsShot()) {
    finish(shot, shotSamples, shot.framesSampled == 1 ? "current frame" : "shot", "Shot solve used" + reelNote +
                                  " (in this host each shot only sees its own clip; balance more shots on the same Reel)" + saved);
    return out;
  }
  clipCheck(true, reelNote);
  return out;
}

std::string FadedBalancerUnified::currentReelName() {
  std::string name;
  if (_reelName) _reelName->getValue(name);
  size_t a = name.find_first_not_of(" \t\r\n");
  size_t b = name.find_last_not_of(" \t\r\n");
  name = a == std::string::npos ? std::string() : name.substr(a, b - a + 1);
  return name;
}

std::string FadedBalancerUnified::reelSummary(const std::string &reel,
                                              const fbreel::Snapshot &snap) {
  return "reel '" + reel + "' (" + std::to_string(snap.entries.size()) +
         (snap.entries.size() == 1 ? " shot saved" : " shots saved") + ")" +
         reelSummaryTail(snap);
}

void FadedBalancerUnified::shotGradeError(const std::string &message) {
  OFX::Log::error(true, "[DustBuster] %s", message.c_str());
  try {
    sendMessage(OFX::Message::eMessageWarning, "shotGrade", message);
  } catch (const std::exception &) {
    // The message suite is optional. The plug-in log above retains the reason.
  }
}

void FadedBalancerUnified::solveShotBalance(double time, const fbmatch::RGB *pick) {
  // A CUT in DIAMANT can sit inside one continuous input sequence. The
  // host owns the filter range. Only the parked frame supplies evidence.
  const auto balance = analyzeBalance(time, kScopeFrame, pick);
  const auto &result = balance.result;
  if (!result.detected && !result.alreadyBalanced)
    throw std::runtime_error("Insufficient evidence. Park on a representative frame with detail and try again.");
  const auto solved = fbshot::fromSolve(result);
  const auto text = fbshot::encode(solved);
  fbshot::readBalance(text);
  std::string base;
  if (_shotBalance) _shotBalance->getValueAtTime(time, base);
  {
    std::lock_guard<PluginMutex> lock(_liveGradeMutex);
    _liveBalance = solved;
    _liveBalanceText = text;
    _liveBalanceBaseText = base;
    _hasLiveBalance = true;
  }
  try {
    fbshot::copyGrade(text);
    OFX::Log::print("[DustBuster] Calculated Auto Balance from OFX frame %.0f and copied to clipboard (Ctrl+V in Shot Balance to save).", time);
  } catch (const std::exception &e) {
    OFX::Log::print("[DustBuster] Calculated Auto Balance from OFX frame %.0f (auto-copy skipped: %s; press Copy Balance to copy).", time, e.what());
  }
}

void FadedBalancerUnified::copyActiveShotBalance(double time) {
  std::string text;
  if (_shotBalance) _shotBalance->getValueAtTime(time, text);
  {
    std::lock_guard<PluginMutex> lock(_liveGradeMutex);
    if (_hasLiveBalance && text == _liveBalanceBaseText && !_liveBalanceText.empty())
      text = _liveBalanceText;
  }
  if (text.empty())
    throw std::runtime_error("Run Auto Balance or Pick Neutral first, then press Copy Balance.");
  fbshot::readBalance(text);
  fbshot::copyGrade(text);
  OFX::Log::print("[DustBuster] Copied Auto Balance to clipboard.");
}

void FadedBalancerUnified::pickNeutralAtPosition(double time) {
  try {
    std::unique_ptr<OFX::Image> image(_srcClip->fetchImage(time));
    if (!image) throw std::runtime_error("Source frame unavailable.");
    double x, y;
    fetchDouble2DParam("neutralPosition")->getValue(x, y);
    const auto bounds = image->getBounds();
    const auto scale = image->getRenderScale();
    const int w = bounds.x2 - bounds.x1, h = bounds.y2 - bounds.y1;
    // Hosts without normalized defaults use the centre until a position is entered.
    const bool useCenter = x == -1. && y == -1.;
    // DIAMANT exposes a plain number pair. New picks use fractions of the
    // image. Older projects with a pixel position still use canonical coordinates.
    const bool fractions = _shotBalance && x >= 0 && x <= 1 && y >= 0 && y <= 1;
    const double par = (image->getPixelAspectRatio() > 1e-4) ? image->getPixelAspectRatio() : 1.0;
    const double px = useCenter ? w * .5 : fractions ? x * (w - 1)
                                                       : x * scale.x / par - bounds.x1;
    const double py = useCenter ? h * .5 : fractions ? y * (h - 1) : y * scale.y - bounds.y1;
    if (!(px >= 0 && px < w && py >= 0 && py < h))
      throw std::runtime_error("Place the neutral point inside the image.");
    auto read = [&](int sx, int sy, fbmatch::RGB &rgb) {
      float rgba[4];
      auto ptr = image->getPixelAddress(bounds.x1 + sx, bounds.y1 + sy);
      if (!ptr || !readHostPixelAsFloat(ptr, image->getPixelDepth(), image->getPixelComponents(), rgba)
          || !(rgba[3] > .01f)) return false;
      rgb = {rgba[0], rgba[1], rgba[2]};
      return std::all_of(rgb.begin(), rgb.end(), [](float c) { return std::isfinite(c); });
    };
    const auto pick = fbmatch::samplePatch(w, h, px / w, py / h, read);
    if (*std::min_element(pick.begin(), pick.end()) <= 1e-5f)
      throw std::runtime_error("Choose a lighter neutral with detail in every channel.");
    image.reset();
    if (_shotBalance) { solveShotBalance(time, &pick); return; }
    int scope = kScopeAuto;
    _analysisScope->getValue(scope);
    applyBalanceAnalysis(time, scope, &pick);
  } catch (const std::exception &e) {
    if (_shotBalance) shotGradeError(e.what());
    else _analysisStatus->setValue(std::string("Pick ignored. ") + e.what());
  }
}

void FadedBalancerUnified::applyBalanceAnalysis(double time, int scope, const fbmatch::RGB *pick) {
  if (_isAnalyzingFrame) return;
  _isAnalyzingFrame = true;
  bool editOpen = false;
  try {
    const BalanceAnalysis balance = analyzeBalance(time, scope, pick);
    const OpticalDensityAnalysisResult &analysis = balance.result;
    std::ostringstream status;
    status << balance.levelNote << " | " << analysis.statusMessage;
    if (analysis.detected && analysis.tone.on) {
      const double limit = _toneChromaLimit->getValueAtTime(time);
      if (limit > 0.0)
        status << " | Colour stretch limit " << std::fixed << std::setprecision(1) << limit << "x";
      else
        status << " | Colour stretch limit off";
    }
    if (!analysis.detected && !analysis.alreadyBalanced) {
      _analysisStatus->setValue("Insufficient evidence. Balance unchanged. Try another frame.");
      OFX::Log::print("[AutoBalance] %s", status.str().c_str());
      _isAnalyzingFrame = false;
      return;
    }
    beginEditBlock("Auto Balance");
    editOpen = true;
    if (pick && analysis.detected) _neutralHint->setValue((*pick)[0], (*pick)[1], (*pick)[2]);
    _analysisStatus->setValue(analysis.detected ? "Balanced using " + balance.scopeLabel + "."
                                               : "Source already balanced.");
    _dyeHealthStatus->setValue(analysis.healthMessage);
    _dyeHealthEstimate->setValue(
        analysis.dyeHealth[0], analysis.dyeHealth[1], analysis.dyeHealth[2]);
    _rangeRecoveryMode->setValue(0);
    {
      const auto &e = analysis.endpoints;
      _neutralBlack->setValue(e.endpoints.black[0], e.endpoints.black[1],
                              e.endpoints.black[2]);
      _neutralWhite->setValue(e.endpoints.white[0], e.endpoints.white[1],
                              e.endpoints.white[2]);
    }
    const bool tone = analysis.detected && analysis.tone.on;
    if (tone) {
      writeToneBalance(analysis.tone);
      // The tone curve replaces the legacy curve; show the legacy values as
      // identity so nothing hidden still acts on the picture.
      _densityBaseOffset->setValue(0.0, 0.0, 0.0);
      _densityDyeGain->setValue(1.0, 1.0, 1.0);
      _densityMidGamma->setValue(1.0, 1.0, 1.0);
      _densityAnchor->setValue(analysis.anchorDensity[0], analysis.anchorDensity[1],
                               analysis.anchorDensity[2]);
      _densityCrosstalk->setValue(0.0);
    } else if (analysis.detected) {
      clearToneBalance();
      _densityBaseOffset->setValue(
          analysis.baseOffset[0], analysis.baseOffset[1], analysis.baseOffset[2]);
      _densityDyeGain->setValue(
          analysis.dyeGain[0], analysis.dyeGain[1], analysis.dyeGain[2]);
      _densityMidGamma->setValue(
          analysis.midGamma[0], analysis.midGamma[1], analysis.midGamma[2]);
      _densityAnchor->setValue(
          analysis.anchorDensity[0], analysis.anchorDensity[1],
          analysis.anchorDensity[2]);
      _densityCrosstalk->setValue(analysis.crosstalk);
    } else {
      clearToneBalance();
      _densityBaseOffset->setValue(0.0, 0.0, 0.0);
      _densityDyeGain->setValue(1.0, 1.0, 1.0);
      _densityMidGamma->setValue(1.0, 1.0, 1.0);
      _densityAnchor->setValue(0.15, 0.15, 0.15);
      _densityCrosstalk->setValue(0.0);
    }
    if (analysis.detected) {
      int workflowMode = 0;
      _workflowMode->getValue(workflowMode);
      if (workflowMode == 1) {
        _exactSourceLuma->setValue(true);
        double curGuard = 0.5;
        _shadowNoiseGuard->getValue(curGuard);
        if (curGuard < 0.65) _shadowNoiseGuard->setValue(0.65);
      }
    }
    endEditBlock();
    editOpen = false;
    OFX::Log::print("[AutoBalance] %s | %s", status.str().c_str(),
                    analysis.healthMessage.c_str());
  } catch (const std::exception &error) {
    if (editOpen) { endEditBlock(); editOpen = false; }
    _analysisStatus->setValue(std::string("Analysis failed: ") + error.what());
    _dyeHealthStatus->setValue("Analysis failed");
    OFX::Log::error(true, "[AutoBalance] Failed: %s", error.what());
  } catch (...) {
    if (editOpen) { endEditBlock(); editOpen = false; }
    _analysisStatus->setValue("Analysis failed with an unknown error");
    _dyeHealthStatus->setValue("Analysis failed");
    OFX::Log::error(true, "[AutoBalance] Failed with an unknown error");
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

  // Fusion can send a static-parameter edit before a playhead time exists.
  // Fetching that sentinel as a frame can stall the host during project save.
  const bool balanceRequest = p_ParamName == "autoBalanceFrame" || p_ParamName == "sampleNeutralPosition";
  const bool matchRequest = p_ParamName == "captureFrameMatch" || p_ParamName == "autoDetectMatchPatch" ||
                            p_ParamName == "matchPatch1TargetPreset";
  if (_shotBalance && (balanceRequest || p_ParamName == "captureFrameMatch") &&
      p_Args.reason != OFX::eChangeUserEdit) return;
  if (balanceRequest || matchRequest) {
    bool available = std::isfinite(p_Args.time) && _srcClip->isConnected();
    // DustBuster's cut markers do not make new OFX clips. Its reported
    // input range can exclude the actual playhead. Fetch the parked image.
    if (available && !_shotBalance) {
      try {
        const auto range = _srcClip->getFrameRange();
        if (std::isfinite(range.min) && std::isfinite(range.max) && range.min <= range.max)
          available = p_Args.time >= range.min && p_Args.time <= range.max;
      } catch (const std::exception &) {
        // A host can provide the current image without advertising a range.
      }
    }
    if (!available) {
      auto *status = balanceRequest ? _analysisStatus : fetchStringParam("referenceStatus");
      if (_shotBalance && p_Args.reason == OFX::eChangeUserEdit &&
          (balanceRequest || p_ParamName == "captureFrameMatch"))
        shotGradeError("No current source frame. Park on the shot and try again.");
      else status->setValue("No current source frame. Park on the shot and try again.");
      return;
    }
  }

  if (_shotBalance && (p_ParamName == "autoBalanceFrame" || p_ParamName == "captureFrameMatch")) {
    try {
      if (p_ParamName == "autoBalanceFrame") {
        solveShotBalance(p_Args.time);
      } else {
        fbmatch::WholeFrameFit fit{};
        _match.capture(_srcClip, p_Args.time, true, false, &fit);
        _match.setLiveMatch(fit, p_Args.time);
        try {
          fbshot::copyGrade(fbshot::encode(fit));
          OFX::Log::print("[DustBuster] Calculated reference fit from OFX frame %.0f, %d/12 hue sectors, and copied to clipboard (Ctrl+V in Shot Match to save).",
                          p_Args.time, fit.hue.matchedSectors);
        } catch (const std::exception &e) {
          OFX::Log::print("[DustBuster] Calculated reference fit from OFX frame %.0f, %d/12 hue sectors (auto-copy skipped: %s; press Copy Reference Match to copy).",
                          p_Args.time, fit.hue.matchedSectors, e.what());
        }
      }
    } catch (const std::exception &e) { shotGradeError(e.what()); }
    return;
  }
  if (_shotBalance && (p_ParamName == "copyShotBalance" || p_ParamName == "copyShotMatch")) {
    if (p_Args.reason != OFX::eChangeUserEdit) return;
    try {
      if (p_ParamName == "copyShotBalance") {
        copyActiveShotBalance(p_Args.time);
      } else {
        const std::string text = _match.copyableMatchText(p_Args.time);
        if (text.empty())
          throw std::runtime_error("Run Match Whole Frame first, then press Copy Reference Match.");
        fbshot::copyGrade(text);
        OFX::Log::print("[DustBuster] Copied reference match to clipboard.");
      }
    } catch (const std::exception &e) { shotGradeError(e.what()); }
    return;
  }
  if (_shotBalance && p_ParamName == "dustShotBalance") {
    std::lock_guard<PluginMutex> lock(_liveGradeMutex);
    _hasLiveBalance = false;
    _liveBalanceBaseText.clear();
    return;
  }
  if (_shotBalance && p_ParamName == "dustShotMatch") {
    _match.clearLiveMatch();
    return;
  }
  if (p_ParamName == "pickMatchInViewer") {
    auto picker = _match.images();
    auto *host = OFX::getImageEffectHostDescription();
    if (!host || !host->supportsOverlays) {
      fetchStringParam("referenceStatus")
          ->setValue("Use the source and reference positions or the colour "
                     "swatches in this host.");
      return;
    }
    if (picker && picker->time == p_Args.time) {
      _match.closePicker();
      fetchStringParam("referenceStatus")->setValue("Viewer picker closed.");
    } else
      _match.capture(_srcClip, p_Args.time, false, true);
    return;
  }
  // Only a user's choice fills the swatch; preset loads restore saved values.
  if (p_ParamName.rfind("matchPatch", 0) == 0 && p_ParamName.size() > 11 &&
      p_ParamName[10] >= '1' && p_ParamName[10] <= '4') {
    const int patchIdx = p_ParamName[10] - '1';
    const std::string suffix = p_ParamName.substr(11);
    if (suffix == "TargetPreset") {
      if (p_Args.reason != OFX::eChangeUserEdit) return;
      _isAnalyzingFrame = true;
      try {
        _match.applyTargetPreset(p_ParamName.substr(0, 11), _srcClip, p_Args.time);
      } catch (...) {}
      _isAnalyzingFrame = false;
      return;
    }
    if (suffix == "Source") {
      if (p_Args.reason != OFX::eChangeUserEdit) return;
      _isAnalyzingFrame = true;
      try {
        _match.onSourceEdited(patchIdx, _srcClip, p_Args.time);
      } catch (...) {}
      _isAnalyzingFrame = false;
      return;
    }
    if (suffix == "Target") {
      if (p_Args.reason != OFX::eChangeUserEdit) return;
      _isAnalyzingFrame = true;
      try {
        _match.onTargetEdited(patchIdx, _srcClip, p_Args.time);
      } catch (...) {}
      _isAnalyzingFrame = false;
      return;
    }
  }
  if (p_ParamName == "autoDetectMatchPatch") {
    _isAnalyzingFrame = true;
    try {
      _match.autoDetectPatch(0, _srcClip, p_Args.time, true);
    } catch (...) {}
    _isAnalyzingFrame = false;
    return;
  }
  if (p_ParamName == "referenceSplitPreview") {
    if (p_Args.reason == OFX::eChangeUserEdit) {
      bool on = false;
      _referenceSplitPreview->getValue(on);
      auto *status = fetchStringParam("referenceStatus");
      if (on) {
        const std::string path = _match.effectiveStillPath(p_Args.time);
        const bool hasRef = !path.empty() || (_match.reference && _match.reference->isConnected());
        status->setValue(
            hasRef
                ? "Reference split active: eyedropper Sample Colour on the left and Target Colour on the right, then turn off Show Reference Split."
                : "Choose a Reference Still (PNG or JPEG) first to view the side-by-side split.");
      } else {
        status->setValue("Reference split closed.");
      }
    }
    return;
  }
  if (p_ParamName == "chooseReferenceStill") {
    if (p_Args.reason != OFX::eChangeUserEdit) return;
    auto *status = fetchStringParam("referenceStatus");
    try {
      std::string picked;
      const std::string current = _match.effectiveStillPath(p_Args.time);
      if (!fbfile::pickReferenceStill(current, picked)) return;
      _match.closePicker();
      fetchStringParam("referenceFile")->setValue(picked);
      _match.setChosenStillPath(picked);
      const std::string msg = "Selected reference still: " + fbfile::displayName(picked) + ". Press Match Whole Frame.";
      status->setValue(msg);
      OFX::Log::print("[FadedBalancerUnified] %s (%s)", msg.c_str(), picked.c_str());
    } catch (const std::exception &e) {
      if (_shotBalance) shotGradeError(e.what());
      else status->setValue(e.what());
    }
    return;
  }
  if (p_ParamName == "chooseCubePath") {
    if (p_Args.reason != OFX::eChangeUserEdit) return;
    auto *status = fetchStringParam("referenceStatus");
    try {
      std::string picked;
      const std::string current = _match.effectiveCubePath(p_Args.time);
      if (!fbfile::pickCubeSavePath(current, picked)) return;
      fetchStringParam("referenceCubePath")->setValue(picked);
      _match.setChosenCubePath(picked);
      const std::string msg = "LUT output: " + fbfile::displayName(picked) + ". Press Export LUT.";
      status->setValue(msg);
      OFX::Log::print("[FadedBalancerUnified] %s (%s)", msg.c_str(), picked.c_str());
    } catch (const std::exception &e) {
      if (_shotBalance) shotGradeError(e.what());
      else status->setValue(e.what());
    }
    return;
  }
  if (p_ParamName == "referenceFile" || p_ParamName == "referenceEncoding") {
    _match.closePicker();
    if (p_ParamName == "referenceFile") {
      if (!_shotBalance && p_Args.reason == OFX::eChangeUserEdit)
        _match.clearChosenStillPath();
      else
        _match.invalidateStillCache();
    }
    if (p_ParamName == "referenceEncoding")
      _match.refreshTargetPresets();
    return;
  }
  if (p_ParamName == "referenceCubePath") {
    if (!_shotBalance && p_Args.reason == OFX::eChangeUserEdit)
      _match.clearChosenCubePath();
    return;
  }
  if (p_ParamName == "referenceStatus" ||
      p_ParamName == "matchSourcePoint" ||
      p_ParamName == "matchReferencePoint" || p_ParamName == "matchSlot" ||
      p_ParamName == "matchSourceArea" || p_ParamName == "matchReferenceArea")
    return;
  if (p_ParamName == "exportMatchCube") {
    _match.exportCube(p_Args.time, p_Args.reason == OFX::eChangeUserEdit);
    return;
  }
  if (p_ParamName == "captureFrameMatch" ||
      p_ParamName == "captureMatchPatch") {
    _match.capture(_srcClip, p_Args.time, p_ParamName == "captureFrameMatch");
    return;
  }
  if (p_ParamName == "sampleNeutralPosition") {
    pickNeutralAtPosition(p_Args.time);
    return;
  }
  if (p_ParamName == "autoBalanceFrame") {
    int archetype = 0;
    _fadeArchetype->getValue(archetype);
    if (archetype == 4) {
      applyCurrentFrameAnalysis(p_Args.time);
      return;
    }
    int workflow = 0;
    _workflowMode->getValue(workflow);
    if (workflow == 2)
      _workflowMode->setValue(0);
    int scope = kScopeAuto;
    _analysisScope->getValue(scope);
    applyBalanceAnalysis(p_Args.time, scope);
    return;
  }
  if (p_ParamName == "clearReelMemory") {
    const std::string reel = currentReelName();
    if (reel.empty()) { _analysisStatus->setValue("Enter the name of the reel to clear."); return; }
    const bool ok = fbreel::Store::instance().clear(reel);
    _analysisStatus->setValue(ok ? "Reel '" + reel + "' memory cleared on this computer"
                                 : "Reel '" + reel + "' memory cleared, but its file could not be removed");
    return;
  }
  if (p_ParamName == "reelName") {
    if (p_Args.reason == OFX::eChangeUserEdit) {
      const std::string reel = currentReelName();
      _analysisStatus->setValue(reel.empty() ? "Reel sharing off."
          : "Using " + reelSummary(reel, fbreel::Store::instance().load(reel)));
    }
    return;
  }
  if (p_ParamName == "resetAutoUnfade") {
    resetAutoUnfadeSolution();
    return;
  }
  if (p_ParamName == "clearManualSettings") {
    clearHiddenManualSettings();
    return;
  }
  if (p_ParamName == "analyzeShot") {
    int workflowMode = 0;
    _workflowMode->getValue(workflowMode);
    if (workflowMode == 2) {
      _isAnalyzingFrame = true;
      _workflowMode->setValue(0);
      _isAnalyzingFrame = false;
    }
    applyBalanceAnalysis(p_Args.time, kScopeShot);
    return;
  }
  if (p_ParamName == "analyzeReel") {
    int workflowMode = 0;
    _workflowMode->getValue(workflowMode);
    if (workflowMode == 2) {
      _isAnalyzingFrame = true;
      _workflowMode->setValue(0);
      _isAnalyzingFrame = false;
    }
    applyBalanceAnalysis(p_Args.time, kScopeClip);
    return;
  }
  if (p_ParamName == "analyzeFrame") {
    applyCurrentFrameAnalysis(p_Args.time);
    return;
  }
  if (p_ParamName == "workflowMode") {
    int workflowMode = 0;
    _workflowMode->getValue(workflowMode);
    if (workflowMode == 1) {
      _isAnalyzingFrame = true;
      _exactSourceLuma->setValue(true);
      double curGuard = 0.5;
      _shadowNoiseGuard->getValue(curGuard);
      if (curGuard < 0.65) _shadowNoiseGuard->setValue(0.65);
      _isAnalyzingFrame = false;
    }
    return;
  }
  if (p_ParamName == "neutralHint" || p_ParamName == "neutralPick2") {
    // DIAMANT replays parameter values as user edits during renders.
    if (_shotBalance) return;
    if (p_Args.reason != OFX::eChangeUserEdit) return;
    // A new neutral pick re-runs Balance at the chosen scope.
    double hr = 0.0, hg = 0.0, hb = 0.0;
    (p_ParamName == "neutralHint" ? _neutralHint : _neutralPick2)
        ->getValueAtTime(p_Args.time, hr, hg, hb);
    if (std::max(hr, std::max(hg, hb)) > 1e-4) {
      int workflowMode = 0;
      _workflowMode->getValue(workflowMode);
      if (workflowMode != 2) {
        int scope = kScopeAuto;
        _analysisScope->getValue(scope);
        applyBalanceAnalysis(p_Args.time, scope);
      }
    }
    return;
  }
  if (p_ParamName == "toneEndpoints" || p_ParamName == "toneWhite" ||
      p_ParamName == "toneHighlights" || p_ParamName == "toneMids" ||
      p_ParamName == "toneShadows" || p_ParamName == "toneBlack") {
    // DIAMANT restores the explicit tone switch along with these hidden rows.
    if (_shotBalance) return;
    // Editing the balance by hand turns the tone curve on.
    if (p_Args.reason == OFX::eChangeUserEdit && !_toneBalanceOn->getValue()) {
      _isAnalyzingFrame = true;
      _toneBalanceOn->setValue(true);
      _isAnalyzingFrame = false;
    }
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
  if (_srcClip && _srcClip->isConnected()) {
    p_Args.setOutputPremultiplication(_srcClip->getPreMultiplication());
  } else {
    p_Args.setOutputPremultiplication(OFX::eImageUnPreMultiplied);
  }

  // Keep the host's native clip depth. Integer restoration pipelines are
  // converted to packed float by the GPU bridge and converted back on output.
  OFX::Log::print("[FadedBalancerUnified] getClipPreferences: Preserving host-native clip bit depth and premultiplication");
}

////////////////////////////////////////////////////////////////////////////////
// OFX COMPLIANCE: Identity Check
////////////////////////////////////////////////////////////////////////////////

bool FadedBalancerUnified::isIdentity(const OFX::IsIdentityArguments &p_Args,
                                      OFX::Clip *&identityClip,
                                      double &identityTime) {
  if (_referenceSplitPreview && _referenceSplitPreview->getValueAtTime(p_Args.time)) return false;
  if (_shotBalance) {
    fbshot::Balance saved;
    if (savedBalanceAt(p_Args.time, saved)) return false;
  }
  const auto match = _match.settings(p_Args.time);
  if (match.coverage || (match.mix > 0 && (match.count || match.palette > 0))) return false;
  if (neutralEndpointsAt(p_Args.time).on) return false;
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

  const auto density = densitySettingsAt(p_Args.time);
  const double epsilon = 1e-6;
  const bool densityIsIdentity = density.workflowMode == 2 ||
      std::abs(density.strength) < epsilon || fbdensity::isIdentity(density);

  // Check if all parameters are at their defaults
  if (densityIsIdentity &&
      rangeRecoveryMode == 0 &&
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
        isDiamantHost();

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

#include "FadedBalancerPickerOverlay.h"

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
    if (OFX::getImageEffectHostDescription()->supportsOverlays) {
      static fbmatch::PickerDescriptor picker;
      auto *entry=reinterpret_cast<void *>(picker.getMainEntry());
      auto &props=p_Desc.getPropertySet();
      if (OFX::Private::gDrawSuite)
        props.propSetPointer(kOfxImageEffectPluginPropOverlayInteractV2,entry,false);
#ifdef FB_PICKER_GL
      props.propSetPointer(kOfxImageEffectPluginPropOverlayInteractV1,entry,false);
#endif
    }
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
    p_Desc.setTemporalClipAccess(true);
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
    srcClip->setTemporalClipAccess(true);
    srcClip->setSupportsTiles(kSupportsTiles);
    srcClip->setIsMask(false);
    OFX::Log::print("[FadedBalancerUnified] Factory::describeInContext() - Source clip defined (RGB/RGBA)");

    if (p_Context == eContextGeneral) {
      auto *ref=p_Desc.defineClip("Reference");
      ref->addSupportedComponent(ePixelComponentRGBA);
      ref->addSupportedComponent(ePixelComponentRGB);
      ref->setOptional(true); ref->setIsMask(false); ref->setSupportsTiles(false);
    }
    ClipDescriptor *dstClip = p_Desc.defineClip(kOfxImageEffectOutputClipName);
    dstClip->addSupportedComponent(ePixelComponentRGB);
    dstClip->addSupportedComponent(ePixelComponentRGBA);
    dstClip->setSupportsTiles(kSupportsTiles);
    OFX::Log::print("[FadedBalancerUnified] Factory::describeInContext() - Output clip defined (RGB/RGBA)");

    // Host-adaptive UI: restoration/compositing hosts use plain labels and
    // lightweight section separators instead of groups.
    const bool useCompatibilityLayout = usesCompatibilityLayout();
    // DustBuster persists operator-entered grades on its own filter ranges.
    const bool dustBuster = isDiamantHost();

    // The automatic edition uses one ordered page of tasks that reads the same in
    // every host, including Phoenix and DIAMANT, which show no tabs or groups.
    // Manual correction lives in the Faded Balancer DCTL. Its controls, and
    // the expert solver controls, stay defined here as secret parameters with
    // their original IDs so older projects load and render unchanged.
    OFX::PageParamDescriptor *mainPage = p_Desc.definePageParam("Controls");
    OFX::PageParamDescriptor *currentPage = mainPage;
    bool hideSection = false;

    OFX::GroupParamDescriptor *activeGroup = nullptr;
    auto addToPage = [&](OFX::ParamDescriptor *param) {
      // Request enough UI precision for the 0.001 increments used throughout
      // the effect. Some restoration hosts still impose their own editor
      // precision, but OFX-compliant hosts can now display portable grades
      // such as 0.316 without rounding them to two decimal places.
      if (OFX::BaseDoubleParamDescriptor *doubleParam =
              dynamic_cast<OFX::BaseDoubleParamDescriptor *>(param)) {
        doubleParam->setDigits(3);
      }
      if (hideSection) {
        param->setIsSecret(true);
        return;
      }
      if (activeGroup && param != activeGroup) {
        param->setParent(*activeGroup);
      }
      if (currentPage) {
        currentPage->addChild(*param);
      }
    };

    auto beginGroup = [&](const char *id, const char *cleanLabel,
                          const char *richLabel, const char *hint,
                          bool openByDefault) {
      activeGroup = nullptr;
      if (hideSection) return;
      if (useCompatibilityLayout) {
        std::string sep = std::string("--- ") + cleanLabel + " ---";
        std::string paramName = "sectionLabel_" + std::string(id);
        OFX::BooleanParamDescriptor *param = p_Desc.defineBooleanParam(paramName);
        param->setLabels(sep.c_str(), sep.c_str(), sep.c_str());
        param->setScriptName(paramName);
        param->setDefault(false);
        param->setEnabled(false);
        param->setEvaluateOnChange(false);
        addToPage(param);
        return;
      }
      OFX::GroupParamDescriptor *grp = p_Desc.defineGroupParam(id);
      grp->setLabels(richLabel, richLabel, richLabel);
      grp->setHint(hint);
      grp->setOpen(openByDefault);
      addToPage(grp);
      activeGroup = grp;
    };

    // Everything after this is defined but hidden (see above).
    auto beginHidden = [&]() {
      activeGroup = nullptr;
      hideSection = true;
    };
    auto endHidden = [&]() {
      activeGroup = nullptr;
      hideSection = false;
    };

    auto setPhoenixLabel = [&](OFX::ParamDescriptor *param, const char *label) {
      param->setLabels(label, label, label);
    };

    auto addProParam = [&](OFX::ParamDescriptor *param) {
      addToPage(param);
    };

    OFX::GroupParamDescriptor *referenceGroup = nullptr;
    auto labelMatch = [&](OFX::ParamDescriptor *p, const std::string &label) {
      p->setLabels(label, label, label);
      addToPage(p);
    };
    auto choiceMatch = [&](const std::string &id, const char *label,
                           std::initializer_list<const char *> options) {
      auto *p = p_Desc.defineChoiceParam(id);
      for (auto option : options)
        p->appendOption(option);
      p->setAnimates(false);
      labelMatch(p, label);
      return p;
    };
    auto sliderMatch = [&](const std::string &id, const char *label, double low,
                           double high, double def) {
      auto *p = p_Desc.defineDoubleParam(id);
      p->setRange(low, high);
      p->setDisplayRange(low, high);
      p->setDefault(def);
      p->setIncrement(.001);
      labelMatch(p, label);
      return p;
    };
    auto pairMatch = [&](const char *id, const char *label, double low,
                         double high, double def) {
      auto *p = p_Desc.defineDouble2DParam(id);
      p->setRange(low, low, high, high);
      p->setDisplayRange(low, low, high, high);
      p->setDefault(def, def);
      p->setAnimates(false);
      labelMatch(p, label);
      return p;
    };
    auto subMatch = [&](const std::string &id, const std::string &label) {
      activeGroup = referenceGroup;
      if (referenceGroup) {
        auto *p = p_Desc.defineGroupParam(id);
        p->setOpen(false);
        labelMatch(p, label);
        activeGroup = p;
      } else
        beginGroup(id.c_str(), label.c_str(), label.c_str(), "", false);
    };

    auto shotGradeField = [&](const char *id, const char *label, const char *hint) {
      auto *p = p_Desc.defineStringParam(id);
      p->setStringType(eStringTypeSingleLine);
      p->setAnimates(false);
      p->setDefault("");
      p->setHint(hint);
      labelMatch(p, label);
    };

    // ========== AUTO BALANCE ==========
    beginGroup("quickRestoreGroup", "Balance", "Balance", "", true);
    {
      auto *p = p_Desc.definePushButtonParam("autoBalanceFrame");
      p->setLabels("Auto Balance", "Auto Balance", "Auto Balance");
      p->setHint(dustBuster
          ? "Calculate Auto Balance on the current frame and copy it to the clipboard (press Ctrl+V then Enter in Shot Balance below to apply and save on this filter range)."
          : "Balance the current shot using available frames. The result holds until the next analysis.");
      addToPage(p);
    }
    {
      OFX::StringParamDescriptor *param =
          p_Desc.defineStringParam("analysisStatus");
      param->setLabels("Analysis Status", "Analysis Status", "Analysis Status");
      param->setScriptName("analysisStatus");
      param->setStringType(dustBuster ? OFX::eStringTypeSingleLine : OFX::eStringTypeLabel);
      param->setDefault("Not analyzed");
      param->setAnimates(false);
      if (dustBuster) param->setIsSecret(true);
      param->setEnabled(false);
      param->setEvaluateOnChange(false);
      addToPage(param);
    }
    {
      OFX::DoubleParamDescriptor *param =
          p_Desc.defineDoubleParam("autoUnfadeStrength");
      param->setLabels("Balance Strength", "Balance Strength", "Balance Strength");
      param->setScriptName("autoUnfadeStrength");
      param->setDefault(1.0);
      param->setRange(0.0, 1.0);
      param->setDisplayRange(0.0, 1.0);
      param->setIncrement(0.001);
      param->setDoubleType(OFX::eDoubleTypeScale);
      param->setHint("Master blend of the automated optical-density restoration");
      addToPage(param);
    }
    {
      auto *p = p_Desc.defineBooleanParam("compareBalance");
      p->setDefault(false);
      p->setAnimates(false);
      p->setHint("Show the original on the left and the result on the right. Turn off before delivery.");
      labelMatch(p, "Before / After");
    }
    {
      auto *p = p_Desc.defineDouble2DParam("neutralPosition");
      if (dustBuster) {
        p->setDisplayRange(0, 0, 1, 1);
        p->setIncrement(.01);
        p->setDefault(.5, .5);
        p->setHint("Enter horizontal and vertical positions from 0 to 1. The centre is 0.5, 0.5. Then press Pick Neutral.");
      } else {
        auto &props = p->getPropertySet();
        props.propSetString(kOfxParamPropDoubleType, kOfxParamDoubleTypeXYAbsolute, 0, false);
        props.propSetString(kOfxParamPropDefaultCoordinateSystem, kOfxParamCoordinatesNormalised, 0, false);
        const bool normalizedDefault =
            props.propGetString(kOfxParamPropDefaultCoordinateSystem, 0, false) == kOfxParamCoordinatesNormalised;
        p->setUseHostNativeOverlayHandle(true);
        const double center = normalizedDefault ? .5 : -1.;
        p->setDefault(center, center);
        p->setHint("Place the point on a known neutral in the source, or enter its X and Y position. Then press Pick Neutral.");
      }
      p->setAnimates(false);
      p->setEvaluateOnChange(false);
      labelMatch(p, dustBuster ? "Neutral Position (0-1)" : "Neutral Position");
    }
    labelMatch(p_Desc.definePushButtonParam("sampleNeutralPosition"), "Pick Neutral");
    {
      OFX::PushButtonParamDescriptor *param =
          p_Desc.definePushButtonParam("resetAutoUnfade");
      param->setLabels("Reset Balance", "Reset Balance", "Reset Balance");
      param->setScriptName("resetAutoUnfade");
      param->setHint("Clear the solved Auto Balance back to identity");
      addToPage(param);
    }

    beginGroup("targetMatchGroup", "Match One Colour", "Match One Colour", "", true);
    {
      auto *t = p_Desc.defineChoiceParam("matchPatch1TargetPreset");
      t->appendOption("Choose a target / saved custom");
      for (const auto &m : fbmatch::memoryColours())
        t->appendOption(m.name);
      t->setDefault(0);
      t->setAnimates(false);
      t->setHint("Pick a Skin tone or built-in material to automatically detect matching "
                 "colours in the frame and guide them to that target — no point-pick needed. "
                 "Use Find Colour Again to measure the selected material on another frame.");
      labelMatch(t, "Target Preset");
    }
    {
      auto *det = p_Desc.definePushButtonParam("autoDetectMatchPatch");
      det->setHint("Re-scan the current balanced frame to auto-detect the material chosen "
                   "in Target Preset (skin, foliage, sky, etc.) and measure its full frame spread.");
      labelMatch(det, "Find Colour Again");
    }
    choiceMatch("matchPatch1Mode", "Action",
                {"Off", "Match colour", "Protect colour"})
        ->setHint("Selecting a target activates matching when the colour is found. "
                  "Choose 'Off' to bypass or 'Protect colour' to lock this colour.");
    sliderMatch("matchPatch1Strength", "Match Strength", 0, 1, 1);
    {
      auto *cov = p_Desc.defineBooleanParam("matchCoverage");
      cov->setDefault(false);
      cov->setHint("Preview which pixels are affected by Target Matching (white = full match, black = untouched).");
      labelMatch(cov, "Show Affected Colours");
    }

    beginGroup("referenceStillGroup", "Match a Reference Still", "Match a Reference Still", "", true);
    {
      auto *file = p_Desc.defineStringParam("referenceFile");
      file->setStringType(eStringTypeFilePath);
      file->setFilePathExists(true);
      file->setAnimates(false);
      file->setEvaluateOnChange(false);
      file->setHint("Path to a PNG or JPEG reference still, or press Choose Still... below to browse.");
      labelMatch(file, "Reference Still");
      auto *browseStill = p_Desc.definePushButtonParam("chooseReferenceStill");
      browseStill->setHint("Open a file picker to choose a PNG or JPEG reference still.");
      labelMatch(browseStill, "Choose Still...");
    }
    {
      auto *encoding =
          choiceMatch("referenceEncoding", "Still encoding",
                      {"Same as source", "sRGB still to linear Rec.709"});
      encoding->setEvaluateOnChange(false);
    }
    {
      auto *btn = p_Desc.definePushButtonParam("captureFrameMatch");
      btn->setHint(dustBuster
          ? "Calculate the reference match on the current frame and copy it to the clipboard (press Ctrl+V then Enter in Shot Match below to apply and save on this filter range)."
          : "Use a colour copy of the same frame for the closest match. A different picture guides "
            "the overall palette. With little surviving colour the match can tint neutrals.");
      labelMatch(btn, "Match Whole Frame");
    }
    labelMatch(p_Desc.defineBooleanParam("frameMatchEnabled"), "Use Reference Match");
    sliderMatch("frameMatchStrength", "Whole-Frame Strength", 0, 1, .75)
        ->setHint("Blend strength of the full-reference / colour-chart transformation.");
    {
      auto *status = p_Desc.defineStringParam("referenceStatus");
      status->setStringType(dustBuster ? eStringTypeSingleLine : eStringTypeLabel);
      if (dustBuster) status->setIsSecret(true);
      status->setEnabled(false);
      status->setAnimates(false);
      status->setEvaluateOnChange(false);
      status->setDefault("Choose a colour target or a reference still.");
      labelMatch(status, "Reference Status");
    }

    // The DustBuster copy action always samples the parked frame.
    if (dustBuster) beginHidden();
    beginGroup("reelSettingsGroup", "Reel Settings", "Reel Settings", "", true);
    {
      auto *p = p_Desc.defineChoiceParam("analysisScope");
      p->setLabels("Balance Mode", "Balance Mode", "Balance Mode");
      p->setScriptName("analysisScope");
      p->appendOption("Auto (Shot + Reel)");
      p->appendOption("Current Frame");
      p->appendOption("Current Shot");
      p->appendOption("Whole Reel");
      p->setDefault(0);
      p->setAnimates(false);
      p->setEvaluateOnChange(false);
      p->setHint("Auto (Shot + Reel) solves the current shot and cross-checks it against "
                 "the Reel (recommended). Current Frame solves only the frame at the playhead "
                 "without altering the Reel memory. Current Shot solves the shot alone. "
                 "Whole Reel applies the pooled Reel solution.");
      addToPage(p);
    }
    {
      auto *p = p_Desc.defineStringParam("reelName");
      p->setLabels("Reel", "Reel", "Reel");
      p->setScriptName("reelName");
      p->setStringType(OFX::eStringTypeSingleLine);
      p->setDefault("");
      p->setAnimates(false);
      p->setEvaluateOnChange(false);
      p->setHint("Leave empty for an independent balance. Shots with the same Reel name share a memory on this computer so Auto "
                 "and Whole Reel stay consistent across cuts. Use one name per print reel.");
      addToPage(p);
    }
    {
      auto *param = p_Desc.definePushButtonParam("clearReelMemory");
      param->setLabels("Clear reel memory", "Clear reel memory", "Clear reel memory");
      param->setScriptName("clearReelMemory");
      param->setHint("Forget every shot saved under the current Reel name on this computer. Grades already applied are not changed.");
      addToPage(param);
    }

    if (dustBuster) endHidden();
    if (dustBuster) {
      beginGroup("copyGradeGroup", "Copy / Paste Grade", "Copy / Paste Grade",
                 "Copy the calculated balance or reference match and paste it here (Ctrl+V, Enter) to save it on this filter range or copy it to another shot.",
                 true);
      {
        auto *btn = p_Desc.definePushButtonParam("copyShotBalance");
        btn->setHint("Copy the calculated or saved Auto Balance to the clipboard (Ctrl+V into Shot Balance to save or transfer).");
        labelMatch(btn, "Copy Balance");
      }
      shotGradeField("dustShotBalance", "Shot Balance (Ctrl+V to save)",
          "Paste a copied balance here (Ctrl+V) and press Enter to save it on this filter range. Clear it to remove.");
      {
        auto *btn = p_Desc.definePushButtonParam("copyShotMatch");
        btn->setHint("Copy the calculated or saved Reference Match to the clipboard (Ctrl+V into Shot Match to save or transfer).");
        labelMatch(btn, "Copy Reference Match");
      }
      shotGradeField("dustShotMatch", "Shot Match (Ctrl+V to save)",
          "Paste a copied reference match here (Ctrl+V) and press Enter to save it on this filter range. Clear it to remove.");
    }
    beginGroup("exportGroup", "Export LUT", "Export LUT", "", true);
    {
      auto *cubePath = p_Desc.defineStringParam("referenceCubePath");
      cubePath->setStringType(eStringTypeFilePath);
      cubePath->setFilePathExists(false);
      cubePath->setAnimates(false);
      cubePath->setEvaluateOnChange(false);
      cubePath->setHint("Destination .cube path, or leave empty to choose a file when pressing Export LUT.");
      labelMatch(cubePath, "New .cube file");
      auto *browseCube = p_Desc.definePushButtonParam("chooseCubePath");
      browseCube->setHint("Open a Save dialog to choose where the 3D .cube LUT will be written.");
      labelMatch(browseCube, "Choose .cube...");
      auto *exportButton = p_Desc.definePushButtonParam("exportMatchCube");
      exportButton->setHint(
          "Export Auto Balance plus the reference match in normalized RGB (opens a Save dialog if New .cube file is empty).");
      labelMatch(exportButton, "Export LUT");
    }

    // Saved parameters from earlier editions retain their IDs and values.
    beginHidden();
    {
      OFX::ChoiceParamDescriptor *param =
          p_Desc.defineChoiceParam("channelIsolation");
      param->setLabels("Channel Preview", "Channel Preview", "Channel Preview");
      param->setScriptName("channelIsolation");
      param->appendOption("Normal");
      param->appendOption("Red Only");
      param->appendOption("Green Only");
      param->appendOption("Blue Only");
      param->appendOption("Split Wipe (Before / After)");
      param->appendOption("Recoverability Map (Dye Health)");
      param->appendOption("Chroma Diff (5x)");
      param->appendOption("Surviving Evidence Matte");
      param->setDefault(0);
      param->setHint("Inspect Before/After Split Wipe, individual RGB channels, Recoverability Map, 5x Chroma Diff, or Surviving Evidence Matte");
      addToPage(param);
    }
    {
      OFX::DoubleParamDescriptor *param =
          p_Desc.defineDoubleParam("splitWipePos");
      param->setLabels("Split Wipe Position", "Split Wipe Position", "Split Wipe Position");
      param->setScriptName("splitWipePos");
      param->setDefault(0.5);
      param->setRange(0.0, 1.0);
      param->setDisplayRange(0.0, 1.0);
      param->setIncrement(0.005);
      param->setDoubleType(OFX::eDoubleTypeScale);
      param->setHint("Horizontal divider position for Split Wipe preview (left = Original, right = Restored)");
      addToPage(param);
    }
    {
      OFX::RGBParamDescriptor *param =
          p_Desc.defineRGBParam("neutralHint");
      param->setLabels("Neutral pick 1", "Neutral pick 1", "Neutral pick 1");
      param->setScriptName("neutralHint");
      param->setDefault(0.0, 0.0, 0.0);
      param->setRange(0.0, 0.0, 0.0, 16.0, 16.0, 16.0);
      param->setDisplayRange(0.0, 0.0, 0.0, 1.0, 1.0, 1.0);
      param->setHint("Optional: eyedrop the source colour of something that should be grey, white or black. Balance re-runs and bends the curve near that brightness so it lands exactly on neutral. Leave at (0,0,0) for fully automatic.");
      addToPage(param);
    }
    {
      OFX::RGBParamDescriptor *param =
          p_Desc.defineRGBParam("neutralPick2");
      param->setLabels("Neutral pick 2", "Neutral pick 2", "Neutral pick 2");
      param->setScriptName("neutralPick2");
      param->setDefault(0.0, 0.0, 0.0);
      param->setRange(0.0, 0.0, 0.0, 16.0, 16.0, 16.0);
      param->setDisplayRange(0.0, 0.0, 0.0, 1.0, 1.0, 1.0);
      param->setHint("Optional second pick, ideally at a different brightness from pick 1 (one light, one dark). Leave at (0,0,0) for fully automatic.");
      addToPage(param);
    }
    {
      auto *srcSwatch = p_Desc.defineRGBParam("matchPatch1Source");
      srcSwatch->setDefault(.5, .5, .5);
      srcSwatch->setDisplayRange(0, 0, 0, 1, 1, 1);
      srcSwatch->setRange(-65504, -65504, -65504, 65504, 65504, 65504);
      srcSwatch->setAnimates(false);
      srcSwatch->setHint("Auto-filled by Target Preset / Auto-Detect Colour, or use the viewer "
                         "eyedropper to pick manually. Eyedroppering automatically measures the "
                         "frame-wide tone and chroma spread around your pick.");
      labelMatch(srcSwatch, "Sample Colour");
    }
    {
      auto *dstSwatch = p_Desc.defineRGBParam("matchPatch1Target");
      dstSwatch->setDefault(.5, .5, .5);
      dstSwatch->setDisplayRange(0, 0, 0, 1, 1, 1);
      dstSwatch->setRange(-65504, -65504, -65504, 65504, 65504, 65504);
      dstSwatch->setAnimates(false);
      dstSwatch->setHint("Auto-filled when choosing a Target Preset, or eyedropper a target "
                         "colour from the right side of Show Reference Split.");
      labelMatch(dstSwatch, "Target Colour");
    }
    sliderMatch("matchPatch1Range", "Colour Range", .02, .5, .15)
        ->setHint("Controls how far the match extends to similar colours. "
                  "Toggle 'Show Affected Colours' below to inspect the exact mask.");
    {
      auto *splitRef = p_Desc.defineBooleanParam("referenceSplitPreview");
      splitRef->setDefault(false);
      splitRef->setAnimates(false);
      splitRef->setHint("Show the balanced current frame on the left and the loaded Reference Still "
                        "on the right inside the normal viewer so you can eyedropper Sample Colour "
                        "(left) and Target Colour (right) without any overlay. Turn off when done.");
      labelMatch(splitRef, "Show Reference Split");
    }
    {
      auto *p = p_Desc.defineDouble2DParam("toneWhite");
      p->setLabels("White", "White", "White");
      p->setScriptName("toneWhite");
      p->setDimensionLabels("Warm", "Magenta");
      p->setDefault(0.0, 0.0);
      p->setRange(-400.0, -400.0, 400.0, 400.0);
      p->setDisplayRange(-50.0, -50.0, 50.0, 50.0);
      p->setIncrement(0.1);
      p->setHint("Balance at the white: warm (+) / cool (-) and magenta (+) / green (-), in density x 100.");
      addToPage(p);
    }
    {
      auto *p = p_Desc.defineDouble2DParam("toneHighlights");
      p->setLabels("Highlights", "Highlights", "Highlights");
      p->setScriptName("toneHighlights");
      p->setDimensionLabels("Warm", "Magenta");
      p->setDefault(0.0, 0.0);
      p->setRange(-400.0, -400.0, 400.0, 400.0);
      p->setDisplayRange(-50.0, -50.0, 50.0, 50.0);
      p->setIncrement(0.1);
      p->setHint("Balance at the highlights: warm (+) / cool (-) and magenta (+) / green (-), in density x 100.");
      addToPage(p);
    }
    {
      auto *p = p_Desc.defineDouble2DParam("toneMids");
      p->setLabels("Mids", "Mids", "Mids");
      p->setScriptName("toneMids");
      p->setDimensionLabels("Warm", "Magenta");
      p->setDefault(0.0, 0.0);
      p->setRange(-400.0, -400.0, 400.0, 400.0);
      p->setDisplayRange(-50.0, -50.0, 50.0, 50.0);
      p->setIncrement(0.1);
      p->setHint("Balance at the mid tones: warm (+) / cool (-) and magenta (+) / green (-), in density x 100.");
      addToPage(p);
    }
    {
      auto *p = p_Desc.defineDouble2DParam("toneShadows");
      p->setLabels("Shadows", "Shadows", "Shadows");
      p->setScriptName("toneShadows");
      p->setDimensionLabels("Warm", "Magenta");
      p->setDefault(0.0, 0.0);
      p->setRange(-400.0, -400.0, 400.0, 400.0);
      p->setDisplayRange(-50.0, -50.0, 50.0, 50.0);
      p->setIncrement(0.1);
      p->setHint("Balance at the shadows: warm (+) / cool (-) and magenta (+) / green (-), in density x 100.");
      addToPage(p);
    }
    {
      auto *p = p_Desc.defineDouble2DParam("toneBlack");
      p->setLabels("Black", "Black", "Black");
      p->setScriptName("toneBlack");
      p->setDimensionLabels("Warm", "Magenta");
      p->setDefault(0.0, 0.0);
      p->setRange(-400.0, -400.0, 400.0, 400.0);
      p->setDisplayRange(-50.0, -50.0, 50.0, 50.0);
      p->setIncrement(0.1);
      p->setHint("Balance at the black: warm (+) / cool (-) and magenta (+) / green (-), in density x 100.");
      addToPage(p);
    }
    {
      auto *p = p_Desc.defineDoubleParam("toneChromaLimit");
      p->setLabels("Colour stretch limit", "Colour stretch limit", "Colour stretch limit");
      p->setScriptName("toneChromaLimit");
      p->setDefault(3.0);
      p->setRange(0.0, 12.0);
      p->setDisplayRange(0.0, 12.0);
      p->setIncrement(0.1);
      p->setHint("Greys always follow the full curve; a colour's distance from grey is stretched at most this many times. 0 = off.");
      addToPage(p);
    }
    {
      auto *param = p_Desc.definePushButtonParam("clearManualSettings");
      param->setLabels("Clear manual settings", "Clear manual settings", "Clear manual settings");
      param->setScriptName("clearManualSettings");
      param->setHint("Older projects may carry manual corrections (lift/gamma/gain, channel "
                     "mixing, presets, single-channel recovery). Those controls now live in the "
                     "Faded Balancer DCTL; this resets them here. Auto Balance and matching are kept.");
      addToPage(param);
    }
    {
      auto *p = p_Desc.defineDouble2DParam("toneEndpoints");
      p->setLabels("White / black point", "White / black point", "White / black point");
      p->setScriptName("toneEndpoints");
      p->setDimensionLabels("White", "Black");
      p->setDefault(1.0, 0.01);
      p->setRange(1e-4, 1e-4, 65504.0, 65504.0);
      p->setDisplayRange(0.0, 0.0, 1.0, 1.0);
      p->setIncrement(0.001);
      p->setHint("Measured source green level of the shot's white and black. The five tones sit evenly between them in density.");
      addToPage(p);
      p->setDigits(4);
    }
    {
      OFX::ChoiceParamDescriptor *param =
          p_Desc.defineChoiceParam("workflowMode");
      param->setLabels("Workflow Mode", "Workflow Mode", "Workflow Mode");
      param->setScriptName("workflowMode");
      param->appendOption("Auto Unfade (Color)");
      param->appendOption("Pre-Balance for ML");
      param->appendOption("Manual (Bypass Auto)");
      param->setDefault(0);
      param->setHint("Auto Unfade restores faded dye density directly; Pre-Balance for ML locks exact source luminance and caps dead-channel noise; Manual bypasses the optical-density stage");
      addToPage(param);
    }
    {
      OFX::ChoiceParamDescriptor *param =
          p_Desc.defineChoiceParam("fadeArchetype");
      param->setLabels("Fade Archetype", "Fade Archetype", "Fade Archetype");
      param->setScriptName("fadeArchetype");
      param->appendOption("Auto Detect");
      param->appendOption("Eastman Pink Fade");
      param->appendOption("Yellowed / Vinegar");
      param->appendOption("Cyan / Green Cast");
      param->appendOption("Single-Channel Recovery (v1.7)");
      param->setDefault(0);
      param->setHint("Selects the physical dye-fading prior and anchor preference for automatic analysis");
      addToPage(param);
    }
    {
      OFX::DoubleParamDescriptor *param =
          p_Desc.defineDoubleParam("castNeutrality");
      param->setLabels("Neutrality / Cast Guard", "Neutrality / Cast Guard", "Neutrality / Cast Guard");
      param->setScriptName("castNeutrality");
      param->setDefault(1.0);
      param->setRange(0.0, 1.0);
      param->setDisplayRange(0.0, 1.0);
      param->setIncrement(0.001);
      param->setDoubleType(OFX::eDoubleTypeScale);
      param->setHint("Blends the source colour with the solved colour at the balanced luminance.");
      addToPage(param);
    }
    {
      OFX::DoubleParamDescriptor *param =
          p_Desc.defineDoubleParam("dyeRecoveryAmount");
      param->setLabels("Dye / Color Recovery", "Dye / Color Recovery", "Dye / Color Recovery");
      param->setScriptName("dyeRecoveryAmount");
      param->setDefault(1.0);
      param->setRange(0.0, 1.5);
      param->setDisplayRange(0.0, 1.5);
      param->setIncrement(0.001);
      param->setDoubleType(OFX::eDoubleTypeScale);
      param->setHint("Scales optical-density dye concentration recovery and crosstalk unmixing within the noise ceiling");
      addToPage(param);
    }
    {
      OFX::DoubleParamDescriptor *param =
          p_Desc.defineDoubleParam("shadowNoiseGuard");
      param->setLabels("Shadow & Noise Guard", "Shadow & Noise Guard", "Shadow & Noise Guard");
      param->setScriptName("shadowNoiseGuard");
      param->setDefault(0.50);
      param->setRange(0.0, 1.0);
      param->setDisplayRange(0.0, 1.0);
      param->setIncrement(0.001);
      param->setDoubleType(OFX::eDoubleTypeScale);
      param->setHint("Cleans near-black colour veils and faded-channel grain by neutralizing the deepest shadows, and tightens the maximum density gain cap");
      addToPage(param);
    }
    {
      OFX::BooleanParamDescriptor *param =
          p_Desc.defineBooleanParam("exactSourceLuma");
      param->setLabels("Exact Source Luminance", "Exact Source Luminance", "Exact Source Luminance");
      param->setScriptName("exactSourceLuma");
      param->setDefault(false);
      param->setHint("Preserves exact Rec.709 source luminance across the full pipeline (recommended for Pre-Balance for ML and color-only passes)");
      addToPage(param);
    }
    {
      auto *p = p_Desc.defineBooleanParam("neutralEndpoints");
      p->setLabels("Neutral black & white", "Neutral black & white", "Neutral black & white");
      p->setScriptName("neutralEndpoints");
      p->setDefault(false);
      p->setHint("Map the measured black and white of the Auto Balance result to neutral grey at their own luminance.");
      addToPage(p);
    }
    {
      auto *p = p_Desc.defineRGBParam("neutralBlack");
      p->setLabels("Measured black", "Measured black", "Measured black");
      p->setScriptName("neutralBlack");
      p->setDefault(0.0, 0.0, 0.0);
      p->setRange(-1.0, -1.0, -1.0, 1.0, 1.0, 1.0);
      p->setDisplayRange(0.0, 0.0, 0.0, 0.5, 0.5, 0.5);
      p->setHint("Auto Balance colour of the frame's black.");
      addToPage(p);
    }
    {
      auto *p = p_Desc.defineRGBParam("neutralWhite");
      p->setLabels("Measured white", "Measured white", "Measured white");
      p->setScriptName("neutralWhite");
      p->setDefault(1.0, 1.0, 1.0);
      p->setRange(0.0, 0.0, 0.0, 65504.0, 65504.0, 65504.0);
      p->setDisplayRange(0.0, 0.0, 0.0, 1.0, 1.0, 1.0);
      p->setHint("Auto Balance colour of the frame's white (1.0 = no trusted white).");
      addToPage(p);
    }
    {
      OFX::StringParamDescriptor *param =
          p_Desc.defineStringParam("dyeHealthStatus");
      param->setLabels("Dye Health & Guards", "Dye Health & Guards", "Dye Health & Guards");
      param->setScriptName("dyeHealthStatus");
      param->setStringType(OFX::eStringTypeLabel);
      param->setDefault("Not analyzed");
      param->setAnimates(false);
      param->setEnabled(false);
      param->setEvaluateOnChange(false);
      addToPage(param);
    }
    // Diagnostic log preview. The legacy parameter ID is retained for grades.
    {
      OFX::BooleanParamDescriptor *param =
          p_Desc.defineBooleanParam("outputToCineon");
      param->setLabels("Diagnostic Log Preview", "Diagnostic Log Preview", "Diagnostic Log Preview");
      param->setScriptName("outputToCineon");
      param->setHint("Monotonic display compression for inspection; not a delivery transform");
      param->setDefault(false);
      addProParam(param);
    }

    // ========== MORE MATCH PATCHES & LUT EXPORT (Collapsed by default) ==========
    beginGroup("referenceMatchGroup", "More Match Patches & LUT Export",
               "More Match Patches & LUT Export",
               "Patches 2-4, whole-frame reference tuning, keep-colour anchors, .cube LUT export, and overlay sampler.",
               false);
    referenceGroup = activeGroup;
    sliderMatch("referenceMix", "Overall Match Mix", 0, 1, 1);
    sliderMatch("matchPatch1ToneRange", "Patch 1 Tone Range", .1, 3, .7);
    for (int i = 2; i <= 4; ++i) {
      const std::string id = "matchPatch" + std::to_string(i);
      subMatch(id + "Group", "Patch " + std::to_string(i));
      choiceMatch(id + "Mode", "Action",
                  {"Off", "Match colour", "Protect colour"});
      {
        auto *t = p_Desc.defineChoiceParam(id + "TargetPreset");
        t->appendOption("Custom / From Reference");
        for (const auto &m : fbmatch::memoryColours())
          t->appendOption(m.name);
        t->setDefault(0);
        t->setAnimates(false);
        t->setHint("Choose a built-in skin or material target, or use Custom Target Colour.");
        labelMatch(t, "Target Preset");
      }
      for (auto key : {"Source", "Target"}) {
        auto *p = p_Desc.defineRGBParam(id + key);
        p->setDefault(.5, .5, .5);
        p->setDisplayRange(0, 0, 0, 1, 1, 1);
        p->setRange(-65504, -65504, -65504, 65504, 65504, 65504);
        p->setAnimates(false);
        labelMatch(p, std::string(key) == "Source" ? "Sample Colour" : "Target Colour");
      }
      sliderMatch(id + "Range", "Colour Range", .02, .5, .12)
          ->setHint("Controls how far the patch extends to similar colours.");
      sliderMatch(id + "Strength", "Match Strength", 0, 1, 1);
      sliderMatch(id + "ToneRange", "Tone Range", .1, 3, .7);
    }
    subMatch("frameMatchSettings", "Whole-Frame Reference Settings");
    {
      auto *hc = p_Desc.defineStringParam("frameMatchHueCurve");
      hc->setStringType(OFX::eStringTypeSingleLine);
      hc->setDefault("");
      hc->setAnimates(false);
      hc->setHint("12-sector hue rotation (degrees) and chroma scale populated by Match Whole Frame. "
                  "Saved with the project and copy-pasteable across shots; clear to use legacy linear scale/offset.");
      labelMatch(hc, "Hue Calibration Curve");
    }
    pairMatch("frameMatchScale", "Red / blue chroma scale", .67, 1.5, 1);
    pairMatch("frameMatchOffset", "Red / blue chroma offset", -65504, 65504, 0)
        ->setDisplayRange(-.25, -.25, .25, .25);
    subMatch("matchKeepGroup", "Keep Unpicked Colours (Auto-Sampled)");
    {
      auto *p = p_Desc.defineBooleanParam("matchKeepOthers");
      p->setDefault(true);
      p->setAnimates(false);
      p->setHint("Reduce spill into other colours using scene colours automatically sampled from the frame.");
      labelMatch(p, "Keep unpicked colours");
      auto *count = p_Desc.defineIntParam("matchKeepCount");
      count->setRange(0, 8);
      count->setDisplayRange(0, 8);
      count->setDefault(0);
      count->setAnimates(false);
      labelMatch(count, "Keep colours in use");
      for (int i = 1; i <= 8; ++i) {
        auto *k = p_Desc.defineRGBParam("matchKeep" + std::to_string(i));
        k->setDefault(.5, .5, .5);
        k->setDisplayRange(0, 0, 0, 1, 1, 1);
        k->setRange(-65504, -65504, -65504, 65504, 65504, 65504);
        k->setAnimates(false);
        labelMatch(k, "Keep colour " + std::to_string(i));
      }
    }
    subMatch("matchSamplingGroup", "Coordinate / Overlay Sampler (Advanced)");
    {
      choiceMatch("matchSlot", "Save to",
                  {"Patch 1", "Patch 2", "Patch 3", "Patch 4"})
          ->setEvaluateOnChange(false);
      auto *pick = p_Desc.definePushButtonParam("pickMatchInViewer");
      pick->setHint("Optional OFX viewer overlay picker (requires OpenFX Overlay mode in host). "
                    "In DaVinci Resolve, prefer 'Show Reference Split' + native eyedropper above.");
      labelMatch(pick, "Pick in viewer");
      labelMatch(p_Desc.definePushButtonParam("captureMatchPatch"),
                 "Save patch pair");
      for (auto point :
           {std::make_pair("matchSourcePoint", "Source position"),
            std::make_pair("matchReferencePoint", "Reference position")}) {
        auto *p = pairMatch(point.first, point.second, 0, 1, .5);
        p->setEvaluateOnChange(false);
        p->setHint("Normalized picture coordinates, from bottom left.");
      }
      for (auto area :
           {std::make_pair("matchSourceArea", "Source area size"),
            std::make_pair("matchReferenceArea", "Reference area size")}) {
        auto *p = pairMatch(area.first, area.second, 0, 1, 0);
        p->setEvaluateOnChange(false);
        p->setHint("Width and height of a sampled box as a fraction of the picture; 0 samples a point.");
      }
    }

    // Still hidden: legacy density values, single-channel recovery, manual
    // grading, channel operations and presets (the DCTL edition's controls).

    // ========== SOLVED OPTICAL DENSITY (LEGACY / INSPECTABLE) ==========
    beginGroup("densitySolutionGroup", "SOLVED OPTICAL DENSITY", "Density adjustments (Legacy)",
               "Legacy optical-density curve parameters and direct scope triggers",
               false);
    {
      auto *p = p_Desc.defineBooleanParam("toneBalanceOn");
      p->setLabels("Tone balance curve", "Tone balance curve", "Tone balance curve");
      p->setScriptName("toneBalanceOn");
      p->setDefault(false);
      p->setHint("On: the 5-band tone balance values drive the picture. Off: the legacy optical density values below are used.");
      addToPage(p);
    }
    {
      OFX::PushButtonParamDescriptor *param =
          p_Desc.definePushButtonParam("analyzeShot");
      param->setLabels("Analyze Shot (Multi-Frame)", "Analyze Shot (Multi-Frame)", "Analyze Shot (Multi-Frame)");
      param->setScriptName("analyzeShot");
      param->setHint("Direct trigger for multi-frame shot analysis (equivalent to Balance Mode = Current Shot)");
      addToPage(param);
    }
    {
      OFX::PushButtonParamDescriptor *param =
          p_Desc.definePushButtonParam("analyzeReel");
      param->setLabels("Analyze Reel (Whole Clip)", "Analyze Reel (Whole Clip)", "Analyze Reel (Whole Clip)");
      param->setScriptName("analyzeReel");
      param->setHint("Direct trigger for whole-reel analysis (equivalent to Balance Mode = Whole Reel)");
      addToPage(param);
    }

    {
      OFX::RGBParamDescriptor *param =
          p_Desc.defineRGBParam("densityBaseOffset");
      param->setLabels("Base Stain Offset (D)", "Base Stain Offset (D)", "Base Stain Offset (D)");
      param->setScriptName("densityBaseOffset");
      param->setDefault(0.0, 0.0, 0.0);
      param->setRange(-3.0, -3.0, -3.0, 3.0, 3.0, 3.0);
      param->setDisplayRange(-1.0, -1.0, -1.0, 1.0, 1.0, 1.0);
      param->setHint("Solved per-channel base stain offset in optical density units");
      addToPage(param);
    }
    {
      OFX::RGBParamDescriptor *param =
          p_Desc.defineRGBParam("densityDyeGain");
      param->setLabels("Dye Recovery Gain", "Dye Recovery Gain", "Dye Recovery Gain");
      param->setScriptName("densityDyeGain");
      param->setDefault(1.0, 1.0, 1.0);
      param->setRange(0.25, 0.25, 0.25, 6.0, 6.0, 6.0);
      param->setDisplayRange(0.5, 0.5, 0.5, 4.0, 4.0, 4.0);
      param->setHint("Solved per-channel dye concentration expansion factor in optical density space");
      addToPage(param);
    }
    {
      OFX::RGBParamDescriptor *param =
          p_Desc.defineRGBParam("densityMidGamma");
      param->setLabels("Midtone Curvature", "Midtone Curvature", "Midtone Curvature");
      param->setScriptName("densityMidGamma");
      param->setDefault(1.0, 1.0, 1.0);
      param->setRange(0.4, 0.4, 0.4, 2.5, 2.5, 2.5);
      param->setDisplayRange(0.5, 0.5, 0.5, 2.0, 2.0, 2.0);
      param->setHint("Solved per-channel midtone curvature in optical density (1 = straight)");
      addToPage(param);
    }
    {
      OFX::RGBParamDescriptor *param =
          p_Desc.defineRGBParam("densityAnchor");
      param->setLabels("Highlight Density Anchor", "Highlight Density Anchor", "Highlight Density Anchor");
      param->setScriptName("densityAnchor");
      param->setDefault(0.15, 0.15, 0.15);
      param->setRange(-1.0, -1.0, -1.0, 3.0, 3.0, 3.0);
      param->setDisplayRange(0.0, 0.0, 0.0, 1.0, 1.0, 1.0);
      param->setHint("Highlight optical density pivot around which dye concentration expands");
      addToPage(param);
    }
    {
      OFX::DoubleParamDescriptor *param =
          p_Desc.defineDoubleParam("densityCrosstalk");
      param->setLabels("Dye Crosstalk Unmix", "Dye Crosstalk Unmix", "Dye Crosstalk Unmix");
      param->setScriptName("densityCrosstalk");
      param->setDefault(0.0);
      param->setRange(0.0, 1.0);
      param->setDisplayRange(0.0, 1.0);
      param->setIncrement(0.005);
      param->setDoubleType(OFX::eDoubleTypeScale);
      param->setHint("Neutral-invariant chromogenic dye side-absorption unmixing strength");
      addToPage(param);
    }
    {
      OFX::RGBParamDescriptor *param =
          p_Desc.defineRGBParam("dyeHealthEstimate");
      param->setLabels("Surviving Dye Health (R/G/B)", "Surviving Dye Health (R/G/B)", "Surviving Dye Health (R/G/B)");
      param->setScriptName("dyeHealthEstimate");
      param->setDefault(1.0, 1.0, 1.0);
      param->setRange(0.0, 0.0, 0.0, 1.0, 1.0, 1.0);
      param->setDisplayRange(0.0, 0.0, 0.0, 1.0, 1.0, 1.0);
      param->setHint("Estimated surviving dye health (0..1) for Cyan(R), Magenta(G), and Yellow(B), driving the Recoverability Map");
      addToPage(param);
    }

    // ========== SECTION 4: PROGRESSIVE CHANNEL RECOVERY (v1.7) ==========
    beginGroup("rangeRecoveryGroup", "PROGRESSIVE CHANNEL RECOVERY", "Single-channel recovery",
               "Two-point single-channel endpoint matching with explicit donor selection",
               false);

    {
      OFX::PushButtonParamDescriptor *param =
          p_Desc.definePushButtonParam("analyzeFrame");
      param->setLabels("Analyze Current Frame", "Analyze Current Frame", "Analyze Current Frame");
      param->setScriptName("analyzeFrame");
      param->setHint("Find one uniquely imbalanced channel against two agreeing peers.");
      addToPage(param);
    }
    // Progressive two-point channel recovery (v1.7.0). OFX RGB parameters
    // provide host colour pickers and can be keyframed for changing shots.
    {
      OFX::ChoiceParamDescriptor *param =
          p_Desc.defineChoiceParam("rangeRecoveryMode");
      param->setLabels("Recovery Target", "Recovery Target", "Recovery Target");
      param->setScriptName("rangeRecoveryMode");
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
      OFX::ChoiceParamDescriptor *param =
          p_Desc.defineChoiceParam("rangeRecoveryReference");
      param->setLabels("Recovery Reference", "Recovery Reference", "Recovery Reference");
      param->setScriptName("rangeRecoveryReference");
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
      param->setLabels("Step 1 Dark Neutral", "Step 1 Dark Neutral", "Step 1 Dark Neutral");
      param->setScriptName("rangeRecoveryDark");
      param->setDefault(0.0, 0.0, 0.0);
      param->setRange(-16.0, -16.0, -16.0, 64.0, 64.0, 64.0);
      param->setDisplayRange(0.0, 0.0, 0.0, 1.0, 1.0, 1.0);
      param->setHint("Pick first; aligns the target channel at a neutral dark point");
      addToPage(param);
    }
    {
      OFX::RGBParamDescriptor *param =
          p_Desc.defineRGBParam("rangeRecoveryBright");
      param->setLabels("Step 2 Bright Neutral", "Step 2 Bright Neutral", "Step 2 Bright Neutral");
      param->setScriptName("rangeRecoveryBright");
      param->setDefault(1.0, 1.0, 1.0);
      param->setRange(-16.0, -16.0, -16.0, 64.0, 64.0, 64.0);
      param->setDisplayRange(0.0, 0.0, 0.0, 1.0, 1.0, 1.0);
      param->setHint("Pick second; completes the black-anchored range stretch");
      addToPage(param);
    }
    {
      OFX::DoubleParamDescriptor *param =
          p_Desc.defineDoubleParam("rangeRecoveryStrength");
      param->setLabels("Recovery Strength", "Recovery Strength", "Recovery Strength");
      param->setScriptName("rangeRecoveryStrength");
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
      param->setLabels("Recovery Max Gain", "Recovery Max Gain", "Recovery Max Gain");
      param->setScriptName("rangeRecoveryMaxGain");
      param->setDefault(4.0);
      param->setRange(1.0, 8.0);
      param->setDisplayRange(1.0, 8.0);
      param->setIncrement(0.01);
      param->setDoubleType(OFX::eDoubleTypeScale);
      param->setHint("Limit noise and grain amplification from a compacted channel");
      addToPage(param);
    }

    // ========== SECTION 5: MANUAL GRADING & FADE CONTROLS ==========
    beginGroup("manualGradeGroup", "MANUAL GRADING & FADE", "Manual grade",
               "Fade Correction, Global LGGO, and per-channel Red/Green/Blue LGGO controls",
               false);

    // Main controls
    {
      OFX::DoubleParamDescriptor *param =
          p_Desc.defineDoubleParam("fadeCorrection");
      param->setLabels("Fade Correction", "Fade Correction", "Fade Correction");
      param->setScriptName("fadeCorrection");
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
      param->setLabels("Global Offset", "Global Offset", "Global Offset");
      param->setScriptName("globalOffset");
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
      param->setLabels("Global Lift", "Global Lift", "Global Lift");
      param->setScriptName("globalShadows");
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
      param->setLabels("Global Gamma", "Global Gamma", "Global Gamma");
      param->setScriptName("globalMidtones");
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
      param->setLabels("Global Gain", "Global Gain", "Global Gain");
      param->setScriptName("globalHighlights");
      param->setHint("Lift or tame highlights");
      param->setDefault(1.0);
      param->setRange(0.1, 3.0);
      param->setIncrement(0.001);
      param->setDisplayRange(0.1, 3.0);
      param->setDoubleType(OFX::eDoubleTypeScale);
      addProParam(param);
    }

    // ========== RGB CHANNELS (inside Manual Grading group) ==========

    // Red channel controls
    // Red Offset
    {
      OFX::DoubleParamDescriptor *param = p_Desc.defineDoubleParam("redOffset");
      param->setLabels("Red Offset", "Red Offset", "Red Offset");
      param->setScriptName("redOffset");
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
      param->setLabels("Red Lift", "Red Lift", "Red Lift");
      param->setScriptName("redShadows");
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
      param->setLabels("Red Gamma", "Red Gamma", "Red Gamma");
      param->setScriptName("redMidtones");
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
      param->setLabels("Red Gain", "Red Gain", "Red Gain");
      param->setScriptName("redHighlights");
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
      param->setLabels("Green Offset", "Green Offset", "Green Offset");
      param->setScriptName("greenOffset");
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
      param->setLabels("Green Lift", "Green Lift", "Green Lift");
      param->setScriptName("greenShadows");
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
      param->setLabels("Green Gamma", "Green Gamma", "Green Gamma");
      param->setScriptName("greenMidtones");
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
      param->setLabels("Green Gain", "Green Gain", "Green Gain");
      param->setScriptName("greenHighlights");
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
      param->setLabels("Blue Offset", "Blue Offset", "Blue Offset");
      param->setScriptName("blueOffset");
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
      param->setLabels("Blue Lift", "Blue Lift", "Blue Lift");
      param->setScriptName("blueShadows");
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
      param->setLabels("Blue Gamma", "Blue Gamma", "Blue Gamma");
      param->setScriptName("blueMidtones");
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
      param->setLabels("Blue Gain", "Blue Gain", "Blue Gain");
      param->setScriptName("blueHighlights");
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
      param->setLabels("Preserve Luminance", "Preserve Luminance", "Preserve Luminance");
      param->setScriptName("preserveLuminance");
      param->setHint("Preserve Rec.709 luma across the per-channel stage only");
      param->setDefault(false);
      addProParam(param);
    }

    // ========== SECTION 6: CHANNEL OPERATIONS ==========
    beginGroup("channelOpsGroup", "CHANNEL OPERATIONS", "Channel operations",
               "RGB matrix mixing, tonal masks, min/max donor compositing, replacement, and channel removal",
               false);

    // v1.5.0 Channel Mixer - RGB matrix for highlight recovery
    {
      OFX::DoubleParamDescriptor *param =
          p_Desc.defineDoubleParam("redOutGreenIn");
      param->setLabels("Red from G", "Red from G", "Red from G");
      param->setScriptName("redOutGreenIn");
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
      param->setLabels("Red from B", "Red from B", "Red from B");
      param->setScriptName("redOutBlueIn");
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
      param->setLabels("Green from R", "Green from R", "Green from R");
      param->setScriptName("greenOutRedIn");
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
      param->setLabels("Green from B", "Green from B", "Green from B");
      param->setScriptName("greenOutBlueIn");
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
      param->setLabels("Blue from R", "Blue from R", "Blue from R");
      param->setScriptName("blueOutRedIn");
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
      param->setLabels("Blue from G", "Blue from G", "Blue from G");
      param->setScriptName("blueOutGreenIn");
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
      param->setLabels("Mixing Shadows", "Mixing Shadows", "Mixing Shadows");
      param->setScriptName("mixingShadowsStrength");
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
      param->setLabels("Mixing Highlights", "Mixing Highlights", "Mixing Highlights");
      param->setScriptName("mixingHighlightsStrength");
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
      param->setLabels("Donor Luminance", "Donor Luminance", "Donor Luminance");
      param->setScriptName("donorLuminanceAdjust");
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
      param->setLabels("Red Darken", "Red Darken", "Red Darken");
      param->setScriptName("redDarkenWith");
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
      param->setLabels("Red Lighten", "Red Lighten", "Red Lighten");
      param->setScriptName("redLightenWith");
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
      param->setLabels("Green Darken", "Green Darken", "Green Darken");
      param->setScriptName("greenDarkenWith");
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
      param->setLabels("Green Lighten", "Green Lighten", "Green Lighten");
      param->setScriptName("greenLightenWith");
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
      param->setLabels("Blue Darken", "Blue Darken", "Blue Darken");
      param->setScriptName("blueDarkenWith");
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
      param->setLabels("Blue Lighten", "Blue Lighten", "Blue Lighten");
      param->setScriptName("blueLightenWith");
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
      param->setLabels("Replace Red", "Replace Red", "Replace Red");
      param->setScriptName("copyRedSource");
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
      param->setLabels("Replace Green", "Replace Green", "Replace Green");
      param->setScriptName("copyGreenSource");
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
      param->setLabels("Replace Blue", "Replace Blue", "Replace Blue");
      param->setScriptName("copyBlueSource");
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
      param->setLabels("Channel Removal", "Channel Removal", "Channel Removal");
      param->setScriptName("channelRemovalMode");
      param->appendOption("None");
      param->appendOption("Remove Red");
      param->appendOption("Remove Green");
      param->appendOption("Remove Blue");
      param->appendOption("Remove All");
      param->setDefault(0);
      param->setHint("Mute channel(s) for check");
      addToPage(param);
    }

    // ========== SECTION 7: PRESETS & TEMPLATES ==========
    beginGroup("presetsGroup", "PRESETS & TEMPLATES", "Presets",
               "Built-in film-fading presets and custom JSON templates",
               false);
    {
      OFX::BooleanParamDescriptor *param =
          p_Desc.defineBooleanParam("presetTonalOnly");
      param->setLabels("Preset Tonal Only", "Preset Tonal Only", "Preset Tonal Only");
      param->setScriptName("presetTonalOnly");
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
      param->setLabels("Preset Name", "Preset Name", "Preset Name");
      param->setScriptName("saveTemplateName");
      param->setHint("Name for saving current settings as a custom preset");
      param->setDefault("");
      param->setStringType(OFX::eStringTypeSingleLine);
      addToPage(param);
    }

    {
      OFX::PushButtonParamDescriptor *param =
          p_Desc.definePushButtonParam("saveTemplate");
      param->setLabels("Save Preset", "Save Preset", "Save Preset");
      param->setScriptName("saveTemplate");
      param->setHint("Save current settings as a custom preset. The preset will appear in the main Preset dropdown above after reloading the plugin.");
      addToPage(param);
    }

    // About follows the same group/separator convention as the other sections.
    endHidden();
    {
      beginGroup("aboutGroup", "About", "About", "", false);
      OFX::StringParamDescriptor *v = p_Desc.defineStringParam("aboutVersion");
      v->setLabels("Version", "Version", "Version");
      v->setScriptName("aboutVersion");
      v->setStringType(OFX::eStringTypeLabel);
      v->setDefault("v1.10.0");
      v->setAnimates(false);
      v->setEnabled(false);
      addToPage(v);

      OFX::StringParamDescriptor *by = p_Desc.defineStringParam("aboutBy");
      by->setLabels("By", "By", "By");
      by->setScriptName("aboutBy");
      by->setStringType(OFX::eStringTypeLabel);
      by->setDefault("Fabio Bedoya");
      by->setAnimates(false);
      by->setEnabled(false);
      addToPage(by);

      OFX::StringParamDescriptor *msg = p_Desc.defineStringParam("aboutMessage");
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

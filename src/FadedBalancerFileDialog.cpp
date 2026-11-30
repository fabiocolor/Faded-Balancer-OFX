#include "FadedBalancerFileDialog.h"

#include <algorithm>
#include <cctype>
#include <stdexcept>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <commdlg.h>
#elif defined(__APPLE__)
#import <AppKit/AppKit.h>
#import <dispatch/dispatch.h>
#include <sys/stat.h>
#else
#include <errno.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace fbfile {
namespace {

// Avoid std::filesystem in the OFX shared library: DaVinci Resolve on Linux
// exports an older ABI std::filesystem::__cxx11::path from libProResRAW.so
// that collides with newer libstdc++ binaries at dynamic link time.
#ifdef _WIN32
std::wstring utf8ToWide(const std::string &s) {
  if (s.empty()) return {};
  const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
  if (n <= 0) return {};
  std::wstring out(size_t(n), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), out.data(), n);
  return out;
}

std::string wideToUtf8(const std::wstring &w) {
  if (w.empty()) return {};
  const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
  if (n <= 0) return {};
  std::string out(size_t(n), '\0');
  WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), out.data(), n, nullptr, nullptr);
  return out;
}

bool isDirectoryPath(const std::string &path) {
  if (path.empty()) return false;
  const std::wstring w = utf8ToWide(path);
  if (w.empty()) return false;
  const DWORD attrs = GetFileAttributesW(w.c_str());
  return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0;
}
#else
bool isDirectoryPath(const std::string &path) {
  if (path.empty()) return false;
  struct stat st {};
  return ::stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}
#endif

std::string ensureCubeExtension(std::string path) {
  if (path.empty()) return path;
  const auto sep = path.find_last_of("/\\");
  const size_t baseStart = (sep == std::string::npos) ? 0 : sep + 1;
  const auto dot = path.rfind('.');
  std::string ext;
  if (dot != std::string::npos && dot > baseStart) {
    ext = path.substr(dot);
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char c) { return char(std::tolower(c)); });
  }
  if (ext != ".cube") path += ".cube";
  return path;
}

void splitInitialPath(const std::string &currentPath,
                      std::string &initialDir,
                      std::string &initialFile) {
  initialDir.clear();
  initialFile.clear();
  if (currentPath.empty()) return;
  if (isDirectoryPath(currentPath)) {
    initialDir = currentPath;
    return;
  }
  std::string trimmed = currentPath;
  while (trimmed.size() > 1 && (trimmed.back() == '/' || trimmed.back() == '\\'))
    trimmed.pop_back();
  const auto sep = trimmed.find_last_of("/\\");
  std::string parent;
  std::string fname;
  if (sep == std::string::npos) {
    fname = trimmed;
  } else {
    parent = (sep == 0) ? trimmed.substr(0, 1) : trimmed.substr(0, sep);
#ifdef _WIN32
    if (parent.size() == 2 && parent[1] == ':') parent += '\\';
#endif
    fname = trimmed.substr(sep + 1);
  }
  if (!parent.empty() && isDirectoryPath(parent))
    initialDir = parent;
  if (!fname.empty() && fname != "." && fname != "..")
    initialFile = fname;
}

#ifdef _WIN32

HWND currentProcessOwner() {
  HWND hwnd = GetActiveWindow();
  if (!hwnd) hwnd = GetForegroundWindow();
  if (!hwnd) return nullptr;
  DWORD pid = 0;
  GetWindowThreadProcessId(hwnd, &pid);
  return pid == GetCurrentProcessId() ? hwnd : nullptr;
}

bool winDialog(bool save,
               const wchar_t *title,
               const wchar_t *filter,
               const wchar_t *defExt,
               const std::string &currentPath,
               const std::string &defaultName,
               std::string &outPath) {
  std::string initDirUtf8, initFileUtf8;
  splitInitialPath(currentPath, initDirUtf8, initFileUtf8);
  if (initFileUtf8.empty() && !defaultName.empty())
    initFileUtf8 = defaultName;

  std::vector<wchar_t> fileBuf(32768, L'\0');
  const std::wstring initFile = utf8ToWide(initFileUtf8);
  if (!initFile.empty() && initFile.size() + 1 < fileBuf.size())
    std::copy(initFile.begin(), initFile.end(), fileBuf.begin());

  const std::wstring initDir = utf8ToWide(initDirUtf8);

  OPENFILENAMEW ofn{};
  ofn.lStructSize = sizeof(ofn);
  ofn.hwndOwner = currentProcessOwner();
  ofn.lpstrFilter = filter;
  ofn.nFilterIndex = 1;
  ofn.lpstrFile = fileBuf.data();
  ofn.nMaxFile = DWORD(fileBuf.size());
  ofn.lpstrInitialDir = initDir.empty() ? nullptr : initDir.c_str();
  ofn.lpstrTitle = title;
  ofn.lpstrDefExt = defExt;
  ofn.Flags = OFN_NOCHANGEDIR | OFN_EXPLORER | OFN_PATHMUSTEXIST |
              (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);

  const BOOL ok = save ? GetSaveFileNameW(&ofn) : GetOpenFileNameW(&ofn);
  if (!ok) {
    const DWORD err = CommDlgExtendedError();
    if (err != 0)
      throw std::runtime_error("Windows file dialog error (" + std::to_string(err) + ").");
    return false;
  }
  outPath = wideToUtf8(std::wstring(fileBuf.data()));
  if (save) outPath = ensureCubeExtension(outPath);
  return !outPath.empty();
}

#elif defined(__APPLE__)

bool macDialog(bool save,
               const char *title,
               const std::string &currentPath,
               const std::string &defaultName,
               std::string &outPath) {
  __block bool accepted = false;
  __block std::string chosen;

  auto runPanel = ^{
    @autoreleasepool {
      std::string initDir, initFile;
      splitInitialPath(currentPath, initDir, initFile);

      NSSavePanel *panel = nil;
      if (save) {
        panel = [NSSavePanel savePanel];
        panel.canCreateDirectories = YES;
        const std::string name = initFile.empty() ? defaultName : initFile;
        if (!name.empty()) {
          panel.nameFieldStringValue = [NSString stringWithUTF8String:name.c_str()];
        }
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
        panel.allowedFileTypes = @[ @"cube" ];
#pragma clang diagnostic pop
        panel.allowsOtherFileTypes = NO;
      } else {
        NSOpenPanel *openPanel = [NSOpenPanel openPanel];
        openPanel.canChooseFiles = YES;
        openPanel.canChooseDirectories = NO;
        openPanel.allowsMultipleSelection = NO;
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
        openPanel.allowedFileTypes = @[ @"png", @"jpg", @"jpeg" ];
#pragma clang diagnostic pop
        panel = openPanel;
      }

      panel.title = [NSString stringWithUTF8String:title];
      if (!initDir.empty()) {
        NSString *nsDir = [NSString stringWithUTF8String:initDir.c_str()];
        if (nsDir) panel.directoryURL = [NSURL fileURLWithPath:nsDir isDirectory:YES];
      }

      if ([panel runModal] == NSModalResponseOK && panel.URL != nil) {
        NSString *p = panel.URL.path;
        if (p != nil) {
          chosen = [p UTF8String];
          accepted = !chosen.empty();
        }
      }
    }
  };

  if ([NSThread isMainThread]) {
    runPanel();
  } else {
    dispatch_sync(dispatch_get_main_queue(), runPanel);
  }

  if (!accepted) return false;
  outPath = save ? ensureCubeExtension(chosen) : chosen;
  return !outPath.empty();
}

#else

// Runs an external dialog helper without a shell (zero command injection).
// Returns: 0 = selected (stdout in output), 1 = cancelled, -1 = binary missing/failed.
int runHelper(const std::vector<std::string> &args, std::string &output) {
  output.clear();
  int fds[2];
  if (pipe(fds) != 0) return -1;

  pid_t pid = fork();
  if (pid < 0) {
    close(fds[0]);
    close(fds[1]);
    return -1;
  }
  if (pid == 0) {
    close(fds[0]);
    dup2(fds[1], STDOUT_FILENO);
    close(fds[1]);
    std::vector<char *> argv;
    argv.reserve(args.size() + 1);
    for (const auto &a : args) argv.push_back(const_cast<char *>(a.c_str()));
    argv.push_back(nullptr);
    execvp(argv[0], argv.data());
    _exit(127);
  }

  close(fds[1]);
  char buf[1024];
  ssize_t n = 0;
  while ((n = read(fds[0], buf, sizeof(buf))) > 0)
    output.append(buf, size_t(n));
  close(fds[0]);

  int status = 0;
  while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
  while (!output.empty() && (output.back() == '\n' || output.back() == '\r'))
    output.pop_back();

  if (!WIFEXITED(status)) return -1;
  const int code = WEXITSTATUS(status);
  if (code == 127) return -1;
  if (code == 0) return 0;
  return 1;
}

bool linuxDialog(bool save,
                 const std::string &title,
                 const std::string &currentPath,
                 const std::string &defaultName,
                 std::string &outPath) {
  std::string initDir, initFile;
  splitInitialPath(currentPath, initDir, initFile);
  std::string hintPath;
  if (!initDir.empty()) {
    hintPath = initDir + "/";
    if (save) hintPath += (initFile.empty() ? defaultName : initFile);
  } else if (save && !defaultName.empty()) {
    hintPath = defaultName;
  }

  std::vector<std::string> zenityArgs = {"zenity", "--file-selection", "--title=" + title};
  if (save) {
    zenityArgs.push_back("--save");
    zenityArgs.push_back("--confirm-overwrite");
    zenityArgs.push_back("--file-filter=3D LUT (*.cube) | *.cube");
  } else {
    zenityArgs.push_back("--file-filter=PNG and JPEG images | *.png *.jpg *.jpeg *.PNG *.JPG *.JPEG");
  }
  zenityArgs.push_back("--file-filter=All files | *");
  if (!hintPath.empty()) zenityArgs.push_back("--filename=" + hintPath);

  std::string result;
  int rc = runHelper(zenityArgs, result);
  if (rc == -1) {
    std::vector<std::string> kdialogArgs = {
        "kdialog",
        save ? "--getsavefilename" : "--getopenfilename",
        hintPath.empty() ? "." : hintPath,
        save ? "*.cube|3D LUT (*.cube)" : "*.png *.jpg *.jpeg|PNG and JPEG images",
        "--title", title};
    rc = runHelper(kdialogArgs, result);
  }
  if (rc == -1) {
    throw std::runtime_error(
        "No Linux file dialog helper found (install zenity or kdialog, or enter the path directly).");
  }
  if (rc != 0 || result.empty()) return false;
  outPath = save ? ensureCubeExtension(result) : result;
  return !outPath.empty();
}
#endif

} // namespace

bool pickReferenceStill(const std::string &currentPath, std::string &outPath) {
#ifdef _WIN32
  static const wchar_t kFilter[] =
      L"PNG and JPEG Images (*.png;*.jpg;*.jpeg)\0*.png;*.jpg;*.jpeg\0"
      L"PNG Images (*.png)\0*.png\0"
      L"JPEG Images (*.jpg;*.jpeg)\0*.jpg;*.jpeg\0"
      L"All Files (*.*)\0*.*\0";
  return winDialog(false, L"Choose Reference Still", kFilter, nullptr,
                   currentPath, "", outPath);
#elif defined(__APPLE__)
  return macDialog(false, "Choose Reference Still", currentPath, "", outPath);
#else
  return linuxDialog(false, "Choose Reference Still", currentPath, "", outPath);
#endif
}

bool pickCubeSavePath(const std::string &currentPath, std::string &outPath) {
#ifdef _WIN32
  static const wchar_t kFilter[] =
      L"3D LUT (*.cube)\0*.cube\0"
      L"All Files (*.*)\0*.*\0";
  return winDialog(true, L"Export 3D LUT (.cube)", kFilter, L"cube",
                   currentPath, "FadedBalancerPro.cube", outPath);
#elif defined(__APPLE__)
  return macDialog(true, "Export 3D LUT (.cube)", currentPath,
                   "FadedBalancerPro.cube", outPath);
#else
  return linuxDialog(true, "Export 3D LUT (.cube)", currentPath,
                     "FadedBalancerPro.cube", outPath);
#endif
}

} // namespace fbfile

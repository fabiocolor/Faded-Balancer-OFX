#include "FadedBalancerDensitySolver.h"
#include "FadedBalancerReferenceSampling.h"

#include <cassert>
#include <cstdio>
#include <fstream>
#include <string>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

static std::string makeTempDir() {
#ifdef _WIN32
  wchar_t base[MAX_PATH];
  DWORD n = GetTempPathW(MAX_PATH, base);
  assert(n > 0 && n < MAX_PATH);
  std::wstring dir = std::wstring(base) + L"FadedBalancer AMIA 2026 Caf\u00e9";
  CreateDirectoryW(dir.c_str(), nullptr);
  int u = WideCharToMultiByte(CP_UTF8, 0, dir.data(), int(dir.size()), nullptr, 0, nullptr, nullptr);
  std::string out(size_t(u), '\0');
  WideCharToMultiByte(CP_UTF8, 0, dir.data(), int(dir.size()), out.data(), u, nullptr, nullptr);
  return out;
#else
  std::string dir = "/tmp/FadedBalancer AMIA 2026 Caf\xc3\xa9";
  mkdir(dir.c_str(), 0755);
  return dir;
#endif
}

int main() {
  const std::string dir = makeTempDir();
#ifdef _WIN32
  const std::string path = dir + "\\Test Grade 1.CUBE";
#else
  const std::string path = dir + "/Test Grade 1.CUBE";
#endif
  ReferenceMatch m{};
  fbdensity::UnfadeSettings d{};
  d.tone.on = 1;
  d.tone.white = 0.05f;
  d.tone.black = 1.20f;
  d.tone.limit = 3.0f;
  d.tone.warm[2] = -25.0f;

  // Initial write to a path with spaces, non-ASCII folder, and uppercase .CUBE.
  fbmatch::saveCube(path, m, d);

  // Overwrite the same path after tweaking (UX-01: re-export must succeed).
  d.tone.warm[2] = -12.0f;
  fbmatch::saveCube(path, m, d);

#ifdef _WIN32
  int wn = MultiByteToWideChar(CP_UTF8, 0, path.data(), int(path.size()), nullptr, 0);
  std::wstring wp(size_t(wn), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, path.data(), int(path.size()), wp.data(), wn);
  FILE *fp = _wfopen(wp.c_str(), L"rb");
#else
  FILE *fp = std::fopen(path.c_str(), "rb");
#endif
  assert(fp != nullptr);
  std::string data;
  char buf[4096];
  size_t r = 0;
  while ((r = std::fread(buf, 1, sizeof(buf), fp)) > 0) data.append(buf, r);
  std::fclose(fp);

  int lines = 0;
  size_t pos = 0;
  bool foundComma = false;
  while (pos < data.size()) {
    size_t nl = data.find('\n', pos);
    std::string line = (nl == std::string::npos) ? data.substr(pos) : data.substr(pos, nl - pos);
    pos = (nl == std::string::npos) ? data.size() : nl + 1;
    lines++;
    if (lines > 2 && line.find(',') != std::string::npos) foundComma = true;
  }
  assert(lines == 2 + 33 * 33 * 33);
  assert(!foundComma);

#ifdef _WIN32
  _wremove(wp.c_str());
#else
  std::remove(path.c_str());
  rmdir(dir.c_str());
#endif
  std::printf("saveCube: overwrite, uppercase .CUBE, spaces/Unicode path, classic dot decimals: OK\n");
  return 0;
}

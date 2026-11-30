#include "FadedBalancerReferenceSampling.h"
#include <cstdio>
#include <iomanip>
#include <locale>
#include <memory>
#include <sstream>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

// stb_image 2.34, upstream 6b5799bae8a1fe3792691ef4b72ae26434c3e799.
// Decode only the two file formats exposed by the still picker.
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_MAX_DIMENSIONS 32768
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#include "../deps/stb/stb_image.h"

namespace fbmatch {
namespace {

// Avoid std::filesystem in the OFX shared library (Linux Resolve libProResRAW
// exports an incompatible std::filesystem::__cxx11::path ABI).
std::string pathExtensionLower(const std::string &path) {
  const auto sep = path.find_last_of("/\\");
  const size_t baseStart = (sep == std::string::npos) ? 0 : sep + 1;
  const auto dot = path.rfind('.');
  if (dot == std::string::npos || dot <= baseStart)
    return {};
  std::string ext = path.substr(dot);
  for (char &ch : ext) {
    if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
  }
  return ext;
}

#ifdef _WIN32
std::wstring utf8ToWide(const std::string &s) {
  if (s.empty()) return {};
  const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
  if (n <= 0) return {};
  std::wstring out(size_t(n), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), out.data(), n);
  return out;
}
#endif

} // namespace

void saveCube(const std::string &name, const ReferenceMatch &match,
              const fbdensity::UnfadeSettings &density) {
  if (pathExtensionLower(name) != ".cube")
    throw std::runtime_error("Choose a file with a .cube extension.");
  std::ostringstream text;
  text.imbue(std::locale::classic());
  text << "TITLE \"Faded Balancer auto balance and reference match\"\nLUT_3D_SIZE 33\n"
       << std::fixed << std::setprecision(8);
  for (int b = 0; b < 33; ++b)
    for (int g = 0; g < 33; ++g)
      for (int r = 0; r < 33; ++r) {
        RGB rgb = {r / 32.f, g / 32.f, b / 32.f};
        // Matching is keyed on the balanced colour, so the LUT carries both
        // stages: Auto Balance with Neutral Black & White, then the match.
        RGB unfaded = rgb;
        fbdensity::applyBalance(density, unfaded[0], unfaded[1], unfaded[2]);
        auto out = applyReferenceMatch(&match, rgb[0], rgb[2], luma(rgb),
                                       unfaded[0], unfaded[1], unfaded[2],
                                       unfaded[0], unfaded[1], unfaded[2]);
        text << out.r << ' ' << out.g << ' ' << out.b << '\n';
      }
  auto data = text.str();
  const std::string tmpName = name + ".tmp";
#ifdef _WIN32
  const std::wstring wpath = utf8ToWide(name);
  const std::wstring wtmp = utf8ToWide(tmpName);
  FILE *file = wtmp.empty() ? nullptr : _wfopen(wtmp.c_str(), L"wb");
#else
  FILE *file = fopen(tmpName.c_str(), "wb");
#endif
  if (!file)
    throw std::runtime_error("Choose a writable .cube filename.");
  bool written = fwrite(data.data(), 1, data.size(), file) == data.size();
  if (fclose(file) != 0 || !written) {
#ifdef _WIN32
    if (!wtmp.empty()) _wremove(wtmp.c_str());
#else
    std::remove(tmpName.c_str());
#endif
    throw std::runtime_error("Could not finish writing the LUT.");
  }
#ifdef _WIN32
  if (wpath.empty() || !MoveFileExW(wtmp.c_str(), wpath.c_str(),
                                    MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
    _wremove(wtmp.c_str());
    throw std::runtime_error("Could not replace the target .cube file.");
  }
#else
  if (std::rename(tmpName.c_str(), name.c_str()) != 0) {
    std::remove(tmpName.c_str());
    throw std::runtime_error("Could not replace the target .cube file.");
  }
#endif
}

Still::Still(const std::string &path) {
#ifdef _WIN32
  const std::wstring wpath = utf8ToWide(path);
  FILE *raw = wpath.empty() ? nullptr : _wfopen(wpath.c_str(), L"rb");
#else
  FILE *raw = fopen(path.c_str(), "rb");
#endif
  std::unique_ptr<FILE, decltype(&fclose)> file(raw, fclose);
  int components = 0;
  if (!file || !stbi_info_from_file(raw, &width, &height, &components))
    throw std::runtime_error("Choose a readable PNG or JPEG reference still.");
  if (width <= 0 || height <= 0 ||
      static_cast<int64_t>(width) * height > 64000000)
    throw std::runtime_error("Use a reference still of up to 64 megapixels.");
  std::unique_ptr<stbi_us, decltype(&stbi_image_free)> data(
      stbi_load_from_file_16(raw, &width, &height, &components, 4),
      stbi_image_free);
  if (!data)
    throw std::runtime_error("Could not decode the reference still.");
  rgba.reset(data.release(), stbi_image_free);
}

bool Still::read(int x, int y, bool linearize, RGB &rgb) const {
  const auto *p =
      &rgba.get()[4 * (static_cast<size_t>(height - 1 - y) * width + x)];
  if (p[3] < 655)
    return false;
  for (size_t c = 0; c < 3; ++c) {
    float v = p[c] / 65535.f;
    rgb[c] = linearize ? (v <= .04045f ? v / 12.92f
                                       : std::pow((v + .055f) / 1.055f, 2.4f))
                       : v;
  }
  return true;
}
} // namespace fbmatch

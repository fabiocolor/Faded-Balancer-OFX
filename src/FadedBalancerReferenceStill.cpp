#include "FadedBalancerReferenceSampling.h"
#include <cstdio>
#include <filesystem>
#include <iomanip>
#include <locale>
#include <memory>
#include <sstream>

// stb_image 2.34, upstream 6b5799bae8a1fe3792691ef4b72ae26434c3e799.
// Decode only the two file formats exposed by the still picker.
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_MAX_DIMENSIONS 32768
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#include "../deps/stb/stb_image.h"

namespace fbmatch {
void saveCube(const std::string &name, const ReferenceMatch &match,
              const fbdensity::UnfadeSettings &density) {
  const auto path = std::filesystem::u8path(name);
  if (path.extension() != ".cube")
    throw std::runtime_error("Choose a new file with a .cube extension.");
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
#ifdef _WIN32
  FILE *file = _wfopen(path.c_str(), L"wbx");
#else
  FILE *file = fopen(path.c_str(), "wbx");
#endif
  if (!file)
    throw std::runtime_error("Choose a new, writable .cube filename.");
  bool written = fwrite(data.data(), 1, data.size(), file) == data.size();
  if (fclose(file) != 0 || !written) {
    std::error_code error;
    std::filesystem::remove(path, error);
    throw std::runtime_error("Could not finish writing the LUT.");
  }
}

Still::Still(const std::string &path) {
#ifdef _WIN32
  FILE *raw = _wfopen(std::filesystem::u8path(path).c_str(), L"rb");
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

#pragma once
#include "FadedBalancerDensitySolver.h"
#include "FadedBalancerMatch.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace fbmatch {
void saveCube(const std::string &path, const ReferenceMatch &match,
              const fbdensity::UnfadeSettings &density);
using RGB = std::array<float, 3>;

struct Still {
  int width, height;
  std::shared_ptr<unsigned short> rgba;
  explicit Still(const std::string &path);
  bool read(int x, int y, bool linearize, RGB &rgb) const;
};

inline float luma(const RGB &v) {
  return .2126f * v[0] + .7152f * v[1] + .0722f * v[2];
}

template <class Read>
RGB samplePatch(int w, int h, double x, double y, Read read) {
  int cx = std::clamp(int(x * w), 0, w - 1),
      cy = std::clamp(int(y * h), 0, h - 1);
  std::array<std::vector<float>, 3> channels;
  for (int j = std::max(0, cy - 3); j <= std::min(h - 1, cy + 3); ++j) {
    for (int i = std::max(0, cx - 3); i <= std::min(w - 1, cx + 3); ++i) {
      RGB v;
      if (read(i, j, v))
        for (int k = 0; k < 3; ++k)
          channels[k].push_back(v[k]);
    }
  }
  RGB result;
  for (int k = 0; k < 3; ++k) {
    auto &c = channels[k];
    if (c.empty())
      throw std::runtime_error("Choose a patch inside opaque picture.");
    auto mid = c.begin() + c.size() / 2;
    std::nth_element(c.begin(), mid, c.end());
    result[k] = *mid;
  }
  return result;
}

struct Palette {
  float median[2], span[2];
};

template <class Read> Palette samplePalette(int w, int h, Read read) {
  std::vector<float> axes[2];
  int nx = std::min(w, 192), ny = std::min(h, 192);
  for (int j = 0; j < ny; ++j) {
    for (int i = 0; i < nx; ++i) {
      RGB v;
      if (!read(int((i + .5) * w / nx), int((j + .5) * h / ny), v))
        continue;
      float y = luma(v);
      if (y <= .01f)
        continue;
      axes[0].push_back(v[0] - y);
      axes[1].push_back(v[2] - y);
    }
  }
  Palette result{};
  for (int k = 0; k < 2; ++k) {
    auto &a = axes[k];
    if (a.size() < 16)
      throw std::runtime_error("The frame has too few usable colour samples.");
    std::sort(a.begin(), a.end());
    size_t n = a.size() - 1;
    result.median[k] = a[n / 2];
    result.span[k] = a[n * 9 / 10] - a[n / 10];
  }
  return result;
}

// Matching key of a raw source colour: its balanced colour as log chroma
// (log R/G, log B/G) and log luminance. Mirrors the kernel's key exactly.
struct Key {
  float red, blue, luma;
};
inline Key matchKey(RGB c, const fbdensity::UnfadeSettings &density) {
  fbdensity::applyBalance(density, c[0], c[1], c[2]);
  auto lg = [](float v) { return std::log(std::max(v, 1e-4f)); };
  const float g = lg(c[1]);
  return {lg(c[0]) - g, lg(c[2]) - g, lg(luma(c))};
}
inline Key targetKey(const RGB &c) {
  auto lg = [](float v) { return std::log(std::max(v, 1e-4f)); };
  const float g = lg(c[1]);
  return {lg(c[0]) - g, lg(c[2]) - g, lg(luma(c))};
}

// Built-in memory-colour targets, as 8-bit sRGB display values.
//
// Skin tones come first: they are what viewers judge a restoration by, and a
// face usually keeps enough colour after Auto Balance to be matched reliably.
// "Light" and "Dark" are the X-Rite ColorChecker Classic skin patches
// (photographed real skin). "Fair", "Medium" and "Deep" are derived from those
// two in log chroma (Fair: light at 65% saturation; Medium: their midpoint;
// Deep: dark at 115%), because the match changes only chroma and keeps the
// picture's own luminance, so hue and saturation are what a skin target sets.
//
// The other materials depend on how well Auto Balance separated them from the
// rest of the picture and may not have the intended effect on every shot.
// Foliage, grass, sky, flame edge and grey are ColorChecker patches; water and
// sand have no chart patch and are restrained, plausible directions.
struct MemoryColour {
  const char *name;
  float r, g, b;
  float range;
  bool skin;
};
inline const std::array<MemoryColour, 12> &memoryColours() {
  static const std::array<MemoryColour, 12> table = {{
      {"Skin: fair", 203, 172, 157, .12f, true},
      {"Skin: light (ColorChecker)", 194, 150, 130, .12f, true},
      {"Skin: medium", 159, 118, 100, .12f, true},
      {"Skin: dark (ColorChecker)", 115, 82, 68, .12f, true},
      {"Skin: deep", 89, 60, 48, .12f, true},
      {"Other: foliage (may not suit every shot)", 87, 108, 67, .18f, false},
      {"Other: grass / yellow-green (may not suit every shot)", 157, 188, 64, .18f, false},
      {"Other: blue sky (may not suit every shot)", 98, 122, 157, .15f, false},
      {"Other: water (may not suit every shot)", 70, 110, 120, .15f, false},
      {"Other: fire / flame edge (may not suit every shot)", 224, 163, 46, .20f, false},
      {"Other: sand / earth (may not suit every shot)", 190, 160, 120, .15f, false},
      {"Other: neutral grey (may not suit every shot)", 122, 122, 121, .10f, false},
  }};
  return table;
}
// The target in the working encoding: as-is for display-referred footage, or
// linearized when the reference encoding says stills are sRGB and the
// footage is linear Rec.709.
inline RGB memoryColour(int index, bool linearize) {
  const auto &m = memoryColours().at(size_t(index));
  RGB v{m.r / 255.f, m.g / 255.f, m.b / 255.f};
  if (linearize)
    for (auto &c : v)
      c = c <= .04045f ? c / 12.92f : std::pow((c + .055f) / 1.055f, 2.4f);
  return v;
}

// A sampled pick. A point gives the median of a 7 by 7 area. An area gives
// the median colour of every usable pixel inside the box and, for the source
// side, the spread of those pixels in the matching key: that spread becomes
// the patch's colour range and tone range, so the match covers the whole
// range of the selected material (highlight to shadow on skin) rather than
// one sampled value.
struct AreaSample {
  RGB median;
  bool area = false;
  float range = 0, toneRange = 0;
  int count = 0;
};

template <class Read>
AreaSample sampleArea(int w, int h, double x, double y, double aw, double ah,
                      Read read, const fbdensity::UnfadeSettings *density) {
  AreaSample out;
  const int bw = int(std::round(std::abs(aw) * w)),
            bh = int(std::round(std::abs(ah) * h));
  if (bw < 3 || bh < 3) {
    out.median = samplePatch(w, h, x, y, read);
    out.count = 1;
    return out;
  }
  const int x0 = std::clamp(int(std::round((x - .5 * std::abs(aw)) * w)), 0, w - 1),
            y0 = std::clamp(int(std::round((y - .5 * std::abs(ah)) * h)), 0, h - 1),
            x1 = std::clamp(x0 + bw, x0 + 1, w), y1 = std::clamp(y0 + bh, y0 + 1, h);
  const int nx = std::min(x1 - x0, 64), ny = std::min(y1 - y0, 64);
  std::vector<RGB> pixels;
  pixels.reserve(size_t(nx) * ny);
  for (int j = 0; j < ny; ++j)
    for (int i = 0; i < nx; ++i) {
      RGB v;
      const int px = x0 + int((i + .5) * (x1 - x0) / nx),
                py = y0 + int((j + .5) * (y1 - y0) / ny);
      if (!read(px, py, v)) continue;
      const float yv = luma(v);
      // Clipped highlights and the black floor carry no usable colour.
      if (!(yv > .01f && yv < .98f)) continue;
      pixels.push_back(v);
    }
  if (pixels.size() < 9)
    throw std::runtime_error("Choose an area with more usable picture.");
  std::array<std::vector<float>, 3> channels;
  for (const auto &v : pixels)
    for (int k = 0; k < 3; ++k) channels[k].push_back(v[k]);
  for (int k = 0; k < 3; ++k) {
    auto &c = channels[k];
    std::nth_element(c.begin(), c.begin() + c.size() / 2, c.end());
    out.median[k] = c[c.size() / 2];
  }
  out.area = true;
  out.count = int(pixels.size());
  if (density) {
    const Key centre = matchKey(out.median, *density);
    std::vector<float> chroma, tone;
    for (const auto &v : pixels) {
      const Key k = matchKey(v, *density);
      if (!std::isfinite(k.red) || !std::isfinite(k.blue)) continue;
      chroma.push_back(std::hypot(k.red - centre.red, k.blue - centre.blue));
      tone.push_back(std::abs(k.luma - centre.luma));
    }
    auto quantile = [](std::vector<float> &a, double q) {
      if (a.empty()) return 0.f;
      auto it = a.begin() + size_t(q * (a.size() - 1));
      std::nth_element(a.begin(), it, a.end());
      return *it;
    };
    // Size the patch so the selected pixels keep most of the match: nine in
    // ten are within 1.2 colour deviations (weight about 0.7 or more) and
    // nineteen in twenty within one tone deviation (about 0.6 or more).
    out.range = std::clamp(quantile(chroma, .9) / 1.2f, .05f, .35f);
    out.toneRange = std::clamp(quantile(tone, .95), .7f, 3.f);
  }
  return out;
}

// Estimated influence of one match patch on a frame, through the kernel's own
// coverage view: the mean inside the picked box and over the rest of the
// picture. A high outside value means the material is not separable by colour
// in this frame (common on prints faded almost to monochrome).
struct SpillEstimate {
  float inside = 0, outside = 0;
};
template <class Read>
SpillEstimate estimateSpill(int w, int h, Read read,
                            const fbdensity::UnfadeSettings &density,
                            const Key &from, float range, float tone,
                            const std::vector<RGB> &keepColours, double cx,
                            double cy, double bw, double bh) {
  ReferenceMatch m{};
  m.mix = 1;
  m.coverage = 1;
  m.count = 1;
  m.patches[0] = {from.red, from.blue, from.luma, 0, 0, .5f / (range * range),
                  .5f / (tone * tone), 1, 0};
  m.keepInvTwoVariance = .5f / (range * range);
  for (const auto &c : keepColours) {
    const Key k = matchKey(c, density);
    const float dr = (k.red - from.red) / range, db = (k.blue - from.blue) / range,
                dy = (k.luma - from.luma) / .35f;
    if (dr * dr + db * db + dy * dy < 1.f || m.keepCount >= 8) continue;
    m.keep[m.keepCount++] = {k.red, k.blue, k.luma};
  }
  double sumIn = 0, sumOut = 0;
  int nIn = 0, nOut = 0;
  const int nx = std::min(w, 96), ny = std::min(h, 96);
  for (int j = 0; j < ny; ++j)
    for (int i = 0; i < nx; ++i) {
      const double u = (i + .5) / nx, v = (j + .5) / ny;
      RGB c;
      if (!read(int(u * w), int(v * h), c)) continue;
      const float y = luma(c);
      if (!(y > .02f && y < .98f)) continue;
      RGB k = c;
      fbdensity::applyBalance(density, k[0], k[1], k[2]);
      const auto o = applyReferenceMatch(&m, c[0], c[2], y, k[0], k[1], k[2],
                                         k[0], k[1], k[2]);
      const bool in = std::abs(u - cx) <= .5 * bw && std::abs(v - cy) <= .5 * bh;
      (in ? sumIn : sumOut) += o.r;
      (in ? nIn : nOut)++;
    }
  SpillEstimate e;
  e.inside = nIn ? float(sumIn / nIn) : 0.f;
  e.outside = nOut ? float(sumOut / nOut) : 0.f;
  return e;
}

// Up to eight representative scene colours (raw source values) for the keep
// anchors: deterministic k-means in the matching key space over a grid of the
// frame, seeded by farthest-point selection.
template <class Read>
std::vector<RGB> sampleKeepColours(int w, int h, Read read,
                                   const fbdensity::UnfadeSettings &density,
                                   int wanted = 8) {
  struct Item { RGB raw; float x[3]; };
  std::vector<Item> items;
  int nx = std::min(w, 160), ny = std::min(h, 160);
  for (int j = 0; j < ny; ++j)
    for (int i = 0; i < nx; ++i) {
      RGB v;
      if (!read(int((i + .5) * w / nx), int((j + .5) * h / ny), v)) continue;
      float y = luma(v);
      if (!(y > .02f && y < .98f)) continue;
      Key k = matchKey(v, density);
      if (!std::isfinite(k.red) || !std::isfinite(k.blue)) continue;
      // Chroma in units of the default range, luminance in units of 0.7.
      items.push_back({v, {k.red / .12f, k.blue / .12f, k.luma / .7f}});
    }
  if (items.size() < size_t(wanted) * 4) return {};
  auto dist = [](const float *a, const float *b) {
    float s = 0;
    for (int c = 0; c < 3; ++c) s += (a[c] - b[c]) * (a[c] - b[c]);
    return s;
  };
  std::vector<std::array<float, 3>> centre;
  centre.push_back({items[items.size() / 2].x[0], items[items.size() / 2].x[1],
                    items[items.size() / 2].x[2]});
  std::vector<float> nearest(items.size(), 1e30f);
  while (int(centre.size()) < wanted) {
    size_t best = 0;
    for (size_t n = 0; n < items.size(); ++n) {
      nearest[n] = std::min(nearest[n], dist(items[n].x, centre.back().data()));
      if (nearest[n] > nearest[best]) best = n;
    }
    centre.push_back({items[best].x[0], items[best].x[1], items[best].x[2]});
  }
  std::vector<int> label(items.size(), 0);
  for (int round = 0; round < 20; ++round) {
    for (size_t n = 0; n < items.size(); ++n) {
      float bestD = 1e30f;
      for (int c = 0; c < wanted; ++c) {
        float d = dist(items[n].x, centre[c].data());
        if (d < bestD) { bestD = d; label[n] = c; }
      }
    }
    for (int c = 0; c < wanted; ++c) {
      std::array<float, 3> sum{0, 0, 0};
      int count = 0;
      for (size_t n = 0; n < items.size(); ++n)
        if (label[n] == c) {
          for (int k = 0; k < 3; ++k) sum[k] += items[n].x[k];
          count++;
        }
      if (count)
        for (int k = 0; k < 3; ++k) centre[c][k] = sum[k] / count;
    }
  }
  // Report each cluster by its member closest to the centre (a real colour),
  // skipping clusters too small to matter.
  std::vector<RGB> out;
  for (int c = 0; c < wanted; ++c) {
    int count = 0;
    size_t best = 0;
    float bestD = 1e30f;
    for (size_t n = 0; n < items.size(); ++n)
      if (label[n] == c) {
        count++;
        float d = dist(items[n].x, centre[c].data());
        if (d < bestD) { bestD = d; best = n; }
      }
    if (count * 100 >= int(items.size())) out.push_back(items[best].raw);
  }
  return out;
}
} // namespace fbmatch

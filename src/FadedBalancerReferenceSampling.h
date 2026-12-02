#pragma once
#include "FadedBalancerDensitySolver.h"
#include "FadedBalancerMatch.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <iomanip>
#include <locale>
#include <memory>
#include <sstream>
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

inline float wrapAngleRad(float a) {
  constexpr float kPi = 3.14159265358979323846f;
  constexpr float kTwoPi = 6.28318530717958647692f;
  while (a > kPi) a -= kTwoPi;
  while (a < -kPi) a += kTwoPi;
  return a;
}

inline void rgbToHsv(const RGB &c, float &hDeg, float &s, float &v) {
  const float r = std::max(0.f, c[0]), g = std::max(0.f, c[1]),
              b = std::max(0.f, c[2]);
  const float mx = std::max({r, g, b}), mn = std::min({r, g, b});
  const float d = mx - mn;
  v = mx;
  s = mx > 1e-5f ? d / mx : 0.f;
  if (d <= 1e-6f) {
    hDeg = 0.f;
    return;
  }
  float h = 0.f;
  if (mx == r)
    h = 60.f * std::fmod((g - b) / d + 6.f, 6.f);
  else if (mx == g)
    h = 60.f * ((b - r) / d + 2.f);
  else
    h = 60.f * ((r - g) / d + 4.f);
  if (h < 0.f) h += 360.f;
  if (h >= 360.f) h -= 360.f;
  hDeg = h;
}

// Measure the frame-wide chroma and luminance spread of the material matching a
// single eyedropped balanced colour. Prevents a single point pick on one lit
// spot of a face from leaving shadowed skin, necks, hands, or other faces
// outside the match.
struct ExpandedSample {
  float range = 0.15f;
  float toneRange = 1.6f;
  int matchedCount = 0;
};

template <class Read>
ExpandedSample expandSampleFromFrame(int w, int h, Read readSource,
                                     const fbdensity::UnfadeSettings &density,
                                     const RGB &pickedBalanced) {
  ExpandedSample out;
  const Key centre = targetKey(pickedBalanced);
  if (!std::isfinite(centre.red) || !std::isfinite(centre.blue) ||
      !std::isfinite(centre.luma))
    return out;
  const float cChroma = std::hypot(centre.red, centre.blue);
  const float cAngle = std::atan2(centre.blue, centre.red);

  std::vector<float> chromaDist, toneDist;
  const int nx = std::min(w, 96), ny = std::min(h, 96);
  for (int j = 0; j < ny; ++j) {
    for (int i = 0; i < nx; ++i) {
      RGB c;
      if (!readSource(int((i + .5) * w / nx), int((j + .5) * h / ny), c))
        continue;
      fbdensity::applyBalance(density, c[0], c[1], c[2]);
      const float y = luma(c);
      if (!(y > .03f && y < .96f)) continue;
      const Key k = targetKey(c);
      if (!std::isfinite(k.red) || !std::isfinite(k.blue) || !std::isfinite(k.luma))
        continue;
      const float chr = std::hypot(k.red, k.blue);
      const float dist = std::hypot(k.red - centre.red, k.blue - centre.blue);
      bool belongs = false;
      if (cChroma > .07f) {
        const float ang = std::atan2(k.blue, k.red);
        const float dAng = std::abs(wrapAngleRad(ang - cAngle));
        const float minChr = std::max(.055f, .45f * cChroma);
        belongs = dAng <= .42f && chr >= minChr &&
                  chr <= std::max(.32f, 1.90f * cChroma) && dist <= .45f;
      } else {
        belongs = dist <= .14f;
      }
      if (belongs) {
        chromaDist.push_back(dist);
        toneDist.push_back(std::abs(k.luma - centre.luma));
      }
    }
  }
  out.matchedCount = int(chromaDist.size());
  if (chromaDist.size() < 16) return out;
  auto qAt = [](std::vector<float> &a, double q) {
    auto it = a.begin() + size_t(q * (a.size() - 1));
    std::nth_element(a.begin(), it, a.end());
    return *it;
  };
  out.range = std::clamp(qAt(chromaDist, .90) / 1.15f, .12f, .30f);
  const float maxTone = cChroma < .12f ? 1.85f : 3.0f;
  out.toneRange = std::clamp(qAt(toneDist, .95) * 1.25f, 1.35f, maxTone);
  return out;
}

// Automatic per-material detector on the balanced frame for built-in targets
// (skin tones, foliage, grass, blue sky, water, fire, sand, neutral grey) so
// targeted matching works standalone without requiring a manual point pick.
struct AutoDetectSample {
  bool found = false;
  RGB medianBalanced{0.5f, 0.5f, 0.5f};
  float range = 0.16f;
  float toneRange = 1.8f;
  float coveragePct = 0.0f;
  int count = 0;
};

template <class Read>
AutoDetectSample autoDetectMemoryColour(int w, int h, Read readSource,
                                        const fbdensity::UnfadeSettings &density,
                                        int memoryIndex) {
  AutoDetectSample out;
  if (memoryIndex < 0 || memoryIndex >= int(memoryColours().size())) return out;
  const auto &mc = memoryColours()[size_t(memoryIndex)];
  const int nx = std::min(w, 128), ny = std::min(h, 128);
  std::vector<RGB> strictMatches, looseMatches;
  strictMatches.reserve(2048);
  looseMatches.reserve(2048);
  int usable = 0;

  for (int j = 0; j < ny; ++j) {
    for (int i = 0; i < nx; ++i) {
      RGB c;
      if (!readSource(int((i + .5) * w / nx), int((j + .5) * h / ny), c))
        continue;
      fbdensity::applyBalance(density, c[0], c[1], c[2]);
      const float y = luma(c);
      if (!(y > .04f && y < .96f)) continue;
      usable++;
      float hDeg = 0.f, s = 0.f, v = 0.f;
      rgbToHsv(c, hDeg, s, v);

      bool strictOk = false, looseOk = false;
      if (mc.skin) {
        // Primary pass targets midtone/lit flesh chroma (excludes dark hair,
        // shadow grain, pale grey walls and olive coats); relaxed pass catches
        // heavily desaturated faded prints.
        const float minSkinY = memoryIndex <= 2 ? .18f : .08f;
        const float rgDiff = c[0] - std::min(c[1], c[2]);
        const bool skinHueStrict = (hDeg >= 352.f || hDeg <= 40.f);
        const bool skinHueLoose = (hDeg >= 346.f || hDeg <= 48.f);
        strictOk = skinHueStrict && s >= .12f && s <= .65f &&
                   y >= minSkinY && y <= .86f && rgDiff >= .028f &&
                   c[0] > c[1] * 1.04f && c[0] > c[2] * 1.10f;
        looseOk = skinHueLoose && s >= .07f && s <= .68f &&
                  y >= .10f && y <= .88f && rgDiff >= .012f &&
                  c[0] > c[2] * 1.04f && c[0] >= c[1] * .99f;
      } else if (memoryIndex == 5) {
        // Foliage (darker / mid greens)
        strictOk = (hDeg >= 72.f && hDeg <= 162.f) && s >= .15f && s <= .88f &&
                   y >= .04f && y <= .70f;
        looseOk = (hDeg >= 68.f && hDeg <= 168.f) && s >= .10f && s <= .88f &&
                  y >= .04f && y <= .72f;
      } else if (memoryIndex == 6) {
        // Grass / yellow-green
        strictOk = (hDeg >= 52.f && hDeg <= 125.f) && s >= .18f && s <= .92f &&
                   y >= .10f && y <= .85f;
        looseOk = (hDeg >= 50.f && hDeg <= 130.f) && s >= .14f && s <= .92f &&
                  y >= .10f && y <= .86f;
      } else if (memoryIndex == 7) {
        // Blue sky
        strictOk = (hDeg >= 190.f && hDeg <= 250.f) && s >= .12f && s <= .88f &&
                   y >= .22f && y <= .95f;
        looseOk = (hDeg >= 185.f && hDeg <= 255.f) && s >= .08f && s <= .88f &&
                  y >= .20f && y <= .95f;
      } else if (memoryIndex == 8) {
        // Water
        strictOk = (hDeg >= 168.f && hDeg <= 236.f) && s >= .12f && s <= .88f &&
                   y >= .06f && y <= .80f;
        looseOk = (hDeg >= 165.f && hDeg <= 238.f) && s >= .08f && s <= .88f &&
                  y >= .05f && y <= .82f;
      } else if (memoryIndex == 9) {
        // Fire / flame edge
        strictOk = looseOk = (hDeg >= 6.f && hDeg <= 62.f) && s >= .42f && y >= .40f && y <= .98f;
      } else if (memoryIndex == 10) {
        // Sand / earth
        strictOk = (hDeg >= 22.f && hDeg <= 55.f) && s >= .13f && s <= .58f &&
                   y >= .16f && y <= .85f;
        looseOk = (hDeg >= 20.f && hDeg <= 58.f) && s >= .08f && s <= .58f &&
                  y >= .15f && y <= .86f;
      } else if (memoryIndex == 11) {
        // Neutral grey midtones
        strictOk = looseOk = s <= .16f && y >= .14f && y <= .82f;
      }
      if (strictOk) strictMatches.push_back(c);
      if (looseOk) looseMatches.push_back(c);
    }
  }

  const int minNeeded = std::max(24, usable / 250);
  const auto &matches = (int(strictMatches.size()) >= minNeeded) ? strictMatches : looseMatches;
  if (int(matches.size()) < minNeeded) return out;

  // For chromatic materials (especially skin), anchor on the upper-chroma half
  // weighted by sqrt(luma) so neither neutral walls nor dark noisy hair/shadows
  // can pull the cluster centre away from lit material.
  std::vector<RGB> core;
  if (memoryIndex != 11 && matches.size() >= 48) {
    std::vector<std::pair<float, size_t>> ranked;
    ranked.reserve(matches.size());
    for (size_t i = 0; i < matches.size(); ++i) {
      const Key k = targetKey(matches[i]);
      const float weight = std::hypot(k.red, k.blue) *
                           std::sqrt(std::max(.05f, luma(matches[i])));
      ranked.push_back({weight, i});
    }
    const size_t cut = ranked.size() * 4 / 10;
    std::nth_element(ranked.begin(), ranked.begin() + cut, ranked.end(),
                     [](const auto &a, const auto &b) { return a.first < b.first; });
    core.reserve(ranked.size() - cut);
    for (size_t i = cut; i < ranked.size(); ++i) core.push_back(matches[ranked[i].second]);
  }
  const auto &centerSet = core.empty() ? matches : core;

  std::array<std::vector<float>, 3> ch;
  for (int k = 0; k < 3; ++k) ch[k].reserve(centerSet.size());
  for (const auto &c : centerSet)
    for (int k = 0; k < 3; ++k) ch[k].push_back(c[k]);
  for (int k = 0; k < 3; ++k) {
    auto mid = ch[k].begin() + ch[k].size() / 2;
    std::nth_element(ch[k].begin(), mid, ch[k].end());
    out.medianBalanced[k] = *mid;
  }

  const Key centre = targetKey(out.medianBalanced);
  std::vector<float> chromaDist, toneDist;
  chromaDist.reserve(centerSet.size());
  toneDist.reserve(matches.size());
  for (const auto &c : centerSet) {
    const Key k = targetKey(c);
    if (!std::isfinite(k.red) || !std::isfinite(k.blue)) continue;
    chromaDist.push_back(std::hypot(k.red - centre.red, k.blue - centre.blue));
  }
  for (const auto &c : matches) {
    const Key k = targetKey(c);
    if (!std::isfinite(k.luma)) continue;
    toneDist.push_back(std::abs(k.luma - centre.luma));
  }
  auto qAt = [](std::vector<float> &a, double q) {
    if (a.empty()) return 0.f;
    auto it = a.begin() + size_t(q * (a.size() - 1));
    std::nth_element(a.begin(), it, a.end());
    return *it;
  };
  out.found = true;
  out.count = int(matches.size());
  out.coveragePct = usable > 0 ? 100.f * float(matches.size()) / float(usable) : 0.f;
  // Keep chroma range focused on the detected material so walls/jackets stay
  // clean, while keeping toneRange wide so shadow & highlight skin stay bundled.
  out.range = std::clamp(qAt(chromaDist, .80) / 1.25f, mc.skin ? .10f : .12f,
                         mc.skin ? .18f : .24f);
  out.toneRange = std::clamp(qAt(toneDist, .95) * 1.25f, mc.skin ? 1.5f : 1.2f, 3.0f);
  return out;
}

// 12-sector full-reference / color-chart hue & saturation calibration.
// Measures surviving chromatic clusters in 12 hue sectors of the balanced source
// and aligns them to the corresponding hue sectors of a reference still or
// calibration color chart. Sectors absent from either image stay safe (gentle
// damped interpolation or identity) so partial references calibrate only the
// hues that actually carry evidence.
struct HueCalibration {
  bool valid = false;
  bool aligned = false;
  int matchedSectors = 0;
  // Sectors whose chroma gain was held back because little source colour
  // survives there (stretching it would mostly amplify grain).
  int limitedSectors = 0;
  float meanRotDeg = 0.0f;
  float meanSat = 1.0f;
  float rot[12] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
  float sat[12] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1};
};

template <class ReadSrc, class ReadRef>
HueCalibration solveReferenceHueCalibration(int sw, int sh, ReadSrc readSource,
                                            const fbdensity::UnfadeSettings &density,
                                            int rw, int rh, ReadRef readReference) {
  static constexpr int kSectors = 12;  // static: MSVC treats lambda-captured locals as non-constant
  static constexpr float kPi = 3.14159265358979323846f;
  static constexpr float kTwoPi = 6.28318530717958647692f;
  static constexpr float kSectorStep = kTwoPi / float(kSectors);

  struct SectorStats {
    std::vector<float> dAng;
    std::vector<float> chr;
    bool valid = false;
    float angle = 0.f;
    float chroma = 0.f;
  };

  auto gather = [&](int w, int h, auto reader, bool applyBal) {
    std::array<SectorStats, kSectors> stats;
    const int nx = std::min(w, 160), ny = std::min(h, 160);
    int chromatic = 0;
    for (int j = 0; j < ny; ++j) {
      for (int i = 0; i < nx; ++i) {
        RGB c;
        if (!reader(int((i + .5) * w / nx), int((j + .5) * h / ny), c))
          continue;
        if (applyBal) fbdensity::applyBalance(density, c[0], c[1], c[2]);
        const float y = luma(c);
        // Unaligned gamut gathering skips deep shadow grain and near-neutral
        // walls so only real chromatic materials steer the hue-axis guide.
        if (!(y >= .10f && y <= .92f)) continue;
        const Key k = targetKey(c);
        if (!std::isfinite(k.red) || !std::isfinite(k.blue)) continue;
        const float chr = std::hypot(k.red, k.blue);
        if (chr < .10f) continue;
        chromatic++;
        const float ang = std::atan2(k.blue, k.red);
        for (int s = 0; s < kSectors; ++s) {
          const float center = -kPi + (float(s) + 0.5f) * kSectorStep;
          const float da = wrapAngleRad(ang - center);
          if (std::abs(da) <= 0.68f * kSectorStep) {
            stats[size_t(s)].dAng.push_back(da);
            stats[size_t(s)].chr.push_back(chr);
          }
        }
      }
    }
    const size_t minCount = std::max<size_t>(24, size_t(chromatic) / 150);
    for (int s = 0; s < kSectors; ++s) {
      auto &st = stats[size_t(s)];
      if (st.dAng.size() < minCount) continue;
      auto midA = st.dAng.begin() + st.dAng.size() / 2;
      std::nth_element(st.dAng.begin(), midA, st.dAng.end());
      // Measure the 85th-percentile chromatic peak of surviving hues rather
      // than the median so quiet background tones aren't treated as the scene's
      // saturation ceiling against a vivid colour chart.
      auto qC = st.chr.begin() + size_t(0.85 * (st.chr.size() - 1));
      std::nth_element(st.chr.begin(), qC, st.chr.end());
      const float center = -kPi + (float(s) + 0.5f) * kSectorStep;
      st.angle = wrapAngleRad(center + *midA);
      st.chroma = *qC;
      st.valid = true;
    }
    return stats;
  };

  // Check whether source and reference are spatially aligned (same-shot
  // reference still or aligned colour chart). When luminance correlation is
  // strong, pair pixels directly (src(u,v) -> ref(u,v)) inside each source hue
  // sector so severe dye-crosstalk hue twists (e.g., red twisted into orange)
  // calibrate cleanly to their true reference target rather than snapping to a
  // neighbouring hue sector. Unaligned references fall back to sector matching.
  bool aligned = false;
  {
    const int gx = std::min({sw, rw, 48}), gy = std::min({sh, rh, 48});
    double sumS = 0, sumR = 0, sumSS = 0, sumRR = 0, sumSR = 0;
    int cnt = 0;
    for (int j = 0; j < gy; ++j) {
      for (int i = 0; i < gx; ++i) {
        const double u = (i + .5) / gx, v = (j + .5) / gy;
        RGB cs, cr;
        if (!readSource(int(u * sw), int(v * sh), cs) ||
            !readReference(int(u * rw), int(v * rh), cr))
          continue;
        fbdensity::applyBalance(density, cs[0], cs[1], cs[2]);
        const double ys = luma(cs), yr = luma(cr);
        if (!std::isfinite(ys) || !std::isfinite(yr)) continue;
        sumS += ys; sumR += yr; sumSS += ys * ys; sumRR += yr * yr; sumSR += ys * yr;
        cnt++;
      }
    }
    if (cnt >= 64) {
      const double mS = sumS / cnt, mR = sumR / cnt;
      const double vS = sumSS / cnt - mS * mS;
      const double vR = sumRR / cnt - mR * mR;
      const double cov = sumSR / cnt - mS * mR;
      if (vS > 1e-4 && vR > 1e-4) {
        const double corr = cov / std::sqrt(vS * vR);
        aligned = corr >= 0.55;
      }
    }
  }

  HueCalibration out;
  out.aligned = aligned;
  bool matched[kSectors]{};
  float rawRot[kSectors]{};
  float rawSat[kSectors];
  for (int s = 0; s < kSectors; ++s) rawSat[s] = 1.0f;

  double sumAbsDeg = 0.0, sumSat = 0.0;
  if (aligned) {
    struct PairedSector {
      std::vector<float> rot;
      std::vector<float> sat;
      std::vector<float> srcChroma;
    };
    std::array<PairedSector, kSectors> paired;
    const int nx = std::min({sw, rw, 160}), ny = std::min({sh, rh, 160});
    int chromaticPairs = 0;
    for (int j = 0; j < ny; ++j) {
      for (int i = 0; i < nx; ++i) {
        const double u = (i + .5) / nx, v = (j + .5) / ny;
        RGB cs, cr;
        if (!readSource(int(u * sw), int(v * sh), cs) ||
            !readReference(int(u * rw), int(v * rh), cr))
          continue;
        fbdensity::applyBalance(density, cs[0], cs[1], cs[2]);
        const float ys = luma(cs), yr = luma(cr);
        if (!(ys > .03f && ys < .97f && yr > .03f && yr < .97f)) continue;
        const Key ks = targetKey(cs), kr = targetKey(cr);
        if (!std::isfinite(ks.red) || !std::isfinite(ks.blue) ||
            !std::isfinite(kr.red) || !std::isfinite(kr.blue))
          continue;
        const float cS = std::hypot(ks.red, ks.blue);
        const float cR = std::hypot(kr.red, kr.blue);
        if (cS < .05f || cR < .06f) continue;
        chromaticPairs++;
        const float aS = std::atan2(ks.blue, ks.red);
        const float aR = std::atan2(kr.blue, kr.red);
        const float dA = wrapAngleRad(aR - aS);
        if (std::abs(dA) > 1.10f) continue;  // skip outlier mismatched pixels
        const float sc = cR / std::max(.05f, cS);
        for (int s = 0; s < kSectors; ++s) {
          const float center = -kPi + (float(s) + 0.5f) * kSectorStep;
          if (std::abs(wrapAngleRad(aS - center)) <= 0.68f * kSectorStep) {
            paired[size_t(s)].rot.push_back(dA);
            paired[size_t(s)].sat.push_back(sc);
            paired[size_t(s)].srcChroma.push_back(cS);
          }
        }
      }
    }
    const size_t minCount = std::max<size_t>(10, size_t(chromaticPairs) / 400);
    for (int s = 0; s < kSectors; ++s) {
      auto &p = paired[size_t(s)];
      if (p.rot.size() < minCount) continue;
      auto midR = p.rot.begin() + p.rot.size() / 2;
      std::nth_element(p.rot.begin(), midR, p.rot.end());
      auto midS = p.sat.begin() + p.sat.size() / 2;
      std::nth_element(p.sat.begin(), midS, p.sat.end());
      const float dAng = std::clamp(*midR, -0.80f, 0.80f);
      // Evidence-weighted stretch ceiling (AMIA 2026 workshop feedback):
      // a chroma gain multiplies grain and dye noise as much as colour. Where
      // the source keeps little chroma in this sector, a large gain mostly
      // stretches noise, so the ceiling rises with the chroma that survives:
      // 1.25x at the 0.05 pairing floor, the full 3.3x from ~0.25 upward.
      auto midC = p.srcChroma.begin() + p.srcChroma.size() / 2;
      std::nth_element(p.srcChroma.begin(), midC, p.srcChroma.end());
      const float satCap = std::clamp(1.25f + 10.0f * (*midC - 0.05f), 1.25f, 3.30f);
      const float sc = std::clamp(*midS, 0.38f, satCap);
      if (*midS > satCap + 0.01f) out.limitedSectors++;
      matched[s] = true;
      rawRot[s] = dAng;
      rawSat[s] = sc;
      out.matchedSectors++;
      sumAbsDeg += std::abs(dAng) * (180.0 / double(kPi));
      sumSat += double(sc);
    }
  } else {
    const auto srcStats = gather(sw, sh, readSource, true);
    const auto refStats = gather(rw, rh, readReference, false);
    for (int s = 0; s < kSectors; ++s) {
      if (!srcStats[size_t(s)].valid) continue;
      int bestRef = -1;
      float bestDist = 0.55f;  // ~31 deg max pairing for unaligned references
      for (int off : {0, -1, 1}) {
        const int rs = (s + off + kSectors) % kSectors;
        if (!refStats[size_t(rs)].valid) continue;
        const float d = std::abs(wrapAngleRad(refStats[size_t(rs)].angle - srcStats[size_t(s)].angle));
        if (d < bestDist) {
          bestDist = d;
          bestRef = rs;
        }
      }
      if (bestRef < 0) continue;
      // Generalized unaligned gamut guide: damp hue pull and apply a soft
      // power-law chroma envelope so loading a vivid colour chart or different
      // shot gently revives faded film hues without blowing out muted walls,
      // skin, or shadow grain.
      const float rawDiff = wrapAngleRad(refStats[size_t(bestRef)].angle - srcStats[size_t(s)].angle);
      const float dAng = std::clamp(0.55f * rawDiff, -0.26f, 0.26f);
      const float ratio = refStats[size_t(bestRef)].chroma / std::max(0.10f, srcStats[size_t(s)].chroma);
      const float sc = std::clamp(std::pow(std::max(0.1f, ratio), 0.40f), 0.72f, 1.55f);
      matched[s] = true;
      rawRot[s] = dAng;
      rawSat[s] = sc;
      out.matchedSectors++;
      sumAbsDeg += std::abs(dAng) * (180.0 / double(kPi));
      sumSat += double(sc);
    }
  }

  if (out.matchedSectors == 0) return out;
  out.valid = true;
  out.meanRotDeg = float(sumAbsDeg / out.matchedSectors);
  out.meanSat = float(sumSat / out.matchedSectors);

  // Fill unmatched sectors gently from immediate matched neighbours (damped
  // toward identity) so missing hue values never introduce sharp jumps.
  float filledRot[kSectors]{};
  float filledSat[kSectors];
  for (int s = 0; s < kSectors; ++s) {
    if (matched[s]) {
      filledRot[s] = rawRot[s];
      filledSat[s] = rawSat[s];
    } else {
      const int prev = (s + kSectors - 1) % kSectors;
      const int next = (s + 1) % kSectors;
      if (matched[prev] && matched[next]) {
        filledRot[s] = 0.25f * (rawRot[prev] + rawRot[next]);
        filledSat[s] = 1.0f + 0.25f * ((rawSat[prev] - 1.f) + (rawSat[next] - 1.f));
      } else if (matched[prev]) {
        filledRot[s] = 0.25f * rawRot[prev];
        filledSat[s] = 1.0f + 0.25f * (rawSat[prev] - 1.f);
      } else if (matched[next]) {
        filledRot[s] = 0.25f * rawRot[next];
        filledSat[s] = 1.0f + 0.25f * (rawSat[next] - 1.f);
      } else {
        filledRot[s] = 0.0f;
        filledSat[s] = 1.0f;
      }
    }
  }

  // One circular smoothing pass guarantees C1-smooth hue transitions.
  for (int s = 0; s < kSectors; ++s) {
    const int prev = (s + kSectors - 1) % kSectors;
    const int next = (s + 1) % kSectors;
    out.rot[s] = 0.2f * filledRot[prev] + 0.6f * filledRot[s] + 0.2f * filledRot[next];
    out.sat[s] = 0.2f * filledSat[prev] + 0.6f * filledSat[s] + 0.2f * filledSat[next];
  }
  return out;
}

struct WholeFrameFit {
  HueCalibration hue;
  float gains[2], shifts[2];
};

template <class ReadSrc, class ReadRef>
WholeFrameFit fitWholeFrame(int sw, int sh, ReadSrc readSource,
                            const fbdensity::UnfadeSettings &density,
                            int rw, int rh, ReadRef readReference) {
  WholeFrameFit fit;
  fit.hue = solveReferenceHueCalibration(sw, sh, readSource, density, rw, rh, readReference);
  auto balanced = [&](int x, int y, RGB &v) {
    if (!readSource(x, y, v)) return false;
    fbdensity::applyBalance(density, v[0], v[1], v[2]);
    return true;
  };
  const auto source = samplePalette(sw, sh, balanced);
  const auto target = samplePalette(rw, rh, readReference);
  for (int k = 0; k < 2; ++k) {
    fit.gains[k] = source.span[k] > .015f
        ? std::clamp(target.span[k] / source.span[k], .67f, 1.5f) : 1.f;
    fit.shifts[k] = std::clamp(target.median[k] - source.median[k], -.08f, .08f)
        + (1 - fit.gains[k]) * source.median[k];
  }
  return fit;
}

inline std::string formatHueCalibration(const HueCalibration &cal) {
  if (!cal.valid) return {};
  constexpr float kRadToDeg = 57.2957795f;
  std::ostringstream os;
  os.imbue(std::locale::classic());
  os << std::fixed << std::setprecision(2);
  for (int s = 0; s < 12; ++s) {
    if (s) os << ';';
    os << (cal.rot[s] * kRadToDeg) << ',' << cal.sat[s];
  }
  return os.str();
}

inline bool parseHueCalibration(const std::string &text, float rotOut[12],
                                float satOut[12], bool requireEnd = false) {
  if (text.empty()) return false;
  constexpr float kDegToRad = 0.0174532925f;
  std::istringstream is(text);
  is.imbue(std::locale::classic());
  for (int s = 0; s < 12; ++s) {
    float deg = 0.f, sc = 1.f;
    char comma = 0;
    if (!(is >> deg >> comma >> sc) || comma != ',') return false;
    if (!std::isfinite(deg) || !std::isfinite(sc)) return false;
    rotOut[s] = std::clamp(deg * kDegToRad, -0.82f, 0.82f);
    satOut[s] = std::clamp(sc, 0.35f, 3.5f);
    if (s < 11) {
      char sep = 0;
      if (!(is >> sep) || sep != ';') return false;
    }
  }
  if (requireEnd) { is >> std::ws; return is.eof(); }
  return true;
}
} // namespace fbmatch

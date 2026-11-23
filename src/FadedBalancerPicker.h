#pragma once
#include "FadedBalancerReferenceSampling.h"
#include "ofxCore.h"
// A frozen pair of thumbnails is only used by the host viewer interaction.
namespace fbmatch {
struct Thumbnail {
  int width, height;
  OfxRectD panel;
  std::vector<RGB> pixels;
};

struct Picker {
  double time;
  OfxRectD bounds;
  Thumbnail source, target;
};

template <class Read>
Thumbnail thumbnail(int w, int h, double aspect, OfxRectD box, Read read) {
  double ratio = std::min(1., 160. / std::max(w, h));
  Thumbnail t{std::max(1, int(w * ratio)), std::max(1, int(h * ratio)), {}, {}};
  t.pixels.reserve(t.width * t.height);
  double scale =
      std::min((box.x2 - box.x1) / (w * aspect), (box.y2 - box.y1) / h);
  double hw = .5 * scale * w * aspect, hh = .5 * scale * h,
         cx = .5 * (box.x1 + box.x2), cy = .5 * (box.y1 + box.y2);
  t.panel = {cx - hw, cy - hh, cx + hw, cy + hh};
  for (int j = 0; j < t.height; ++j)
    for (int i = 0; i < t.width; ++i) {
      RGB rgb{};
      if (!read(int((i + .5) * w / t.width), int((j + .5) * h / t.height), rgb))
        rgb = {0, 0, 0};
      t.pixels.push_back(rgb);
    }
  return t;
}

inline bool locate(const OfxRectD &panel, OfxPointD at, OfxPointD &uv) {
  if (at.x < panel.x1 || at.x >= panel.x2 || at.y < panel.y1 ||
      at.y >= panel.y2)
    return false;
  uv = {(at.x - panel.x1) / (panel.x2 - panel.x1),
        (at.y - panel.y1) / (panel.y2 - panel.y1)};
  return true;
}
} // namespace fbmatch

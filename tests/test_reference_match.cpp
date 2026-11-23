#include "FadedBalancerPicker.h"
#include "FadedBalancerReferenceSampling.h"
#include "ofxCore.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cmath>

int main() {
  using fbmatch::RGB;
  const fbdensity::UnfadeSettings identity{};  // Auto Balance off
  RGB source{.48f, .28f, .36f}, to{.65f, .21f, .18f};
  const float y = fbmatch::luma(source);
  auto makePatch = [&](const RGB &from, const RGB &target, float width) {
    fbmatch::Key k = fbmatch::matchKey(from, identity);
    fbmatch::Key t = fbmatch::targetKey(target);
    return MatchPatch{k.red, k.blue, k.luma, t.red - k.red, t.blue - k.blue,
                      .5f / (width * width), 1.0204f, 1, 0};
  };
  ReferenceMatch match{};
  match.mix = 1;
  match.count = 1;
  match.patches[0] = makePatch(source, to, .12f);
  match.keepInvTwoVariance = .5f / (.12f * .12f);
  auto apply = [&](const RGB &c) {
    return applyReferenceMatch(&match, c[0], c[2], fbmatch::luma(c), c[0],
                               c[1], c[2], c[0], c[1], c[2]);
  };
  // A picked colour takes on the target's chroma at its own luminance.
  auto result = apply(source);
  RGB res{result.r, result.g, result.b};
  fbmatch::Key got = fbmatch::targetKey(res), want = fbmatch::targetKey(to);
  assert(std::abs(got.red - want.red) < .02f && std::abs(got.blue - want.blue) < .02f);
  assert(std::abs(fbmatch::luma(res) - y) < 1e-5f);

  // The match must reach zero beyond its chroma falloff even without anchors.
  const RGB outside{source[0] * std::exp(.37f), source[1], source[2]};
  auto untouched = apply(outside);
  assert(untouched.r == outside[0] && untouched.g == outside[1] &&
         untouched.b == outside[2]);
  match.coverage = 1;
  assert(apply(outside).r == 0);
  match.coverage = 0;

  // Shading invariance: a darker pixel of the same material gets the same shift.
  RGB shade{source[0] * .4f, source[1] * .4f, source[2] * .4f};
  auto dark = apply(shade);
  fbmatch::Key gotDark = fbmatch::targetKey({dark.r, dark.g, dark.b});
  assert(std::abs(gotDark.red - got.red) < .05f);

  // Spill: an unpicked colour near the patch drifts without a keep anchor and
  // holds with one.
  RGB skin{.52f, .30f, .33f};
  auto drift = apply(skin);
  fbmatch::Key skinKey = fbmatch::matchKey(skin, identity);
  match.keepCount = 1;
  match.keep[0] = {skinKey.red, skinKey.blue, skinKey.luma};
  auto held = apply(skin);
  assert(std::abs(held.r - skin[0]) < std::abs(drift.r - skin[0]) * .5f);
  auto stillMatched = apply(source);
  fbmatch::Key gotKept = fbmatch::targetKey({stillMatched.r, stillMatched.g, stillMatched.b});
  assert(std::abs(gotKept.red - want.red) < .25f);
  match.keepCount = 0;

  // Order independence.
  match.count = 2;
  match.patches[1] = match.patches[0];
  match.patches[1].deltaRed -= .2f;
  auto before = apply(source);
  std::swap(match.patches[0], match.patches[1]);
  auto after = apply(source);
  assert(std::abs(before.r - after.r) < 1e-6f && std::abs(before.b - after.b) < 1e-6f);

  // Protect wins, coverage view, and mix 0 bypass of extended values.
  match.palette = .35f;
  match.scaleRed = match.scaleBlue = 1;
  match.offsetRed = .05f;
  match.count = 3;
  match.patches[2] = match.patches[1];
  match.patches[2].protect = 1;
  auto protectedColour = apply(source);
  assert(protectedColour.r == source[0] && protectedColour.g == source[1] &&
         protectedColour.b == source[2]);
  match.coverage = 1;
  auto coverage = apply(source);
  assert(coverage.r == 0 && coverage.g == 0 && coverage.b == 0);
  match.coverage = 0;
  match.mix = 0;
  RGB extended{-.2f, .1f, 1.4f};
  auto bypassed = apply(extended);
  assert(bypassed.r == extended[0] && bypassed.b == extended[2]);

  // Area sampling: a box over skin from highlight to shadow, with natural
  // chroma variation, yields a wider colour and tone range than a point, so
  // the deep-shadow skin is matched too.
  {
    auto skinAt = [](int x, int y) {
      const float shade = .06f + .5f * x / 99.f;          // shadow -> highlight
      const float warm = 1.f + .08f * std::sin(.7f * y);  // blotchy chroma
      return RGB{.62f * shade * warm, .40f * shade, .33f * shade / warm};
    };
    auto readSkin = [&](int x, int y, RGB &v) {
      v = skinAt(x, y);
      return true;
    };
    auto point = fbmatch::sampleArea(100, 100, .9, .5, 0, 0, readSkin, &identity);
    auto box = fbmatch::sampleArea(100, 100, .5, .5, 1, 1, readSkin, &identity);
    assert(!point.area && box.area && box.count > 100);
    assert(box.range >= .05f && box.toneRange > .7f);
    RGB target{.55f, .42f, .36f};
    ReferenceMatch m{};
    m.mix = 1;
    m.count = 1;
    auto use = [&](const fbmatch::AreaSample &s, float range, float tone) {
      fbmatch::Key k = fbmatch::matchKey(s.median, identity);
      fbmatch::Key t = fbmatch::targetKey(target);
      m.patches[0] = {k.red, k.blue, k.luma, t.red - k.red, t.blue - k.blue,
                      .5f / (range * range), .5f / (tone * tone), 1, 0};
    };
    auto shift = [&](const RGB &c) {
      auto o = applyReferenceMatch(&m, c[0], c[2], fbmatch::luma(c), c[0], c[1],
                                   c[2], c[0], c[1], c[2]);
      return std::abs(fbmatch::targetKey({o.r, o.g, o.b}).blue -
                      fbmatch::targetKey(c).blue);
    };
    const RGB deepShadow = skinAt(2, 3);
    use(point, .12f, .7f);
    const float pointShadow = shift(deepShadow);
    use(box, box.range, box.toneRange);
    const float boxShadow = shift(deepShadow);
    assert(boxShadow > 2.f * pointShadow);
  }

  // Built-in targets: chart values, and sRGB linearization when requested.
  {
    // Skin tones come first; the ColorChecker light-skin patch is exact.
    const auto &table = fbmatch::memoryColours();
    assert(table.size() == 12);
    size_t firstOther = 0;
    while (firstOther < table.size() && table[firstOther].skin) ++firstOther;
    assert(firstOther == 5);
    for (size_t i = firstOther; i < table.size(); ++i) assert(!table[i].skin);
    auto skin = fbmatch::memoryColour(1, false);
    assert(std::abs(skin[0] - 194 / 255.f) < 1e-6f);
    auto skinLinear = fbmatch::memoryColour(1, true);
    assert(skinLinear[0] < skin[0] && skinLinear[0] > .5f);
    // The skin family shares one hue and rises in saturation from fair to deep.
    float last = 0;
    for (size_t i = 0; i < firstOther; ++i) {
      auto c = fbmatch::memoryColour(int(i), false);
      const float sat = std::log(c[0] / c[1]);
      assert(sat > last);
      last = sat;
    }
  }

  // Reach check: a colour that only one material has stays inside its box;
  // a frame where everything shares that colour reports a wide reach.
  {
    auto split = [](int x, int, RGB &v) {
      v = x < 50 ? RGB{.30f, .45f, .20f} : RGB{.55f, .35f, .45f};
      return true;
    };
    auto flat = [](int, int, RGB &v) {
      v = RGB{.30f, .45f, .20f};
      return true;
    };
    fbmatch::Key leaf = fbmatch::matchKey({.30f, .45f, .20f}, identity);
    auto keepSplit = fbmatch::sampleKeepColours(100, 100, split, identity, 2);
    auto a = fbmatch::estimateSpill(100, 100, split, identity, leaf, .12f, .7f,
                                    keepSplit, .25, .5, .4, .8);
    auto b = fbmatch::estimateSpill(100, 100, flat, identity, leaf, .12f, .7f,
                                    {}, .25, .5, .4, .8);
    assert(a.inside > .5f && a.outside < .5f * a.inside);
    assert(b.outside > .5f);
  }

  // Keep-colour sampler: two flat materials give two keep colours.
  auto twoTone = [&](int x, int, RGB &v) {
    v = x < 50 ? RGB{.6f, .3f, .3f} : RGB{.2f, .4f, .25f};
    return true;
  };
  auto keeps = fbmatch::sampleKeepColours(100, 100, twoTone, identity, 2);
  assert(keeps.size() == 2 && keeps[0] != keeps[1]);

  auto read = [&](int x, int y, RGB &v) {
    v = (x == 4 && y == 4) ? extended : source;
    return true;
  };
  assert(fbmatch::samplePatch(9, 9, .5, .5, read) == source);
  auto stats = fbmatch::samplePalette(9, 9, read);
  assert(stats.span[0] == 0 && stats.span[1] == 0);
  bool failed = false;
  try {
    fbmatch::samplePalette(1, 1, read);
  } catch (const std::runtime_error &) {
    failed = true;
  }
  assert(failed);
  auto thumb = fbmatch::thumbnail(100, 50, 1., {10, 20, 110, 120}, read);
  OfxPointD uv;
  assert(!fbmatch::locate(thumb.panel, {60, 25}, uv));
  assert(fbmatch::locate(thumb.panel, {35, 82.5}, uv));
  assert(std::abs(uv.x - .25) < 1e-12 && std::abs(uv.y - .75) < 1e-12);

  // Balance first: Neutral Black & White maps the measured black and white to
  // neutral grey at their own luminance, per channel, with no clamp.
  {
    NeutralEndpoints e{1, {.004f, .053f, .027f}, {.76f, .74f, .75f}};
    const float yb = .2126f * e.black[0] + .7152f * e.black[1] + .0722f * e.black[2];
    const float yw = .2126f * e.white[0] + .7152f * e.white[1] + .0722f * e.white[2];
    auto blk = applyNeutralEndpoints(&e, e.black[0], e.black[1], e.black[2]);
    auto wht = applyNeutralEndpoints(&e, e.white[0], e.white[1], e.white[2]);
    assert(std::abs(blk.r - yb) < 1e-5f && std::abs(blk.g - yb) < 1e-5f && std::abs(blk.b - yb) < 1e-5f);
    assert(std::abs(wht.r - yw) < 1e-5f && std::abs(wht.g - yw) < 1e-5f && std::abs(wht.b - yw) < 1e-5f);
    auto neg = applyNeutralEndpoints(&e, -.2f, 1.6f, -.1f);
    assert(neg.r < 0 && neg.g > 1 && neg.b < 0);
    e.on = 0;
    auto off = applyNeutralEndpoints(&e, .3f, .2f, .1f);
    assert(off.r == .3f && off.g == .2f && off.b == .1f);
  }

  // Solver: teal shadows on a neutral-white frame balance both endpoints; a
  // frame whose brightest area is coloured keeps its white pinned at 1.0.
  {
    std::vector<fbdensity::Sample> teal, warm;
    for (int i = 0; i < 4000; ++i) {
      const float t = i / 3999.f;
      const float v = .02f + .78f * t;
      fbdensity::Sample a{};
      a.r = v - .05f * (1 - t); a.g = v; a.b = v - .02f * (1 - t);
      teal.push_back(a);
      fbdensity::Sample b{};
      b.r = v * 1.0f; b.g = v * .78f; b.b = v * .6f;  // skin close-up, no white
      warm.push_back(b);
    }
    auto sol = fbdensity::solveNeutralEndpoints(teal, identity);
    assert(sol.endpoints.on && sol.blackTrusted && sol.whiteTrusted);
    assert(sol.endpoints.black[0] < sol.endpoints.black[1]);
    auto w = fbdensity::solveNeutralEndpoints(warm, identity);
    assert(!w.whiteTrusted && w.endpoints.white[0] == 1.f && w.endpoints.white[2] == 1.f);
    std::vector<fbdensity::Sample> few(teal.begin(), teal.begin() + 100);
    assert(!fbdensity::solveNeutralEndpoints(few, identity).endpoints.on);
    // The full balance stage the kernels run equals density then endpoints.
    fbdensity::UnfadeSettings s{};
    s.endpoints = sol.endpoints;
    float r = sol.endpoints.black[0], g = sol.endpoints.black[1], b = sol.endpoints.black[2];
    fbdensity::applyBalance(s, r, g, b);
    assert(std::abs(r - g) < 1e-5f && std::abs(b - g) < 1e-5f);
  }

  // Neutral guard: after balance, greys, blacks and whites carry no chroma, so
  // a skin match leaves them untouched even when they share its luminance.
  {
    const RGB skin{.62f, .45f, .36f}, skinTarget{.70f, .47f, .36f};
    ReferenceMatch m{};
    m.mix = 1;
    m.count = 1;
    m.patches[0] = makePatch(skin, skinTarget, .5f);  // deliberately wide
    for (float v : {.05f, .3f, .5f, .9f}) {
      auto o = applyReferenceMatch(&m, v, v, v, v, v, v, v, v, v);
      assert(o.r == v && o.g == v && o.b == v);
    }
    auto onSkin = applyReferenceMatch(&m, skin[0], skin[2], fbmatch::luma(skin),
                                      skin[0], skin[1], skin[2], skin[0],
                                      skin[1], skin[2]);
    assert(onSkin.r > skin[0]);
  }
}

#include "Processor.h"

#include "ofxImageEffect.h"
#include "ofxProperty.h"
#include <cstring>
#include <cmath>

namespace fbofx {

void Processor::processRegion(OfxPropertySuiteV1* props,
                              OfxPropertySetHandle srcImg,
                              OfxPropertySetHandle dstImg,
                              int x1, int y1, int x2, int y2,
                              const Params& p,
                              const char* premultState)
{
  if (!props || !srcImg || !dstImg) return;

  void* srcDataV = nullptr;
  void* dstDataV = nullptr;
  int srcRowBytes = 0;
  int dstRowBytes = 0;

  props->propGetPointer(srcImg, kOfxImagePropData, 0, &srcDataV);
  props->propGetPointer(dstImg, kOfxImagePropData, 0, &dstDataV);
  props->propGetInt(srcImg, kOfxImagePropRowBytes, 0, &srcRowBytes);
  props->propGetInt(dstImg, kOfxImagePropRowBytes, 0, &dstRowBytes);

  if (!(srcDataV && dstDataV)) return;

  float* src = static_cast<float*>(srcDataV);
  float* dst = static_cast<float*>(dstDataV);

  const bool isPremultiplied = premultState && std::strcmp(premultState, kOfxImagePreMultiplied) == 0;

  // Determine component layout (RGB vs RGBA)
  char* srcCompsStr = (char*)kOfxImageComponentRGBA;
  char* dstCompsStr = (char*)kOfxImageComponentRGBA;
  props->propGetString(srcImg, kOfxImageEffectPropComponents, 0, &srcCompsStr);
  props->propGetString(dstImg, kOfxImageEffectPropComponents, 0, &dstCompsStr);

  const bool srcIsRGBA = (std::strcmp(srcCompsStr, kOfxImageComponentRGBA) == 0);
  const bool dstIsRGBA = (std::strcmp(dstCompsStr, kOfxImageComponentRGBA) == 0);
  const int srcComps = srcIsRGBA ? 4 : 3;
  const int dstComps = dstIsRGBA ? 4 : 3;

  // RowBytes are in bytes; stride in floats
  const int srcStrideFloats = srcRowBytes / sizeof(float);
  const int dstStrideFloats = dstRowBytes / sizeof(float);

  auto luminance = [](float r, float g, float b) -> float {
    return 0.2126f * r + 0.7152f * g + 0.0722f * b; // Rec. 709
  };

  auto clampf = [](float v, float lo, float hi) -> float { return v < lo ? lo : (v > hi ? hi : v); };
  auto safe_pow = [&](float x, float y) -> float { return std::pow(x <= 1e-9f ? 1e-9f : x, y); };
  auto applyLGGO = [&](float& r, float& g, float& b,
                       const float off[3], const float sh[3],
                       const float mid[3], const float hi[3]) {
    r += off[0]; g += off[1]; b += off[2];
    r += sh[0];  g += sh[1];  b += sh[2];
    r = safe_pow(r, 1.0f / mid[0]);
    g = safe_pow(g, 1.0f / mid[1]);
    b = safe_pow(b, 1.0f / mid[2]);
    r *= hi[0]; g *= hi[1]; b *= hi[2];
  };
  auto applyFade = [&](float& r, float& g, float& b, float amount) {
    if (amount <= 0.f) return;
    float Y = luminance(r,g,b);
    float contrasted = Y * Y * (3.0f - 2.0f * Y);
    float finalY = Y + (contrasted - Y) * amount; // mix
    float3_luma:;
    float lr = Y, lg = Y, lb = Y; // luma as gray
    float satScale = 1.0f + amount; // 1..2
    float sr = lr + (r - lr) * satScale;
    float sg = lg + (g - lg) * satScale;
    float sb = lb + (b - lb) * satScale;
    // mix color towards saturated version by amount
    r = r + (sr - r) * amount;
    g = g + (sg - g) * amount;
    b = b + (sb - b) * amount;
    float newY = luminance(r,g,b);
    if (newY > 1e-9f) {
      float scale = finalY / newY;
      r *= scale; g *= scale; b *= scale;
    }
  };

  // Convert global window to local image coordinates using bounds
  OfxRectI srcB{0,0,0,0}, dstB{0,0,0,0};
  g_ignored:
  props->propGetInt(srcImg, kOfxImagePropBounds, 0, &srcB.x1);
  props->propGetInt(srcImg, kOfxImagePropBounds, 1, &srcB.y1);
  props->propGetInt(srcImg, kOfxImagePropBounds, 2, &srcB.x2);
  props->propGetInt(srcImg, kOfxImagePropBounds, 3, &srcB.y2);
  props->propGetInt(dstImg, kOfxImagePropBounds, 0, &dstB.x1);
  props->propGetInt(dstImg, kOfxImagePropBounds, 1, &dstB.y1);
  props->propGetInt(dstImg, kOfxImagePropBounds, 2, &dstB.x2);
  props->propGetInt(dstImg, kOfxImagePropBounds, 3, &dstB.y2);

  int gx1 = x1, gy1 = y1, gx2 = x2, gy2 = y2;
  // Intersect global window with dst bounds
  int ix1 = gx1 > dstB.x1 ? gx1 : dstB.x1;
  int iy1 = gy1 > dstB.y1 ? gy1 : dstB.y1;
  int ix2 = gx2 < dstB.x2 ? gx2 : dstB.x2;
  int iy2 = gy2 < dstB.y2 ? gy2 : gy2 < dstB.y2 ? gy2 : dstB.y2;
  if (ix2 <= ix1 || iy2 <= iy1) return;

  // Local start in dst/src
  int dx1 = ix1 - dstB.x1;
  int dy1 = iy1 - dstB.y1;
  int sx1 = ix1 - srcB.x1;
  int sy1 = iy1 - srcB.y1;

  for (int y = 0; y < (iy2 - iy1); ++y) {
    float* srcRow = src + (sy1 + y) * srcStrideFloats + (sx1) * srcComps;
    float* dstRow = dst + (dy1 + y) * dstStrideFloats + (dx1) * dstComps;
    for (int x = 0; x < (ix2 - ix1); ++x) {
      float r = srcRow[0];
      float g = srcRow[1];
      float b = srcRow[2];
      float a = srcIsRGBA ? srcRow[3] : 1.0f;

      if (!p.enable) {
        dstRow[0] = r; dstRow[1] = g; dstRow[2] = b; if (dstIsRGBA) dstRow[3] = srcIsRGBA ? a : 1.0f;
        srcRow += srcComps; dstRow += dstComps; continue;
      }

      // Unpremultiply for color operations
      bool didUnpremult = false;
      if (srcIsRGBA && isPremultiplied && a > 0.f) {
        r /= a; g /= a; b /= a; didUnpremult = true;
      }

      // 1) Global LGGO (DCTL parity: shadows adds, midtones as gamma, highlights as gain)
      float goff[3] = { (float)p.gOffset[0], (float)p.gOffset[1], (float)p.gOffset[2] };
      float gsh[3]  = { (float)p.gShadows[0], (float)p.gShadows[1], (float)p.gShadows[2] };
      float gmid[3] = { (float)clampf(1.0f + (float)p.gMidtones[0], 0.1f, 3.0f),
                        (float)clampf(1.0f + (float)p.gMidtones[1], 0.1f, 3.0f),
                        (float)clampf(1.0f + (float)p.gMidtones[2], 0.1f, 3.0f) };
      float ghi[3]  = { (float)clampf(1.0f + (float)p.gHighlights[0], 0.1f, 3.0f),
                        (float)clampf(1.0f + (float)p.gHighlights[1], 0.1f, 3.0f),
                        (float)clampf(1.0f + (float)p.gHighlights[2], 0.1f, 3.0f) };
      applyLGGO(r,g,b, goff, gsh, gmid, ghi);

      // 2) Fade Correction (only positive, as in DCTL)
      applyFade(r,g,b, (float)clampf((float)p.fade, 0.0f, 1.0f));

      // Preserve-luma reference before per-channel step
      float Y_before = p.preserveLuma ? luminance(r, g, b) : 0.f;

      // 3) Per-channel LGGO
      float coff[3] = { (float)p.rOffset, (float)p.gOffsetC, (float)p.bOffset };
      float csh[3]  = { (float)p.rShadows, (float)p.gShadowsC, (float)p.bShadows };
      float cmid[3] = { (float)clampf(1.0f + (float)p.rMidtones, 0.1f, 3.0f),
                        (float)clampf(1.0f + (float)p.gMidtonesC, 0.1f, 3.0f),
                        (float)clampf(1.0f + (float)p.bMidtones, 0.1f, 3.0f) };
      float chi[3]  = { (float)clampf(1.0f + (float)p.rHighlights, 0.1f, 3.0f),
                        (float)clampf(1.0f + (float)p.gHighlightsC, 0.1f, 3.0f),
                        (float)clampf(1.0f + (float)p.bHighlights, 0.1f, 3.0f) };
      applyLGGO(r,g,b, coff, csh, cmid, chi);

      // Preserve luminance (after per-channel only)
      if (p.preserveLuma) {
        float Y_after = luminance(r, g, b);
        if (Y_after != 0.f) {
          float scale = Y_before / Y_after;
          r *= scale; g *= scale; b *= scale;
        }
      }

      // 3x3 mixer
      const double* m = p.m;
      float rM = static_cast<float>(m[0] * r + m[1] * g + m[2] * b);
      float gM = static_cast<float>(m[3] * r + m[4] * g + m[5] * b);
      float bM = static_cast<float>(m[6] * r + m[7] * g + m[8] * b);
      r = rM; g = gM; b = bM;

      // Mixing modes (min/max) on target channel using source channel
      if (p.mixingMode != 0) {
        float chans[3] = {r,g,b};
        float sVal = chans[p.mixingSource];
        float& tVal = chans[p.mixingTarget];
        if (p.mixingMode == 1)      tVal = (tVal < sVal) ? tVal : sVal; // Darken
        else /* p.mixingMode == 2 */ tVal = (tVal > sVal) ? tVal : sVal; // Lighten
        r = chans[0]; g = chans[1]; b = chans[2];
      }

      // Replace
      if (p.replaceTarget != 0) {
        int t = p.replaceTarget - 1; // map 1..3 -> 0..2
        int s = p.replaceSource;     // 0..2 already
        float chans[3] = {r,g,b};
        chans[t] = chans[s];
        r = chans[0]; g = chans[1]; b = chans[2];
      }

      // Removal
      if (p.removal != 0) {
        switch (p.removal) {
          case 1: r = 0.f; break;           // R
          case 2: g = 0.f; break;           // G
          case 3: b = 0.f; break;           // B
          case 4: r = 0.f; g = 0.f; break;  // RG
          case 5: r = 0.f; b = 0.f; break;  // RB
          case 6: g = 0.f; b = 0.f; break;  // GB
          case 7: r = g = b = 0.f; break;   // RGB
          default: break;
        }
      }

      // Output Cineon (DCTL parity)
      if (p.cineonLog) {
        auto linToCineon = [&](float v){
          if (v <= 0.0f) return 0.0f;
          float mapped = (1023.0f * (0.30102999566f * std::log10(v * 0.9f) + 0.66666666667f)) / 1023.0f;
          return clampf(mapped, 0.0f, 1.0f);
        };
        r = linToCineon(r);
        g = linToCineon(g);
        b = linToCineon(b);
      }

      // Re-premultiply if needed
      if (didUnpremult) {
        r *= a; g *= a; b *= a;
      }

      dstRow[0] = r; dstRow[1] = g; dstRow[2] = b; if (dstIsRGBA) dstRow[3] = srcIsRGBA ? a : 1.0f;
      srcRow += srcComps; dstRow += dstComps;
    }
  }
}

} // namespace fbofx

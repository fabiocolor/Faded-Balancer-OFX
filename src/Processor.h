#pragma once

#include <cstdint>

struct OfxPropertySetStruct;
typedef OfxPropertySetStruct* OfxPropertySetHandle;

// Forward declaration in global namespace to match OFX headers
struct OfxPropertySuiteV1;

namespace fbofx {

// Runtime parameters used in processing
struct Params {
  bool enable{true};

  // Global
  double gOffset[3]{0.0,0.0,0.0};
  double gShadows[3]{0.0,0.0,0.0};
  double gMidtones[3]{0.0,0.0,0.0};
  double gHighlights[3]{0.0,0.0,0.0};

  // Per-channel
  double rOffset{0.0}, gOffsetC{0.0}, bOffset{0.0};
  double rShadows{0.0}, rMidtones{0.0}, rHighlights{0.0};
  double gShadowsC{0.0}, gMidtonesC{0.0}, gHighlightsC{0.0};
  double bShadows{0.0}, bMidtones{0.0}, bHighlights{0.0};

  // Preserve luminance
  bool preserveLuma{false};

  // Mixer 3x3
  double m[9]{1,0,0, 0,1,0, 0,0,1};

  // Mixing
  int mixingMode{0}; // 0 None, 1 Darken, 2 Lighten
  int mixingTarget{0}; // 0 R, 1 G, 2 B
  int mixingSource{1}; // 0 R, 1 G, 2 B

  // Replace
  int replaceTarget{0}; // 0 None, 1 R,2 G,3 B
  int replaceSource{1}; // 0 R,1 G,2 B (when target!=0)

  // Removal
  int removal{0}; // 0 None, 1 R,2 G,3 B,4 RG,5 RB,6 GB,7 RGB

  // Output
  bool cineonLog{false};

  // Fade correction
  double fade{0.0};
};

class Processor {
public:
  static void processRegion(OfxPropertySuiteV1* props,
                            OfxPropertySetHandle srcImg,
                            OfxPropertySetHandle dstImg,
                            int x1, int y1, int x2, int y2,
                            const Params& p,
                            const char* premultState);
};

} // namespace fbofx

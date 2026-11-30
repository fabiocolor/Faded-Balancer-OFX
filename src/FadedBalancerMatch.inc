// Shared scalar ABI and pixel math. The Metal source string embeds this same block.
//
// Balance comes first. Neutral Black & White maps the measured black and white
// of the Auto Balance result to neutral grey at their own luminance, so
// shadows and highlights carry no cast before any colour is targeted.
//
// Targeted matching keys every pixel on its balanced colour (Auto Balance,
// then Neutral Black & White), expressed as
// log chroma (log R/G, log B/G) plus log luminance, so shading does not move a
// material in key space and the dye separation recovered by Auto Balance keeps
// materials apart. Patch corrections are log-chroma shifts that preserve
// luminance. Picked patches compete with zero-shift "keep" anchors sampled
// from the scene's other colours, so a match stays on its own material instead
// of spilling into skin, foliage or neutrals that were never picked.
FB_MATCH_CODE(
typedef struct { float r, g, b; } MatchPixel;

typedef struct {
  int on;
  float black[3], white[3];
} NeutralEndpoints;

FB_INLINE MatchPixel applyNeutralEndpoints(FB_ADDRESS const NeutralEndpoints *e,
    float r, float g, float b) {
  MatchPixel out = {r, g, b};
  if (!e->on) return out;
  float yb = .2126f*e->black[0] + .7152f*e->black[1] + .0722f*e->black[2];
  float yw = .2126f*e->white[0] + .7152f*e->white[1] + .0722f*e->white[2];
  float spanR = e->white[0] - e->black[0];
  float spanG = e->white[1] - e->black[1];
  float spanB = e->white[2] - e->black[2];
  /* Per channel and linear: no clamp, negatives and super-whites survive. */
  if (!(yw - yb > 1e-4f) || !(spanR > 1e-4f) || !(spanG > 1e-4f) ||
      !(spanB > 1e-4f)) return out;
  out.r = yb + (r - e->black[0]) * (yw - yb) / spanR;
  out.g = yb + (g - e->black[1]) * (yw - yb) / spanG;
  out.b = yb + (b - e->black[2]) * (yw - yb) / spanB;
  return out;
}

/* Tone balance (Auto Balance curve). Green density passes through; red and
   blue follow piecewise-linear density curves through five neutral tones
   evenly spaced in green density from the measured white to the measured
   black. Each tone stores the correction the user sees: warm (+ warmer
   output) and tint (+ more magenta output), in density x 100. A neutral's
   red density sits (tint + warm) / 100 above green, its blue density
   (tint - warm) / 100 above green. Segment slopes stay within [0.15, 12];
   outside the measured range the curve runs parallel to green (slope 1). The colour
   stretch limit keeps the neutral axis on the full curve but amplifies a
   colour's distance from neutral at most `limit` times (0 = off). */
typedef struct {
  int on;
  float white, black, limit;
  float warm[5], tint[5];
} ToneBalance;

FB_INLINE MatchPixel applyToneBalance(FB_ADDRESS const ToneBalance *t,
    float dR, float dG, float dB) {
  MatchPixel out = {dR, dG, dB};
  float span = t->black - t->white;
  if (!(span > 1e-3f)) return out;
  float y[5];
  float xs[2][5];
  for (int j = 0; j < 5; ++j) y[j] = t->white + span * 0.25f * (float)j;
  for (int k = 0; k < 2; ++k) {
    for (int j = 0; j < 5; ++j)
      xs[k][j] = y[j] + (t->tint[j] + (k == 0 ? t->warm[j] : -t->warm[j])) * 0.01f;
    for (int j = 1; j < 5; ++j) {
      float dy = y[j] - y[j - 1];
      float lo = xs[k][j - 1] + dy / 12.0f, hi = xs[k][j - 1] + dy / 0.15f;
      xs[k][j] = xs[k][j] < lo ? lo : (xs[k][j] > hi ? hi : xs[k][j]);
    }
  }
  float res[2];
  for (int k = 0; k < 2; ++k) {
    float v = k == 0 ? dR : dB;
    float r;
    if (v <= xs[k][0]) {
      /* Beyond the measured white or black the curve runs parallel to green
         (slope 1), so super-whites and letterbox bars keep the neutrality of
         the measured endpoint instead of drifting into a cast. */
      r = y[0] + (v - xs[k][0]);
    } else if (v > xs[k][4]) {
      r = y[4] + (v - xs[k][4]);
    } else {
      int j = 1;
      while (j < 4 && v > xs[k][j]) ++j;
      float dx = xs[k][j] - xs[k][j - 1];
      float u = (v - xs[k][j - 1]) / (dx > 1e-5f ? dx : 1e-5f);
      r = y[j - 1] + u * (y[j] - y[j - 1]);
    }
    res[k] = r;
  }
  out.r = res[0];
  out.b = res[1];
  if (t->limit > 0.0f) {
    float ya = .2126f*out.r + .7152f*out.g + .0722f*out.b;
    for (int k = 0; k < 2; ++k) {
      int j = 1;
      while (j < 4 && ya > y[j]) ++j;
      float dx = xs[k][j] - xs[k][j - 1];
      float sl = (y[j] - y[j - 1]) / (dx > 1e-5f ? dx : 1e-5f);
      if (ya < y[0] || ya > y[4]) sl = 1.0f;
      if (sl > t->limit) {
        float s = t->limit / sl;
        if (k == 0) out.r = ya + (out.r - ya) * s;
        else out.b = ya + (out.b - ya) * s;
      }
    }
  }
  return out;
}

typedef struct {
  float red, blue, luma, deltaRed, deltaBlue, invTwoVariance, invTwoVarLuma,
      strength;
  int protect;
} MatchPatch;

typedef struct { float red, blue, luma; } MatchKeep;

typedef struct {
  MatchPatch patches[4];
  MatchKeep keep[8];
  int count, keepCount, coverage;
  float mix, palette, scaleRed, scaleBlue, offsetRed, offsetBlue;
  float keepInvTwoVariance;
  /* 12-sector full-reference / color-chart hue & saturation calibration. */
  int hueOn;
  float hueRot[12];
  float hueSat[12];
} ReferenceMatch;

FB_INLINE float matchLog(float v) { return FB_LOG(v > 1e-4f ? v : 1e-4f); }

FB_INLINE MatchPixel applyReferenceMatch(FB_ADDRESS const ReferenceMatch *p,
    float srcR, float srcB, float srcY, float keyR0, float keyG0, float keyB0,
    float r, float g, float b) {
  MatchPixel out = {r, g, b};
  if (!p->coverage && (p->mix == 0 || (p->count == 0 && p->palette == 0))) return out;
  float lg = matchLog(keyG0);
  float keyR = matchLog(keyR0) - lg, keyB = matchLog(keyB0) - lg;
  float keyChroma = FB_SQRT(keyR*keyR + keyB*keyB);
  float keyY = matchLog(.2126f*keyR0 + .7152f*keyG0 + .0722f*keyB0);
  float invTwoVarY = 1.0204f;  /* keep anchors: sigma 0.7 in log luminance */
  float den = .02f, picked = 0, protect = 0, sumR = 0, sumB = 0;
  for (int i = 0; i < p->count; ++i) {
    MatchPatch patch = p->patches[i];
    float dr = keyR-patch.red, db = keyB-patch.blue, dy = keyY-patch.luma;
    float chromaDistance = (dr*dr + db*db) * patch.invTwoVariance;
    float w = patch.strength * FB_EXP(-chromaDistance - dy*dy*patch.invTwoVarLuma);
    if (patch.protect) {
      protect = w > protect ? w : protect;
    } else {
      den += w;
      // Apply locality after competition. Normalizing a lone Gaussian by
      // itself otherwise gives its tail nearly full strength.
      float edge = (4.5f - chromaDistance) / 4.0f;
      edge = edge < 0.0f ? 0.0f : (edge > 1.0f ? 1.0f : edge);
      float localWeight = w * edge * edge * (3.0f - 2.0f * edge);
      // Neutral guard: the key is balanced, so greys, blacks and whites sit
      // on the neutral axis. A colour match never moves them; the shift
      // fades in only as a pixel's chroma approaches the sampled colour's.
      float sampled = FB_SQRT(patch.red*patch.red + patch.blue*patch.blue);
      sampled = sampled > .08f ? sampled : .08f;
      float neutral = (keyChroma - .3f * sampled) / (.45f * sampled);
      neutral = neutral < 0.0f ? 0.0f : (neutral > 1.0f ? 1.0f : neutral);
      localWeight *= neutral * neutral * (3.0f - 2.0f * neutral);
      picked += localWeight;
      sumR += localWeight * patch.deltaRed;
      sumB += localWeight * patch.deltaBlue;
    }
  }
  for (int i = 0; i < p->keepCount; ++i) {
    MatchKeep k = p->keep[i];
    float dr = keyR-k.red, db = keyB-k.blue, dy = keyY-k.luma;
    den += FB_EXP(-(dr*dr + db*db) * p->keepInvTwoVariance - dy*dy*invTwoVarY);
  }
  float share = picked / den;
  float amount = p->mix * (1-protect);
  if (p->coverage) {
    out.r = out.g = out.b = amount * (share + (1-share)*p->palette);
    return out;
  }
  float y = .2126f*r + .7152f*g + .0722f*b;
  /* Patch shifts: log-chroma, luminance preserved. */
  float nr = r * FB_EXP(amount * sumR / den);
  float nb = b * FB_EXP(amount * sumB / den);
  float ny = .2126f*nr + .7152f*g + .0722f*nb;
  float scale = (ny > 1e-6f || ny < -1e-6f) ? y / ny : 1.0f;
  out.r = nr * scale;
  out.g = g * scale;
  out.b = nb * scale;
  /* Whole-frame calibration on colours no patch claimed. */
  if (p->hueOn && p->palette > 0.0f) {
    if (keyChroma > 1e-4f) {
      /* 12-sector smooth hue rotation and saturation scaling in balanced
         log-chroma space: preserves neutrals (keyChroma -> 0) and luminance. */
      float ang = FB_ATAN2(keyB, keyR);
      float f = (ang + 3.14159265f) * (12.0f / 6.28318531f) - 0.5f;
      int i0 = (int)FB_FLOOR(f);
      float frac = f - (float)i0;
      int s0 = ((i0 % 12) + 12) % 12;
      int s1 = (s0 + 1) % 12;
      float dAng = p->hueRot[s0] + (p->hueRot[s1] - p->hueRot[s0]) * frac;
      float sc = p->hueSat[s0] + (p->hueSat[s1] - p->hueSat[s0]) * frac;
      float nMask = (keyChroma - 0.025f) / 0.06f;
      nMask = nMask < 0.0f ? 0.0f : (nMask > 1.0f ? 1.0f : nMask);
      nMask = nMask * nMask * (3.0f - 2.0f * nMask);
      /* Stronger neutral and shadow guards when boosting saturation so muted
         grey walls, lamp bounce, and dark dye-cloud grain are never amplified
         into colour casts or speckles. */
      float sMask = nMask;
      if (sc > 1.0f) {
        float sm = (keyChroma - 0.075f) / 0.115f;
        sm = sm < 0.0f ? 0.0f : (sm > 1.0f ? 1.0f : sm);
        float ym = (y - 0.03f) / 0.09f;
        ym = ym < 0.0f ? 0.0f : (ym > 1.0f ? 1.0f : ym);
        sMask = (sm * sm * (3.0f - 2.0f * sm)) * (ym * ym * (3.0f - 2.0f * ym));
      }
      float w = amount * (1.0f - share) * p->palette * nMask;
      float wSat = amount * (1.0f - share) * p->palette * sMask;
      float curR = matchLog(out.r) - matchLog(out.g);
      float curB = matchLog(out.b) - matchLog(out.g);
      float rot = dAng * w;
      float sat = 1.0f + (sc - 1.0f) * wSat;
      float cs = FB_COS(rot), sn = FB_SIN(rot);
      float newR = (curR * cs - curB * sn) * sat;
      float newB = (curR * sn + curB * cs) * sat;
      float nr2 = out.r * FB_EXP(newR - curR);
      float nb2 = out.b * FB_EXP(newB - curB);
      float ny2 = .2126f*nr2 + .7152f*out.g + .0722f*nb2;
      float scY = (ny2 > 1e-6f || ny2 < -1e-6f) ? y / ny2 : 1.0f;
      out.r = nr2 * scY;
      out.g = out.g * scY;
      out.b = nb2 * scY;
    }
  } else {
    float keyLinR = srcR-srcY, keyLinB = srcB-srcY;
    float curR = out.r-y, curB = out.b-y;
    float pr = amount * (1-share) * p->palette * (p->scaleRed*keyLinR + p->offsetRed - curR);
    float pb = amount * (1-share) * p->palette * (p->scaleBlue*keyLinB + p->offsetBlue - curB);
    out.r += pr;
    out.g -= (.2126f*pr + .0722f*pb) / .7152f;
    out.b += pb;
  }
  return out;
}
)

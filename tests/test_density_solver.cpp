// Compiled check of the shared optical-density solver and CPU stage.
// Builds a synthetic faded print (non-linear per-dye fade plus a stain base)
// over a scene with neutral and coloured surfaces, solves it, and requires the
// neutral ladder to come back neutral at white, midtones and black.
#include "FadedBalancerDensitySolver.h"

#include <cstdio>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

using namespace fbdensity;

static int failures = 0;
static void expect(bool ok, const char *what, double value) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s (%.4f)\n", what, value);
    failures++;
  }
}

// Fade model in density: per channel base stain, contrast loss and a bend.
static float fadeDensity(float d, int c) {
  const float base[3] = {-0.06f, 0.0f, -0.03f};
  const float scale[3] = {0.38f, 1.0f, 0.70f};
  const float bend[3] = {0.18f, 0.0f, -0.08f};
  float x = d - 0.12f;
  return 0.12f + base[c] + scale[c] * (x + bend[c] * x * (1.0f - x / 1.6f));
}

int main() {
  // Identity and monotonicity of the midtone curve.
  expect(std::abs(densityCurve(0.37f, 1.0f) - 0.37f) < 1e-6f, "curve identity", 0);
  for (float gm : {0.5f, 0.8f, 1.6f, 2.4f}) {
    float prev = densityCurve(-0.5f, gm);
    for (float u = -0.49f; u < 2.0f; u += 0.01f) {
      float v = densityCurve(u, gm);
      expect(v > prev, "curve monotonic", u);
      prev = v;
    }
    expect(std::abs(densityCurve(0.0f, gm)) < 1e-6f, "curve white fixed", gm);
    expect(std::abs(densityCurve(1.0f, gm) - 1.0f) < 1e-5f, "curve end fixed", gm);
  }

  // Synthetic scene: 40% neutral ramp, the rest coloured patches.
  std::vector<Sample> samples;
  NoiseAccumulator noise;
  const float colours[6][3] = {{0.75f, 0.45f, 0.30f}, {0.30f, 0.55f, 0.25f},
                               {0.25f, 0.35f, 0.70f}, {0.80f, 0.70f, 0.35f},
                               {0.55f, 0.25f, 0.45f}, {0.35f, 0.60f, 0.65f}};
  unsigned seed = 7;
  auto rnd = [&]() {
    seed = seed * 1664525u + 1013904223u;
    return (seed >> 8) / 16777216.0f;
  };
  auto push = [&](float r, float g, float b) {
    float lin[3] = {r, g, b};
    Sample s;
    float out[3];
    for (int c = 0; c < 3; ++c)
      out[c] = densityToIntensity(fadeDensity(intensityToDensity(lin[c]), c));
    s.r = out[0]; s.g = out[1]; s.b = out[2];
    s.dR = intensityToDensity(s.r);
    s.dG = intensityToDensity(s.g);
    s.dB = intensityToDensity(s.b);
    samples.push_back(s);
  };
  for (int i = 0; i < 60000; ++i) {
    float t = 0.03f + 0.92f * rnd();
    if (i % 5 < 2) {
      push(t, t, t);
    } else {
      const float *c = colours[i % 6];
      float k = 0.25f + 0.75f * rnd();
      push(c[0] * k, c[1] * k, c[2] * k);
    }
  }

  SolverInputs in;
  in.framesSampled = 1;
  in.toneCurve = false;  // legacy curve, kept for projects saved before 1.9
  SolverResult res = solveOpticalDensity(samples, noise, in);
  expect(res.detected, "fade detected", 0);
  expect(res.anchorChannel == 1, "magenta anchor", res.anchorChannel);

  UnfadeSettings s;
  for (int c = 0; c < 3; ++c) {
    s.base[c] = static_cast<float>(res.baseOffset[c]);
    s.gain[c] = static_cast<float>(res.dyeGain[c]);
    s.gamma[c] = static_cast<float>(res.midGamma[c]);
    s.anchor[c] = static_cast<float>(res.anchorDensity[c]);
  }
  s.crosstalk = static_cast<float>(res.crosstalk);
  for (float grey : {0.85f, 0.45f, 0.18f, 0.07f}) {
    float lin = grey, r, g, b;
    r = densityToIntensity(fadeDensity(intensityToDensity(lin), 0));
    g = densityToIntensity(fadeDensity(intensityToDensity(lin), 1));
    b = densityToIntensity(fadeDensity(intensityToDensity(lin), 2));
    applyDensityUnfade(s, r, g, b);
    float dRG = intensityToDensity(r) - intensityToDensity(g);
    float dBG = intensityToDensity(b) - intensityToDensity(g);
    expect(std::abs(dRG) < 0.03f, "neutral R-G density", dRG);
    expect(std::abs(dBG) < 0.03f, "neutral B-G density", dBG);
  }

  // Already-neutral footage fails closed.
  std::vector<Sample> neutral;
  for (int i = 0; i < 20000; ++i) {
    float t = 0.03f + 0.92f * rnd();
    const float *c = colours[i % 6];
    float r = (i % 2 == 0) ? t : c[0] * t, g = (i % 2 == 0) ? t : c[1] * t,
          b = (i % 2 == 0) ? t : c[2] * t;
    Sample sp{r, g, b, intensityToDensity(r), intensityToDensity(g), intensityToDensity(b)};
    neutral.push_back(sp);
  }
  // Already-balanced footage either fails closed or is left essentially
  // untouched: greys may not move by more than 0.03 D in any channel.
  SolverResult n = solveOpticalDensity(neutral, noise, in);
  if (n.detected) {
    UnfadeSettings ns;
    for (int c = 0; c < 3; ++c) {
      ns.base[c] = static_cast<float>(n.baseOffset[c]);
      ns.gain[c] = static_cast<float>(n.dyeGain[c]);
      ns.gamma[c] = static_cast<float>(n.midGamma[c]);
      ns.anchor[c] = static_cast<float>(n.anchorDensity[c]);
    }
    ns.crosstalk = static_cast<float>(n.crosstalk);
    for (float grey : {0.85f, 0.45f, 0.18f}) {
      float r = grey, g = grey, b = grey;
      applyDensityUnfade(ns, r, g, b);
      float d0 = intensityToDensity(grey);
      float worst = std::max(std::abs(intensityToDensity(r) - d0),
                    std::max(std::abs(intensityToDensity(g) - d0),
                             std::abs(intensityToDensity(b) - d0)));
      expect(worst < 0.03f, "balanced footage left untouched", worst);
    }
  }

  // ---- Tone balance curve (default) ----
  // Slider mapping round trip: warm/tint <-> red/blue neutral offsets.
  {
    ToneBalance t = {1, 0.1f, 1.1f, 0.0f, {0, 0, 0, 0, 0}, {0, 0, 0, 0, 0}};
    const float oR[5] = {-0.66f, -0.3f, 0.0f, 0.12f, 0.41f};
    const float oB[5] = {0.02f, -0.09f, 0.2f, -0.31f, 0.05f};
    for (int j = 0; j < 5; ++j) setToneOffsets(t, j, oR[j], oB[j]);
    for (int j = 0; j < 5; ++j) {
      expect(std::abs(toneOffset(t, 0, j) - oR[j]) < 1e-6f, "tone roundtrip red", j);
      expect(std::abs(toneOffset(t, 1, j) - oB[j]) < 1e-6f, "tone roundtrip blue", j);
    }
    // Positive warm makes a grey warmer; positive tint makes it more magenta.
    ToneBalance w = {1, 0.1f, 1.1f, 0.0f, {10, 10, 10, 10, 10}, {0, 0, 0, 0, 0}};
    MatchPixel o = applyToneBalance(&w, 0.6f, 0.6f, 0.6f);
    expect(o.r < 0.6f && o.b > 0.6f, "warm makes grey warmer", o.r - o.b);
    ToneBalance m = {1, 0.1f, 1.1f, 0.0f, {0, 0, 0, 0, 0}, {10, 10, 10, 10, 10}};
    o = applyToneBalance(&m, 0.6f, 0.6f, 0.6f);
    expect(o.r < 0.6f && o.b < 0.6f, "tint makes grey magenta", o.r + o.b);
    // Zero offsets are the identity.
    ToneBalance z = {1, 0.1f, 1.1f, 3.0f, {0, 0, 0, 0, 0}, {0, 0, 0, 0, 0}};
    for (float d : {-0.2f, 0.05f, 0.5f, 1.4f, 3.0f}) {
      o = applyToneBalance(&z, d, 0.4f, d * 0.5f);
      expect(std::abs(o.r - d) < 1e-5f && std::abs(o.b - d * 0.5f) < 1e-5f, "zero tone identity", d);
    }
  }

  in.toneCurve = true;
  SolverResult tr = solveOpticalDensity(samples, noise, in);
  expect(tr.detected && tr.tone.on, "tone curve solved", 0);
  expect(tr.crosstalk == 0.0, "tone curve uses no crosstalk", tr.crosstalk);
  UnfadeSettings ts;
  ts.tone = tr.tone;

  ts.tone.limit = 0.0f;
  // Greys inside the measured white..black range land on neutral; below the
  // measured black the curve runs parallel to green.
  for (float grey : {0.85f, 0.45f, 0.18f, 0.10f}) {
    float r = densityToIntensity(fadeDensity(intensityToDensity(grey), 0));
    float g = densityToIntensity(fadeDensity(intensityToDensity(grey), 1));
    float b = densityToIntensity(fadeDensity(intensityToDensity(grey), 2));
    applyDensityUnfade(ts, r, g, b);
    float dRG = intensityToDensity(r) - intensityToDensity(g);
    float dBG = intensityToDensity(b) - intensityToDensity(g);
    expect(std::abs(dRG) < 0.03f, "tone neutral R-G density", dRG);

    expect(std::abs(dBG) < 0.03f, "tone neutral B-G density", dBG);
  }
  // Past the measured white and black (super-whites, letterbox bars) a
  // neutral keeps the endpoint's neutrality instead of drifting into a cast.
  for (float v : {ts.tone.white - 0.3f, ts.tone.black + 0.4f, ts.tone.black + 1.2f}) {
    float r = densityToIntensity(toneNeutralAt(ts.tone, 0, v));
    float g = densityToIntensity(v);
    float b = densityToIntensity(toneNeutralAt(ts.tone, 1, v));
    applyDensityUnfade(ts, r, g, b);
    float dRG = intensityToDensity(r) - intensityToDensity(g);
    float dBG = intensityToDensity(b) - intensityToDensity(g);
    expect(std::abs(dRG) < 1e-3f, "beyond endpoints R-G stays neutral", dRG);
    expect(std::abs(dBG) < 1e-3f, "beyond endpoints B-G stays neutral", dBG);
  }
  // The colour stretch limit never moves a neutral.
  ts.tone.limit = 1.5f;
  for (float grey : {0.85f, 0.45f, 0.18f}) {
    float r = densityToIntensity(fadeDensity(intensityToDensity(grey), 0));
    float g = densityToIntensity(fadeDensity(intensityToDensity(grey), 1));
    float b = densityToIntensity(fadeDensity(intensityToDensity(grey), 2));
    applyDensityUnfade(ts, r, g, b);
    float dRG = intensityToDensity(r) - intensityToDensity(g);
    expect(std::abs(dRG) < 0.035f, "limit keeps neutral", dRG);
  }
  // ... but caps how far a colour is pushed from neutral.
  {
    ToneBalance st = {1, 0.1f, 1.1f, 0.0f, {0, 0, 0, 0, 0}, {0, 0, 0, 0, 0}};
    for (int j = 0; j < 5; ++j) setToneOffsets(st, j, -0.2f * j - 0.02f, 0.0f);
    normalizeTone(st);
    float probe = toneNeutralAt(st, 0, 0.35f) - 0.03f;  // a reddish pixel
    MatchPixel free = applyToneBalance(&st, probe, 0.35f, 0.35f);
    st.limit = 2.0f;
    MatchPixel capped = applyToneBalance(&st, probe, 0.35f, 0.35f);
    expect(std::abs(capped.r - 0.35f) < std::abs(free.r - 0.35f), "limit caps colour stretch",
           capped.r - free.r);
  }
  // Neutral picks land exactly on neutral.
  {
    float pr = densityToIntensity(fadeDensity(intensityToDensity(0.30f), 0) + 0.04f);
    float pg = densityToIntensity(fadeDensity(intensityToDensity(0.30f), 1));
    float pb = densityToIntensity(fadeDensity(intensityToDensity(0.30f), 2) - 0.03f);
    SolverInputs pin = in;
    pin.hasNeutralHint = true;
    pin.neutralHint[0] = pr; pin.neutralHint[1] = pg; pin.neutralHint[2] = pb;
    float qr = densityToIntensity(fadeDensity(intensityToDensity(0.75f), 0) - 0.03f);
    float qg = densityToIntensity(fadeDensity(intensityToDensity(0.75f), 1));
    float qb = densityToIntensity(fadeDensity(intensityToDensity(0.75f), 2) + 0.02f);
    pin.hasPick2 = true;
    pin.pick2[0] = qr; pin.pick2[1] = qg; pin.pick2[2] = qb;
    SolverResult pres = solveOpticalDensity(samples, noise, pin);
    UnfadeSettings ps;
    ps.tone = pres.tone;
    ps.tone.limit = 0.0f;
    ps.guard = 0.0f;
    const float pk[2][3] = {{pr, pg, pb}, {qr, qg, qb}};
    for (auto &p : pk) {
      float r = p[0], g = p[1], b = p[2];
      applyDensityUnfade(ps, r, g, b);
      float dRG = intensityToDensity(r) - intensityToDensity(g);
      float dBG = intensityToDensity(b) - intensityToDensity(g);
      expect(std::abs(dRG) < 0.004f && std::abs(dBG) < 0.004f, "pick lands on neutral",
             std::max(std::abs(dRG), std::abs(dBG)));
    }
  }
  // High-key / sky-majority faded frame (78% bright sky/background + 22%
  // darker subject with scene colours): single-frame analysis must still
  // recover the dye fade instead of collapsing its IQR to the bright plateau,
  // while an unfaded high-key neutral frame must still remain untouched.
  {
    std::vector<Sample> highKeyFaded, highKeyNeutral;
    for (int i = 0; i < 15000; ++i) {
      float r0, g0, b0;
      if (i % 100 < 78) {
        float t = 0.68f + 0.06f * rnd();
        r0 = g0 = b0 = t;
      } else if (i % 5 < 2) {
        float t = 0.07f + 0.55f * rnd();
        r0 = g0 = b0 = t;
      } else {
        const float *c = colours[i % 6];
        float k = 0.15f + 0.60f * rnd();
        r0 = c[0] * k; g0 = c[1] * k; b0 = c[2] * k;
      }
      float fr = densityToIntensity(fadeDensity(intensityToDensity(r0), 0));
      float fg = densityToIntensity(fadeDensity(intensityToDensity(g0), 1));
      float fb = densityToIntensity(fadeDensity(intensityToDensity(b0), 2));
      highKeyFaded.push_back({fr, fg, fb, intensityToDensity(fr),
                              intensityToDensity(fg), intensityToDensity(fb)});
      highKeyNeutral.push_back({r0, g0, b0, intensityToDensity(r0),
                                intensityToDensity(g0), intensityToDensity(b0)});
    }
    SolverInputs hk = in;
    hk.framesSampled = 1;
    hk.toneCurve = true;
    SolverResult fRes = solveOpticalDensity(highKeyFaded, noise, hk);
    expect(fRes.detected && fRes.tone.on, "high-key faded single frame solved", fRes.dyeHealth[0]);
    UnfadeSettings fSet;
    fSet.tone = fRes.tone;
    fSet.tone.limit = 0.0f;
    float mr = densityToIntensity(fadeDensity(intensityToDensity(0.25f), 0));
    float mg = densityToIntensity(fadeDensity(intensityToDensity(0.25f), 1));
    float mb = densityToIntensity(fadeDensity(intensityToDensity(0.25f), 2));
    applyDensityUnfade(fSet, mr, mg, mb);
    expect(std::abs(intensityToDensity(mr) - intensityToDensity(mg)) < 0.05f,
           "high-key faded midtone R-G neutral",
           intensityToDensity(mr) - intensityToDensity(mg));
    SolverResult nRes = solveOpticalDensity(highKeyNeutral, noise, hk);
    expect(!nRes.detected, "high-key balanced frame stays untouched", nRes.detected);
  }

  // Low-key / dark night exterior faded frame (88% dark shadows + 4% bright
  // practical highlights + 8% midtone colours): single-shot analysis must
  // capture the highlight tail in the tone ladder instead of freezing a huge
  // shadow offset above a dark white point (which would crush lights green),
  // while an unfaded dark night frame must remain untouched.
  {
    std::vector<Sample> darkFaded, darkNeutral;
    for (int i = 0; i < 15000; ++i) {
      float r0, g0, b0;
      int m = i % 100;
      if (m < 88) {
        float t = 0.06f + 0.07f * rnd();
        r0 = g0 = b0 = t;
      } else if (m < 92) {
        float t = 0.30f + 0.50f * rnd();
        r0 = g0 = b0 = t;
      } else {
        const float *c = colours[i % 6];
        float k = 0.12f + 0.35f * rnd();
        r0 = c[0] * k; g0 = c[1] * k; b0 = c[2] * k;
      }
      float fr = densityToIntensity(fadeDensity(intensityToDensity(r0), 0));
      float fg = densityToIntensity(fadeDensity(intensityToDensity(g0), 1));
      float fb = densityToIntensity(fadeDensity(intensityToDensity(b0), 2));
      darkFaded.push_back({fr, fg, fb, intensityToDensity(fr),
                           intensityToDensity(fg), intensityToDensity(fb)});
      darkNeutral.push_back({r0, g0, b0, intensityToDensity(r0),
                             intensityToDensity(g0), intensityToDensity(b0)});
    }
    SolverInputs dk = in;
    dk.framesSampled = 1;
    dk.toneCurve = true;
    SolverResult fRes = solveOpticalDensity(darkFaded, noise, dk);
    expect(fRes.detected && fRes.tone.on, "low-key dark faded single frame solved", fRes.dyeHealth[0]);
    expect(fRes.tone.white < 0.35f, "low-key dark tone.white reaches highlights", fRes.tone.white);
    UnfadeSettings fSet;
    fSet.tone = fRes.tone;
    fSet.tone.limit = 0.0f;
    float hr = densityToIntensity(fadeDensity(intensityToDensity(0.65f), 0));
    float hg = densityToIntensity(fadeDensity(intensityToDensity(0.65f), 1));
    float hb = densityToIntensity(fadeDensity(intensityToDensity(0.65f), 2));
    applyDensityUnfade(fSet, hr, hg, hb);
    expect(std::abs(intensityToDensity(hr) - intensityToDensity(hg)) < 0.06f,
           "low-key dark faded highlight R-G neutral",
           intensityToDensity(hr) - intensityToDensity(hg));
    SolverResult nRes = solveOpticalDensity(darkNeutral, noise, dk);
    expect(!nRes.detected, "low-key dark balanced frame stays untouched", nRes.detected);
  }

  // Nested pillarbox + faded film-base letterbox (e.g. a 4:3 archival scan of a
  // scope print inside a 16:9 1920x1080 timeline): gatherFrameSamples must crop
  // both the black pillarboxes and the red-stained letterbox bars so they do
  // not skew the white-point offset or collapse dark shots.
  {
    const int W = 480, H = 270;
    const int pxL = 62, pxR = W - 62;  // 13% black pillarboxes each side
    const int pyT = 42, pyB = H - 42;  // 15.5% faded-red letterbox bars each side
    auto readNested = [&](int x, int y, float rgba[4]) -> bool {
      rgba[3] = 1.0f;
      if (x < pxL || x >= pxR) {
        rgba[0] = rgba[1] = rgba[2] = 0.0f;
        return true;
      }
      if (y < pyT || y >= pyB) {
        // Lifted red-stained film base in the letterbox bars (luma ~0.068).
        rgba[0] = 0.14f; rgba[1] = 0.05f; rgba[2] = 0.04f;
        return true;
      }
      const float u = float(x - pxL) / float(pxR - pxL);
      const float v = float(y - pyT) / float(pyB - pyT);
      float r0, g0, b0;
      if (((x + y) % 5) < 3) {
        float t = 0.08f + 0.72f * (0.5f * u + 0.5f * v);
        r0 = g0 = b0 = t;
      } else {
        const float *c = colours[(x * 7 + y * 13) % 6];
        float k = 0.15f + 0.55f * v;
        r0 = c[0] * k; g0 = c[1] * k; b0 = c[2] * k;
      }
      rgba[0] = densityToIntensity(fadeDensity(intensityToDensity(r0), 0));
      rgba[1] = densityToIntensity(fadeDensity(intensityToDensity(g0), 1));
      rgba[2] = densityToIntensity(fadeDensity(intensityToDensity(b0), 2));
      return true;
    };
    std::vector<Sample> nestedSamples;
    NoiseAccumulator nestedNoise;
    expect(gatherFrameSamples(readNested, 0, 0, W, H, false, 12000, nestedSamples, nestedNoise),
           "nested pillarbox+letterbox gather succeeded", double(nestedSamples.size()));
    int leakedBarPixels = 0;
    for (const auto &s : nestedSamples) {
      if (std::abs(s.r - 0.14f) < 1e-4f && std::abs(s.g - 0.05f) < 1e-4f && std::abs(s.b - 0.04f) < 1e-4f)
        leakedBarPixels++;
    }
    expect(leakedBarPixels == 0, "nested letterbox red-base bar pixels excluded", leakedBarPixels);
    SolverInputs ni = in;
    ni.framesSampled = 1;
    ni.toneCurve = true;
    SolverResult nRes = solveOpticalDensity(nestedSamples, nestedNoise, ni);
    expect(nRes.detected && nRes.tone.on, "nested pillarbox+letterbox solved", nRes.dyeHealth[0]);
    UnfadeSettings nSet;
    nSet.tone = nRes.tone;
    nSet.tone.limit = 0.0f;
    float wr = densityToIntensity(fadeDensity(intensityToDensity(0.65f), 0));
    float wg = densityToIntensity(fadeDensity(intensityToDensity(0.65f), 1));
    float wb = densityToIntensity(fadeDensity(intensityToDensity(0.65f), 2));
    applyDensityUnfade(nSet, wr, wg, wb);
    expect(std::abs(wr - wg) < 0.05f && std::abs(wb - wg) < 0.05f,
           "nested pillarbox+letterbox highlight neutral", std::max(std::abs(wr - wg), std::abs(wb - wg)));
  }

  // Single-channel zero-clipped border/shadow pixels (e.g. cyan overscan
  // soundtrack border with R=0, G=0.05, B=0.07) must be skipped by
  // gatherFrameSamples so they do not spike dR to ~4.0 and trip the
  // red-dominant lighting guard on a balanced high-key scan.
  {
    const int W = 320, H = 200;
    auto readZeroClip = [&](int x, int y, float rgba[4]) -> bool {
      rgba[3] = 1.0f;
      if (x >= W - 26 && x < W - 16) {
        // Dark cyan overscan strip with zero-clipped red channel.
        rgba[0] = 0.0f; rgba[1] = 0.05f; rgba[2] = 0.07f;
        return true;
      }
      float v = 0.55f + 0.30f * float(x) / float(W);
      if (((x + y) % 7) == 0) v = 0.25f;
      rgba[0] = v; rgba[1] = v; rgba[2] = v;
      return true;
    };
    std::vector<Sample> zcSamples;
    NoiseAccumulator zcNoise;
    expect(gatherFrameSamples(readZeroClip, 0, 0, W, H, false, 10000, zcSamples, zcNoise),
           "zero-clip border gather succeeded", double(zcSamples.size()));
    int zeroClipped = 0;
    for (const auto &s : zcSamples)
      if (std::min(s.r, std::min(s.g, s.b)) <= 0.002f) zeroClipped++;
    expect(zeroClipped == 0, "zero-clipped single-channel pixels excluded", zeroClipped);
    SolverInputs zi = in;
    zi.framesSampled = 1;
    zi.toneCurve = true;
    SolverResult zRes = solveOpticalDensity(zcSamples, zcNoise, zi);
    expect(!zRes.detected && zRes.alreadyBalanced,
           "high-key balanced scan with cyan-clipped border stays balanced (not red-dominant error)",
           zRes.alreadyBalanced);
  }

  // Dark night shot where 99.9% of the frame sits darker than dG=0.50 (so
  // ladder[0] sits in the dark midtones) with sparse bright speculars (e.g.
  // headlights/sirens at dG=0.13): toneFromLadder must extrapolate the bright
  // end along the measured dye slope instead of holding a large constant offset
  // that crushes speculars neon green.
  {
    std::vector<Sample> nightSamples;
    for (int i = 0; i < 12000; ++i) {
      float t = 0.07f + 0.23f * rnd();  // dG in [0.52, 1.15]
      float fr = densityToIntensity(fadeDensity(intensityToDensity(t), 0));
      float fg = densityToIntensity(fadeDensity(intensityToDensity(t), 1));
      float fb = densityToIntensity(fadeDensity(intensityToDensity(t), 2));
      nightSamples.push_back({fr, fg, fb, intensityToDensity(fr),
                              intensityToDensity(fg), intensityToDensity(fb)});
    }
    SolverInputs ni = in;
    ni.framesSampled = 1;
    ni.toneCurve = true;
    SolverResult nRes = solveOpticalDensity(nightSamples, noise, ni);
    expect(nRes.detected && nRes.tone.on, "very dark night faded frame solved", nRes.dyeHealth[0]);
    expect(nRes.tone.white <= 0.10f, "very dark night tone.white extended toward specular white",
           nRes.tone.white);
    UnfadeSettings ns;
    ns.tone = nRes.tone;
    ns.tone.limit = 0.0f;
    // Test a sparse bright neutral highlight (0.74) that was absent from the dark sample set.
    float hr = densityToIntensity(fadeDensity(intensityToDensity(0.74f), 0));
    float hg = densityToIntensity(fadeDensity(intensityToDensity(0.74f), 1));
    float hb = densityToIntensity(fadeDensity(intensityToDensity(0.74f), 2));
    applyDensityUnfade(ns, hr, hg, hb);
    expect(std::abs(intensityToDensity(hr) - intensityToDensity(hg)) < 0.09f,
           "very dark night sparse highlight stays neutral (not green-crushed)",
           intensityToDensity(hr) - intensityToDensity(hg));
  }

  // Superimposed white title over a pink-faded print (AMIA 2026 workshop,
  // Obsession trailer frame 1464). The red record bottoms out at its stained
  // base (never clearer than 0.105) while green reaches 0.088 on the title.
  // The bright-end extension must not predict a neutral clearer in red than
  // any pixel reaches, or the near-neutral title turns mint green. Ladder
  // densities follow the frame's measured red/green/blue relationship.
  {
    const int n = 6;
    double lad[n][3];
    const double gs[n] = {0.25, 0.40, 0.55, 0.75, 1.00, 1.15};
    for (int i = 0; i < n; ++i) {
      lad[i][1] = gs[i];
      lad[i][0] = 0.105 + 0.13 * (gs[i] - 0.088) + 1.6 * std::max(0.0, gs[i] - 0.85);
      lad[i][2] = 0.02 + 0.92 * gs[i];
    }
    // Red minus green output density: positive = less red light (green-cyan).
    auto titleRG = [&](const ToneBalance &t) {
      MatchPixel p = applyToneBalance(&t, 0.105f, 0.088f, 0.105f);
      return p.r - p.g;
    };
    const ToneBalance legacy = toneFromLadder(lad, n);
    const double clearestTitle[3] = {0.105, 0.088, 0.105};
    const ToneBalance fixedT = toneFromLadder(lad, n, clearestTitle);
    expect(titleRG(legacy) > 0.03f, "title fixture reproduces the v1.9.0 green title",
           titleRG(legacy));
    expect(std::abs(titleRG(fixedT)) < 0.01f,
           "white title over faded print stays neutral (red floor respected)",
           titleRG(fixedT));
    // Mid-tones keep the measured correction.
    MatchPixel m0 = applyToneBalance(&legacy, float(lad[2][0]), float(lad[2][1]), float(lad[2][2]));
    MatchPixel m1 = applyToneBalance(&fixedT, float(lad[2][0]), float(lad[2][1]), float(lad[2][2]));
    expect(std::abs(m0.r - m1.r) < 0.01f && std::abs(m0.b - m1.b) < 0.01f,
           "title fix leaves mid-tone correction unchanged", m1.r - m0.r);
    // A frame whose red record does get clear somewhere (a bright red object)
    // keeps the full extension.
    const double clearestRed[3] = {0.02, 0.088, 0.09};
    const ToneBalance redT = toneFromLadder(lad, n, clearestRed);
    expect(std::abs(redT.white - legacy.white) < 1e-6f &&
               std::abs(titleRG(redT) - titleRG(legacy)) < 1e-6f,
           "clear red record keeps the night-shot highlight extension",
           titleRG(redT) - titleRG(legacy));
  }

  // Balanced portrait / coloured-wall midtone belly (neutral white sky & dark
  // coat, warm skin tones dominating the midtones, all three dye records
  // healthy): Auto Balance must fail closed rather than bowing midtones cyan.
  {
    std::vector<Sample> portraitSamples;
    for (int i = 0; i < 15000; ++i) {
      int m = i % 100;
      float r0, g0, b0;
      if (m < 18) {
        // Pale cool sky highlights
        float t = 0.68f + 0.14f * rnd();
        r0 = t * 0.96f; g0 = t; b0 = std::min(0.95f, t * 1.04f);
      } else if (m < 38) {
        // Neutral dark hair / jacket
        float t = 0.06f + 0.06f * rnd();
        r0 = t; g0 = t; b0 = t * 1.02f;
      } else {
        // Warm balanced skin midtones (62% of frame)
        float k = 0.22f + 0.35f * rnd();
        r0 = std::min(0.92f, k * 1.42f);
        g0 = k;
        b0 = k * 0.86f;
      }
      portraitSamples.push_back({r0, g0, b0, intensityToDensity(r0),
                                 intensityToDensity(g0), intensityToDensity(b0)});
    }
    SolverInputs pi = in;
    pi.framesSampled = 1;
    pi.toneCurve = true;
    SolverResult pRes = solveOpticalDensity(portraitSamples, noise, pi);
    expect(!pRes.detected && pRes.alreadyBalanced,
           "balanced warm-skin portrait fails closed (no midtone cyan shift)",
           pRes.detected);
  }

  // Odd resolution (721x577), non-finite/negative/super-white inputs, and
  // extreme tone-curve parameter stress must stay finite and never crash.
  {
    const int W = 721, H = 577;
    auto readOdd = [&](int x, int y, float out[4]) -> bool {
      out[3] = 1.0f;
      if (x == 0 && y == 0) { out[0] = std::numeric_limits<float>::quiet_NaN(); out[1] = out[2] = 0.5f; return true; }
      if (x == 1 && y == 0) { out[0] = std::numeric_limits<float>::infinity(); out[1] = out[2] = 0.5f; return true; }
      if (x == 2 && y == 0) { out[0] = -0.25f; out[1] = 2.5f; out[2] = 0.5f; return true; }
      float v = 0.08f + 0.72f * float(x) / float(W);
      out[0] = densityToIntensity(fadeDensity(intensityToDensity(v), 0));
      out[1] = densityToIntensity(fadeDensity(intensityToDensity(v), 1));
      out[2] = densityToIntensity(fadeDensity(intensityToDensity(v), 2));
      return true;
    };
    std::vector<Sample> oddSamples;
    NoiseAccumulator oddNoise;
    expect(gatherFrameSamples(readOdd, 0, 0, W, H, false, 15000, oddSamples, oddNoise),
           "odd resolution 721x577 gather succeeded", double(oddSamples.size()));
    SolverInputs oi = in;
    oi.framesSampled = 1;
    oi.toneCurve = true;
    SolverResult oRes = solveOpticalDensity(oddSamples, oddNoise, oi);
    expect(oRes.detected && oRes.tone.on, "odd resolution faded frame solved", oRes.dyeHealth[0]);
    UnfadeSettings ex;
    ex.strength = 1.0f;
    ex.tone = oRes.tone;
    ex.tone.limit = 0.0f;
    for (int j = 0; j < 5; ++j) {
      ex.tone.warm[j] = (j % 2) ? 100.0f : -100.0f;
      ex.tone.tint[j] = -100.0f;
    }
    normalizeTone(ex.tone);
    const float vals[4][3] = {{-0.2f, -0.1f, 0.0f}, {0.5f, 0.5f, 0.5f}, {2.5f, 3.0f, 1.8f}, {0.0f, 0.0f, 0.0f}};
    for (auto &tv : vals) {
      float r = tv[0], g = tv[1], b = tv[2];
      applyBalance(ex, r, g, b);
      expect(std::isfinite(r) && std::isfinite(g) && std::isfinite(b),
             "extreme tone + negative/super-white stays finite", r);
    }
  }

  // Disagreement is zero for identical solutions and grows with a cast.
  {
    UnfadeSettings a;
    a.tone = tr.tone;
    expect(solutionDisagreement(samples, a, a) < 1e-6f, "self disagreement zero", 0);
    UnfadeSettings b = a;
    for (int j = 0; j < 5; ++j) b.tone.warm[j] += 8.0f;
    expect(solutionDisagreement(samples, a, b) > 2.0f, "cast disagreement", solutionDisagreement(samples, a, b));
  }

  if (failures) return 1;
  std::printf("density solver: white/mid/black neutral, curve monotonic, balanced footage untouched, tone curve, picks, stretch limit: OK\n");
  return 0;
}

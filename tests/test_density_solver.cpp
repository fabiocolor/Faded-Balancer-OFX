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

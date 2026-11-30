// Compiled check of the shared reel memory: file format, store behaviour and
// the odd-one-out peer check that Auto runs against previously saved shots.
#include "FadedBalancerReelMemory.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <thread>

using namespace fbdensity;
using namespace fbreel;

static int failures = 0;
static void expect(bool ok, const char *what, double value) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s (%.4f)\n", what, value);
    failures++;
  }
}

// Same fade model as the solver test; `print` selects a differently faded print.
static float fadeDensity(float d, int c, int print) {
  const float base[2][3] = {{-0.06f, 0.0f, -0.03f}, {0.12f, 0.0f, -0.12f}};
  const float scale[2][3] = {{0.38f, 1.0f, 0.70f}, {0.75f, 1.0f, 0.45f}};
  const float bend[3] = {0.18f, 0.0f, -0.08f};
  float x = d - 0.12f;
  return 0.12f + base[print][c] + scale[print][c] * (x + bend[c] * x * (1.0f - x / 1.6f));
}

// One shot: a neutral ramp plus coloured surfaces, seeded per shot.
static std::vector<Sample> makeShot(unsigned seed, int print, int n = 30000) {
  const float colours[6][3] = {{0.75f, 0.45f, 0.30f}, {0.30f, 0.55f, 0.25f},
                               {0.25f, 0.35f, 0.70f}, {0.80f, 0.70f, 0.35f},
                               {0.55f, 0.25f, 0.45f}, {0.35f, 0.60f, 0.65f}};
  auto rnd = [&]() {
    seed = seed * 1664525u + 1013904223u;
    return (seed >> 8) / 16777216.0f;
  };
  std::vector<Sample> out;
  for (int i = 0; i < n; ++i) {
    float lin[3];
    float t = 0.03f + 0.92f * rnd();
    if (i % 5 < 2) {
      lin[0] = lin[1] = lin[2] = t;
    } else {
      const float *c = colours[(i + seed) % 6];
      float k = 0.25f + 0.75f * rnd();
      for (int ch = 0; ch < 3; ++ch) lin[ch] = c[ch] * k;
    }
    float o[3];
    for (int c = 0; c < 3; ++c)
      o[c] = densityToIntensity(fadeDensity(intensityToDensity(lin[c]), c, print));
    out.push_back(makeSample(o[0], o[1], o[2]));
  }
  return out;
}

static UnfadeSettings settingsOf(const SolverResult &r) {
  UnfadeSettings s;
  s.tone = r.tone;
  s.tone.on = r.detected && r.tone.on ? 1 : 0;
  for (int c = 0; c < 3; ++c) {
    s.base[c] = r.detected && !r.tone.on ? float(r.baseOffset[c]) : 0.0f;
    s.gain[c] = r.detected && !r.tone.on ? float(r.dyeGain[c]) : 1.0f;
    s.gamma[c] = r.detected && !r.tone.on ? float(r.midGamma[c]) : 1.0f;
    s.anchor[c] = r.detected ? float(r.anchorDensity[c]) : 0.15f;
  }
  s.crosstalk = r.detected && !r.tone.on ? float(r.crosstalk) : 0.0f;
  return s;
}

static ShotEntry entryOf(const std::vector<Sample> &s, double clipMin, double tMin) {
  NoiseAccumulator noise;
  return makeEntry(s, noise, 4, clipMin, clipMin + 100.0, tMin, tMin + 72.0);
}

int main() {
  namespace fs = std::filesystem;
  const fs::path dir = fs::temp_directory_path() / "fb_reel_memory_test";
  std::error_code ec;
  fs::remove_all(dir, ec);
  Store &store = Store::instance();
  store.setDirectory(dir.string());

  // Serialize round trip; densities are rebuilt from r, g, b.
  {
    std::vector<ShotEntry> list = {entryOf(makeShot(1, 0, 6000), 0, 10),
                                   entryOf(makeShot(2, 0, 3000), 200, 210)};
    expect(list[0].samples.size() == kSamplesPerShot, "compact sample count",
           double(list[0].samples.size()));
    std::vector<ShotEntry> back;
    expect(deserialize(serialize(list), back), "deserialize", 0);
    expect(back.size() == 2, "roundtrip count", double(back.size()));
    expect(back[1].fingerprint == list[1].fingerprint, "roundtrip fingerprint", 0);
    expect(back[0].samples.size() == list[0].samples.size(), "roundtrip samples", 0);
    expect(std::abs(back[0].samples[7].dG - list[0].samples[7].dG) < 1e-6f, "density rebuilt", 0);
    std::string bad = serialize(list);
    bad.resize(bad.size() - 5);
    expect(!deserialize(bad, back), "truncated file rejected", 0);
    expect(!deserialize("garbage!garbage!", back), "garbage rejected", 0);
  }

  // Corrupt reel file is ignored and replaced on the next save.
  {
    fs::create_directories(dir, ec);
    std::ofstream(dir / reelFileName("Corrupt"), std::ios::binary) << "not a reel file";
    Snapshot s = store.load("Corrupt");
    expect(s.entries.empty(), "corrupt file gives empty reel", double(s.entries.size()));
    expect(s.persisted && !s.note.empty(), "corrupt file noted", 0);
    s = store.add("Corrupt", entryOf(makeShot(3, 0, 2000), 0, 0));
    expect(s.persisted && s.entries.size() == 1, "save after corrupt", double(s.entries.size()));
    std::ifstream in(dir / reelFileName("Corrupt"), std::ios::binary);
    std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::vector<ShotEntry> back;
    expect(deserialize(bytes, back) && back.size() == 1, "file rewritten", 0);
  }

  // Re-balancing the same shot replaces its entry; another shot is added.
  {
    store.add("Replace", entryOf(makeShot(4, 0, 2000), 0, 10));
    Snapshot s = store.add("Replace", entryOf(makeShot(5, 0, 2000), 0, 40));  // same clip, overlap
    expect(s.entries.size() == 1, "same shot replaced", double(s.entries.size()));
    s = store.add("Replace", entryOf(makeShot(6, 0, 2000), 500, 510));  // other clip
    expect(s.entries.size() == 2, "other shot added", double(s.entries.size()));
    expect(reelFileName("Reel 1") != reelFileName("Reel_1"), "reel names never share a file", 0);
  }

  // Resolve reports one frame range for every shot of a timeline and
  // neighbouring shots' analysed frames overlap: different pictures must
  // still be kept as different shots.
  {
    std::vector<Sample> darker;
    for (const Sample &x : makeShot(7, 0, 2000))
      darker.push_back(makeSample(x.r * 0.45f, x.g * 0.45f, x.b * 0.45f));
    store.add("SharedRange", entryOf(makeShot(8, 0, 2000), 0, 10));
    Snapshot s = store.add("SharedRange", entryOf(darker, 0, 40));
    expect(s.entries.size() == 2, "different pictures in one shared range kept apart",
           double(s.entries.size()));
    // Neighbouring shot with similar picture whose window only overlaps at the edge.
    s = store.add("SharedRange", entryOf(makeShot(9, 0, 2000), 0, 70));
    expect(s.entries.size() == 3, "edge-overlapping neighbour kept apart",
           double(s.entries.size()));
  }

  // Cap: oldest shots drop out.
  {
    std::vector<ShotEntry> list;
    for (int i = 0; i < 8; ++i) {
      ShotEntry e = entryOf(makeShot(10 + i, 0, 500), 1000.0 * i, 0);
      e.timestamp = 100 + i;
      addOrReplace(list, e, 5);
    }
    expect(list.size() == 5, "cap", double(list.size()));
    int64_t oldest = list[0].timestamp;
    for (auto &e : list) oldest = std::min(oldest, e.timestamp);
    expect(oldest == 103, "oldest dropped", double(oldest));
  }

  // Peer check: consistent peers from one print.
  SolverInputs inputs;
  inputs.toneCurve = true;
  std::vector<ShotEntry> peers;
  for (int i = 0; i < 6; ++i) peers.push_back(entryOf(makeShot(100 + i * 7, 0), 1000.0 * i, 0));
  {
    // Fewer than 3 other shots: no check.
    std::vector<Sample> shot = makeShot(999, 0);
    std::vector<Sample> work = shot;
    NoiseAccumulator n;
    SolverResult r = solveOpticalDensity(work, n, inputs);
    std::vector<ShotEntry> two(peers.begin(), peers.begin() + 2);
    PeerCheck pc = checkAgainstReel(shot, r, two, inputs, settingsOf);
    expect(!pc.checked && pc.peers == 2, "fewer than 3 peers: no check", double(pc.peers));
    // A consistent shot keeps its own solve.
    expect(r.detected, "consistent shot solves", 0);
    pc = checkAgainstReel(shot, r, peers, inputs, settingsOf);
    expect(pc.checked && !pc.useReel, "consistent shot is not the odd one out", pc.shotDiff);
    expect(pc.blended && pc.blend.detected && pc.blend.tone.on,
           "consistent shot gets the shot + reel blend", 0);
    std::printf("shot status: %s | reel: %s\n", r.statusMessage.c_str(), pc.reel.statusMessage.c_str());
    std::printf("consistent shot: differs %.2f, typical %.2f, limit %.2f\n", pc.shotDiff,
                pc.typical, pc.limit);
  }
  {
    // A shot whose own solve is wrong. Its neutrals carry a strong magenta
    // cast the solver cannot see (no neutrals in the ladder agree), simulated
    // by solving a differently faded print and checking it against the reel.
    std::vector<Sample> shot = makeShot(4242, 0);
    std::vector<Sample> wrongPrint = makeShot(4242, 1);
    std::vector<Sample> work = wrongPrint;
    NoiseAccumulator n;
    SolverResult wrong = solveOpticalDensity(work, n, inputs);
    expect(wrong.detected, "wrong-print shot solves", 0);
    PeerCheck pc = checkAgainstReel(shot, wrong, peers, inputs, settingsOf);
    expect(pc.checked && pc.useReel && pc.shotDiff > pc.limit, "odd one out flips to the reel", pc.shotDiff);
    std::printf("odd shot: differs %.2f, typical %.2f, limit %.2f\n", pc.shotDiff, pc.typical,
                pc.limit);
  }

  // Concurrency smoke: two threads saving to the same reel.
  {
    auto worker = [&](int offset) {
      for (int i = 0; i < 20; ++i)
        store.add("Threads", entryOf(makeShot(offset + i, 0, 600), 10000.0 * (offset + i), 0));
    };
    std::thread a(worker, 0), b(worker, 100);
    a.join();
    b.join();
    Snapshot s = store.load("Threads");
    expect(s.entries.size() == 40, "two threads saved 40 shots", double(s.entries.size()));
    std::ifstream in(dir / reelFileName("Threads"), std::ios::binary);
    std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::vector<ShotEntry> back;
    expect(deserialize(bytes, back) && back.size() == 40, "file holds 40 shots", double(back.size()));
  }

  // Clear removes memory and file.
  expect(store.clear("Threads"), "clear", 0);
  expect(store.load("Threads").entries.empty(), "cleared reel empty", 0);

  fs::remove_all(dir, ec);
  if (failures) {
    std::fprintf(stderr, "reel memory: %d failure(s)\n", failures);
    return 1;
  }
  std::printf("reel memory: file round trip, corrupt file ignored, replace by shot, cap, "
              "peer check, concurrency, clear: OK\n");
  return 0;
}

// Shared reel memory for Auto Balance.
//
// In hosts that apply the effect per shot (Resolve), each plug-in instance
// only sees its own clip, so the "peers on the same reel" check cannot read
// the other shots. Every Balance press therefore saves a compact copy of the
// shot's analysis samples under a user-named reel. Later shots of the same
// reel are checked against the shots saved before them.
//
// The store is process-wide (all instances in one host process share it,
// guarded by a mutex) and is mirrored to one file per reel so it survives
// restarts and is shared between projects:
//   macOS   ~/Library/Application Support/FadedBalancer/reels/
//   Windows %APPDATA%\FadedBalancer\reels\
//   Linux   $XDG_DATA_HOME or ~/.local/share/FadedBalancer/reels/
// Files are written atomically (temporary file, then rename). A missing,
// corrupt or unwritable file never fails an analysis: the store falls back
// to memory and reports that it did.
//
// Host-neutral: no OFX types. The plug-in passes samples, frame ranges and a
// settings builder; the tests drive the same functions.
#ifndef FADED_BALANCER_REEL_MEMORY_H
#define FADED_BALANCER_REEL_MEMORY_H

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "FadedBalancerDensitySolver.h"

namespace fbreel {

using fbdensity::Sample;

constexpr size_t kSamplesPerShot = 4000;  // compact copy kept per shot
constexpr size_t kMaxShotsPerReel = 400;  // oldest shots drop out beyond this
constexpr size_t kMinPeers = 3;           // other shots needed for a check
constexpr size_t kMaxPeerSolves = 6;      // individual peer solves for the median
constexpr size_t kMaxPooledSamples = 160000;

struct ShotEntry {
  uint64_t fingerprint = 0;
  // Host clip frame range and the analysed time span. Together they identify
  // a shot without any hidden per-instance ID: copying a grade to another
  // shot gives a different clip range, re-balancing the same shot overlaps.
  double clipMin = 0.0, clipMax = 0.0, tMin = 0.0, tMax = 0.0;
  uint32_t frames = 1;
  int64_t timestamp = 0;  // seconds since epoch
  float noise[3] = {0.0f, 0.0f, 0.0f};  // mean neighbour difference per channel
  uint32_t noiseCount = 0;
  std::vector<Sample> samples;  // r, g, b stored; densities rebuilt on load
};

inline int64_t nowSeconds() {
  return static_cast<int64_t>(std::chrono::duration_cast<std::chrono::seconds>(
      std::chrono::system_clock::now().time_since_epoch()).count());
}

inline Sample makeSample(float r, float g, float b) {
  Sample s;
  s.r = r; s.g = g; s.b = b;
  s.dR = fbdensity::intensityToDensity(r);
  s.dG = fbdensity::intensityToDensity(g);
  s.dB = fbdensity::intensityToDensity(b);
  return s;
}

inline void fnv(uint64_t &h, const void *data, size_t n) {
  const unsigned char *p = static_cast<const unsigned char *>(data);
  for (size_t i = 0; i < n; ++i) {
    h ^= p[i];
    h *= 1099511628211ull;
  }
}

// Content fingerprint: quantized per-channel density statistics of the
// samples plus the clip range and analysed span.
inline uint64_t fingerprintOf(const std::vector<Sample> &samples, double clipMin,
                              double clipMax, double tMin, double tMax) {
  uint64_t h = 1469598103934665603ull;
  double sum[3] = {0, 0, 0}, sq[3] = {0, 0, 0};
  for (const Sample &s : samples) {
    const double d[3] = {s.dR, s.dG, s.dB};
    for (int c = 0; c < 3; ++c) { sum[c] += d[c]; sq[c] += d[c] * d[c]; }
  }
  const double n = std::max<double>(1.0, static_cast<double>(samples.size()));
  for (int c = 0; c < 3; ++c) {
    const double mean = sum[c] / n;
    const double sd = std::sqrt(std::max(0.0, sq[c] / n - mean * mean));
    const int64_t qm = static_cast<int64_t>(std::llround(mean * 1000.0));
    const int64_t qs = static_cast<int64_t>(std::llround(sd * 1000.0));
    fnv(h, &qm, sizeof qm);
    fnv(h, &qs, sizeof qs);
  }
  const int64_t q[4] = {std::llround(clipMin), std::llround(clipMax),
                        std::llround(tMin), std::llround(tMax)};
  fnv(h, q, sizeof q);
  return h;
}

// Deterministic random subset (xorshift seeded by the fingerprint), so the
// same shot always stores the same samples.
inline std::vector<Sample> compactSamples(const std::vector<Sample> &samples,
                                          size_t n, uint64_t seed) {
  if (samples.size() <= n) return samples;
  std::vector<size_t> idx(samples.size());
  for (size_t i = 0; i < idx.size(); ++i) idx[i] = i;
  uint64_t x = seed ? seed : 88172645463325252ull;
  for (size_t i = 0; i < n; ++i) {
    x ^= x << 13; x ^= x >> 7; x ^= x << 17;
    const size_t j = i + static_cast<size_t>(x % (idx.size() - i));
    std::swap(idx[i], idx[j]);
  }
  std::sort(idx.begin(), idx.begin() + static_cast<std::ptrdiff_t>(n));
  std::vector<Sample> out;
  out.reserve(n);
  for (size_t i = 0; i < n; ++i) out.push_back(samples[idx[i]]);
  return out;
}

inline ShotEntry makeEntry(const std::vector<Sample> &samples,
                           const fbdensity::NoiseAccumulator &noise, int frames,
                           double clipMin, double clipMax, double tMin, double tMax) {
  ShotEntry e;
  e.clipMin = clipMin; e.clipMax = clipMax; e.tMin = tMin; e.tMax = tMax;
  e.frames = static_cast<uint32_t>(std::max(1, frames));
  e.timestamp = nowSeconds();
  e.fingerprint = fingerprintOf(samples, clipMin, clipMax, tMin, tMax);
  if (noise.count > 0) {
    for (int c = 0; c < 3; ++c)
      e.noise[c] = static_cast<float>(noise.sum[c] / static_cast<double>(noise.count));
    e.noiseCount = static_cast<uint32_t>(std::min<size_t>(noise.count, 1u << 30));
  }
  e.samples = compactSamples(samples, kSamplesPerShot, e.fingerprint);
  return e;
}

// Density profile of an entry's stored samples: the 10/25/50/75/90 %
// quantiles of each channel.
inline void densityProfile(const ShotEntry &e, double out[15]) {
  for (int k = 0; k < 15; ++k) out[k] = 0.0;
  if (e.samples.empty()) return;
  std::vector<float> v(e.samples.size());
  const double qs[5] = {0.10, 0.25, 0.50, 0.75, 0.90};
  for (int c = 0; c < 3; ++c) {
    for (size_t i = 0; i < e.samples.size(); ++i)
      v[i] = c == 0 ? e.samples[i].dR : (c == 1 ? e.samples[i].dG : e.samples[i].dB);
    std::sort(v.begin(), v.end());
    for (int k = 0; k < 5; ++k)
      out[c * 5 + k] = v[static_cast<size_t>(qs[k] * static_cast<double>(v.size() - 1))];
  }
}

// Same shot: identical fingerprint, or the same clip range with analysis
// windows centred on each other AND a matching density profile. Hosts such
// as Resolve give every timeline shot the same frame range and the same
// local time, so there the picture itself is what tells shots apart.
inline bool sameShot(const ShotEntry &a, const ShotEntry &b) {
  if (a.fingerprint == b.fingerprint) return true;
  const bool sameClip = std::abs(a.clipMin - b.clipMin) < 0.5 &&
                        std::abs(a.clipMax - b.clipMax) < 0.5;
  const double spanA = std::max(1.0, a.tMax - a.tMin), spanB = std::max(1.0, b.tMax - b.tMin);
  const double midA = 0.5 * (a.tMin + a.tMax), midB = 0.5 * (b.tMin + b.tMax);
  const bool centred = std::abs(midA - midB) <= 0.5 * std::min(spanA, spanB) + 0.5;
  if (!sameClip || !centred) return false;
  double pa[15], pb[15];
  densityProfile(a, pa);
  densityProfile(b, pb);
  for (int k = 0; k < 15; ++k)
    if (std::abs(pa[k] - pb[k]) > 0.045) return false;  // Resolve reel: shots >= 0.083 apart, resampling noise <= ~0.05
  return true;
}

// Re-balancing the same shot replaces its entry; beyond `cap` the oldest
// entries drop out.
inline void addOrReplace(std::vector<ShotEntry> &entries, ShotEntry e,
                         size_t cap = kMaxShotsPerReel) {
  entries.erase(std::remove_if(entries.begin(), entries.end(),
                               [&](const ShotEntry &x) { return sameShot(x, e); }),
                entries.end());
  entries.push_back(std::move(e));
  if (entries.size() > cap) {
    std::stable_sort(entries.begin(), entries.end(),
                     [](const ShotEntry &a, const ShotEntry &b) { return a.timestamp < b.timestamp; });
    entries.erase(entries.begin(),
                  entries.begin() + static_cast<std::ptrdiff_t>(entries.size() - cap));
  }
}

// Union of two lists; for the same shot the newer entry wins.
inline std::vector<ShotEntry> mergeEntries(std::vector<ShotEntry> a,
                                           const std::vector<ShotEntry> &b) {
  for (const ShotEntry &e : b) {
    bool replaced = false;
    for (ShotEntry &x : a) {
      if (sameShot(x, e)) {
        if (e.timestamp > x.timestamp) x = e;
        replaced = true;
        break;
      }
    }
    if (!replaced) a.push_back(e);
  }
  return a;
}

// ---- Binary file format (little-endian) ----
// "FBRM" u32 version(1) u32 count, then per entry:
//   u64 fingerprint, f64 clipMin clipMax tMin tMax, u32 frames, i64 timestamp,
//   f32 noise[3], u32 noiseCount, u32 n, n x (f32 r g b)
constexpr uint32_t kFileVersion = 1;

template <class T> inline void put(std::string &out, T v) {
  char buf[sizeof(T)];
  std::memcpy(buf, &v, sizeof(T));
  out.append(buf, sizeof(T));
}
template <class T> inline bool get(const std::string &in, size_t &pos, T &v) {
  if (pos + sizeof(T) > in.size()) return false;
  std::memcpy(&v, in.data() + pos, sizeof(T));
  pos += sizeof(T);
  return true;
}

inline std::string serialize(const std::vector<ShotEntry> &entries) {
  std::string out("FBRM", 4);
  put<uint32_t>(out, kFileVersion);
  put<uint32_t>(out, static_cast<uint32_t>(entries.size()));
  for (const ShotEntry &e : entries) {
    put(out, e.fingerprint);
    put(out, e.clipMin); put(out, e.clipMax); put(out, e.tMin); put(out, e.tMax);
    put(out, e.frames);
    put(out, e.timestamp);
    for (float v : e.noise) put(out, v);
    put(out, e.noiseCount);
    put<uint32_t>(out, static_cast<uint32_t>(e.samples.size()));
    for (const Sample &s : e.samples) { put(out, s.r); put(out, s.g); put(out, s.b); }
  }
  return out;
}

// Strict: any inconsistency rejects the whole file.
inline bool deserialize(const std::string &in, std::vector<ShotEntry> &entries) {
  entries.clear();
  if (in.size() < 12 || in.compare(0, 4, "FBRM") != 0) return false;
  size_t pos = 4;
  uint32_t version = 0, count = 0;
  if (!get(in, pos, version) || version != kFileVersion) return false;
  if (!get(in, pos, count) || count > 100000) return false;
  std::vector<ShotEntry> out;
  out.reserve(count);
  for (uint32_t i = 0; i < count; ++i) {
    ShotEntry e;
    uint32_t n = 0;
    if (!get(in, pos, e.fingerprint) || !get(in, pos, e.clipMin) ||
        !get(in, pos, e.clipMax) || !get(in, pos, e.tMin) || !get(in, pos, e.tMax) ||
        !get(in, pos, e.frames) || !get(in, pos, e.timestamp) ||
        !get(in, pos, e.noise[0]) || !get(in, pos, e.noise[1]) ||
        !get(in, pos, e.noise[2]) || !get(in, pos, e.noiseCount) || !get(in, pos, n))
      return false;
    if (n > 1000000 || pos + static_cast<size_t>(n) * 12 > in.size()) return false;
    e.samples.reserve(n);
    for (uint32_t k = 0; k < n; ++k) {
      float r, g, b;
      get(in, pos, r); get(in, pos, g); get(in, pos, b);
      if (!std::isfinite(r) || !std::isfinite(g) || !std::isfinite(b)) return false;
      e.samples.push_back(makeSample(r, g, b));
    }
    out.push_back(std::move(e));
  }
  if (pos != in.size()) return false;
  entries = std::move(out);
  return true;
}

// File name: sanitized reel name plus a hash of the full name, so "Reel 1"
// and "Reel_1" never share a file.
inline std::string reelFileName(const std::string &reel) {
  std::string base;
  for (char ch : reel) {
    const unsigned char c = static_cast<unsigned char>(ch);
    base += (std::isalnum(c) || c == '-' || c == '_') ? ch : '_';
    if (base.size() >= 48) break;
  }
  if (base.empty()) base = "reel";
  uint64_t h = 1469598103934665603ull;
  fnv(h, reel.data(), reel.size());
  char hex[17];
  std::snprintf(hex, sizeof hex, "%016llx", static_cast<unsigned long long>(h));
  return base + "-" + std::string(hex, 8) + ".fbreel";
}

// Avoid std::filesystem in the OFX shared library: DaVinci Resolve on Linux
// exports an older ABI std::filesystem::__cxx11::path from libProResRAW.so
// that collides with newer libstdc++ binaries at dynamic link time.
namespace detail {

inline std::string joinPath(const std::string &a, const std::string &b) {
  if (a.empty()) return b;
  if (b.empty()) return a;
#if defined(_WIN32)
  const char sep = '\\';
#else
  const char sep = '/';
#endif
  if (a.back() == '/' || a.back() == '\\') return a + b;
  return a + sep + b;
}

#if defined(_WIN32)
inline std::wstring utf8ToWide(const std::string &s) {
  if (s.empty()) return {};
  const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
  if (n <= 0) return {};
  std::wstring out(size_t(n), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), out.data(), n);
  return out;
}

inline std::string wideToUtf8(const std::wstring &w) {
  if (w.empty()) return {};
  const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
  if (n <= 0) return {};
  std::string out(size_t(n), '\0');
  WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), out.data(), n, nullptr, nullptr);
  return out;
}

inline bool pathExists(const std::string &path) {
  const std::wstring w = utf8ToWide(path);
  return !w.empty() && GetFileAttributesW(w.c_str()) != INVALID_FILE_ATTRIBUTES;
}

inline bool isDirectory(const std::string &path) {
  const std::wstring w = utf8ToWide(path);
  if (w.empty()) return false;
  const DWORD attrs = GetFileAttributesW(w.c_str());
  return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

inline bool createDirectories(const std::string &dir) {
  if (dir.empty()) return false;
  if (isDirectory(dir)) return true;
  std::string cur;
  size_t i = 0;
  if (dir.size() >= 2 && dir[1] == ':') {
    cur = dir.substr(0, 2);
    i = 2;
  }
  while (i < dir.size()) {
    while (i < dir.size() && (dir[i] == '/' || dir[i] == '\\')) {
      cur.push_back('\\');
      ++i;
    }
    const size_t start = i;
    while (i < dir.size() && dir[i] != '/' && dir[i] != '\\') ++i;
    if (i > start) {
      cur.append(dir, start, i - start);
      if (!isDirectory(cur)) {
        const std::wstring w = utf8ToWide(cur);
        if (!CreateDirectoryW(w.c_str(), nullptr)) {
          const DWORD err = GetLastError();
          if (err != ERROR_ALREADY_EXISTS || !isDirectory(cur)) return false;
        }
      }
    }
  }
  return isDirectory(dir);
}

inline bool removeFile(const std::string &path) {
  const std::wstring w = utf8ToWide(path);
  if (w.empty()) return false;
  if (DeleteFileW(w.c_str())) return true;
  const DWORD err = GetLastError();
  return err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND;
}

inline bool renameFile(const std::string &from, const std::string &to) {
  const std::wstring wf = utf8ToWide(from);
  const std::wstring wt = utf8ToWide(to);
  if (wf.empty() || wt.empty()) return false;
  return MoveFileExW(wf.c_str(), wt.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
}

inline bool readAllBytes(const std::string &path, std::string &out) {
  out.clear();
  const std::wstring w = utf8ToWide(path);
  FILE *f = w.empty() ? nullptr : _wfopen(w.c_str(), L"rb");
  if (!f) return false;
  char buf[4096];
  size_t n = 0;
  while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
  const bool ok = (std::ferror(f) == 0);
  std::fclose(f);
  return ok;
}

inline bool writeAllBytes(const std::string &path, const std::string &bytes) {
  const std::wstring w = utf8ToWide(path);
  FILE *f = w.empty() ? nullptr : _wfopen(w.c_str(), L"wb");
  if (!f) return false;
  const bool wrote = bytes.empty() || std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
  const bool flushed = (std::fflush(f) == 0);
  const bool closed = (std::fclose(f) == 0);
  return wrote && flushed && closed;
}
#else
inline bool pathExists(const std::string &path) {
  struct stat st {};
  return !path.empty() && ::stat(path.c_str(), &st) == 0;
}

inline bool isDirectory(const std::string &path) {
  struct stat st {};
  return !path.empty() && ::stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

inline bool createDirectories(const std::string &dir) {
  if (dir.empty()) return false;
  if (isDirectory(dir)) return true;
  std::string cur;
  size_t i = 0;
  while (i < dir.size()) {
    while (i < dir.size() && dir[i] == '/') {
      cur.push_back('/');
      ++i;
    }
    const size_t start = i;
    while (i < dir.size() && dir[i] != '/') ++i;
    if (i > start) {
      cur.append(dir, start, i - start);
      if (!isDirectory(cur)) {
        if (::mkdir(cur.c_str(), 0755) != 0 && (errno != EEXIST || !isDirectory(cur)))
          return false;
      }
    }
  }
  return isDirectory(dir);
}

inline bool removeFile(const std::string &path) {
  if (path.empty()) return false;
  return ::unlink(path.c_str()) == 0 || errno == ENOENT;
}

inline bool renameFile(const std::string &from, const std::string &to) {
  return ::rename(from.c_str(), to.c_str()) == 0;
}

inline bool readAllBytes(const std::string &path, std::string &out) {
  out.clear();
  FILE *f = std::fopen(path.c_str(), "rb");
  if (!f) return false;
  char buf[4096];
  size_t n = 0;
  while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
  const bool ok = (std::ferror(f) == 0);
  std::fclose(f);
  return ok;
}

inline bool writeAllBytes(const std::string &path, const std::string &bytes) {
  FILE *f = std::fopen(path.c_str(), "wb");
  if (!f) return false;
  const bool wrote = bytes.empty() || std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
  const bool flushed = (std::fflush(f) == 0);
  const bool closed = (std::fclose(f) == 0);
  return wrote && flushed && closed;
}
#endif

} // namespace detail

inline std::string defaultReelDirectory() {
#if defined(_WIN32)
  const wchar_t *appdata = _wgetenv(L"APPDATA");
  if (!appdata || !*appdata) return {};
  return detail::joinPath(detail::joinPath(detail::wideToUtf8(appdata), "FadedBalancer"), "reels");
#elif defined(__APPLE__)
  const char *home = std::getenv("HOME");
  if (!home || !*home) return {};
  return detail::joinPath(detail::joinPath(detail::joinPath(home, "Library"), "Application Support"),
                          "FadedBalancer/reels");
#else
  const char *xdg = std::getenv("XDG_DATA_HOME");
  if (xdg && *xdg) return detail::joinPath(detail::joinPath(xdg, "FadedBalancer"), "reels");
  const char *home = std::getenv("HOME");
  if (!home || !*home) return {};
  return detail::joinPath(home, ".local/share/FadedBalancer/reels");
#endif
}

struct Snapshot {
  std::vector<ShotEntry> entries;
  bool persisted = true;  // false: file unreadable/unwritable, memory only
  std::string note;       // why it is memory only
};

class Store {
public:
  static Store &instance() {
    static Store store;
    return store;
  }
  // Tests point the store at a scratch directory.
  void setDirectory(const std::string &dir) {
    std::lock_guard<std::mutex> lock(_mutex);
    _dir = dir;
    _dirSet = true;
    _memory.clear();
  }

  Snapshot load(const std::string &reel) {
    std::lock_guard<std::mutex> lock(_mutex);
    return loadLocked(reel);
  }

  Snapshot add(const std::string &reel, ShotEntry entry) {
    std::lock_guard<std::mutex> lock(_mutex);
    Snapshot snap = loadLocked(reel);
    addOrReplace(snap.entries, std::move(entry));
    _memory[reel] = snap.entries;
    if (snap.persisted) {
      std::string why;
      if (!writeLocked(reel, snap.entries, why)) {
        snap.persisted = false;
        snap.note = why;
      }
    }
    return snap;
  }

  // Clears memory and removes the reel file. Returns false if the file could
  // not be removed.
  bool clear(const std::string &reel) {
    std::lock_guard<std::mutex> lock(_mutex);
    _memory.erase(reel);
    const std::string dir = directoryLocked();
    if (dir.empty()) return true;
    return detail::removeFile(detail::joinPath(dir, reelFileName(reel)));
  }

private:
  std::string directoryLocked() const {
    return _dirSet ? _dir : defaultReelDirectory();
  }

  Snapshot loadLocked(const std::string &reel) {
    Snapshot snap;
    const std::vector<ShotEntry> &mem = _memory[reel];
    const std::string dir = directoryLocked();
    if (dir.empty()) {
      snap.entries = mem;
      snap.persisted = false;
      snap.note = "no user folder for the reel file";
      return snap;
    }
    const std::string file = detail::joinPath(dir, reelFileName(reel));
    if (!detail::pathExists(file)) {
      snap.entries = mem;
      return snap;
    }
    std::string bytes;
    if (!detail::readAllBytes(file, bytes)) {
      snap.entries = mem;
      snap.persisted = false;
      snap.note = "reel file could not be read";
      return snap;
    }
    std::vector<ShotEntry> fromFile;
    if (!deserialize(bytes, fromFile)) {
      // A corrupt file is ignored (and replaced on the next save).
      snap.entries = mem;
      snap.note = "reel file was unreadable and has been ignored";
      return snap;
    }
    snap.entries = mergeEntries(std::move(fromFile), mem);
    return snap;
  }

  bool writeLocked(const std::string &reel, const std::vector<ShotEntry> &entries,
                   std::string &why) {
    const std::string dir = directoryLocked();
    if (dir.empty()) { why = "no user folder for the reel file"; return false; }
    if (!detail::createDirectories(dir)) {
      why = "reel folder could not be created";
      return false;
    }
    const std::string file = detail::joinPath(dir, reelFileName(reel));
    const std::string tmp = file + ".tmp";
    if (!detail::writeAllBytes(tmp, serialize(entries))) {
      why = "reel file could not be written";
      detail::removeFile(tmp);
      return false;
    }
    if (!detail::renameFile(tmp, file)) {
      why = "reel file could not be replaced";
      detail::removeFile(tmp);
      return false;
    }
    return true;
  }

  std::mutex _mutex;
  std::map<std::string, std::vector<ShotEntry>> _memory;
  std::string _dir;
  bool _dirSet = false;
};

// ---- Peer check against the reel ----

inline std::vector<ShotEntry> othersThan(const std::vector<ShotEntry> &entries,
                                         const ShotEntry &self) {
  std::vector<ShotEntry> out;
  for (const ShotEntry &e : entries)
    if (!sameShot(e, self)) out.push_back(e);
  return out;
}

// Pool stored samples of several shots, capped at kMaxPooledSamples with
// an equal share per shot.
inline void poolEntries(const std::vector<ShotEntry> &entries,
                        std::vector<Sample> &samples,
                        fbdensity::NoiseAccumulator &noise, int &frames) {
  samples.clear();
  noise = fbdensity::NoiseAccumulator();
  frames = 0;
  if (entries.empty()) return;
  const size_t share = std::max<size_t>(256, kMaxPooledSamples / entries.size());
  for (const ShotEntry &e : entries) {
    const size_t stride = std::max<size_t>(1, e.samples.size() / share);
    for (size_t i = 0; i < e.samples.size(); i += stride) samples.push_back(e.samples[i]);
    for (int c = 0; c < 3; ++c)
      noise.sum[c] += static_cast<double>(e.noise[c]) * e.noiseCount;
    noise.count += e.noiseCount;
    frames += static_cast<int>(e.frames);
  }
}

struct PeerCheck {
  bool checked = false;   // a reel comparison was made
  bool useReel = false;   // the reel solve should replace the shot's
  size_t peers = 0;       // other shots in the reel
  float shotDiff = 0.0f, typical = 0.0f, limit = 0.0f;
  fbdensity::SolverResult reel;
  std::vector<Sample> reelSamples;
  // Shot and reel solved together at equal weight: the default result when
  // the shot is not the odd one out (fade belongs to the print; the shot adds
  // its own evidence without outweighing the reel).
  bool blended = false;
  fbdensity::SolverResult blend;
  std::string reason;     // when not checked
};

using SettingsOf = std::function<fbdensity::UnfadeSettings(const fbdensity::SolverResult &)>;

// Solve the reel from the other shots, solve the shot together with the reel
// at equal weight (the default result), and decide whether this shot is the
// odd one out: it differs from the reel by more than max(15, 3 x the median
// difference of up to six peer shots solved on their own), measured as the
// largest per-band median CIELAB a*b* difference. A shot that cannot be
// solved also takes the reel. Neutral picks are shot-specific and are not
// used for the reel or peer solves.
inline PeerCheck checkAgainstReel(const std::vector<Sample> &shotSamples,
                                  const fbdensity::SolverResult &shot,
                                  const std::vector<ShotEntry> &others,
                                  fbdensity::SolverInputs inputs,
                                  const SettingsOf &settingsOf) {
  PeerCheck pc;
  pc.peers = others.size();
  if (others.size() < kMinPeers) {
    pc.reason = "peer check needs " + std::to_string(kMinPeers);
    return pc;
  }
  inputs.hasNeutralHint = false;
  inputs.hasPick2 = false;
  fbdensity::NoiseAccumulator noise;
  int frames = 0;
  poolEntries(others, pc.reelSamples, noise, frames);
  fbdensity::SolverInputs in = inputs;
  in.framesSampled = std::max(2, frames);
  std::vector<Sample> work = pc.reelSamples;
  pc.reel = fbdensity::solveOpticalDensity(work, noise, in);
  if (!pc.reel.detected) {
    pc.reason = "the reel could not be solved";
    return pc;
  }
  pc.checked = true;
  const fbdensity::UnfadeSettings reelSet = settingsOf(pc.reel);
  if (!shot.detected && !shot.alreadyBalanced) {
    pc.useReel = true;
    return pc;
  }
  pc.shotDiff = fbdensity::solutionDisagreement(shotSamples, settingsOf(shot), reelSet);
  std::vector<float> diffs;
  const size_t n = std::min(kMaxPeerSolves, others.size());
  for (size_t k = 0; k < n; ++k) {
    const ShotEntry &e = others[(k * others.size()) / n];
    if (e.samples.size() < 256) continue;
    std::vector<Sample> copy = e.samples;
    fbdensity::NoiseAccumulator pn;
    for (int c = 0; c < 3; ++c) pn.sum[c] = static_cast<double>(e.noise[c]) * e.noiseCount;
    pn.count = e.noiseCount;
    fbdensity::SolverInputs pin = inputs;
    pin.framesSampled = static_cast<int>(e.frames);
    fbdensity::SolverResult r = fbdensity::solveOpticalDensity(copy, pn, pin);
    if (r.detected) diffs.push_back(fbdensity::solutionDisagreement(e.samples, settingsOf(r), reelSet));
  }
  if (!diffs.empty()) pc.typical = fbdensity::quantileOf(diffs, 0.5);
  pc.limit = std::max(15.0f, 3.0f * pc.typical);
  pc.useReel = pc.shotDiff > pc.limit;
  if (!pc.useReel && shotSamples.size() >= 256) {
    // Equal weight: repeat (or thin) the shot's samples to match the reel's.
    std::vector<Sample> pooled = pc.reelSamples;
    const size_t target = std::max<size_t>(pc.reelSamples.size(), 256);
    pooled.reserve(pooled.size() + target);
    for (size_t i = 0; i < target; ++i)
      pooled.push_back(shotSamples[(i * shotSamples.size()) / target]);
    fbdensity::SolverInputs bin = inputs;
    bin.framesSampled = std::max(2, frames + 1);
    std::vector<Sample> bwork = pooled;
    fbdensity::NoiseAccumulator bnoise = noise;
    pc.blend = fbdensity::solveOpticalDensity(bwork, bnoise, bin);
    pc.blended = pc.blend.detected;
  }
  return pc;
}

}  // namespace fbreel

#endif

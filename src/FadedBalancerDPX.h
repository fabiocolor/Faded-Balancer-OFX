// Faded Balancer Pro CLI - high-throughput native DPX (SMPTE 268M) & OpenEXR I/O.
// Preserves original DPX headers, bit depth (8/10/12/16-bit), packing, line padding,
// trailing data, and endianness on write; supports direct raw DPX buffers for GPU
// offload and sparse analysis sampling; preserves full float32/half precision and
// unbounded values (negatives and super-whites) on OpenEXR without clipping.
#ifndef FADED_BALANCER_DPX_H
#define FADED_BALANCER_DPX_H

#include "FadedBalancerFS.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#ifdef _MSC_VER
#include <stdlib.h>
#endif

#ifdef FB_CLI_WITH_OPENEXR
#include <ImfChannelList.h>
#include <ImfCompression.h>
#include <ImfFrameBuffer.h>
#include <ImfHeader.h>
#include <ImfInputFile.h>
#include <ImfOutputFile.h>
#include <ImfPixelType.h>
#include <ImfThreading.h>
#include <ImathBox.h>
#include <half.h>
#endif

namespace fbio {

enum class Format { Unknown, DPX, EXR };

struct DpxMeta {
  bool bigEndian = true;
  uint32_t dataOffset = 2048;
  uint8_t descriptor = 50;   // 50=RGB, 51=RGBA
  uint8_t bitDepth = 10;     // 8, 10, 12, 16
  uint16_t packing = 1;      // 0=packed, 1=Method A (MSB), 2=Method B (LSB)
  uint16_t encoding = 0;     // 0=uncompressed
  uint32_t eolPadding = 0;
  std::vector<uint8_t> rawHeader;
  std::vector<uint8_t> trailing;
};

struct ExrMeta {
  bool isFloat = true;       // true=FLOAT, false=HALF
  int compression = 3;       // 0=none, 1=rle, 2=zips, 3=zip, 4=piz
  int dataWindow[4] = {0, 0, 0, 0};     // xMin, yMin, xMax, yMax
  int displayWindow[4] = {0, 0, 0, 0};
  float pixelAspectRatio = 1.0f;
#ifdef FB_CLI_WITH_OPENEXR
  bool hasSourceHeader = false;
  Imf::Header sourceHeader;
#endif
};

struct QuantStats {
  uint64_t clippedLow = 0;
  uint64_t clippedHigh = 0;
};

struct Image {
  int width = 0;
  int height = 0;
  int channels = 3;  // 3 or 4
  Format format = Format::Unknown;
  DpxMeta dpx;
  ExrMeta exr;
  // Interleaved RGBA float32 (length = width * height * 4), alpha=1 if 3ch.
  std::vector<float> rgba;
};

// Raw DPX container: holds the entire file bytes + parsed metadata without
// decoding pixels to float32. Enables near-zero-cost sparse analysis sampling
// and direct GPU 10-bit DPX upload/download.
struct DpxRawFrame {
  int width = 0;
  int height = 0;
  int channels = 3;
  size_t lineBytes = 0;
  DpxMeta meta;
  std::vector<uint8_t> fileBytes;  // complete file; pixels start at meta.dataOffset
};

inline uint16_t bswap16(uint16_t v) {
#if defined(_MSC_VER)
  return _byteswap_ushort(v);
#elif defined(__GNUC__) || defined(__clang__)
  return __builtin_bswap16(v);
#else
  return static_cast<uint16_t>((v >> 8) | (v << 8));
#endif
}

inline uint32_t bswap32(uint32_t v) {
#if defined(_MSC_VER)
  return _byteswap_ulong(v);
#elif defined(__GNUC__) || defined(__clang__)
  return __builtin_bswap32(v);
#else
  return ((v & 0x000000FFu) << 24) | ((v & 0x0000FF00u) << 8) |
         ((v & 0x00FF0000u) >> 8) | ((v & 0xFF000000u) >> 24);
#endif
}

inline bool hostIsLittleEndian() {
  const uint16_t x = 1;
  return *reinterpret_cast<const uint8_t *>(&x) == 1;
}

inline uint16_t readU16(const uint8_t *p, bool be) {
  uint16_t v;
  std::memcpy(&v, p, 2);
  return (be == hostIsLittleEndian()) ? bswap16(v) : v;
}

inline uint32_t readU32(const uint8_t *p, bool be) {
  uint32_t v;
  std::memcpy(&v, p, 4);
  return (be == hostIsLittleEndian()) ? bswap32(v) : v;
}

inline void writeU16(uint8_t *p, uint16_t v, bool be) {
  if (be == hostIsLittleEndian()) v = bswap16(v);
  std::memcpy(p, &v, 2);
}

inline void writeU32(uint8_t *p, uint32_t v, bool be) {
  if (be == hostIsLittleEndian()) v = bswap32(v);
  std::memcpy(p, &v, 4);
}

inline std::string lowerExt(const std::string &path) {
  auto sep = path.find_last_of("/\\");
  size_t baseStart = (sep == std::string::npos) ? 0 : sep + 1;
  auto pos = path.rfind('.');
  if (pos == std::string::npos || pos <= baseStart) return "";
  std::string ext = path.substr(pos);
  for (char &c : ext) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  return ext;
}

inline std::string makeTempPath(const std::string &path) {
  static std::atomic<uint64_t> seq{0};
  const uint64_t id = seq.fetch_add(1, std::memory_order_relaxed);
  const std::string dir = fbfs::parentPath(path);
  const std::string name = fbfs::filename(path);
  const std::string tmpName =
      "." + name + ".fb-partial-" + std::to_string(fbfs::currentPid()) + "-" + std::to_string(id);
  return dir.empty() ? tmpName : fbfs::joinPath(dir, tmpName);
}

inline bool writeFileAtomic(const std::string &path, const void *buf1, size_t len1,
                            const void *buf2, size_t len2, const void *buf3, size_t len3,
                            std::string &err) {
  const std::string tmp = makeTempPath(path);
  FILE *f = std::fopen(tmp.c_str(), "wb");
  if (!f) {
    err = "Cannot open file for writing: " + path;
    return false;
  }
  bool ok = true;
  if (ok && buf1 && len1 > 0) ok = (std::fwrite(buf1, 1, len1, f) == len1);
  if (ok && buf2 && len2 > 0) ok = (std::fwrite(buf2, 1, len2, f) == len2);
  if (ok && buf3 && len3 > 0) ok = (std::fwrite(buf3, 1, len3, f) == len3);
  const bool closed = (std::fclose(f) == 0);
  if (!ok || !closed) {
    std::remove(tmp.c_str());
    err = "Error writing file: " + path;
    return false;
  }
  if (!fbfs::atomicRename(tmp, path, err)) {
    std::remove(tmp.c_str());
    return false;
  }
  return true;
}

inline size_t dpxLineDataBytes(uint8_t bitDepth, uint16_t packing, size_t samplesPerLine) {
  switch (bitDepth) {
    case 8: return packing == 0 ? samplesPerLine : ((samplesPerLine + 3) / 4) * 4;
    case 10: return ((samplesPerLine + 2) / 3) * 4;
    case 12: return packing == 0 ? ((samplesPerLine * 12 + 31) / 32) * 4
                                 : ((samplesPerLine * 2 + 3) / 4) * 4;
    case 16: return packing == 0 ? samplesPerLine * 2 : ((samplesPerLine * 2 + 3) / 4) * 4;
    default: return 0;
  }
}

inline bool readAllBytes(const std::string &path, std::vector<uint8_t> &buf, std::string &err) {
  FILE *f = std::fopen(path.c_str(), "rb");
  if (!f) {
    err = "Cannot open file: " + path;
    return false;
  }
  if (std::fseek(f, 0, SEEK_END) != 0) {
    std::fclose(f);
    err = "Cannot seek file: " + path;
    return false;
  }
  long sz = std::ftell(f);
  if (sz < 0) {
    std::fclose(f);
    err = "Cannot determine size of file: " + path;
    return false;
  }
  std::rewind(f);
  buf.resize(static_cast<size_t>(sz));
  size_t got = (sz > 0) ? std::fread(buf.data(), 1, static_cast<size_t>(sz), f) : 0;
  std::fclose(f);
  if (got != static_cast<size_t>(sz)) {
    err = "Failed reading file: " + path;
    return false;
  }
  return true;
}

inline bool readDPXRaw(const std::string &path, DpxRawFrame &raw, std::string &err) {
  if (!readAllBytes(path, raw.fileBytes, err)) return false;
  const auto &buf = raw.fileBytes;
  if (buf.size() < 1664) {
    err = "DPX file too small: " + path;
    return false;
  }

  bool be = false;
  if (buf[0] == 'S' && buf[1] == 'D' && buf[2] == 'P' && buf[3] == 'X') {
    be = true;
  } else if (buf[0] == 'X' && buf[1] == 'P' && buf[2] == 'D' && buf[3] == 'S') {
    be = false;
  } else {
    err = "Invalid DPX magic in: " + path;
    return false;
  }

  uint32_t offset = readU32(buf.data() + 4, be);
  uint32_t width = readU32(buf.data() + 772, be);
  uint32_t height = readU32(buf.data() + 776, be);
  uint8_t descriptor = buf[800];
  uint8_t bitDepth = buf[803];
  uint16_t packing = readU16(buf.data() + 804, be);
  uint16_t encoding = readU16(buf.data() + 806, be);
  uint32_t elemOffset = readU32(buf.data() + 808, be);
  uint32_t eolPadding = readU32(buf.data() + 812, be);
  if (eolPadding == 0xFFFFFFFFu) eolPadding = 0;
  uint32_t dataOffset = (elemOffset >= 1664 && elemOffset < buf.size()) ? elemOffset : offset;

  if (encoding != 0) {
    err = "Compressed DPX (RLE) is not supported: " + path;
    return false;
  }
  if (descriptor != 50 && descriptor != 51) {
    err = "Unsupported DPX descriptor (need RGB=50 or RGBA=51, got " +
          std::to_string(descriptor) + "): " + path;
    return false;
  }
  if (width == 0 || height == 0 || width > 65536 || height > 65536) {
    err = "Invalid DPX dimensions in: " + path;
    return false;
  }
  if (bitDepth != 8 && bitDepth != 10 && bitDepth != 12 && bitDepth != 16) {
    err = "Unsupported DPX bitDepth (" + std::to_string(bitDepth) + "): " + path;
    return false;
  }
  if ((bitDepth == 10 || bitDepth == 12) && packing != 1 && packing != 2) {
    err = "Unsupported DPX bitDepth/packing (" + std::to_string(bitDepth) + "/" +
          std::to_string(packing) + "): " + path;
    return false;
  }
  const int ch = (descriptor == 51) ? 4 : 3;
  const size_t samplesPerLine = static_cast<size_t>(width) * static_cast<size_t>(ch);
  const size_t lineBytes = dpxLineDataBytes(bitDepth, packing, samplesPerLine) + eolPadding;
  const size_t needed = static_cast<size_t>(dataOffset) + lineBytes * static_cast<size_t>(height);
  if (dataOffset >= buf.size() || needed > buf.size()) {
    err = "Truncated DPX pixel data: " + path;
    return false;
  }

  raw.width = static_cast<int>(width);
  raw.height = static_cast<int>(height);
  raw.channels = ch;
  raw.lineBytes = lineBytes;
  raw.meta.bigEndian = be;
  raw.meta.dataOffset = dataOffset;
  raw.meta.descriptor = descriptor;
  raw.meta.bitDepth = bitDepth;
  raw.meta.packing = packing;
  raw.meta.encoding = encoding;
  raw.meta.eolPadding = eolPadding;
  return true;
}

// Fast single-pixel random access on a raw DPX buffer (used by sparse analysis
// so 4K analyze skips unpacking 8.85M pixels per frame).
inline bool sampleDPXRawPixel(const DpxRawFrame &raw, int x, int y, float px[4]) {
  if (x < 0 || y < 0 || x >= raw.width || y >= raw.height) return false;
  const uint8_t *row = raw.fileBytes.data() + raw.meta.dataOffset + static_cast<size_t>(y) * raw.lineBytes;
  const bool be = raw.meta.bigEndian;
  const int ch = raw.channels;
  const uint8_t bd = raw.meta.bitDepth;
  const uint16_t pack = raw.meta.packing;
  if (bd == 10 && ch == 3) {
    const float inv = 1.0f / 1023.0f;
    const uint32_t w = readU32(row + static_cast<size_t>(x) * 4, be);
    if (pack == 1) {
      px[0] = ((w >> 22) & 0x3FFu) * inv;
      px[1] = ((w >> 12) & 0x3FFu) * inv;
      px[2] = ((w >> 2) & 0x3FFu) * inv;
    } else {
      px[0] = (w & 0x3FFu) * inv;
      px[1] = ((w >> 10) & 0x3FFu) * inv;
      px[2] = ((w >> 20) & 0x3FFu) * inv;
    }
    px[3] = 1.0f;
    return true;
  }
  if (bd == 10 && ch == 4) {
    const float inv = 1.0f / 1023.0f;
    const size_t base = static_cast<size_t>(x) * 4;
    for (int c = 0; c < 4; ++c) {
      const size_t s = base + static_cast<size_t>(c);
      const uint32_t w = readU32(row + (s / 3) * 4, be);
      const int k = static_cast<int>(s % 3);
      uint32_t v = (pack == 1) ? ((w >> (22 - 10 * k)) & 0x3FFu)
                               : ((w >> (10 * k)) & 0x3FFu);
      px[c] = v * inv;
    }
    return true;
  }
  if (bd == 8) {
    const float inv = 1.0f / 255.0f;
    const uint8_t *p = row + static_cast<size_t>(x) * static_cast<size_t>(ch);
    px[0] = p[0] * inv;
    px[1] = p[1] * inv;
    px[2] = p[2] * inv;
    px[3] = (ch == 4) ? p[3] * inv : 1.0f;
    return true;
  }
  if (bd == 16) {
    const float inv = 1.0f / 65535.0f;
    const uint8_t *p = row + static_cast<size_t>(x) * static_cast<size_t>(ch) * 2;
    px[0] = readU16(p + 0, be) * inv;
    px[1] = readU16(p + 2, be) * inv;
    px[2] = readU16(p + 4, be) * inv;
    px[3] = (ch == 4) ? readU16(p + 6, be) * inv : 1.0f;
    return true;
  }
  if (bd == 12) {
    const float inv = 1.0f / 4095.0f;
    const uint8_t *p = row + static_cast<size_t>(x) * static_cast<size_t>(ch) * 2;
    auto u12 = [&](const uint8_t *q) {
      uint16_t w = readU16(q, be);
      return ((pack == 1) ? (w >> 4) : (w & 0x0FFFu)) * inv;
    };
    px[0] = u12(p + 0);
    px[1] = u12(p + 2);
    px[2] = u12(p + 4);
    px[3] = (ch == 4) ? u12(p + 6) : 1.0f;
    return true;
  }
  return false;
}

inline bool decodeDPXRawToImage(const DpxRawFrame &raw, Image &out, std::string &err) {
  out.width = raw.width;
  out.height = raw.height;
  out.channels = raw.channels;
  out.format = Format::DPX;
  out.dpx = raw.meta;
  out.dpx.rawHeader.assign(raw.fileBytes.begin(), raw.fileBytes.begin() + raw.meta.dataOffset);
  const size_t dataEnd =
      static_cast<size_t>(raw.meta.dataOffset) + raw.lineBytes * static_cast<size_t>(raw.height);
  if (dataEnd < raw.fileBytes.size()) {
    out.dpx.trailing.assign(raw.fileBytes.begin() + static_cast<std::ptrdiff_t>(dataEnd),
                            raw.fileBytes.end());
  } else {
    out.dpx.trailing.clear();
  }

  const size_t nPix = static_cast<size_t>(raw.width) * static_cast<size_t>(raw.height);
  out.rgba.resize(nPix * 4);
  float *dstBase = out.rgba.data();
  const uint8_t *srcBase = raw.fileBytes.data() + raw.meta.dataOffset;
  const bool be = raw.meta.bigEndian;
  const bool needSwap = (be == hostIsLittleEndian());
  const int ch = raw.channels;
  const uint8_t bd = raw.meta.bitDepth;
  const uint16_t pack = raw.meta.packing;
  const int W = raw.width;
  const int H = raw.height;

  if (bd == 10 && ch == 3) {
    const float inv = 1.0f / 1023.0f;
    for (int y = 0; y < H; ++y) {
      const uint32_t *rowW = reinterpret_cast<const uint32_t *>(srcBase + static_cast<size_t>(y) * raw.lineBytes);
      float *dst = dstBase + static_cast<size_t>(y) * static_cast<size_t>(W) * 4;
      if (pack == 1) {
        if (needSwap) {
          for (int x = 0; x < W; ++x) {
            uint32_t w;
            std::memcpy(&w, rowW + x, 4);
            w = bswap32(w);
            dst[x * 4 + 0] = ((w >> 22) & 0x3FFu) * inv;
            dst[x * 4 + 1] = ((w >> 12) & 0x3FFu) * inv;
            dst[x * 4 + 2] = ((w >> 2) & 0x3FFu) * inv;
            dst[x * 4 + 3] = 1.0f;
          }
        } else {
          for (int x = 0; x < W; ++x) {
            uint32_t w;
            std::memcpy(&w, rowW + x, 4);
            dst[x * 4 + 0] = ((w >> 22) & 0x3FFu) * inv;
            dst[x * 4 + 1] = ((w >> 12) & 0x3FFu) * inv;
            dst[x * 4 + 2] = ((w >> 2) & 0x3FFu) * inv;
            dst[x * 4 + 3] = 1.0f;
          }
        }
      } else {
        if (needSwap) {
          for (int x = 0; x < W; ++x) {
            uint32_t w;
            std::memcpy(&w, rowW + x, 4);
            w = bswap32(w);
            dst[x * 4 + 0] = (w & 0x3FFu) * inv;
            dst[x * 4 + 1] = ((w >> 10) & 0x3FFu) * inv;
            dst[x * 4 + 2] = ((w >> 20) & 0x3FFu) * inv;
            dst[x * 4 + 3] = 1.0f;
          }
        } else {
          for (int x = 0; x < W; ++x) {
            uint32_t w;
            std::memcpy(&w, rowW + x, 4);
            dst[x * 4 + 0] = (w & 0x3FFu) * inv;
            dst[x * 4 + 1] = ((w >> 10) & 0x3FFu) * inv;
            dst[x * 4 + 2] = ((w >> 20) & 0x3FFu) * inv;
            dst[x * 4 + 3] = 1.0f;
          }
        }
      }
    }
    return true;
  }

  if (bd == 10 && ch == 4) {
    const float inv = 1.0f / 1023.0f;
    const size_t samplesPerLine = static_cast<size_t>(W) * 4;
    for (int y = 0; y < H; ++y) {
      const uint8_t *row = srcBase + static_cast<size_t>(y) * raw.lineBytes;
      float *dst = dstBase + static_cast<size_t>(y) * samplesPerLine;
      const size_t words = (samplesPerLine + 2) / 3;
      size_t s = 0;
      for (size_t wi = 0; wi < words; ++wi) {
        const uint32_t w = readU32(row + wi * 4, be);
        if (pack == 1) {
          if (s < samplesPerLine) dst[s++] = ((w >> 22) & 0x3FFu) * inv;
          if (s < samplesPerLine) dst[s++] = ((w >> 12) & 0x3FFu) * inv;
          if (s < samplesPerLine) dst[s++] = ((w >> 2) & 0x3FFu) * inv;
        } else {
          if (s < samplesPerLine) dst[s++] = (w & 0x3FFu) * inv;
          if (s < samplesPerLine) dst[s++] = ((w >> 10) & 0x3FFu) * inv;
          if (s < samplesPerLine) dst[s++] = ((w >> 20) & 0x3FFu) * inv;
        }
      }
    }
    return true;
  }

  if (bd == 8) {
    const float inv = 1.0f / 255.0f;
    for (int y = 0; y < H; ++y) {
      const uint8_t *row = srcBase + static_cast<size_t>(y) * raw.lineBytes;
      float *dst = dstBase + static_cast<size_t>(y) * static_cast<size_t>(W) * 4;
      if (ch == 3) {
        for (int x = 0; x < W; ++x) {
          dst[x * 4 + 0] = row[x * 3 + 0] * inv;
          dst[x * 4 + 1] = row[x * 3 + 1] * inv;
          dst[x * 4 + 2] = row[x * 3 + 2] * inv;
          dst[x * 4 + 3] = 1.0f;
        }
      } else {
        for (int x = 0; x < W; ++x) {
          dst[x * 4 + 0] = row[x * 4 + 0] * inv;
          dst[x * 4 + 1] = row[x * 4 + 1] * inv;
          dst[x * 4 + 2] = row[x * 4 + 2] * inv;
          dst[x * 4 + 3] = row[x * 4 + 3] * inv;
        }
      }
    }
    return true;
  }

  if (bd == 16) {
    const float inv = 1.0f / 65535.0f;
    for (int y = 0; y < H; ++y) {
      const uint8_t *row = srcBase + static_cast<size_t>(y) * raw.lineBytes;
      float *dst = dstBase + static_cast<size_t>(y) * static_cast<size_t>(W) * 4;
      if (ch == 3) {
        for (int x = 0; x < W; ++x) {
          const uint8_t *p = row + static_cast<size_t>(x) * 6;
          dst[x * 4 + 0] = readU16(p + 0, be) * inv;
          dst[x * 4 + 1] = readU16(p + 2, be) * inv;
          dst[x * 4 + 2] = readU16(p + 4, be) * inv;
          dst[x * 4 + 3] = 1.0f;
        }
      } else {
        for (int x = 0; x < W; ++x) {
          const uint8_t *p = row + static_cast<size_t>(x) * 8;
          dst[x * 4 + 0] = readU16(p + 0, be) * inv;
          dst[x * 4 + 1] = readU16(p + 2, be) * inv;
          dst[x * 4 + 2] = readU16(p + 4, be) * inv;
          dst[x * 4 + 3] = readU16(p + 6, be) * inv;
        }
      }
    }
    return true;
  }

  if (bd == 12) {
    const float inv = 1.0f / 4095.0f;
    for (int y = 0; y < H; ++y) {
      const uint8_t *row = srcBase + static_cast<size_t>(y) * raw.lineBytes;
      float *dst = dstBase + static_cast<size_t>(y) * static_cast<size_t>(W) * 4;
      for (int x = 0; x < W; ++x) {
        const uint8_t *p = row + static_cast<size_t>(x) * static_cast<size_t>(ch) * 2;
        uint16_t w0 = readU16(p + 0, be);
        uint16_t w1 = readU16(p + 2, be);
        uint16_t w2 = readU16(p + 4, be);
        if (pack == 1) {
          dst[x * 4 + 0] = (w0 >> 4) * inv;
          dst[x * 4 + 1] = (w1 >> 4) * inv;
          dst[x * 4 + 2] = (w2 >> 4) * inv;
          dst[x * 4 + 3] = (ch == 4) ? (readU16(p + 6, be) >> 4) * inv : 1.0f;
        } else {
          dst[x * 4 + 0] = (w0 & 0x0FFFu) * inv;
          dst[x * 4 + 1] = (w1 & 0x0FFFu) * inv;
          dst[x * 4 + 2] = (w2 & 0x0FFFu) * inv;
          dst[x * 4 + 3] = (ch == 4) ? (readU16(p + 6, be) & 0x0FFFu) * inv : 1.0f;
        }
      }
    }
    return true;
  }

  err = "Unsupported DPX format during decode";
  return false;
}

inline bool readDPX(const std::string &path, Image &out, std::string &err) {
  DpxRawFrame raw;
  if (!readDPXRaw(path, raw, err)) return false;
  return decodeDPXRawToImage(raw, out, err);
}

inline uint32_t quantClampFast(float v, float maxValF, uint32_t maxVal, QuantStats *qs = nullptr) {
  if (!std::isfinite(v)) return 0u;
  if (v < 0.0f) {
    if (qs) ++qs->clippedLow;
    return 0u;
  }
  if (v > 1.0f) {
    if (qs) ++qs->clippedHigh;
    return maxVal;
  }
  return static_cast<uint32_t>(v * maxValF + 0.5f);
}

inline std::vector<uint8_t> makeFreshDpxHeader(int width, int height, int channels,
                                               uint8_t bitDepth, uint16_t packing, bool be) {
  std::vector<uint8_t> h(2048, 0);
  h[0] = be ? 'S' : 'X';
  h[1] = be ? 'D' : 'P';
  h[2] = be ? 'P' : 'D';
  h[3] = be ? 'X' : 'S';
  writeU32(h.data() + 4, 2048, be);
  std::memcpy(h.data() + 8, "V2.0", 4);
  writeU32(h.data() + 24, 1664, be);
  writeU32(h.data() + 28, 384, be);
  writeU32(h.data() + 32, 0, be);
  std::snprintf(reinterpret_cast<char *>(h.data() + 160), 100, "Faded Balancer Pro CLI");
  writeU32(h.data() + 660, 0xFFFFFFFFu, be);
  writeU16(h.data() + 768, 0, be);
  writeU16(h.data() + 770, 1, be);
  writeU32(h.data() + 772, static_cast<uint32_t>(width), be);
  writeU32(h.data() + 776, static_cast<uint32_t>(height), be);
  uint8_t *e = h.data() + 780;
  writeU32(e + 0, 0, be);
  writeU32(e + 4, 0, be);
  writeU32(e + 12, (1u << bitDepth) - 1u, be);
  e[20] = static_cast<uint8_t>(channels == 4 ? 51 : 50);
  e[21] = 2;
  e[22] = 2;
  e[23] = bitDepth;
  writeU16(e + 24, packing, be);
  writeU16(e + 26, 0, be);
  writeU32(e + 28, 2048, be);
  writeU32(e + 32, 0, be);
  writeU32(e + 36, 0, be);
  for (int k = 1; k < 8; ++k) std::memset(h.data() + 780 + 72 * k, 0xFF, 72);
  return h;
}

inline bool writeDPX(const std::string &path, const Image &img, std::string &err,
                     int overrideBitDepth = 0, QuantStats *qs = nullptr) {
  const bool be = (img.format == Format::DPX) ? img.dpx.bigEndian : true;
  const int ch = img.channels;
  const uint8_t bitDepth =
      (overrideBitDepth > 0) ? static_cast<uint8_t>(overrideBitDepth)
                             : ((img.format == Format::DPX) ? img.dpx.bitDepth : uint8_t(10));
  uint16_t packing = (img.format == Format::DPX && overrideBitDepth == 0) ? img.dpx.packing
                     : ((bitDepth == 10 || bitDepth == 12) ? uint16_t(1) : uint16_t(0));
  const uint32_t eolPad =
      (img.format == Format::DPX && overrideBitDepth == 0) ? img.dpx.eolPadding : 0u;

  std::vector<uint8_t> header = img.dpx.rawHeader;
  if (header.size() < 1664 || img.format != Format::DPX) {
    header = makeFreshDpxHeader(img.width, img.height, ch, bitDepth, packing, be);
  } else if (overrideBitDepth > 0 && overrideBitDepth != img.dpx.bitDepth) {
    header[803] = bitDepth;
    writeU16(header.data() + 804, packing, be);
    writeU32(header.data() + 784, 0, be);
    writeU32(header.data() + 792, (1u << bitDepth) - 1u, be);
    writeU32(header.data() + 812, 0, be);
  }

  const int W = img.width;
  const int H = img.height;
  const size_t samplesPerLine = static_cast<size_t>(W) * static_cast<size_t>(ch);
  const size_t lineData = dpxLineDataBytes(bitDepth, packing, samplesPerLine);
  const size_t lineBytes = lineData + eolPad;
  const bool needSwap = (be == hostIsLittleEndian());
  const float *srcBase = img.rgba.data();

  std::vector<uint8_t> data(lineBytes * static_cast<size_t>(H), 0);

  if (bitDepth == 10 && ch == 3 && (packing == 1 || packing == 2)) {
    for (int y = 0; y < H; ++y) {
      const float *src = srcBase + static_cast<size_t>(y) * static_cast<size_t>(W) * 4;
      uint32_t *dstW = reinterpret_cast<uint32_t *>(data.data() + static_cast<size_t>(y) * lineBytes);
      if (packing == 1) {
        if (needSwap) {
          for (int x = 0; x < W; ++x) {
            uint32_t r = quantClampFast(src[x * 4 + 0], 1023.0f, 1023u, qs);
            uint32_t g = quantClampFast(src[x * 4 + 1], 1023.0f, 1023u, qs);
            uint32_t b = quantClampFast(src[x * 4 + 2], 1023.0f, 1023u, qs);
            uint32_t w = bswap32((r << 22) | (g << 12) | (b << 2));
            std::memcpy(dstW + x, &w, 4);
          }
        } else {
          for (int x = 0; x < W; ++x) {
            uint32_t r = quantClampFast(src[x * 4 + 0], 1023.0f, 1023u, qs);
            uint32_t g = quantClampFast(src[x * 4 + 1], 1023.0f, 1023u, qs);
            uint32_t b = quantClampFast(src[x * 4 + 2], 1023.0f, 1023u, qs);
            uint32_t w = (r << 22) | (g << 12) | (b << 2);
            std::memcpy(dstW + x, &w, 4);
          }
        }
      } else {
        if (needSwap) {
          for (int x = 0; x < W; ++x) {
            uint32_t r = quantClampFast(src[x * 4 + 0], 1023.0f, 1023u, qs);
            uint32_t g = quantClampFast(src[x * 4 + 1], 1023.0f, 1023u, qs);
            uint32_t b = quantClampFast(src[x * 4 + 2], 1023.0f, 1023u, qs);
            uint32_t w = bswap32((b << 20) | (g << 10) | r);
            std::memcpy(dstW + x, &w, 4);
          }
        } else {
          for (int x = 0; x < W; ++x) {
            uint32_t r = quantClampFast(src[x * 4 + 0], 1023.0f, 1023u, qs);
            uint32_t g = quantClampFast(src[x * 4 + 1], 1023.0f, 1023u, qs);
            uint32_t b = quantClampFast(src[x * 4 + 2], 1023.0f, 1023u, qs);
            uint32_t w = (b << 20) | (g << 10) | r;
            std::memcpy(dstW + x, &w, 4);
          }
        }
      }
    }
  } else if (bitDepth == 10 && ch == 4 && (packing == 1 || packing == 2)) {
    const size_t words = (samplesPerLine + 2) / 3;
    for (int y = 0; y < H; ++y) {
      const float *src = srcBase + static_cast<size_t>(y) * samplesPerLine;
      uint8_t *dst = data.data() + static_cast<size_t>(y) * lineBytes;
      for (size_t wi = 0; wi < words; ++wi) {
        uint32_t word = 0;
        for (int k = 0; k < 3; ++k) {
          size_t s = wi * 3 + static_cast<size_t>(k);
          if (s >= samplesPerLine) break;
          uint32_t q = quantClampFast(src[s], 1023.0f, 1023u, qs);
          word |= (packing == 1) ? (q << (22 - 10 * k)) : (q << (10 * k));
        }
        writeU32(dst + wi * 4, word, be);
      }
    }
  } else if (bitDepth == 8) {
    for (int y = 0; y < H; ++y) {
      const float *src = srcBase + static_cast<size_t>(y) * static_cast<size_t>(W) * 4;
      uint8_t *dst = data.data() + static_cast<size_t>(y) * lineBytes;
      for (int x = 0; x < W; ++x) {
        dst[x * ch + 0] = static_cast<uint8_t>(quantClampFast(src[x * 4 + 0], 255.0f, 255u, qs));
        dst[x * ch + 1] = static_cast<uint8_t>(quantClampFast(src[x * 4 + 1], 255.0f, 255u, qs));
        dst[x * ch + 2] = static_cast<uint8_t>(quantClampFast(src[x * 4 + 2], 255.0f, 255u, qs));
        if (ch == 4) dst[x * ch + 3] = static_cast<uint8_t>(quantClampFast(src[x * 4 + 3], 255.0f, 255u, qs));
      }
    }
  } else if (bitDepth == 16) {
    for (int y = 0; y < H; ++y) {
      const float *src = srcBase + static_cast<size_t>(y) * static_cast<size_t>(W) * 4;
      uint8_t *dst = data.data() + static_cast<size_t>(y) * lineBytes;
      for (int x = 0; x < W; ++x) {
        uint8_t *p = dst + static_cast<size_t>(x) * static_cast<size_t>(ch) * 2;
        writeU16(p + 0, static_cast<uint16_t>(quantClampFast(src[x * 4 + 0], 65535.0f, 65535u, qs)), be);
        writeU16(p + 2, static_cast<uint16_t>(quantClampFast(src[x * 4 + 1], 65535.0f, 65535u, qs)), be);
        writeU16(p + 4, static_cast<uint16_t>(quantClampFast(src[x * 4 + 2], 65535.0f, 65535u, qs)), be);
        if (ch == 4)
          writeU16(p + 6, static_cast<uint16_t>(quantClampFast(src[x * 4 + 3], 65535.0f, 65535u, qs)), be);
      }
    }
  } else if (bitDepth == 12 && (packing == 1 || packing == 2)) {
    for (int y = 0; y < H; ++y) {
      const float *src = srcBase + static_cast<size_t>(y) * static_cast<size_t>(W) * 4;
      uint8_t *dst = data.data() + static_cast<size_t>(y) * lineBytes;
      for (int x = 0; x < W; ++x) {
        uint8_t *p = dst + static_cast<size_t>(x) * static_cast<size_t>(ch) * 2;
        auto pk = [&](float v) -> uint16_t {
          uint16_t q = static_cast<uint16_t>(quantClampFast(v, 4095.0f, 4095u, qs));
          return (packing == 1) ? static_cast<uint16_t>(q << 4) : q;
        };
        writeU16(p + 0, pk(src[x * 4 + 0]), be);
        writeU16(p + 2, pk(src[x * 4 + 1]), be);
        writeU16(p + 4, pk(src[x * 4 + 2]), be);
        if (ch == 4) writeU16(p + 6, pk(src[x * 4 + 3]), be);
      }
    }
  } else {
    err = "Unsupported DPX write bitDepth/packing";
    return false;
  }

  const auto &trailing = (img.format == Format::DPX && overrideBitDepth == 0)
                             ? img.dpx.trailing
                             : std::vector<uint8_t>{};
  writeU32(header.data() + 16,
           static_cast<uint32_t>(header.size() + data.size() + trailing.size()), be);
  return writeFileAtomic(path, header.data(), header.size(), data.data(), data.size(),
                         trailing.empty() ? nullptr : trailing.data(), trailing.size(), err);
}

// Writes a pre-packed raw DPX frame directly (zero CPU pack/copy overhead).
inline bool writeDPXRaw(const std::string &path, const DpxRawFrame &raw, std::string &err) {
  return writeFileAtomic(path, raw.fileBytes.data(), raw.fileBytes.size(), nullptr, 0, nullptr, 0, err);
}

#ifdef FB_CLI_WITH_OPENEXR
inline void configureExrThreads(int threads = 0) {
  static std::atomic<bool> configured{false};
  if (configured.exchange(true)) return;
  int n = threads > 0 ? threads : static_cast<int>(std::min(16u, std::max(1u, std::thread::hardware_concurrency())));
  Imf::setGlobalThreadCount(n);
}

inline int exrCompressionFromString(const std::string &s, int fallback) {
  if (s == "none") return static_cast<int>(Imf::NO_COMPRESSION);
  if (s == "rle") return static_cast<int>(Imf::RLE_COMPRESSION);
  if (s == "zips") return static_cast<int>(Imf::ZIPS_COMPRESSION);
  if (s == "zip") return static_cast<int>(Imf::ZIP_COMPRESSION);
  if (s == "piz") return static_cast<int>(Imf::PIZ_COMPRESSION);
  return fallback;
}

inline bool readEXR(const std::string &path, Image &out, std::string &err) {
  try {
    configureExrThreads();
    Imf::InputFile file(path.c_str());
    const Imf::Header &hdr = file.header();
    const Imath::Box2i dw = hdr.dataWindow();
    const Imath::Box2i disp = hdr.displayWindow();
    const int width = dw.max.x - dw.min.x + 1;
    const int height = dw.max.y - dw.min.y + 1;
    if (width <= 0 || height <= 0) {
      err = "Invalid EXR data window in: " + path;
      return false;
    }

    const Imf::ChannelList &chs = hdr.channels();
    const Imf::Channel *chR = chs.findChannel("R");
    const Imf::Channel *chG = chs.findChannel("G");
    const Imf::Channel *chB = chs.findChannel("B");
    const Imf::Channel *chA = chs.findChannel("A");
    if (!chR || !chG || !chB) {
      err = "EXR missing R/G/B channels: " + path;
      return false;
    }

    out.width = width;
    out.height = height;
    out.channels = chA ? 4 : 3;
    out.format = Format::EXR;
    out.exr.isFloat = (chR->type == Imf::FLOAT || chG->type == Imf::FLOAT || chB->type == Imf::FLOAT);
    out.exr.compression = static_cast<int>(hdr.compression());
    out.exr.dataWindow[0] = dw.min.x;
    out.exr.dataWindow[1] = dw.min.y;
    out.exr.dataWindow[2] = dw.max.x;
    out.exr.dataWindow[3] = dw.max.y;
    out.exr.displayWindow[0] = disp.min.x;
    out.exr.displayWindow[1] = disp.min.y;
    out.exr.displayWindow[2] = disp.max.x;
    out.exr.displayWindow[3] = disp.max.y;
    out.exr.pixelAspectRatio = hdr.pixelAspectRatio();
    out.exr.sourceHeader = hdr;
    out.exr.hasSourceHeader = true;

    const size_t nPix = static_cast<size_t>(width) * static_cast<size_t>(height);
    out.rgba.resize(nPix * 4);
    if (!chA) {
      for (size_t i = 0; i < nPix; ++i) out.rgba[i * 4 + 3] = 1.0f;
    }

    const size_t xStride = 4 * sizeof(float);
    const size_t yStride = static_cast<size_t>(width) * xStride;
    char *base = reinterpret_cast<char *>(out.rgba.data()) -
                 static_cast<std::ptrdiff_t>(dw.min.x) * static_cast<std::ptrdiff_t>(xStride) -
                 static_cast<std::ptrdiff_t>(dw.min.y) * static_cast<std::ptrdiff_t>(yStride);

    Imf::FrameBuffer fb;
    fb.insert("R", Imf::Slice(Imf::FLOAT, base + 0 * sizeof(float), xStride, yStride, 1, 1, 0.0));
    fb.insert("G", Imf::Slice(Imf::FLOAT, base + 1 * sizeof(float), xStride, yStride, 1, 1, 0.0));
    fb.insert("B", Imf::Slice(Imf::FLOAT, base + 2 * sizeof(float), xStride, yStride, 1, 1, 0.0));
    if (chA) {
      fb.insert("A", Imf::Slice(Imf::FLOAT, base + 3 * sizeof(float), xStride, yStride, 1, 1, 1.0));
    }
    file.setFrameBuffer(fb);
    file.readPixels(dw.min.y, dw.max.y);
    return true;
  } catch (const std::exception &e) {
    err = std::string("EXR read failed (") + path + "): " + e.what();
    return false;
  }
}

inline bool writeEXR(const std::string &path, const Image &img, std::string &err,
                     const std::string &pixelTypeOpt = "same",
                     const std::string &compressionOpt = "same") {
  try {
    configureExrThreads();
    const bool useFloat = (pixelTypeOpt == "float") ? true
                        : (pixelTypeOpt == "half") ? false
                        : (img.format == Format::EXR ? img.exr.isFloat : true);
    const int defaultComp = (img.format == Format::EXR) ? img.exr.compression
                                                        : static_cast<int>(Imf::ZIP_COMPRESSION);
    const int comp = (compressionOpt == "same" || compressionOpt.empty())
                         ? defaultComp
                         : exrCompressionFromString(compressionOpt, defaultComp);

    Imf::Header hdr(img.width, img.height);
    if (img.format == Format::EXR && img.exr.hasSourceHeader) {
      hdr = img.exr.sourceHeader;
      hdr.channels() = Imf::ChannelList();
    }
    hdr.compression() = static_cast<Imf::Compression>(comp);
    hdr.lineOrder() = Imf::INCREASING_Y;

    const Imf::PixelType pt = useFloat ? Imf::FLOAT : Imf::HALF;
    hdr.channels().insert("R", Imf::Channel(pt));
    hdr.channels().insert("G", Imf::Channel(pt));
    hdr.channels().insert("B", Imf::Channel(pt));
    if (img.channels == 4) hdr.channels().insert("A", Imf::Channel(pt));

    const Imath::Box2i dw = hdr.dataWindow();
    const int width = dw.max.x - dw.min.x + 1;
    const int height = dw.max.y - dw.min.y + 1;
    if (width != img.width || height != img.height) {
      hdr.dataWindow() = Imath::Box2i(Imath::V2i(0, 0), Imath::V2i(img.width - 1, img.height - 1));
      hdr.displayWindow() = hdr.dataWindow();
    }
    const Imath::Box2i outDw = hdr.dataWindow();

    const std::string tmp = makeTempPath(path);
    {
      Imf::OutputFile file(tmp.c_str(), hdr);
      Imf::FrameBuffer fb;
      std::vector<half> halfBuf;
      if (useFloat) {
        const size_t xStride = 4 * sizeof(float);
        const size_t yStride = static_cast<size_t>(img.width) * xStride;
        const char *base = reinterpret_cast<const char *>(img.rgba.data()) -
                           static_cast<std::ptrdiff_t>(outDw.min.x) * static_cast<std::ptrdiff_t>(xStride) -
                           static_cast<std::ptrdiff_t>(outDw.min.y) * static_cast<std::ptrdiff_t>(yStride);
        fb.insert("R", Imf::Slice(Imf::FLOAT, const_cast<char *>(base + 0 * sizeof(float)), xStride, yStride));
        fb.insert("G", Imf::Slice(Imf::FLOAT, const_cast<char *>(base + 1 * sizeof(float)), xStride, yStride));
        fb.insert("B", Imf::Slice(Imf::FLOAT, const_cast<char *>(base + 2 * sizeof(float)), xStride, yStride));
        if (img.channels == 4) {
          fb.insert("A", Imf::Slice(Imf::FLOAT, const_cast<char *>(base + 3 * sizeof(float)), xStride, yStride));
        }
        file.setFrameBuffer(fb);
        file.writePixels(img.height);
      } else {
        const size_t nPix = static_cast<size_t>(img.width) * static_cast<size_t>(img.height);
        halfBuf.resize(nPix * 4);
        for (size_t i = 0; i < nPix * 4; ++i) halfBuf[i] = half(img.rgba[i]);
        const size_t xStride = 4 * sizeof(half);
        const size_t yStride = static_cast<size_t>(img.width) * xStride;
        char *base = reinterpret_cast<char *>(halfBuf.data()) -
                     static_cast<std::ptrdiff_t>(outDw.min.x) * static_cast<std::ptrdiff_t>(xStride) -
                     static_cast<std::ptrdiff_t>(outDw.min.y) * static_cast<std::ptrdiff_t>(yStride);
        fb.insert("R", Imf::Slice(Imf::HALF, base + 0 * sizeof(half), xStride, yStride));
        fb.insert("G", Imf::Slice(Imf::HALF, base + 1 * sizeof(half), xStride, yStride));
        fb.insert("B", Imf::Slice(Imf::HALF, base + 2 * sizeof(half), xStride, yStride));
        if (img.channels == 4) {
          fb.insert("A", Imf::Slice(Imf::HALF, base + 3 * sizeof(half), xStride, yStride));
        }
        file.setFrameBuffer(fb);
        file.writePixels(img.height);
      }
    }
    if (!fbfs::atomicRename(tmp, path, err)) {
      std::remove(tmp.c_str());
      return false;
    }
    return true;
  } catch (const std::exception &e) {
    err = std::string("EXR write failed (") + path + "): " + e.what();
    return false;
  }
}
#endif

inline bool readImage(const std::string &path, Image &out, std::string &err) {
  const std::string ext = lowerExt(path);
  if (ext == ".dpx") return readDPX(path, out, err);
#ifdef FB_CLI_WITH_OPENEXR
  if (ext == ".exr") return readEXR(path, out, err);
#endif
  err = "Unsupported image format (need .dpx"
#ifdef FB_CLI_WITH_OPENEXR
        " or .exr"
#endif
        "): " + path;
  return false;
}

inline bool writeImage(const std::string &path, const Image &img, std::string &err,
                       int dpxBitDepth = 0, const std::string &exrPixelType = "same",
                       const std::string &exrCompression = "same", QuantStats *qs = nullptr) {
  const std::string ext = lowerExt(path);
  if (ext == ".dpx") return writeDPX(path, img, err, dpxBitDepth, qs);
#ifdef FB_CLI_WITH_OPENEXR
  if (ext == ".exr") return writeEXR(path, img, err, exrPixelType, exrCompression);
#endif
  err = "Unsupported output format: " + path;
  return false;
}

}  // namespace fbio

#endif  // FADED_BALANCER_DPX_H

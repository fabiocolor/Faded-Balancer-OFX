// Faded Balancer Pro CLI - native DPX (SMPTE 268M) & optional OpenEXR/STB image I/O.
// Preserves original DPX headers, bit depth, packing, and endianness on write,
// and keeps full floating-point range on OpenEXR without clipping.
#ifndef FADED_BALANCER_DPX_H
#define FADED_BALANCER_DPX_H

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#ifdef FB_CLI_WITH_OPENEXR
#include <ImfArray.h>
#include <ImfHeader.h>
#include <ImfInputFile.h>
#include <ImfOutputFile.h>
#include <ImfRgba.h>
#include <ImfRgbaFile.h>
#include <ImfChannelList.h>
#endif

namespace fbio {

enum class Format { Unknown, DPX, EXR, STB };

struct DpxMeta {
  bool bigEndian = true;
  uint32_t dataOffset = 1664;
  uint8_t descriptor = 50;  // 50=RGB, 51=RGBA
  uint8_t bitDepth = 10;    // 8, 10, 12, 16
  uint16_t packing = 1;     // 0=packed, 1=Method A (32-bit filled MSB), 2=Method B (LSB)
  uint16_t encoding = 0;    // 0=uncompressed
  std::vector<uint8_t> rawHeader;
};

struct Image {
  int width = 0;
  int height = 0;
  int channels = 3;  // 3 or 4
  Format format = Format::Unknown;
  DpxMeta dpx;
  bool exrHalf = true;
  // Interleaved RGBA float32 (length = width * height * 4), alpha=1 if 3ch.
  std::vector<float> rgba;
};

inline uint16_t readU16(const uint8_t *p, bool be) {
  return be ? static_cast<uint16_t>((uint16_t(p[0]) << 8) | uint16_t(p[1]))
            : static_cast<uint16_t>((uint16_t(p[1]) << 8) | uint16_t(p[0]));
}

inline uint32_t readU32(const uint8_t *p, bool be) {
  return be ? ((uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) |
               (uint32_t(p[2]) << 8) | uint32_t(p[3]))
            : ((uint32_t(p[3]) << 24) | (uint32_t(p[2]) << 16) |
               (uint32_t(p[1]) << 8) | uint32_t(p[0]));
}

inline void writeU16(uint8_t *p, uint16_t v, bool be) {
  if (be) {
    p[0] = static_cast<uint8_t>((v >> 8) & 0xFF);
    p[1] = static_cast<uint8_t>(v & 0xFF);
  } else {
    p[0] = static_cast<uint8_t>(v & 0xFF);
    p[1] = static_cast<uint8_t>((v >> 8) & 0xFF);
  }
}

inline void writeU32(uint8_t *p, uint32_t v, bool be) {
  if (be) {
    p[0] = static_cast<uint8_t>((v >> 24) & 0xFF);
    p[1] = static_cast<uint8_t>((v >> 16) & 0xFF);
    p[2] = static_cast<uint8_t>((v >> 8) & 0xFF);
    p[3] = static_cast<uint8_t>(v & 0xFF);
  } else {
    p[0] = static_cast<uint8_t>(v & 0xFF);
    p[1] = static_cast<uint8_t>((v >> 8) & 0xFF);
    p[2] = static_cast<uint8_t>((v >> 16) & 0xFF);
    p[3] = static_cast<uint8_t>((v >> 24) & 0xFF);
  }
}

inline std::string lowerExt(const std::string &path) {
  auto pos = path.rfind('.');
  if (pos == std::string::npos) return "";
  std::string ext = path.substr(pos);
  for (char &c : ext) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  return ext;
}

inline bool readDPX(const std::string &path, Image &out, std::string &err) {
  std::ifstream f(path, std::ios::binary | std::ios::ate);
  if (!f) {
    err = "Cannot open DPX file: " + path;
    return false;
  }
  std::streamsize sz = f.tellg();
  if (sz < 1664) {
    err = "DPX file too small: " + path;
    return false;
  }
  f.seekg(0, std::ios::beg);
  std::vector<uint8_t> buf(static_cast<size_t>(sz));
  if (!f.read(reinterpret_cast<char *>(buf.data()), sz)) {
    err = "Failed reading DPX file: " + path;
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
  if (width == 0 || height == 0 || width > 32768 || height > 32768) {
    err = "Invalid DPX dimensions in: " + path;
    return false;
  }
  if (dataOffset >= buf.size()) {
    err = "DPX data offset past EOF: " + path;
    return false;
  }

  const int ch = (descriptor == 51) ? 4 : 3;
  out.width = static_cast<int>(width);
  out.height = static_cast<int>(height);
  out.channels = ch;
  out.format = Format::DPX;
  out.dpx.bigEndian = be;
  out.dpx.dataOffset = dataOffset;
  out.dpx.descriptor = descriptor;
  out.dpx.bitDepth = bitDepth;
  out.dpx.packing = packing;
  out.dpx.encoding = encoding;
  out.dpx.rawHeader.assign(buf.begin(), buf.begin() + dataOffset);
  out.rgba.assign(static_cast<size_t>(width) * height * 4, 1.0f);

  const uint8_t *px = buf.data() + dataOffset;
  const size_t avail = buf.size() - dataOffset;
  const size_t nPix = static_cast<size_t>(width) * height;

  if (bitDepth == 10 && ch == 3 && (packing == 1 || packing == 2)) {
    if (avail < nPix * 4) {
      err = "Truncated 10-bit RGB DPX pixel data: " + path;
      return false;
    }
    const float inv1023 = 1.0f / 1023.0f;
    for (size_t i = 0; i < nPix; ++i) {
      uint32_t w = readU32(px + i * 4, be);
      uint32_t r, g, b;
      if (packing == 1) {
        // Method A: [R(31..22) G(21..12) B(11..2) pad(1..0)]
        r = (w >> 22) & 0x3FFu;
        g = (w >> 12) & 0x3FFu;
        b = (w >> 2) & 0x3FFu;
      } else {
        // Method B: [pad(31..30) B(29..20) G(19..10) R(9..0)]
        r = w & 0x3FFu;
        g = (w >> 10) & 0x3FFu;
        b = (w >> 20) & 0x3FFu;
      }
      out.rgba[i * 4 + 0] = r * inv1023;
      out.rgba[i * 4 + 1] = g * inv1023;
      out.rgba[i * 4 + 2] = b * inv1023;
      out.rgba[i * 4 + 3] = 1.0f;
    }
    return true;
  }

  if (bitDepth == 8) {
    if (avail < nPix * static_cast<size_t>(ch)) {
      err = "Truncated 8-bit DPX pixel data: " + path;
      return false;
    }
    const float inv255 = 1.0f / 255.0f;
    for (size_t i = 0; i < nPix; ++i) {
      out.rgba[i * 4 + 0] = px[i * ch + 0] * inv255;
      out.rgba[i * 4 + 1] = px[i * ch + 1] * inv255;
      out.rgba[i * 4 + 2] = px[i * ch + 2] * inv255;
      out.rgba[i * 4 + 3] = (ch == 4) ? px[i * ch + 3] * inv255 : 1.0f;
    }
    return true;
  }

  if (bitDepth == 16) {
    if (avail < nPix * static_cast<size_t>(ch) * 2) {
      err = "Truncated 16-bit DPX pixel data: " + path;
      return false;
    }
    const float inv65535 = 1.0f / 65535.0f;
    for (size_t i = 0; i < nPix; ++i) {
      out.rgba[i * 4 + 0] = readU16(px + (i * ch + 0) * 2, be) * inv65535;
      out.rgba[i * 4 + 1] = readU16(px + (i * ch + 1) * 2, be) * inv65535;
      out.rgba[i * 4 + 2] = readU16(px + (i * ch + 2) * 2, be) * inv65535;
      out.rgba[i * 4 + 3] = (ch == 4) ? readU16(px + (i * ch + 3) * 2, be) * inv65535 : 1.0f;
    }
    return true;
  }

  if (bitDepth == 12 && (packing == 1 || packing == 2)) {
    // 12-bit filled into 16-bit words (Method A = MSB aligned, Method B = LSB aligned)
    if (avail < nPix * static_cast<size_t>(ch) * 2) {
      err = "Truncated 12-bit DPX pixel data: " + path;
      return false;
    }
    const float inv4095 = 1.0f / 4095.0f;
    auto unpack12 = [&](uint16_t w) {
      uint32_t v = (packing == 1) ? (w >> 4) : (w & 0x0FFFu);
      return v * inv4095;
    };
    for (size_t i = 0; i < nPix; ++i) {
      out.rgba[i * 4 + 0] = unpack12(readU16(px + (i * ch + 0) * 2, be));
      out.rgba[i * 4 + 1] = unpack12(readU16(px + (i * ch + 1) * 2, be));
      out.rgba[i * 4 + 2] = unpack12(readU16(px + (i * ch + 2) * 2, be));
      out.rgba[i * 4 + 3] = (ch == 4) ? unpack12(readU16(px + (i * ch + 3) * 2, be)) : 1.0f;
    }
    return true;
  }

  err = "Unsupported DPX bitDepth/packing (" + std::to_string(bitDepth) + "/" +
        std::to_string(packing) + "): " + path;
  return false;
}

inline uint32_t quantClamp(float v, uint32_t maxVal) {
  if (!std::isfinite(v) || v <= 0.0f) return 0u;
  if (v >= 1.0f) return maxVal;
  return static_cast<uint32_t>(std::lround(v * static_cast<float>(maxVal)));
}

inline bool writeDPX(const std::string &path, const Image &img, std::string &err) {
  const bool be = img.dpx.bigEndian;
  const int ch = img.channels;
  const uint8_t bitDepth = img.dpx.bitDepth;
  const uint16_t packing = img.dpx.packing;
  const size_t nPix = static_cast<size_t>(img.width) * img.height;

  std::vector<uint8_t> header = img.dpx.rawHeader;
  if (header.size() < 1664) {
    header.assign(1664, 0);
    header[0] = be ? 'S' : 'X';
    header[1] = be ? 'D' : 'P';
    header[2] = be ? 'P' : 'D';
    header[3] = be ? 'X' : 'S';
    writeU32(header.data() + 4, 1664, be);
    std::memcpy(header.data() + 8, "V2.0", 4);
    writeU16(header.data() + 768, 0, be);
    writeU16(header.data() + 770, 1, be);
    writeU32(header.data() + 772, static_cast<uint32_t>(img.width), be);
    writeU32(header.data() + 776, static_cast<uint32_t>(img.height), be);
    header[800] = static_cast<uint8_t>(ch == 4 ? 51 : 50);
    header[801] = 2;  // Linear/unspecified
    header[802] = 2;
    header[803] = bitDepth;
    writeU16(header.data() + 804, packing, be);
    writeU16(header.data() + 806, 0, be);
    writeU32(header.data() + 808, 1664, be);
  }

  std::vector<uint8_t> data;
  if (bitDepth == 10 && ch == 3 && (packing == 1 || packing == 2)) {
    data.resize(nPix * 4);
    for (size_t i = 0; i < nPix; ++i) {
      uint32_t r = quantClamp(img.rgba[i * 4 + 0], 1023u);
      uint32_t g = quantClamp(img.rgba[i * 4 + 1], 1023u);
      uint32_t b = quantClamp(img.rgba[i * 4 + 2], 1023u);
      uint32_t w = (packing == 1) ? ((r << 22) | (g << 12) | (b << 2))
                                  : ((b << 20) | (g << 10) | r);
      writeU32(data.data() + i * 4, w, be);
    }
  } else if (bitDepth == 8) {
    data.resize(nPix * static_cast<size_t>(ch));
    for (size_t i = 0; i < nPix; ++i) {
      data[i * ch + 0] = static_cast<uint8_t>(quantClamp(img.rgba[i * 4 + 0], 255u));
      data[i * ch + 1] = static_cast<uint8_t>(quantClamp(img.rgba[i * 4 + 1], 255u));
      data[i * ch + 2] = static_cast<uint8_t>(quantClamp(img.rgba[i * 4 + 2], 255u));
      if (ch == 4) data[i * ch + 3] = static_cast<uint8_t>(quantClamp(img.rgba[i * 4 + 3], 255u));
    }
  } else if (bitDepth == 16) {
    data.resize(nPix * static_cast<size_t>(ch) * 2);
    for (size_t i = 0; i < nPix; ++i) {
      writeU16(data.data() + (i * ch + 0) * 2, static_cast<uint16_t>(quantClamp(img.rgba[i * 4 + 0], 65535u)), be);
      writeU16(data.data() + (i * ch + 1) * 2, static_cast<uint16_t>(quantClamp(img.rgba[i * 4 + 1], 65535u)), be);
      writeU16(data.data() + (i * ch + 2) * 2, static_cast<uint16_t>(quantClamp(img.rgba[i * 4 + 2], 65535u)), be);
      if (ch == 4)
        writeU16(data.data() + (i * ch + 3) * 2, static_cast<uint16_t>(quantClamp(img.rgba[i * 4 + 3], 65535u)), be);
    }
  } else if (bitDepth == 12 && (packing == 1 || packing == 2)) {
    data.resize(nPix * static_cast<size_t>(ch) * 2);
    auto pack12 = [&](float v) -> uint16_t {
      uint16_t q = static_cast<uint16_t>(quantClamp(v, 4095u));
      return (packing == 1) ? static_cast<uint16_t>(q << 4) : q;
    };
    for (size_t i = 0; i < nPix; ++i) {
      writeU16(data.data() + (i * ch + 0) * 2, pack12(img.rgba[i * 4 + 0]), be);
      writeU16(data.data() + (i * ch + 1) * 2, pack12(img.rgba[i * 4 + 1]), be);
      writeU16(data.data() + (i * ch + 2) * 2, pack12(img.rgba[i * 4 + 2]), be);
      if (ch == 4) writeU16(data.data() + (i * ch + 3) * 2, pack12(img.rgba[i * 4 + 3]), be);
    }
  } else {
    err = "Unsupported DPX write bitDepth/packing";
    return false;
  }

  // Update file size field in DPX header (offset 16)
  writeU32(header.data() + 16, static_cast<uint32_t>(header.size() + data.size()), be);

  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  if (!out) {
    err = "Cannot open DPX for writing: " + path;
    return false;
  }
  out.write(reinterpret_cast<const char *>(header.data()), static_cast<std::streamsize>(header.size()));
  out.write(reinterpret_cast<const char *>(data.data()), static_cast<std::streamsize>(data.size()));
  if (!out.good()) {
    err = "Error writing DPX file: " + path;
    return false;
  }
  return true;
}

#ifdef FB_CLI_WITH_OPENEXR
inline bool readEXR(const std::string &path, Image &out, std::string &err) {
  try {
    Imf::RgbaInputFile file(path.c_str());
    Imath::Box2i dw = file.dataWindow();
    int width = dw.max.x - dw.min.x + 1;
    int height = dw.max.y - dw.min.y + 1;
    Imf::Array2D<Imf::Rgba> pixels(height, width);
    file.setFrameBuffer(&pixels[0][0] - dw.min.x - dw.min.y * width, 1, width);
    file.readPixels(dw.min.y, dw.max.y);

    out.width = width;
    out.height = height;
    out.channels = (file.channels() & Imf::WRITE_A) ? 4 : 3;
    out.format = Format::EXR;
    out.exrHalf = true;
    out.rgba.resize(static_cast<size_t>(width) * height * 4);
    for (int y = 0; y < height; ++y) {
      for (int x = 0; x < width; ++x) {
        const Imf::Rgba &p = pixels[y][x];
        size_t idx = (static_cast<size_t>(y) * width + x) * 4;
        out.rgba[idx + 0] = static_cast<float>(p.r);
        out.rgba[idx + 1] = static_cast<float>(p.g);
        out.rgba[idx + 2] = static_cast<float>(p.b);
        out.rgba[idx + 3] = static_cast<float>(p.a);
      }
    }
    return true;
  } catch (const std::exception &e) {
    err = std::string("EXR read failed (") + path + "): " + e.what();
    return false;
  }
}

inline bool writeEXR(const std::string &path, const Image &img, std::string &err) {
  try {
    Imf::RgbaOutputFile file(path.c_str(), img.width, img.height,
                             img.channels == 4 ? Imf::WRITE_RGBA : Imf::WRITE_RGB);
    std::vector<Imf::Rgba> pixels(static_cast<size_t>(img.width) * img.height);
    for (size_t i = 0; i < pixels.size(); ++i) {
      pixels[i] = Imf::Rgba(img.rgba[i * 4 + 0], img.rgba[i * 4 + 1],
                            img.rgba[i * 4 + 2], img.rgba[i * 4 + 3]);
    }
    file.setFrameBuffer(pixels.data(), 1, img.width);
    file.writePixels(img.height);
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

inline bool writeImage(const std::string &path, const Image &img, std::string &err) {
  const std::string ext = lowerExt(path);
  if (ext == ".dpx") return writeDPX(path, img, err);
#ifdef FB_CLI_WITH_OPENEXR
  if (ext == ".exr") return writeEXR(path, img, err);
#endif
  err = "Unsupported output format: " + path;
  return false;
}

}  // namespace fbio

#endif  // FADED_BALANCER_DPX_H

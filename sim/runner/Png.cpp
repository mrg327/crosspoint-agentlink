#include "Png.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace sim {

namespace {

uint32_t crc32(const uint8_t* d, size_t n, uint32_t crc = 0) {
  static uint32_t table[256];
  static bool ready = false;
  if (!ready) {
    for (uint32_t i = 0; i < 256; ++i) {
      uint32_t c = i;
      for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
      table[i] = c;
    }
    ready = true;
  }
  crc = ~crc;
  for (size_t i = 0; i < n; ++i) crc = table[(crc ^ d[i]) & 0xFF] ^ (crc >> 8);
  return ~crc;
}

void be32(std::vector<uint8_t>& o, uint32_t v) {
  for (int s = 24; s >= 0; s -= 8) o.push_back(static_cast<uint8_t>(v >> s));
}

void chunk(std::vector<uint8_t>& o, const char* type, const std::vector<uint8_t>& data) {
  be32(o, static_cast<uint32_t>(data.size()));
  const size_t start = o.size();
  o.insert(o.end(), type, type + 4);
  o.insert(o.end(), data.begin(), data.end());
  be32(o, crc32(o.data() + start, o.size() - start));
}

// `rows`: h rows of rowBytes each, without filter bytes.
std::vector<uint8_t> encodePng(int w, int h, int bitDepth, int colorType, const std::vector<uint8_t>& rows,
                               size_t rowBytes) {
  std::vector<uint8_t> raw;
  raw.reserve((rowBytes + 1) * h);
  for (int y = 0; y < h; ++y) {
    raw.push_back(0);  // filter: none
    raw.insert(raw.end(), rows.begin() + y * rowBytes, rows.begin() + (y + 1) * rowBytes);
  }
  std::vector<uint8_t> z = {0x78, 0x01};
  size_t pos = 0;
  do {
    const size_t n = std::min<size_t>(65535, raw.size() - pos);
    z.push_back(pos + n >= raw.size() ? 1 : 0);
    z.push_back(n & 0xFF);
    z.push_back(n >> 8);
    z.push_back(~n & 0xFF);
    z.push_back((~n >> 8) & 0xFF);
    z.insert(z.end(), raw.begin() + pos, raw.begin() + pos + n);
    pos += n;
  } while (pos < raw.size());
  uint32_t a = 1, b = 0;
  for (const uint8_t c : raw) {
    a = (a + c) % 65521;
    b = (b + a) % 65521;
  }
  be32(z, (b << 16) | a);

  std::vector<uint8_t> out = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
  std::vector<uint8_t> ihdr;
  be32(ihdr, w);
  be32(ihdr, h);
  ihdr.insert(ihdr.end(), {static_cast<uint8_t>(bitDepth), static_cast<uint8_t>(colorType), 0, 0, 0});
  chunk(out, "IHDR", ihdr);
  chunk(out, "IDAT", z);
  chunk(out, "IEND", {});
  return out;
}

bool writeFile(const std::string& path, const std::vector<uint8_t>& bytes, std::string& err) {
  FILE* f = fopen(path.c_str(), "wb");
  if (!f) {
    err = "cannot write " + path;
    return false;
  }
  const bool ok = fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
  fclose(f);
  if (!ok) err = "short write to " + path;
  return ok;
}

uint32_t rd32(const uint8_t* p) { return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3]; }

}  // namespace

BitImage toBitImage(const std::string& gray, int w, int h) {
  BitImage img;
  img.w = w;
  img.h = h;
  img.white.resize(static_cast<size_t>(w) * h);
  for (size_t i = 0; i < img.white.size() && i < gray.size(); ++i) {
    img.white[i] = static_cast<uint8_t>(gray[i]) >= 128;
  }
  return img;
}

bool writeBitPng(const std::string& path, const BitImage& img, std::string& err) {
  const size_t rowBytes = (img.w + 7) / 8;
  std::vector<uint8_t> rows(rowBytes * img.h, 0);
  for (int y = 0; y < img.h; ++y) {
    for (int x = 0; x < img.w; ++x) {
      if (img.white[static_cast<size_t>(y) * img.w + x]) rows[y * rowBytes + x / 8] |= 0x80 >> (x % 8);
    }
  }
  return writeFile(path, encodePng(img.w, img.h, 1, 0, rows, rowBytes), err);
}

bool readBitPng(const std::string& path, BitImage& img, std::string& err) {
  FILE* f = fopen(path.c_str(), "rb");
  if (!f) {
    err = "cannot open " + path;
    return false;
  }
  std::vector<uint8_t> d;
  uint8_t buf[8192];
  size_t n;
  while ((n = fread(buf, 1, sizeof(buf), f)) > 0) d.insert(d.end(), buf, buf + n);
  fclose(f);

  static const uint8_t SIG[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
  if (d.size() < 8 || memcmp(d.data(), SIG, 8) != 0) {
    err = path + " is not a PNG";
    return false;
  }
  int w = 0, h = 0, depth = 0, color = -1;
  std::vector<uint8_t> idat;
  for (size_t p = 8; p + 12 <= d.size();) {
    const uint32_t len = rd32(&d[p]);
    if (p + 12 + len > d.size()) break;
    const char* type = reinterpret_cast<const char*>(&d[p + 4]);
    const uint8_t* body = &d[p + 8];
    if (!memcmp(type, "IHDR", 4) && len >= 13) {
      w = static_cast<int>(rd32(body));
      h = static_cast<int>(rd32(body + 4));
      depth = body[8];
      color = body[9];
    } else if (!memcmp(type, "IDAT", 4)) {
      idat.insert(idat.end(), body, body + len);
    }
    p += 12 + len;
  }
  if (depth != 1 || color != 0 || w <= 0 || h <= 0) {
    err = path + " is not a 1-bit gray PNG written by the sim (update the golden)";
    return false;
  }
  std::vector<uint8_t> raw;
  size_t p = 2;  // zlib header
  for (bool last = false; !last;) {
    if (p + 5 > idat.size() || (idat[p] & 6) != 0) {
      err = path + " uses compression the sim cannot read (update the golden)";
      return false;
    }
    last = idat[p] & 1;
    const size_t len = idat[p + 1] | (idat[p + 2] << 8);
    p += 5;
    if (p + len > idat.size()) {
      err = path + " is truncated";
      return false;
    }
    raw.insert(raw.end(), idat.begin() + p, idat.begin() + p + len);
    p += len;
  }
  const size_t rowBytes = (w + 7) / 8;
  if (raw.size() != (rowBytes + 1) * h) {
    err = path + " has the wrong size";
    return false;
  }
  img.w = w;
  img.h = h;
  img.white.assign(static_cast<size_t>(w) * h, 0);
  for (int y = 0; y < h; ++y) {
    const uint8_t* row = &raw[y * (rowBytes + 1) + 1];
    for (int x = 0; x < w; ++x) img.white[static_cast<size_t>(y) * w + x] = (row[x / 8] >> (7 - x % 8)) & 1;
  }
  return true;
}

DiffResult diffImages(const BitImage& golden, const BitImage& actual) {
  DiffResult r;
  if (golden.w != actual.w || golden.h != actual.h) {
    r.sizeMismatch = true;
    r.changed = std::max(golden.white.size(), actual.white.size());
    return r;
  }
  for (size_t i = 0; i < golden.white.size(); ++i) r.changed += golden.white[i] != actual.white[i];
  return r;
}

bool writeDiffPng(const std::string& path, const BitImage& golden, const BitImage& actual, std::string& err) {
  const bool same = golden.w == actual.w && golden.h == actual.h;
  std::vector<uint8_t> rows(static_cast<size_t>(actual.w) * 3 * actual.h);
  for (size_t i = 0; i < actual.white.size(); ++i) {
    uint8_t rgb[3] = {255, 255, 255};
    if (!actual.white[i]) rgb[0] = rgb[1] = rgb[2] = 90;
    if (!same || golden.white[i] != actual.white[i]) {
      rgb[0] = 255;
      rgb[1] = rgb[2] = 0;
    }
    memcpy(&rows[i * 3], rgb, 3);
  }
  return writeFile(path, encodePng(actual.w, actual.h, 8, 2, rows, static_cast<size_t>(actual.w) * 3), err);
}

}  // namespace sim

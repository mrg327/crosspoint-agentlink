#pragma once
// PNG files for screenshots and goldens. Written with stored (uncompressed) deflate blocks, so no
// zlib is needed; the files are plain PNGs any viewer opens. Goldens are 1-bit gray.

#include <cstdint>
#include <string>
#include <vector>

namespace sim {

// A 1-bit image: pixels[y * w + x] is true for white.
struct BitImage {
  int w = 0;
  int h = 0;
  std::vector<uint8_t> white;  // one byte per pixel (0 or 1)
};

// 8-bit gray (0 black .. 255 white) to 1-bit: below 128 is black.
BitImage toBitImage(const std::string& gray, int w, int h);

bool writeBitPng(const std::string& path, const BitImage& img, std::string& err);
// Reads a PNG written by writeBitPng (1-bit gray, stored blocks).
bool readBitPng(const std::string& path, BitImage& img, std::string& err);

struct DiffResult {
  size_t changed = 0;
  bool sizeMismatch = false;
};
DiffResult diffImages(const BitImage& golden, const BitImage& actual);
// RGB picture of the actual image: changed pixels red, other black pixels dark gray.
bool writeDiffPng(const std::string& path, const BitImage& golden, const BitImage& actual, std::string& err);

}  // namespace sim

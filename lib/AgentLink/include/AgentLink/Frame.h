#pragma once

#include <cstddef>
#include <cstdint>

// USB framing from core's protocol/transport/usb.md:
//   0x00 | COBS(payload | crc16_be(payload)) | 0x00
namespace agentlink {

// The largest envelope either way (hello caps.max_msg). A board with larger caps.tc limits raises it.
#ifndef AGENTLINK_MAX_PAYLOAD
#define AGENTLINK_MAX_PAYLOAD 4096
#endif
constexpr size_t MAX_PAYLOAD = AGENTLINK_MAX_PAYLOAD;
static_assert(MAX_PAYLOAD >= 4096 && MAX_PAYLOAD <= 65535, "max_msg");
// COBS of payload + CRC: n + 2 + ceil((n + 2) / 254) bytes.
constexpr size_t cobsMaxEncoded(const size_t n) { return n + 2 + (n + 2 + 253) / 254; }
constexpr size_t MAX_CHUNK = cobsMaxEncoded(MAX_PAYLOAD);

// CRC-16/CCITT-FALSE: poly 0x1021, init 0xFFFF, no reflection; "123456789" -> 0x29B1.
uint16_t crc16(const uint8_t* data, size_t len);

// Encodes `len` bytes into `out`; returns the encoded length, or 0 when `cap` is too small.
size_t cobsEncode(const uint8_t* in, size_t len, uint8_t* out, size_t cap);

// Decodes in place (the output is never longer than the input); returns the decoded length,
// or -1 when `buf` is not valid COBS.
int cobsDecode(uint8_t* buf, size_t len);

// Writes a whole frame (both delimiters) for `payload`; returns its length or 0 when it does not fit.
size_t encodeFrame(const uint8_t* payload, size_t len, uint8_t* out, size_t cap);

// Splits a byte stream into frames and text lines. Frames start after a 0x00; text is everything
// else, split on '\n'. A chunk that fails COBS or CRC is text. The buffers belong to the caller.
class Demux {
 public:
  using FrameFn = void (*)(const uint8_t* payload, size_t len, void* ctx);
  using LineFn = void (*)(const char* line, size_t len, void* ctx);
  // `bad` counts chunks that looked like frames but failed the check (lost bytes).
  using BadFn = void (*)(void* ctx);

  Demux(uint8_t* chunkBuf, size_t chunkCap, char* lineBuf, size_t lineCap)
      : chunk(chunkBuf), chunkCap(chunkCap), line(lineBuf), lineCap(lineCap) {}

  void setHandlers(FrameFn onFrame, LineFn onLine, BadFn onBad, void* ctx) {
    frameFn = onFrame;
    lineFn = onLine;
    badFn = onBad;
    user = ctx;
  }
  void feed(const uint8_t* data, size_t len);
  void reset();

 private:
  void endChunk();
  void lineByte(uint8_t b);
  void flushLine();

  uint8_t* chunk;
  size_t chunkCap;
  size_t chunkLen = 0;
  bool inFrame = false;
  bool chunkOverflow = false;
  char* line;
  size_t lineCap;
  size_t lineLen = 0;
  FrameFn frameFn = nullptr;
  LineFn lineFn = nullptr;
  BadFn badFn = nullptr;
  void* user = nullptr;
};

}  // namespace agentlink

#include "AgentLink/Frame.h"

#include <cstring>

namespace agentlink {

uint16_t crc16(const uint8_t* data, const size_t len) {
  uint16_t crc = 0xFFFF;
  for (size_t i = 0; i < len; ++i) {
    crc ^= static_cast<uint16_t>(data[i]) << 8;
    for (int bit = 0; bit < 8; ++bit) {
      crc = (crc & 0x8000) ? static_cast<uint16_t>((crc << 1) ^ 0x1021) : static_cast<uint16_t>(crc << 1);
    }
  }
  return crc;
}

size_t cobsEncode(const uint8_t* in, const size_t len, uint8_t* out, const size_t cap) {
  if (cap == 0) return 0;
  size_t codeAt = 0;
  size_t o = 1;
  uint8_t code = 1;
  for (size_t i = 0; i < len; ++i) {
    if (in[i] == 0) {
      out[codeAt] = code;
      codeAt = o++;
      code = 1;
      if (codeAt >= cap) return 0;
      continue;
    }
    if (o >= cap) return 0;
    out[o++] = in[i];
    if (++code == 0xFF) {
      out[codeAt] = code;
      codeAt = o++;
      code = 1;
      if (codeAt >= cap) return 0;
    }
  }
  out[codeAt] = code;
  return o;
}

int cobsDecode(uint8_t* buf, const size_t len) {
  size_t i = 0;
  size_t o = 0;
  while (i < len) {
    const uint8_t code = buf[i];
    if (code == 0 || i + code > len) return -1;
    for (size_t k = 1; k < code; ++k) {
      const uint8_t b = buf[i + k];
      if (b == 0) return -1;
      buf[o++] = b;
    }
    i += code;
    if (code != 0xFF && i < len) buf[o++] = 0;
  }
  return static_cast<int>(o);
}

size_t encodeFrame(const uint8_t* payload, const size_t len, uint8_t* out, const size_t cap) {
  // Payload and CRC are encoded in two steps so the caller's payload buffer stays untouched.
  if (len == 0 || len > MAX_PAYLOAD || cap < cobsMaxEncoded(len) + 2) return 0;
  // The CRC goes right after the payload in a small tail; COBS runs over payload then tail.
  const uint16_t crc = crc16(payload, len);
  const uint8_t tail[2] = {static_cast<uint8_t>(crc >> 8), static_cast<uint8_t>(crc & 0xFF)};
  out[0] = 0;
  size_t codeAt = 1;
  size_t o = 2;
  uint8_t code = 1;
  for (size_t i = 0; i < len + 2; ++i) {
    const uint8_t b = i < len ? payload[i] : tail[i - len];
    if (b == 0) {
      out[codeAt] = code;
      codeAt = o++;
      code = 1;
      continue;
    }
    out[o++] = b;
    if (++code == 0xFF) {
      out[codeAt] = code;
      codeAt = o++;
      code = 1;
    }
  }
  out[codeAt] = code;
  out[o++] = 0;
  return o;
}

void Demux::reset() {
  chunkLen = 0;
  inFrame = false;
  chunkOverflow = false;
  lineLen = 0;
}

void Demux::feed(const uint8_t* data, const size_t len) {
  for (size_t i = 0; i < len; ++i) {
    const uint8_t b = data[i];
    if (b == 0) {
      if (inFrame) {
        endChunk();
      } else {
        flushLine();
      }
      inFrame = true;  // the delimiter may also open the next frame
      continue;
    }
    if (!inFrame) {
      lineByte(b);
      continue;
    }
    // A host text command after a frame: no frame starts with "CMD:" (its second byte would be a
    // CBOR map head, 0xA0-0xBF), so a newline-ended chunk with that prefix is a line.
    if (b == '\n' && !chunkOverflow && chunkLen >= 4 && memcmp(chunk, "CMD:", 4) == 0) {
      if (lineFn) lineFn(reinterpret_cast<const char*>(chunk), chunkLen, user);
      chunkLen = 0;
      inFrame = false;
      continue;
    }
    if (chunkLen < chunkCap) {
      chunk[chunkLen++] = b;
    } else {
      chunkOverflow = true;
    }
  }
}

void Demux::endChunk() {
  const size_t n = chunkLen;
  const bool overflow = chunkOverflow;
  chunkLen = 0;
  chunkOverflow = false;
  if (n == 0) return;
  if (overflow) {
    if (badFn) badFn(user);
    return;
  }
  // Every frame holds a byte >= 0x80 (the envelope's map head), so printable ASCII is text.
  bool ascii = true;
  for (size_t i = 0; i < n && ascii; ++i) ascii = chunk[i] < 0x80;
  if (ascii) {
    for (size_t i = 0; i < n; ++i) lineByte(chunk[i]);
    flushLine();
    return;
  }
  const int decoded = cobsDecode(chunk, n);
  if (decoded >= 3) {
    const size_t payloadLen = static_cast<size_t>(decoded) - 2;
    const uint16_t want = static_cast<uint16_t>(chunk[payloadLen] << 8 | chunk[payloadLen + 1]);
    if (crc16(chunk, payloadLen) == want) {
      if (frameFn) frameFn(chunk, payloadLen, user);
      return;
    }
  }
  if (badFn) badFn(user);
}

void Demux::lineByte(const uint8_t b) {
  if (b == '\n') {
    flushLine();
    return;
  }
  if (lineLen + 1 < lineCap) line[lineLen++] = static_cast<char>(b);
}

void Demux::flushLine() {
  if (lineLen == 0) return;
  line[lineLen] = '\0';
  if (lineFn) lineFn(line, lineLen, user);
  lineLen = 0;
}

}  // namespace agentlink

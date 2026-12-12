#include "AgentLink/BleFrag.h"

#include <cstring>

namespace agentlink {

void FragAssembler::reset() {
  len = 0;
  done = 0;
  active = false;
  skipping = false;
}

void FragAssembler::drop() {
  ++dropCount;
  active = false;
  len = 0;
  skipping = true;
}

FragAssembler::Result FragAssembler::feed(const uint8_t* frag, const size_t fragLen) {
  done = 0;
  if (fragLen < 1) return Result::Ignored;
  const uint8_t hdr = frag[0];
  const uint8_t seq = hdr & FRAG_SEQ;
  const uint8_t* data = frag + 1;
  const size_t dataLen = fragLen - 1;

  if (hdr & FRAG_FIRST) {
    // Rule 1: a FIRST drops any partial message and starts a new one.
    if (active) drop();
    skipping = false;
    active = true;
    len = 0;
  } else if (!active) {
    // Rule 2: a continuation with nothing in progress; counted once per run.
    if (!skipping) {
      ++dropCount;
      skipping = true;
    }
    return Result::Ignored;
  } else if (seq != nextSeq) {
    // Rule 2: a gap drops the partial message and this fragment.
    drop();
    return Result::Ignored;
  }
  nextSeq = static_cast<uint8_t>((seq + 1) & FRAG_SEQ);
  // Rule 3: a message past the cap (4096 on the device) is dropped.
  if (len + dataLen > cap) {
    drop();
    return Result::Ignored;
  }
  if (dataLen) memcpy(buf + len, data, dataLen);
  len += dataLen;
  if (!(hdr & FRAG_LAST)) return Result::Partial;
  // Rule 4: LAST completes it.
  active = false;
  const size_t n = len;
  len = 0;
  if (n == 0) return Result::Ignored;
  done = n;
  return Result::Complete;
}

size_t Fragmenter::next(uint8_t* out, const size_t outCap) {
  if (off >= len) return 0;
  const size_t n = len - off < step ? len - off : step;
  if (outCap < n + 1) return 0;
  out[0] = static_cast<uint8_t>((seq & FRAG_SEQ) | (off == 0 ? FRAG_FIRST : 0) | (off + n == len ? FRAG_LAST : 0));
  memcpy(out + 1, msg + off, n);
  off += n;
  seq = static_cast<uint8_t>((seq + 1) & FRAG_SEQ);
  return n + 1;
}

void MsgRing::put(const uint8_t* src, const size_t n) {
  const size_t first = n < cap - head ? n : cap - head;
  memcpy(buf + head, src, first);
  if (n > first) memcpy(buf, src + first, n - first);
  head = (head + n) % cap;
  used += n;
}

void MsgRing::get(uint8_t* dst, const size_t n) {
  const size_t first = n < cap - tail ? n : cap - tail;
  if (dst) {
    memcpy(dst, buf + tail, first);
    if (n > first) memcpy(dst + first, buf, n - first);
  }
  tail = (tail + n) % cap;
  used -= n;
}

bool MsgRing::push(const uint8_t* msg, const size_t len) {
  if (len == 0 || len > MAX_PAYLOAD || len + 2 > cap - used) return false;
  const uint8_t hdr[2] = {static_cast<uint8_t>(len >> 8), static_cast<uint8_t>(len)};
  put(hdr, 2);
  put(msg, len);
  ++records;
  return true;
}

size_t MsgRing::pop(uint8_t* out, const size_t outCap) {
  if (used < 2) return 0;
  uint8_t hdr[2];
  get(hdr, 2);
  const size_t len = static_cast<size_t>(hdr[0]) << 8 | hdr[1];
  --records;
  if (len > outCap) {
    get(nullptr, len);
    return 0;
  }
  get(out, len);
  return len;
}

}  // namespace agentlink

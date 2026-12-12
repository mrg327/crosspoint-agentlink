#include "AgentLink/Cbor.h"

#include <cstring>

namespace agentlink {

CborType CborReader::peek() const {
  if (failed || p >= end) return CborType::Invalid;
  switch (*p >> 5) {
    case 0:
      return CborType::Uint;
    case 1:
      return CborType::Nint;
    case 2:
      return CborType::Bytes;
    case 3:
      return CborType::Text;
    case 4:
      return CborType::Array;
    case 5:
      return CborType::Map;
    case 7:
      return CborType::Simple;
    default:
      return CborType::Invalid;  // tags are not used by the protocol
  }
}

bool CborReader::head(uint8_t& major, uint64_t& arg) {
  if (failed || p >= end) return fail();
  const uint8_t ib = *p++;
  major = ib >> 5;
  const uint8_t ai = ib & 0x1F;
  if (ai < 24) {
    arg = ai;
    return true;
  }
  int n;
  switch (ai) {
    case 24:
      n = 1;
      break;
    case 25:
      n = 2;
      break;
    case 26:
      n = 4;
      break;
    case 27:
      n = 8;
      break;
    default:
      return fail();  // indefinite lengths and reserved values
  }
  if (end - p < n) return fail();
  arg = 0;
  for (int i = 0; i < n; ++i) arg = (arg << 8) | *p++;
  return true;
}

bool CborReader::readUint(uint64_t& v) {
  uint8_t major;
  if (!head(major, v)) return false;
  return major == 0 || fail();
}

bool CborReader::readInt(int64_t& v) {
  uint8_t major;
  uint64_t arg;
  if (!head(major, arg)) return false;
  if (arg > static_cast<uint64_t>(INT64_MAX)) return fail();
  if (major == 0) {
    v = static_cast<int64_t>(arg);
    return true;
  }
  if (major == 1) {
    v = -1 - static_cast<int64_t>(arg);
    return true;
  }
  return fail();
}

bool CborReader::readBool(bool& v) {
  if (failed || p >= end) return fail();
  if (*p == 0xF4 || *p == 0xF5) {
    v = *p++ == 0xF5;
    return true;
  }
  return fail();
}

bool CborReader::readText(const char*& s, size_t& len) {
  uint8_t major;
  uint64_t n;
  if (!head(major, n)) return false;
  if (major != 3 || n > static_cast<uint64_t>(end - p)) return fail();
  s = reinterpret_cast<const char*>(p);
  len = static_cast<size_t>(n);
  p += n;
  return true;
}

bool CborReader::readBytes(const uint8_t*& s, size_t& len) {
  uint8_t major;
  uint64_t n;
  if (!head(major, n)) return false;
  if (major != 2 || n > static_cast<uint64_t>(end - p)) return fail();
  s = p;
  len = static_cast<size_t>(n);
  p += n;
  return true;
}

bool CborReader::readArray(size_t& count) {
  uint8_t major;
  uint64_t n;
  if (!head(major, n)) return false;
  if (major != 4 || n > static_cast<uint64_t>(end - p)) return fail();
  count = static_cast<size_t>(n);
  return true;
}

bool CborReader::readMap(size_t& count) {
  uint8_t major;
  uint64_t n;
  if (!head(major, n)) return false;
  if (major != 5 || n > static_cast<uint64_t>(end - p)) return fail();
  count = static_cast<size_t>(n);
  return true;
}

bool CborReader::skip() {
  // Items still to skip at each open level; no recursion.
  uint64_t pending[MAX_DEPTH];
  int depth = 0;
  pending[0] = 1;
  while (true) {
    while (depth >= 0 && pending[depth] == 0) --depth;
    if (depth < 0) return true;
    --pending[depth];
    uint8_t major;
    uint64_t arg;
    if (!head(major, arg)) return false;
    switch (major) {
      case 0:
      case 1:
      case 7:
        break;
      case 2:
      case 3:
        if (arg > static_cast<uint64_t>(end - p)) return fail();
        p += arg;
        break;
      case 4:
      case 5: {
        const uint64_t items = major == 5 ? arg * 2 : arg;
        if (items > static_cast<uint64_t>(end - p)) return fail();
        if (items == 0) break;
        if (depth + 1 >= MAX_DEPTH) return fail();
        pending[++depth] = items;
        break;
      }
      default:
        return fail();
    }
  }
}

void CborWriter::put(const uint8_t b) {
  if (len >= cap) {
    failed = true;
    return;
  }
  buf[len++] = b;
}

void CborWriter::head(const uint8_t major, const uint64_t v) {
  const uint8_t m = static_cast<uint8_t>(major << 5);
  if (v < 24) {
    put(m | static_cast<uint8_t>(v));
  } else if (v <= 0xFF) {
    put(m | 24);
    put(static_cast<uint8_t>(v));
  } else if (v <= 0xFFFF) {
    put(m | 25);
    put(static_cast<uint8_t>(v >> 8));
    put(static_cast<uint8_t>(v));
  } else if (v <= 0xFFFFFFFFull) {
    put(m | 26);
    for (int s = 24; s >= 0; s -= 8) put(static_cast<uint8_t>(v >> s));
  } else {
    put(m | 27);
    for (int s = 56; s >= 0; s -= 8) put(static_cast<uint8_t>(v >> s));
  }
}

void CborWriter::text(const char* s, const size_t n) {
  head(3, n);
  for (size_t i = 0; i < n; ++i) put(static_cast<uint8_t>(s[i]));
}

void CborWriter::text(const char* s) { text(s, strlen(s)); }

void CborWriter::bytes(const uint8_t* s, const size_t n) {
  head(2, n);
  for (size_t i = 0; i < n; ++i) put(s[i]);
}

uint8_t* CborWriter::bytesHead(const size_t n) {
  head(2, n);
  if (failed || n > cap - len) {
    failed = true;
    return nullptr;
  }
  uint8_t* at = buf + len;
  len += n;
  return at;
}

}  // namespace agentlink

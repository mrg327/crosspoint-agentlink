#pragma once

#include <cstddef>
#include <cstdint>

// The CBOR subset the protocol uses (RFC 8949, definite lengths only): unsigned and negative
// integers, text and byte strings, arrays, maps, false/true/null. No heap: the reader walks a
// caller's buffer and returns views into it; the writer fills a caller's buffer.
namespace agentlink {

enum class CborType : uint8_t { Uint, Nint, Bytes, Text, Array, Map, Simple, Invalid };

class CborReader {
 public:
  CborReader(const uint8_t* data, size_t len) : p(data), end(data + len) {}

  bool ok() const { return !failed; }
  bool atEnd() const { return p >= end; }
  size_t offset(const uint8_t* base) const { return static_cast<size_t>(p - base); }
  CborType peek() const;

  bool readUint(uint64_t& v);
  bool readInt(int64_t& v);
  bool readBool(bool& v);
  // A view into the buffer; not NUL-terminated.
  bool readText(const char*& s, size_t& len);
  bool readBytes(const uint8_t*& s, size_t& len);
  bool readArray(size_t& count);
  bool readMap(size_t& count);
  // Skips one whole item (nested up to MAX_DEPTH).
  bool skip();

  static constexpr int MAX_DEPTH = 16;

 private:
  bool head(uint8_t& major, uint64_t& arg);
  bool fail() {
    failed = true;
    return false;
  }

  const uint8_t* p;
  const uint8_t* end;
  bool failed = false;
};

class CborWriter {
 public:
  CborWriter(uint8_t* buf, size_t cap) : buf(buf), cap(cap) {}

  bool ok() const { return !failed; }
  size_t size() const { return len; }

  void uint(uint64_t v) { head(0, v); }
  void sint(int64_t v) {
    if (v >= 0) {
      head(0, static_cast<uint64_t>(v));
    } else {
      head(1, static_cast<uint64_t>(-1 - v));
    }
  }
  void text(const char* s, size_t n);
  void text(const char* s);
  void bytes(const uint8_t* s, size_t n);
  // A bstr head for n bytes; returns where they go (the caller fills them), or nullptr if they do
  // not fit.
  uint8_t* bytesHead(size_t n);
  void array(size_t n) { head(4, n); }
  void map(size_t n) { head(5, n); }
  void boolean(bool v) { put(v ? 0xF5 : 0xF4); }

 private:
  void head(uint8_t major, uint64_t v);
  void put(uint8_t b);

  uint8_t* buf;
  size_t cap;
  size_t len = 0;
  bool failed = false;
};

}  // namespace agentlink

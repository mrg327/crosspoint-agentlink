#pragma once
// A small CBOR value tree for scenarios: parse diagnostic notation (RFC 8949 section 8) into bytes,
// decode bytes back, print them, and match a pattern as a recursive subset.

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace sim {

struct CValue {
  enum class Kind { Int, Bytes, Text, Array, Map, Bool, Null, Float };
  Kind kind = Kind::Null;
  int64_t i = 0;  // Int; Bool as 0/1
  double f = 0;
  std::string s;  // Text, Bytes
  std::vector<CValue> items;                     // Array
  std::vector<std::pair<CValue, CValue>> pairs;  // Map

  bool equals(const CValue& o) const;
};

// Diagnostic notation: ints, text "..", h'hex', [..], {..}, true, false, null, floats. A bare word
// (letters, digits, _ . -) is read as text, so {key: 1} works. Returns false and sets `err`.
bool parseDiag(const std::string& text, CValue& out, std::string& err);

std::vector<uint8_t> encodeCbor(const CValue& v);
bool decodeCbor(const uint8_t* data, size_t len, CValue& out, std::string& err);
std::string toDiag(const CValue& v);

// True when `actual` contains `pattern`: maps need every pattern key with a matching value, arrays
// match by position (the actual one may be longer), everything else must be equal.
bool matchSubset(const CValue& pattern, const CValue& actual);

// Envelope helpers (keys: 0 type, 1 id, 2 re, 3 body). Null pointer when absent.
const CValue* mapGet(const CValue& map, int64_t key);

// Message type names, as the protocol spells them ("hello", "attention", "cmd", ...).
// typeId returns -1 for an unknown name; a plain number is accepted too.
int typeId(const std::string& nameOrNumber);
std::string typeName(int id);

}  // namespace sim

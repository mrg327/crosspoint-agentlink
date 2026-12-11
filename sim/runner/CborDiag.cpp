#include "CborDiag.h"

#include <AgentLink/agentlink_names.h>

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace sim {

bool CValue::equals(const CValue& o) const {
  if (kind != o.kind) return false;
  switch (kind) {
    case Kind::Int:
    case Kind::Bool:
      return i == o.i;
    case Kind::Float:
      return f == o.f;
    case Kind::Bytes:
    case Kind::Text:
      return s == o.s;
    case Kind::Null:
      return true;
    case Kind::Array:
      if (items.size() != o.items.size()) return false;
      for (size_t k = 0; k < items.size(); ++k) {
        if (!items[k].equals(o.items[k])) return false;
      }
      return true;
    case Kind::Map:
      if (pairs.size() != o.pairs.size()) return false;
      for (size_t k = 0; k < pairs.size(); ++k) {
        if (!pairs[k].first.equals(o.pairs[k].first) || !pairs[k].second.equals(o.pairs[k].second)) return false;
      }
      return true;
  }
  return false;
}

// ---- Parser -----------------------------------------------------------------------------------
namespace {

struct Parser {
  const std::string& t;
  size_t p = 0;
  std::string err;

  explicit Parser(const std::string& text) : t(text) {}

  void ws() {
    while (p < t.size() && isspace(static_cast<unsigned char>(t[p]))) ++p;
  }
  bool fail(const std::string& m) {
    if (err.empty()) err = m + " at column " + std::to_string(p + 1);
    return false;
  }
  static bool wordChar(char c) { return isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '.' || c == '-'; }

  bool value(CValue& out) {
    ws();
    if (p >= t.size()) return fail("value expected");
    const char c = t[p];
    if (c == '{') return map(out);
    if (c == '[') return array(out);
    if (c == '"') return text(out);
    if (c == 'h' && p + 1 < t.size() && t[p + 1] == '\'') return hex(out);
    if (isdigit(static_cast<unsigned char>(c)) || c == '-' || c == '+') return number(out);
    if (wordChar(c)) return word(out);
    return fail(std::string("unexpected '") + c + "'");
  }

  bool word(CValue& out) {
    const size_t start = p;
    while (p < t.size() && wordChar(t[p])) ++p;
    const std::string w = t.substr(start, p - start);
    if (w == "true" || w == "false") {
      out.kind = CValue::Kind::Bool;
      out.i = w == "true";
    } else if (w == "null") {
      out.kind = CValue::Kind::Null;
    } else {
      out.kind = CValue::Kind::Text;
      out.s = w;
    }
    return true;
  }

  bool number(CValue& out) {
    const size_t start = p;
    if (t[p] == '-' || t[p] == '+') ++p;
    bool isFloat = false;
    if (p + 1 < t.size() && t[p] == '0' && (t[p + 1] == 'x' || t[p + 1] == 'X')) {
      p += 2;
      while (p < t.size() && isxdigit(static_cast<unsigned char>(t[p]))) ++p;
    } else {
      while (p < t.size() && (isdigit(static_cast<unsigned char>(t[p])) || t[p] == '.' || t[p] == 'e' ||
                              t[p] == 'E' || ((t[p] == '-' || t[p] == '+') && (t[p - 1] == 'e' || t[p - 1] == 'E')))) {
        if (!isdigit(static_cast<unsigned char>(t[p]))) isFloat = true;
        ++p;
      }
    }
    const std::string n = t.substr(start, p - start);
    if (isFloat) {
      out.kind = CValue::Kind::Float;
      out.f = strtod(n.c_str(), nullptr);
    } else {
      out.kind = CValue::Kind::Int;
      out.i = static_cast<int64_t>(strtoll(n.c_str(), nullptr, 0));
    }
    return true;
  }

  bool text(CValue& out) {
    ++p;
    out.kind = CValue::Kind::Text;
    out.s.clear();
    while (p < t.size() && t[p] != '"') {
      if (t[p] == '\\' && p + 1 < t.size()) {
        ++p;
        const char e = t[p];
        out.s += e == 'n' ? '\n' : e == 't' ? '\t' : e == 'r' ? '\r' : e;
      } else {
        out.s += t[p];
      }
      ++p;
    }
    if (p >= t.size()) return fail("unterminated text");
    ++p;
    return true;
  }

  bool hex(CValue& out) {
    p += 2;
    out.kind = CValue::Kind::Bytes;
    out.s.clear();
    std::string digits;
    while (p < t.size() && t[p] != '\'') {
      if (isxdigit(static_cast<unsigned char>(t[p]))) digits += t[p];
      else if (!isspace(static_cast<unsigned char>(t[p]))) return fail("bad hex digit");
      ++p;
    }
    if (p >= t.size()) return fail("unterminated h'..'");
    ++p;
    if (digits.size() % 2) return fail("odd number of hex digits");
    for (size_t k = 0; k < digits.size(); k += 2) {
      out.s += static_cast<char>(strtol(digits.substr(k, 2).c_str(), nullptr, 16));
    }
    return true;
  }

  bool array(CValue& out) {
    ++p;
    out.kind = CValue::Kind::Array;
    ws();
    if (p < t.size() && t[p] == ']') return ++p, true;
    for (;;) {
      CValue v;
      if (!value(v)) return false;
      out.items.push_back(std::move(v));
      ws();
      if (p < t.size() && t[p] == ',') {
        ++p;
        ws();
        if (p < t.size() && t[p] == ']') return ++p, true;
        continue;
      }
      if (p < t.size() && t[p] == ']') return ++p, true;
      return fail("',' or ']' expected");
    }
  }

  bool map(CValue& out) {
    ++p;
    out.kind = CValue::Kind::Map;
    ws();
    if (p < t.size() && t[p] == '}') return ++p, true;
    for (;;) {
      CValue k, v;
      if (!value(k)) return false;
      ws();
      if (p >= t.size() || t[p] != ':') return fail("':' expected");
      ++p;
      if (!value(v)) return false;
      out.pairs.emplace_back(std::move(k), std::move(v));
      ws();
      if (p < t.size() && t[p] == ',') {
        ++p;
        ws();
        if (p < t.size() && t[p] == '}') return ++p, true;
        continue;
      }
      if (p < t.size() && t[p] == '}') return ++p, true;
      return fail("',' or '}' expected");
    }
  }
};

void head(std::vector<uint8_t>& out, uint8_t major, uint64_t n) {
  const uint8_t m = static_cast<uint8_t>(major << 5);
  if (n < 24) {
    out.push_back(m | static_cast<uint8_t>(n));
  } else if (n <= 0xFF) {
    out.push_back(m | 24);
    out.push_back(static_cast<uint8_t>(n));
  } else if (n <= 0xFFFF) {
    out.push_back(m | 25);
    for (int s = 8; s >= 0; s -= 8) out.push_back(static_cast<uint8_t>(n >> s));
  } else if (n <= 0xFFFFFFFFull) {
    out.push_back(m | 26);
    for (int s = 24; s >= 0; s -= 8) out.push_back(static_cast<uint8_t>(n >> s));
  } else {
    out.push_back(m | 27);
    for (int s = 56; s >= 0; s -= 8) out.push_back(static_cast<uint8_t>(n >> s));
  }
}

// ---- Decoder ----------------------------------------------------------------------------------
struct Decoder {
  const uint8_t* d;
  size_t n;
  size_t p = 0;
  std::string err;

  bool fail(const char* m) {
    if (err.empty()) err = m;
    return false;
  }
  bool uintArg(uint8_t info, uint64_t& v) {
    if (info < 24) return v = info, true;
    const int bytes = info == 24 ? 1 : info == 25 ? 2 : info == 26 ? 4 : info == 27 ? 8 : 0;
    if (!bytes || p + bytes > n) return fail("bad length");
    v = 0;
    for (int k = 0; k < bytes; ++k) v = (v << 8) | d[p++];
    return true;
  }
  bool value(CValue& out, int depth) {
    if (depth > 32) return fail("too deep");
    if (p >= n) return fail("truncated");
    const uint8_t b = d[p++];
    const uint8_t major = b >> 5, info = b & 31;
    if (major == 7) {
      if (info == 20 || info == 21) return out.kind = CValue::Kind::Bool, out.i = info == 21, true;
      if (info == 22 || info == 23) return out.kind = CValue::Kind::Null, true;
      if (info == 26 || info == 27) {
        uint64_t raw;
        if (!uintArg(info, raw)) return false;
        out.kind = CValue::Kind::Float;
        if (info == 26) {
          uint32_t r32 = static_cast<uint32_t>(raw);
          float f;
          memcpy(&f, &r32, 4);
          out.f = f;
        } else {
          memcpy(&out.f, &raw, 8);
        }
        return true;
      }
      return fail("unsupported simple value");
    }
    uint64_t v;
    if (!uintArg(info, v)) return false;
    switch (major) {
      case 0:
        out.kind = CValue::Kind::Int;
        out.i = static_cast<int64_t>(v);
        return true;
      case 1:
        out.kind = CValue::Kind::Int;
        out.i = -1 - static_cast<int64_t>(v);
        return true;
      case 2:
      case 3:
        if (p + v > n) return fail("truncated string");
        out.kind = major == 2 ? CValue::Kind::Bytes : CValue::Kind::Text;
        out.s.assign(reinterpret_cast<const char*>(d + p), v);
        p += v;
        return true;
      case 4:
        out.kind = CValue::Kind::Array;
        for (uint64_t k = 0; k < v; ++k) {
          CValue e;
          if (!value(e, depth + 1)) return false;
          out.items.push_back(std::move(e));
        }
        return true;
      case 5:
        out.kind = CValue::Kind::Map;
        for (uint64_t k = 0; k < v; ++k) {
          CValue key, val;
          if (!value(key, depth + 1) || !value(val, depth + 1)) return false;
          out.pairs.emplace_back(std::move(key), std::move(val));
        }
        return true;
      default:
        return fail("tags are not supported");
    }
  }
};

void quote(std::string& out, const std::string& s) {
  out += '"';
  for (const char c : s) {
    if (c == '"' || c == '\\') out += '\\';
    out += c == '\n' ? std::string("\\n") : std::string(1, c);
  }
  out += '"';
}

void diag(std::string& out, const CValue& v) {
  char buf[40];
  switch (v.kind) {
    case CValue::Kind::Int:
      out += std::to_string(v.i);
      break;
    case CValue::Kind::Bool:
      out += v.i ? "true" : "false";
      break;
    case CValue::Kind::Null:
      out += "null";
      break;
    case CValue::Kind::Float:
      snprintf(buf, sizeof(buf), "%g", v.f);
      out += buf;
      if (!strpbrk(buf, ".eEn")) out += ".0";
      break;
    case CValue::Kind::Text:
      quote(out, v.s);
      break;
    case CValue::Kind::Bytes:
      out += "h'";
      for (const char c : v.s) {
        snprintf(buf, sizeof(buf), "%02x", static_cast<uint8_t>(c));
        out += buf;
      }
      out += '\'';
      break;
    case CValue::Kind::Array:
      out += '[';
      for (size_t k = 0; k < v.items.size(); ++k) {
        if (k) out += ", ";
        diag(out, v.items[k]);
      }
      out += ']';
      break;
    case CValue::Kind::Map:
      out += '{';
      for (size_t k = 0; k < v.pairs.size(); ++k) {
        if (k) out += ", ";
        diag(out, v.pairs[k].first);
        out += ": ";
        diag(out, v.pairs[k].second);
      }
      out += '}';
      break;
  }
}

struct TypeName {
  const char* name;
  int id;
};
const TypeName TYPES[] = {
    {"hello", AL_MT_HELLO},   {"welcome", AL_MT_WELCOME},       {"snapshot", AL_MT_SNAPSHOT},
    {"session_upd", AL_MT_SESSION_UPD},                          {"gone", AL_MT_GONE},
    {"attention", AL_MT_ATTENTION},                              {"clear", AL_MT_CLEAR},
    {"cmd", AL_MT_CMD},       {"result", AL_MT_RESULT},         {"detail", AL_MT_DETAIL},
    {"cfg", AL_MT_CFG},       {"batt", AL_MT_BATT},             {"ping", AL_MT_PING},
    {"pong", AL_MT_PONG},     {"log", AL_MT_LOG},               {"kb_start", 20},
    {"kb_stroke", 21},        {"kb_cands", 22},                 {"usage", 23},
    {"fw_begin", 24},         {"fw_chunk", 25},                 {"fw_ack", 26},
    {"power", 27},            {"graph", 28},                    {"kb_replies", 32},
    {"kb_text", 33},
};

}  // namespace

bool parseDiag(const std::string& text, CValue& out, std::string& err) {
  Parser ps(text);
  out = CValue();
  if (!ps.value(out)) {
    err = ps.err;
    return false;
  }
  ps.ws();
  if (ps.p != text.size()) {
    err = "unexpected text after the value, at column " + std::to_string(ps.p + 1);
    return false;
  }
  return true;
}

std::vector<uint8_t> encodeCbor(const CValue& v) {
  std::vector<uint8_t> out;
  switch (v.kind) {
    case CValue::Kind::Int:
      if (v.i >= 0) head(out, 0, static_cast<uint64_t>(v.i));
      else head(out, 1, static_cast<uint64_t>(-1 - v.i));
      break;
    case CValue::Kind::Bytes:
    case CValue::Kind::Text:
      head(out, v.kind == CValue::Kind::Bytes ? 2 : 3, v.s.size());
      out.insert(out.end(), v.s.begin(), v.s.end());
      break;
    case CValue::Kind::Array:
      head(out, 4, v.items.size());
      for (const auto& e : v.items) {
        const auto b = encodeCbor(e);
        out.insert(out.end(), b.begin(), b.end());
      }
      break;
    case CValue::Kind::Map:
      head(out, 5, v.pairs.size());
      for (const auto& kv : v.pairs) {
        const auto k = encodeCbor(kv.first), b = encodeCbor(kv.second);
        out.insert(out.end(), k.begin(), k.end());
        out.insert(out.end(), b.begin(), b.end());
      }
      break;
    case CValue::Kind::Bool:
      out.push_back(v.i ? 0xF5 : 0xF4);
      break;
    case CValue::Kind::Null:
      out.push_back(0xF6);
      break;
    case CValue::Kind::Float: {
      uint64_t raw;
      memcpy(&raw, &v.f, 8);
      out.push_back(0xFB);
      for (int s = 56; s >= 0; s -= 8) out.push_back(static_cast<uint8_t>(raw >> s));
      break;
    }
  }
  return out;
}

bool decodeCbor(const uint8_t* data, size_t len, CValue& out, std::string& err) {
  Decoder dec{data, len};
  out = CValue();
  if (!dec.value(out, 0)) {
    err = dec.err;
    return false;
  }
  if (dec.p != len) {
    err = "trailing bytes";
    return false;
  }
  return true;
}

std::string toDiag(const CValue& v) {
  std::string s;
  diag(s, v);
  return s;
}

bool matchSubset(const CValue& pattern, const CValue& actual) {
  if (pattern.kind == CValue::Kind::Map && actual.kind == CValue::Kind::Map) {
    for (const auto& pk : pattern.pairs) {
      bool found = false;
      for (const auto& ak : actual.pairs) {
        if (pk.first.equals(ak.first) && matchSubset(pk.second, ak.second)) {
          found = true;
          break;
        }
      }
      if (!found) return false;
    }
    return true;
  }
  if (pattern.kind == CValue::Kind::Array && actual.kind == CValue::Kind::Array) {
    if (pattern.items.size() > actual.items.size()) return false;
    for (size_t k = 0; k < pattern.items.size(); ++k) {
      if (!matchSubset(pattern.items[k], actual.items[k])) return false;
    }
    return true;
  }
  return pattern.equals(actual);
}

const CValue* mapGet(const CValue& map, int64_t key) {
  if (map.kind != CValue::Kind::Map) return nullptr;
  for (const auto& kv : map.pairs) {
    if (kv.first.kind == CValue::Kind::Int && kv.first.i == key) return &kv.second;
  }
  return nullptr;
}

int typeId(const std::string& nameOrNumber) {
  if (nameOrNumber.empty()) return -1;
  if (isdigit(static_cast<unsigned char>(nameOrNumber[0]))) return atoi(nameOrNumber.c_str());
  for (const auto& t : TYPES) {
    if (nameOrNumber == t.name) return t.id;
  }
  return -1;
}

std::string typeName(int id) {
  for (const auto& t : TYPES) {
    if (t.id == id) return t.name;
  }
  return std::to_string(id);
}

}  // namespace sim

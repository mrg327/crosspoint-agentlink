#pragma once
// Arduino String over std::string: enough for the firmware compiled into the sim and ArduinoJson.
#include <cstdlib>
#include <string>

#include "Print.h"

class String {
 public:
  String() = default;
  String(const char* s) : s_(s ? s : "") {}
  String(const char* s, size_t n) : s_(s ? std::string(s, n) : std::string()) {}
  explicit String(const std::string& s) : s_(s) {}  // explicit as Arduino has none: no ambiguity
  String(char c) : s_(1, c) {}
  String(int v, unsigned char base = 10) : s_(fmt(v, base)) {}
  String(unsigned v, unsigned char base = 10) : s_(fmtU(v, base)) {}
  String(long v, unsigned char base = 10) : s_(fmt(v, base)) {}
  String(unsigned long v, unsigned char base = 10) : s_(fmtU(v, base)) {}
  String(long long v) : s_(std::to_string(v)) {}
  String(unsigned long long v) : s_(std::to_string(v)) {}
  String(float v, unsigned char d = 2) : s_(fmtF(v, d)) {}
  String(double v, unsigned char d = 2) : s_(fmtF(v, d)) {}

  const char* c_str() const { return s_.c_str(); }
  unsigned int length() const { return static_cast<unsigned int>(s_.size()); }
  bool isEmpty() const { return s_.empty(); }
  char operator[](unsigned int i) const { return i < s_.size() ? s_[i] : 0; }
  char& operator[](unsigned int i) { return s_[i]; }
  char charAt(unsigned int i) const { return (*this)[i]; }
  void setCharAt(unsigned int i, char c) {
    if (i < s_.size()) s_[i] = c;
  }
  bool reserve(unsigned int n) {
    s_.reserve(n);
    return true;
  }
  bool concat(const String& o) {
    s_ += o.s_;
    return true;
  }
  bool concat(const char* p) {
    if (p) s_ += p;
    return true;
  }
  bool concat(const char* p, unsigned int n) {
    if (p) s_.append(p, n);
    return true;
  }
  bool concat(char c) {
    s_ += c;
    return true;
  }
  String& operator+=(const String& o) {
    s_ += o.s_;
    return *this;
  }
  String& operator+=(const char* p) {
    concat(p);
    return *this;
  }
  String& operator+=(char c) {
    s_ += c;
    return *this;
  }
  String& operator+=(int v) { return *this += String(v); }
  String& operator+=(unsigned v) { return *this += String(v); }
  String& operator+=(long v) { return *this += String(v); }
  String& operator+=(unsigned long v) { return *this += String(v); }
  friend String operator+(String a, const String& b) { return a += b; }
  friend String operator+(String a, const char* b) { return a += b; }
  friend String operator+(const char* a, const String& b) { return String(a) += b; }
  friend String operator+(String a, char b) { return a += b; }
  bool operator==(const String& o) const { return s_ == o.s_; }
  bool operator==(const char* p) const { return s_ == (p ? p : ""); }
  bool operator!=(const String& o) const { return s_ != o.s_; }
  bool operator!=(const char* p) const { return !(*this == p); }
  bool operator<(const String& o) const { return s_ < o.s_; }
  bool equals(const String& o) const { return s_ == o.s_; }
  bool equalsIgnoreCase(const String& o) const {
    if (o.s_.size() != s_.size()) return false;
    for (size_t i = 0; i < s_.size(); ++i)
      if (tolower(static_cast<unsigned char>(s_[i])) != tolower(static_cast<unsigned char>(o.s_[i]))) return false;
    return true;
  }
  bool startsWith(const String& p) const { return s_.rfind(p.s_, 0) == 0; }
  bool endsWith(const String& p) const {
    return s_.size() >= p.s_.size() && s_.compare(s_.size() - p.s_.size(), p.s_.size(), p.s_) == 0;
  }
  int indexOf(char c, unsigned int from = 0) const { return pos(s_.find(c, from)); }
  int indexOf(const String& p, unsigned int from = 0) const { return pos(s_.find(p.s_, from)); }
  int lastIndexOf(char c) const { return pos(s_.rfind(c)); }
  int lastIndexOf(const String& p) const { return pos(s_.rfind(p.s_)); }
  String substring(unsigned int b) const { return b < s_.size() ? String(s_.substr(b)) : String(); }
  String substring(unsigned int b, unsigned int e) const {
    if (b > e) std::swap(b, e);
    return b < s_.size() ? String(s_.substr(b, e - b)) : String();
  }
  void replace(const String& from, const String& to) {
    if (from.s_.empty()) return;
    size_t p = 0;
    while ((p = s_.find(from.s_, p)) != std::string::npos) {
      s_.replace(p, from.s_.size(), to.s_);
      p += to.s_.size();
    }
  }
  void replace(char from, char to) {
    for (auto& c : s_)
      if (c == from) c = to;
  }
  void remove(unsigned int i) {
    if (i < s_.size()) s_.erase(i);
  }
  void remove(unsigned int i, unsigned int n) {
    if (i < s_.size()) s_.erase(i, n);
  }
  void trim() {
    size_t b = s_.find_first_not_of(" \t\r\n");
    size_t e = s_.find_last_not_of(" \t\r\n");
    s_ = b == std::string::npos ? std::string() : s_.substr(b, e - b + 1);
  }
  void toLowerCase() {
    for (auto& c : s_) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
  }
  void toUpperCase() {
    for (auto& c : s_) c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
  }
  long toInt() const { return strtol(s_.c_str(), nullptr, 10); }
  float toFloat() const { return strtof(s_.c_str(), nullptr); }
  double toDouble() const { return strtod(s_.c_str(), nullptr); }
  void getBytes(unsigned char* buf, unsigned int n, unsigned int from = 0) const {
    if (!n) return;
    size_t k = from < s_.size() ? std::min<size_t>(n - 1, s_.size() - from) : 0;
    if (k) memcpy(buf, s_.data() + from, k);
    buf[k] = 0;
  }
  void toCharArray(char* buf, unsigned int n, unsigned int from = 0) const {
    getBytes(reinterpret_cast<unsigned char*>(buf), n, from);
  }
  const char* begin() const { return s_.data(); }
  const char* end() const { return s_.data() + s_.size(); }
  void clear() { s_.clear(); }
  const std::string& std() const { return s_; }

 private:
  static int pos(size_t p) { return p == std::string::npos ? -1 : static_cast<int>(p); }
  static std::string fmt(long v, unsigned char base) {
    if (base == 10) return std::to_string(v);
    return v < 0 ? "-" + fmtU(static_cast<unsigned long>(-v), base) : fmtU(static_cast<unsigned long>(v), base);
  }
  static std::string fmtU(unsigned long v, unsigned char base) {
    if (base < 2 || base > 36) base = 10;
    std::string out;
    do {
      int d = static_cast<int>(v % base);
      out.insert(out.begin(), static_cast<char>(d < 10 ? '0' + d : 'a' + d - 10));
      v /= base;
    } while (v);
    return out;
  }
  static std::string fmtF(double v, unsigned char d) {
    char b[64];
    snprintf(b, sizeof b, "%.*f", d, v);
    return b;
  }
  std::string s_;
};

inline size_t Print::print(const String& s) { return write(s.c_str(), s.length()); }

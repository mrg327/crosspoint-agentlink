#pragma once
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

class String;

class Print {
 public:
  virtual ~Print() = default;
  virtual size_t write(uint8_t c) = 0;
  virtual size_t write(const uint8_t* buf, size_t len) {
    size_t n = 0;
    while (len--) n += write(*buf++);
    return n;
  }
  size_t write(const char* s) { return s ? write(reinterpret_cast<const uint8_t*>(s), strlen(s)) : 0; }
  size_t write(const char* buf, size_t len) { return write(reinterpret_cast<const uint8_t*>(buf), len); }

  size_t print(const char* s) { return write(s); }
  size_t print(char c) { return write(static_cast<uint8_t>(c)); }
  size_t print(const String& s);
  size_t print(int v, int base = 10) { return print(static_cast<long>(v), base); }
  size_t print(unsigned v, int base = 10) { return print(static_cast<unsigned long>(v), base); }
  size_t print(long v, int base = 10) {
    char b[34];
    snprintf(b, sizeof b, base == 16 ? "%lx" : "%ld", v);
    return write(b);
  }
  size_t print(unsigned long v, int base = 10) {
    char b[34];
    snprintf(b, sizeof b, base == 16 ? "%lx" : "%lu", v);
    return write(b);
  }
  size_t print(long long v, int = 10) {
    char b[34];
    snprintf(b, sizeof b, "%lld", v);
    return write(b);
  }
  size_t print(unsigned long long v, int = 10) {
    char b[34];
    snprintf(b, sizeof b, "%llu", v);
    return write(b);
  }
  size_t print(double v, int digits = 2) {
    char b[64];
    snprintf(b, sizeof b, "%.*f", digits, v);
    return write(b);
  }
  template <class T>
  size_t println(const T& v) {
    return print(v) + println();
  }
  template <class T>
  size_t println(const T& v, int f) {
    return print(v, f) + println();
  }
  size_t println() { return write("\r\n"); }

  size_t printf(const char* fmt, ...) __attribute__((format(printf, 2, 3))) {
    char stack[256];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(stack, sizeof stack, fmt, ap);
    va_end(ap);
    if (n < 0) return 0;
    if (static_cast<size_t>(n) < sizeof stack) return write(stack, n);
    char* heap = new char[n + 1];
    va_start(ap, fmt);
    vsnprintf(heap, n + 1, fmt, ap);
    va_end(ap);
    size_t w = write(heap, n);
    delete[] heap;
    return w;
  }
  virtual void flush() {}
};

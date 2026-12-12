// The Arduino core minus pins (sim/input owns pins, ADC and interrupts).
#include <Arduino.h>

#include <random>
#include <stdexcept>

#include "SimHost.h"

HardwareSerial Serial;
HardwareSerial Serial0;
HardwareSerial Serial1;
EspClass ESP;

unsigned long millis() { return sim::nowMs(); }
unsigned long micros() { return static_cast<unsigned long>(sim::nowUs()); }
// Firmware delays advance the virtual clock; they are short and part of the device's timing.
void delay(unsigned long ms) { sim::advanceMs(static_cast<uint32_t>(ms)); }
void delayMicroseconds(unsigned int us) { sim::advanceUs(us); }
void sim_delay_us(unsigned us) { sim::advanceUs(us); }
void yield() {}

namespace {
std::mt19937& rng() {
  static std::mt19937 r(12345);  // fixed: runs are repeatable
  return r;
}
}  // namespace
long random(long max) { return max > 0 ? static_cast<long>(rng()() % static_cast<unsigned long>(max)) : 0; }
long random(long min, long max) { return max > min ? min + random(max - min) : min; }
void randomSeed(unsigned long) {}
uint32_t esp_random() { return rng()(); }

size_t Stream::readBytes(uint8_t* buf, size_t len) {
  size_t n = 0;
  while (n < len) {
    int c = read();
    if (c < 0) break;
    buf[n++] = static_cast<uint8_t>(c);
  }
  return n;
}
String Stream::readStringUntil(char terminator) {
  String out;
  for (int c = read(); c >= 0 && c != terminator; c = read()) out += static_cast<char>(c);
  return out;
}

size_t HardwareSerial::write(uint8_t c) {
  if (c == '\n') {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    sim::logLine(line.c_str());
    line.clear();
  } else {
    line.push_back(static_cast<char>(c));
  }
  return 1;
}
size_t HardwareSerial::write(const uint8_t* buf, size_t len) {
  for (size_t i = 0; i < len; ++i) write(buf[i]);
  return len;
}

void EspClass::restart() {
  sim::logLine("ESP.restart()");
  throw std::runtime_error("ESP.restart() called");
}

bool setCpuFrequencyMhz(uint32_t) { return true; }
uint32_t getCpuFrequencyMhz() { return 160; }
uint32_t getXtalFrequencyMhz() { return 40; }
void* ps_malloc(size_t size) { return malloc(size); }
void* ps_calloc(size_t n, size_t size) { return calloc(n, size); }
void* ps_realloc(void* p, size_t size) { return realloc(p, size); }
bool psramFound() { return true; }

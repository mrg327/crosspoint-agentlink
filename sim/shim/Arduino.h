#pragma once
// Host shim for the Arduino core: time from the sim clock, pins from the sim input state, Serial
// into the sim log. Only what the firmware compiled into the sim uses.

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "Print.h"
#include "Printable.h"
#include "WString.h"

#define IRAM_ATTR
#define RTC_DATA_ATTR
#define RTC_NOINIT_ATTR
#define DRAM_ATTR
#define EXT_RAM_BSS_ATTR
#define EXT_RAM_ATTR
#define PROGMEM
#define PSTR(s) (s)
#define F(s) (s)
#define ARDUINO 10819
#define ESP32 1
#ifndef CONFIG_IDF_TARGET_ESP32S3
#define CONFIG_IDF_TARGET_ESP32S3 1
#endif

using byte = uint8_t;
using boolean = bool;

constexpr int HIGH = 1, LOW = 0;
constexpr int INPUT = 0x01, OUTPUT = 0x03, INPUT_PULLUP = 0x05, INPUT_PULLDOWN = 0x09, OPEN_DRAIN = 0x10;
constexpr int RISING = 0x01, FALLING = 0x02, CHANGE = 0x03, ONLOW = 0x04, ONHIGH = 0x05;
enum adc_attenuation_t { ADC_0db, ADC_2_5db, ADC_6db, ADC_11db };

unsigned long millis();
unsigned long micros();
void delay(unsigned long ms);
void delayMicroseconds(unsigned int us);
void yield();

void pinMode(uint8_t pin, uint8_t mode);
void digitalWrite(uint8_t pin, uint8_t val);
int digitalRead(uint8_t pin);
uint16_t analogRead(uint8_t pin);
uint32_t analogReadMilliVolts(uint8_t pin);
void analogSetAttenuation(adc_attenuation_t);
void analogSetPinAttenuation(uint8_t, adc_attenuation_t);
void analogReadResolution(uint8_t);
void analogWrite(uint8_t, int);
inline int digitalPinToInterrupt(int p) { return p; }
void attachInterrupt(uint8_t pin, void (*isr)(), int mode);
void attachInterruptArg(uint8_t pin, void (*isr)(void*), void* arg, int mode);
void detachInterrupt(uint8_t pin);

long random(long max);
long random(long min, long max);
void randomSeed(unsigned long);
uint32_t esp_random();

template <class T, class L, class H>
auto constrain(T x, L lo, H hi) -> decltype(x < lo ? lo : (x > hi ? hi : x)) {
  return x < lo ? lo : (x > hi ? hi : x);
}
inline long map(long x, long inMin, long inMax, long outMin, long outMax) {
  return (x - inMin) * (outMax - outMin) / (inMax - inMin) + outMin;
}

// ---- Serial -------------------------------------------------------------------------------------
class Stream : public Print {
 public:
  virtual int available() { return 0; }
  virtual int read() { return -1; }
  virtual int peek() { return -1; }
  virtual void flush() {}
  void setTimeout(unsigned long) {}
  size_t readBytes(uint8_t* buf, size_t len);
  size_t readBytes(char* buf, size_t len) { return readBytes(reinterpret_cast<uint8_t*>(buf), len); }
  String readStringUntil(char terminator);
};

// Bytes written go to the sim log, one line at a time; nothing is ever read (the link uses its own
// sim port, not Serial).
class HardwareSerial : public Stream {
 public:
  void begin(unsigned long, uint32_t = 0, int8_t = -1, int8_t = -1) {}
  void end() {}
  size_t write(uint8_t c) override;
  size_t write(const uint8_t* buf, size_t len) override;
  using Print::write;
  operator bool() const { return true; }
  int availableForWrite() { return 4096; }
  void setTxTimeoutMs(uint32_t) {}
  void setRxBufferSize(size_t) {}
  void setTxBufferSize(size_t) {}
  bool isPlugged() const { return false; }
  bool isConnected() const { return false; }
  void onEvent(int, void (*)(void*, const char*, int32_t, void*)) {}

 private:
  std::string line;
};
using HWCDC = HardwareSerial;
extern HardwareSerial Serial;
extern HardwareSerial Serial0;
extern HardwareSerial Serial1;

// ---- ESP object ---------------------------------------------------------------------------------
class EspClass {
 public:
  uint32_t getFreeHeap() { return 300 * 1024; }
  uint32_t getHeapSize() { return 380 * 1024; }
  uint32_t getMinFreeHeap() { return 250 * 1024; }
  uint32_t getMaxAllocHeap() { return 120 * 1024; }
  uint32_t getPsramSize() { return 8u << 20; }
  uint32_t getFreePsram() { return 7u << 20; }
  uint32_t getMaxAllocPsram() { return 4u << 20; }
  uint32_t getMinFreePsram() { return 6u << 20; }
  uint32_t getFlashChipSize() { return 16u << 20; }
  uint32_t getCpuFreqMHz() { return 160; }
  uint64_t getEfuseMac() { return 0x0000A1B2C3D4E5F6ull; }
  const char* getSdkVersion() { return "sim"; }
  const char* getChipModel() { return "ESP32-S3"; }
  uint8_t getChipRevision() { return 0; }
  uint32_t getSketchSize() { return 4u << 20; }
  uint32_t getFreeSketchSpace() { return 6u << 20; }
  uint32_t getCycleCount() { return static_cast<uint32_t>(micros()) * 160u; }
  void restart();
};
extern EspClass ESP;

bool setCpuFrequencyMhz(uint32_t);
uint32_t getCpuFrequencyMhz();
uint32_t getXtalFrequencyMhz();
void* ps_malloc(size_t size);
void* ps_calloc(size_t n, size_t size);
void* ps_realloc(void* p, size_t size);
bool psramFound();

#define pgm_read_byte(p) (*reinterpret_cast<const uint8_t*>(p))
#define pgm_read_word(p) (*reinterpret_cast<const uint16_t*>(p))
#define pgm_read_dword(p) (*reinterpret_cast<const uint32_t*>(p))
#define pgm_read_float(p) (*reinterpret_cast<const float*>(p))
#define pgm_read_ptr(p) (*reinterpret_cast<void* const*>(p))
#define memcpy_P memcpy
#define strlen_P strlen
#define strcmp_P strcmp
#define strncmp_P strncmp

// LEDC (PWM: frontlight): no light in the sim.
inline uint32_t ledcSetup(uint8_t, uint32_t freq, uint8_t) { return freq; }
inline void ledcAttachPin(uint8_t, uint8_t) {}
inline void ledcDetachPin(uint8_t) {}
inline void ledcWrite(uint8_t, uint32_t) {}
inline bool ledcAttach(uint8_t, uint32_t, uint8_t) { return true; }
inline bool ledcDetach(uint8_t) { return true; }

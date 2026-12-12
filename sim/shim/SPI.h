#pragma once
#include "Arduino.h"
constexpr int MSBFIRST = 1, LSBFIRST = 0;
constexpr int SPI_MODE0 = 0, SPI_MODE1 = 1, SPI_MODE2 = 2, SPI_MODE3 = 3;
struct SPISettings {
  SPISettings(uint32_t = 1000000, uint8_t = MSBFIRST, uint8_t = SPI_MODE0) {}
};
class SPIClass {
 public:
  explicit SPIClass(int = 0) {}
  void begin(int8_t = -1, int8_t = -1, int8_t = -1, int8_t = -1) {}
  void end() {}
  void beginTransaction(const SPISettings&) {}
  void endTransaction() {}
  uint8_t transfer(uint8_t) { return 0; }
  void transfer(void*, size_t) {}
  void writeBytes(const uint8_t*, size_t) {}
  void transferBytes(const uint8_t*, uint8_t*, size_t) {}
  void setFrequency(uint32_t) {}
};
extern SPIClass SPI;
constexpr int FSPI = 0, HSPI = 1;

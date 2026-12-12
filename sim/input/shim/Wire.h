#pragma once
// Host shim for the Arduino I2C master. Devices register by address (sim/input/Wire.cpp); an
// address nobody answers to is absent and NACKs.

#include <cstddef>
#include <cstdint>

namespace sim {
// A simulated I2C slave. Writes carry the register pointer (and data); reads return bytes from it.
class I2cDevice {
 public:
  virtual ~I2cDevice() = default;
  virtual void write(const uint8_t* data, size_t len) = 0;
  virtual size_t read(uint8_t* out, size_t len) = 0;
};
// Not owned; pass nullptr to remove.
void i2cAttach(uint8_t addr, I2cDevice* dev);
}  // namespace sim

class TwoWire {
 public:
  bool begin(int sda = -1, int scl = -1, uint32_t freq = 100000);
  void end() {}
  void setTimeOut(uint16_t) {}
  bool setClock(uint32_t) { return true; }

  void beginTransmission(uint8_t addr);
  size_t write(uint8_t b);
  size_t write(const uint8_t* data, size_t len);
  uint8_t endTransmission(bool stop = true);

  size_t requestFrom(uint8_t addr, size_t len, bool stop = true);
  int available() { return static_cast<int>(rxLen - rxPos); }
  int read() { return rxPos < rxLen ? rx[rxPos++] : -1; }

 private:
  static constexpr size_t BUF = 128;
  uint8_t tx[BUF] = {};
  size_t txLen = 0;
  uint8_t txAddr = 0;
  uint8_t rx[BUF] = {};
  size_t rxLen = 0;
  size_t rxPos = 0;
};

extern TwoWire Wire;
extern TwoWire Wire1;

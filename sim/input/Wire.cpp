#include <Wire.h>

#include <map>

namespace {
std::map<uint8_t, sim::I2cDevice*>& devices() {
  static std::map<uint8_t, sim::I2cDevice*> d;
  return d;
}
sim::I2cDevice* find(uint8_t addr) {
  auto it = devices().find(addr);
  return it == devices().end() ? nullptr : it->second;
}
}  // namespace

namespace sim {
void i2cAttach(uint8_t addr, I2cDevice* dev) {
  if (dev) {
    devices()[addr] = dev;
  } else {
    devices().erase(addr);
  }
}
}  // namespace sim

TwoWire Wire;
TwoWire Wire1;

bool TwoWire::begin(int, int, uint32_t) { return true; }

void TwoWire::beginTransmission(uint8_t addr) {
  txAddr = addr;
  txLen = 0;
}

size_t TwoWire::write(uint8_t b) {
  if (txLen >= BUF) return 0;
  tx[txLen++] = b;
  return 1;
}

size_t TwoWire::write(const uint8_t* data, size_t len) {
  size_t n = 0;
  while (n < len && write(data[n])) ++n;
  return n;
}

// 0 = ok, 2 = address NACK (the Arduino core's codes).
uint8_t TwoWire::endTransmission(bool) {
  sim::I2cDevice* dev = find(txAddr);
  if (!dev) return 2;
  if (txLen > 0) dev->write(tx, txLen);
  txLen = 0;
  return 0;
}

size_t TwoWire::requestFrom(uint8_t addr, size_t len, bool) {
  rxLen = rxPos = 0;
  sim::I2cDevice* dev = find(addr);
  if (!dev) return 0;
  rxLen = dev->read(rx, len < BUF ? len : BUF);
  return rxLen;
}

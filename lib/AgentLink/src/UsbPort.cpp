#ifdef ARDUINO
#include "AgentLink/UsbPort.h"

namespace agentlink {

size_t UsbPort::read(uint8_t* buf, const size_t cap) {
  const int avail = serial.available();
  if (avail <= 0) return 0;
  const size_t n = static_cast<size_t>(avail) < cap ? static_cast<size_t>(avail) : cap;
  return serial.read(buf, n);
}

void UsbPort::write(const uint8_t* data, const size_t len) { serial.write(data, len); }

}  // namespace agentlink
#endif

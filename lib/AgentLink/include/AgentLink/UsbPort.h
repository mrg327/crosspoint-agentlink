#pragma once

#ifdef ARDUINO
#include <HWCDC.h>

#include "AgentLink/Link.h"

namespace agentlink {

// The link over USB Serial/JTAG (HWCDC), shared with the log console: frames are written whole in
// one call so log lines from other tasks land between frames, never inside one.
class UsbPort : public LinkPort {
 public:
  explicit UsbPort(HWCDC& serial) : serial(serial) {}
  size_t read(uint8_t* buf, size_t cap) override;
  void write(const uint8_t* data, size_t len) override;

 private:
  HWCDC& serial;
};

}  // namespace agentlink
#endif

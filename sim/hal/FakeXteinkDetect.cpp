// The X3/X4 I2C fingerprint, as the SDK builds it without an Xteink profile. Only the C3 boot calls
// it; gcc at -O0 still emits that unused caller in lib/hal/HalGPIO.cpp, so the link needs it.
#include <XteinkDetect.h>

namespace freeink {

XteinkVerdict detectXteinkVerdict(uint8_t* score1, uint8_t* score2) {
  if (score1) *score1 = 0;
  if (score2) *score2 = 0;
  return XteinkVerdict::Inconclusive;
}

}  // namespace freeink

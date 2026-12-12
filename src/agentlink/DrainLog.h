#pragma once

#if defined(CROSSPOINT_AGENTLINK_DRAINLOG)
#include <cstdint>

// The battery drain log on the device (docs/agentlink/MVP.md, Drain log): what the reader did while
// awake, in spans of at most 5 minutes, kept in a ring in internal flash (the tail of the "spiffs"
// partition) and sent to the PC as power messages (lib/DrainLog). The open span's counters live in RTC
// memory, so a deep sleep or a soft reset keeps them; only a power loss loses the open span.
//
// Everything here runs on the main loop task except the HAL hooks (HalPowerHooks.h), which the render
// task also calls.
namespace drainlog {

// setup(), before the display starts: the ring, the boot counter, the span left in RTC memory, the
// hooks.
void begin();

// What the main loop knows each pass.
struct Inputs {
  bool usbPower = false;  // gpio.isUsbConnected(): on the X4 Pro the charger's STAT pin
  bool reader = false;    // a book open
  bool agent = false;     // an AgentLink screen in front
  bool lightOn = false;
  uint8_t lightPct = 0;
  bool touched = false;  // a touch went down this pass
};

// Once per main loop pass: the states, the 5-minute and charger closes, and the sends.
void tick(const Inputs& in);

// On the way into deep sleep, last thing before it: closes the span, then keeps the span clock, the
// battery reading and any span the ring refused in RTC memory. The next span covers the sleep and
// closes at the wake's first reading.
void beforeSleep();
// Right before a restart into an update: closes the span.
void beforeRestart();

// CMD:BATT LOG: every stored span, oldest first, the open one, the spans waiting for the ring (W) and
// the store's counts (BATT_STORE). CMD:BATT CLEAR: erase the ring (the boot counter stays).
void printLog();
bool clear();

}  // namespace drainlog
#endif

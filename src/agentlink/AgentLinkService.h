#pragma once

#if defined(CROSSPOINT_AGENTLINK)
#include <AgentLink/Link.h>

#include <cstddef>
#include <cstdint>

// The AgentLink desk link over USB Serial/JTAG. It exists only while USB is connected: plugging in
// allocates the link (~16 KB), unplugging frees it, so an unplugged reader pays nothing but a
// connection check per loop pass. Everything here runs on the main loop task except
// waitingCount(), which the render task reads for the request glyphs.
namespace agentlinksvc {

// Before Serial.begin(): room in the USB RX queue for a whole snapshot frame.
void setupSerial();

// Once per main loop pass. While the link exists it owns serial input and hands text lines (the
// CMD: test hooks) to `lineFn`; returns whether it did, so the caller skips its own serial read.
bool tick(bool usbConnected, agentlink::Link::LineFn lineFn, void* lineCtx);

// nullptr while unplugged (or after an allocation failure).
agentlink::Link* link();

// Requests waiting on the PC; safe from any task.
uint8_t waitingCount();

}  // namespace agentlinksvc
#endif

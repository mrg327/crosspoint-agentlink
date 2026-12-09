#pragma once

#if defined(CROSSPOINT_AGENTLINK)
#include <AgentLink/Link.h>

class GfxRenderer;

// The day's ledger and the Colophon, the sleep screen it draws (docs/agentlink/overhaul/FUN.md).
// Main loop only. Nothing here wakes the CPU or the panel: the ledger is counted on passes the loop
// makes anyway, stored on the way to sleep when it changed, and drawn by the sleep screen's refresh.
namespace agentday {

// Once at boot: the stored ledger (NVS "alink", key "day").
void begin();
// Every main loop pass with a link: counts what finished, at most every 2 s.
void tick(const agentlink::Link& link);
// On the way to sleep, before the link is freed (`link` may be null): the last count, Blot's mood
// and the time for the page; stores the ledger when it changed.
void beforeSleep(const agentlink::Link* link);
// The sleep screen may be the Colophon: the fun is on at 2 and the ledger holds today.
bool posterDue();
// Draws the Colophon into the frame buffer (the caller clears and refreshes).
void drawPoster(GfxRenderer& renderer);
// CMD:ALINK DAY: the ledger on the serial console.
void dump();

}  // namespace agentday
#endif

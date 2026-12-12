#pragma once

#if defined(CROSSPOINT_AGENTLINK)
#include <AgentLink/Link.h>
#include <AgentUi/Colophon.h>

class GfxRenderer;

// The day's ledger and the Colophon, the sleep screen it draws (docs/agentlink/overhaul/FUN.md).
// Main loop only. Nothing here wakes the CPU or the panel: the ledger is counted on passes the loop
// makes anyway, stored on the way to sleep when it changed, and drawn by the sleep screen's refresh.
namespace agentday {

// Once at boot: the stored ledger (NVS "alink", key "day") and Blot's age (key "age").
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

// Blot II's touches (FUN.md): his stage from his age, and two flags in RAM. None of it asks for a
// paint: each shows on a paint that comes for another reason, and the paint that shows it clears it.
// His age is the number of days on which a turn finished (NVS "alink", key "age"), raised when the
// ledger rolls on from such a day: written at most once a day.
agentui::PetTouch petTouch();
// The reader woke from sleep: the first paint of Home shows his waking face.
void petWake();
// An answer was sent from the reader: he is happy on the next paint of Home or the Deck that shows him.
void petThank();
// A paint showed these flags: they are cleared (any task).
void petShown(bool waking, bool thanks);
// CMD:ALINK AGE <n>: sets his age, for the hardware test.
void setPetAge(uint16_t days);

}  // namespace agentday
#endif

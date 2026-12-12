#pragma once

#if defined(CROSSPOINT_AGENTLINK) && defined(CROSSPOINT_AGENTLINK_OTA)
#include <AgentLink/Link.h>
#include <AgentLink/Ota.h>

#include <cstdint>

// Firmware updates over the AgentLink link (core PROTOCOL.md §6c; docs/agentlink/MVP.md, Firmware
// update): the portable engine (lib/AgentLink Ota) on the ESP32's spare app slot through esp_ota_*.
// It lives as long as the firmware, not the link: a transfer outlasts a dropped link for 30 s and
// resumes on the next one. Everything on the main loop task.
namespace agentlinkota {

// Once at boot, before the link: the rollback state of the running image.
void begin();
// The engine, for the link (Link::setFwHandler) and the Updating screen.
agentlink::Ota& engine();
// Every main loop pass, after the link's tick: writes waiting chunks, timeouts, the rollback guard,
// and the restart once `done` is out and the screen has shown it.
void tick();
// The Updating screen has painted the finished update: the restart need not wait any longer.
void finalShown();
// Auto-sleep would reset the reader, and a reset before the welcome rolls the update back.
bool holdsAwake();
// On the way to deep sleep: an image that is not this link's keeps itself (the wake is a reset).
void beforeSleep();

}  // namespace agentlinkota
#endif

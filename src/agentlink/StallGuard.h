#pragma once

#if defined(CROSSPOINT_AGENTLINK)
#include <cstdint>

// Turns a silent hang into a crash report while a daemon is linked.
//
// Neither the main loop nor the render task is on the task watchdog: a task blocked on a mutex (the
// render lock) or polling in delay() steps (the X4 Pro panel's BUSY wait has no timeout) never
// trips it, and the reader just freezes with the BLE link held by the controller. A 1 s esp_timer
// looks at the main loop's heartbeat and at how long the render in progress has run. Past
// STALL_MS, while armed, it logs who holds the render lock, prints every task's backtrace to the
// ROM console and aborts: the panic reboot writes /crash_report.txt with the last log lines.
//
// Armed only while a daemon is linked: the link already needs the main loop every few seconds
// (pings, acks), and long legitimate blocking work elsewhere (downloads, flashing) cannot trip it.
namespace stallguard {

// How long the main loop may go without a beat, or one render may run, before the reboot. Far past
// any legitimate render or blocking step while linked (an SD flash or a long chapter index).
constexpr uint32_t STALL_MS = 120000;

// Starts the check. Once, after the render task exists.
void begin();
// Top of loop(): the main loop is alive. `armed`: a daemon is linked.
void loopBeat(bool armed);
// The main loop is alive inside one long step (a firmware update's image check, its base hash):
// a beat without changing whether the guard is armed.
void beat();
// Render task: around one render.
void renderBegin();
void renderEnd();

}  // namespace stallguard
#endif

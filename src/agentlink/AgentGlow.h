#pragma once

#if defined(CROSSPOINT_AGENTLINK)
// The frontlight's glow (docs/agentlink/overhaul/PLAN.md 7.1): two short pulses when a request
// becomes due (the banner's 2 s rule; never for a hushed or snoozed one), one long pulse for a
// finish the banner would show (glow 2, or a session armed to notify when done), one tick when a
// hold is armed. Off with the glow setting 0, under the daemon's alert mode silent and in its quiet
// hours. Steps a non-blocking state machine (agentui::GlowPulse) through lib/hal's HalFrontlight;
// never writes the settings, never raises the clock, never keeps the reader awake. Main loop only.
namespace agentglow {

// Once per service tick (agentlinksvc::tick), whatever screen is in front.
void tick();
// A hold became armed (AgentHold::armedCue): one 80 ms tick.
void holdArmed();
// On the way to sleep: a running pulse ends and the light is put back.
void cancel();

}  // namespace agentglow
#endif

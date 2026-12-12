#pragma once

// What the drain log (src/agentlink/DrainLog.cpp) is told by the HAL, in builds with
// CROSSPOINT_AGENTLINK_DRAINLOG only: the two states that change on the render task as well as the
// main loop. Each hook is null until the drain log sets it, and must be cheap and safe on any task.
struct HalPowerHooks {
  // The CPU left (true) or reached (false) HalPowerManager::LOW_POWER_FREQ.
  void (*cpuClock)(bool high) = nullptr;
  // After a paint, an idle or a sleep: whether the panel is powered now (PON to POF), and whether
  // the call was a refresh. Before a refresh it is called with (true, false): PON comes first.
  void (*panel)(bool powered, bool refreshed) = nullptr;
};

extern HalPowerHooks halPowerHooks;

#pragma once

#if defined(CROSSPOINT_AGENTLINK)
#include <AgentUi/Gauges.h>

#include "AgentScreens.h"
#include "activities/Activity.h"

// Gauges (docs/agentlink/overhaul/PLAN.md 7.3): the two plan usage windows in full (figure, pace
// tick, reset and run-out with their clock times) and every agent's context fill, fullest first.
// Opened from the Deck's dock. One paint on open; it never repaints by itself. Back, the back mark,
// the left-edge swipe or a tap anywhere leave.
class AgentGaugesActivity final : public Activity {
 public:
  AgentGaugesActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
  // As every Agents screen: awake while a request waits, else the normal auto-sleep.
  bool preventAutoSleep() override { return agentscreens::requestWaiting(); }

 private:
  agentui::GaugesView view;
  agentui::GaugesLayout layout;
};
#endif

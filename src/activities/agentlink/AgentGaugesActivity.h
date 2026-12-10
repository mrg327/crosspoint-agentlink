#pragma once

#if defined(CROSSPOINT_AGENTLINK)
#include <AgentUi/Gauges.h>

#include "AgentScreens.h"
#include "activities/Activity.h"

// Gauges (docs/agentlink/overhaul/REFINE.md 6.4): the one place for figures. The two plan usage
// windows (figure, pace tick, the time to the reset or to running out) and every agent's context
// fill, fullest first. Opened from the Deck's usage cell. One paint on open; by itself it repaints
// only when the link is lost (the lost band over the last values) or comes back. Back, the back
// mark, the left-edge swipe or Confirm leave.
class AgentGaugesActivity final : public Activity {
 public:
  AgentGaugesActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
  // As every Agents screen: awake while a request waits, else the normal auto-sleep.
  bool preventAutoSleep() override { return agentscreens::requestWaiting(); }

 private:
  // Builds the view from the link (or marks it lost), lays it out and asks for a paint.
  void show();

  bool shownLive = false;
  agentui::GaugesView view;
  agentui::GaugesLayout layout;
};
#endif

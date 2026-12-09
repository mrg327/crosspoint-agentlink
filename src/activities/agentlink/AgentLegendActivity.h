#pragma once

#if defined(CROSSPOINT_AGENTLINK)
#include <AgentUi/Legend.h>

#include "AgentScreens.h"
#include "activities/Activity.h"

// The Legend (docs/agentlink/overhaul/PLAN.md 7.4): every glyph the agent screens use, three
// across, each over its one word, drawn by lib/AgentUi. The side keys (and a swipe) page it; Back,
// the back mark or the left-edge swipe leave. Its last page holds the Pulse settings (the pips, the
// glow), a row each that a tap moves to its next value. It never repaints by itself: one paint on
// open, one per page turn and one per settings tap, through the agent screens' shared refresh
// cadence.
class AgentLegendActivity final : public Activity {
 public:
  AgentLegendActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
  // As every Agents screen: awake while a request waits, else the normal auto-sleep.
  bool preventAutoSleep() override { return agentscreens::requestWaiting(); }

 private:
  // Lays out `page` and asks for a repaint; call outside the render lock.
  void show(int page);

  agentui::LegendLayout layout;
  agentui::LegendView view;
  bool opened = false;  // the first paint is drawn
};
#endif

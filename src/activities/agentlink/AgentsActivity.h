#pragma once

#if defined(CROSSPOINT_AGENTLINK)
#include <AgentLink/Repaint.h>
#include <AgentUi/Deck.h>

#include "AgentScreens.h"
#include "activities/Activity.h"

// The Deck (docs/agentlink/overhaul/PLAN.md 7.2): the session that most needs a look drawn large
// with its content (the hero), the others as one-line spines, plan usage as two bars at the foot
// (the dock). Drawn by lib/AgentUi (Deck.h). A tap on the hero or a spine opens that session
// (AgentDetailActivity), on the dock Gauges, on the legend mark the Legend. The side keys or a
// vertical swipe page the spines; the hero stays. Link lost: the last view under hatching, nothing
// opens but back and the legend. Never linked: the struck PC and "Waiting for the PC", with the pair
// window held open.
//
// Repaints by itself only for what is urgent (the link, the set of sessions, which requests wait,
// the hero's session), at most every 3 s (agentlink::RepaintGate); ages, states, figures and usage
// ride along with those repaints or a touch. Paints through the agent screens' one refresh cadence.
//
// Desk mode (PLAN 7.11): while a USB host is on the cable the rail shows a pin; a tap on it turns
// Desk mode on or off (agentlinksvc::setDesk, kept in NVS). With it on, a USB host there and the Deck
// in front: the reader stays awake, the Deck also repaints for changes that are not urgent (at most
// once a minute; the view is built again every 30 s so ages move), and the hero's graph is asked for
// again when its call count moved (at most every 30 s). On the cell none of this applies.
class AgentsActivity final : public Activity {
 public:
  AgentsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&& lock) override;
  // Awake while a request waits, and in Desk mode on a USB host.
  bool preventAutoSleep() override;

 private:
  // Builds `next` from the link (or marks it lost). Loop task; no renderer.
  void build();
  // Builds afresh, stores it as what the render task draws with its layout, and asks for a repaint.
  // Call outside the render lock.
  void show();
  // Back from a child: what it shows is current; the activity manager repaints.
  void returned();
  void openSession(uint32_t sid);
  void openLegend();
  void openGauges();

  agentlink::RepaintGate gate;
  uint32_t builtVersion = 0;
  uint32_t builtUsage = 0;
  uint32_t builtGraph = 0;
  bool builtLive = false;
  bool built = false;
  bool opened = false;      // the first paint is drawn
  uint32_t nextUrgent = 0;  // urgentHash(next), from build()
  uint32_t nextAll = 0;     // allHash(next), from build()
  uint32_t nextDesk = 0;    // agentui::deskHash(next): what the gate's cosmetic floor compares
  uint32_t shownAll = 0;    // allHash(shown)
  uint32_t graphFor = 0;    // the session whose graph was asked for (the hero's, once per hero)
  uint16_t graphN = 0;      // the hero's call count when its graph was asked for
  uint32_t graphAt = 0;     // when (millis)
  uint32_t builtAt = 0;     // the last build (millis)
  int page = 0;

  uint32_t heroFilled = 0;  // the hero whose content has shown (DeckView::heroFilled)
  agentui::DeckView next;   // loop task
  agentui::DeckView shown;  // what the render task draws (written under the render lock)
  agentui::DeckLayout layout;
};

// PLAN 11.2: an activity object within 6 KB.
static_assert(sizeof(agentui::DeckView) * 2 + sizeof(agentui::DeckLayout) + 128 <= 6144, "the Deck fits 6 KB");
#endif

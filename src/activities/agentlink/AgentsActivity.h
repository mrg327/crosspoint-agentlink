#pragma once

#if defined(CROSSPOINT_AGENTLINK)
#include <AgentLink/Repaint.h>
#include <AgentUi/Deck.h>

#include "AgentScreens.h"
#include "activities/Activity.h"
#include "components/OptionPopup.h"

// The Deck (docs/agentlink/overhaul/REFINE.md 6.2): a list that answers "which one, doing what". The
// agent that most needs a look leads (its state, name, title and what it asks), the others follow as
// rows of one line each, plan usage is two bars without figures in the dock. Drawn by lib/AgentUi
// (Deck.h). A tap on the lead or a row opens that session (AgentDetailActivity), on the usage cell
// Gauges, on the Legend glyph the Legend. With a daemon that curates (proto 0.36) the list glyph, or
// Confirm held 1 s, opens the list's menu: Cancel (first and chosen), remove the resting sessions
// from this reader (cmd tidy), bring all removed ones back (cmd restore). The side keys or a vertical swipe turn the
// page. Link lost: the last view under the lost band, nothing opens but back, the Legend and the pin. Not linked: the
// empty state of the link (never paired, a PC not there, Bluetooth off), with the pair window held
// open.
//
// Repaints by itself only for what is urgent (the link, the set of sessions, which requests wait,
// the lead's session), at most every 3 s (agentlink::RepaintGate); states, titles and usage ride
// along with those repaints or a touch. Paints through the agent screens' one refresh cadence.
//
// Desk mode (REFINE.md 6.3, PLAN 7.11): while a USB host is on the cable the dock shows a pin; a tap
// on it turns Desk mode on or off (agentlinksvc::setDesk, kept in NVS). With it on, a USB host there
// and the Deck in front: the reader stays awake, the rows are one line, and the Deck also repaints
// for changes that are not urgent, at most every 5 min and only for what deskHash() sees (no clock:
// a quiet desk is not repainted at all). On the cell none of this applies.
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
  void openCurate();

  agentlink::RepaintGate gate;
  uint32_t builtVersion = 0;
  uint32_t builtUsage = 0;
  bool builtLive = false;
  bool builtOff = false;
  bool built = false;
  bool opened = false;      // the first paint is drawn
  uint32_t nextUrgent = 0;  // urgentHash(next), from build()
  uint32_t nextAll = 0;     // allHash(next), from build()
  uint32_t nextDesk = 0;    // agentui::deskHash(next): what the gate's cosmetic floor compares
  uint32_t shownAll = 0;    // allHash(shown)
  uint32_t builtAt = 0;     // the last build (millis)
  int page = 0;

  uint32_t leadFilled = 0;  // the lead whose content has shown (DeckView::leadFilled)
  agentui::DeckView next;   // loop task
  agentui::DeckView shown;  // what the render task draws (written under the render lock)
  agentui::DeckLayout layout;
  OptionPopup curateMenu;  // the list's menu (loop task; drawn over the Deck)
};

// PLAN 11.2: an activity object within 6 KB.
static_assert(sizeof(agentui::DeckView) * 2 + sizeof(agentui::DeckLayout) + sizeof(OptionPopup) + 128 <= 6144,
              "the Deck fits 6 KB");
#endif

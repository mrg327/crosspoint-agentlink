#pragma once

#if defined(CROSSPOINT_AGENTLINK)
#include <AgentLink/Repaint.h>
#include <AgentUi/Home.h>

#include <string>

#include "AgentScreens.h"
#include "activities/Activity.h"

class GfxCanvas;

// Folio's Home (docs/agentlink/overhaul/HOME.md, REFINE.md 6.1): a glance at the agents and the book.
// Drawn by lib/AgentUi (Home.h) in zones of fixed size: the head (the link, the Legend, the battery),
// the agents (Blot with his state mark, the lead agent's name and title, the others as pips), the
// book being read, three books read before, and an unframed dock (library, files, the plugins or the
// catalog, transfer, settings). A tap on Blot or the pips opens the Deck (AgentsActivity); on the
// lead's name and title, Focus on it (AgentDetailActivity) while it waits or works, else the Deck; on
// the book, the book; on the empty shelf, the library. The upper side key opens the Deck, the lower
// one the book. On boards with front keys Left and Right choose a dock glyph (the 4 px underline) and
// Confirm opens it (with none chosen: the lead's request, else the book); Back opens the book.
//
// Repaints by itself only for agentui::urgentHash(HomeView) (the link's state, the lead's identity,
// state, request and title, the pips), at most every 3 s (agentlink::RepaintGate); everything else
// rides along with those repaints, a touch or a return from another screen. No timer, no fetch.
// Paints through the agent screens' one refresh cadence. It does not keep the reader awake and does
// not hold the pair window.
//
// The activity is named "Home", like the classic HomeActivity it stands in for while
// agentlinksvc::homeOn(): the control centre's tap band and the sleep screen's rules key on that name.
class AgentHomeActivity final : public Activity {
 public:
  AgentHomeActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, bool cleanInitialRefresh);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&& lock) override;
  bool isHomeActivity() const override { return true; }

 private:
  // The books and the dock, once per visit. Loop task.
  void loadShelf();
  // Builds `next` from the link (or marks it lost). Loop task; no renderer.
  void build();
  // Builds afresh, stores it as what the render task draws with its layout, and asks for a repaint.
  // Call outside the render lock.
  void show();
  // Back from a child: what it shows is current; the activity manager repaints.
  void returned();
  void openDeck();
  void openLead();
  void openBook(int index);
  void openDock(int index);
  // Render task: makes the cover's thumbnail when the card has none yet (once per visit).
  void prepareCover();
  // Render task: the cover's bitmap into the layout's box, or the blank cover when it does not open.
  void drawCover(GfxCanvas& canvas);

  agentlink::RepaintGate gate;
  const bool cleanInitialRefresh;
  bool built = false;
  bool builtLive = false;
  bool builtOff = false;
  bool opened = false;        // the first paint is drawn
  bool coverChecked = false;  // prepareCover() ran
  bool coverFailed = false;   // no thumbnail could be made
  uint32_t builtVersion = 0;
  uint32_t nextUrgent = 0;
  uint32_t nextAll = 0;
  uint32_t shownAll = 0;
  int8_t dockSel = -1;
  uint8_t dockCount = 0;
  agentui::HomeDock dock[agentui::HOME_DOCK_MAX] = {};

  agentui::HomeShelf shelf;
  std::string paths[1 + agentui::HOME_RECENTS];
  std::string coverTemplate;  // the first book's thumbnail path, with its [HEIGHT] mark

  agentui::HomeView next;   // loop task
  agentui::HomeView shown;  // what the render task draws (written under the render lock)
  agentui::HomeLayout layout;
};

// PLAN 11.2: an activity object within 6 KB.
static_assert(sizeof(AgentHomeActivity) <= 6144, "Home fits 6 KB");
#endif

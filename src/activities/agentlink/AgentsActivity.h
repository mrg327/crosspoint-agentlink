#pragma once

#if defined(CROSSPOINT_AGENTLINK)
#include <AgentLink/Model.h>
#include <AgentLink/Repaint.h>

#include "AgentGlyphs.h"
#include "AgentScreens.h"
#include "activities/Activity.h"

// Agents at a glance (design canvas frames 5, 7, 8): one tile per live session, two across, sorted
// needs you, error, working, done, idle; ended sessions drop off. The needs-you tile is the only
// black one and opens its request; any other opens the session screen. More than six: the side keys
// or a swipe up/down page. Link lost: the last tiles stay, hatched and inert, under a crossed-out PC.
// No sessions: one glyph; never linked: the PC crossed out and "Waiting for the PC". One or
// two sessions get full-width tiles.
//
// Repaints on its own only when what is urgent changes (the link, which sessions exist, which wait),
// with the 3 s floor (agentlink::RepaintGate); ages and states ride along with those repaints or a
// touch.
class AgentsActivity final : public Activity {
 public:
  AgentsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&& lock) override;
  // Awake only while a request waits.
  bool preventAutoSleep() override;

 private:
  static constexpr int PER_PAGE = 6;
  static constexpr int TILE_H = 168;
  static constexpr int WIDE_H1 = 240;  // one session
  static constexpr int WIDE_H2 = 200;  // two
  static constexpr int GAP = 14;
  static constexpr int PAD = 16;

  struct Tile {
    uint32_t sid = 0;
    const agentglyph::Glyph* glyph = nullptr;
    bool waiting = false;
    char name[33] = {};
    char age[8] = {};
  };

  // Formats the tiles from the link's model and hashes them into wantUrgent/wantAll. With `store`
  // it also writes what the render task draws (call under the render lock). With the link down the
  // stored tiles stay, as the last known.
  void scan(bool store);
  // Stores the current content and asks for a repaint; call outside the render lock.
  void show();
  void open(int index);
  void openLegend();
  agentscreens::Box tileBox(int slot) const;
  int pages() const { return tileCount > 0 ? (tileCount + PER_PAGE - 1) / PER_PAGE : 1; }

  agentlink::RepaintGate gate;
  uint32_t scannedVersion = 0;
  bool scannedLive = false;
  uint32_t wantUrgent = 0;
  uint32_t wantAll = 0;
  int paintsUntilHalf = 1;  // the first paint is a half refresh

  Tile tiles[agentlink::MAX_SESSIONS];
  int tileCount = 0;
  bool live = false;
  int page = 0;
  agentscreens::Box backBox;
  agentscreens::Box legendBox;
};
#endif

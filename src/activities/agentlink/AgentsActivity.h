#pragma once

#if defined(CROSSPOINT_AGENTLINK)
#include <AgentLink/Model.h>
#include <AgentLink/Repaint.h>

#include "activities/UiListActivity.h"

// The Agents screen: one row per agent session on the PC, waiting ones first, with a state glyph.
// The header's subtitle is the link status. Confirm opens a session (and its waiting request).
// Repaints on its own only for requests and the link state; other changes wait for the next such
// repaint or a button press (agentlink::RepaintGate).
class AgentsActivity final : public UiListActivity {
 public:
  AgentsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&& lock) override;
  // Awake only while a request waits.
  bool preventAutoSleep() override;

 private:
  static constexpr size_t ROWS = agentlink::MAX_SESSIONS;

  int listCount() const override { return rowCount > 0 ? rowCount : 1; }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void drawChrome() override;
  // Formats the screen from the link's model and hashes it into wantUrgent/wantAll. With `store` it
  // also writes the rows the render task draws (call under the render lock); without, it only
  // hashes, so the rows on the panel and the ones Confirm acts on stay the same.
  void scan(bool store);
  // Stores the current content and asks for a repaint; call outside the render lock.
  void show();

  agentlink::RepaintGate gate;
  uint32_t scannedVersion = 0;
  uint32_t wantUrgent = 0;
  uint32_t wantAll = 0;
  int paintsUntilHalf = 0;
  int rowCount = 0;
  uint32_t rowSid[ROWS] = {};
  char rowLabel[ROWS][48] = {};
  char rowSubtitle[ROWS][96] = {};
  freeink::ui::ListItem rowItems[ROWS]{};
  freeink::ui::BitmapRef rowIcons[ROWS]{};
  freeink::ui::ListItem emptyItem{};
  char status[64] = {};
};
#endif

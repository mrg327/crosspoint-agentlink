#pragma once

#if defined(CROSSPOINT_AGENTLINK)
#include <AgentLink/Model.h>

#include "activities/UiListActivity.h"

// The Agents screen: one row per agent session on the PC, waiting ones first, with a state glyph.
// The header's subtitle is the link status. Confirm opens a session (and its waiting request).
class AgentsActivity final : public UiListActivity {
 public:
  AgentsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void loop() override;
  // Awake while the screen is open and USB is up: the user is watching for requests.
  bool preventAutoSleep() override;

 private:
  static constexpr size_t ROWS = agentlink::MAX_SESSIONS;

  int listCount() const override { return rowCount > 0 ? rowCount : 1; }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void drawChrome() override;
  // Copies the link's model into the row storage; call under the render lock.
  void refreshRows();

  uint32_t shownVersion = 0;
  unsigned long lastRefreshMs = 0;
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

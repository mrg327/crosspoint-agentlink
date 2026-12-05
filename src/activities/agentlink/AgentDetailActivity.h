#pragma once

#if defined(CROSSPOINT_AGENTLINK)
#include <AgentLink/Model.h>
#include <AgentLink/Repaint.h>

#include <string>
#include <vector>

#include "activities/Activity.h"

// One agent session and, when it has one, its waiting request: the request text (the full text
// through cmd detail) paged with the side buttons, and the answers as rows picked with the front
// buttons. Approve-class rows commit on a Confirm hold of at least 1 s (1.5 s for a lasting grant);
// the measured hold goes to the daemon. Closes itself when the request is answered or cleared.
// Buttons repaint at once; so does a change to the request (or its full text arriving). The session's
// state and summary never repaint on their own (agentlink::RepaintGate).
class AgentDetailActivity final : public Activity {
 public:
  AgentDetailActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, uint32_t sid);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override;

 private:
  enum class RowKind : uint8_t { Approve, Always, Deny, Option, Toggle, Send, Dismiss, Focus };
  struct Row {
    RowKind kind;
    uint8_t a = 0;  // option index, or question index for Toggle
    uint8_t b = 0;  // option index within the question for Toggle
    uint16_t holdMs = 0;
    char label[72] = {};
  };
  static constexpr size_t MAX_ROWS = 20;

  // Rebuilds the copies the render task draws from; call under the render lock.
  void rebuild();
  void layout();
  // Hashes what render() draws into wantUrgent/wantAll.
  void hashScreen();
  // Asks for a repaint of the current content.
  void repaint();
  void activate(const Row& row, uint32_t heldMs);
  const Row* selectedRow() const;

  const uint32_t sid;
  uint32_t rid = 0;
  uint32_t scannedVersion = 0;
  agentlink::RepaintGate gate;
  uint32_t wantUrgent = 0;
  uint32_t wantAll = 0;
  int paintsUntilHalf = 1;  // the first paint is a half refresh
  bool detailRequested = false;

  std::string title;
  std::string subtitle;
  std::string body;
  std::vector<std::string> lines;
  int linesPerPage = 1;
  int page = 0;
  int layoutWidth = 0;

  Row rows[MAX_ROWS];
  int rowCount = 0;
  int selected = 0;
  uint8_t picks[agentlink::MAX_QUESTIONS] = {};

  uint32_t pendingCmd = 0;
  // After a command is sent the screen waits up to CMD_FOLD_MS for its result, so a quick answer
  // costs one refresh ("Done") instead of two ("Sent", then "Done"). 0: not waiting.
  static constexpr unsigned long CMD_FOLD_MS = 300;
  unsigned long foldUntil = 0;
  void repaintAfterActivate();
  const char* feedback = nullptr;  // a tr() string, or nullptr
  char feedbackMsg[48] = {};

  bool holding = false;
  bool armed = false;
  unsigned long holdStart = 0;
  // Touch (X4 Pro): the answer rows as last drawn, for hit-testing; a finger on a row acts like
  // Confirm on it (a tap runs it, a hold row needs the finger held as long as Confirm).
  int rowsTopPx = 0;
  int rowHPx = 0;
  int rowLeftPx = 0;
  int rowWidthPx = 0;
  int firstRowShown = 0;
  int shownRowsN = 0;
  bool touchHolding = false;
  bool touchOnRow = false;
  int rowAt(int x, int y) const;
  bool handleTouch();
};
#endif

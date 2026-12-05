#pragma once

#if defined(CROSSPOINT_AGENTLINK)
#include <AgentLink/Model.h>

#include <string>
#include <vector>

#include "activities/Activity.h"

// One agent session and, when it has one, its waiting request: the request text (the full text
// through cmd detail) paged with the side buttons, and the answers as rows picked with the front
// buttons. Approve-class rows commit on a Confirm hold of at least 1 s (1.5 s for a lasting grant);
// the measured hold goes to the daemon. Closes itself when the request is answered or cleared.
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
  void activate(const Row& row, uint32_t heldMs);
  const Row* selectedRow() const;

  const uint32_t sid;
  uint32_t rid = 0;
  uint32_t shownVersion = 0;
  unsigned long lastRefreshMs = 0;
  bool firstPaint = true;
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
  const char* feedback = nullptr;  // a tr() string, or nullptr
  char feedbackMsg[48] = {};

  bool holding = false;
  bool armed = false;
  unsigned long holdStart = 0;
};
#endif

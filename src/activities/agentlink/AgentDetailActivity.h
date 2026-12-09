#pragma once

#if defined(CROSSPOINT_AGENTLINK)
#include <AgentLink/Model.h>
#include <AgentLink/Repaint.h>

#include <string>
#include <vector>

#include "AgentHold.h"
#include "AgentScreens.h"
#include "activities/Activity.h"

// One agent session (design canvas frames 2, 2b, 6).
//
// With a waiting request: what it asks (a kind glyph, its title, its text in a box) and the
// answers as big buttons, Allow and Deny on top, Always and Open on PC below; an option or a
// question request lists its choices as rows instead. Allow and Always need the finger (or Confirm)
// held 1 s / 1.5 s: the daemon refuses shorter holds. When the request is answered here or on the
// PC, the next waiting request opens, or the screen closes (back to the book from the banner).
// With several waiting, a chip shows which and the side keys switch. A tap in the text box opens
// Review (AgentMessageActivity) when the request has a review body or its text was cut.
//
// Without one: the state glyph and how long since it changed, the last three steps as glyphs
// (newest black), and Open on PC. When the agent's turn left a last message (frame 9) the steps
// shrink to one row beside the state and a card shows the message's start; a tap opens it
// (AgentMessageActivity). The keyboard button (AgentKeysActivity) sits beside Open on PC while
// the daemon offers keys and the session can take input.
//
// Opened `requestOnly` (from the keyboard, whose taps a waiting request blocks) it shows the
// request and closes once none waits, never the session.
//
// Buttons repaint at once; so does a change to the request. The session's state and steps never
// repaint on their own (agentlink::RepaintGate).
class AgentDetailActivity final : public Activity {
 public:
  AgentDetailActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, uint32_t sid, bool requestOnly = false);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override;

 private:
  enum class Kind : uint8_t { Approve, Always, Deny, Option, Toggle, Send, Dismiss, Focus, Keys, Message };
  enum class Shape : uint8_t { Big, Small, Row, Card };
  struct Button {
    Kind kind = Kind::Focus;
    Shape shape = Shape::Row;
    uint8_t a = 0;  // option index, or question index for Toggle
    uint8_t b = 0;  // option index within the question for Toggle
    uint16_t holdMs = 0;
    bool filled = false;  // the primary answer: black
    agentscreens::Box box;
    char label[56] = {};
  };
  static constexpr size_t MAX_BUTTONS = 20;

  // Rebuilds the copies the render task draws from; call under the render lock.
  void rebuild();
  void layout();
  // Hashes what render() draws into wantUrgent/wantAll.
  void hashScreen();
  void repaint();
  void repaintAfterActivate();
  // Returns true when it opened another screen (nothing to repaint here).
  bool activate(const Button& button, uint32_t heldMs);
  void openMessage();
  // Review (AgentMessageActivity) for the request: its review body, or its whole text.
  void openReview();
  // The request has more to read than its box: a review body, or a text cut to its start.
  bool reviewable() const;
  void openKeys();
  // Back from the message or the keyboard: rebuild and mark what the panel will show.
  void returned();
  // Moves to the waiting request `step` places on (side keys); false when there is no other.
  bool switchRequest(int step);
  bool handleTouch();
  int buttonAt(int x, int y) const;

  uint32_t sid;
  bool requestOnly;
  uint32_t rid = 0;
  uint32_t scannedVersion = 0;
  agentlink::RepaintGate gate;
  uint32_t wantUrgent = 0;
  uint32_t wantAll = 0;
  int paintsUntilHalf = 1;  // the first paint is a half refresh
  bool detailRequested = false;

  // What render() draws.
  std::string repo;
  bool claude = false;
  // Request.
  std::string title;
  std::string body;
  bool question = false;
  int requestIndex = 0;  // 1-based place among the waiting; 0 = none
  int requestCount = 0;
  std::vector<std::string> lines;
  int linesPerPage = 1;
  int page = 0;
  int layoutWidth = 0;
  agentscreens::Box textBox;
  // Session.
  const agentglyph::Glyph* stateGlyph = nullptr;
  char stateAge[8] = {};
  agentlink::Step steps[agentlink::MAX_STEPS] = {};
  char stepAge[agentlink::MAX_STEPS][8] = {};
  // The last message (frame 9): its id (0 = none) and start.
  uint32_t lm = 0;
  std::string preview;
  bool cardInert = false;  // privacy meta: glyph only, no tap
  agentscreens::Box cardBox;
  std::vector<std::string> cardLines;
  int cardWidth = 0;

  Button buttons[MAX_BUTTONS];
  int buttonCount = 0;
  int selected = 0;  // button boards: the one Confirm acts on
  uint8_t picks[agentlink::MAX_QUESTIONS] = {};
  agentscreens::Box backBox;

  uint32_t pendingCmd = 0;
  // The command answers the request: once accepted, the request's clear closes the screen (or opens
  // the next), so "Done" is not painted unless the clear is late (ANSWER_CLEAR_MS).
  bool pendingAnswers = false;
  static constexpr unsigned long ANSWER_CLEAR_MS = 1500;
  // After a command is sent the screen waits up to CMD_FOLD_MS for its result, so a quick answer
  // costs one refresh instead of two. 0: not waiting.
  static constexpr unsigned long CMD_FOLD_MS = 300;
  unsigned long foldUntil = 0;
  const char* feedback = nullptr;  // a tr() string, or nullptr
  char feedbackMsg[48] = {};

  // A press on a button, by finger or by Confirm; hold buttons arm after their time.
  AgentHold hold;
};
#endif

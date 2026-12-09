#pragma once

#if defined(CROSSPOINT_AGENTLINK)
#include <AgentLink/Model.h>
#include <AgentLink/Repaint.h>
#include <AgentUi/Focus.h>

#include "AgentHold.h"
#include "AgentScreens.h"
#include "activities/Activity.h"

// Focus (docs/agentlink/overhaul/PLAN.md 7.5 to 7.7): one agent as leaves you turn, drawn by
// lib/AgentUi (Focus.h). A rail (back, the agent's name and mark, the seconds left to answer, a
// "1/3" pill when several requests wait, the battery), the leaf tabs, and the leaf.
//
// The Request leaf, while the agent has a waiting request: what is asked (the call's glyph, the
// daemon's title, the agent's note), a content box (the review body's first lines for a diff or a
// plan, else the request's text; a tap opens Review), the project and branch, and the answers:
// Allow (hold 1 s) and Deny, Always with its rule (hold 1.5 s), on PC and Review; options, questions
// and notices as rows and buttons. The daemon refuses shorter holds. Which answers there are and
// what each sends is the button board (rebuild() and activate()); the layout only places them.
// When the request is answered here or on the PC, the next waiting request opens (from any agent),
// or the screen closes (back to the book from the banner).
//
// The Now leaf: the state and how long since it changed, the last calls, the summary, the last
// message as a card (a tap opens it in Review), the keyboard (AgentKeysActivity) and on PC.
//
// Side keys and a sideways swipe turn the leaves (without touch, the side keys move between several
// waiting requests on the Request leaf, and the front keys reach a form's other questions); a swipe up or down moves to
// the next agent in the Deck's order; the pill goes to the next waiting request. Nothing navigates during a hold.
// Opened `requestOnly` (from the keyboard, whose taps a waiting request blocks) it has no tabs, shows
// the request and closes once none waits. Link lost: the last content under hatching, nothing acts.
//
// Repaints by itself only for what is urgent (agentlink::RepaintGate, agentui::urgentHash): the
// request appearing or clearing, its review body or full text arriving, a command's result, an
// armed hold on a board without a vibration motor. Paints through the agent screens' one cadence.
class AgentDetailActivity final : public Activity {
 public:
  AgentDetailActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, uint32_t sid, bool requestOnly = false);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override;

 private:
  enum class Kind : uint8_t { Approve, Always, Deny, Option, Toggle, Send, Dismiss, Focus, Keys, Message, Review };
  struct Button {
    Kind kind = Kind::Focus;
    uint8_t a = 0;  // option index, or question index for Toggle
    uint8_t b = 0;  // option index within the question for Toggle
    uint16_t holdMs = 0;
    char label[56] = {};
  };
  static constexpr size_t MAX_BUTTONS = agentui::FOCUS_ACTS;

  // Rebuilds the button board and the view the render task draws from; call under the render lock.
  void rebuild();
  // Lays the view out and indexes its content box; call under the render lock.
  void layout();
  // Hashes the view into wantUrgent/wantAll.
  void hashScreen();
  void repaint();
  void repaintAfterActivate();
  // Rebuilds and lays out under the render lock.
  void refresh();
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
  // Moves to the waiting request `step` places on; false when there is no other.
  bool switchRequest(int step);
  // Moves to the agent `step` places on in the Deck's order; false when there is no other.
  bool switchAgent(int step);
  // Shows leaf `to` (when there is one), or turns `step` leaves from the current one.
  void showLeaf(agentui::FocusLeaf to);
  void turnLeaf(int step);
  // A form: the next question (after a single pick, or the "1/3" pill), wrapping when `wrap`. Returns
  // true when it moved (and repainted).
  bool nextQuestion(bool wrap);
  // After `pressed` acted: a single pick in a form moves on to the next question (true: repainted).
  bool advanceAfterPick(const Button& pressed);
  bool handleTouch();
  int buttonAt(int x, int y) const;

  uint32_t sid;
  bool requestOnly;
  uint32_t rid = 0;
  uint32_t scannedVersion = 0;
  agentlink::RepaintGate gate;
  uint32_t wantUrgent = 0;
  uint32_t wantAll = 0;
  uint32_t shownAll = 0;
  bool detailRequested = false;
  bool reviewRequested = false;
  bool reviewGone = false;  // the review body cannot be fetched (an older daemon): the text instead
  bool presented = false;   // render task: the first paint is drawn
  // The first paint of a diff waits up to OPEN_WAIT_MS for its review body (as Review waits for its
  // text); 0: not waiting.
  static constexpr unsigned long OPEN_WAIT_MS = 700;
  unsigned long openWaitUntil = 0;
  agentui::FocusLeaf leaf = agentui::FocusLeaf::Now;

  // The last message: its id (0 = none); privacy meta: glyph only, no tap.
  uint32_t lm = 0;
  bool cardInert = false;

  Button buttons[MAX_BUTTONS];
  int buttonCount = 0;
  int selected = 0;  // button boards: the one Confirm acts on; touch: the one held
  uint8_t picks[agentlink::MAX_QUESTIONS] = {};

  uint32_t pendingCmd = 0;
  // The command answers the request: once accepted, the request's clear closes the screen (or opens
  // the next), so nothing is painted unless the clear is late (ANSWER_CLEAR_MS).
  bool pendingAnswers = false;
  static constexpr unsigned long ANSWER_CLEAR_MS = 1500;
  // After a command is sent the screen waits up to CMD_FOLD_MS for its result, so a quick answer
  // costs one refresh instead of two. 0: not waiting.
  static constexpr unsigned long CMD_FOLD_MS = 300;
  unsigned long foldUntil = 0;
  const char* feedback = nullptr;  // a tr() string, or nullptr; a refusal is drawn on its button
  char feedbackMsg[48] = {};
  int feedbackAct = -1;  // the button the feedback is about

  // A press on a button, by finger or by Confirm; hold buttons arm after their time.
  AgentHold hold;

  agentui::FocusView view;  // what the render task draws (written under the render lock)
  agentui::FocusLayout geo;
};

// PLAN 11.2: an activity object within 6 KB.
static_assert(sizeof(agentui::FocusView) + sizeof(agentui::FocusLayout) + 20 * 64 <= 6144, "Focus fits 6 KB");
#endif

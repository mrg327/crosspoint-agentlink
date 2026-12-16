#pragma once

#if defined(CROSSPOINT_AGENTLINK)
#include <AgentLink/Model.h>
#include <AgentLink/Repaint.h>
#include <AgentUi/Focus.h>

#include "AgentHold.h"
#include "AgentScreens.h"
#include "activities/Activity.h"

namespace agentlink {
class Link;
}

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
// The Now leaf (REFINE 6.6): the same zones in every state. The state block is the state glyph, what
// it does in one or two lines and its age. The content block holds the last message as text (a tap
// opens it in Review), the agent's question with its suggested replies (hold 1 s: typed), a failed
// turn's error or a job's time and exit status; a queued message takes its last row (its cross drops
// it). The bar: Type (AgentKeysActivity), More, and Stop (hold 1 s) while the agent works. More's
// sheet holds Open on the PC, Notify when done and Snooze 30 min (toggles that keep the sheet open)
// and Run again for a job that ended (hold 1 s). An act the PC does not offer is left out. What each
// sends is agentui::focusCommand(); a refusal shows a cross and the daemon's reason for 1.5 s.
//
// Details (the Trail leaf, REFINE 6.7), when the daemon serves graphs and the session is not a job:
// the model and mode, the branch and pull request, the context, the turn's figures, then the turn's
// newest 64 calls as a map and a foot line that names the call tapped. The graph is asked for when
// the leaf opens and then only when a touch on the leaf finds the call count moved (at most every
// GRAPH_EVERY_MS). It never repaints by itself.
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
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override;

 private:
  // Now: one of the Now leaf's acts (`a` its index in the view's acts; agentui::focusCommand).
  enum class Kind : uint8_t { Approve, Always, Deny, Option, Toggle, Answer, Send, Dismiss, Focus, Review, More, Now };
  struct Button {
    Kind kind = Kind::Focus;
    uint8_t a = 0;     // option index, or question index for Toggle; the act for Now
    uint8_t b = 0;     // option index within the question for Toggle
    bool off = false;  // drawn off: nothing happens
    uint16_t holdMs = 0;
    uint32_t rid = 0;    // the request it answers (0: the Now leaf's)
    uint32_t sid = 0;    // the agent it acts on
    uint32_t rule = 0;   // Always: Link::ruleHash of the rule it saves
    uint32_t label = 0;  // the hash of its label (the label itself is in the view's act)
  };
  static constexpr size_t MAX_BUTTONS = agentui::FOCUS_ACTS;
  // rebuild() adds a full form's buttons (issue #9).
  static_assert(MAX_BUTTONS >= static_cast<size_t>(agentui::FOCUS_FORM_ACTS),
                "a form of caps.ql questions and options keeps every button");
  // PLAN 11.2: an activity object within 6 KB; 9 KB with a larger form (agentui::FOCUS_LARGE_FORM).
  static_assert(sizeof(agentui::FocusView) + sizeof(agentui::FocusLayout) + MAX_BUTTONS * sizeof(Button) <=
                    (agentui::FOCUS_LARGE_FORM ? 9216 : 6144),
                "Focus fits 6 KB (9 KB with a larger form)");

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
  // The answer keyboard for question `qi` of the current request (kbStartAnswer): Done keeps its
  // draft and closes, back here.
  void openAnswerKeys(uint8_t qi);
  // Back from the message or the keyboard: rebuild and mark what the panel will show.
  void returned();
  // Ends a press in progress without acting: the request, the agent or the leaf under it changed
  // (core STANDING-RULES.md: a hold is cancelled when its request is answered, replaced or cleared).
  void dropHold();
  // Moves to the waiting request `step` places on; false when there is no other.
  bool switchRequest(int step);
  // Moves to the agent `step` places on in the Deck's order; false when there is no other.
  bool switchAgent(int step);
  // Shows agent `to` from its Now (or Request) leaf, as a fresh open does.
  void showAgent(uint32_t to);
  // Proto 0.34: a session chosen on another device opens here, unless the user is busy. True: shown.
  bool followSel(agentlink::Link& link);
  // Shows leaf `to` (when there is one), or turns `step` leaves from the current one.
  void showLeaf(agentui::FocusLeaf to);
  void turnLeaf(int step);
  void closeSheet();
  bool onSheet(const Button& button) const;
  bool moveSheetRow(int step);
  // A form: the next question (after a single pick, or the "1/3" pill), wrapping when `wrap`. Returns
  // true when it moved (and repainted).
  bool nextQuestion(bool wrap);
  // After `pressed` acted: a single pick in a form moves on to the next question (true: repainted).
  bool advanceAfterPick(const Button& pressed);
  bool handleTouch();
  int buttonAt(int x, int y) const;
  // Asks for the session's graph: always when `opening` the leaf that shows it, else only when the
  // call count moved since the last ask and GRAPH_EVERY_MS passed. True when it asked: the next paint
  // then waits up to GRAPH_WAIT_MS for it (graphWaitUntil).
  bool askGraph(bool opening);
  // Paints once the graph asked for is in, or GRAPH_WAIT_MS passed.
  void waitForGraph();
  // A touch on the Now or Trail leaf, off its buttons: look again (the graph, the figures).
  void touchedLeaf();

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

  // The graph (Details): when it was last asked for and at which call count.
  static constexpr unsigned long GRAPH_EVERY_MS = 2000;
  static constexpr unsigned long GRAPH_WAIT_MS = 500;
  unsigned long graphAskedAt = 0;  // 0: not asked for this agent
  uint16_t graphAskedN = 0;
  uint32_t graphAskedVer = 0;  // the link's graphVersion() when asked
  uint32_t scannedGraph = 0;
  unsigned long graphWaitUntil = 0;  // 0: not waiting
  // A refusal shows for REFUSED_MS, then goes in one repaint. 0: none shown.
  static constexpr unsigned long REFUSED_MS = 1500;
  unsigned long refusedUntil = 0;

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
  // Over BLE a result takes longer: waiting for it saves the refresh that un-arms the button (audit P1-5).
  static constexpr unsigned long CMD_FOLD_BLE_MS = 800;
  unsigned long foldUntil = 0;
  // While a request counts down, how often to look at its time left (refresh(); paints only a step).
  static constexpr unsigned long COUNTDOWN_CHECK_MS = 5000;
  unsigned long countdownCheckedAt = 0;
  const char* feedback = nullptr;  // a tr() string, or nullptr; a refusal is drawn on its button
  char feedbackMsg[48] = {};
  int feedbackAct = -1;  // the button the feedback is about
  // A Now command the daemon accepted whose effect comes with the next session update (the bell
  // filled, the queued card gone, a job at work again): the repaint is held for it, up to EFFECT_MS,
  // so the result and its effect show in one refresh. None: not waiting.
  static constexpr unsigned long EFFECT_MS = 600;
  agentui::FocusCmd sentNow = agentui::FocusCmd::None;
  agentui::FocusCmd effectCmd = agentui::FocusCmd::None;
  bool effectSnooze = false;  // the Snooze sent: on (30 min) or off (0)
  bool effectShown() const;
  // The button pressed, as it was on the press: a board rebuilt under a held finger (a card came or
  // went and the acts moved, another request or agent took the screen, the rule changed) sends
  // nothing on release.
  Button pressed;
  bool stillPressed(const Button& now) const;
  static bool sameButton(const Button& x, const Button& y);
  // The last press on a hold button was let go too early (on shortPressed).
  bool shortPress = false;
  // Open on PC: the command awaited, then the PC and "Answer on PC" for HANDED_MS (a tap skips it)
  // before the next request or back; the request's clear waits for it. 0: none.
  static constexpr uint32_t HANDED_MS = 2000;
  uint32_t handedCmd = 0;
  unsigned long handedUntil = 0;
  int8_t trailSel = -1;    // the Trail's tapped call
  bool sheetOpen = false;  // the Request page's sheet (More) covers its bar
  int8_t sheetRow = -1;    // the sheet's row framed by the side keys (-1: none)
  // A form: a single pick shows for PICK_ECHO_MS, then the next question (0: none due).
  static constexpr uint32_t PICK_ECHO_MS = 700;
  unsigned long advanceAt = 0;
  void keepPicks();
  // Restores a kept form's picks and page for this rid; false when there was none (a fresh form:
  // applyDefaultPicks() pre-selects its df's instead).
  bool restorePicks();
  // A fresh form's non-typed-only questions start with their df (default picks); never auto-submits.
  void applyDefaultPicks();
  bool goToQuestion(int to);
  bool prevQuestion();
  Button shortPressed;

  // A press on a button, by finger or by Confirm; hold buttons arm after their time.
  AgentHold hold;

  agentui::FocusView view;  // what the render task draws (written under the render lock)
  agentui::FocusLayout geo;

  // What a touch acts on is what the panel shows (audit P0-3): `geo` and the board are rebuilt as
  // the model changes, before the gate lets them be painted. boardNow hashes what a touch would hit
  // now (leaf, request, tabs, pill, content box, every act's box and meaning), boardShown what the
  // last paint asked for. While they differ a touch acts on nothing and paints the screen; after a
  // paint that changed them, the guard keeps touches off until it is on the panel and settled.
  // pressBoard is the board a held press began on: its held samples need only that board
  // (agentlink::touchCounts), not a settle that a paint during the hold restarted.
  uint32_t boardNow = 0;
  uint32_t boardShown = 0;
  uint32_t pressBoard = 0;
  agentlink::TouchGuard guard;
  bool touchLive() const;
};

#endif

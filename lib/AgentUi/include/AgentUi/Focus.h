#pragma once

#include <AgentLink/Link.h>
#include <AgentLink/Model.h>

#include <cstddef>
#include <cstdint>

#include "Box.h"
#include "Canvas.h"
#include "Kinds.h"
#include "Kit.h"
#include "Review.h"
#include "Text.h"
#include "Tokens.h"

// Focus (PLAN 7.5 to 7.7): one agent as leaves you turn. The shell is a rail, a row of leaf tabs
// and the leaf under them. The Request leaf shows what a waiting request asks (an approval with its
// content box, a choice of options, a question, a form of questions, a notice) and its answers; the
// Now leaf what the agent is doing. Which answers there are, and what each sends, is the activity's
// (AgentDetailActivity's button board): the view takes them in its order as `acts`, the layout gives
// each its box at the same index. Built in loop(), laid out from Tokens only, drawn through a Canvas.
namespace agentui {

enum class FocusLeaf : uint8_t { Request, Now };

// What the Request leaf asks.
enum class FocusVariant : uint8_t {
  Approval,  // allow and deny (always, on PC, review), with the content box
  Options,   // an approval answered by picking one of the daemon's options, with the content box
  Question,  // one question: its text, its options as rows, send
  Form,      // several questions, one at a time behind a "1/3" pill
  Notice,    // a notice to dismiss, with the content box
};

// What the content box holds.
enum class FocusContent : uint8_t {
  None,  // nothing to show (privacy meta): the kind's glyph
  Diff,  // the review body's first lines, as Review draws them; until it is in, the path and counts
  Plan,  // the plan's first lines in Body
  Text,  // the request's text in Code
};

// One answer, as the activity's button board has it. Its box is FocusLayout::acts at the same index.
enum class FocusAct : uint8_t {
  Allow,    // primary, check, hold 1 s
  Deny,     // outline, cross, tap
  Always,   // the standing rule, hold 1.5 s
  OnPc,     // quiet, the monitor, tap
  Review,   // quiet, the eye, tap: opens Review
  Option,   // a row: one of the daemon's options (a grant takes a hold)
  Toggle,   // a row: an option of question `a` (`b` its index); picked rows are inverted
  Send,     // primary, send, hold 1 s
  Dismiss,  // outline, check, tap: acknowledges a notice
  Keys,     // the Now leaf: the keyboard
  Message,  // the Now leaf: the message card, opens Review
};

constexpr int FOCUS_ACTS = 20;
struct FocusActView {
  FocusAct act = FocusAct::OnPc;
  uint8_t a = 0;
  uint8_t b = 0;
  bool picked = false;
  char label[49] = {};  // an option's text
};

// ---- The content box's text: the start of a review body or a request's text, and its line index.

constexpr size_t FOCUS_TEXT_MAX = 1024;
constexpr size_t FOCUS_SPANS = 18;      // 15 lines, a line to tell more is there, the left-out line
constexpr int FOCUS_BOX_LINES_MIN = 6;  // the box never holds fewer (tests)

struct FocusExcerpt {
  ReviewKind kind = ReviewKind::Command;
  bool cut = false;  // the source goes on past what is held
  uint16_t len = 0;
  uint16_t count = 0;    // spans in use (0 until indexed)
  uint16_t dropped = 0;  // source lines past the spans
  uint32_t textHash = 0;
  uint32_t indexedFor = 0;  // textHash and width the spans were built for; 0 = not indexed
  char text[FOCUS_TEXT_MAX + 1] = {};
  LineSpan spans[FOCUS_SPANS] = {};
};

// Copies `len` bytes of `text` (cut at FOCUS_TEXT_MAX on a line or character boundary). The index
// is kept when the text and kind are what it already holds.
void setFocusExcerpt(FocusExcerpt& out, ReviewKind kind, const char* text, size_t len, bool cut);
// Indexes the text for a box `width` px wide, unless it already is. Needs the canvas's metrics (the
// render lock on the reader).
void indexFocusExcerpt(const Canvas& canvas, int width, FocusExcerpt& ex);

// ---- The view.

constexpr int FOCUS_STEPS = 3;

struct FocusView {
  // The shell.
  FocusLeaf leaf = FocusLeaf::Now;
  bool tabs = true;         // false when opened for its request only: no tabs
  bool hasRequest = false;  // this agent has a waiting request: the Request tab
  bool asks = false;        // that request is a question: its tab shows the question mark
  bool lost = false;        // the link is down: the content stays, nothing acts
  bool job = false;         // a shell job, not an agent
  uint8_t agent = AL_AGENT_OTHER;
  Look look = Look::Idle;  // the agent's state: the Now tab and the Now leaf
  int8_t battery = -1;
  uint8_t waitIndex = 0;  // the count pill "i/n" when waitCount > 1: this request's place (1-based)
  uint8_t waitCount = 0;
  int8_t selected = -1;  // button boards: the act Confirm works on, drawn with a ring
  uint32_t rid = 0;
  uint32_t leftS = 0;  // the answer window's seconds left as of this paint; 0 = none
  char name[33] = {};

  // The Request leaf.
  FocusVariant variant = FocusVariant::Approval;
  FocusContent content = FocusContent::Text;
  uint8_t kind = KIND_OTHER;  // the call's kind: the title's glyph
  bool failedNotice = false;  // a notice of a failure (its title glyph)
  bool loading = false;       // Diff: the body is not in yet; the box shows the path and the counts
  bool hasCounts = false;
  uint32_t addN = 0;
  uint32_t delN = 0;
  uint8_t qIndex = 0;  // Question and Form: the question shown
  uint8_t qCount = 0;
  char title[41] = {};
  char note[121] = {};
  char project[33] = {};
  char branch[33] = {};
  char rule[161] = {};
  char question[161] = {};
  FocusExcerpt excerpt;

  // The answers, in the activity's order.
  FocusActView acts[FOCUS_ACTS];
  uint8_t actCount = 0;
  int8_t armed = -1;    // an act whose hold reached its time: drawn inverted
  int8_t refused = -1;  // an act the daemon refused: a cross, and `reason` under the actions
  char reason[48] = {};

  // The Now leaf.
  uint8_t stepCount = 0;
  uint8_t steps[FOCUS_STEPS] = {};  // call kinds, newest first
  bool cardInert = false;           // a message exists but its text is withheld (privacy meta)
  uint32_t lm = 0;                  // the last message's id; 0 = none
  char age[8] = {};
  char summary[81] = {};
  char preview[161] = {};
};

// The parts of the view that come from the model, for request `a` of session `s` (may be null).
// `detail` is the link's one fetched text: used when it is this request's review body or full text.
// `reviewGone`: its review body cannot be fetched (the text is shown instead). Leaves the shell, the
// acts and the Now leaf as they are.
void focusRequestFrom(const agentlink::Attention& a, const agentlink::Session* s, const agentlink::Detail* detail,
                      uint8_t privacy, uint32_t nowMs, uint32_t nowUnix, FocusView& out, bool reviewGone = false);
// The Now leaf and the state for session `s`.
void focusNowFrom(const agentlink::Session& s, bool waiting, bool asks, uint32_t nowUnix, uint8_t privacy,
                  FocusView& out);

// ---- The layout: every zone and everything you can tap. From Tokens only.

constexpr int FOCUS_TABS = 3;
constexpr int FOCUS_TIMER_W = 88;  // the hourglass and "300s"
constexpr int FOCUS_PILL_W = 64;   // "1/3"
constexpr int FOCUS_ROW_H = 72;    // an option
constexpr int FOCUS_TITLE_H = 44;
constexpr int FOCUS_NOTE_H = 30;
constexpr int FOCUS_CONTEXT_H = 30;
constexpr int FOCUS_FOOT_H = 24;   // the eye and the open mark at the box's foot
constexpr int FOCUS_STATE_H = 72;  // the Now leaf's state row
constexpr int FOCUS_SUMMARY_LINES = 2;
constexpr int FOCUS_QUESTION_LINES = 5;  // Body lines a question takes at most

struct FocusLayout {
  RailLayout rail;
  Box mark;   // the agent's mark
  Box timer;  // the hourglass and the seconds, or the struck PC
  Box pill;   // the count pill; empty without
  Box tabRow;
  uint8_t tabCount = 0;
  Box tabs[FOCUS_TABS];
  FocusLeaf tabLeaf[FOCUS_TABS] = {};
  int8_t activeTab = -1;
  Box leaf;  // everything under the tabs

  // The Request leaf.
  Box title;
  Box qpill;  // Form: the question's "1/3", a tap shows the next
  Box note;
  Box question;  // Question and Form: the question's text
  Box content;   // the box's frame (a tap opens Review)
  Box text;      // its lines
  Box foot;      // the eye and the open mark
  int lineH = 0;
  int boxLines = 0;
  Box context;   // the project and the branch; a refused answer's reason in their place
  Box sendSlot;  // Question and Form: where Send is, drawn off until every question is picked

  // The Now leaf.
  Box state;
  Box summary;
  Box card;
  Box cardText;
  int cardLines = 0;

  Box acts[FOCUS_ACTS];  // at the index of FocusView::acts; empty: not shown
};

void layoutFocus(const Box& area, const FocusView& view, FocusLayout& out);
void drawFocus(Canvas& canvas, const FocusLayout& layout, const FocusView& view);

// More to read than the content box shows (its foot shows the eye and the open mark).
bool focusMore(const FocusLayout& layout, const FocusView& view);

// What a tap at (x, y) does. `index`: the act (Act) or the tab (Tab).
enum class FocusHit : uint8_t { None, Back, Pill, Tab, QuestionPill, Content, Act };
FocusHit hitFocus(const FocusLayout& layout, const FocusView& view, int x, int y, int* index = nullptr);

// What the repaint gate compares: urgent is the request appearing or clearing, its content arriving,
// its answers and their picks, an armed hold, a refusal, the link, and the Now leaf's state into
// needs you, done or failed and its message; never the countdown or an age. All is everything drawn.
uint32_t urgentHash(const FocusView& view);
uint32_t allHash(const FocusView& view);

// PLAN 11.1: Focus's view and layout within 5 KB.
static_assert(sizeof(FocusView) + sizeof(FocusLayout) <= 5120, "Focus's view and layout fit 5 KB");

}  // namespace agentui

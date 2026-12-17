#pragma once

#include <AgentLink/Link.h>
#include <AgentLink/Model.h>

#include <cstddef>
#include <cstdint>

#include "Box.h"
#include "Canvas.h"
#include "Kinds.h"
#include "Parts.h"
#include "Review.h"
#include "Text.h"
#include "Tokens.h"

namespace agentui {

// ---- Figures of a session, as Details shows them.
constexpr uint8_t NO_EXIT = 0xFF;   // exitCode: none
constexpr uint8_t CTX_NONE = 0xFF;  // ctx: unknown

// The turn's figures (session keys 30-34): files, +added -removed, tests, duration.
struct TurnChips {
  uint8_t has = 0;  // agentlink::TURN_* bits
  bool tp = false;
  uint16_t fc = 0;
  uint32_t la = 0;
  uint32_t lr = 0;
  uint32_t dur = 0;
};
TurnChips turnChipsOf(const agentlink::TurnFigures& t);
// A job's exit status clamped to 0..254, NO_EXIT for none.
uint8_t exitCodeOf(const agentlink::Session& s);

}  // namespace agentui

// Focus (PLAN 7.5 to 7.8, REFINE.md 6.5): one agent as pages you turn. The shell is the head (back,
// the agent's name, the countdown while a request waits, a page dot for each page, the battery) and
// the page under it; the lost band under the head while the link is down. The Request page shows what
// a waiting request asks (an approval with its content in the open, a choice of options, a question,
// a form of questions, a notice), a notice line, and its answers as one bar of three cells: the left
// (Deny or Dismiss, a tap), More, the right (Allow or Send, a hold); the rest (Always allow with its
// rule, Answer on the PC, Read it all) is behind More, on the sheet. The Now page (REFINE.md 6.6)
// shows the agent's state in one block (its glyph, what it does, its age) and one content block (the
// last message, its question with reply rows, the error, the job, the queued message), the notice
// line and a bar of Type, More and Stop; the rest (Open on the PC, Notify when done, Snooze, Run
// again) is on the sheet. Details, the Trail page (6.7), holds the agent's model, branch, context and
// the turn's figures as four lines of tags, and the turn's calls as a map. The Request page's answers
// are the activity's (AgentDetailActivity's button board): the view takes them in its order as
// `acts`. The Now page's acts come from focusNowActs() and what each sends from focusCommand(). The
// layout gives each act its box at the same index. Built in loop(), laid out from Tokens only, drawn
// through a Canvas.
namespace agentui {

enum class FocusLeaf : uint8_t { Request, Now, Trail };

// What the Request leaf asks.
enum class FocusVariant : uint8_t {
  Approval,  // allow and deny (always, on PC, review), with its content
  Options,   // an approval answered by picking one of the daemon's options, with its content
  Question,  // one question: its text, its options as rows, send
  Form,      // several questions, one at a time behind a "1/3" tag
  Notice,    // a notice to dismiss, with its content
};

// What the content shows, in the open (no frame).
enum class FocusContent : uint8_t {
  None,  // nothing to show (privacy meta): the block stays empty
  Diff,  // the review body's first lines, as Review draws them; until it is in, the path and counts
  Plan,  // the plan's first lines in Read
  Text,  // the request's text in Fine
};

// One answer, as the activity's button board has it. Its box is FocusLayout::acts at the same index.
enum class FocusAct : uint8_t {
  Allow,    // the bar's right cell, the check, hold 1 s
  Deny,     // the bar's left cell, the cross, tap
  Always,   // the sheet's first row: the standing rule, hold 1.5 s
  OnPc,     // the sheet: "Answer on the PC", tap
  Review,   // the sheet: "Read it all", tap: opens Review
  Option,   // a row: one of the daemon's options (a grant takes a hold)
  Toggle,   // a row: an option of question `a` (`b` its index); a picked row has a 4 px frame and a check
  Answer,   // a row: question `a`'s typed answer -- "Other" beside its Toggle rows, or a Text/Number
            // box on its own; `label` is its current text (a draft, the default, or a placeholder);
            // tap opens the answer keyboard
  Send,     // the bar's right cell, send, hold 1 s
  Dismiss,  // the bar's left cell (a row of the sheet beside Deny), the check, tap: acknowledges a notice
  More,     // the bar's middle cell, tap: opens the sheet
  Keys,     // the Now page's left cell: Type, the keyboard
  Message,  // the Now page: the last message's text, a tap opens it in Review
  Unqueue,  // the Now page: the queued row's cross, tap: drops it
  Reply,    // the Now page: suggested reply `a` as an option row, hold 1 s: types it
  Rerun,    // the Now page's sheet: a job that ended, hold 1 s: runs it again
  Stop,     // the Now page's right cell while the agent works: hold 1 s: interrupts the turn
  Bell,     // the Now page's sheet: tap: notify when done, on or off (a 4 px frame and a check when on)
  Snooze,   // the Now page's sheet: tap: no banner, pip or glow from this agent for 30 minutes, or none
  Evict,    // the Now page's sheet: hold 1 s: off this reader's list until it needs the user (0.36)
};

// An act that is a row of the sheet on either page (Dismiss is one only beside Deny).
bool focusSheetAct(FocusAct act);

// An option row's text, whole: an approval's option (caps.tc opt) or an ask option's label (al).
constexpr size_t FOCUS_LABEL_CAP = 1 + (agentlink::TC_LIMIT[agentlink::TC_OPT] > agentlink::TC_LIMIT[agentlink::TC_AL]
                                            ? agentlink::TC_LIMIT[agentlink::TC_OPT]
                                            : agentlink::TC_LIMIT[agentlink::TC_AL]);
struct FocusActView {
  FocusAct act = FocusAct::OnPc;
  uint8_t a = 0;
  uint8_t b = 0;
  bool picked = false;
  bool off = false;                  // does nothing (a locked Always row)
  uint16_t holdMs = 0;               // the hold it needs (0: by its kind, focusActHoldMs()); drawn as the hold mark
  char label[FOCUS_LABEL_CAP] = {};  // an option's or a reply's text; a sheet row's words; a Now button's word
};

// ---- The content's text: the start of a review body or a request's text, and its line index.

constexpr size_t FOCUS_TEXT_MAX = 1024;
constexpr size_t FOCUS_SPANS = 23;  // 21 lines, a line to tell more is there, the left-out line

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
// Indexes the text for a text box `width` px wide, unless it already is. Needs the canvas's metrics (the
// render lock on the reader).
void indexFocusExcerpt(const Canvas& canvas, int width, FocusExcerpt& ex);

// ---- The view.

constexpr int FOCUS_NODES = static_cast<int>(agentlink::GRAPH_MAX_NODES);
constexpr int FOCUS_LANES = static_cast<int>(agentlink::GRAPH_MAX_LANES);
constexpr int FOCUS_REPLIES = static_cast<int>(agentlink::MAX_REPLIES);
// The most acts one screen holds, from the limits told to the daemon (issue #9: 20 left a 6 x 6
// form's last question without its options, and without Send).
// A form: per question its options and one typed answer, then Send, Dismiss, Open on the PC, Review, More.
constexpr int FOCUS_FORM_ACTS = static_cast<int>(agentlink::MAX_QUESTIONS * (agentlink::MAX_QUESTION_OPTS + 1)) + 5;
// An approval: its options (or Allow and Deny), Always, then Dismiss, Open on the PC, Review, More.
constexpr int FOCUS_CHOICE_ACTS = static_cast<int>(agentlink::MAX_OPTS > 2 ? agentlink::MAX_OPTS : 2) + 5;
// The Now leaf (focusNowActs): Message, Unqueue, the replies, Keys, Stop, OnPc, Bell, Snooze, Rerun,
// Evict, More.
constexpr int FOCUS_NOW_ACTS = FOCUS_REPLIES + 10;
constexpr int focusMax(const int a, const int b) { return a > b ? a : b; }
constexpr int FOCUS_ACTS = focusMax(FOCUS_FORM_ACTS, focusMax(FOCUS_CHOICE_ACTS, FOCUS_NOW_ACTS));
static_assert(FOCUS_ACTS <= 127, "selected, armed, refused and holdHint index the acts with an int8_t");
// A kept option description's bytes (with the null): QUESTION_DESC_CAP 1 (no descriptions on the
// wire, the default board) keeps none; a board that sends them (the X4 Pro) keeps one short line.
constexpr int FOCUS_OPT_DESC_CAP = agentlink::QUESTION_DESC_CAP > 1 ? 16 : 1;

struct FocusView {
  // The shell.
  FocusLeaf leaf = FocusLeaf::Now;
  bool paged = true;        // false when opened for its request only: one page, no dots
  bool hasRequest = false;  // this agent has a waiting request: the Request page
  bool asks = false;        // that request is a question
  bool lost = false;        // the link is down: the content stays, nothing acts
  bool job = false;         // a shell job, not an agent
  uint8_t agent = AL_AGENT_OTHER;
  State state = State::Idle;  // the agent's state: the Now page
  int8_t battery = -1;
  bool handed = false;           // Open on PC went through: the leaf shows the PC and `pcWord` a moment
  const char* pcWord = nullptr;  // "Answer on PC", from tr()
  uint8_t waitIndex = 0;         // the tag "i/n" when waitCount > 1: this request's place (1-based)
  uint8_t waitCount = 0;
  int8_t selected = -1;  // button boards: the act Confirm works on (its 4 px underline)
  // The sheet (the activity's two bytes): open over the bar of the Request or the Now page, and the row
  // the side keys frame (-1: none). focusRequestFrom() closes it when the request or its rule changes.
  bool sheet = false;
  int8_t sheetRow = -1;
  uint32_t rid = 0;
  uint32_t leftS = 0;  // the answer window's seconds left as of this paint; 0 = none
  char name[33] = {};

  // The Request page.
  FocusVariant variant = FocusVariant::Approval;
  FocusContent content = FocusContent::Text;
  uint8_t kind = KIND_OTHER;  // the call's kind: the title's glyph
  bool failedNotice = false;  // a notice of a failure (its title glyph)
  bool loading = false;       // Diff: the body is not in yet; the content shows the path and the counts
  bool hasCounts = false;
  uint32_t addN = 0;
  uint32_t delN = 0;
  uint8_t qIndex = 0;  // Question and Form: the question shown; qCount on a Form: the picks before Send
  uint8_t qCount = 0;
  // a Form's questions, by their headers (the summary); a longer one (no header: its text) ends in "…"
  char qHeads[agentlink::MAX_QUESTIONS][sizeof(agentlink::Question::header)] = {};
  bool qMulti = false;  // the question shown: a multi-select (its Toggle rows draw a box, else a circle)
  // The question shown: each option's description, under its label (empty: none kept, QUESTION_DESC_CAP 1)
  char optDescs[agentlink::MAX_QUESTION_OPTS][FOCUS_OPT_DESC_CAP] = {};
  char title[41] = {};  // one line: a longer caps.tc title is whole in the model, Deck and Home
  char note[121] = {};
  char project[33] = {};
  char branch[33] = {};
  char rule[161] = {};
  uint8_t ruleScope = 0;           // AL_RULE_SCOPE_*: the Always row's scope mark
  bool ruleWide = false;           // the rule matches anything ("*"): a warning on the row
  bool ruleLocked = false;         // the rule does not fit the row whole: Always is off (fitFocusRule)
  const char* ruleLong = nullptr;  // from tr(): what a locked rule says, on the notice line and its row
  char question[161] = {};
  FocusExcerpt excerpt;

  // The answers, in the activity's order.
  FocusActView acts[FOCUS_ACTS];
  uint8_t actCount = 0;
  int8_t armed = -1;               // an act whose hold reached its time: drawn black
  int8_t refused = -1;             // an act the daemon refused: `reason` on the notice line
  int8_t holdHint = -1;            // an act let go too early: `holdText` on the notice line (a sheet row: its mark)
  const char* holdText = nullptr;  // with holdHint, from tr(): what to do
  char reason[48] = {};

  // The Now page.
  bool trail = false;       // Details: the daemon serves graphs and the session is not a job
  bool working = false;     // the agent works: what it does in the state block, Stop, Notify
  bool ntf = false;         // notify when done is armed (its sheet row on)
  bool snoozed = false;     // no banner, pip or glow from this agent for now (its sheet row on)
  bool onPc = false;        // it waits on the PC (a request left the reader): the state block says so
  uint8_t pcWhy = 0;        // why it left: AL_CLEAR_WHY_EXPIRED adds the struck hourglass to the head
  bool failedTurn = false;  // the last turn failed, until the next starts: its error text (session er)
                            // in `summary`, drawn in the content block
  bool cardInert = false;   // a message exists but its text is withheld (privacy meta)
  bool previewCut = false;  // the message goes on past `preview`: the dog-ear
  bool jobRunning = false;
  uint8_t ctx = CTX_NONE;      // Details: context fill, percent
  uint8_t pm = 0;              // Details: permission mode, its mark when not default
  uint8_t prs = 0;             // Details: the pull request's review state
  uint8_t rpCount = 0;         // suggested replies held in rp
  uint8_t exitCode = NO_EXIT;  // a job's exit status
  int16_t jobFill = -1;        // a running job's elapsed time against its estimate, per mille
  uint32_t jobS = 0;           // a job's elapsed (running) or whole (ended) time, s
  uint32_t pr = 0;             // Details: the branch's pull request; 0 = none
  uint32_t lm = 0;             // the last message's id; 0 = none
  TurnChips turn;              // Details: the last finished turn's figures
  char age[8] = {};
  char model[17] = {};
  char summary[81] = {};  // what it does (a job: its command); after a failed turn, its error text
  char preview[161] = {};
  char qd[49] = {};                 // the queued message's start
  char ask[121] = {};               // the agent's closing question (session q)
  char rp[FOCUS_REPLIES][25] = {};  // its suggested replies

  // Details (the Trail leaf): the daemon's graph of this session (core GRAPH.md).
  bool graphIn = false;  // a graph of this session is held (else the map waits for it)
  uint8_t nodeCount = 0;
  int8_t trailSel = -1;              // a tapped call: named in the foot line, with the PC mark (its detail is there)
  uint16_t calls = 0;                // calls in the turn (session n), 0 = unknown
  uint32_t drop = 0;                 // older calls left out
  uint16_t nodes[FOCUS_NODES] = {};  // oldest first; bits 0-3 kind, 4-5 state, 6-8 lane, 9 fork, 10 merge
  uint8_t la[FOCUS_LANES] = {};      // per lane, the sub-agent's kind
  const char* trailWord = nullptr;   // the picked call's kind in words ("Tests"), from tr()
};

// A Form's last page: every question's picks, with Send (the user test wanted them before sending).
inline bool focusSummary(const FocusView& v) {
  return v.variant == FocusVariant::Form && v.qCount > 1 && v.qIndex == v.qCount;
}

// The parts of the view that come from the model, for request `a` of session `s` (may be null).
// `detail` is the link's one fetched text: used when it is this request's review body or full text.
// `reviewGone`: its review body cannot be fetched (the text is shown instead). Leaves the shell, the
// acts and the Now leaf as they are.
void focusRequestFrom(const agentlink::Attention& a, const agentlink::Session* s, const agentlink::Detail* detail,
                      uint8_t privacy, uint32_t nowMs, uint32_t nowUnix, FocusView& out, bool reviewGone = false);
// The Now and Trail leaves and the state for session `s`. `graph` (may be null) is the link's one
// graph: used when it is this session's (Details' map).
void focusNowFrom(const agentlink::Session& s, bool waiting, uint32_t nowUnix, uint8_t privacy, FocusView& out,
                  const agentlink::Graph* graph = nullptr);

// ---- The Now leaf's acts and what each sends.

// What the activity knows that the view does not.
struct FocusNowCaps {
  bool canType = false;  // agentscreens::canType(): the keyboard opens for this agent
  bool types = false;    // the daemon types into terminals (welcome replies): stop and replies work
  bool evicts = false;   // Link::curateOffered(): the session can leave this reader's list
};
// Replaces the view's acts with the Now page's, in this order: the message, the queued message's
// cross, the suggested replies (a daemon that types), Type (an agent the keyboard opens for), Stop
// (while it works, a daemon that types), the sheet's rows (Open on the PC; Notify while it works;
// Snooze; Run again for a job that ended; Remove from this reader, with a daemon that curates), and More. An act that
// does not apply now is left out: it has no cell, no row and no box.
void focusNowActs(FocusView& v, const FocusNowCaps& caps);

// The command behind a Now leaf act. `holdMs` is the hold it needs (the daemon's floor), `arg` the
// reply's index or the snooze's minutes. None for an act that is off, out of range or not the Now
// leaf's (the Request leaf's answers are the activity's board).
enum class FocusCmd : uint8_t {
  None,
  OpenKeys,     // AgentKeysActivity
  OpenMessage,  // Review of the last message
  Focus,        // Link::focus
  Cancel,       // Link::cancel, hold
  NotifyOn,     // Link::notifyDone(sid, true)
  NotifyOff,    // Link::notifyDone(sid, false)
  Snooze,       // Link::snooze(sid, arg): FOCUS_SNOOZE_MIN, or 0 to end a snooze
  Unqueue,      // Link::unqueue
  TypeReply,    // Link::typeReply(sid, arg), hold
  Rerun,        // Link::rerun, hold
  Evict,        // Link::evict, hold
};
constexpr uint8_t FOCUS_SNOOZE_MIN = 30;
struct FocusCommand {
  FocusCmd cmd = FocusCmd::None;
  uint16_t holdMs = 0;
  uint8_t arg = 0;
};
FocusCommand focusCommand(const FocusView& v, int act);
// The hold act `act` needs, in ms (0: a tap): its own holdMs, else by its kind (Allow and Send 1 s,
// Always 1.5 s), else the Now leaf's command's.
uint32_t focusActHoldMs(const FocusView& v, int act);

// ---- The layout: every zone and everything you can tap. From Tokens only.

constexpr int FOCUS_PAGES = 3;           // Request, Now, Trail: a dot each in the head
constexpr int FOCUS_TAG_W = 72;          // the title row's "1/3": the waiting requests, a tap for the next
constexpr int FOCUS_QTAG_W = 104;        // a form's question tag: the question mark and "2/3"
constexpr int FOCUS_OPTION_H = 56;       // an option row in the content block
constexpr int FOCUS_QUESTION_LINES = 5;  // Read lines a question takes at most
constexpr int FOCUS_RULE_LINES = 2;      // Fine lines a standing rule takes at most in the sheet
constexpr int FOCUS_SHEET_ORDER = 8;     // the sheet's rows in their order (focusSheetAct)
constexpr int FOCUS_STATE_LINES = 2;     // Label lines in the Now page's state block
constexpr int FOCUS_AGE_W = TAG_W;       // the state block's age tag: a 24 px glyph and "14m"
constexpr int FOCUS_TAG_LINES = 4;       // Details: model and mode, branch and pull request, context, the turn
constexpr int FOCUS_CELL_W = 48;         // Details: a call in the map
constexpr int FOCUS_CELL_H = 64;         // its row: the agent's line, and a sub-agent's call under it
constexpr int FOCUS_TRAIL_COLS = 9;

// The head's boxes that a touch or a test needs; drawFocus lays the head out again from them to draw
// the name and the battery (and the lost band under it).
struct FocusHead {
  Box head;
  Box back;
  Box timer;  // the countdown; empty on a page without one
  Box dots;   // the page dots; empty with one page
};

struct FocusLayout {
  FocusHead head;
  uint8_t pageCount = 0;
  FocusLeaf pageLeaf[FOCUS_PAGES] = {};
  int8_t page = -1;  // the page shown, in pageLeaf
  Box leaf;          // everything under the head

  // The Request page's zones (REFINE.md 6.5): the same boxes for every request.
  Box titleRow;
  Box note;   // the agent's note, Fine at the glyph indent; empty when there is none
  Box block;  // the content block: the text, a question and its option rows
  Box notice;
  BarLayout bar;  // the left cell, More, the right cell
  // In them (the kind's glyph and the title take the rest of the title row: focusTitle).
  Box pill;      // the waiting requests' "1/3" (a tap: the next); empty with one
  Box qpill;     // Form: the question's tag, a tap shows the next
  Box question;  // Question and Form: the question's text; the summary's lines
  Box content;   // the text's zone, what a tap on it opens (Review); empty without text
  Box text;      // its lines
  int lineH = 0;
  int boxLines = 0;
  // The sheet, laid out for the rows the request has whether it is open or not (fitFocusRule measures
  // its Always row); its acts take its rows only while it is open.
  SheetLayout sheet;
  int8_t sheetAct[SHEET_ROWS] = {-1, -1, -1, -1, -1};
  int8_t barAct[BAR_SLOTS] = {-1, -1, -1};

  // The Now page (REFINE.md 6.6): the head, the state block, the content block (`block`), the notice
  // line and the bar, the same boxes in every state. In the block, from the top: a job's row; the
  // text (`content` and `text`, Read on its pitch: the message, the agent's question or the error);
  // the reply rows (acts); the queued row at its foot (its cross is an act).
  Box state;
  Box job;
  Box queued;

  // Details (6.7): four lines of tags, a rule, the map, the foot line naming a picked call.
  Box tagLines[FOCUS_TAG_LINES];
  Box rule;
  Box grid;  // FOCUS_TRAIL_COLS cells of FOCUS_CELL_W a row, rows of FOCUS_CELL_H, as many as fit
  Box trailFoot;

  Box acts[FOCUS_ACTS];  // at the index of FocusView::acts; empty: not shown
};

void layoutFocus(const Box& area, const FocusView& view, FocusLayout& out);
// The title row's glyph column and its title, left of the tags.
void focusTitle(const FocusLayout& layout, Box* glyph, Box* title);
// The dog-ear at the content block's bottom right, drawn when the text is cut; empty without text.
Box focusEar(const FocusLayout& layout);
// Map cell `i` (oldest first, nine to a row) of a layout; empty past the grid or FOCUS_NODES.
Box trailCell(const FocusLayout& layout, int i);

// How a graph node is drawn in a map cell: its 24 px kind glyph on the agent's line, or under it on a
// stem for a sub-agent's call (consecutive calls of one lane joined), and a 16 px state mark at its
// upper right while it runs or once it failed.
struct TrailMark {
  const agentglyph::Glyph* glyph = nullptr;  // the kind's glyph, 24 px
  bool sub = false;                          // a sub-agent's call: under the agent's line
  bool running = false;                      // the work mark
  bool failed = false;                       // the error mark
  bool open = false;                         // fork: the lane's first call
  bool close = false;                        // merge: the lane's last call
  uint8_t lane = 0;                          // 1-7; 0 for the agent's own
};
TrailMark trailMark(uint16_t node);
// The kind glyph's box in map cell `cell` for a node on the agent's line or under it.
Box trailGlyphBox(const Box& cell, bool sub);
// The lane kind's mark (graph la), 24 px: explore, task, general, code review, research, plan; null
// for unknown or other. The foot line shows it for a sub-agent's call.
const agentglyph::Glyph* laneKindGlyph(uint8_t laneKind);
void drawFocus(Canvas& canvas, const FocusLayout& layout, const FocusView& view);

// The Always row shows its rule whole or not at all (core STANDING-RULES.md: no ellipsis, scope and
// breadth shown): up to FOCUS_RULE_LINES lines of Fine from the glyph indent to the row's right edge.
// Sets view.ruleLocked when the rule needs more, and turns the Always act off. Needs the canvas's
// metrics; call after layoutFocus().
void fitFocusRule(const Canvas& canvas, const FocusLayout& layout, FocusView& view);
// The box the Always row's rule is drawn in, for sheet row `row`.
Box focusRuleBox(const Box& row);

// More to read than the content shows (the dog-ear).
bool focusMore(const FocusLayout& layout, const FocusView& view);

// What a tap at (x, y) does. `index`: the act (Act). An act that is off is None. Dots: the head's page
// dots (the next page). Leaf: anywhere else on the Now or Trail leaf (the activity looks again: a touch
// repaints; on Details it picks the call under it). Close: anywhere but the sheet while it is open, on
// either page (it closes, and nothing else happens).
enum class FocusHit : uint8_t { None, Back, Pill, Dots, QuestionPill, Content, Act, Leaf, Close };
FocusHit hitFocus(const FocusLayout& layout, const FocusView& view, int x, int y, int* index = nullptr);

// What a touch would act on, as laid out: the page, the request, the sheet, every target's box and
// every act's meaning. The activity compares it with what the last paint showed (audit P0-3) and
// keeps touches off for TOUCH_SETTLE_MS after a paint that changed it (P0-2: a page turn, the sheet).
uint32_t focusBoardHash(const FocusLayout& layout, const FocusView& view);

// What the repaint gate compares: urgent is the request appearing or clearing, its content arriving,
// its answers and their picks and its countdown's step, an armed hold, a refusal, the link, and the
// Now leaf's state into needs you, done or failed and its message; never an age. All is everything
// drawn.
uint32_t urgentHash(const FocusView& view);
uint32_t allHash(const FocusView& view);

// A question and the closing question are shown whole: raising caps.tc aq or sq grows them (and this view).
static_assert(sizeof(FocusView::question) >= agentlink::TC_LIMIT[agentlink::TC_AQ] + 1, "question fits aq");
static_assert(sizeof(FocusView::ask) >= agentlink::TC_LIMIT[agentlink::TC_SQ] + 1, "ask fits sq");
// PLAN 11.1: Focus's view and layout within 5 KB at the default limits (4 x 4: the C3). Any board
// built with a larger form (more than 16 options in all; today only the X4 Pro's 6 x 6, which has
// 8 MB PSRAM) holds its extra acts: 8 KB.
constexpr bool FOCUS_LARGE_FORM = agentlink::MAX_QUESTIONS * agentlink::MAX_QUESTION_OPTS > 16;
static_assert(sizeof(FocusView) + sizeof(FocusLayout) <= (FOCUS_LARGE_FORM ? 8192 : 5120),
              "Focus's view and layout fit 5 KB (8 KB with a larger form)");

}  // namespace agentui

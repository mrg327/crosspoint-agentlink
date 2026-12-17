#pragma once

#include <AgentLink/Link.h>
#include <AgentLink/Model.h>

#include <cstddef>
#include <cstdint>

#include "Box.h"
#include "Canvas.h"
#include "Colophon.h"
#include "Kinds.h"
#include "Parts.h"
#include "Tokens.h"

// The Deck (docs/agentlink/overhaul/REFINE.md 6.2): a list that answers "which one, doing what".
// Zones of fixed size, y from the top of the screen area:
//
//   head    0 to  56  back, the link glyph, the PC's name, the battery
//   lead   64 to 232  the agent that most needs a look: its 48 px state glyph, its name, the kind
//                     glyph and its title, up to two Fine lines of what it asks. Always 168 px
//   rule  240
//   rows  248 to 680  one row of 72 px an agent: its state, its name, one Fine line
//   foot  680 to 712  the page dots, only with more pages
//   dock  716 to 788  the usage cell (two gauges, no figures), the Legend, on a USB host the pin
//
// Six rows follow the lead on the first page; a later page has no lead and holds eight rows from the
// lead's top. Desk mode (REFINE.md 6.3) is the same screen with rows of 56 px, the name in ReadBold
// and the pin underlined. Built from the model in loop() (no renderer), laid out from the tokens
// and parts only, drawn through a Canvas.
namespace agentui {

// ---- Plan usage: what one window's row shows (core docs/design/GAUGES.md section 2).

enum class UsageWindow : uint8_t { FiveHour, Week };
constexpr uint32_t WINDOW_5H_S = 18000;
constexpr uint32_t WINDOW_WEEK_S = 604800;
constexpr uint32_t USAGE_STALE_S = 3600;  // GAUGES_STALE_S: a reading older than this is not trusted

enum class DockState : uint8_t {
  None,     // no usage ever came: an empty track, never "0"
  Unknown,  // a reading came but is not trusted now: an empty track, no figure
  Resets,   // the fill, the pace tick; on Gauges the figure and the time until the window resets
  RunsOut,  // the same with a hatched tail to the track's end; on Gauges the warning and the time left
};

// One window as it should show now. Per mille figures are -1 when absent.
struct UsageRow {
  DockState state = DockState::None;
  uint8_t pct = 0;       // used, percent (Resets, RunsOut)
  int16_t fill = -1;     // the bar's fill
  int16_t pace = -1;     // the elapsed share of the window; -1 without a reset time
  uint32_t resetAt = 0;  // unix; 0 = unknown
  uint32_t runOutAt = 0;
  uint32_t toReset = 0;   // seconds; with resetAt
  uint32_t toRunOut = 0;  // seconds; with RunsOut
};

// The trust rule as one function: a window is shown only while the clock is set (`nowUnix` != 0),
// it has a figure, it has not reset (now < resets_at, when the reset is known) and the reading
// (`usage.at`) is under USAGE_STALE_S old. A usage that never came is None.
UsageRow usageRow(const agentlink::Usage& usage, UsageWindow window, uint32_t nowUnix);

// ---- The view: what to show, with fixed-size fields only.

enum class DeckLink : uint8_t {
  Never,  // never paired: no PC known
  Live,
  Lost,    // the last content stays under the lost band; nothing opens but back, the Legend, the pin
  Off,     // Bluetooth is switched off and no USB host is on the cable
  Absent,  // a PC is known and not there
};
enum class LinkMark : uint8_t { None, Usb, Ble };
// The desk pin in the dock (PLAN 7.11): shown only while a USB host is on the cable.
enum class DeskPin : uint8_t { None, Off, On };

constexpr size_t DECK_MAX_SESSIONS = agentlink::MAX_SESSIONS;
constexpr int DECK_ROWS_FIRST = 6;  // rows under the lead on the first page
constexpr int DECK_ROWS_LATER = 8;  // rows on a later page, which has no lead
constexpr int DECK_ROWS_MAX = DECK_ROWS_LATER;
constexpr uint8_t DECK_NO_KIND = 0xFF;  // the title has no kind glyph

// The zones' tops and heights, from the area's top (REFINE.md 6.2).
constexpr int DECK_LEAD_Y = 64;
constexpr int DECK_RULE_Y = 240;
constexpr int DECK_ROWS_Y = 248;
constexpr int DECK_FOOT_Y = 680;
// Inside the lead, from the area's top: the name, the title's two Label lines, the detail's two Fine
// lines (with a detail the title keeps one line).
constexpr int DECK_NAME_Y = 72;
constexpr int DECK_TITLE_Y = 112;
constexpr int DECK_DETAIL_Y = 152;
// The dock's cells, from the column's left: the usage cell, the Legend, the list's menu; the pin at
// the right edge.
constexpr int DECK_USAGE_W = 168;
constexpr int DECK_USAGE_LABEL_W = 40;  // "5h", "wk" in Fine, then the track
constexpr int DECK_LEGEND_X = 176;
constexpr int DECK_CURATE_X = 256;

// The agent the Deck leads with, and what a row says of the others. The title is the same as Home's
// lead (HomeLead::title): what it asks, what its turn is about, a job's command, how it ended.
struct DeckLead {
  uint32_t sid = 0;
  uint32_t rid = 0;  // its waiting request; 0 none
  State state = State::Idle;
  uint8_t kind = DECK_NO_KIND;  // the request's kind (a question: KIND_ASK), a job's run
  bool onPc = false;            // it waits on its terminal with nothing to answer here (agentlink::waitsOnPc)
  uint8_t pcWhy = 0;            // why its request left (AL_CLEAR_WHY_*)
  char name[33] = {};
  char title[121] = {};
  char detail[161] = {};  // an approval's command or text, under its title
};

struct DeckRow {
  uint32_t sid = 0;
  State state = State::Idle;
  char name[33] = {};
  char line[57] = {};  // the title's start (DeckLead::title); "Answer on PC" for one that waits there
};

// A usage window as the dock draws it: no figures, no times.
struct DockGauge {
  DockState state = DockState::None;
  int16_t fill = -1;  // per mille; -1 for an empty track
  int16_t pace = -1;
};

struct DeckView {
  DeckLink link = DeckLink::Never;
  LinkMark linkMark = LinkMark::None;
  DeskPin desk = DeskPin::None;
  bool curate = false;  // the daemon curates this device's list (proto 0.36): the list's menu cell
  bool blot = false;    // Blot in the empty states (FUN.md); off: the 48 px glyph alone
  int8_t battery = -1;
  uint8_t page = 0;
  uint8_t pages = 1;
  uint8_t sessionCount = 0;  // live sessions (not ended), the lead included
  uint8_t waitCount = 0;
  bool hasLead = false;  // a live session leads (on every page; drawn on the first)
  uint8_t rowCount = 0;  // rows on this page
  // Every session in display order, and which wait: the urgent set.
  uint32_t sids[DECK_MAX_SESSIONS] = {};
  uint32_t rids[agentlink::MAX_ATTENTIONS] = {};
  uint8_t ridCount = 0;
  char host[17] = {};
  DeckLead lead;
  DeckRow rows[DECK_ROWS_MAX];
  DockGauge usage[2];
  // The lead whose content has shown at least once (the activity's latch, set after the build): its
  // first content after an empty lead is urgent, once (a working agent's first summary).
  uint32_t leadFilled = 0;
  const char* windowLabel[2] = {};  // "5h", "wk"
  // Last, and read by no hash: Blot's stage and touches, set by the activity before each paint.
  PetTouch pet;
};

struct DeckInputs {
  bool linked = false;
  LinkMark linkMark = LinkMark::None;
  const char* host = nullptr;
  uint8_t privacy = 2;      // AL_PRIVACY_*; meta: no text lines anywhere
  uint32_t nowUnix = 0;     // Link::unixNow()
  uint32_t nowMs = 0;       // the device clock, for a request's answer window
  int16_t tzOffsetMin = 0;  // Link::tzOffsetMin(), for clock times
  int page = 0;             // the rows' page, clamped
  DeskPin desk = DeskPin::None;
  bool curate = false;    // Link::curateOffered()
  bool blot = false;      // agentlinksvc::blotOn()
  bool radioOff = false;  // not linked: Bluetooth is switched off and no USB host is there
  bool paired = false;    // not linked: a PC is known (a bond, or a link since boot)
  int8_t battery = -1;
  const agentlink::Usage* usage = nullptr;
  const agentlink::Graph* graph = nullptr;  // the daemon's graph of a session's calls (Focus)
  // Words (tr()), copied into the view.
  const char* searching = nullptr;  // "Waiting for the PC"
  const char* windowLabel[2] = {};
  const char* onPc = nullptr;  // "Answer on PC"
};

// What to show, from the model (null while not linked: `out` then keeps its last content, marked
// Lost, or becomes the empty state of the link when it held no session). Pure: no renderer, no metrics.
void buildDeckView(const agentlink::Model* model, const DeckInputs& in, DeckView& out);

// The lead shows something of the agent's own: a request, a title.
bool leadHasContent(const DeckLead& lead);

// Rows on page `page` and pages for `sessions` live sessions (the lead included).
int deckRowsOn(int page);
int deckPages(int sessions);

// ---- The layout: every zone and everything you can tap. From the tokens only.

struct DeckLayout {
  HeadLayout head;  // back, the link glyph, the PC's name; the battery
  Box band;         // the lost band under the head
  Box lead;         // the lead's zone, the same box in every state: opens the lead
  Box leadGlyph;    // the 48 px state glyph in the glyph column
  Box name;
  Box title[2];   // two Label lines
  Box detail[2];  // two Fine lines
  Box pet;        // an empty state: Blot at the lead's left, the glyph beside him at INDENT_PET
  Box beside;
  Box rule;
  Box rowsZone;  // the rows' zone on the first page (a later page's rows start at the lead's top)
  RowLayout rows[DECK_ROWS_MAX];
  uint8_t rowCount = 0;  // row boxes in use
  Box foot;              // the page dots
  Box dock;
  Box usage;  // the usage cell: opens Gauges
  Box usageLabel[2];
  Box usageTrack[2];
  Box legend;                // the Legend's cell
  Box curate;                // the list's menu cell: clear the resting sessions, bring all back
  Box pin;                   // the pin's cell, at the column's right edge
  bool leadShown = false;    // the lead is drawn: the first page, with a live session
  bool tappable = false;     // the lead and the rows open something (Live only)
  bool dockLive = false;     // some usage came: the usage cell opens Gauges
  bool pinShown = false;     // a USB host is on the cable
  bool curateShown = false;  // Live, with a daemon that curates
};

void layoutDeck(const Box& area, const DeckView& view, DeckLayout& out);
void drawDeck(Canvas& canvas, const DeckLayout& layout, const DeckView& view);
// Blot is on this Deck: no agent to lead and the fun on. The paint that shows him clears the touch he
// showed.
bool deckShowsPet(const DeckView& view);

// What a tap at (x, y) opens. `row`: the row's index on this page.
enum class DeckHit : uint8_t { None, Back, Legend, Lead, Row, Dock, Pin, Curate };
DeckHit hitDeck(const DeckLayout& layout, int x, int y, int* row = nullptr);

// What the repaint gate compares: urgent is the link state, the set of sessions, which requests
// wait and the lead's session; all is everything drawn.
uint32_t urgentHash(const DeckView& view);
uint32_t allHash(const DeckView& view);
// What Desk mode's cosmetic repaints compare: the link, the pages, every state and name, the lead's
// title and detail, a row's line where it is drawn, and each usage window's state and fill in 5%
// steps. No clock: no age, no pace tick, no battery. A quiet desk does not repaint at all; the pace
// tick and the battery ride along with a paint that something else asked for.
constexpr int DESK_USAGE_STEP = 50;  // per mille
uint32_t deskHash(const DeckView& view);

// Two views and a layout within 4 KB.
static_assert(2 * sizeof(DeckView) + sizeof(DeckLayout) <= 4096, "the Deck's views and layout fit 4 KB");

}  // namespace agentui

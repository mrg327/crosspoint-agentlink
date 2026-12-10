#pragma once

#include <AgentLink/Link.h>
#include <AgentLink/Model.h>

#include <cstddef>
#include <cstdint>

#include "Box.h"
#include "Canvas.h"
#include "Colophon.h"
#include "Kinds.h"
#include "Kit.h"
#include "Tokens.h"

// The Deck (PLAN 7.2): the agents' home. The session that most needs a look is drawn large (the
// hero), the others as one-line spines under it, plan usage as two bars at the foot (the dock).
// Built from the model in loop() (no renderer), laid out from Tokens only, drawn through a Canvas.
namespace agentui {

// ---- Plan usage: what one window's row shows (core docs/design/GAUGES.md section 2).

enum class UsageWindow : uint8_t { FiveHour, Week };
constexpr uint32_t WINDOW_5H_S = 18000;
constexpr uint32_t WINDOW_WEEK_S = 604800;
constexpr uint32_t USAGE_STALE_S = 3600;  // GAUGES_STALE_S: a reading older than this is not trusted

enum class DockState : uint8_t {
  None,     // no usage ever came: nothing is drawn
  Unknown,  // a reading came but is not trusted now: an empty track with a dash
  Resets,   // the figure, the pace tick and the time until the window resets
  RunsOut,  // the same, with the warning mark and the time until it runs out; the rest hatched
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
  Never,  // never linked (or lost before any session came): the struck PC and "Waiting for the PC"
  Live,
  Lost,  // the last content under hatching; nothing opens but back and the legend
};
enum class LinkMark : uint8_t { None, Usb, Ble };
// What the hero's body shows (PLAN 7.2's table).
enum class HeroBody : uint8_t { Approval, Question, Working, Done, Failed, Idle, Job };
// The agent's mark in the hero's head.
enum class AgentMark : uint8_t { Spark, Bot, Job };
// The desk pin on the rail (PLAN 7.11): shown only while a USB host is on the cable.
enum class DeskPin : uint8_t { None, Off, On };
// The spine's second line.
enum class SpineLine : uint8_t { None, Request, Calls, Turn, Exit, Text, OnPc };

constexpr size_t DECK_MAX_SESSIONS = agentlink::MAX_SESSIONS;
constexpr int DECK_SPINES = 5;       // per page under the 280 px hero
constexpr int DECK_SPINES_TALL = 3;  // under the 424 px hero
constexpr int DECK_TALL_MAX = 4;     // sessions up to which the hero is tall
constexpr int DECK_RIBBON = 12;      // calls the hero's ribbon keeps (11 fit in the tall hero)
constexpr int DECK_PILLS = 4;        // options or replies as pills
constexpr int DECK_STEPS = 3;        // a spine's last calls
constexpr int DECK_LOST_BAND_H = 6;  // link lost: a hatched band along the rail's foot, nothing more
constexpr int DECK_RAIL_MARKS = 2;   // the desk pin (S8) and the legend mark
constexpr int DECK_RAIL_PIN = 0;     // marks[] index of the pin's slot
constexpr int DECK_RAIL_LEGEND = 1;  // marks[] index of the legend mark

// The turn's figures, as chips.
struct HeroView {
  uint32_t sid = 0;
  Look look = Look::Idle;
  HeroBody body = HeroBody::Idle;
  AgentMark mark = AgentMark::Bot;
  uint8_t kind = KIND_OTHER;   // the request's tool (Approval)
  uint8_t pm = 0;              // permission mode (meta)
  uint8_t prs = 0;             // pull request state
  uint8_t ctx = CTX_NONE;      // context fill, percent
  uint8_t exitCode = NO_EXIT;  // a job's exit status, clamped to 0..254
  uint8_t pillCount = 0;
  uint8_t pillMore = 0;  // options that did not fit in pills[]
  uint8_t ribbonCount = 0;
  bool diff = false;  // the request carries a diff to review
  bool hasNote = false;
  bool running = false;  // a job still runs
  int16_t jobFill = -1;  // a running job's elapsed time against its estimate, per mille
  uint32_t addN = 0;
  uint32_t delN = 0;
  uint32_t pr = 0;
  uint32_t leftS = 0;  // seconds left to answer; 0 = no window
  uint32_t jobS = 0;   // a job's duration (ended) or elapsed time (running)
  // It waits on its terminal with nothing to answer here (agentlink::waitsOnPc): the PC mark, and why
  // its request left (AL_CLEAR_WHY_EXPIRED: the struck hourglass; else handed back or never held).
  bool onPc = false;
  uint8_t pcWhy = 0;
  const char* pcWord = nullptr;  // "Answer on PC"
  TurnChips turn;
  RibbonCall ribbon[DECK_RIBBON] = {};
  char name[33] = {};
  char age[8] = {};
  char model[17] = {};
  char branch[33] = {};
  char head[41] = {};   // the request's title (Approval); the current tool (Working)
  char note[121] = {};  // the agent's note (Approval); its closing question (Done)
  char text[161] = {};  // the request's text, the question, the summary or the last message
  char pills[DECK_PILLS][25] = {};
};

struct SpineView {
  uint32_t sid = 0;
  Look look = Look::Idle;
  SpineLine line = SpineLine::None;
  uint8_t ctx = CTX_NONE;
  uint8_t kind = KIND_OTHER;  // Request: the tool
  uint8_t exitCode = NO_EXIT;
  uint8_t stepCount = 0;
  uint8_t steps[DECK_STEPS] = {};  // call kinds, newest first
  TurnChips turn;
  uint8_t pcWhy = 0;  // OnPc: why its request left (AL_CLEAR_WHY_*)
  char name[33] = {};
  char age[8] = {};
  char text[41] = {};  // Request: the title or the question's start; Text: the summary; OnPc: the word
};

struct DeckView {
  DeckLink link = DeckLink::Never;
  DeskPin desk = DeskPin::None;
  bool blot = false;  // Blot sleeps on the quiet Deck (FUN.md); off: the PC's mark
  LinkMark linkMark = LinkMark::None;
  int8_t battery = -1;
  uint8_t page = 0;
  uint8_t pages = 1;
  uint8_t sessionCount = 0;  // live sessions (not ended), the hero included
  uint8_t waitCount = 0;
  bool tall = false;
  bool hasHero = false;
  uint8_t spineCount = 0;  // spines on this page
  // Every session in display order, and which wait: the urgent set.
  uint32_t sids[DECK_MAX_SESSIONS] = {};
  uint32_t rids[agentlink::MAX_ATTENTIONS] = {};
  uint8_t ridCount = 0;
  char host[17] = {};
  HeroView hero;
  SpineView spines[DECK_SPINES];
  UsageRow usage[2];
  char usageFigure[2][6] = {};  // "42%"
  char usageTime[2][8] = {};    // "2h10"
  // The hero whose content has shown at least once (the activity's latch, set after the build): its
  // first content after an empty hero is urgent, once (a working agent's first call).
  uint32_t heroFilled = 0;
  // Words from the activity (DeckInputs).
  const char* searching = nullptr;  // "Waiting for the PC"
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
  int16_t tzOffsetMin = 0;  // Link::tzOffsetMin(), for clock times (Gauges)
  int page = 0;             // the spines' page, clamped
  DeskPin desk = DeskPin::None;
  bool blot = false;  // agentlinksvc::blotOn()
  int8_t battery = -1;
  const agentlink::Usage* usage = nullptr;
  const agentlink::Graph* graph = nullptr;  // used when it is the hero's
  // Words (tr()), copied into the view.
  const char* searching = nullptr;
  const char* windowLabel[2] = {};
  const char* onPc = nullptr;  // "Answer on PC"
};

// What to show, from the model (null while not linked: `out` then keeps its last content, marked
// Lost, or becomes Never when it held no session). Pure: no renderer, no metrics.
void buildDeckView(const agentlink::Model* model, const DeckInputs& in, DeckView& out);

// The hero's parts on their own, for Home's agent card (Home.h): `out` (zeroed by the caller) from
// one session and its waiting request, and the head and body drawn into the boxes layoutDeck() would
// give them. `waits`: the card carries the corner tab, so the head keeps clear of it.
void buildHero(HeroView& out, const agentlink::Session& session, const agentlink::Attention* request,
               const DeckInputs& in);
void drawHero(Canvas& canvas, const Box& head, const Box& body, const HeroView& hero, bool tall, bool waits);

// The hero shows something of the agent's own: a request, a call, a summary, a message, a ribbon.
bool heroHasContent(const HeroView& hero);

// Spines per page and pages for `sessions` live sessions (the hero included).
int deckSpinesPerPage(int sessions);
int deckPages(int sessions);

// ---- The layout: every zone and everything you can tap. From Tokens only.

struct DeckLayout {
  RailLayout rail;
  Box hero;
  Box heroHead;
  Box heroBody;
  Box heroMeta;
  Box spines[DECK_SPINES];
  uint8_t spineCount = 0;  // spine boxes in use (with a session)
  Box strip;
  Box dock;
  Box dockRows[2];
  Box empty;              // the body between the rail and the dock, for the empty and never-linked glyph
  bool tappable = false;  // hero, spines and dock open something (Live only)
  bool dockLive = false;  // some usage came: the dock opens Gauges (else its empty tracks and the plug)
  bool pin = false;       // the desk pin shows in rail.marks[DECK_RAIL_PIN]
};

void layoutDeck(const Box& area, const DeckView& view, DeckLayout& out);
void drawDeck(Canvas& canvas, const DeckLayout& layout, const DeckView& view);
// Blot is on this Deck: linked, nothing to show and the fun on. The paint that shows him clears the
// touch he showed.
bool deckShowsPet(const DeckView& view);

// What a tap at (x, y) opens.
enum class DeckHit : uint8_t { None, Back, Legend, Hero, Spine, Dock, Pin };
DeckHit hitDeck(const DeckLayout& layout, int x, int y, int* spine = nullptr);

// What the repaint gate compares: urgent is the link state, the set of sessions, which requests
// wait and the hero's session; all is everything drawn.
uint32_t urgentHash(const DeckView& view);
uint32_t allHash(const DeckView& view);
// What Desk mode's cosmetic repaints compare (audit P1-2): everything drawn, but ages under an hour
// in 5-minute steps, a job's time and bar in 5-minute and 10% steps, the pace tick in 5% steps, and
// no answer window, battery or usage times. A screen left on the cable repaints for what changed, not for the clock.
constexpr uint32_t DESK_AGE_STEP_S = 300;
uint32_t deskHash(const DeckView& view);

// PLAN 11.2: the Deck's object holds two views and a layout within 4 KB.
static_assert(2 * sizeof(DeckView) + sizeof(DeckLayout) <= 4096, "the Deck's views and layout fit 4 KB");

}  // namespace agentui

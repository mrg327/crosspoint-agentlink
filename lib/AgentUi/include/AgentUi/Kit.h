#pragma once

#include <AgentLink/Link.h>
#include <AgentLink/Model.h>

#include <cstddef>
#include <cstdint>

#include "Box.h"
#include "Canvas.h"
#include "Glyphs.h"
#include "Tokens.h"

// The components of PLAN 6.3. Each draws inside the box it is given and nowhere else.
namespace agentui {

// ---- Rail: back mark, a title (glyph and/or text), marks and the battery at the right, a 2 px rule.
constexpr int RAIL_MARKS = 3;

struct RailView {
  bool back = true;
  const agentglyph::Glyph* titleGlyph = nullptr;  // 28 px
  const char* title = nullptr;                    // cut at the end to fit
  Font titleFont = Font::Title;
  const agentglyph::Glyph* marks[RAIL_MARKS] = {};  // 28 px, left to right
  uint8_t markCount = 0;
  int8_t battery = -1;  // quarters 0..4; -1: not shown
};

struct RailLayout {
  Box rail;
  Box back;  // BACK_W x RAIL_H, the touch box
  Box title;
  Box marks[RAIL_MARKS];  // MARK_W x RAIL_H each, the touch boxes
  Box battery;
};

// The rail across the top of `area`, with room for `markCount` marks and the battery.
void layoutRail(const Box& area, uint8_t markCount, RailLayout& out);
void drawRail(Canvas& canvas, const RailLayout& layout, const RailView& view);

// ---- Battery: a 26 x 14 outline with a nub, filled in quarters, centred in `slot`.
void drawBattery(Canvas& canvas, const Box& slot, int quarters);

// ---- Card: a rounded frame, 2 px, 4 px for the hero, 6 px and a black corner tab when it needs you.
enum class CardStyle : uint8_t { Plain, Hero, NeedsYou };
void drawCard(Canvas& canvas, const Box& box, CardStyle style);

// ---- Buttons. Armed (a hold that has reached its time) inverts the button.
enum class ButtonStyle : uint8_t {
  Primary,  // black fill, white glyph; armed: white, 6 px frame, black glyph
  Outline,  // 4 px frame, black glyph; armed: black fill, white glyph
  Quiet,    // 2 px frame, black glyph; armed: black fill, white glyph
  Off,      // 2 px frame, hatched: not possible now; never armed
};
// `figure` (may be null) is a short text beside the glyph, in LabelBold.
void drawButton(Canvas& canvas, const Box& box, ButtonStyle style, const agentglyph::Glyph* glyph, bool armed = false,
                const char* figure = nullptr);

// ---- Bar: a track filled from the left. Figures are per mille, -1 for none.
struct BarSpec {
  int16_t fill = -1;  // -1: unknown, drawn as an empty track with a dash
  int16_t pace = -1;  // a tick above the track where the fill would be at an even pace
  int16_t tail = -1;  // a hatched tail from the fill to here (a projection)
};
constexpr int BAR_TICK_H = 8;    // the pace tick's strip, above the track
constexpr int BAR_TRACK_H = 16;  // the track
constexpr int BAR_BOX_H = BAR_TICK_H + BAR_TRACK_H;
// `box` holds the tick strip on top and the track under it (BAR_BOX_H high; extra height is ignored).
void drawBar(Canvas& canvas, const Box& box, const BarSpec& bar);

// ---- Chip: a 20 px glyph and a short figure, no frame. Returns the width drawn.
int chipWidth(const Canvas& canvas, const agentglyph::Glyph* glyph, const char* text, Font font = Font::Label);
int drawChip(Canvas& canvas, const Box& box, const agentglyph::Glyph* glyph, const char* text, Font font = Font::Label);

// ---- Pill: a rounded 2 px frame around a figure, centred.
void drawPill(Canvas& canvas, const Box& box, const char* text, Font font = Font::Label);

// ---- Page dots: 12 px dots, the current one filled; "3 / 9" above MAX_DOTS pages; nothing for one.
void drawPageDots(Canvas& canvas, const Box& box, int page, int pages);

// ---- Hatch: not live, or off. `clearPatch` makes room on a hatch for a glyph or a figure.
void drawHatch(Canvas& canvas, const Box& box);
void clearPatch(Canvas& canvas, const Box& box);

// ---- Holds and refusals (audit P1-8, P1-9).

// The hold mark in the bottom right corner of a button drawn with drawButton(style, armed): a ring
// with one arc for a 1 s hold, two for a 1.5 s one. No mark for a tap (0) or an Off button.
// `inverted`: drawn the other way round (after presses let go too early).
void drawHoldMark(Canvas& canvas, const Box& button, ButtonStyle style, bool armed, uint32_t holdMs,
                  bool inverted = false);
// The same mark for a row or a box whose ground is `onInk` (black) or white.
void drawHoldMarkOn(Canvas& canvas, const Box& box, bool onInk, uint32_t holdMs);
// A refused answer keeps its own glyph: a warning in its top right corner and a dashed frame inside.
void drawRefusedMark(Canvas& canvas, const Box& button, bool onInk);
// The daemon's reason as a mark, for the reasons it is known to give (hold too short: the hold mark;
// the request is gone: the hourglass; only the PC can: the monitor). Null: show the words.
const agentglyph::Glyph* refusalGlyph(const char* reason);
// The row under the answers (Focus's context or reason row, Review's page dots): a refusal, the
// warning and the reason as a mark or in words; else a hold let go too early, the hold mark and
// `holdText`. Centred, or from the row's left. False when neither shows (the row is the caller's).
bool drawNoticeRow(Canvas& canvas, const Box& row, const char* refusal, const char* holdText, bool centred);

// ---- Tabs: equal cells with one glyph each; the active one has a 6 px rule under it.
constexpr int MAX_TABS = 4;
Box tabBox(const Box& box, int count, int index);
void drawTabs(Canvas& canvas, const Box& box, const agentglyph::Glyph* const* glyphs, int count, int active);

// ---- Pips: 12 px marks for the agents, as a book page shows them: a filled disc (needs you), a ring
// with its right half filled (working), a ring with a dot (finished), a cross (failed), a plus (more
// agents than marks).
enum class Pip : uint8_t { NeedsYou, Working, Finished, Failed, More };
constexpr int MAX_PIPS = 6;
// The width `count` pips take.
constexpr int pipsWidth(const int count) { return count <= 0 ? 0 : count * PIP + (count - 1) * PIP_GAP; }
// Pips from the right edge of `box` leftwards, vertically centred; at most what fits.
void drawPips(Canvas& canvas, const Box& box, const Pip* pips, int count);

// ---- Ribbon: the newest calls as 28 px glyphs on a rule, sub-agent calls at 20 px and 8 px higher;
// the running one in a ring, a failed one with a small cross at its corner.
struct RibbonCall {
  uint8_t kind = 0;  // agentui::CallKind
  bool sub = false;  // a sub-agent's call
  bool failed = false;
  bool running = false;
};
constexpr int RIBBON_STEP = 36;  // one call's width
constexpr int RIBBON_H = 48;
// Draws the newest calls that fit, newest at the right. `calls` is oldest first.
void drawRibbon(Canvas& canvas, const Box& box, const RibbonCall* calls, int count);
// A graph node (agentlink::Graph, bits 0-3 kind, 4-5 state, 6-8 lane) as a ribbon call.
RibbonCall ribbonCall(uint16_t node);
// A step the device recorded as a call kind.
uint8_t stepCallKind(agentlink::Step step);
// Session `s`'s newest calls, oldest first, at most `cap`: from `graph` when it is this session's and
// holds nodes, else the steps the device recorded (the newest one running or failed by its outcome).
// Returns how many.
int ribbonFrom(const agentlink::Session& s, const agentlink::Graph* graph, RibbonCall* out, int cap);

// ---- Marks on a call: a small cross (failed) on a white patch with its top-left at (x, y), 12 px;
// a dotted ring (running) of radius `r` around (cx, cy).
constexpr int SMALL_CROSS = 12;
void drawSmallCross(Canvas& canvas, int x, int y);
void drawDottedRing(Canvas& canvas, int cx, int cy, int r);

// ---- Figures shared by the Deck and Focus.
constexpr uint8_t NO_EXIT = 0xFF;   // exitCode: none
constexpr uint8_t CTX_NONE = 0xFF;  // ctx: unknown

// The turn's figures (session keys 30-34) as chips: files, +added -removed, tests, duration.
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
// The chips from the left of `row`, as many as fit whole; returns the x after the last.
int drawTurnChips(Canvas& canvas, const Box& row, const TurnChips& t, Font font = Font::Label);
// The context bar (`barW` x 8) and its figure at the right of `row`; returns the width taken (0 for
// CTX_NONE, which draws nothing).
int drawCtxBar(Canvas& canvas, const Box& row, uint8_t ctx, int barW);

// The meta line: the model in Tiny, the mode mark (none for the default mode), the branch, the pull
// request with check20 (approved) or cross20 (changes asked). The pull request is placed before the
// branch so a long branch is what gets cut.
struct MetaLine {
  const char* model = nullptr;
  uint8_t pm = 0;
  const char* branch = nullptr;
  uint32_t pr = 0;
  uint8_t prs = 0;
};
void drawMetaLine(Canvas& canvas, const Box& row, const MetaLine& meta);

}  // namespace agentui

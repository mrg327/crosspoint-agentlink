#pragma once

#include <cstddef>
#include <cstdint>

#include "Box.h"
#include "Canvas.h"
#include "Colophon.h"
#include "Glyphs.h"
#include "Tokens.h"

// Folio's parts (docs/agentlink/overhaul/REFINE.md 3.6, "Kit II"). Every screen is built from these. Each part has a
// layout function that works from Tokens.h only and never measures text, and a draw function that draws through a
// Canvas inside the boxes it was given. Glyphs come in as arguments, so the parts draw whatever masks the caller has.
// Nothing allocates.
//
// The grid: box edges are on the 8 px grid from the area's top left, or from the column's right
// edge and the area's bottom (the column is 434 px and the area 788 px, neither a multiple of 8).
namespace agentui {

using agentglyph::Glyph;

// The column: the area less MARGIN on each side, full height.
Box column(const Box& area);

// `g` centred in `box`, in ink or, with `ink` false, in paper.
void glyphMid(Canvas& canvas, const Glyph& g, const Box& box, bool ink = true);

// ---- Text in boxes. One line of `text` at the left of `box`, vertically centred, cut at the end to
// its width; returns the width drawn. `text` over the one-line boxes `lines` (`count` of them), the
// first starting `indent` further right, every line wrapped at the first line's width; the last line
// is cut with an ellipsis when more follows.
int textLeft(Canvas& canvas, Font font, const Box& box, const char* text, bool ink = true);
// One line of `text` ending at the right of `box`, vertically centred, whole (a figure is never cut);
// returns its width.
int textRight(Canvas& canvas, Font font, const Box& box, const char* text);
void textLines(Canvas& canvas, Font font, const Box* lines, int count, int indent, const char* text);

// ---- Head: 56 px across the column. Left: back (a chevron in a 64 x 56 box), one glyph in the
// glyph column, a Label name. Right, from the right edge: the battery, page dots, a timer, up to two
// marks in 56 px boxes. The slim form (32 px, a book's running head): a 24 px glyph, the name in
// FineBold and a title in Fine, pips at the right, a hairline under it.
constexpr int HEAD_MARKS = 2;
constexpr int BACK_W = 64;
constexpr int HEAD_MARK_W = 56;
constexpr int TIMER_W = 72;
constexpr int BATTERY_SLOT_W = 48;
constexpr int HEAD_NAME_MIN = 56;  // marks give way to keep this much for the name
constexpr int BATTERY_W = 26;
constexpr int BATTERY_H = 14;
constexpr int SLIM_PIPS = 4;
constexpr int SLIM_PIPS_W = 128;  // four pips and "+n"

struct HeadSpec {
  bool slim = false;
  bool back = true;   // full head only
  bool glyph = true;  // the glyph column beside the name
  uint8_t marks = 0;  // full head only, at most HEAD_MARKS, as many as leave HEAD_NAME_MIN
  bool timer = false;
  uint8_t pages = 0;  // page dots for this many pages; 0 or 1: none
  bool battery = true;
  bool pips = false;  // slim head only
};

struct HeadLayout {
  Box head;
  Box back;  // empty when the spec has none
  Box glyph;
  Box name;  // the name, and in the slim head the title after it
  Box marks[HEAD_MARKS];
  Box timer;
  Box dots;
  Box battery;
  Box pips;  // slim head only
  Box rule;  // slim head only: the hairline under it
};

struct HeadView {
  const Glyph* back = nullptr;  // the chevron
  const Glyph* glyph = nullptr;
  const char* name = nullptr;   // cut at the end to its box
  const char* title = nullptr;  // slim head only, after the name
  const Glyph* marks[HEAD_MARKS] = {};
  const Glyph* timerGlyph = nullptr;
  const char* timer = nullptr;
  int page = 0;
  int pages = 0;
  int8_t battery = -1;                 // quarters 0..4; -1: not drawn
  const Glyph* const* pips = nullptr;  // slim head only
  int pipCount = 0;
};

void layoutHead(const Box& area, const HeadSpec& spec, HeadLayout& out);
void drawHead(Canvas& canvas, const HeadLayout& layout, const HeadView& view);
// A 26 x 14 outline with a nub, filled in quarters, centred in `slot`.
void drawBattery(Canvas& canvas, const Box& slot, int quarters);

// ---- Lost band: a hatched strip, UNIT high, under the head across the column. The only sign of a
// lost link (the head's link glyph is struck by the caller).
Box lostBand(const HeadLayout& head);
void drawLostBand(Canvas& canvas, const Box& band);

// ---- Rule: a W_LINE hairline across the column at `y`. Only where two tap targets meet.
Box ruleAt(const Box& area, int y);
void drawRule(Canvas& canvas, const Box& rule);

// ---- Row: a 32 px glyph in the glyph column, a LabelBold name, and in the 72 px row one Fine line
// under it. No frame. A tag may stand against the right edge. Chosen: a 4 px underline under the glyph.
struct RowLayout {
  Box row;
  Box glyph;
  Box name;
  Box line;  // empty in a one-line row
  Box tag;   // empty without one
};
// The row of `h` (ROW_H or ROW1_H) at the top of `box`, with a tag box of TAG_W at the right.
void layoutRow(const Box& box, int h, bool tag, RowLayout& out);
struct RowView {
  const Glyph* glyph = nullptr;
  const char* name = nullptr;
  Font nameFont = Font::LabelBold;  // ReadBold in a one-line row of Desk mode
  const char* line = nullptr;
  const Glyph* tagGlyph = nullptr;
  const char* tag = nullptr;
  bool chosen = false;
};
void drawRow(Canvas& canvas, const RowLayout& layout, const RowView& view);
// The 4 px underline, 32 px wide, under a glyph of `glyphSize` centred in `glyphBox`.
Box underline(const Box& glyphBox, int glyphSize);

// ---- Option row: a row in a 2 px frame, ROW1_H or ROW_H high. Picked: a 4 px frame and a check at
// its right. An option that must be held has the hold mark at its right end; held, the row is black.
struct OptionView {
  const Glyph* glyph = nullptr;  // optional, in the glyph column inside the frame
  const char* text = nullptr;    // Label
  const char* line = nullptr;    // Fine, second line of a 72 px row
  bool picked = false;
  const Glyph* check = nullptr;  // drawn when picked
  const Glyph* hold = nullptr;   // the hold mark, or null for a tap
  bool held = false;             // black, its words and marks white
};
void drawOption(Canvas& canvas, const Box& box, const OptionView& view);

// ---- Cell: one button of a bar. A 2 px frame, CELL_H high, a glyph (32 px, 48 for an answer),
// optionally one whole Label word beside it (left out when it does not fit whole: a word is never
// cut). Held: black with the glyph white. Chosen: the 4 px underline under its glyph. The hold mark
// sits at its right end.
struct CellView {
  const Glyph* glyph = nullptr;
  const char* word = nullptr;
  const Glyph* hold = nullptr;  // the hold mark, or null for a tap
  bool held = false;
  bool chosen = false;
};
void drawCell(Canvas& canvas, const Box& box, const CellView& view);

// ---- Bar: three fixed slots at the bottom of the column, GAP apart: a left cell, More in the middle,
// a right cell. The two side cells are equal (Deny and Allow have equal weight) and on the grid; More
// takes what is left between them, at least BAR_MORE_W. Deny left, Allow right; an act held is always
// on the right. An absent act leaves its slot empty, so no cell moves.
constexpr int BAR_SLOTS = 3;
enum class Slot : uint8_t { Left, More, Right };
constexpr int BAR_MORE_W = 72;
struct BarLayout {
  Box bar;
  Box slots[BAR_SLOTS];
};
void layoutBar(const Box& area, BarLayout& out);
struct BarView {
  CellView cells[BAR_SLOTS];
  bool present[BAR_SLOTS] = {};
};
void drawBar(Canvas& canvas, const BarLayout& layout, const BarView& view);
// The slot a press at (x, y) hits, -1 for none; an absent slot is never hit.
int barHit(const BarLayout& layout, const BarView& view, int x, int y);

// ---- Dock: unframed 32 px glyphs in 72 px cells across the bottom of the column, the first at the
// left edge and the last at the right. Chosen: the 4 px underline.
constexpr int DOCK_MAX = 5;
constexpr int DOCK_CELL_W = 72;
struct DockLayout {
  Box dock;
  Box cells[DOCK_MAX];
  int count = 0;
};
void layoutDock(const Box& area, int count, DockLayout& out);
void drawDock(Canvas& canvas, const DockLayout& layout, const Glyph* const* glyphs, int chosen = -1);
int dockHit(const DockLayout& layout, int x, int y);

// ---- Sheet: a panel over the lower part of the column, anchored at its bottom (it covers the bar).
// A 2 px frame, white, rows of ROW_H (a tall row, SHEET_TALL_H, shows a rule whole), UNIT of paper
// inside the frame. The chosen row (side keys) has a 4 px frame; a switch that is on has a 4 px frame
// and a check at its right; a held row is black with its glyphs and words white. A tall row has its
// Label on its first line, whatever follows it.
constexpr int SHEET_ROWS = 5;
constexpr int SHEET_TALL_H = 104;
struct SheetLayout {
  Box sheet;
  Box rows[SHEET_ROWS];
  int count = 0;
};
// `tall[i]`: row i is SHEET_TALL_H high (null: none is).
void layoutSheet(const Box& area, int count, const bool* tall, SheetLayout& out);
constexpr int SHEET_MARKS = 2;
struct SheetRow {
  const Glyph* glyph = nullptr;
  const char* text = nullptr;            // Label, whole
  const char* lines[2] = {};             // Fine; the second only in a tall row
  const Glyph* hold = nullptr;           // the hold mark, or null for a tap
  const Glyph* marks[SHEET_MARKS] = {};  // 24 px marks on the first line, left of the hold mark
  bool held = false;                     // black, its glyphs and words white
  bool hint = false;                     // let go too early: the hold mark on a black patch
  bool on = false;                       // a switch that is on: the 4 px frame and `check`
  const Glyph* check = nullptr;
};
void drawSheet(Canvas& canvas, const SheetLayout& layout, const SheetRow* rows, int chosen = -1);
// The row a press at (x, y) hits, -1 outside every row (the frame and its paper hit nothing).
int sheetHit(const SheetLayout& layout, int x, int y);

// ---- Gauge: the one bar. A 2 px track, an 8 px fill, a pace tick 16 px high, a hatched tail for the
// projection, and a FIGURE_W figure box at the right. Figures in per mille, -1 for none. With no
// fill the track is drawn alone and no figure.
constexpr int GAUGE_H = 32;
constexpr int GAUGE_FILL_H = 8;
constexpr int GAUGE_TICK_H = 16;
struct GaugeLayout {
  Box gauge;
  Box track;   // GAUGE_H high; the track runs across its middle
  Box figure;  // FIGURE_W, the figure ends at its right edge
};
void layoutGauge(const Box& box, GaugeLayout& out);
struct GaugeView {
  int16_t fill = -1;
  int16_t pace = -1;
  int16_t tail = -1;
  const char* figure = nullptr;  // Label
};
void drawGauge(Canvas& canvas, const GaugeLayout& layout, const GaugeView& view);

// ---- Pips: one PIP mark an agent, PIP_GAP apart, from the left of `box` (or ending at its right
// edge), at most `max`, then "+n" in Fine. Returns the x after the last thing drawn.
constexpr int MAX_PIPS = 6;
constexpr int pipsWidth(const int count) { return count <= 0 ? 0 : count * PIP + (count - 1) * PIP_GAP; }
int drawPips(Canvas& canvas, const Box& box, const Glyph* const* pips, int count, int max = MAX_PIPS,
             bool right = false);

// ---- Page dots: 12 px dots, the current one filled, centred in `box`; more than MAX_DOTS pages read
// "3 / 9" in Fine, ending at the box's right edge; nothing for one page.
constexpr int DOT = 12;
constexpr int DOT_GAP = 8;
constexpr int MAX_DOTS = 7;
// The slot the dots of `pages` take: a multiple of UNIT, at least TOUCH_MIN.
int dotsSlotWidth(int pages);
void drawPageDots(Canvas& canvas, const Box& box, int page, int pages);

// ---- Notice line: FOOT_H, always at the same place above the bar: a 24 px glyph in the glyph column
// and one Fine line at INDENT_GLYPH. Empty when there is nothing to say.
Box noticeLine(const Box& area);
void drawNotice(Canvas& canvas, const Box& line, const Glyph* glyph, const char* text);

// ---- Dog-ear: a folded corner, GLYPH_S, in the 2 px line, at the bottom right of text that goes on.
Box dogEar(const Box& text);
void drawDogEar(Canvas& canvas, const Box& ear);

// ---- Tag: a 24 px glyph and a Fine word, no frame, ending at the right edge of `box`. Returns the
// width drawn.
int drawTag(Canvas& canvas, const Box& box, const Glyph* glyph, const char* word);

// ---- Small cross: a failed call's mark, SMALL_CROSS square, on a white patch with its top left at
// (x, y), in the 2 px line.
constexpr int SMALL_CROSS = 12;
void drawSmallCross(Canvas& canvas, int x, int y);

// ---- Pet: Blot II in a PET box at the top left of `zone`: the body of `stage` (1..3, petStage()),
// the face of `mood` in white over it (the waking face with `waking`), and the mood's 24 px state
// glyph at his upper left (none asleep). The caller applies the touches first (petMood, petWaking).
Box petBox(const Box& zone);
void drawPet(Canvas& canvas, const Box& box, Mood mood, uint8_t stage, bool waking);

}  // namespace agentui

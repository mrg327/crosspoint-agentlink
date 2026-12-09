#pragma once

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

// ---- Tabs: equal cells with one glyph each; the active one has a 6 px rule under it.
constexpr int MAX_TABS = 4;
Box tabBox(const Box& box, int count, int index);
void drawTabs(Canvas& canvas, const Box& box, const agentglyph::Glyph* const* glyphs, int count, int active);

// ---- Pips: 12 px marks for the agents, as a book page shows them.
enum class Pip : uint8_t { NeedsYou, Working, Finished, Failed };
constexpr int MAX_PIPS = 6;
// The width `count` pips take.
constexpr int pipsWidth(const int count) { return count <= 0 ? 0 : count * PIP + (count - 1) * PIP_GAP; }
// Pips from the right edge of `box` leftwards, vertically centred; at most what fits.
void drawPips(Canvas& canvas, const Box& box, const Pip* pips, int count);

// ---- Ribbon: the newest calls as 28 px glyphs on a rule, sub-agent calls at 20 px and raised.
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

}  // namespace agentui

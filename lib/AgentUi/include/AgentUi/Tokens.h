#pragma once

// Folio's tokens (docs/agentlink/overhaul/REFINE.md 3.8). Layout takes the screen area as its input;
// these are the sizes of what it lays out. On the X4 Pro the area is about 466 x 788.
namespace agentui {

constexpr int UNIT = 8;       // every box edge is on this grid, from the screen area's origin
constexpr int MARGIN = 16;    // the area less this on each side is the column
constexpr int GAP = 8;        // lines that belong together
constexpr int GAP_ZONE = 16;  // between zones

// The picture columns at the column's left, and where text beside each starts.
constexpr int GLYPH_COL = 48;
constexpr int INDENT_GLYPH = 64;
constexpr int INDENT_PET = 112;
constexpr int INDENT_COVER = 160;

constexpr int HEAD_H = 56;
constexpr int HEAD_SLIM_H = 32;  // the running head on a book page
constexpr int ROW_H = 72;        // a row with a second line
constexpr int ROW1_H = 56;       // a row with one line
constexpr int LEAD_H = 168;
constexpr int CELL_H = 72;
constexpr int DOCK_H = 72;
constexpr int FOOT_H = 32;  // a foot, a notice line

constexpr int RADIUS = 6;  // the one radius
constexpr int W_LINE = 2;
constexpr int W_HEAVY = 4;  // the chosen thing, and the 48 px glyphs

constexpr int GLYPH_S = 24;
constexpr int GLYPH_M = 32;
constexpr int GLYPH_L = 48;
constexpr int PET = 96;
constexpr int PIP = 16;
constexpr int PIP_GAP = 8;
constexpr int FIGURE_W = 72;  // "100%" in Label is 65 px
constexpr int TAG_W = 96;     // a row's tag: a 24 px glyph, GAP and a Fine word ("12m", "fix/a")
constexpr int TOUCH_MIN = 56;

// The three type sizes' line pitches: Read (Noto Sans 14), Label (Ubuntu Sans 12), Fine (Ubuntu Sans 10).
constexpr int PITCH_READ = 40;
constexpr int PITCH_LABEL = 32;
constexpr int PITCH_FINE = 24;

// Line heights and ascents of the type roles, as the firmware's fonts have them, in the order of
// agentui::Font. Layout uses these; draw asks the canvas.
constexpr int LINE_H[6] = {40, 40, 30, 30, 25, 25};
constexpr int ASCENT[6] = {32, 32, 24, 24, 20, 20};

}  // namespace agentui

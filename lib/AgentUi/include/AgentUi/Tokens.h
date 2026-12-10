#pragma once

// Folio's geometry (PLAN 6.1 and 6.2). Layout takes the screen area as its input; these are the
// sizes of what it lays out. On the X4 Pro the area is about 466 x 788.
namespace agentui {

constexpr int GRID = 8;
constexpr int PAD = 12;
constexpr int GAP = 8;

constexpr int RAIL_H = 56;
constexpr int TABS_H = 56;
constexpr int HERO_H = 280;
constexpr int HERO_TALL_H = 424;
constexpr int HERO_HEAD_H = 56;
constexpr int HERO_META_H = 44;
constexpr int SPINE_H = 72;
constexpr int STRIP_H = 12;
constexpr int DOCK_H = 64;
constexpr int BTN_PRIMARY_H = 96;
constexpr int BTN_SECOND_H = 72;
constexpr int BTN_QUIET_H = 64;
constexpr int BAR_H = 80;
constexpr int BANNER_H = 56;
constexpr int PIP = 12;
constexpr int PIP_GAP = 6;

constexpr int R_CARD = 12;
constexpr int R_BTN = 10;
constexpr int R_CHIP = 8;

constexpr int W_HAIR = 2;
constexpr int W_RULE = 4;
constexpr int W_HEAVY = 6;

constexpr int TOUCH_MIN = 56;

// The rail's parts.
constexpr int BACK_W = 64;  // the back mark's touch box: 64 x RAIL_H
constexpr int MARK_W = 56;  // one mark at the rail's right
constexpr int BATTERY_W = 26;
constexpr int BATTERY_H = 14;
constexpr int BATTERY_SLOT_W = 44;  // the battery and its nub, with room either side

// Page dots.
constexpr int DOT = 12;
constexpr int DOT_GAP = 10;
constexpr int MAX_DOTS = 7;  // more pages read "3 / 9"

// Line heights and ascents of the type roles, as the firmware's fonts have them (PLAN 6.2), in
// the order of agentui::Font. Layout uses these; draw asks the canvas.
constexpr int LINE_H[8] = {45, 40, 40, 30, 30, 25, 25, 20};
constexpr int ASCENT[8] = {36, 32, 32, 24, 24, 20, 20, 16};

// ---- The second pass (docs/agentlink/overhaul/REFINE.md 3.8). Some names above are taken with other
// values (DOCK_H, W_HEAVY, PIP), so the second pass's live in v2 until the first generation goes.
namespace v2 {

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

}  // namespace v2

}  // namespace agentui

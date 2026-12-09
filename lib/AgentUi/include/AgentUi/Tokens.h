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

}  // namespace agentui

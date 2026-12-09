#pragma once

#include <cstddef>
#include <cstdint>

#include "Box.h"
#include "Canvas.h"
#include "Glyphs.h"
#include "Kit.h"

// The Legend (PLAN 7.4): every glyph Folio uses, three across, each at 36 px over one word, in
// groups (states, calls, actions, marks). The side keys page it. Its words come from the activity
// (tr()), in the order of LegendWord.
namespace agentui {

enum class LegendWord : uint8_t {
  // States.
  NeedsYou,
  Asks,
  Working,
  Done,
  Failed,
  Idle,
  // Calls.
  Run,
  Edit,
  Read,
  Search,
  Web,
  SubAgent,
  Plan,
  Git,
  Tests,
  Mcp,
  Other,
  // Actions.
  Allow,
  Deny,
  Always,
  OnPc,
  Review,
  Type,
  Send,
  Stop,
  Notify,
  NotifyOn,
  Snooze,
  RunAgain,
  Queued,
  Library,   // Home's dock (HOME.md)
  Transfer,  // Home's dock
  // Marks.
  Back,
  Usb,
  Bluetooth,
  PcLost,
  Desk,
  Legend,
  Claude,
  OtherAgent,
  PullRequest,
  Files,
  Clock,
  TimeLeft,
  Warning,
  Project,
  Message,
  Diff,
  AcceptEdits,
  Auto,
  Trail,
  Settings,  // Home's dock
  Plugins,   // Home's dock
  // Drawn, not glyphs (user test: "5h", "wk" and the dock's ticks were unexplained).
  Expired,    // the struck hourglass: a request ran out of time, the PC asks now
  HoldHint,   // the hold mark: hold to confirm
  Usage5h,    // the dock's "5h" and its bar
  UsageWeek,  // "wk"
  Pace,       // the bar's tick: where an even pace would be now
  Count,
};
constexpr size_t LEGEND_WORDS = static_cast<size_t>(LegendWord::Count);

enum class LegendGroup : uint8_t { States, Calls, Actions, Marks };

struct LegendItem {
  const agentglyph::Glyph* glyph;  // null: drawn (the usage rows' label and bar, the pace tick)
  LegendWord word;
  LegendGroup group;
};

// Every item, in order.
const LegendItem* legendItems(size_t& count);

constexpr int LEGEND_COLS = 3;
constexpr int LEGEND_MAX_ROWS = 8;
constexpr int LEGEND_ROW_H = 96;   // 12 + glyph 36 + 6 + a Label line 30 + 12
constexpr int LEGEND_DOTS_H = 40;  // the page dots under the grid

// The last page's settings rows (PLAN 7.4), each changed by a tap: the pips while reading (off, on),
// the frontlight's glow (off, requests, requests and finishes), the fun (FUN.md: off, Blot, Blot
// and the Colophon) and Home (HOME.md: the classic one, Folio's).
enum class LegendSetting : uint8_t { Pips, Glow, Fun, Home };
constexpr int LEGEND_SETTINGS = 4;
constexpr int LEGEND_SETTING_H = 64;  // four rows share the last page of glyphs on the X4 Pro
constexpr int LEGEND_SEG_W = 72;      // one value of a setting
// The values each setting cycles through.
constexpr uint8_t LEGEND_SETTING_VALUES[LEGEND_SETTINGS] = {2, 3, 3, 2};

struct LegendView {
  uint8_t page = 0;
  int8_t battery = -1;  // quarters, -1: not shown
  const char* words[LEGEND_WORDS] = {};
  uint8_t settings[LEGEND_SETTINGS] = {};          // the current values
  const char* settingWords[LEGEND_SETTINGS] = {};  // "Marks", "Glow", "Blot", "Home"
  const char* windowLabel[2] = {};                 // "5h", "wk": drawn as the dock draws them
};

struct LegendCell {
  Box box;
  uint8_t item;  // index into legendItems()
};

struct LegendLayout {
  RailLayout rail;
  Box grid;
  Box dots;
  uint8_t page = 0;
  uint8_t pages = 1;
  LegendCell cells[LEGEND_COLS * LEGEND_MAX_ROWS] = {};
  uint8_t cellCount = 0;
  int16_t rules[LEGEND_MAX_ROWS] = {};  // y of a hairline above a row that starts a group
  uint8_t ruleCount = 0;
  bool hasSettings = false;            // the last page: the settings rows under the grid
  Box settings[LEGEND_SETTINGS] = {};  // each row is its touch box
};

// Rows that fit in `area` under the rail and above the dots.
int legendRows(const Box& area);
// Pages the Legend takes in `area`.
int legendPages(const Box& area);
// The cells of `page` (clamped to the pages there are).
void layoutLegend(const Box& area, int page, LegendLayout& out);
void drawLegend(Canvas& canvas, const LegendLayout& layout, const LegendView& view);
// The settings row under (x, y), or -1.
int hitLegendSetting(const LegendLayout& layout, int x, int y);

}  // namespace agentui

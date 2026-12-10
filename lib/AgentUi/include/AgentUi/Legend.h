#pragma once

#include <cstddef>
#include <cstdint>

#include "Box.h"
#include "Canvas.h"
#include "Glyphs.h"
#include "Parts.h"

// The Legend (PLAN 7.4, REFINE.md 6.10): a list of symbols, as a printed book has one. One column of
// lines on the Label pitch: a 24 px glyph centred in the glyph column and a phrase in Label at the
// glyph indent, a caption in Fine where a group starts (the five states, the kinds of call, the acts
// drawn without a word, the marks, the things drawn rather than a glyph). The rows are not tap
// targets: they are the page's content, and beside them the page has its head and nothing else. The
// last page holds the settings, rows of ROW1_H that a tap moves to their next value, the chosen value
// with the 4 px underline. The side keys, a swipe or a tap on the head's dots turn the page. Its
// words come from the activity (tr()), in the order of LegendWord and LegendGroup.
namespace agentui {

enum class LegendWord : uint8_t {
  // The states.
  NeedsYou,
  Working,
  Done,
  Failed,
  Idle,
  // The kinds of call.
  Run,
  Edit,
  Read,
  Search,
  Web,
  SubAgent,
  Question,
  Plan,
  Git,
  Tests,
  Mcp,
  Other,
  // The acts drawn without a word.
  Allow,
  Deny,
  Always,
  More,
  OnPc,
  ReadAll,
  Type,
  Send,
  Stop,
  Notify,
  NotifyOn,
  Snooze,
  RunAgain,
  Queued,
  Back,
  Usage,
  Legend,
  Desk,
  Library,
  Transfer,
  Settings,
  Plugins,
  Book,
  // The marks.
  Usb,
  Bluetooth,
  BluetoothOff,
  PcAbsent,
  AnsweredOnPc,
  Claude,
  OtherAgent,
  Project,
  PullRequest,
  Files,
  Diff,
  Clock,
  TimeLeft,
  Warning,
  Message,
  AcceptEdits,
  Auto,
  Trail,
  Glow,
  // Drawn, not glyphs.
  Pet,
  Pips,
  DogEar,
  Hold,
  HoldLong,
  Expired,
  LostBand,
  Gauge,
  Pace,
  Count,
};
constexpr size_t LEGEND_WORDS = static_cast<size_t>(LegendWord::Count);

enum class LegendGroup : uint8_t { States, Kinds, Acts, Marks, Drawn, Settings, Count };
constexpr size_t LEGEND_GROUPS = static_cast<size_t>(LegendGroup::Count);

// How a row's symbol is drawn: its glyph, or by the Kit (the pips, the dog-ear, the struck hourglass,
// the lost band, a gauge with its hatched tail, the pace tick).
enum class LegendDrawn : uint8_t { Glyph, Pips, DogEar, Expired, LostBand, Gauge, Pace };

struct LegendItem {
  const agentglyph::Glyph* glyph;  // the 24 px glyph the screens draw (the hourglass under the cross)
  LegendWord word;
  LegendGroup group;
  LegendDrawn drawn;
};

// Every item, in order.
const LegendItem* legendItems(size_t& count);

constexpr int LEGEND_ROWS = 20;  // lines a page, captions included, on the Label pitch

// The last page's settings rows (PLAN 7.4), each changed by a tap: the pips while reading (off, on),
// the frontlight's glow (off, requests, requests and finishes), the fun (FUN.md: off, Blot, Blot
// and the Colophon) and Home (HOME.md: the classic one, Folio's).
enum class LegendSetting : uint8_t { Pips, Glow, Fun, Home };
constexpr int LEGEND_SETTINGS = 4;
constexpr int LEGEND_VALUE_W = 56;  // one value of a setting: its glyphs, the underline under the chosen one
// The values each setting cycles through.
constexpr uint8_t LEGEND_SETTING_VALUES[LEGEND_SETTINGS] = {2, 3, 3, 2};

struct LegendView {
  int8_t battery = -1;  // quarters, -1: not shown
  const char* words[LEGEND_WORDS] = {};
  const char* groups[LEGEND_GROUPS] = {};          // the captions
  uint8_t settings[LEGEND_SETTINGS] = {};          // the current values
  const char* settingWords[LEGEND_SETTINGS] = {};  // "Marks", "Glow", "Blot", "Home"
};

// One line of a page: an item's row, or a group's caption (item -1).
struct LegendLine {
  Box box;
  int8_t item = -1;
  LegendGroup group = LegendGroup::States;
};

struct LegendLayout {
  v2::HeadLayout head;  // back, the Legend's glyph, the page dots, the battery
  Box list;             // everything under the head: the page's content
  uint8_t page = 0;
  uint8_t pages = 1;
  LegendLine lines[LEGEND_ROWS] = {};
  uint8_t lineCount = 0;
  bool hasSettings = false;            // the last page: the settings rows after their caption
  Box settings[LEGEND_SETTINGS] = {};  // each row is its touch box
};

// Pages the Legend takes in `area`.
int legendPages(const Box& area);
// The lines of `page` (clamped to the pages there are).
void layoutLegend(const Box& area, int page, LegendLayout& out);
// The box of value `value` of setting `setting` in its row.
Box legendValue(const Box& row, int setting, int value);
void drawLegend(Canvas& canvas, const LegendLayout& layout, const LegendView& view);
// The settings row under (x, y), or -1.
int hitLegendSetting(const LegendLayout& layout, int x, int y);

}  // namespace agentui

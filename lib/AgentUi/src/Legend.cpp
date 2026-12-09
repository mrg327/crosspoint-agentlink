#include "AgentUi/Legend.h"

#include <cstring>

#include "AgentUi/Text.h"
#include "AgentUi/Tokens.h"

namespace agentui {

namespace {

using G = LegendGroup;
using W = LegendWord;
namespace ag = agentglyph;

constexpr LegendItem ITEMS[] = {
    {&ag::wait36, W::NeedsYou, G::States},
    {&ag::question36, W::Asks, G::States},
    {&ag::work36, W::Working, G::States},
    {&ag::done36, W::Done, G::States},
    {&ag::error36, W::Failed, G::States},
    {&ag::idle36, W::Idle, G::States},

    {&ag::run36, W::Run, G::Calls},
    {&ag::edit36, W::Edit, G::Calls},
    {&ag::read36, W::Read, G::Calls},
    {&ag::search36, W::Search, G::Calls},
    {&ag::web36, W::Web, G::Calls},
    {&ag::agent36, W::SubAgent, G::Calls},
    {&ag::plan36, W::Plan, G::Calls},
    {&ag::git36, W::Git, G::Calls},
    {&ag::tests36, W::Tests, G::Calls},
    {&ag::mcp36, W::Mcp, G::Calls},
    {&ag::other36, W::Other, G::Calls},

    {&ag::check36, W::Allow, G::Actions},
    {&ag::cross36, W::Deny, G::Actions},
    {&ag::always36, W::Always, G::Actions},
    {&ag::monitor36, W::OnPc, G::Actions},
    {&ag::eye36, W::Review, G::Actions},
    {&ag::keyboard36, W::Type, G::Actions},
    {&ag::send36, W::Send, G::Actions},
    {&ag::stop36, W::Stop, G::Actions},
    {&ag::bell36, W::Notify, G::Actions},
    {&ag::bell_on36, W::NotifyOn, G::Actions},
    {&ag::snooze36, W::Snooze, G::Actions},
    {&ag::rerun36, W::RunAgain, G::Actions},
    {&ag::queue36, W::Queued, G::Actions},
    {&ag::library36, W::Library, G::Actions},
    {&ag::transfer36, W::Transfer, G::Actions},

    {&ag::back36, W::Back, G::Marks},
    {&ag::plug36, W::Usb, G::Marks},
    {&ag::bt36, W::Bluetooth, G::Marks},
    {&ag::monitor_off36, W::PcLost, G::Marks},
    {&ag::pin36, W::Desk, G::Marks},
    {&ag::legend36, W::Legend, G::Marks},
    {&ag::spark36, W::Claude, G::Marks},
    {&ag::bot36, W::OtherAgent, G::Marks},
    {&ag::pr36, W::PullRequest, G::Marks},
    {&ag::files36, W::Files, G::Marks},
    {&ag::clock36, W::Clock, G::Marks},
    {&ag::hourglass36, W::TimeLeft, G::Marks},
    {&ag::warn36, W::Warning, G::Marks},
    {&ag::folder36, W::Project, G::Marks},
    {&ag::bubble36, W::Message, G::Marks},
    {&ag::diff36, W::Diff, G::Marks},
    {&ag::accept36, W::AcceptEdits, G::Marks},
    {&ag::bolt36, W::Auto, G::Marks},
    {&ag::trail36, W::Trail, G::Marks},
    {&ag::gear36, W::Settings, G::Marks},
    {&ag::puzzle36, W::Plugins, G::Marks},
    {&ag::hourglass36, W::Expired, G::Marks},
    {&ag::hold36, W::HoldHint, G::Marks},
    {nullptr, W::Usage5h, G::Marks},
    {nullptr, W::UsageWeek, G::Marks},
    {nullptr, W::Pace, G::Marks},
};
constexpr size_t ITEM_COUNT = sizeof(ITEMS) / sizeof(ITEMS[0]);
static_assert(ITEM_COUNT == LEGEND_WORDS, "one Legend item per word");

// Walks the items in rows: a group starts a new row. Calls `visit(item, row, col, groupStart)`.
template <typename F>
int walk(F&& visit) {
  int row = 0;
  int col = 0;
  for (size_t i = 0; i < ITEM_COUNT; ++i) {
    const bool groupStart = i > 0 && ITEMS[i].group != ITEMS[i - 1].group;
    if (groupStart && col > 0) {
      ++row;
      col = 0;
    }
    visit(i, row, col, groupStart && col == 0);
    if (++col == LEGEND_COLS) {
      ++row;
      col = 0;
    }
  }
  return row + (col > 0 ? 1 : 0);
}

}  // namespace

const LegendItem* legendItems(size_t& count) {
  count = ITEM_COUNT;
  return ITEMS;
}

int legendRows(const Box& area) {
  const int h = area.h - RAIL_H - LEGEND_DOTS_H;
  int rows = h / LEGEND_ROW_H;
  if (rows > LEGEND_MAX_ROWS) rows = LEGEND_MAX_ROWS;
  return rows < 1 ? 1 : rows;
}

namespace {

// Grid rows the settings take on the last page.
constexpr int SETTINGS_ROWS = (LEGEND_SETTINGS * LEGEND_SETTING_H + GAP + LEGEND_ROW_H - 1) / LEGEND_ROW_H;

int gridRows() {
  return walk([](size_t, int, int, bool) {});
}

// The settings share the last page of glyphs when they fit under it, else take a page of their own.
bool settingsOwnPage(const Box& area) {
  const int rows = legendRows(area);
  const int left = gridRows() % rows;
  return left == 0 || left + SETTINGS_ROWS > rows;
}

}  // namespace

int legendPages(const Box& area) {
  const int rows = legendRows(area);
  return (gridRows() + rows - 1) / rows + (settingsOwnPage(area) ? 1 : 0);
}

void layoutLegend(const Box& area, const int page, LegendLayout& out) {
  out = LegendLayout{};
  layoutRail(area, 0, out.rail);
  Box rest = area;
  rest.cutTop(RAIL_H);
  out.dots = rest.cutBottom(LEGEND_DOTS_H);
  const int rows = legendRows(area);
  out.grid = Box{rest.x, rest.y, rest.w, rows * LEGEND_ROW_H};
  out.pages = static_cast<uint8_t>(legendPages(area));
  const int p = page < 0 ? 0 : (page >= out.pages ? out.pages - 1 : page);
  out.page = static_cast<uint8_t>(p);
  const int firstRow = p * rows;
  walk([&](const size_t i, const int row, const int col, const bool groupStart) {
    if (row < firstRow || row >= firstRow + rows) return;
    const int r = row - firstRow;
    const int x0 = out.grid.x + out.grid.w * col / LEGEND_COLS;
    const int x1 = out.grid.x + out.grid.w * (col + 1) / LEGEND_COLS;
    out.cells[out.cellCount++] =
        LegendCell{Box{x0, out.grid.y + r * LEGEND_ROW_H, x1 - x0, LEGEND_ROW_H}, static_cast<uint8_t>(i)};
    if (groupStart && r > 0) out.rules[out.ruleCount++] = static_cast<int16_t>(out.grid.y + r * LEGEND_ROW_H);
  });
  if (p != out.pages - 1) return;
  // The last page: the settings rows under what the grid holds, after a rule.
  const int used = p * rows >= gridRows() ? 0 : gridRows() - p * rows;
  int y = out.grid.y + used * LEGEND_ROW_H + (used > 0 ? GAP : 0);
  out.hasSettings = true;
  for (Box& row : out.settings) {
    row = Box{out.grid.x + PAD, y, out.grid.w - 2 * PAD, LEGEND_SETTING_H};
    y += LEGEND_SETTING_H;
  }
}

int hitLegendSetting(const LegendLayout& layout, const int x, const int y) {
  if (!layout.hasSettings) return -1;
  for (int i = 0; i < LEGEND_SETTINGS; ++i) {
    if (layout.settings[i].contains(x, y)) return i;
  }
  return -1;
}

namespace {

// One value of a setting: up to two glyphs side by side, inverted when it is the current one.
void drawSegment(Canvas& c, const Box& seg, const agentglyph::Glyph* a, const agentglyph::Glyph* b, const bool on) {
  if (on) c.roundFill(seg.inset(W_HAIR), R_BTN);
  const int w = a->size + (b ? b->size + 4 : 0);
  int x = seg.x + (seg.w - w) / 2;
  c.glyph(*a, x, seg.y + (seg.h - a->size) / 2, !on);
  if (b) c.glyph(*b, x + a->size + 4, seg.y + (seg.h - b->size) / 2, !on);
}

void drawSettings(Canvas& c, const LegendLayout& layout, const LegendView& view) {
  namespace ag = agentglyph;
  c.fill(Box{layout.settings[0].x, layout.settings[0].y - GAP / 2 - W_HAIR / 2, layout.settings[0].w, W_HAIR});
  for (int i = 0; i < LEGEND_SETTINGS; ++i) {
    Box row = layout.settings[i].inset(0, GAP / 2);
    const uint8_t values = LEGEND_SETTING_VALUES[i];
    Box segs = row.cutRight(values * LEGEND_SEG_W);
    c.roundFrame(segs, R_BTN, W_HAIR);
    for (uint8_t v = 0; v < values; ++v) {
      const Box seg = segs.cutLeft(LEGEND_SEG_W);
      const bool on = view.settings[i] == v;
      if (i == static_cast<int>(LegendSetting::Pips) || i == static_cast<int>(LegendSetting::Home)) {
        drawSegment(c, seg, v == 0 ? &ag::cross20 : &ag::check20, nullptr, on);
      } else if (i == static_cast<int>(LegendSetting::Glow)) {
        drawSegment(c, seg, v == 0 ? &ag::cross20 : &ag::wait28, v == 2 ? &ag::done28 : nullptr, on);
      } else {
        drawSegment(c, seg, v == 0 ? &ag::cross20 : &ag::blot_happy28, v == 2 ? &ag::dial28 : nullptr, on);
      }
    }
    // The setting's mark and its word.
    const int cy = row.y + row.h / 2;
    if (i == static_cast<int>(LegendSetting::Pips)) {
      const Pip sample[] = {Pip::NeedsYou, Pip::Working, Pip::Finished};
      drawPips(c, Box{row.x, cy - PIP / 2, pipsWidth(3), PIP}, sample, 3);
    } else {
      const ag::Glyph& mark = i == static_cast<int>(LegendSetting::Glow)   ? ag::glow28
                              : i == static_cast<int>(LegendSetting::Home) ? ag::home28
                                                                           : ag::blot_happy28;
      c.glyph(mark, row.x + (pipsWidth(3) - 28) / 2, cy - 14);
    }
    const char* word = view.settingWords[i];
    if (!word || !*word) continue;
    const int tx = row.x + pipsWidth(3) + PAD;
    char buf[48];
    const size_t n =
        fitText(c, Font::Label, word, strlen(word), row.w - (tx - row.x) - GAP, Cut::End, buf, sizeof(buf));
    c.text(Font::Label, tx, cy - LINE_H[static_cast<int>(Font::Label)] / 2, buf, n);
  }
}

}  // namespace

void drawLegend(Canvas& canvas, const LegendLayout& layout, const LegendView& view) {
  RailView rail;
  rail.titleGlyph = &agentglyph::legend28;
  rail.battery = view.battery;
  drawRail(canvas, layout.rail, rail);
  for (int i = 0; i < layout.ruleCount; ++i) {
    canvas.fill(Box{layout.grid.x + PAD, layout.rules[i] - W_HAIR / 2, layout.grid.w - 2 * PAD, W_HAIR});
  }
  for (int i = 0; i < layout.cellCount; ++i) {
    const LegendCell& cell = layout.cells[i];
    const LegendItem& item = ITEMS[cell.item];
    const Box& b = cell.box;
    if (item.glyph) {
      canvas.glyph(*item.glyph, b.x + (b.w - item.glyph->size) / 2, b.y + 12);
      if (item.word == W::Expired) drawSmallCross(canvas, b.x + b.w / 2 + 10, b.y + 10);
    } else {
      // As the dock draws them: the window's label beside a short bar; the pace tick on a bar alone.
      const Box mark{b.x + PAD, b.y + 12, b.w - 2 * PAD, 36};
      Box bar = mark;
      if (item.word != W::Pace) {
        const char* label = view.windowLabel[item.word == W::Usage5h ? 0 : 1];
        if (label && *label) {
          const int lw = canvas.textWidth(Font::LabelBold, label, strlen(label));
          canvas.text(Font::LabelBold, bar.x, bar.y + (bar.h - LINE_H[static_cast<int>(Font::LabelBold)]) / 2, label,
                      strlen(label));
          bar.cutLeft(lw + GAP);
        }
      }
      const BarSpec spec{static_cast<int16_t>(item.word == W::Pace ? 400 : 600),
                         static_cast<int16_t>(item.word == W::Pace ? 700 : -1), -1};
      drawBar(canvas, Box{bar.x, bar.y + (bar.h - BAR_BOX_H) / 2, bar.w, BAR_BOX_H}, spec);
    }
    const char* word = view.words[static_cast<size_t>(item.word)];
    if (!word || !*word) continue;
    char buf[48];
    const size_t n = fitText(canvas, Font::Label, word, strlen(word), b.w - 8, Cut::End, buf, sizeof(buf));
    const int w = canvas.textWidth(Font::Label, buf, n);
    canvas.text(Font::Label, b.x + (b.w - w) / 2, b.y + 12 + 36 + 6, buf, n);
  }
  if (layout.hasSettings) drawSettings(canvas, layout, view);
  drawPageDots(canvas, layout.dots, layout.page, layout.pages);
}

}  // namespace agentui

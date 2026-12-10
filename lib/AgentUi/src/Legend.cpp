#include "AgentUi/Legend.h"

#include "AgentUi/Kit.h"
#include "AgentUi/Tokens.h"

namespace agentui {

namespace {

using G = LegendGroup;
using W = LegendWord;
using D = LegendDrawn;
namespace ag = agentglyph;

constexpr LegendItem ITEMS[] = {
    {&ag::wait24, W::NeedsYou, G::States, D::Glyph},
    {&ag::work24, W::Working, G::States, D::Glyph},
    {&ag::done24, W::Done, G::States, D::Glyph},
    {&ag::error24, W::Failed, G::States, D::Glyph},
    {&ag::idle24, W::Idle, G::States, D::Glyph},

    {&ag::run24, W::Run, G::Kinds, D::Glyph},
    {&ag::edit24, W::Edit, G::Kinds, D::Glyph},
    {&ag::read24, W::Read, G::Kinds, D::Glyph},
    {&ag::search24, W::Search, G::Kinds, D::Glyph},
    {&ag::web24, W::Web, G::Kinds, D::Glyph},
    {&ag::agent24, W::SubAgent, G::Kinds, D::Glyph},
    {&ag::question24, W::Question, G::Kinds, D::Glyph},
    {&ag::plan24, W::Plan, G::Kinds, D::Glyph},
    {&ag::git24, W::Git, G::Kinds, D::Glyph},
    {&ag::tests24, W::Tests, G::Kinds, D::Glyph},
    {&ag::mcp24, W::Mcp, G::Kinds, D::Glyph},
    {&ag::other24, W::Other, G::Kinds, D::Glyph},

    {&ag::check24, W::Allow, G::Acts, D::Glyph},
    {&ag::cross24, W::Deny, G::Acts, D::Glyph},
    {&ag::always24, W::Always, G::Acts, D::Glyph},
    {&ag::more24, W::More, G::Acts, D::Glyph},
    {&ag::monitor24, W::OnPc, G::Acts, D::Glyph},
    {&ag::eye24, W::ReadAll, G::Acts, D::Glyph},
    {&ag::keyboard24, W::Type, G::Acts, D::Glyph},
    {&ag::send24, W::Send, G::Acts, D::Glyph},
    {&ag::stop24, W::Stop, G::Acts, D::Glyph},
    {&ag::bell24, W::Notify, G::Acts, D::Glyph},
    {&ag::bell_on24, W::NotifyOn, G::Acts, D::Glyph},
    {&ag::snooze24, W::Snooze, G::Acts, D::Glyph},
    {&ag::rerun24, W::RunAgain, G::Acts, D::Glyph},
    {&ag::queue24, W::Queued, G::Acts, D::Glyph},
    {&ag::back24, W::Back, G::Acts, D::Glyph},
    {&ag::gauges24, W::Usage, G::Acts, D::Glyph},
    {&ag::legend24, W::Legend, G::Acts, D::Glyph},
    {&ag::pin24, W::Desk, G::Acts, D::Glyph},
    {&ag::library24, W::Library, G::Acts, D::Glyph},
    {&ag::transfer24, W::Transfer, G::Acts, D::Glyph},
    {&ag::gear24, W::Settings, G::Acts, D::Glyph},
    {&ag::puzzle24, W::Plugins, G::Acts, D::Glyph},
    {&ag::book24, W::Book, G::Acts, D::Glyph},

    {&ag::plug24, W::Usb, G::Marks, D::Glyph},
    {&ag::bt24, W::Bluetooth, G::Marks, D::Glyph},
    {&ag::bt_off24, W::BluetoothOff, G::Marks, D::Glyph},
    {&ag::monitor_off24, W::PcAbsent, G::Marks, D::Glyph},
    {&ag::monitor_ok24, W::AnsweredOnPc, G::Marks, D::Glyph},
    {&ag::spark24, W::Claude, G::Marks, D::Glyph},
    {&ag::bot24, W::OtherAgent, G::Marks, D::Glyph},
    {&ag::folder24, W::Project, G::Marks, D::Glyph},
    {&ag::pr24, W::PullRequest, G::Marks, D::Glyph},
    {&ag::files24, W::Files, G::Marks, D::Glyph},
    {&ag::diff24, W::Diff, G::Marks, D::Glyph},
    {&ag::clock24, W::Clock, G::Marks, D::Glyph},
    {&ag::hourglass24, W::TimeLeft, G::Marks, D::Glyph},
    {&ag::warn24, W::Warning, G::Marks, D::Glyph},
    {&ag::bubble24, W::Message, G::Marks, D::Glyph},
    {&ag::accept24, W::AcceptEdits, G::Marks, D::Glyph},
    {&ag::bolt24, W::Auto, G::Marks, D::Glyph},
    {&ag::trail24, W::Trail, G::Marks, D::Glyph},
    {&ag::glow24, W::Glow, G::Marks, D::Glyph},

    {&ag::pet24, W::Pet, G::Drawn, D::Glyph},
    {nullptr, W::Pips, G::Drawn, D::Pips},
    {nullptr, W::DogEar, G::Drawn, D::DogEar},
    {&ag::hold24, W::Hold, G::Drawn, D::Glyph},
    {&ag::hold_long24, W::HoldLong, G::Drawn, D::Glyph},
    {&ag::hourglass24, W::Expired, G::Drawn, D::Expired},
    {nullptr, W::LostBand, G::Drawn, D::LostBand},
    {nullptr, W::Gauge, G::Drawn, D::Gauge},
    {nullptr, W::Pace, G::Drawn, D::Pace},
};
constexpr size_t ITEM_COUNT = sizeof(ITEMS) / sizeof(ITEMS[0]);
static_assert(ITEM_COUNT == LEGEND_WORDS, "one Legend item per word");

// The settings take their caption and as many lines of the pitch as their rows cover.
constexpr int SETTINGS_LINES = 1 + (LEGEND_SETTINGS * v2::ROW1_H + v2::PITCH_LABEL - 1) / v2::PITCH_LABEL;

// Walks the lines in their pages: a caption where a group starts, then its items. A caption never ends
// a page (it moves to the next with its first item). Calls `visit(page, line, item, group)` with item
// -1 for a caption, and returns the pages, the settings' included: they share the last page when they
// fit under its lines, else take a page of their own. `settingsAt` gets their page and first line.
template <typename F>
int walk(F&& visit, int* settingsPage = nullptr, int* settingsLine = nullptr) {
  int page = 0;
  int line = 0;
  const auto next = [&](const int need) {
    if (line + need > LEGEND_ROWS) {
      ++page;
      line = 0;
    }
  };
  for (size_t i = 0; i < ITEM_COUNT; ++i) {
    if (i == 0 || ITEMS[i].group != ITEMS[i - 1].group) {
      next(2);
      visit(page, line++, -1, ITEMS[i].group);
    }
    next(1);
    visit(page, line++, static_cast<int>(i), ITEMS[i].group);
  }
  next(SETTINGS_LINES);
  if (settingsPage) *settingsPage = page;
  if (settingsLine) *settingsLine = line;
  return page + 1;
}

}  // namespace

const LegendItem* legendItems(size_t& count) {
  count = ITEM_COUNT;
  return ITEMS;
}

int legendPages(const Box&) {
  return walk([](int, int, int, G) {});
}

void layoutLegend(const Box& area, const int page, LegendLayout& out) {
  out = LegendLayout{};
  int setPage = 0;
  int setLine = 0;
  out.pages = static_cast<uint8_t>(walk([](int, int, int, G) {}, &setPage, &setLine));
  const int p = page < 0 ? 0 : (page >= out.pages ? out.pages - 1 : page);
  out.page = static_cast<uint8_t>(p);
  v2::HeadSpec spec;
  spec.pages = out.pages;
  v2::layoutHead(area, spec, out.head);
  const Box col = v2::column(area);
  const int top = out.head.head.bottom() + v2::UNIT;
  out.list = Box{col.x, top, col.w, area.bottom() - top};
  const auto lineBox = [&](const int line) { return Box{col.x, top + line * v2::PITCH_LABEL, col.w, v2::PITCH_LABEL}; };
  walk([&](const int pg, const int line, const int item, const G group) {
    if (pg != p || out.lineCount >= LEGEND_ROWS) return;
    out.lines[out.lineCount++] = LegendLine{lineBox(line), static_cast<int8_t>(item), group};
  });
  if (p != setPage) return;
  out.hasSettings = true;
  if (out.lineCount < LEGEND_ROWS) out.lines[out.lineCount++] = LegendLine{lineBox(setLine), -1, G::Settings};
  int y = lineBox(setLine + 1).y;
  for (Box& row : out.settings) {
    row = Box{col.x, y, col.w, v2::ROW1_H};
    y += v2::ROW1_H;
  }
}

Box legendValue(const Box& row, const int setting, const int value) {
  const int values = LEGEND_SETTING_VALUES[setting];
  const int x = row.right() - (values - value) * LEGEND_VALUE_W;
  return Box{x, row.y, LEGEND_VALUE_W, row.h};
}

int hitLegendSetting(const LegendLayout& layout, const int x, const int y) {
  if (!layout.hasSettings) return -1;
  for (int i = 0; i < LEGEND_SETTINGS; ++i) {
    if (layout.settings[i].contains(x, y)) return i;
  }
  return -1;
}

namespace {

void glyphIn(Canvas& c, const ag::Glyph& g, const Box& b) {
  c.glyph(g, b.x + (b.w - g.size) / 2, b.y + (b.h - g.size) / 2);
}

// A row's symbol in the glyph column, as the screens draw it.
void drawSymbol(Canvas& c, const LegendItem& item, const Box& col) {
  const int mid = col.y + col.h / 2;
  switch (item.drawn) {
    case D::Glyph:
      glyphIn(c, *item.glyph, col);
      return;
    case D::Expired: {
      glyphIn(c, *item.glyph, col);
      const int gx = col.x + (col.w - item.glyph->size) / 2;
      drawSmallCross(c, gx + item.glyph->size - 4, col.y + (col.h - item.glyph->size) / 2 - 2);
      return;
    }
    case D::Pips: {
      const ag::Glyph* pips[] = {&ag::wait16, &ag::work16};
      const int w = v2::pipsWidth(2);
      v2::drawPips(c, Box{col.x + (col.w - w) / 2, col.y, w, col.h}, pips, 2);
      return;
    }
    case D::DogEar:
      v2::drawDogEar(c, Box{col.x + (col.w - v2::GLYPH_S) / 2, mid - v2::GLYPH_S / 2, v2::GLYPH_S, v2::GLYPH_S});
      return;
    case D::LostBand:
      v2::drawLostBand(c, Box{col.x, mid - v2::UNIT / 2, col.w, v2::UNIT});
      return;
    case D::Gauge:
    case D::Pace: {
      // The gauge's track across the column, its fill and hatched tail, or a fill with the pace tick.
      c.fill(Box{col.x, mid - v2::W_LINE / 2, col.w, v2::W_LINE});
      const int fill = col.w / 2;
      c.fill(Box{col.x, mid - v2::GAUGE_FILL_H / 2, fill, v2::GAUGE_FILL_H});
      if (item.drawn == D::Gauge) {
        c.hatch(Box{col.x + fill, mid - v2::GAUGE_FILL_H / 2, col.w / 4, v2::GAUGE_FILL_H}, v2::UNIT);
      } else {
        c.fill(Box{col.x + col.w * 3 / 4, mid - v2::GAUGE_TICK_H / 2, v2::W_LINE, v2::GAUGE_TICK_H});
      }
      return;
    }
  }
}

// One value of a setting: its glyph, or two side by side; the chosen one underlined.
void drawValue(Canvas& c, const Box& box, const ag::Glyph& a, const ag::Glyph* b, const bool chosen) {
  const int w = a.size + (b ? v2::GAP + b->size : 0);
  const int x = box.x + (box.w - w) / 2;
  const int y = box.y + (box.h - a.size) / 2;
  c.glyph(a, x, y);
  if (b) c.glyph(*b, x + a.size + v2::GAP, y);
  if (chosen) c.fill(v2::underline(box, a.size));
}

void drawSettings(Canvas& c, const LegendLayout& layout, const LegendView& view) {
  for (int i = 0; i < LEGEND_SETTINGS; ++i) {
    const Box& row = layout.settings[i];
    const Box mark{row.x, row.y, v2::GLYPH_COL, row.h};
    const auto setting = static_cast<LegendSetting>(i);
    if (setting == LegendSetting::Pips) {
      const ag::Glyph* pips[] = {&ag::wait16, &ag::work16};
      const int w = v2::pipsWidth(2);
      v2::drawPips(c, Box{mark.x + (mark.w - w) / 2, mark.y, w, mark.h}, pips, 2);
    } else {
      glyphIn(c,
              setting == LegendSetting::Glow  ? ag::glow24
              : setting == LegendSetting::Fun ? ag::pet24
                                              : ag::home24,
              mark);
    }
    const int values = LEGEND_SETTING_VALUES[i];
    const int wordX = row.x + v2::INDENT_GLYPH;
    v2::textLeft(c, Font::Label, Box{wordX, row.y, row.right() - values * LEGEND_VALUE_W - v2::GAP - wordX, row.h},
                 view.settingWords[i]);
    for (int v = 0; v < values; ++v) {
      const Box box = legendValue(row, i, v);
      const bool chosen = view.settings[i] == v;
      if (v == 0) {
        drawValue(c, box, ag::cross24, nullptr, chosen);
      } else if (setting == LegendSetting::Glow) {
        drawValue(c, box, ag::wait24, v == 2 ? &ag::done24 : nullptr, chosen);
      } else if (setting == LegendSetting::Fun) {
        drawValue(c, box, ag::pet24, v == 2 ? &ag::dial24 : nullptr, chosen);
      } else {
        drawValue(c, box, ag::check24, nullptr, chosen);
      }
    }
  }
}

}  // namespace

void drawLegend(Canvas& canvas, const LegendLayout& layout, const LegendView& view) {
  v2::HeadView head;
  head.back = &ag::back24;
  head.glyph = &ag::legend24;
  head.page = layout.page;
  head.pages = layout.pages;
  head.battery = view.battery;
  v2::drawHead(canvas, layout.head, head);
  for (int i = 0; i < layout.lineCount; ++i) {
    const LegendLine& line = layout.lines[i];
    Box b = line.box;
    if (line.item < 0) {
      v2::textLeft(canvas, Font::Fine, b, view.groups[static_cast<size_t>(line.group)]);
      continue;
    }
    const LegendItem& item = ITEMS[line.item];
    drawSymbol(canvas, item, b.cutLeft(v2::GLYPH_COL));
    b.cutLeft(v2::INDENT_GLYPH - v2::GLYPH_COL);
    v2::textLeft(canvas, Font::Label, b, view.words[static_cast<size_t>(item.word)]);
  }
  if (layout.hasSettings) drawSettings(canvas, layout, view);
}

}  // namespace agentui

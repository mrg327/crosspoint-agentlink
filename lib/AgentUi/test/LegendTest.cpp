#include <AgentUi/Legend.h>
#include <AgentUi/Tokens.h>
#include <gtest/gtest.h>

#include <set>

#include "RecordCanvas.h"
#include "Scenes.h"

using namespace agentui;

TEST(Legend, EveryItemOnExactlyOnePage) {
  const Box area = scenes::X4PRO_AREA;
  const int pages = legendPages(area);
  EXPECT_GE(pages, 2);
  std::multiset<int> seen;
  for (int p = 0; p < pages; ++p) {
    LegendLayout l;
    layoutLegend(area, p, l);
    EXPECT_EQ(l.page, p);
    EXPECT_EQ(l.pages, pages);
    for (int i = 0; i < l.cellCount; ++i) seen.insert(l.cells[i].item);
  }
  size_t count = 0;
  legendItems(count);
  EXPECT_EQ(seen.size(), count);
  for (size_t i = 0; i < count; ++i) EXPECT_EQ(seen.count(static_cast<int>(i)), 1u);
}

TEST(Legend, CellsAreLargeAndInsideTheScreen) {
  const Box area = scenes::X4PRO_AREA;
  for (int p = 0; p < legendPages(area); ++p) {
    LegendLayout l;
    layoutLegend(area, p, l);
    EXPECT_TRUE(area.encloses(l.rail.back));
    EXPECT_GE(l.rail.back.w, TOUCH_MIN);
    EXPECT_GE(l.rail.back.h, TOUCH_MIN);
    for (int i = 0; i < l.cellCount; ++i) {
      const Box& b = l.cells[i].box;
      EXPECT_GE(b.w, TOUCH_MIN);
      EXPECT_GE(b.h, TOUCH_MIN);
      EXPECT_TRUE(area.encloses(b));
      EXPECT_FALSE(b.overlaps(l.rail.rail));
      EXPECT_FALSE(b.overlaps(l.dots));
      for (int j = 0; j < i; ++j) EXPECT_FALSE(b.overlaps(l.cells[j].box));
    }
  }
}

TEST(Legend, DrawsInsideTheAreaWithEveryWord) {
  const Box area = scenes::X4PRO_AREA;
  size_t words = 0;
  for (int p = 0; p < legendPages(area); ++p) {
    RecordCanvas c;
    scenes::drawLegendPage(c, area, p);
    EXPECT_TRUE(c.inside(area)) << "page " << p;
    words += c.texts().size();
    LegendLayout l;
    layoutLegend(area, p, l);
    // A word in a cell fits it (the settings rows sit below the cells).
    for (const auto& op : c.ops()) {
      if (op.kind != RecordCanvas::Kind::Text) continue;
      for (int i = 0; i < l.cellCount; ++i) {
        if (l.cells[i].box.overlaps(op.box)) EXPECT_TRUE(l.cells[i].box.encloses(op.box)) << op.text;
      }
    }
  }
  // Every word, the settings, and the dock's two window labels ("5h", "wk") beside their bars.
  EXPECT_EQ(words, LEGEND_WORDS + LEGEND_SETTINGS + 2);
}

// PLAN 7.4: the last page holds the settings (Pulse's two and FUN.md's one), rows a tap changes.
TEST(Legend, SettingsOnTheLastPage) {
  const Box area = scenes::X4PRO_AREA;
  const int pages = legendPages(area);
  for (int p = 0; p < pages; ++p) {
    LegendLayout l;
    layoutLegend(area, p, l);
    EXPECT_EQ(l.hasSettings, p == pages - 1);
    if (!l.hasSettings) {
      EXPECT_EQ(hitLegendSetting(l, l.grid.x + 50, l.grid.bottom() - 10), -1);
      continue;
    }
    for (int i = 0; i < LEGEND_SETTINGS; ++i) {
      const Box& row = l.settings[i];
      EXPECT_TRUE(area.encloses(row));
      EXPECT_GE(row.h, TOUCH_MIN);
      EXPECT_FALSE(row.overlaps(l.dots));
      for (int c = 0; c < l.cellCount; ++c) EXPECT_FALSE(row.overlaps(l.cells[c].box));
      EXPECT_EQ(hitLegendSetting(l, row.x + 10, row.y + row.h / 2), i);
    }
    for (int i = 1; i < LEGEND_SETTINGS; ++i) EXPECT_FALSE(l.settings[i].overlaps(l.settings[i - 1]));
    // The current value is drawn inverted, once per row.
    RecordCanvas c;
    scenes::drawLegendPage(c, area, p);
    EXPECT_TRUE(c.inside(area));
    int filled = 0;
    for (const auto& op : c.ops()) {
      if (op.kind != RecordCanvas::Kind::RoundFill) continue;
      for (const Box& row : l.settings) filled += row.encloses(op.box) ? 1 : 0;
    }
    EXPECT_GE(filled, LEGEND_SETTINGS);  // each row's current value (the sample needs-you pip is one more)
  }
}

TEST(Legend, GroupsStartNewRows) {
  LegendLayout l;
  layoutLegend(scenes::X4PRO_AREA, 0, l);
  size_t count = 0;
  const LegendItem* items = legendItems(count);
  for (int i = 1; i < l.cellCount; ++i) {
    if (items[l.cells[i].item].group != items[l.cells[i - 1].item].group) {
      EXPECT_EQ(l.cells[i].box.x, l.grid.x);
    }
  }
  EXPECT_GE(l.ruleCount, 1);
}

TEST(Legend, PageIsClamped) {
  LegendLayout l;
  layoutLegend(scenes::X4PRO_AREA, 99, l);
  EXPECT_EQ(l.page, l.pages - 1);
  layoutLegend(scenes::X4PRO_AREA, -3, l);
  EXPECT_EQ(l.page, 0);
}

#include <AgentUi/Legend.h>
#include <AgentUi/Tokens.h>
#include <gtest/gtest.h>

#include <set>
#include <string>

#include "RecordCanvas.h"
#include "Scenes.h"

using namespace agentui;
namespace ag = agentglyph;

namespace {

// The names of REFINE.md 4.4 (and the hold marks), each at the sizes the second pass draws: 16 (the
// states' pips), 24, 32 and 48 px.
struct Named {
  const char* name;
  const ag::Glyph* sizes[4];
};
const Named NAMES[] = {
    {"idle", {&ag::idle16, &ag::idle24, &ag::idle32, &ag::idle48}},
    {"work", {&ag::work16, &ag::work24, &ag::work32, &ag::work48}},
    {"done", {&ag::done16, &ag::done24, &ag::done32, &ag::done48}},
    {"wait", {&ag::wait16, &ag::wait24, &ag::wait32, &ag::wait48}},
    {"error", {&ag::error16, &ag::error24, &ag::error32, &ag::error48}},
    {"run", {nullptr, &ag::run24, &ag::run32, nullptr}},
    {"edit", {nullptr, &ag::edit24, &ag::edit32, nullptr}},
    {"read", {nullptr, &ag::read24, &ag::read32, nullptr}},
    {"search", {nullptr, &ag::search24, &ag::search32, nullptr}},
    {"web", {nullptr, &ag::web24, &ag::web32, nullptr}},
    {"agent", {nullptr, &ag::agent24, &ag::agent32, nullptr}},
    {"bot", {nullptr, &ag::bot24, nullptr, nullptr}},
    {"question", {nullptr, &ag::question24, &ag::question32, nullptr}},
    {"plan", {nullptr, &ag::plan24, &ag::plan32, nullptr}},
    {"git", {nullptr, &ag::git24, &ag::git32, nullptr}},
    {"tests", {nullptr, &ag::tests24, &ag::tests32, nullptr}},
    {"mcp", {nullptr, &ag::mcp24, &ag::mcp32, nullptr}},
    {"other", {nullptr, &ag::other24, &ag::other32, nullptr}},
    {"more", {nullptr, &ag::more24, &ag::more32, nullptr}},
    {"check", {nullptr, &ag::check24, &ag::check32, &ag::check48}},
    {"cross", {nullptr, &ag::cross24, &ag::cross32, &ag::cross48}},
    {"always", {nullptr, &ag::always24, &ag::always32, nullptr}},
    {"plug", {nullptr, &ag::plug24, &ag::plug32, nullptr}},
    {"bt", {nullptr, &ag::bt24, &ag::bt32, &ag::bt48}},
    {"bt_off", {nullptr, &ag::bt_off24, &ag::bt_off32, &ag::bt_off48}},
    {"spark", {nullptr, &ag::spark24, &ag::spark32, nullptr}},
    {"pr", {nullptr, &ag::pr24, &ag::pr32, nullptr}},
    {"clock", {nullptr, &ag::clock24, nullptr, nullptr}},
    {"hourglass", {nullptr, &ag::hourglass24, &ag::hourglass32, nullptr}},
    {"folder", {nullptr, &ag::folder24, &ag::folder32, nullptr}},
    {"diff", {nullptr, &ag::diff24, &ag::diff32, nullptr}},
    {"library", {nullptr, &ag::library24, &ag::library32, nullptr}},
    {"gear", {nullptr, &ag::gear24, &ag::gear32, nullptr}},
    {"puzzle", {nullptr, &ag::puzzle24, &ag::puzzle32, nullptr}},
    {"gauges", {nullptr, &ag::gauges24, &ag::gauges32, nullptr}},
    {"update", {nullptr, &ag::update24, &ag::update32, &ag::update48}},
    {"undo", {nullptr, &ag::undo24, &ag::undo32, nullptr}},
    {"continue", {nullptr, &ag::continue24, &ag::continue32, nullptr}},
    {"monitor", {nullptr, &ag::monitor24, &ag::monitor32, nullptr}},
    {"monitor_off", {nullptr, &ag::monitor_off24, &ag::monitor_off32, &ag::monitor_off48}},
    {"monitor_ok", {nullptr, &ag::monitor_ok24, &ag::monitor_ok32, &ag::monitor_ok48}},
    {"eye", {nullptr, &ag::eye24, &ag::eye32, nullptr}},
    {"keyboard", {nullptr, &ag::keyboard24, &ag::keyboard32, nullptr}},
    {"stop", {nullptr, &ag::stop24, &ag::stop32, nullptr}},
    {"bell", {nullptr, &ag::bell24, &ag::bell32, nullptr}},
    {"bell_on", {nullptr, &ag::bell_on24, &ag::bell_on32, nullptr}},
    {"snooze", {nullptr, &ag::snooze24, &ag::snooze32, nullptr}},
    {"rerun", {nullptr, &ag::rerun24, &ag::rerun32, nullptr}},
    {"queue", {nullptr, &ag::queue24, &ag::queue32, nullptr}},
    {"send", {nullptr, &ag::send24, &ag::send32, nullptr}},
    {"back", {nullptr, &ag::back24, &ag::back32, nullptr}},
    {"next", {nullptr, &ag::next24, &ag::next32, nullptr}},
    {"accept", {nullptr, &ag::accept24, &ag::accept32, nullptr}},
    {"bolt", {nullptr, &ag::bolt24, nullptr, nullptr}},
    {"pin", {nullptr, &ag::pin24, &ag::pin32, nullptr}},
    {"legend", {nullptr, &ag::legend24, &ag::legend32, nullptr}},
    {"trail", {nullptr, &ag::trail24, &ag::trail32, nullptr}},
    {"files", {nullptr, &ag::files24, &ag::files32, nullptr}},
    {"warn", {nullptr, &ag::warn24, nullptr, nullptr}},
    {"bubble", {nullptr, &ag::bubble24, &ag::bubble32, nullptr}},
    {"glow", {nullptr, &ag::glow24, &ag::glow32, nullptr}},
    {"transfer", {nullptr, &ag::transfer24, &ag::transfer32, nullptr}},
    {"home", {nullptr, &ag::home24, &ag::home32, nullptr}},
    {"book", {nullptr, &ag::book24, &ag::book32, nullptr}},
    {"backspace", {nullptr, &ag::backspace24, nullptr, nullptr}},
    {"commit", {nullptr, &ag::commit24, &ag::commit32, nullptr}},
    {"hold", {nullptr, &ag::hold24, nullptr, nullptr}},
    {"hold_long", {nullptr, &ag::hold_long24, nullptr, nullptr}},
};

const char* nameOf(const ag::Glyph* g) {
  for (const Named& n : NAMES) {
    for (const ag::Glyph* s : n.sizes) {
      if (s && s == g) return n.name;
    }
  }
  return nullptr;
}

// The scenes of the screens the second pass has rebuilt.
bool rebuilt(const std::string& scene) {
  for (const char* p : {"home-", "deck-", "gauges", "focus-", "review-", "colophon-"}) {
    if (scene.rfind(p, 0) == 0) return true;
  }
  return false;
}

}  // namespace

TEST(Legend, EveryItemOnExactlyOnePage) {
  const Box area = scenes::X4PRO_AREA;
  const int pages = legendPages(area);
  EXPECT_GE(pages, 4);
  std::multiset<int> seen;
  for (int p = 0; p < pages; ++p) {
    LegendLayout l;
    layoutLegend(area, p, l);
    EXPECT_EQ(l.page, p);
    EXPECT_EQ(l.pages, pages);
    for (int i = 0; i < l.lineCount; ++i) {
      if (l.lines[i].item >= 0) seen.insert(l.lines[i].item);
    }
  }
  size_t count = 0;
  const LegendItem* items = legendItems(count);
  EXPECT_EQ(seen.size(), count);
  for (size_t i = 0; i < count; ++i) {
    EXPECT_EQ(seen.count(static_cast<int>(i)), 1u);
    EXPECT_EQ(static_cast<size_t>(items[i].word), i);  // the activity's phrases are in this order
    if (items[i].drawn == LegendDrawn::Glyph || items[i].drawn == LegendDrawn::Expired) {
      ASSERT_NE(items[i].glyph, nullptr);
      EXPECT_EQ(items[i].glyph->size, agentui::GLYPH_S) << i;
    }
  }
}

// One column of twenty lines on the Label pitch under the head; a caption opens every group and never
// ends a page.
TEST(Legend, OneColumnOfTwentyLinesOnTheLabelPitch) {
  const Box area = scenes::X4PRO_AREA;
  const Box col = agentui::column(area);
  size_t count = 0;
  const LegendItem* items = legendItems(count);
  int captions = 0;
  for (int p = 0; p < legendPages(area); ++p) {
    LegendLayout l;
    layoutLegend(area, p, l);
    EXPECT_LE(l.lineCount, LEGEND_ROWS);
    EXPECT_GE(l.list.y, l.head.head.bottom());
    for (int i = 0; i < l.lineCount; ++i) {
      const LegendLine& line = l.lines[i];
      EXPECT_EQ(line.box.x, col.x);
      EXPECT_EQ(line.box.w, col.w);
      EXPECT_EQ(line.box.h, agentui::PITCH_LABEL);
      EXPECT_EQ(line.box.y, l.list.y + i * agentui::PITCH_LABEL) << "page " << p << " line " << i;
      EXPECT_TRUE(area.encloses(line.box));
      if (line.item < 0) {
        ++captions;
        EXPECT_LT(i, LEGEND_ROWS - 1) << "a caption ends page " << p;
        if (line.group != LegendGroup::Settings) {
          ASSERT_LT(i + 1, l.lineCount);
          EXPECT_EQ(items[l.lines[i + 1].item].group, line.group);
        }
      } else if (i == 0 || l.lines[i - 1].item < 0) {
        // The first row of a page or after a caption: the group goes on, or this row starts it.
        const int it = line.item;
        EXPECT_TRUE(it == 0 || items[it - 1].group == items[it].group || (i > 0 && l.lines[i - 1].item < 0));
      }
    }
  }
  EXPECT_EQ(captions, static_cast<int>(LEGEND_GROUPS));
}

TEST(Legend, DrawsInsideTheAreaWithEveryPhrase) {
  const Box area = scenes::X4PRO_AREA;
  size_t words = 0;
  for (int p = 0; p < legendPages(area); ++p) {
    RecordCanvas c;
    scenes::drawLegendPage(c, area, p);
    EXPECT_TRUE(c.inside(area)) << "page " << p;
    LegendLayout l;
    layoutLegend(area, p, l);
    for (const auto& op : c.ops()) {
      if (op.kind != RecordCanvas::Kind::Text || l.head.head.encloses(op.box)) continue;
      ++words;
      // Every phrase whole (nothing cut), in Label at the glyph indent; a caption in Fine on the edge.
      EXPECT_EQ(op.text.find("\xE2\x80\xA6"), std::string::npos) << op.text;
      bool placed = false;
      for (int i = 0; i < l.lineCount; ++i) {
        if (!l.lines[i].box.encloses(op.box)) continue;
        placed = true;
        const bool caption = l.lines[i].item < 0;
        EXPECT_EQ(op.font, caption ? Font::Fine : Font::Label) << op.text;
        EXPECT_EQ(op.box.x - l.lines[i].box.x, caption ? 0 : agentui::INDENT_GLYPH) << op.text;
      }
      for (const Box& row : l.settings) placed = placed || (l.hasSettings && row.encloses(op.box));
      EXPECT_TRUE(placed) << op.text;
    }
  }
  EXPECT_EQ(words, LEGEND_WORDS + LEGEND_GROUPS + LEGEND_SETTINGS);
}

// The rows of symbols are not tap targets; only the settings rows are.
TEST(Legend, TheRowsTakeNoTap) {
  const Box area = scenes::X4PRO_AREA;
  for (int p = 0; p < legendPages(area); ++p) {
    LegendLayout l;
    layoutLegend(area, p, l);
    for (int i = 0; i < l.lineCount; ++i) {
      const Box& b = l.lines[i].box;
      EXPECT_EQ(hitLegendSetting(l, b.x + 10, b.y + b.h / 2), -1);
    }
  }
}

// PLAN 7.4: the last page holds the settings, rows of 56 px a tap changes; the chosen value has the
// 4 px underline, once a row.
TEST(Legend, SettingsOnTheLastPage) {
  const Box area = scenes::X4PRO_AREA;
  const int pages = legendPages(area);
  for (int p = 0; p < pages; ++p) {
    LegendLayout l;
    layoutLegend(area, p, l);
    EXPECT_EQ(l.hasSettings, p == pages - 1);
    if (!l.hasSettings) continue;
    for (int i = 0; i < LEGEND_SETTINGS; ++i) {
      const Box& row = l.settings[i];
      EXPECT_TRUE(area.encloses(row));
      EXPECT_EQ(row.h, agentui::ROW1_H);
      EXPECT_GE(row.h, TOUCH_MIN);
      for (int k = 0; k < l.lineCount; ++k) EXPECT_FALSE(row.overlaps(l.lines[k].box));
      EXPECT_EQ(hitLegendSetting(l, row.x + 10, row.y + row.h / 2), i);
      if (i > 0) EXPECT_EQ(row.y, l.settings[i - 1].bottom());
    }
    RecordCanvas c;
    scenes::drawLegendPage(c, area, p);
    EXPECT_TRUE(c.inside(area));
    int underlines = 0;
    for (const auto& op : c.ops()) {
      if (op.kind == RecordCanvas::Kind::Fill && op.box.w == agentui::GLYPH_M && op.box.h == agentui::W_HEAVY) {
        ++underlines;
        bool inValue = false;
        for (int i = 0; i < LEGEND_SETTINGS; ++i) {
          for (int v = 0; v < LEGEND_SETTING_VALUES[i]; ++v)
            inValue |= legendValue(l.settings[i], i, v).encloses(op.box);
        }
        EXPECT_TRUE(inValue);
      }
      for (const Box& row : l.settings) {
        if (row.encloses(op.box)) EXPECT_NE(op.kind, RecordCanvas::Kind::RoundFill) << "a black value";
      }
    }
    EXPECT_EQ(underlines, LEGEND_SETTINGS);
  }
}

// REFINE.md 4.4 and 6.10: every glyph a rebuilt screen draws is in the Legend, by its name, at 24 px.
TEST(Legend, NamesEveryGlyphTheScreensDraw) {
  std::set<std::string> legend;
  size_t count = 0;
  const LegendItem* items = legendItems(count);
  for (size_t i = 0; i < count; ++i) {
    if (const char* n = items[i].glyph ? nameOf(items[i].glyph) : nullptr) legend.insert(n);
  }
  int screens = 0;
  std::set<std::string> drawn;
  for (const scenes::Scene& scene : scenes::all()) {
    if (!rebuilt(scene.name)) continue;
    ++screens;
    RecordCanvas c;
    scenes::draw(scene, c);
    for (const auto& op : c.ops()) {
      if (op.kind != RecordCanvas::Kind::Glyph) continue;
      if (const char* n = nameOf(op.glyph)) {
        drawn.insert(n);
        EXPECT_TRUE(legend.count(n)) << n << " (drawn in " << scene.name << ") is not in the Legend";
      }
    }
  }
  EXPECT_GT(screens, 60);
  EXPECT_GT(drawn.size(), 40u);
}

TEST(Legend, PageIsClamped) {
  LegendLayout l;
  layoutLegend(scenes::X4PRO_AREA, 99, l);
  EXPECT_EQ(l.page, l.pages - 1);
  layoutLegend(scenes::X4PRO_AREA, -3, l);
  EXPECT_EQ(l.page, 0);
}

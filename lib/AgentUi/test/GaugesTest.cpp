#include <AgentUi/Gauges.h>
#include <AgentUi/Tokens.h>
#include <gtest/gtest.h>

#include "DeckScenes.h"
#include "RecordCanvas.h"
#include "Scenes.h"

using namespace agentui;
using Kind = RecordCanvas::Kind;

namespace {

// Every text drawn inside `box`.
std::vector<const RecordCanvas::Op*> textsIn(const RecordCanvas& c, const Box& box) {
  std::vector<const RecordCanvas::Op*> out;
  for (const auto& op : c.ops()) {
    if (op.kind == Kind::Text && box.encloses(op.box)) out.push_back(&op);
  }
  return out;
}

}  // namespace

TEST(Gauges, ZonesAddUp) {
  const Box area = scenes::X4PRO_AREA;
  GaugesView v;
  GaugesLayout l;
  layoutGauges(area, v, l);
  EXPECT_EQ(l.gauges[0].gauge.y - area.y, 64);
  EXPECT_EQ(l.tags[0].bottom() + agentui::GAP_ZONE - area.y, GAUGES_WINDOW_Y[1]);
  EXPECT_EQ(l.tags[1].bottom() + agentui::GAP_ZONE - area.y, GAUGES_RULE_Y);
  EXPECT_EQ(l.rule.y - area.y, GAUGES_RULE_Y);
  for (int w = 0; w < 2; ++w) {
    EXPECT_EQ(l.gauges[w].figure.w, agentui::FIGURE_W);
    EXPECT_EQ(l.gauges[w].figure.right(), agentui::column(area).right());
    EXPECT_EQ(l.tags[w].x, l.gauges[w].track.x);
  }
}

TEST(Gauges, WindowsAndAgentsFullestFirst) {
  const auto sc = scenes::makeDeckScene("gauges");
  RecordCanvas c;
  GaugesView v;
  GaugesLayout l;
  scenes::drawGaugesScene(*sc, c, &v, &l);
  EXPECT_TRUE(c.inside(scenes::X4PRO_AREA));
  EXPECT_EQ(v.windows[0].row.state, DockState::Resets);
  EXPECT_STREQ(v.windows[0].figure, "42%");
  EXPECT_STREQ(v.windows[0].tag, "2h10");  // the time to the reset
  EXPECT_EQ(v.windows[1].row.state, DockState::RunsOut);
  EXPECT_STREQ(v.windows[1].tag, "1d2h");  // the time it runs out in
  // One time tag a window: the clock with the reset, the warning with the run-out.
  int clocks = 0, warns = 0;
  for (const auto& op : c.ops()) {
    clocks += op.kind == Kind::Glyph && op.glyph == &agentglyph::clock24;
    warns += op.kind == Kind::Glyph && op.glyph == &agentglyph::warn24;
  }
  EXPECT_EQ(clocks, 1);
  EXPECT_EQ(warns, 1);
  // Every agent with a figure, fullest first; docs has none.
  ASSERT_EQ(v.agentCount, 5);
  EXPECT_STREQ(v.agents[0].name, "api");
  for (int i = 1; i < v.agentCount; ++i) EXPECT_GE(v.agents[i - 1].ctx, v.agents[i].ctx);
  EXPECT_EQ(l.agentCount, 5);
  for (int i = 0; i < l.agentCount; ++i) {
    EXPECT_TRUE(scenes::X4PRO_AREA.encloses(l.agents[i]));
    EXPECT_EQ(l.agents[i].h, agentui::ROW1_H);
    EXPECT_GT(l.agents[i].y, l.rule.y);
    // Two marks a row: the name and the figure.
    EXPECT_EQ(textsIn(c, l.agents[i]).size(), 2u);
  }
  EXPECT_GE(l.head.back.w, TOUCH_MIN);
}

// REFINE.md 6.4: no host name, no model word, no second time tag, no Title figures.
TEST(Gauges, OneFigureRoleAndNoHostOrModel) {
  const auto sc = scenes::makeDeckScene("gauges");
  RecordCanvas c;
  GaugesView v;
  GaugesLayout l;
  scenes::drawGaugesScene(*sc, c, &v, &l);
  for (const auto& op : c.ops()) {
    if (op.kind != Kind::Text) continue;
    EXPECT_EQ(op.text.find("<pc>"), std::string::npos);
    EXPECT_EQ(op.text.find("<model>"), std::string::npos);
    EXPECT_EQ(op.text.find(':'), std::string::npos) << op.text;  // no clock time
    if (op.text.find('%') != std::string::npos) {
      EXPECT_EQ(op.font, Font::Label) << op.text;
    }
  }
}

// REFINE.md 1.3: "100%" fits the figure box.
TEST(Gauges, AHundredPercentFits) {
  auto sc = scenes::makeDeckScene("gauges");
  sc->usage.h5 = 100;
  agentlink::Session* api = sc->model.sessionFor(5, false, 0);
  ASSERT_NE(api, nullptr);
  api->ctx = 100;
  RecordCanvas c;
  GaugesView v;
  GaugesLayout l;
  scenes::drawGaugesScene(*sc, c, &v, &l);
  EXPECT_STREQ(v.windows[0].figure, "100%");
  int seen = 0;
  for (const auto& op : c.ops()) {
    if (op.kind != Kind::Text || op.text != "100%") continue;
    ++seen;
    EXPECT_LE(op.box.w, agentui::FIGURE_W);
    EXPECT_EQ(op.box.right(), agentui::column(scenes::X4PRO_AREA).right());
  }
  EXPECT_EQ(seen, 2);
  EXPECT_TRUE(c.inside(scenes::X4PRO_AREA));
}

TEST(Gauges, TwelveAgentsFitWhatTheScreenHolds) {
  const auto sc = scenes::makeDeckScene("deck-12");
  GaugesView v;
  buildGaugesView(&sc->model, sc->in, v);
  GaugesLayout l;
  layoutGauges(scenes::X4PRO_AREA, v, l);
  EXPECT_EQ(v.agentCount, 11);  // docs has no context figure
  // Rows of 56 px under the two windows: ten fit, the fullest; the reader's own build keeps eight.
  EXPECT_EQ(l.agentCount, 10);
  RecordCanvas c;
  drawGauges(c, l, v);
  EXPECT_TRUE(c.inside(scenes::X4PRO_AREA));
}

TEST(Gauges, UnknownIsAnEmptyTrackWithoutAFigure) {
  const auto sc = scenes::makeDeckScene("gauges-unknown");
  RecordCanvas c;
  GaugesView v;
  GaugesLayout l;
  scenes::drawGaugesScene(*sc, c, &v, &l);
  EXPECT_EQ(v.windows[0].row.state, DockState::Unknown);
  EXPECT_EQ(v.windows[1].row.state, DockState::Unknown);
  EXPECT_EQ(v.agentCount, 0);
  for (const std::string& t : c.texts()) EXPECT_EQ(t.find('%'), std::string::npos) << t;
  for (int w = 0; w < 2; ++w) {
    for (const auto& op : c.ops()) {
      if (!l.gauges[w].gauge.encloses(op.box)) continue;
      EXPECT_TRUE(op.kind == Kind::Fill && op.box.h == agentui::W_LINE) << "window " << w;  // the track alone
    }
    EXPECT_TRUE(textsIn(c, l.tags[w]).empty());
  }
}

// REFINE.md 6.4: link lost, the lost band; the last values stay and the body is not hatched.
TEST(Gauges, LostKeepsTheValuesUnderTheBand) {
  const auto sc = scenes::makeDeckScene("gauges");
  GaugesView v;
  buildGaugesView(&sc->model, sc->in, v);
  const uint32_t live = urgentHash(v);
  DeckInputs down = sc->in;
  down.linked = false;
  buildGaugesView(nullptr, down, v);
  EXPECT_EQ(v.link, DeckLink::Lost);
  EXPECT_EQ(v.agentCount, 5);
  EXPECT_EQ(v.windows[0].row.state, DockState::Resets);
  EXPECT_STREQ(v.windows[0].figure, "42%");
  EXPECT_NE(urgentHash(v), live);
  GaugesLayout l;
  layoutGauges(scenes::X4PRO_AREA, v, l);
  RecordCanvas c;
  drawGauges(c, l, v);
  int hatched = 0;
  for (const auto& op : c.ops()) {
    if (op.kind != Kind::Hatch) continue;
    // The band, or the week's projected tail.
    if (l.band.encloses(op.box)) {
      hatched += op.box.w * op.box.h;
    } else {
      EXPECT_TRUE(l.gauges[1].track.encloses(op.box));
    }
  }
  EXPECT_EQ(hatched, l.band.w * l.band.h);
  // Opened while the link is down with nothing before: empty tracks, no band to explain.
  GaugesView never;
  buildGaugesView(nullptr, down, never);
  EXPECT_EQ(never.link, DeckLink::Never);
}

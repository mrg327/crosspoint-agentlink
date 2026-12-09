#include <AgentUi/Gauges.h>
#include <AgentUi/Tokens.h>
#include <gtest/gtest.h>

#include "DeckScenes.h"
#include "RecordCanvas.h"
#include "Scenes.h"

using namespace agentui;

TEST(Gauges, WindowsAndAgentsFullestFirst) {
  const auto sc = scenes::makeDeckScene("gauges");
  RecordCanvas c;
  GaugesView v;
  GaugesLayout l;
  scenes::drawGaugesScene(*sc, c, &v, &l);
  EXPECT_TRUE(c.inside(scenes::X4PRO_AREA));
  EXPECT_EQ(v.windows[0].row.state, DockState::Resets);
  EXPECT_STREQ(v.windows[0].figure, "42%");
  EXPECT_STREQ(v.windows[0].toReset, "2h10");
  EXPECT_STRNE(v.windows[0].resetClock, "");
  EXPECT_EQ(v.windows[1].row.state, DockState::RunsOut);
  EXPECT_STREQ(v.windows[1].toRunOut, "1d2h");
  EXPECT_STREQ(v.windows[1].resetClock, "");  // more than a day away: no clock time
  // Every agent with a figure, fullest first; docs has none.
  ASSERT_EQ(v.agentCount, 5);
  EXPECT_STREQ(v.agents[0].name, "api");
  for (int i = 1; i < v.agentCount; ++i) EXPECT_GE(v.agents[i - 1].ctx, v.agents[i].ctx);
  EXPECT_EQ(l.agentCount, 5);
  for (int i = 0; i < l.agentCount; ++i) {
    EXPECT_TRUE(scenes::X4PRO_AREA.encloses(l.agents[i]));
    EXPECT_FALSE(l.agents[i].overlaps(l.windows[1]));
  }
  EXPECT_GE(l.rail.back.w, TOUCH_MIN);
}

TEST(Gauges, TwelveAgentsFit) {
  const auto sc = scenes::makeDeckScene("deck-12");
  GaugesView v;
  buildGaugesView(&sc->model, sc->in, v);
  GaugesLayout l;
  layoutGauges(scenes::X4PRO_AREA, v, l);
  EXPECT_EQ(v.agentCount, 11);  // docs has no context figure
  EXPECT_EQ(l.agentCount, v.agentCount);
  RecordCanvas c;
  drawGauges(c, l, v);
  EXPECT_TRUE(c.inside(scenes::X4PRO_AREA));
}

TEST(Gauges, UnknownShowsNoFigures) {
  const auto sc = scenes::makeDeckScene("gauges-unknown");
  RecordCanvas c;
  GaugesView v;
  scenes::drawGaugesScene(*sc, c, &v);
  EXPECT_EQ(v.windows[0].row.state, DockState::Unknown);
  EXPECT_EQ(v.windows[1].row.state, DockState::Unknown);
  EXPECT_EQ(v.agentCount, 0);
  for (const std::string& t : c.texts()) EXPECT_EQ(t.find('%'), std::string::npos) << t;
}

TEST(Gauges, LostKeepsTheAgentsAndDropsTheFigures) {
  const auto sc = scenes::makeDeckScene("gauges");
  GaugesView v;
  buildGaugesView(&sc->model, sc->in, v);
  const uint32_t live = urgentHash(v);
  DeckInputs down = sc->in;
  down.linked = false;
  buildGaugesView(nullptr, down, v);
  EXPECT_EQ(v.link, DeckLink::Lost);
  EXPECT_EQ(v.agentCount, 5);
  EXPECT_EQ(v.windows[0].row.state, DockState::Unknown);
  EXPECT_NE(urgentHash(v), live);
}

#include <AgentUi/Kit.h>
#include <gtest/gtest.h>

#include <vector>

#include "RecordCanvas.h"
#include "Scenes.h"

using namespace agentui;

TEST(Kit, EveryComponentStaysInsideItsBox) {
  RecordCanvas c;
  std::vector<scenes::KitPart> parts;
  scenes::drawKit(c, scenes::X4PRO_AREA, &parts);
  ASSERT_GT(parts.size(), 20u);
  for (const auto& part : parts) {
    EXPECT_LT(part.from, part.to) << part.name << " drew nothing";
    for (size_t i = part.from; i < part.to; ++i) {
      const Box& b = c.ops()[i].box;
      EXPECT_TRUE(part.box.encloses(b)) << part.name << " call " << i - part.from << " at " << b.x << "," << b.y << " "
                                        << b.w << "x" << b.h;
    }
    EXPECT_TRUE(scenes::X4PRO_AREA.encloses(part.box)) << part.name;
  }
}

TEST(Kit, RailLayout) {
  RailLayout r;
  layoutRail(scenes::X4PRO_AREA, 2, r);
  EXPECT_EQ(r.rail.h, RAIL_H);
  EXPECT_EQ(r.back.w, BACK_W);
  EXPECT_EQ(r.back.h, RAIL_H);
  EXPECT_GE(r.marks[0].w, TOUCH_MIN);
  EXPECT_FALSE(r.marks[0].overlaps(r.marks[1]));
  EXPECT_FALSE(r.marks[1].overlaps(r.battery));
  EXPECT_FALSE(r.title.overlaps(r.marks[0]));
  EXPECT_EQ(r.battery.right(), scenes::X4PRO_AREA.right());
}

TEST(Kit, ButtonsInvertWhenArmed) {
  for (const ButtonStyle s : {ButtonStyle::Primary, ButtonStyle::Outline, ButtonStyle::Quiet}) {
    RecordCanvas rest, armed;
    const Box b{0, 0, 120, 72};
    drawButton(rest, b, s, &agentglyph::check44, false);
    drawButton(armed, b, s, &agentglyph::check44, true);
    const auto glyphInk = [](const RecordCanvas& c) {
      for (const auto& op : c.ops()) {
        if (op.kind == RecordCanvas::Kind::Glyph) return op.ink;
      }
      return true;
    };
    EXPECT_NE(glyphInk(rest), glyphInk(armed));
  }
  RecordCanvas off;
  drawButton(off, Box{0, 0, 120, 72}, ButtonStyle::Off, &agentglyph::eye36, false);
  bool hatched = false;
  for (const auto& op : off.ops()) hatched |= op.kind == RecordCanvas::Kind::Hatch;
  EXPECT_TRUE(hatched);
}

TEST(Kit, BarUnknownIsADashNeverAFill) {
  RecordCanvas c;
  drawBar(c, Box{0, 0, 200, BAR_BOX_H}, BarSpec{});
  int fills = 0;
  for (const auto& op : c.ops()) {
    if (op.kind == RecordCanvas::Kind::Fill) {
      ++fills;
      EXPECT_LE(op.box.w, 16);
    }
  }
  EXPECT_EQ(fills, 1);
}

TEST(Kit, PageDots) {
  RecordCanvas one;
  drawPageDots(one, Box{0, 0, 200, 30}, 0, 1);
  EXPECT_TRUE(one.ops().empty());
  RecordCanvas many;
  drawPageDots(many, Box{0, 0, 200, 30}, 2, 9);
  ASSERT_EQ(many.texts().size(), 1u);
  EXPECT_EQ(many.texts()[0], "3 / 9");
  RecordCanvas some;
  drawPageDots(some, Box{0, 0, 200, 30}, 1, 3);
  EXPECT_EQ(some.ops().size(), 3u);
  EXPECT_EQ(some.ops()[1].kind, RecordCanvas::Kind::RoundFill);
}

TEST(Kit, PipsDropWhatDoesNotFit) {
  const Pip pips[] = {Pip::NeedsYou, Pip::Working, Pip::Finished, Pip::Failed};
  RecordCanvas c;
  const Box b{0, 0, pipsWidth(2), PIP};
  drawPips(c, b, pips, 4);
  EXPECT_TRUE(c.inside(b));
}

// Audit P1-8: a hold button carries its mark (one arc for 1 s, two for 1.5 s), a tap none; after
// presses let go too early the mark is drawn the other way round.
TEST(Kit, HoldButtonsCarryTheirMark) {
  const Box b{0, 0, 120, 72};
  const auto glyphs = [](const RecordCanvas& c) {
    std::vector<const agentglyph::Glyph*> out;
    for (const auto& op : c.ops()) {
      if (op.kind == RecordCanvas::Kind::Glyph) out.push_back(op.glyph);
    }
    return out;
  };
  RecordCanvas tap, approve, grant, hint, off;
  drawHoldMark(tap, b, ButtonStyle::Primary, false, 0);
  drawHoldMark(approve, b, ButtonStyle::Primary, false, agentlink::APPROVE_HOLD_MS);
  drawHoldMark(grant, b, ButtonStyle::Outline, false, agentlink::GRANT_HOLD_MS);
  drawHoldMark(hint, b, ButtonStyle::Primary, false, agentlink::APPROVE_HOLD_MS, true);
  drawHoldMark(off, b, ButtonStyle::Off, false, agentlink::APPROVE_HOLD_MS);
  EXPECT_TRUE(tap.ops().empty());
  EXPECT_TRUE(off.ops().empty());
  ASSERT_EQ(glyphs(approve).size(), 1u);
  EXPECT_EQ(glyphs(approve)[0], &agentglyph::hold20);
  ASSERT_EQ(glyphs(grant).size(), 1u);
  EXPECT_EQ(glyphs(grant)[0], &agentglyph::hold_long20);
  for (const auto* c : {&approve, &grant, &hint}) {
    for (const auto& op : c->ops()) EXPECT_TRUE(b.encloses(op.box));
  }
  // The hint inverts the mark on a patch of the other ink.
  ASSERT_FALSE(hint.ops().empty());
  EXPECT_EQ(hint.ops()[0].kind, RecordCanvas::Kind::RoundFill);
  EXPECT_NE(approve.ops()[0].ink, hint.ops().back().ink);
}

// Audit P1-9: a refused answer keeps its glyph (a cross would read as Deny) under a dashed frame and
// a warning; a known reason reads as a mark.
TEST(Kit, RefusedIsNotDenied) {
  const Box b{0, 0, 120, 72};
  RecordCanvas c;
  drawButton(c, b, ButtonStyle::Primary, &agentglyph::check44, false);
  drawRefusedMark(c, b, true);
  bool check = false, cross = false, warn = false;
  for (const auto& op : c.ops()) {
    EXPECT_TRUE(b.encloses(op.box));
    check |= op.glyph == &agentglyph::check44;
    cross |= op.glyph == &agentglyph::cross44;
    warn |= op.glyph == &agentglyph::warn20;
  }
  EXPECT_TRUE(check);
  EXPECT_FALSE(cross);
  EXPECT_TRUE(warn);
  EXPECT_EQ(refusalGlyph("hold too short"), &agentglyph::hold20);
  EXPECT_EQ(refusalGlyph("no pending request"), &agentglyph::hourglass20);
  EXPECT_EQ(refusalGlyph("focus unsupported"), &agentglyph::monitor20);
  EXPECT_EQ(refusalGlyph("daemon busy"), nullptr);
  EXPECT_EQ(refusalGlyph(""), nullptr);
  EXPECT_EQ(refusalGlyph(nullptr), nullptr);
}

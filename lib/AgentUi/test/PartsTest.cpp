// Kit II (REFINE.md 3.6): every part's boxes lie inside its area and on the 8 px grid, tap targets are
// at least TOUCH_MIN and apart, the bar's slots do not move, the sheet hits only its rows.
#include <AgentUi/Parts.h>
#include <gtest/gtest.h>

#include <vector>

#include "RecordCanvas.h"
#include "Scenes.h"

using agentui::Box;
namespace v2 = agentui::v2;

namespace {

const Box AREA = scenes::X4PRO_AREA;

// An edge is on the grid when it is a multiple of UNIT from the area's left or top, or from the
// column's right edge or the area's bottom (434 and 788 are not multiples of 8).
::testing::AssertionResult onGrid(const Box& b, const Box& area = AREA) {
  const Box col = v2::column(area);
  const auto okX = [&](const int x) { return (x - area.x) % v2::UNIT == 0 || (col.right() - x) % v2::UNIT == 0; };
  const auto okY = [&](const int y) { return (y - area.y) % v2::UNIT == 0 || (area.bottom() - y) % v2::UNIT == 0; };
  if (okX(b.x) && okX(b.right()) && okY(b.y) && okY(b.bottom())) return ::testing::AssertionSuccess();
  return ::testing::AssertionFailure() << "off the grid: " << b.x << "," << b.y << " " << b.w << "x" << b.h;
}

::testing::AssertionResult inside(const Box& outer, const Box& b) {
  if (outer.encloses(b)) return ::testing::AssertionSuccess();
  return ::testing::AssertionFailure() << b.x << "," << b.y << " " << b.w << "x" << b.h << " outside " << outer.x << ","
                                       << outer.y << " " << outer.w << "x" << outer.h;
}

// Tap targets: at least TOUCH_MIN each way, none overlapping another.
void expectTargets(const std::vector<Box>& targets) {
  for (size_t i = 0; i < targets.size(); ++i) {
    EXPECT_GE(targets[i].w, v2::TOUCH_MIN) << "target " << i;
    EXPECT_GE(targets[i].h, v2::TOUCH_MIN) << "target " << i;
    for (size_t j = i + 1; j < targets.size(); ++j) {
      EXPECT_FALSE(targets[i].overlaps(targets[j])) << "targets " << i << " and " << j;
    }
  }
}

}  // namespace

TEST(Parts, ColumnIsTheAreaLessItsMargins) {
  const Box col = v2::column(AREA);
  EXPECT_EQ(col.x, AREA.x + 16);
  EXPECT_EQ(col.w, AREA.w - 32);
  EXPECT_EQ(col.w, 434);
  EXPECT_EQ(col.h, AREA.h);
}

TEST(Parts, HeadInEveryFormIsOnTheGridAndItsTargetsApart) {
  for (int back = 0; back < 2; ++back) {
    for (int glyph = 0; glyph < 2; ++glyph) {
      for (int marks = 0; marks <= v2::HEAD_MARKS; ++marks) {
        for (int pages : {0, 3, 5, 9}) {  // seven dots and a timer leave the name 42 px: no screen has both
          v2::HeadSpec spec;
          spec.back = back;
          spec.glyph = glyph;
          spec.marks = marks;
          spec.timer = true;
          spec.pages = pages;
          v2::HeadLayout h;
          v2::layoutHead(AREA, spec, h);
          SCOPED_TRACE(testing::Message() << back << glyph << marks << " pages " << pages);
          EXPECT_EQ(h.head.h, v2::HEAD_H);
          EXPECT_TRUE(inside(v2::column(AREA), h.head));
          std::vector<Box> targets;
          for (const Box& b : {h.back, h.glyph, h.name, h.marks[0], h.marks[1], h.timer, h.dots, h.battery}) {
            if (b.empty()) continue;
            EXPECT_TRUE(inside(h.head, b));
            EXPECT_TRUE(onGrid(b));
          }
          for (const Box& b : {h.back, h.marks[0], h.marks[1], h.dots}) {
            if (!b.empty()) targets.push_back(b);
          }
          expectTargets(targets);
          EXPECT_GE(h.name.w, v2::HEAD_NAME_MIN);
          // A mark is left out only when the name would have less than its minimum.
          const int kept = !h.marks[0].empty() + !h.marks[1].empty();
          EXPECT_LE(kept, marks);
          if (kept < marks) EXPECT_LT(h.name.w - v2::HEAD_MARK_W, v2::HEAD_NAME_MIN);
          // The name starts on the column's edge or one of its indents.
          const int indent = h.name.x - h.head.x;
          EXPECT_TRUE(indent == 0 || indent == v2::INDENT_GLYPH || indent == v2::INDENT_PET) << indent;
        }
      }
    }
  }
}

TEST(Parts, SlimHeadIsAHairlineUnderItsLine) {
  v2::HeadSpec spec;
  spec.slim = true;
  spec.pips = true;
  v2::HeadLayout h;
  v2::layoutHead(AREA, spec, h);
  EXPECT_EQ(h.head.h, v2::HEAD_SLIM_H);
  EXPECT_EQ(h.rule.h, v2::W_LINE);
  EXPECT_EQ(h.rule.bottom(), h.head.bottom());
  for (const Box& b : {h.glyph, h.name, h.pips}) {
    EXPECT_TRUE(inside(h.head, b));
    EXPECT_TRUE(onGrid(b) || b.bottom() == h.rule.y);
    EXPECT_FALSE(b.overlaps(h.rule));
  }
  EXPECT_EQ(h.pips.right(), h.head.right());
}

TEST(Parts, LostBandAndRuleSpanTheColumn) {
  v2::HeadLayout h;
  v2::layoutHead(AREA, v2::HeadSpec{}, h);
  const Box band = v2::lostBand(h);
  EXPECT_EQ(band.y, h.head.bottom());
  EXPECT_EQ(band.h, v2::UNIT);
  EXPECT_EQ(band.x, v2::column(AREA).x);
  EXPECT_EQ(band.w, v2::column(AREA).w);
  EXPECT_TRUE(onGrid(band));
  const Box rule = v2::ruleAt(AREA, AREA.y + 256);
  EXPECT_EQ(rule.h, v2::W_LINE);
  EXPECT_EQ(rule.w, v2::column(AREA).w);
}

TEST(Parts, RowsPutTextOnAnIndent) {
  const Box col = v2::column(AREA);
  for (const int h : {v2::ROW_H, v2::ROW1_H}) {
    for (int tag = 0; tag < 2; ++tag) {
      v2::RowLayout r;
      v2::layoutRow(Box{col.x, AREA.y + 64, col.w, h}, h, tag, r);
      EXPECT_EQ(r.row.h, h);
      EXPECT_GE(r.row.h, v2::TOUCH_MIN);
      for (const Box& b : {r.glyph, r.name, r.line, r.tag}) {
        if (b.empty()) continue;
        EXPECT_TRUE(inside(r.row, b));
        EXPECT_TRUE(onGrid(b));
      }
      EXPECT_EQ(r.name.x - col.x, v2::INDENT_GLYPH);
      EXPECT_EQ(r.line.empty(), h < v2::ROW_H);
      if (tag) {
        EXPECT_EQ(r.tag.right(), col.right());
        EXPECT_FALSE(r.tag.overlaps(r.name));
      }
    }
  }
}

TEST(Parts, BarSlotsAreFixedWhateverActsArePresent) {
  v2::BarLayout bar;
  v2::layoutBar(AREA, bar);
  const Box col = v2::column(AREA);
  EXPECT_EQ(bar.bar.bottom(), AREA.bottom());
  EXPECT_EQ(bar.bar.h, v2::CELL_H);
  EXPECT_EQ(bar.slots[0].x, col.x);
  EXPECT_EQ(bar.slots[2].right(), col.right());
  EXPECT_GE(bar.slots[1].w, v2::BAR_MORE_W);
  EXPECT_EQ(bar.slots[0].w, bar.slots[2].w);  // Deny and Allow weigh the same
  EXPECT_EQ(bar.slots[0].w % v2::UNIT, 0);
  EXPECT_EQ(bar.slots[1].x - bar.slots[0].right(), v2::GAP);
  EXPECT_EQ(bar.slots[2].x - bar.slots[1].right(), v2::GAP);
  std::vector<Box> targets(bar.slots, bar.slots + v2::BAR_SLOTS);
  for (const Box& b : targets) {
    EXPECT_TRUE(inside(bar.bar, b));
    EXPECT_TRUE(onGrid(b));
  }
  expectTargets(targets);

  // Whatever acts are present, each slot draws in the same place and only a present slot is hit.
  for (int mask = 0; mask < 8; ++mask) {
    v2::BarView view;
    for (int i = 0; i < v2::BAR_SLOTS; ++i) {
      view.present[i] = mask & (1 << i);
      view.cells[i].glyph = &agentglyph::check44;
    }
    RecordCanvas canvas;
    v2::drawBar(canvas, bar, view);
    for (int i = 0; i < v2::BAR_SLOTS; ++i) {
      const Box& s = bar.slots[i];
      const int hit = v2::barHit(bar, view, s.x + s.w / 2, s.y + s.h / 2);
      EXPECT_EQ(hit, view.present[i] ? i : -1) << "mask " << mask << " slot " << i;
      bool drawn = false;
      for (const auto& op : canvas.ops()) drawn = drawn || s.encloses(op.box);
      EXPECT_EQ(drawn, view.present[i]) << "mask " << mask << " slot " << i;
    }
    EXPECT_TRUE(canvas.inside(bar.bar));
  }
  // The gaps between slots hit nothing.
  v2::BarView all;
  all.present[0] = all.present[1] = all.present[2] = true;
  EXPECT_EQ(v2::barHit(bar, all, bar.slots[0].right() + 2, bar.bar.y + 30), -1);
  EXPECT_EQ(v2::barHit(bar, all, bar.slots[1].right() + 2, bar.bar.y + 30), -1);
}

TEST(Parts, DockCellsSpanTheColumn) {
  for (int n = 1; n <= v2::DOCK_MAX; ++n) {
    v2::DockLayout dock;
    v2::layoutDock(AREA, n, dock);
    EXPECT_EQ(dock.count, n);
    EXPECT_EQ(dock.dock.bottom(), AREA.bottom());
    std::vector<Box> targets(dock.cells, dock.cells + n);
    for (const Box& b : targets) {
      EXPECT_TRUE(inside(dock.dock, b));
      EXPECT_TRUE(onGrid(b));
    }
    expectTargets(targets);
    EXPECT_EQ(dock.cells[0].x, dock.dock.x);
    if (n > 1) EXPECT_EQ(dock.cells[n - 1].right(), dock.dock.right());
    EXPECT_EQ(v2::dockHit(dock, dock.cells[0].x + 1, dock.dock.y + 1), 0);
    EXPECT_EQ(v2::dockHit(dock, dock.cells[0].x + 1, dock.dock.y - 1), -1);
  }
}

TEST(Parts, SheetHitsOnlyItsRows) {
  const bool tall[] = {true, false, false};
  v2::SheetLayout sheet;
  v2::layoutSheet(AREA, 3, tall, sheet);
  EXPECT_EQ(sheet.sheet.h, 264);  // REFINE.md 6.5: the Always row is 104
  EXPECT_EQ(sheet.sheet.bottom(), AREA.bottom());
  std::vector<Box> targets(sheet.rows, sheet.rows + 3);
  for (const Box& b : targets) {
    EXPECT_TRUE(inside(sheet.sheet, b));
    EXPECT_TRUE(onGrid(b));
  }
  expectTargets(targets);
  // Every point of the sheet's box and around it: a row's own index inside it, -1 anywhere else.
  for (int y = sheet.sheet.y - 16; y < sheet.sheet.bottom() + 16; y += 2) {
    for (int x = AREA.x; x < AREA.right(); x += 3) {
      int want = -1;
      for (int i = 0; i < sheet.count; ++i) {
        if (sheet.rows[i].contains(x, y)) want = i;
      }
      ASSERT_EQ(v2::sheetHit(sheet, x, y), want) << x << "," << y;
    }
  }
  EXPECT_EQ(v2::sheetHit(sheet, sheet.sheet.x + 2, sheet.sheet.y + 2), -1);
  EXPECT_EQ(v2::sheetHit(sheet, AREA.x + 100, sheet.sheet.y - 1), -1);
  // No row: nothing to hit.
  v2::layoutSheet(AREA, 0, nullptr, sheet);
  EXPECT_EQ(v2::sheetHit(sheet, AREA.x + 100, AREA.bottom() - 4), -1);
}

TEST(Parts, GaugeNoticeDogEarPetAndDotsKeepToTheirBoxes) {
  const Box col = v2::column(AREA);
  v2::GaugeLayout g;
  v2::layoutGauge(Box{col.x, AREA.y + 480, col.w, v2::GAUGE_H}, g);
  EXPECT_TRUE(inside(g.gauge, g.track));
  EXPECT_TRUE(inside(g.gauge, g.figure));
  EXPECT_FALSE(g.track.overlaps(g.figure));
  EXPECT_EQ(g.figure.w, v2::FIGURE_W);
  EXPECT_EQ(g.figure.right(), col.right());
  for (const Box& b : {g.gauge, g.track, g.figure}) EXPECT_TRUE(onGrid(b));

  const Box notice = v2::noticeLine(AREA);
  v2::BarLayout bar;
  v2::layoutBar(AREA, bar);
  EXPECT_EQ(notice.h, v2::FOOT_H);
  EXPECT_EQ(bar.bar.y - notice.bottom(), v2::GAP);
  EXPECT_TRUE(onGrid(notice));

  const Box text{col.x, AREA.y + 160, col.w, 504};
  const Box ear = v2::dogEar(text);
  EXPECT_TRUE(inside(text, ear));
  EXPECT_EQ(ear.w, v2::GLYPH_S);
  EXPECT_EQ(ear.right(), text.right());
  EXPECT_EQ(ear.bottom(), text.bottom());

  const Box pet = v2::petBox(Box{col.x, AREA.y + 72, col.w, 184});
  EXPECT_EQ(pet.w, v2::PET);
  EXPECT_TRUE(onGrid(pet));

  for (const int pages : {2, 3, 7, 8, 30}) {
    const int w = v2::dotsSlotWidth(pages);
    EXPECT_GE(w, v2::TOUCH_MIN);
    EXPECT_EQ(w % v2::UNIT, 0);
    if (pages <= v2::MAX_DOTS) EXPECT_GE(w, pages * v2::DOT + (pages - 1) * v2::DOT_GAP);
  }
  EXPECT_EQ(v2::dotsSlotWidth(1), 0);
}

TEST(Parts, DrawsStayInTheirBoxes) {
  // Each part of the kit2 scene draws inside the box it names.
  RecordCanvas canvas;
  std::vector<scenes::KitPart> parts;
  scenes::drawKit2(canvas, scenes::KIT2_AREA, &parts);
  ASSERT_GE(parts.size(), 20u);
  for (const auto& part : parts) {
    SCOPED_TRACE(part.name);
    EXPECT_TRUE(scenes::KIT2_AREA.encloses(part.box));
    for (size_t i = part.from; i < part.to; ++i) {
      EXPECT_TRUE(inside(part.box, canvas.ops()[i].box)) << "op " << i;
    }
  }
}

TEST(Parts, CellWordIsWholeOrAbsent) {
  RecordCanvas canvas;
  const Box narrow{40, 100, 96, v2::CELL_H};
  v2::drawCell(canvas, narrow, v2::CellView{&agentglyph::keyboard36, "Type", nullptr, false, false});
  EXPECT_TRUE(canvas.texts().empty());  // no room: the glyph alone
  const size_t at = canvas.mark();
  const Box wide{40, 200, 216, v2::CELL_H};
  v2::drawCell(canvas, wide, v2::CellView{&agentglyph::keyboard36, "Type", nullptr, false, false});
  ASSERT_EQ(canvas.texts(at).size(), 1u);
  EXPECT_EQ(canvas.texts(at)[0], "Type");
  EXPECT_TRUE(canvas.inside(wide, at));
}

TEST(Parts, HeldCellIsBlackWithItsGlyphWhite) {
  RecordCanvas canvas;
  const Box cell{40, 100, 168, v2::CELL_H};
  v2::drawCell(canvas, cell, v2::CellView{&agentglyph::check44, nullptr, &agentglyph::hold20, true, false});
  ASSERT_GE(canvas.ops().size(), 3u);
  EXPECT_EQ(canvas.ops()[0].kind, RecordCanvas::Kind::RoundFill);
  EXPECT_EQ(canvas.ops()[0].radius, v2::RADIUS);
  for (size_t i = 1; i < canvas.ops().size(); ++i) EXPECT_FALSE(canvas.ops()[i].ink);
  // The hold mark sits at the right end.
  bool hold = false;
  for (const auto& op : canvas.ops()) {
    if (op.glyph == &agentglyph::hold20) {
      hold = true;
      EXPECT_EQ(op.box.right(), cell.right() - v2::GAP);
    }
  }
  EXPECT_TRUE(hold);
}

TEST(Parts, PipsStopAtTheirMaximumAndCountTheRest) {
  RecordCanvas canvas;
  const agentglyph::Glyph* pips[8];
  for (auto& p : pips) p = &agentglyph::check20;
  v2::drawPips(canvas, Box{20, 20, 300, v2::PIP}, pips, 8);
  int glyphs = 0;
  for (const auto& op : canvas.ops()) glyphs += op.kind == RecordCanvas::Kind::Glyph;
  EXPECT_EQ(glyphs, v2::MAX_PIPS);
  ASSERT_EQ(canvas.texts().size(), 1u);
  EXPECT_EQ(canvas.texts()[0], "+2");
}

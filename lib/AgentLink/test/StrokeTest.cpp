// The keyboard's touch path (StrokePath) and what a finished touch is (classifyStroke).
#include <AgentLink/Stroke.h>
#include <gtest/gtest.h>

using namespace agentlink;

namespace {
// A straight drag sampled every `stepMs`, `count` samples after touch-down, moving `dx` px each.
void drag(StrokePath& s, const int count, const int dx, const uint32_t stepMs = 10, const int x0 = 100,
          const int y0 = 600) {
  s.begin(x0, y0);
  for (int i = 1; i <= count; ++i) s.add(x0 + i * dx, y0, i * stepMs);
  s.finish();
}
}  // namespace

TEST(StrokePath, KeepsPointsAtLeastThreePxApartAndTheEnd) {
  StrokePath s;
  s.begin(100, 600);
  s.add(100, 600, 10);  // still: not a point
  s.add(101, 601, 20);  // 1.4 px: too close
  s.add(102, 601, 30);  // 2.2 px: too close
  s.add(103, 600, 40);  // 3 px: kept
  s.add(104, 600, 50);  // 1 px from the last kept: the end, if it is the last sample
  s.finish();
  ASSERT_EQ(s.size(), 3u);
  EXPECT_EQ(s.points()[0].x, 100);
  EXPECT_EQ(s.points()[0].ms, 0);
  EXPECT_EQ(s.points()[1].x, 103);
  EXPECT_EQ(s.points()[1].ms, 40);
  EXPECT_EQ(s.points()[2].x, 104);
  EXPECT_EQ(s.points()[2].ms, 50);
  EXPECT_EQ(s.samples(), 5u);
  EXPECT_EQ(s.moves(), 4u);  // the first sample did not move
  EXPECT_EQ(s.durationMs(), 50u);
}

TEST(StrokePath, AStillTouchIsOnePoint) {
  StrokePath s;
  s.begin(50, 50);
  for (uint32_t t = 10; t <= 500; t += 10) s.add(50, 50, t);
  s.finish();
  EXPECT_EQ(s.size(), 1u);
  EXPECT_EQ(s.extent(), 0);
}

TEST(StrokePath, ExtentIsTheLargerSide) {
  StrokePath s;
  s.begin(100, 100);
  s.add(110, 104, 10);
  s.add(117, 92, 20);
  s.finish();
  EXPECT_EQ(s.extent(), 17);  // x 100..117, y 92..104
}

TEST(StrokePath, UpToTheCapNothingIsDropped) {
  StrokePath s;
  drag(s, KB_MAX_POINTS - 1, 3);
  ASSERT_EQ(s.size(), KB_MAX_POINTS);
  for (size_t i = 0; i < s.size(); ++i) EXPECT_EQ(s.points()[i].x, 100 + static_cast<int>(i) * 3);
}

TEST(StrokePath, ALongerStrokeIsThinnedEvenlyKeepingBothEnds) {
  // 1000 samples 3 px apart (3 kept points per 9 px): thinned, never cut.
  StrokePath s;
  drag(s, 999, 3);
  ASSERT_LE(s.size(), KB_MAX_POINTS);
  ASSERT_GE(s.size(), KB_MAX_POINTS / 2);
  EXPECT_EQ(s.points()[0].x, 100);
  EXPECT_EQ(s.points()[0].ms, 0);
  EXPECT_EQ(s.points()[s.size() - 1].x, 100 + 999 * 3);
  EXPECT_EQ(s.points()[s.size() - 1].ms, 9990);
  // Even: every gap but the last (to the end point) is the same.
  const int gap = s.points()[1].x - s.points()[0].x;
  EXPECT_GT(gap, 3);
  for (size_t i = 1; i + 1 < s.size(); ++i) EXPECT_EQ(s.points()[i].x - s.points()[i - 1].x, gap) << i;
  EXPECT_LE(s.points()[s.size() - 1].x - s.points()[s.size() - 2].x, gap);
  // In order, and the times follow the positions.
  for (size_t i = 1; i < s.size(); ++i) EXPECT_GT(s.points()[i].ms, s.points()[i - 1].ms);
  EXPECT_EQ(s.samples(), 999u);
}

TEST(StrokePath, OnePastTheCapHalvesOnce) {
  StrokePath s;
  drag(s, KB_MAX_POINTS, 3);  // 201 points
  ASSERT_EQ(s.size(), KB_MAX_POINTS / 2 + 1);
  for (size_t i = 0; i + 1 < s.size(); ++i) EXPECT_EQ(s.points()[i].x, 100 + static_cast<int>(i) * 6);
  EXPECT_EQ(s.points()[s.size() - 1].x, 100 + KB_MAX_POINTS * 3);
}

TEST(StrokePath, TheEndCountsWhenTheBufferIsFull) {
  StrokePath s;
  drag(s, KB_MAX_POINTS - 1, 3);
  ASSERT_EQ(s.size(), KB_MAX_POINTS);
  // Not finished yet: a last sample under 3 px from the last point still ends the path.
  StrokePath t;
  t.begin(100, 600);
  for (int i = 1; i < static_cast<int>(KB_MAX_POINTS); ++i) t.add(100 + i * 3, 600, i * 10);
  t.add(100 + (KB_MAX_POINTS - 1) * 3 + 1, 600, 5000);
  t.finish();
  ASSERT_LE(t.size(), KB_MAX_POINTS);
  EXPECT_EQ(t.points()[0].x, 100);
  EXPECT_EQ(t.points()[t.size() - 1].x, 100 + (KB_MAX_POINTS - 1) * 3 + 1);
  EXPECT_EQ(t.points()[t.size() - 1].ms, 5000);
}

TEST(StrokePath, BeginStartsAfresh) {
  StrokePath s;
  drag(s, 999, 3);
  s.begin(7, 8);
  s.add(20, 8, 10);
  s.add(23, 8, 20);  // stride is back to 1: both kept
  s.finish();
  ASSERT_EQ(s.size(), 3u);
  EXPECT_EQ(s.samples(), 2u);
}

TEST(StrokePath, TimesSaturate) {
  StrokePath s;
  s.begin(0, 0);
  s.add(30, 0, 70000);
  s.finish();
  EXPECT_EQ(s.points()[1].ms, 65535);
}

TEST(ClassifyStroke, UnderTheSlopATapOnlyOnItsKey) {
  EXPECT_EQ(classifyStroke(true, 0, true), StrokeKind::Tap);
  EXPECT_EQ(classifyStroke(true, KB_TAP_SLOP_PX - 1, true), StrokeKind::Tap);
  EXPECT_EQ(classifyStroke(false, KB_TAP_SLOP_PX - 1, true), StrokeKind::Tap);  // space, ⌫, ?12, symbols
  EXPECT_EQ(classifyStroke(true, 10, false), StrokeKind::Ignore);               // rolled off its key
  EXPECT_EQ(classifyStroke(false, 10, false), StrokeKind::Ignore);
}

TEST(ClassifyStroke, AtTheSlopASwipeFromALetterElseNothing) {
  EXPECT_EQ(classifyStroke(true, KB_TAP_SLOP_PX, true), StrokeKind::Swipe);
  EXPECT_EQ(classifyStroke(true, 300, false), StrokeKind::Swipe);  // leaving its key is fine
  // Started on space, ⌫, ?12, a symbol, near the back edge: a drag is nothing.
  EXPECT_EQ(classifyStroke(false, KB_TAP_SLOP_PX, true), StrokeKind::Ignore);
  EXPECT_EQ(classifyStroke(false, 300, false), StrokeKind::Ignore);
}

static_assert(classifyStroke(true, KB_TAP_SLOP_PX, false) == StrokeKind::Swipe, "the daemon's slop");

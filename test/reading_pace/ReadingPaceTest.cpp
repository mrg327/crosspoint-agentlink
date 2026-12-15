#include <gtest/gtest.h>

#include <cstdint>

#include "src/activities/reader/ReadingPace.h"

namespace {
using Position = ReadingPace::Position;

// Reads forward through one chapter: `count` turns, `stepMs` apart, from `page`.
// Returns the time of the last turn; `page` ends on the page now shown.
uint32_t readPages(ReadingPace& pace, uint32_t startMs, uint32_t stepMs, int count, int& page, int spine = 0) {
  uint32_t now = startMs;
  for (int i = 0; i < count; ++i) {
    pace.forwardTurn(now, {spine, page}, {spine, page + 1});
    ++page;
    now += stepMs;
  }
  return now - stepMs;
}
}  // namespace

TEST(ReadingPaceTest, UnknownUntilEnoughSamples) {
  ReadingPace pace;
  int page = 0;
  EXPECT_EQ(pace.minutesFor(10), -1);
  // Three turns give two intervals: still one short of kMinSamples.
  const uint32_t last = readPages(pace, 1000, 30000, 3, page);
  EXPECT_FALSE(pace.ready());
  EXPECT_EQ(pace.minutesFor(10), -1);
  readPages(pace, last + 30000, 30000, 1, page);
  EXPECT_TRUE(pace.ready());
}

TEST(ReadingPaceTest, SteadyPaceGivesMinutesRoundedUp) {
  ReadingPace pace;
  int page = 0;
  readPages(pace, 0, 30000, 5, page);
  EXPECT_EQ(pace.minutesFor(10), 5);  // 10 pages x 30 s
  EXPECT_EQ(pace.minutesFor(3), 2);   // 90 s rounds up
  EXPECT_EQ(pace.minutesFor(1), 1);
  EXPECT_EQ(pace.minutesFor(0), -1);
}

TEST(ReadingPaceTest, SkimmingAndLeavingTheDeviceAreIgnored) {
  ReadingPace pace;
  int page = 0;
  const uint32_t last = readPages(pace, 0, 30000, 5, page);
  readPages(pace, last + 500, 0, 1, page);                                // skimmed page
  readPages(pace, last + 500 + ReadingPace::kMaxPageMs + 1, 0, 1, page);  // left the device
  EXPECT_EQ(pace.minutesFor(10), 5);
}

TEST(ReadingPaceTest, JumpDoesNotCountTheTimeBeforeIt) {
  ReadingPace pace;
  int page = 0;
  const uint32_t last = readPages(pace, 0, 30000, 5, page);
  // Five minutes in the table of contents, then a turn from another chapter.
  int jumpedPage = 12;
  readPages(pace, last + 5 * 60 * 1000, 30000, 1, jumpedPage, 3);
  EXPECT_EQ(pace.minutesFor(10), 5);
}

TEST(ReadingPaceTest, BackwardTurnBreaksTheRun) {
  ReadingPace pace;
  int page = 0;
  const uint32_t last = readPages(pace, 0, 30000, 5, page);
  page -= 1;  // paged back once; the next forward turn starts one page early
  readPages(pace, last + 4 * 60 * 1000, 30000, 1, page);
  EXPECT_EQ(pace.minutesFor(10), 5);
}

TEST(ReadingPaceTest, ChapterBoundaryStillCounts) {
  ReadingPace pace;
  int page = 0;
  readPages(pace, 0, 60000, 4, page);  // ends on page 4 of spine 0 after 3 samples
  pace.forwardTurn(4 * 60000, {0, page}, {1, 0});
  int nextPage = 0;
  // The first page of the new chapter took 120 s; that interval must count.
  readPages(pace, 4 * 60000 + 120000, 60000, 1, nextPage, 1);
  EXPECT_EQ(pace.minutesFor(10), 13);  // (3*60 + 120) / 4 = 75 s per page
}

TEST(ReadingPaceTest, LongPauseOnAPageIsBounded) {
  ReadingPace pace;
  int page = 0;
  const uint32_t last = readPages(pace, 0, 30000, 5, page);
  // An 8 minute pause in a menu counts as at most 3x the 30 s pace.
  readPages(pace, last + 8 * 60 * 1000, 0, 1, page);
  EXPECT_EQ(pace.minutesFor(10), 8);  // (3*30 + 90) / 4 = 45 s per page
}

TEST(ReadingPaceTest, PauseBeforeAnEstimateIsBounded) {
  ReadingPace pace;
  int page = 0;
  // Two 4 s pages, then 8 minutes on an agent request before the third turn.
  const uint32_t last = readPages(pace, 0, 4000, 3, page);
  readPages(pace, last + 8 * 60 * 1000, 0, 1, page);
  ASSERT_TRUE(pace.ready());
  // The pause counts as 1 min: (3*4 + 60) / 4 = 18 s per page, not 123 s.
  EXPECT_EQ(pace.minutesFor(28), 9);
}

TEST(ReadingPaceTest, AverageFollowsAPaceChange) {
  ReadingPace pace;
  int page = 0;
  const uint32_t last = readPages(pace, 0, 60000, 5, page);
  EXPECT_EQ(pace.minutesFor(10), 10);
  readPages(pace, last + 20000, 20000, 20, page);
  EXPECT_EQ(pace.minutesFor(10), 4);  // converges on 20 s per page
}

TEST(ReadingPaceTest, MillisWrapKeepsInterval) {
  ReadingPace pace;
  int page = 0;
  readPages(pace, UINT32_MAX - 50000, 30000, 5, page);
  EXPECT_EQ(pace.minutesFor(2), 1);
}

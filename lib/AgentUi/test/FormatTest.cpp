#include <AgentUi/Format.h>
#include <gtest/gtest.h>

#include <string>

using namespace agentui;

namespace {
template <typename F, typename... A>
std::string fmt(F f, A... a) {
  char buf[16];
  const size_t n = f(buf, sizeof(buf), a...);
  EXPECT_EQ(n, std::string(buf).size());
  return buf;
}
}  // namespace

TEST(Format, Age) {
  EXPECT_EQ(fmt(formatAge, 1000u, 1000u), "now");
  EXPECT_EQ(fmt(formatAge, 1059u, 1000u), "now");
  EXPECT_EQ(fmt(formatAge, 1000u + 14 * 60, 1000u), "14m");
  EXPECT_EQ(fmt(formatAge, 1000u + 3 * 3600 + 59, 1000u), "3h");
  EXPECT_EQ(fmt(formatAge, 1000u + 2 * 86400 + 5, 1000u), "2d");
  EXPECT_EQ(fmt(formatAge, 0u, 1000u), "");
  EXPECT_EQ(fmt(formatAge, 1000u, 0u), "");
  EXPECT_EQ(fmt(formatAge, 900u, 1000u), "now");  // a clock that ran back
}

TEST(Format, Duration) {
  EXPECT_EQ(fmt(formatDuration, 45u), "45s");
  EXPECT_EQ(fmt(formatDuration, 0u), "0s");
  EXPECT_EQ(fmt(formatDuration, 12u * 60 + 30), "12m");
  EXPECT_EQ(fmt(formatDuration, 3600u + 5 * 60), "1h05");
  EXPECT_EQ(fmt(formatDuration, 9u * 3600 + 59 * 60), "9h59");
  EXPECT_EQ(fmt(formatDuration, 26u * 3600), "26h");
}

TEST(Format, TimeLeft) {
  EXPECT_EQ(fmt(formatTimeLeft, 48u), "48s");
  EXPECT_EQ(fmt(formatTimeLeft, 12u * 60), "12m");
  // A countdown shows its 15 s step's figure under a minute.
  EXPECT_EQ(countdownShown(29), 30u);
  EXPECT_EQ(countdownShown(30), 30u);
  EXPECT_EQ(countdownShown(150), 150u);
  EXPECT_EQ(fmt(formatTimeLeft, countdownShown(50)), "1m");
  EXPECT_EQ(fmt(formatTimeLeft, 2u * 3600 + 10 * 60), "2h10");
  EXPECT_EQ(fmt(formatTimeLeft, 3u * 86400 + 5 * 3600 + 59), "3d5h");
}

TEST(Format, Count) {
  EXPECT_EQ(fmt(formatCount, 0u), "0");
  EXPECT_EQ(fmt(formatCount, 999u), "999");
  EXPECT_EQ(fmt(formatCount, 1000u), "1.0k");
  EXPECT_EQ(fmt(formatCount, 1299u), "1.2k");
  EXPECT_EQ(fmt(formatCount, 9999u), "9.9k");
  EXPECT_EQ(fmt(formatCount, 12345u), "12k");
  EXPECT_EQ(fmt(formatCount, 999999u), "999k");
  EXPECT_EQ(fmt(formatCount, 1250000u), "1.2M");
  EXPECT_EQ(fmt(formatCount, 45000000u), "45M");
}

TEST(Format, Clock) {
  // 2025-12-09 14:45:00 UTC.
  const uint32_t t = 1765291500;
  EXPECT_EQ(fmt(formatClock, t, 0), "14:45");
  EXPECT_EQ(fmt(formatClock, t, 60), "15:45");
  EXPECT_EQ(fmt(formatClock, t, -15 * 60), "23:45");  // the day before
  EXPECT_EQ(fmt(formatClock, t, 10 * 60), "00:45");   // the day after
  EXPECT_EQ(fmt(formatClock, 0u, 60), "");
}

TEST(Format, SmallBuffersStayTerminated) {
  char buf[3];
  EXPECT_EQ(formatCount(buf, sizeof(buf), 12345u), 2u);
  EXPECT_STREQ(buf, "12");
  EXPECT_EQ(formatAge(buf, 0, 5, 1), 0u);
}

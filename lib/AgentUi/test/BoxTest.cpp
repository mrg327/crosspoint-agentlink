#include <AgentUi/Box.h>
#include <gtest/gtest.h>

using agentui::Box;

TEST(Box, CutsTakeAStripAndKeepTheRest) {
  Box b{10, 20, 100, 200};
  const Box top = b.cutTop(30);
  EXPECT_EQ(top.y, 20);
  EXPECT_EQ(top.h, 30);
  EXPECT_EQ(b.y, 50);
  EXPECT_EQ(b.h, 170);
  const Box bottom = b.cutBottom(20);
  EXPECT_EQ(bottom.y, 200);
  EXPECT_EQ(b.bottom(), 200);
  const Box left = b.cutLeft(40);
  EXPECT_EQ(left.x, 10);
  EXPECT_EQ(b.x, 50);
  const Box right = b.cutRight(10);
  EXPECT_EQ(right.x, 100);
  EXPECT_EQ(b.right(), 100);
}

TEST(Box, CutLargerThanTheBoxTakesAll) {
  Box b{0, 0, 50, 50};
  const Box all = b.cutTop(80);
  EXPECT_EQ(all.h, 50);
  EXPECT_TRUE(b.empty());
  Box c{0, 0, 50, 50};
  EXPECT_EQ(c.cutLeft(-5).w, 0);
  EXPECT_EQ(c.w, 50);
}

TEST(Box, InsetCentredContains) {
  const Box b{0, 0, 100, 60};
  const Box in = b.inset(10);
  EXPECT_EQ(in.x, 10);
  EXPECT_EQ(in.w, 80);
  EXPECT_EQ(in.h, 40);
  EXPECT_TRUE(b.inset(80).empty());
  const Box c = b.centred(20, 10);
  EXPECT_EQ(c.x, 40);
  EXPECT_EQ(c.y, 25);
  EXPECT_TRUE(b.contains(0, 0));
  EXPECT_FALSE(b.contains(100, 0));
  EXPECT_TRUE(b.encloses(c));
  EXPECT_FALSE(c.encloses(b));
  EXPECT_TRUE(b.overlaps(c));
  EXPECT_FALSE(b.overlaps(Box{100, 0, 10, 10}));
}

#include <AgentLink/LinkPower.h>
#include <gtest/gtest.h>

using namespace agentlink;

TEST(LinkPower, StandbyOnlyAfterIdleThreshold) {
  StandbyInputs in{STANDBY_AFTER_MS - 1, false, false, false, false};
  EXPECT_FALSE(wantStandby(in));
  in.idleMs = STANDBY_AFTER_MS;
  EXPECT_TRUE(wantStandby(in));
}

TEST(LinkPower, EachBlockerKeepsLinkActive) {
  const uint32_t idle = STANDBY_AFTER_MS * 3;
  EXPECT_FALSE(wantStandby({idle, true, false, false, false}));
  EXPECT_FALSE(wantStandby({idle, false, true, false, false}));
  EXPECT_FALSE(wantStandby({idle, false, false, true, false}));
  EXPECT_FALSE(wantStandby({idle, false, false, false, true}));
}

TEST(LinkPower, ParamsMeetBothProfiles) {
  for (const ConnParams* p : {&ACTIVE, &STANDBY}) {
    EXPECT_TRUE(paramsMeet(*p, p->itvlMin, p->latency, p->timeout));
    EXPECT_TRUE(paramsMeet(*p, p->itvlMax, p->latency, p->timeout + 100));
    EXPECT_FALSE(paramsMeet(*p, p->itvlMax + 1, p->latency, p->timeout));
    EXPECT_FALSE(paramsMeet(*p, p->itvlMin, p->latency + 1, p->timeout));
    EXPECT_FALSE(paramsMeet(*p, p->itvlMin, p->latency, p->timeout - 1));
  }
  EXPECT_FALSE(paramsMeet(STANDBY, ACTIVE.itvlMax, ACTIVE.latency, ACTIVE.timeout));
}

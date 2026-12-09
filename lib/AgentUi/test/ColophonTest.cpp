#include <AgentUi/Colophon.h>
#include <AgentUi/Tokens.h>
#include <gtest/gtest.h>

#include "ColophonScenes.h"
#include "DeckScenes.h"
#include "RecordCanvas.h"
#include "Scenes.h"

using namespace agentui;
using agentlink::Model;
using agentlink::Session;

namespace {

constexpr int TZ = scenes::COLOPHON_TZ_MIN;

Session& put(Model& m, const uint32_t sid, const uint8_t state, const uint32_t tst) {
  Session* s = m.sessionFor(sid, true, 0);
  s->state = state;
  s->tst = tst;
  return *s;
}

void figures(Session& s, const uint16_t fc, const uint32_t la, const uint32_t lr, const uint32_t dur) {
  s.turn.has = agentlink::TURN_FC | agentlink::TURN_LA | agentlink::TURN_LR | agentlink::TURN_DUR;
  s.turn.fc = fc;
  s.turn.la = la;
  s.turn.lr = lr;
  s.turn.dur = dur;
}

// A day with one finished turn, `ago` days back, seen that evening.
void dayWithATurn(DayLedger& l, const uint32_t sid, const int ago) {
  Model m;
  put(m, sid, AL_SESS_STATE_DONE, scenes::colophonAt(10, 0, ago));
  ledgerScan(l, m, scenes::colophonAt(20, 0, ago), TZ);
}

}  // namespace

TEST(Blot, MoodIsTheMostPressingThing) {
  Model m;
  EXPECT_EQ(moodOf(m), Mood::Asleep);
  put(m, 1, AL_SESS_STATE_IDLE, 100);
  EXPECT_EQ(moodOf(m), Mood::Asleep);
  put(m, 2, AL_SESS_STATE_DONE, 100);
  EXPECT_EQ(moodOf(m), Mood::Happy);
  put(m, 3, AL_SESS_STATE_WORK, 100);
  EXPECT_EQ(moodOf(m), Mood::Busy);
  put(m, 4, AL_SESS_STATE_ERROR, 100);
  EXPECT_EQ(moodOf(m), Mood::Sad);
  put(m, 5, AL_SESS_STATE_INPUT, 100);
  EXPECT_EQ(moodOf(m), Mood::Alert);
  Model n;
  put(n, 1, AL_SESS_STATE_WORK, 100);
  n.addAttention(7)->sid = 1;
  EXPECT_EQ(moodOf(n), Mood::Alert);
}

TEST(Blot, EveryMoodHasItsFace) {
  const Mood moods[] = {Mood::Asleep, Mood::Happy, Mood::Busy, Mood::Alert, Mood::Sad};
  for (const Mood a : moods) {
    EXPECT_EQ(blotGlyph(a).size, BLOT);
    for (const Mood b : moods) {
      if (a != b) {
        EXPECT_NE(blotGlyph(a).bits, blotGlyph(b).bits);
      }
    }
  }
}

TEST(Ledger, AFinishCountsOnceInItsLocalHour) {
  DayLedger l;
  Model m;
  // 23:30 UTC the day before is 00:30 local today.
  Session& s = put(m, 1, AL_SESS_STATE_DONE, scenes::colophonAt(0, 30));
  figures(s, 3, 40, 12, 300);
  const uint32_t now = scenes::colophonAt(9, 0);
  EXPECT_TRUE(ledgerScan(l, m, now, TZ));
  EXPECT_FALSE(ledgerScan(l, m, now + 60, TZ));
  EXPECT_FALSE(ledgerScan(l, m, now + 3600, TZ));
  EXPECT_EQ(l.done, 1);
  EXPECT_EQ(l.failed, 0);
  EXPECT_EQ(l.hours[0], 0x01);
  EXPECT_EQ(l.files, 3u);
  EXPECT_EQ(l.added, 40u);
  EXPECT_EQ(l.removed, 12u);
  EXPECT_EQ(l.seconds, 300u);
  EXPECT_EQ(l.days & 1u, 1u);
  // The same session finishes again later: a new finish.
  s.tst = scenes::colophonAt(9, 30);
  EXPECT_TRUE(ledgerScan(l, m, now + 3600, TZ));
  EXPECT_EQ(l.done, 2);
  EXPECT_EQ(l.hours[9], 0x01);
  EXPECT_EQ(l.files, 6u);
}

TEST(Ledger, AFailedTurnIsNotADayOfTheRun) {
  DayLedger l;
  Model m;
  put(m, 1, AL_SESS_STATE_ERROR, scenes::colophonAt(14, 5));
  EXPECT_TRUE(ledgerScan(l, m, scenes::colophonAt(15, 0), TZ));
  EXPECT_EQ(l.done, 0);
  EXPECT_EQ(l.failed, 1);
  EXPECT_EQ(l.hours[14], 0x10);
  EXPECT_EQ(l.days, 0u);
  EXPECT_EQ(ledgerStreak(l), 0u);
}

TEST(Ledger, OnlyFinishedSessionsWithATimeCount) {
  DayLedger l;
  Model m;
  put(m, 1, AL_SESS_STATE_WORK, scenes::colophonAt(9, 0));
  put(m, 2, AL_SESS_STATE_IDLE, scenes::colophonAt(9, 0));
  put(m, 3, AL_SESS_STATE_INPUT, scenes::colophonAt(9, 0));
  put(m, 4, AL_SESS_STATE_DONE, 0);
  ledgerScan(l, m, scenes::colophonAt(10, 0), TZ);
  EXPECT_EQ(l.done, 0);
  EXPECT_EQ(l.failed, 0);
  // Without a clock there is no day, and nothing is counted.
  DayLedger none;
  Model d;
  put(d, 1, AL_SESS_STATE_DONE, scenes::colophonAt(9, 0));
  EXPECT_FALSE(ledgerScan(none, d, 0, TZ));
  EXPECT_EQ(none.done, 0);
}

TEST(Ledger, FiguresThatComeLaterAreAddedOnce) {
  DayLedger l;
  Model m;
  Session& s = put(m, 1, AL_SESS_STATE_DONE, scenes::colophonAt(11, 0));
  const uint32_t now = scenes::colophonAt(11, 1);
  ledgerScan(l, m, now, TZ);
  EXPECT_EQ(l.figs, 0);
  figures(s, 2, 10, 5, 90);
  EXPECT_TRUE(ledgerScan(l, m, now, TZ));
  EXPECT_FALSE(ledgerScan(l, m, now, TZ));
  EXPECT_EQ(l.done, 1);
  EXPECT_EQ(l.added, 10u);
  EXPECT_NE(l.figs & agentlink::TURN_LA, 0);
}

TEST(Ledger, ANewDayStartsAgainAndKeepsTheRun) {
  DayLedger l;
  dayWithATurn(l, 1, 2);
  dayWithATurn(l, 2, 1);
  EXPECT_EQ(ledgerStreak(l), 2u);
  // Today, nothing yet: the run stands, the sums are today's.
  Model m;
  Session& old = put(m, 2, AL_SESS_STATE_DONE, scenes::colophonAt(10, 0, 1));  // still sitting there
  figures(old, 9, 9, 9, 9);
  EXPECT_TRUE(ledgerScan(l, m, scenes::colophonAt(8, 0), TZ));
  EXPECT_EQ(l.done, 0);
  EXPECT_EQ(l.files, 0u);
  EXPECT_EQ(l.days & 7u, 6u);
  EXPECT_EQ(ledgerStreak(l), 2u);
  put(m, 3, AL_SESS_STATE_DONE, scenes::colophonAt(8, 30));
  ledgerScan(l, m, scenes::colophonAt(9, 0), TZ);
  EXPECT_EQ(l.done, 1);
  EXPECT_EQ(ledgerStreak(l), 3u);
}

TEST(Ledger, ADayOffEndsTheRun) {
  DayLedger l;
  dayWithATurn(l, 1, 4);
  dayWithATurn(l, 2, 3);
  dayWithATurn(l, 3, 1);
  EXPECT_EQ(ledgerStreak(l), 1u);
  ledgerRoll(l, scenes::colophonAt(8, 0), TZ);
  EXPECT_EQ(ledgerStreak(l), 1u);
  ledgerRoll(l, scenes::colophonAt(8, 0) + 86400, TZ);  // and today went by with nothing
  EXPECT_EQ(ledgerStreak(l), 0u);
}

TEST(Ledger, AFinishSeenADayLateMarksItsOwnDay) {
  DayLedger l;
  ledgerRoll(l, scenes::colophonAt(8, 0), TZ);
  Model m;
  Session& s = put(m, 1, AL_SESS_STATE_DONE, scenes::colophonAt(23, 0, 1));
  figures(s, 5, 50, 5, 500);
  EXPECT_TRUE(ledgerScan(l, m, scenes::colophonAt(8, 0), TZ));
  EXPECT_EQ(l.done, 0);
  EXPECT_EQ(l.files, 0u);
  EXPECT_EQ(l.days, 2u);
  EXPECT_EQ(ledgerStreak(l), 1u);
}

TEST(Ledger, ASessionThatSitsFinishedIsNeverCountedAgain) {
  DayLedger l;
  Model m;
  put(m, 1, AL_SESS_STATE_DONE, scenes::colophonAt(8, 0));
  const uint32_t now = scenes::colophonAt(20, 0);
  ledgerScan(l, m, now, TZ);
  // Forty more turns in another session while the first one sits: more than the ring holds.
  for (uint32_t i = 0; i < 40; ++i) {
    put(m, 2, AL_SESS_STATE_DONE, scenes::colophonAt(9, 0) + i * 60);
    ledgerScan(l, m, now, TZ);
  }
  EXPECT_EQ(l.done, 41);
  EXPECT_EQ(l.hours[8], 0x01);
  EXPECT_EQ(l.hours[9], 0x0F);  // a nibble: fifteen and no further
}

TEST(Ledger, ARunLongerThanTheMapIsStillCounted) {
  DayLedger l;
  for (int ago = 45; ago >= 0; --ago) dayWithATurn(l, static_cast<uint32_t>(100 + ago), ago);
  EXPECT_EQ(ledgerStreak(l), 46u);
  // A day off, then one turn: the run is one.
  Model m;
  put(m, 7, AL_SESS_STATE_DONE, scenes::colophonAt(10, 0) + 2 * 86400);
  ledgerScan(l, m, scenes::colophonAt(11, 0) + 2 * 86400, TZ);
  EXPECT_EQ(ledgerStreak(l), 1u);
}

TEST(Ledger, AClockThatGoesBackChangesNothing) {
  DayLedger l;
  dayWithATurn(l, 1, 0);
  const DayLedger before = l;
  EXPECT_FALSE(ledgerRoll(l, scenes::colophonAt(10, 0, 3), TZ));
  EXPECT_EQ(memcmp(&before, &l, sizeof(l)), 0);
}

TEST(Colophon, DueOnlyForToday) {
  DayLedger l;
  const uint32_t now = scenes::colophonAt(20, 0);
  EXPECT_FALSE(colophonDue(l, now, TZ, true));  // no day yet
  ledgerRoll(l, now, TZ);
  EXPECT_FALSE(colophonDue(l, now, TZ, false));  // nothing finished, nothing running
  EXPECT_TRUE(colophonDue(l, now, TZ, true));
  dayWithATurn(l, 1, 0);
  EXPECT_TRUE(colophonDue(l, now, TZ, false));
  EXPECT_FALSE(colophonDue(l, now + 86400, TZ, false));  // yesterday's page is not shown today
  EXPECT_FALSE(colophonDue(l, 0, TZ, true));             // no clock
}

TEST(Colophon, ZonesAreInsideTheAreaAndApart) {
  ColophonLayout l;
  layoutColophon(scenes::X4PRO_AREA, l);
  const Box zones[] = {l.dial, l.counts, l.figures, l.week};
  for (size_t i = 0; i < 4; ++i) {
    EXPECT_TRUE(scenes::X4PRO_AREA.encloses(zones[i]));
    for (size_t j = 0; j < i; ++j) EXPECT_FALSE(zones[i].overlaps(zones[j]));
  }
  EXPECT_EQ(l.dial.w, l.dial.h);
  EXPECT_GE(l.dial.w, 2 * DIAL_R);
}

TEST(Colophon, EverySceneDrawsInsideItsZones) {
  for (const std::string& name : scenes::colophonSceneNames()) {
    const auto sc = scenes::makeColophonScene(name);
    ASSERT_TRUE(sc) << name;
    RecordCanvas c;
    ColophonView v;
    ColophonLayout l;
    scenes::drawColophonScene(*sc, c, &v, &l);
    EXPECT_TRUE(c.inside(scenes::X4PRO_AREA)) << name;
    for (const auto& op : c.ops()) {
      EXPECT_TRUE(l.dial.encloses(op.box) || l.counts.encloses(op.box) || l.figures.encloses(op.box) ||
                  l.week.encloses(op.box))
          << name;
      // The poster holds no large black area: nothing filled is wider than a spoke's cap.
      if (op.kind == RecordCanvas::Kind::RoundFill || op.kind == RecordCanvas::Kind::Fill) {
        EXPECT_LE(op.box.w * op.box.h, 18 * 18) << name;
      }
    }
    EXPECT_TRUE(colophonDue(sc->ledger, sc->nowUnix, TZ, false)) << name;
  }
}

TEST(Colophon, TheFullDayReadsAsItWas) {
  const auto sc = scenes::makeColophonScene("colophon-day");
  RecordCanvas c;
  ColophonView v;
  scenes::drawColophonScene(*sc, c, &v);
  EXPECT_EQ(v.done, 30);
  EXPECT_EQ(v.failed, 1);
  EXPECT_EQ(v.streak, 5u);
  EXPECT_EQ(v.days, 0x1F);
  EXPECT_EQ(v.minute, 21 * 60 + 40);
  EXPECT_EQ(v.hours[14], 0x06);
  EXPECT_EQ(v.hours[11], 0x11);
  EXPECT_EQ(v.hours[3], 0);
  const auto texts = c.texts();
  ASSERT_EQ(texts.size(), 6u);  // done, failed, three chips, the run
  EXPECT_EQ(texts[0], "30");
  EXPECT_EQ(texts[1], "1");
  EXPECT_EQ(texts[5], "5");
}

TEST(Colophon, AFigureNobodySentIsLeftOut) {
  const auto sc = scenes::makeColophonScene("colophon-first");
  RecordCanvas c;
  scenes::drawColophonScene(*sc, c);
  const auto texts = c.texts();
  ASSERT_EQ(texts.size(), 1u);  // one turn; no chips, no run yet
  EXPECT_EQ(texts[0], "1");
}

TEST(Deck, BlotSleepsOnTheQuietDeck) {
  const auto plain = scenes::makeDeckScene("deck-empty");
  const auto fun = scenes::makeDeckScene("deck-blot");
  RecordCanvas a, b;
  scenes::drawDeckScene(*plain, a);
  scenes::drawDeckScene(*fun, b);
  const auto has = [](const RecordCanvas& c, const agentglyph::Glyph& g) {
    for (const auto& op : c.ops()) {
      if (op.kind == RecordCanvas::Kind::Glyph && op.glyph == &g) return true;
    }
    return false;
  };
  EXPECT_TRUE(has(a, agentglyph::monitor_ok120));
  EXPECT_FALSE(has(a, agentglyph::blot_sleep96));
  EXPECT_TRUE(has(b, agentglyph::blot_sleep96));
  EXPECT_FALSE(has(b, agentglyph::monitor_ok120));
  EXPECT_TRUE(b.inside(scenes::X4PRO_AREA));
}

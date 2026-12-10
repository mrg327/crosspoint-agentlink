#include <AgentUi/Colophon.h>
#include <AgentUi/Deck.h>
#include <AgentUi/Home.h>
#include <AgentUi/Kinds.h>
#include <AgentUi/Parts.h>
#include <gtest/gtest.h>

#include "ColophonScenes.h"
#include "DeckScenes.h"
#include "HomeScenes.h"
#include "RecordCanvas.h"
#include "Scenes.h"

// Blot II (FUN.md, REFINE.md 5.3 and 5.4): his mood, his three bodies, his faces and marks, and the
// touches that ride paints made for other reasons.
using namespace agentui;
using agentlink::Model;
using agentlink::Session;

namespace {

constexpr Mood MOODS[] = {Mood::Asleep, Mood::Happy, Mood::Busy, Mood::Alert, Mood::Sad};

Session& put(Model& m, const uint32_t sid, const uint8_t state, const uint32_t tst) {
  Session* s = m.sessionFor(sid, true, 0);
  s->state = state;
  s->tst = tst;
  return *s;
}

bool inkAt(const agentglyph::Glyph& g, const int x, const int y) {
  const int rowBytes = (g.size + 7) / 8;
  return ((g.bits[y * rowBytes + x / 8] >> (7 - x % 8)) & 1) == 0;
}

bool drew(const RecordCanvas& c, const agentglyph::Glyph& g) {
  for (const auto& op : c.ops()) {
    if (op.kind == RecordCanvas::Kind::Glyph && op.glyph == &g) return true;
  }
  return false;
}

}  // namespace

TEST(Pet, MoodIsTheMostPressingThing) {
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

TEST(Pet, HisAgeSetsHisBody) {
  EXPECT_EQ(petStage(0), 1);
  EXPECT_EQ(petStage(6), 1);
  EXPECT_EQ(petStage(7), 2);
  EXPECT_EQ(petStage(29), 2);
  EXPECT_EQ(petStage(30), 3);
  EXPECT_EQ(petStage(UINT16_MAX), 3);
  EXPECT_EQ(&petBody(1), &agentglyph::pet_body1_96);
  EXPECT_EQ(&petBody(2), &agentglyph::pet_body2_96);
  EXPECT_EQ(&petBody(3), &agentglyph::pet_body3_96);
  for (uint8_t stage = 1; stage <= 3; ++stage) EXPECT_EQ(petBody(stage).size, BLOT);
}

TEST(Pet, EveryFaceIsInsideItsBoxAndOnHisBody) {
  static_assert(BLOT_FACE_X + 48 <= BLOT && BLOT_FACE_Y + 48 <= BLOT, "the face's box is inside his");
  const agentglyph::Glyph* faces[6] = {};
  int n = 0;
  for (const Mood mood : MOODS) faces[n++] = &petFace(mood, false);
  faces[n++] = &petFace(Mood::Asleep, true);
  EXPECT_EQ(faces[5], &agentglyph::pet_waking48);
  for (int i = 0; i < n; ++i) {
    const agentglyph::Glyph& face = *faces[i];
    ASSERT_EQ(face.size, 48) << i;
    for (int j = 0; j < i; ++j) EXPECT_NE(faces[j]->bits, face.bits) << i << " and " << j;
    // White over black: every pixel of a face lands on the body of each stage, so all of it shows.
    int ink = 0;
    for (uint8_t stage = 1; stage <= 3; ++stage) {
      const agentglyph::Glyph& body = petBody(stage);
      for (int y = 0; y < face.size; ++y) {
        for (int x = 0; x < face.size; ++x) {
          if (!inkAt(face, x, y)) continue;
          ++ink;
          EXPECT_TRUE(inkAt(body, BLOT_FACE_X + x, BLOT_FACE_Y + y))
              << "face " << i << " stage " << static_cast<int>(stage) << " at " << x << ", " << y;
        }
      }
    }
    EXPECT_GT(ink, 0) << i;
  }
}

TEST(Pet, HisMarkIsTheStateGlyphOfHisMood) {
  EXPECT_EQ(petMark(Mood::Asleep), nullptr);
  EXPECT_EQ(petMark(Mood::Happy), &agentglyph::done24);
  EXPECT_EQ(petMark(Mood::Busy), &agentglyph::work24);
  EXPECT_EQ(petMark(Mood::Alert), &agentglyph::wait24);
  EXPECT_EQ(petMark(Mood::Sad), &agentglyph::error24);
  // The three layers, in his box: the body, the face in white at (24, 40), the mark at (2, 2).
  const Box box{100, 200, BLOT, BLOT};
  RecordCanvas c;
  agentui::drawPet(c, box, Mood::Alert, 3, false);
  ASSERT_EQ(c.ops().size(), 3u);
  EXPECT_EQ(c.ops()[0].glyph, &agentglyph::pet_body3_96);
  EXPECT_EQ(c.ops()[0].box.x, box.x);
  EXPECT_TRUE(c.ops()[0].ink);
  EXPECT_EQ(c.ops()[1].glyph, &agentglyph::pet_alert48);
  EXPECT_EQ(c.ops()[1].box.x, box.x + BLOT_FACE_X);
  EXPECT_EQ(c.ops()[1].box.y, box.y + BLOT_FACE_Y);
  EXPECT_FALSE(c.ops()[1].ink);
  EXPECT_EQ(c.ops()[2].glyph, &agentglyph::wait24);
  EXPECT_EQ(c.ops()[2].box.x, box.x + BLOT_MARK_AT);
  EXPECT_TRUE(c.inside(box));
  // Asleep he has no mark; waking he shows the waking face and keeps his mood's mark.
  RecordCanvas d;
  agentui::drawPet(d, box, Mood::Asleep, 1, false);
  EXPECT_EQ(d.ops().size(), 2u);
  RecordCanvas w;
  agentui::drawPet(w, box, Mood::Busy, 2, true);
  ASSERT_EQ(w.ops().size(), 3u);
  EXPECT_EQ(w.ops()[1].glyph, &agentglyph::pet_waking48);
  EXPECT_EQ(w.ops()[2].glyph, &agentglyph::work24);
}

TEST(Pet, ATouchNeverHidesAWaitOrAFailure) {
  PetTouch t;
  t.thanks = true;
  t.waking = true;
  EXPECT_EQ(petMood(Mood::Busy, t), Mood::Happy);
  EXPECT_EQ(petMood(Mood::Asleep, t), Mood::Happy);
  EXPECT_EQ(petMood(Mood::Alert, t), Mood::Alert);
  EXPECT_EQ(petMood(Mood::Sad, t), Mood::Sad);
  EXPECT_TRUE(petWaking(Mood::Asleep, t));
  EXPECT_TRUE(petWaking(Mood::Busy, t));
  EXPECT_FALSE(petWaking(Mood::Alert, t));
  EXPECT_FALSE(petWaking(Mood::Sad, t));
  const PetTouch none;
  EXPECT_EQ(petMood(Mood::Busy, none), Mood::Busy);
  EXPECT_FALSE(petWaking(Mood::Asleep, none));
}

TEST(Pet, HisTouchesAndAgeAskForNoPaint) {
  const auto home = scenes::makeHomeScene("home-working");
  ASSERT_TRUE(home);
  RecordCanvas c;
  HomeView v;
  scenes::drawHomeScene(*home, c, &v);
  ASSERT_TRUE(v.blot);
  const uint32_t urgent = urgentHash(v);
  const uint32_t all = allHash(v);
  HomeLayout l;
  layoutHome(scenes::X4PRO_AREA, v, l);
  const PetTouch touches[] = {
      {1, false, false}, {3, false, false}, {2, true, false}, {2, false, true}, {3, true, true}};
  for (const PetTouch& t : touches) {
    v.pet = t;
    EXPECT_EQ(urgentHash(v), urgent);
    EXPECT_EQ(allHash(v), all);
  }
  // They do change what the next paint shows.
  RecordCanvas drawn;
  v.pet = PetTouch{3, true, false};
  drawHome(drawn, l, v);
  EXPECT_TRUE(drew(drawn, agentglyph::pet_body3_96));
  EXPECT_TRUE(drew(drawn, agentglyph::pet_waking48));

  const auto deck = scenes::makeDeckScene("deck-blot");
  ASSERT_TRUE(deck);
  RecordCanvas dc;
  DeckView dv;
  DeckLayout dl;
  scenes::drawDeckScene(*deck, dc, &dv, &dl);
  ASSERT_TRUE(deckShowsPet(dv));
  const uint32_t durgent = urgentHash(dv);
  const uint32_t dall = allHash(dv);
  const uint32_t ddesk = deskHash(dv);
  for (const PetTouch& t : touches) {
    dv.pet = t;
    EXPECT_EQ(urgentHash(dv), durgent);
    EXPECT_EQ(allHash(dv), dall);
    EXPECT_EQ(deskHash(dv), ddesk);
  }
  RecordCanvas thanked;
  dv.pet = PetTouch{2, false, true};
  drawDeck(thanked, dl, dv);
  EXPECT_TRUE(drew(thanked, agentglyph::pet_happy48));
}

TEST(Pet, HeSleepsOnTheQuietDeck) {
  const auto plain = scenes::makeDeckScene("deck-empty");
  const auto fun = scenes::makeDeckScene("deck-blot");
  RecordCanvas a, b;
  DeckView va, vb;
  scenes::drawDeckScene(*plain, a, &va);
  scenes::drawDeckScene(*fun, b, &vb);
  EXPECT_FALSE(deckShowsPet(va));
  EXPECT_TRUE(deckShowsPet(vb));
  EXPECT_TRUE(drew(a, agentglyph::monitor_ok48));
  EXPECT_FALSE(drew(a, agentglyph::pet_body2_96));
  EXPECT_TRUE(drew(b, agentglyph::pet_body2_96));
  EXPECT_TRUE(drew(b, agentglyph::pet_asleep48));
  EXPECT_FALSE(drew(b, agentglyph::monitor_ok48));
  EXPECT_TRUE(b.inside(scenes::X4PRO_AREA));
}

TEST(Pet, ADayWithAFinishedTurnAgesHim) {
  DayLedger l;
  EXPECT_FALSE(ledgerDayCounts(l));  // no day yet
  ledgerRoll(l, scenes::colophonAt(9, 0, 1), scenes::COLOPHON_TZ_MIN);
  EXPECT_FALSE(ledgerDayCounts(l));  // a day, nothing finished
  Model m;
  put(m, 1, AL_SESS_STATE_DONE, scenes::colophonAt(10, 0, 1));
  ledgerScan(l, m, scenes::colophonAt(11, 0, 1), scenes::COLOPHON_TZ_MIN);
  EXPECT_TRUE(ledgerDayCounts(l));
  // The next day starts empty: it counts only once a turn finishes in it.
  ledgerRoll(l, scenes::colophonAt(9, 0), scenes::COLOPHON_TZ_MIN);
  EXPECT_FALSE(ledgerDayCounts(l));
  Model f;
  put(f, 2, AL_SESS_STATE_ERROR, scenes::colophonAt(10, 0));
  ledgerScan(l, f, scenes::colophonAt(11, 0), scenes::COLOPHON_TZ_MIN);
  EXPECT_TRUE(ledgerDayCounts(l));  // a failed turn finished too
}

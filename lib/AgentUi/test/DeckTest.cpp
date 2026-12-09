#include <AgentUi/Deck.h>
#include <AgentUi/Tokens.h>
#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "DeckScenes.h"
#include "RecordCanvas.h"
#include "Scenes.h"

using namespace agentui;
using agentlink::Model;
using scenes::NOW;

namespace {

// A model with `n` sessions, the first waiting on a request when `request`.
void fill(Model& m, const int n, const bool request = false) {
  for (int i = 0; i < n; ++i) {
    auto& s = scenes::addSession(m, 1 + i, ("p" + std::to_string(i)).c_str(),
                                 i == 0 && request ? AL_SESS_STATE_INPUT : AL_SESS_STATE_WORK, 60 * (i + 1));
    s.ctx = static_cast<uint8_t>(5 * i);
  }
  if (request && n > 0) {
    auto& a = scenes::addRequest(m, 500, 1, AL_ATT_KIND_APPROVAL);
    snprintf(a.title, sizeof(a.title), "Run shell command");
    snprintf(a.text, sizeof(a.text), "make test");
  }
}

DeckInputs liveInputs(const agentlink::Usage* usage = nullptr) {
  DeckInputs in;
  in.linked = true;
  in.linkMark = LinkMark::Usb;
  in.host = "<pc>";
  in.nowUnix = NOW;
  in.nowMs = scenes::NOW_MS;
  in.usage = usage;
  in.searching = "Waiting for the PC";
  in.windowLabel[0] = "5h";
  in.windowLabel[1] = "wk";
  return in;
}

std::vector<Box> tappable(const DeckLayout& l) {
  std::vector<Box> out{l.rail.back, l.rail.marks[DECK_RAIL_LEGEND]};
  if (!l.tappable) return out;
  if (!l.hero.empty()) out.push_back(l.hero);
  for (int i = 0; i < l.spineCount; ++i) out.push_back(l.spines[i]);
  out.push_back(l.dock);
  return out;
}

}  // namespace

TEST(Deck, GeometryAddsUp) {
  EXPECT_EQ(RAIL_H + GAP + HERO_H + GAP + DECK_SPINES * SPINE_H + STRIP_H + DOCK_H, 788);
  EXPECT_EQ(RAIL_H + GAP + HERO_TALL_H + GAP + DECK_SPINES_TALL * SPINE_H + STRIP_H + DOCK_H, 788);
  EXPECT_EQ(HERO_HEAD_H + HERO_META_H + 2 * W_RULE + 172, HERO_H);
  EXPECT_EQ(HERO_HEAD_H + HERO_META_H + 2 * W_RULE + 316, HERO_TALL_H);
}

TEST(Deck, Pages) {
  EXPECT_EQ(deckPages(0), 1);
  EXPECT_EQ(deckPages(1), 1);
  EXPECT_EQ(deckPages(4), 1);
  EXPECT_EQ(deckPages(5), 1);
  EXPECT_EQ(deckPages(6), 1);
  EXPECT_EQ(deckPages(7), 2);
  EXPECT_EQ(deckPages(12), 3);
}

TEST(Deck, BoxesInsideAndTappableBoxesLargeAndApart) {
  const Box area = scenes::X4PRO_AREA;
  for (const int n : {0, 1, 4, 5, 6, 12}) {
    for (int page = 0; page < deckPages(n); ++page) {
      Model m;
      fill(m, n, true);
      DeckInputs in = liveInputs();
      in.page = page;
      DeckView v;
      buildDeckView(&m, in, v);
      EXPECT_EQ(v.sessionCount, n);
      EXPECT_EQ(v.tall, n <= DECK_TALL_MAX);
      EXPECT_EQ(v.page, page);
      DeckLayout l;
      layoutDeck(area, v, l);
      const std::string what = std::to_string(n) + " sessions, page " + std::to_string(page);
      for (const Box& b : {l.rail.rail, l.strip, l.dock, l.dockRows[0], l.dockRows[1], l.empty}) {
        EXPECT_TRUE(area.encloses(b)) << what;
      }
      if (n > 0) {
        EXPECT_TRUE(area.encloses(l.hero)) << what;
        for (const Box& b : {l.heroHead, l.heroBody, l.heroMeta}) EXPECT_TRUE(l.hero.encloses(b)) << what;
        EXPECT_EQ(l.heroBody.h, v.tall ? 316 : 172) << what;
      }
      const int per = deckSpinesPerPage(n);
      const int expect = n <= 1 ? 0 : std::min(per, n - 1 - page * per);
      EXPECT_EQ(l.spineCount, expect) << what;
      for (int i = 0; i < l.spineCount; ++i) {
        EXPECT_TRUE(area.encloses(l.spines[i])) << what;
        EXPECT_FALSE(l.spines[i].overlaps(l.strip)) << what;
      }
      const std::vector<Box> taps = tappable(l);
      for (size_t i = 0; i < taps.size(); ++i) {
        EXPECT_GE(std::min(taps[i].w, taps[i].h), TOUCH_MIN) << what << " box " << i;
        EXPECT_TRUE(area.encloses(taps[i])) << what;
        for (size_t j = 0; j < i; ++j) EXPECT_FALSE(taps[i].overlaps(taps[j])) << what << " " << i << "/" << j;
      }
      // Everything drawn stays inside the area.
      RecordCanvas c;
      drawDeck(c, l, v);
      EXPECT_TRUE(c.inside(area)) << what;
    }
  }
}

TEST(Deck, EverySceneDrawsInsideTheArea) {
  for (const std::string& name : scenes::deckSceneNames()) {
    if (name.rfind("gauges", 0) == 0) continue;
    const auto sc = scenes::makeDeckScene(name);
    ASSERT_TRUE(sc) << name;
    RecordCanvas c;
    DeckView v;
    DeckLayout l;
    scenes::drawDeckScene(*sc, c, &v, &l);
    EXPECT_TRUE(c.inside(scenes::X4PRO_AREA)) << name;
    EXPECT_GT(c.ops().size(), 5u) << name;
  }
}

TEST(Deck, HeroIsTheSessionThatNeedsYou) {
  const auto sc = scenes::makeDeckScene("deck-request");
  DeckView v;
  buildDeckView(&sc->model, sc->in, v);
  EXPECT_EQ(v.hero.sid, 1u);
  EXPECT_EQ(v.hero.look, Look::NeedsYou);
  EXPECT_EQ(v.hero.body, HeroBody::Approval);
  EXPECT_EQ(v.hero.kind, KIND_SHELL);
  EXPECT_STREQ(v.hero.head, "Run shell command");
  EXPECT_TRUE(v.hero.hasNote);
  EXPECT_EQ(v.hero.leftS, 46u);  // 48 s window, 2 s since it came
  EXPECT_EQ(v.sessionCount, 6);
  EXPECT_FALSE(v.tall);
  EXPECT_EQ(v.spineCount, 5);
  // The other request waits too: its spine says so.
  EXPECT_EQ(v.spines[0].sid, 5u);
  EXPECT_EQ(v.spines[0].look, Look::Asks);
  EXPECT_EQ(v.spines[0].line, SpineLine::Request);
}

TEST(Deck, BodiesByState) {
  struct Case {
    const char* scene;
    HeroBody body;
  };
  for (const Case& c : {Case{"deck-question", HeroBody::Question}, Case{"deck-working", HeroBody::Working},
                        Case{"deck-done-tall", HeroBody::Done}, Case{"deck-error", HeroBody::Failed},
                        Case{"deck-job", HeroBody::Job}}) {
    const auto sc = scenes::makeDeckScene(c.scene);
    DeckView v;
    buildDeckView(&sc->model, sc->in, v);
    EXPECT_EQ(v.hero.body, c.body) << c.scene;
    EXPECT_TRUE(v.tall) << c.scene;
  }
  // The working hero's ribbon comes from the daemon's graph when it is the hero's.
  const auto w = scenes::makeDeckScene("deck-working");
  DeckView v;
  buildDeckView(&w->model, w->in, v);
  EXPECT_EQ(v.hero.ribbonCount, 12);
  EXPECT_TRUE(v.hero.ribbon[11].running);
  EXPECT_TRUE(v.hero.ribbon[3].sub);
  EXPECT_TRUE(v.hero.ribbon[7].failed);
  // Without it, the device's own last steps.
  w->graph.sid = 99;
  buildDeckView(&w->model, w->in, v);
  EXPECT_EQ(v.hero.ribbonCount, 3);
  EXPECT_EQ(v.hero.ribbon[2].kind, KIND_EDIT);
  // A running job: its elapsed time against the estimate.
  const auto j = scenes::makeDeckScene("deck-job");
  buildDeckView(&j->model, j->in, v);
  EXPECT_TRUE(v.hero.running);
  EXPECT_EQ(v.hero.jobFill, 566);
  EXPECT_EQ(v.spines[0].line, SpineLine::Exit);
  // Done: the closing question and the replies.
  const auto d = scenes::makeDeckScene("deck-done-tall");
  buildDeckView(&d->model, d->in, v);
  EXPECT_STREQ(v.hero.note, "Shall I remove the old constant too?");
  EXPECT_EQ(v.hero.pillCount, 2);
  EXPECT_EQ(v.spines[0].line, SpineLine::Turn);
}

TEST(Deck, PrivacyMetaHasNoTextLines) {
  const auto sc = scenes::makeDeckScene("deck-meta");
  DeckView v;
  buildDeckView(&sc->model, sc->in, v);
  EXPECT_STREQ(v.hero.head, "");
  EXPECT_STREQ(v.hero.note, "");
  EXPECT_STREQ(v.hero.text, "");
  EXPECT_STREQ(v.hero.branch, "");
  for (int i = 0; i < v.spineCount; ++i) EXPECT_STREQ(v.spines[i].text, "") << i;
  // What is drawn: names, ages, figures, the host. Nothing longer than a name.
  RecordCanvas c;
  DeckLayout l;
  layoutDeck(scenes::X4PRO_AREA, v, l);
  drawDeck(c, l, v);
  for (const std::string& t : c.texts()) EXPECT_LE(t.size(), 12u) << t;
}

TEST(Deck, LostKeepsTheLastContentAndOpensNothing) {
  const auto sc = scenes::makeDeckScene("deck-request");
  DeckView v;
  buildDeckView(&sc->model, sc->in, v);
  const uint32_t live = urgentHash(v);
  DeckInputs down = sc->in;
  down.linked = false;
  buildDeckView(nullptr, down, v);
  EXPECT_EQ(v.link, DeckLink::Lost);
  EXPECT_EQ(v.hero.sid, 1u);
  EXPECT_EQ(v.sessionCount, 6);
  EXPECT_EQ(v.usage[0].state, DockState::Unknown);
  EXPECT_NE(urgentHash(v), live);
  DeckLayout l;
  layoutDeck(scenes::X4PRO_AREA, v, l);
  EXPECT_FALSE(l.tappable);
  EXPECT_EQ(hitDeck(l, l.hero.x + 20, l.hero.y + 20), DeckHit::None);
  EXPECT_EQ(hitDeck(l, l.dock.x + 20, l.dock.y + 20), DeckHit::None);
  const Box& lg = l.rail.marks[DECK_RAIL_LEGEND];
  EXPECT_EQ(hitDeck(l, lg.x + 4, lg.y + 4), DeckHit::Legend);
  EXPECT_EQ(hitDeck(l, l.rail.back.x + 4, l.rail.back.y + 4), DeckHit::Back);
  // The content stays readable (the hero's name and the spines' text are drawn) and only a band
  // along the rail is hatched: a lost link costs a small change, not a hatched screen (audit P1-4).
  RecordCanvas c;
  drawDeck(c, l, v);
  int hatched = 0;
  bool name = false;
  for (const auto& op : c.ops()) {
    if (op.kind == RecordCanvas::Kind::Hatch) hatched += op.box.w * op.box.h;
    name |= op.kind == RecordCanvas::Kind::Text && op.text.find(v.spines[0].name) != std::string::npos;
  }
  EXPECT_TRUE(name);
  EXPECT_LE(hatched, l.rail.rail.w * DECK_LOST_BAND_H);
  // Never linked: the same, without content.
  DeckView never;
  buildDeckView(nullptr, down, never);
  EXPECT_EQ(never.link, DeckLink::Never);
}

TEST(Deck, HitsOpenWhatTheyShow) {
  const auto sc = scenes::makeDeckScene("deck-request");
  DeckView v;
  buildDeckView(&sc->model, sc->in, v);
  DeckLayout l;
  layoutDeck(scenes::X4PRO_AREA, v, l);
  EXPECT_EQ(hitDeck(l, l.hero.x + 100, l.hero.y + 100), DeckHit::Hero);
  int spine = -1;
  EXPECT_EQ(hitDeck(l, l.spines[2].x + 100, l.spines[2].y + 10, &spine), DeckHit::Spine);
  EXPECT_EQ(spine, 2);
  EXPECT_EQ(hitDeck(l, l.dock.x + 100, l.dock.y + 40), DeckHit::Dock);
  EXPECT_EQ(hitDeck(l, l.strip.x + 100, l.strip.y + 4), DeckHit::None);
}

TEST(Deck, UrgentHashChangesOnlyForWhatIsUrgent) {
  const agentlink::Usage usage = scenes::freshUsage();
  Model m;
  fill(m, 3);
  DeckInputs in = liveInputs(&usage);
  DeckView v;
  buildDeckView(&m, in, v);
  const uint32_t base = urgentHash(v);
  const uint32_t baseAll = allHash(v);

  // Rides along: an age, a context figure, usage, a summary, a state that keeps the hero.
  in.nowUnix = NOW + 600;
  buildDeckView(&m, in, v);
  EXPECT_EQ(urgentHash(v), base);
  EXPECT_NE(allHash(v), baseAll);
  m.sessionFor(2, false, 0)->ctx = 77;
  agentlink::Usage more = usage;
  more.h5 = 80;
  in.usage = &more;
  snprintf(m.sessionFor(3, false, 0)->sum, 20, "something else");
  buildDeckView(&m, in, v);
  EXPECT_EQ(urgentHash(v), base);
  // Paging is not urgent either.
  in.page = 1;
  buildDeckView(&m, in, v);
  EXPECT_EQ(urgentHash(v), base);
  in.page = 0;

  // A new request: urgent (and a new hero).
  auto& a = scenes::addRequest(m, 900, 3, AL_ATT_KIND_APPROVAL);
  snprintf(a.title, sizeof(a.title), "Edit");
  buildDeckView(&m, in, v);
  const uint32_t withRequest = urgentHash(v);
  EXPECT_NE(withRequest, base);
  EXPECT_EQ(v.hero.sid, 3u);
  // A second request on the same hero's sibling: urgent, the hero stays the first.
  scenes::addRequest(m, 901, 2, AL_ATT_KIND_APPROVAL);
  buildDeckView(&m, in, v);
  EXPECT_NE(urgentHash(v), withRequest);
  // Cleared: back to where it was.
  m.clearAttention(900);
  m.clearAttention(901);
  buildDeckView(&m, in, v);
  EXPECT_EQ(urgentHash(v), base);

  // A session added, then removed.
  scenes::addSession(m, 40, "new", AL_SESS_STATE_IDLE, 10);
  buildDeckView(&m, in, v);
  EXPECT_NE(urgentHash(v), base);
  m.removeSession(40);
  buildDeckView(&m, in, v);
  EXPECT_EQ(urgentHash(v), base);

  // A new hero without a request: one that fails outranks the working ones.
  m.sessionFor(2, false, 0)->state = AL_SESS_STATE_ERROR;
  buildDeckView(&m, in, v);
  EXPECT_EQ(v.hero.sid, 2u);
  EXPECT_NE(urgentHash(v), base);

  // An ended session leaves the set.
  m.sessionFor(2, false, 0)->state = AL_SESS_STATE_ENDED;
  buildDeckView(&m, in, v);
  EXPECT_EQ(v.sessionCount, 2);
  EXPECT_NE(urgentHash(v), base);
}

// ---- The dock's trust rule.

TEST(Deck, DeskHashMovesInStepsNotWithTheClock) {
  // Audit P1-2: Desk mode repaints for what changed, at most every 5 minutes, not for every minute.
  const agentlink::Usage usage = scenes::freshUsage();
  Model m;
  fill(m, 3, true);
  DeckInputs in = liveInputs();  // the usage's pace moves in 5% steps, which a minute may cross
  DeckView v;
  buildDeckView(&m, in, v);
  const uint32_t base = deskHash(v);
  // A minute on: ages "1m" to "2m", the window's seconds, the reset time: all drawn, none hashed.
  in.nowUnix = NOW + 60;
  in.nowMs = scenes::NOW_MS + 60000;
  in.battery = 2;
  const uint32_t all = allHash(v);
  buildDeckView(&m, in, v);
  EXPECT_NE(allHash(v), all);
  EXPECT_EQ(deskHash(v), base);
  // Past the next 5-minute step of the youngest age: hashed.
  in.nowUnix = NOW + 5 * 60;
  buildDeckView(&m, in, v);
  EXPECT_NE(deskHash(v), base);
  // A state change shows at once whatever the clock.
  in.nowUnix = NOW;
  in.nowMs = scenes::NOW_MS;
  snprintf(m.sessionFor(2, false, 0)->sum, 20, "something else");
  buildDeckView(&m, in, v);
  EXPECT_NE(deskHash(v), base);
  // An hour of minutes, ages over an hour: at most 12 cosmetic changes.
  Model old;
  fill(old, 3);
  for (uint32_t sid = 1; sid <= 3; ++sid) old.sessionFor(sid, false, 0)->tst = NOW - 7200;
  in.usage = &usage;
  int changes = 0;
  uint32_t last = 0;
  for (int minute = 0; minute < 60; ++minute) {
    in.nowUnix = NOW + 60 * minute;
    in.nowMs = scenes::NOW_MS + 60000u * minute;
    buildDeckView(&old, in, v);
    const uint32_t h = deskHash(v);
    if (minute > 0 && h != last) ++changes;
    last = h;
  }
  EXPECT_LE(changes, 12);
}

TEST(Dock, FreshReadingShowsTheFigureThePaceAndTheReset) {
  const agentlink::Usage u = scenes::freshUsage();
  const UsageRow r = usageRow(u, UsageWindow::FiveHour, NOW);
  EXPECT_EQ(r.state, DockState::Resets);
  EXPECT_EQ(r.pct, 42);
  EXPECT_EQ(r.fill, 420);
  EXPECT_EQ(r.toReset, 2u * 3600 + 600);
  // 2h10 of 5h left: 2h50 passed, 567 per mille.
  EXPECT_EQ(r.pace, 567);
  const UsageRow w = usageRow(u, UsageWindow::Week, NOW);
  EXPECT_EQ(w.state, DockState::Resets);
  EXPECT_EQ(w.pct, 18);
  EXPECT_EQ(w.pace, 1000 - static_cast<int>((3ull * 86400 + 5 * 3600) * 1000 / WINDOW_WEEK_S));
}

TEST(Dock, StaleReadingIsUnknown) {
  agentlink::Usage u = scenes::freshUsage();
  u.at = NOW - USAGE_STALE_S;
  EXPECT_EQ(usageRow(u, UsageWindow::FiveHour, NOW).state, DockState::Unknown);
  u.at = NOW - USAGE_STALE_S + 1;
  EXPECT_EQ(usageRow(u, UsageWindow::FiveHour, NOW).state, DockState::Resets);
}

TEST(Dock, ResetPassedIsUnknown) {
  agentlink::Usage u = scenes::freshUsage();
  u.at = u.h5r - 600;  // a reading fresh at the reset
  EXPECT_EQ(usageRow(u, UsageWindow::FiveHour, u.h5r).state, DockState::Unknown);
  EXPECT_EQ(usageRow(u, UsageWindow::FiveHour, u.h5r - 1).state, DockState::Resets);
}

TEST(Dock, ClockUnsetIsUnknown) {
  const agentlink::Usage u = scenes::freshUsage();
  const UsageRow r = usageRow(u, UsageWindow::FiveHour, 0);
  EXPECT_EQ(r.state, DockState::Unknown);
  EXPECT_EQ(r.fill, -1);
}

TEST(Dock, RunOutShowsTheWarningAndItsTime) {
  agentlink::Usage u = scenes::freshUsage();
  u.has |= agentlink::USAGE_H5O;
  u.h5o = NOW + 3600;
  const UsageRow r = usageRow(u, UsageWindow::FiveHour, NOW);
  EXPECT_EQ(r.state, DockState::RunsOut);
  EXPECT_EQ(r.toRunOut, 3600u);
  EXPECT_EQ(r.toReset, 2u * 3600 + 600);
  // A run-out after the reset is no warning.
  u.h5o = u.h5r + 60;
  EXPECT_EQ(usageRow(u, UsageWindow::FiveHour, NOW).state, DockState::Resets);
  // The other window is untouched.
  EXPECT_EQ(usageRow(u, UsageWindow::Week, NOW).state, DockState::Resets);
}

TEST(Dock, NeverReceivedIsAnEmptyDock) {
  const agentlink::Usage none;
  EXPECT_EQ(usageRow(none, UsageWindow::FiveHour, NOW).state, DockState::None);
  EXPECT_EQ(usageRow(none, UsageWindow::Week, 0).state, DockState::None);
  // A window absent from the last reading is unknown, never zero.
  agentlink::Usage half = scenes::freshUsage();
  half.has = agentlink::USAGE_H5 | agentlink::USAGE_H5R;
  EXPECT_EQ(usageRow(half, UsageWindow::Week, NOW).state, DockState::Unknown);
  // In the view: no usage at all draws both tracks empty and the plug, and the dock opens nothing
  // (audit P1-1: the band never vanishes, and Gauges would be blank).
  Model m;
  fill(m, 2);
  DeckView v;
  buildDeckView(&m, liveInputs(&none), v);
  DeckLayout l;
  layoutDeck(scenes::X4PRO_AREA, v, l);
  RecordCanvas c;
  drawDeck(c, l, v);
  bool plug = false;
  int labels = 0;
  for (const auto& op : c.ops()) {
    plug |= op.kind == RecordCanvas::Kind::Glyph && op.glyph == &agentglyph::plug20 && op.box.overlaps(l.dock);
    labels += op.kind == RecordCanvas::Kind::Text && op.box.overlaps(l.dock);
  }
  EXPECT_TRUE(plug);
  EXPECT_EQ(labels, 2);  // "5h" and "wk", no figures
  EXPECT_FALSE(l.dockLive);
  EXPECT_EQ(hitDeck(l, l.dock.x + 40, l.dock.y + 20), DeckHit::None);
  // With a reading it opens Gauges.
  const agentlink::Usage fresh = scenes::freshUsage();
  buildDeckView(&m, liveInputs(&fresh), v);
  layoutDeck(scenes::X4PRO_AREA, v, l);
  EXPECT_EQ(hitDeck(l, l.dock.x + 40, l.dock.y + 20), DeckHit::Dock);
}

// Desk mode (PLAN 7.11): the pin shows only while a USB host is there; a tap on it is its own hit.
TEST(Deck, DeskPinOnlyOnAUsbHost) {
  auto sc = scenes::makeDeckScene("deck-desk");
  DeckView v;
  buildDeckView(&sc->model, sc->in, v);
  DeckLayout l;
  layoutDeck(scenes::X4PRO_AREA, v, l);
  ASSERT_TRUE(l.pin);
  const Box& pin = l.rail.marks[DECK_RAIL_PIN];
  EXPECT_GE(pin.w, TOUCH_MIN);
  EXPECT_EQ(hitDeck(l, pin.x + pin.w / 2, pin.y + pin.h / 2), DeckHit::Pin);
  RecordCanvas c;
  drawDeck(c, l, v);
  bool on = false;
  for (const auto& op : c.ops()) on = on || op.glyph == &agentglyph::pin_on28;
  EXPECT_TRUE(on);
  // The pin's state is cosmetic, not urgent: the activity repaints it on the tap itself.
  DeckView off;
  sc->in.desk = DeskPin::Off;
  buildDeckView(&sc->model, sc->in, off);
  EXPECT_EQ(urgentHash(v), urgentHash(off));
  EXPECT_NE(allHash(v), allHash(off));
  // Off the cable: no pin, and its slot takes no tap.
  DeckView none;
  sc->in.desk = DeskPin::None;
  buildDeckView(&sc->model, sc->in, none);
  layoutDeck(scenes::X4PRO_AREA, none, l);
  EXPECT_FALSE(l.pin);
  EXPECT_EQ(hitDeck(l, pin.x + pin.w / 2, pin.y + pin.h / 2), DeckHit::None);
}

// Audit P1-21: the hero's options and replies are words, not framed pills that look like buttons.
TEST(Deck, HeroOptionsAreNotFramed) {
  for (const char* name : {"deck-question", "deck-done-tall"}) {
    const auto sc = scenes::makeDeckScene(name);
    RecordCanvas c;
    DeckView v;
    DeckLayout l;
    scenes::drawDeckScene(*sc, c, &v, &l);
    ASSERT_GT(v.hero.pillCount, 0) << name;
    for (int i = 0; i < v.hero.pillCount; ++i) {
      for (const auto& op : c.ops()) {
        if (op.kind != RecordCanvas::Kind::Text || op.text.empty()) continue;
        if (std::string(v.hero.pills[i]).rfind(op.text.substr(0, 3), 0) != 0) continue;
        for (const auto& f : c.ops()) {
          EXPECT_FALSE(f.kind == RecordCanvas::Kind::RoundFrame && f.box.encloses(op.box) && f.box.h <= 40)
              << name << ": \"" << op.text << "\" is framed";
        }
      }
    }
  }
}

// The user test (H12): a request that left the reader for the PC is marked as the PC's, and the
// hero's first content after it showed empty repaints once.
TEST(DeckUserTest, ARequestLeftForThePcIsMarked) {
  Model m;
  fill(m, 2);
  agentlink::Session* s = m.sessionFor(1, false, 0);
  ASSERT_NE(s, nullptr);
  s->state = AL_SESS_STATE_INPUT;  // waits, with no request held here
  s->pcWhy = AL_CLEAR_WHY_EXPIRED;
  DeckInputs in = liveInputs();
  in.onPc = "Answer on PC";
  DeckView v;
  buildDeckView(&m, in, v);
  ASSERT_TRUE(v.hasHero);
  EXPECT_EQ(v.hero.sid, 1u);
  EXPECT_TRUE(v.hero.onPc);
  EXPECT_EQ(v.hero.pcWhy, AL_CLEAR_WHY_EXPIRED);
  RecordCanvas c;
  DeckLayout l;
  layoutDeck(scenes::X4PRO_AREA, v, l);
  drawDeck(c, l, v);
  EXPECT_TRUE(c.inside(scenes::X4PRO_AREA));
}

TEST(DeckUserTest, TheHerosFirstContentIsUrgentOnce) {
  Model m;
  fill(m, 2);
  DeckView v;
  buildDeckView(&m, liveInputs(), v);
  const uint32_t before = urgentHash(v);
  v.heroFilled = v.hero.sid;  // the activity's latch: the hero showed content
  EXPECT_NE(urgentHash(v), before);
}

#include <AgentLink/Repaint.h>
#include <AgentUi/Home.h>
#include <AgentUi/Tokens.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <string>
#include <vector>

#include "HomeScenes.h"
#include "RecordCanvas.h"
#include "Scenes.h"

using namespace agentui;
using agentlink::Model;
using scenes::NOW;

namespace {

HomeShelf shelfOf(const int books) {
  HomeShelf shelf;
  for (int i = 0; i < books && i < 1 + HOME_RECENTS; ++i) {
    snprintf(shelf.books[i].title, sizeof(shelf.books[i].title), "Book %d", i);
    snprintf(shelf.books[i].author, sizeof(shelf.books[i].author), "Author %d", i);
    shelf.books[i].progress = static_cast<int8_t>(10 * i);
    ++shelf.count;
  }
  shelf.cover = books > 0;
  return shelf;
}

HomeInputs liveInputs(const HomeShelf* shelf, const agentlink::Usage* usage = nullptr) {
  HomeInputs in;
  in.deck.linked = true;
  in.deck.linkMark = LinkMark::Usb;
  in.deck.host = "<pc>";
  in.deck.nowUnix = NOW;
  in.deck.nowMs = scenes::NOW_MS;
  in.deck.usage = usage;
  in.deck.blot = true;
  in.deck.searching = "Waiting for the PC";
  in.deck.windowLabel[0] = "5h";
  in.deck.windowLabel[1] = "wk";
  in.shelf = shelf;
  in.dock[0] = HomeDock::Library;
  in.dock[1] = HomeDock::Files;
  in.dock[2] = HomeDock::Transfer;
  in.dock[3] = HomeDock::Settings;
  in.dockCount = 4;
  in.noBook = "No open book";
  return in;
}

void request(Model& m, const uint32_t rid, const uint32_t sid) {
  auto& a = scenes::addRequest(m, rid, sid, AL_ATT_KIND_APPROVAL);
  snprintf(a.title, sizeof(a.title), "Run shell command");
  snprintf(a.text, sizeof(a.text), "make test");
}

// Everything a tap can land on. The hero lies inside the agents' card and wins there, so the card's
// own zone is its head.
std::vector<Box> tappable(const HomeLayout& l) {
  std::vector<Box> out{l.heroOpens ? l.head : l.agents, l.current};
  if (l.heroOpens) out.push_back(l.hero);
  for (int i = 0; i < l.recentCount; ++i) out.push_back(l.recents[i]);
  for (int i = 0; i < l.dockCount; ++i) out.push_back(l.dockCells[i]);
  return out;
}

}  // namespace

TEST(Home, GeometryAddsUp) {
  EXPECT_EQ(RAIL_H + HOME_GAP + HOME_AGENTS_H + HOME_GAP + HOME_BOOK_H + HOME_GAP + HOME_DOCK_H, 788);
  EXPECT_EQ(HOME_AGENTS_H - HOME_AGENTS_FOLDED_H, HERO_HEAD_H + HOME_HERO_BODY_H);
  // Folded, the room goes to the books read before, whole rows of them.
  EXPECT_GE(HOME_AGENTS_H - HOME_AGENTS_FOLDED_H, HOME_RECENTS * HOME_RECENT_H);
  EXPECT_GE(HOME_HEAD_H, BLOT);
  // A dock mark is 7 mm or more on its short side (8.5 px a mm on the X4 Pro).
  EXPECT_GE(HOME_DOCK_H - GAP, 60);
}

TEST(Home, BoxesInsideAndTappableBoxesLargeAndApart) {
  const Box area = scenes::X4PRO_AREA;
  for (const int sessions : {0, 1, 6}) {
    for (const int books : {0, 1, 4}) {
      for (const int dock : {4, 5}) {
        Model m;
        for (int i = 0; i < sessions; ++i) {
          scenes::addSession(m, 1 + i, ("p" + std::to_string(i)).c_str(),
                             i == 0 ? AL_SESS_STATE_INPUT : AL_SESS_STATE_WORK, 60 * (i + 1));
        }
        if (sessions > 0) request(m, 500, 1);
        const HomeShelf shelf = shelfOf(books);
        HomeInputs in = liveInputs(&shelf);
        in.dockCount = static_cast<uint8_t>(dock);
        HomeView v;
        buildHomeView(&m, in, v);
        HomeLayout l;
        layoutHome(area, v, l);
        const std::string what =
            std::to_string(sessions) + " sessions, " + std::to_string(books) + " books, dock " + std::to_string(dock);
        EXPECT_EQ(l.folded, sessions == 0) << what;
        EXPECT_EQ(l.agents.h, sessions == 0 ? HOME_AGENTS_FOLDED_H : HOME_AGENTS_H) << what;
        EXPECT_EQ(l.recentCount, sessions == 0 ? std::max(0, books - 1) : 0) << what;
        EXPECT_EQ(l.dockCount, dock) << what;
        for (const Box& b : {l.rail.rail, l.agents, l.book, l.dock}) EXPECT_TRUE(area.encloses(b)) << what;
        for (const Box& b : {l.head, l.blot, l.status, l.open, l.usage[0], l.usage[1]}) {
          EXPECT_TRUE(l.agents.encloses(b)) << what;
        }
        EXPECT_FALSE(l.blot.overlaps(l.status)) << what;
        EXPECT_FALSE(l.status.overlaps(l.open)) << what;
        EXPECT_FALSE(l.usage[0].overlaps(l.usage[1])) << what;
        EXPECT_FALSE(l.usage[0].overlaps(l.status)) << what;
        for (const Box& b : {l.current, l.cover, l.title, l.progress}) EXPECT_TRUE(l.book.encloses(b)) << what;
        EXPECT_FALSE(l.cover.overlaps(l.title)) << what;
        EXPECT_FALSE(l.title.overlaps(l.progress)) << what;
        EXPECT_EQ(l.cover.w, HOME_COVER_W) << what;
        EXPECT_EQ(l.cover.h, HOME_COVER_H) << what;
        if (sessions > 0) {
          EXPECT_TRUE(l.agents.encloses(l.hero)) << what;
          EXPECT_FALSE(l.hero.overlaps(l.head)) << what;
          EXPECT_TRUE(l.hero.encloses(l.heroHead)) << what;
          EXPECT_TRUE(l.hero.encloses(l.heroBody)) << what;
          EXPECT_GE(l.heroBody.h, 170) << what;  // the Deck's short body, whole
        }
        const std::vector<Box> taps = tappable(l);
        for (size_t i = 0; i < taps.size(); ++i) {
          // 60 px is 7 mm on this panel.
          EXPECT_GE(std::min(taps[i].w, taps[i].h), 60) << what << " box " << i;
          EXPECT_TRUE(area.encloses(taps[i])) << what;
          for (size_t j = 0; j < i; ++j) EXPECT_FALSE(taps[i].overlaps(taps[j])) << what << " " << i << "/" << j;
        }
        RecordCanvas c;
        drawHome(c, l, v);
        EXPECT_TRUE(c.inside(area)) << what;
      }
    }
  }
}

TEST(Home, EverySceneDrawsInsideItsCards) {
  for (const std::string& name : scenes::homeSceneNames()) {
    const auto sc = scenes::makeHomeScene(name);
    ASSERT_TRUE(sc) << name;
    RecordCanvas c;
    HomeView v;
    HomeLayout l;
    scenes::drawHomeScene(*sc, c, &v, &l);
    EXPECT_TRUE(c.inside(scenes::X4PRO_AREA)) << name;
    // Text stays inside the rail, a card or the dock.
    for (const RecordCanvas::Op& op : c.ops()) {
      if (op.kind != RecordCanvas::Kind::Text) continue;
      EXPECT_TRUE(l.rail.rail.encloses(op.box) || l.agents.encloses(op.box) || l.book.encloses(op.box))
          << name << ": " << op.text;
    }
  }
}

TEST(Home, NothingLargeIsFilled) {
  // Panel life: no black area larger than a state mark's disc; the heaviest things are frames.
  for (const std::string& name : scenes::homeSceneNames()) {
    const auto sc = scenes::makeHomeScene(name);
    ASSERT_TRUE(sc) << name;
    RecordCanvas c;
    HomeLayout l;
    scenes::drawHomeScene(*sc, c, nullptr, &l);
    for (const RecordCanvas::Op& op : c.ops()) {
      if (!op.ink) continue;
      if (op.kind != RecordCanvas::Kind::Fill && op.kind != RecordCanvas::Kind::RoundFill) continue;
      if (l.cover.encloses(op.box)) continue;  // the scene's stand-in for the book's own cover
      EXPECT_LE(std::min(op.box.w, op.box.h), 16) << name << ": a fill of " << op.box.w << " x " << op.box.h;
    }
  }
}

TEST(Home, TalliesCountByStateAndBlotShowsTheMostPressing) {
  const auto sc = scenes::makeHomeScene("home-request");
  ASSERT_TRUE(sc);
  RecordCanvas c;
  HomeView v;
  scenes::drawHomeScene(*sc, c, &v);
  // webapp (approval) and api (question) need you; firmware works; infra is done; notes failed; docs idles.
  EXPECT_EQ(v.tallies[0], 2);
  EXPECT_EQ(v.tallies[1], 1);
  EXPECT_EQ(v.tallies[2], 1);
  EXPECT_EQ(v.tallies[3], 1);
  EXPECT_EQ(v.mood, Mood::Alert);
  EXPECT_TRUE(v.hasHero);
  EXPECT_TRUE(v.heroWaits);
  EXPECT_STREQ(v.hero.name, "webapp");
  EXPECT_EQ(v.waitCount, 2);
}

TEST(Home, FoldsWithoutAgentsAndShowsTheBooksReadBefore) {
  const HomeShelf shelf = shelfOf(4);
  Model m;
  HomeInputs in = liveInputs(&shelf);
  HomeView v;
  buildHomeView(&m, in, v);
  EXPECT_EQ(v.link, HomeLink::Live);
  EXPECT_FALSE(v.hasHero);
  EXPECT_EQ(v.mood, Mood::Asleep);
  HomeLayout l;
  layoutHome(scenes::X4PRO_AREA, v, l);
  EXPECT_TRUE(l.folded);
  EXPECT_TRUE(l.hero.empty());
  EXPECT_EQ(l.recentCount, 3);
  // An ended session is not an agent to show.
  scenes::addSession(m, 9, "old", AL_SESS_STATE_ENDED, 60);
  buildHomeView(&m, in, v);
  EXPECT_FALSE(v.hasHero);
  // One agent: the card opens, the recents make room.
  scenes::addSession(m, 1, "webapp", AL_SESS_STATE_WORK, 60);
  buildHomeView(&m, in, v);
  layoutHome(scenes::X4PRO_AREA, v, l);
  EXPECT_FALSE(l.folded);
  EXPECT_EQ(l.recentCount, 0);
  EXPECT_EQ(v.tallies[1], 1);
}

TEST(Home, LinkStates) {
  const HomeShelf shelf = shelfOf(1);
  HomeInputs in = liveInputs(&shelf);
  HomeView v;
  // Never linked.
  in.deck.linked = false;
  buildHomeView(nullptr, in, v);
  EXPECT_EQ(v.link, HomeLink::Never);
  EXPECT_FALSE(v.hasHero);
  // Bluetooth off, no cable.
  in.radioOff = true;
  buildHomeView(nullptr, in, v);
  EXPECT_EQ(v.link, HomeLink::Off);
  EXPECT_EQ(v.shelf.count, 1);  // the books do not depend on the link
  // Live with an agent, then the link goes: the agent stays, lost; usage is no longer trusted.
  in.radioOff = false;
  in.deck.linked = true;
  const agentlink::Usage usage = scenes::freshUsage();
  in.deck.usage = &usage;
  Model m;
  scenes::addSession(m, 1, "webapp", AL_SESS_STATE_INPUT, 60);
  request(m, 500, 1);
  buildHomeView(&m, in, v);
  EXPECT_EQ(v.link, HomeLink::Live);
  EXPECT_EQ(v.usage[0].state, DockState::Resets);
  in.deck.linked = false;
  buildHomeView(nullptr, in, v);
  EXPECT_EQ(v.link, HomeLink::Lost);
  EXPECT_TRUE(v.hasHero);
  EXPECT_STREQ(v.hero.name, "webapp");
  EXPECT_EQ(v.usage[0].state, DockState::Unknown);
  HomeLayout l;
  layoutHome(scenes::X4PRO_AREA, v, l);
  EXPECT_FALSE(l.folded);
  EXPECT_FALSE(l.heroOpens);
  // Lost: the hero's zone opens the Deck like the rest of the card.
  EXPECT_EQ(hitHome(l, l.hero.x + 20, l.hero.y + 20), HomeHit::Deck);
  // The radio switched off under it: nothing of the agents stays.
  in.radioOff = true;
  buildHomeView(nullptr, in, v);
  EXPECT_EQ(v.link, HomeLink::Off);
  EXPECT_FALSE(v.hasHero);
  // Live without agents, then down: there was nothing to lose.
  in.radioOff = false;
  in.deck.linked = true;
  Model none;
  buildHomeView(&none, in, v);
  in.deck.linked = false;
  buildHomeView(nullptr, in, v);
  EXPECT_EQ(v.link, HomeLink::Never);
}

TEST(Home, Hits) {
  const HomeShelf shelf = shelfOf(4);
  HomeInputs in = liveInputs(&shelf);
  Model m;
  scenes::addSession(m, 1, "webapp", AL_SESS_STATE_WORK, 60);
  HomeView v;
  buildHomeView(&m, in, v);
  HomeLayout l;
  layoutHome(scenes::X4PRO_AREA, v, l);
  EXPECT_EQ(hitHome(l, l.blot.x + 10, l.blot.y + 10), HomeHit::Deck);
  EXPECT_EQ(hitHome(l, l.open.x + 5, l.open.y + 5), HomeHit::Deck);
  EXPECT_EQ(hitHome(l, l.hero.x + 20, l.hero.y + 20), HomeHit::Hero);
  EXPECT_EQ(hitHome(l, l.cover.x + 5, l.cover.y + 5), HomeHit::Book);
  EXPECT_EQ(hitHome(l, l.title.x + 5, l.title.y + 5), HomeHit::Book);
  int index = -1;
  EXPECT_EQ(hitHome(l, l.dockCells[2].x + 5, l.dockCells[2].y + 5, &index), HomeHit::Dock);
  EXPECT_EQ(index, 2);
  EXPECT_EQ(hitHome(l, l.rail.rail.x + 5, l.rail.rail.y + 5), HomeHit::None);
  // Folded: the whole card is the Deck's; the recents open their books.
  Model none;
  buildHomeView(&none, in, v);
  layoutHome(scenes::X4PRO_AREA, v, l);
  EXPECT_EQ(hitHome(l, l.agents.x + l.agents.w / 2, l.agents.y + l.agents.h / 2), HomeHit::Deck);
  index = -1;
  EXPECT_EQ(hitHome(l, l.recents[1].x + 5, l.recents[1].y + 5, &index), HomeHit::Recent);
  EXPECT_EQ(index, 1);
}

TEST(Home, UrgentIsWhatNeedsYouAndWhetherAnAgentShows) {
  const HomeShelf shelf = shelfOf(1);
  HomeInputs in = liveInputs(&shelf);
  Model m;
  HomeView v;
  buildHomeView(&m, in, v);
  const uint32_t quiet = urgentHash(v);
  const uint32_t quietAll = allHash(v);

  // The link going or coming with nothing to show rides along.
  HomeView down = v;
  HomeInputs off = in;
  off.deck.linked = false;
  buildHomeView(nullptr, off, down);
  EXPECT_EQ(down.link, HomeLink::Never);
  EXPECT_EQ(urgentHash(down), quiet);
  EXPECT_NE(allHash(down), quietAll);

  // The first agent: the card opens.
  scenes::addSession(m, 1, "webapp", AL_SESS_STATE_WORK, 60);
  buildHomeView(&m, in, v);
  const uint32_t one = urgentHash(v);
  EXPECT_NE(one, quiet);

  // More agents, another state, an age, usage, the battery: not urgent.
  scenes::addSession(m, 2, "firmware", AL_SESS_STATE_WORK, 600);
  buildHomeView(&m, in, v);
  EXPECT_EQ(urgentHash(v), one);
  scenes::addSession(m, 2, "firmware", AL_SESS_STATE_DONE, 30);
  const agentlink::Usage usage = scenes::freshUsage();
  in.deck.usage = &usage;
  in.deck.nowUnix = NOW + 600;
  in.deck.battery = 1;
  buildHomeView(&m, in, v);
  EXPECT_EQ(urgentHash(v), one);
  const uint32_t all = allHash(v);

  // A request: urgent. Its hero is the session that waits.
  scenes::addSession(m, 1, "webapp", AL_SESS_STATE_INPUT, 5);
  request(m, 500, 1);
  buildHomeView(&m, in, v);
  const uint32_t waits = urgentHash(v);
  EXPECT_NE(waits, one);
  EXPECT_NE(allHash(v), all);
  EXPECT_TRUE(v.heroWaits);

  // A second request: urgent again. Answered: back.
  scenes::addSession(m, 2, "firmware", AL_SESS_STATE_INPUT, 3);
  request(m, 501, 2);
  buildHomeView(&m, in, v);
  EXPECT_NE(urgentHash(v), waits);
  m.clearAttention(501);
  scenes::addSession(m, 2, "firmware", AL_SESS_STATE_WORK, 1);
  buildHomeView(&m, in, v);
  EXPECT_EQ(urgentHash(v), waits);

  // The link lost under agents that are shown: urgent (what is shown can no longer be answered).
  HomeInputs gone = in;
  gone.deck.linked = false;
  buildHomeView(nullptr, gone, v);
  EXPECT_EQ(v.link, HomeLink::Lost);
  EXPECT_NE(urgentHash(v), waits);

  // Equal views hash alike.
  HomeView a, b;
  buildHomeView(&m, in, a);
  buildHomeView(&m, in, b);
  EXPECT_EQ(urgentHash(a), urgentHash(b));
  EXPECT_EQ(allHash(a), allHash(b));
}

TEST(Home, TheGateHoldsAgentChangesToTheDecksRules) {
  // What the activity does with the hashes: a cosmetic change never repaints by itself, an urgent one
  // at most once per URGENT_REPAINT_MS.
  const HomeShelf shelf = shelfOf(1);
  HomeInputs in = liveInputs(&shelf);
  Model m;
  scenes::addSession(m, 1, "webapp", AL_SESS_STATE_WORK, 60);
  HomeView v;
  buildHomeView(&m, in, v);
  agentlink::RepaintGate gate;
  EXPECT_TRUE(gate.due(urgentHash(v), allHash(v), 1000));
  gate.show(urgentHash(v), allHash(v), 1000);
  // An hour of agents working, finishing and starting again.
  for (uint32_t t = 2000; t < 3600000; t += 60000) {
    scenes::addSession(m, 1, "webapp", (t / 60000) % 2 ? AL_SESS_STATE_DONE : AL_SESS_STATE_WORK, 10);
    in.deck.nowUnix = NOW + t / 1000;
    buildHomeView(&m, in, v);
    EXPECT_FALSE(gate.due(urgentHash(v), allHash(v), t)) << t;
  }
  // A request 1 s after a paint waits for the floor.
  gate.show(urgentHash(v), allHash(v), 4000000);
  scenes::addSession(m, 1, "webapp", AL_SESS_STATE_INPUT, 1);
  request(m, 500, 1);
  buildHomeView(&m, in, v);
  EXPECT_FALSE(gate.due(urgentHash(v), allHash(v), 4001000));
  EXPECT_TRUE(gate.due(urgentHash(v), allHash(v), 4000000 + agentlink::URGENT_REPAINT_MS));
}

TEST(Home, NoBookAndNoCover) {
  HomeInputs in = liveInputs(nullptr);
  Model m;
  HomeView v;
  buildHomeView(&m, in, v);
  EXPECT_EQ(v.shelf.count, 0);
  HomeLayout l;
  layoutHome(scenes::X4PRO_AREA, v, l);
  RecordCanvas c;
  drawHome(c, l, v);
  const std::vector<std::string> texts = c.texts();
  EXPECT_NE(std::find(texts.begin(), texts.end(), "No open book"), texts.end());
  // The empty shelf still takes the tap (the activity opens the library).
  EXPECT_EQ(hitHome(l, l.current.x + l.current.w / 2, l.current.y + l.current.h / 2), HomeHit::Book);

  // A book without a cover: the blank cover is drawn; with one, its box is left to the activity.
  HomeShelf shelf = shelfOf(1);
  shelf.cover = false;
  in.shelf = &shelf;
  buildHomeView(&m, in, v);
  layoutHome(scenes::X4PRO_AREA, v, l);
  RecordCanvas blank;
  drawHome(blank, l, v);
  shelf.cover = true;
  buildHomeView(&m, in, v);
  RecordCanvas covered;
  drawHome(covered, l, v);
  const auto inCover = [&](const RecordCanvas& rc) {
    int n = 0;
    for (const RecordCanvas::Op& op : rc.ops()) n += l.cover.encloses(op.box) ? 1 : 0;
    return n;
  };
  EXPECT_GT(inCover(blank), 0);
  EXPECT_EQ(inCover(covered), 0);
}

TEST(Home, MetaPrivacyShowsNoText) {
  const auto sc = scenes::makeHomeScene("home-request");
  ASSERT_TRUE(sc);
  sc->in.deck.privacy = AL_PRIVACY_META;
  RecordCanvas c;
  HomeView v;
  scenes::drawHomeScene(*sc, c, &v);
  EXPECT_STREQ(v.hero.text, "");
  EXPECT_STREQ(v.hero.head, "");
  EXPECT_STREQ(v.hero.note, "");
}

TEST(Home, TheDockMarksTheFrontKeysChoice) {
  const auto sc = scenes::makeHomeScene("home-keys");
  ASSERT_TRUE(sc);
  RecordCanvas c;
  HomeView v;
  HomeLayout l;
  scenes::drawHomeScene(*sc, c, &v, &l);
  EXPECT_EQ(l.dockCount, 5);
  EXPECT_EQ(v.dockSel, 1);
  int heavy = 0;
  for (const RecordCanvas::Op& op : c.ops()) {
    if (op.kind == RecordCanvas::Kind::RoundFrame && l.dock.encloses(op.box) && op.weight == W_RULE) ++heavy;
  }
  EXPECT_EQ(heavy, 1);
}

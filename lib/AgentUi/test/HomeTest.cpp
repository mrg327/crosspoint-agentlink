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
namespace ag = agentglyph;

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

HomeInputs liveInputs(const HomeShelf* shelf) {
  HomeInputs in;
  in.deck.linked = true;
  in.deck.linkMark = LinkMark::Usb;
  in.deck.host = "<pc>";
  in.deck.nowUnix = NOW;
  in.deck.nowMs = scenes::NOW_MS;
  in.deck.blot = true;
  in.deck.searching = "Waiting for the PC";
  in.shelf = shelf;
  in.pair = "Pair with a PC";
  in.radioOffWord = "Bluetooth is off";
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

agentlink::Session& find(Model& m, const uint32_t sid) { return *m.sessionFor(sid, false, 0); }

bool same(const Box& a, const Box& b) { return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h; }

// Every zone and part box, whatever the state.
std::vector<Box> zonesOf(const HomeLayout& l) {
  std::vector<Box> out{l.head.head, l.head.glyph, l.head.marks[0], l.head.battery, l.band,     l.agents,
                       l.pet,       l.petHit,     l.lead,          l.name,         l.title[0], l.title[1],
                       l.pipsHit,   l.pips,       l.rules[0],      l.rules[1],     l.book,     l.cover,
                       l.bookTitle, l.author,     l.gauge,         l.recent,       l.dock.dock};
  for (const Box& b : l.recents) out.push_back(b);
  return out;
}

// Everything a tap can land on.
std::vector<Box> tappable(const HomeLayout& l) {
  std::vector<Box> out{l.head.marks[0], l.petHit, l.lead, l.pipsHit, l.book};
  for (int i = 0; i < l.recentCount; ++i) out.push_back(l.recents[i]);
  for (int i = 0; i < l.dock.count; ++i) out.push_back(l.dock.cells[i]);
  return out;
}

int count(const RecordCanvas& c, const ag::Glyph& g) {
  int n = 0;
  for (const RecordCanvas::Op& op : c.ops()) n += op.kind == RecordCanvas::Kind::Glyph && op.glyph == &g ? 1 : 0;
  return n;
}

// 48 px glyphs drawn in ink: the pet's face is paper.
int large(const RecordCanvas& c) {
  int n = 0;
  for (const RecordCanvas::Op& op : c.ops()) {
    n += op.kind == RecordCanvas::Kind::Glyph && op.glyph->size == agentui::GLYPH_L && op.ink ? 1 : 0;
  }
  return n;
}

struct Built {
  HomeView view;
  HomeLayout layout;
  RecordCanvas canvas;
};

void build(const Model* m, const HomeInputs& in, Built& out) {
  buildHomeView(m, in, out.view);
  layoutHome(scenes::X4PRO_AREA, out.view, out.layout);
  drawHome(out.canvas, out.layout, out.view);
}

}  // namespace

TEST(Home, ZonesAreThoseOfTheBrief) {
  // REFINE.md 6.1, y from the area's top.
  const Box area = scenes::X4PRO_AREA;
  HomeView v;
  HomeLayout l;
  layoutHome(area, v, l);
  const int top = area.y;
  EXPECT_EQ(l.head.head.y - top, 0);
  EXPECT_EQ(l.head.head.h, 56);
  EXPECT_EQ(l.band.y - top, 56);
  EXPECT_EQ(l.agents.y - top, 64);
  EXPECT_EQ(l.agents.bottom() - top, 248);
  EXPECT_EQ(l.rules[0].y - top, 256);
  EXPECT_EQ(l.book.y - top, 272);
  EXPECT_EQ(l.book.bottom() - top, 498);
  EXPECT_EQ(l.rules[1].y - top, 506);
  EXPECT_EQ(l.recent.y - top, 514);
  EXPECT_EQ(l.recent.bottom() - top, 682);
  for (const Box& r : l.recents) EXPECT_EQ(r.h, 56);
  EXPECT_EQ(l.dock.dock.y - top, 716);
  EXPECT_EQ(l.dock.dock.bottom(), area.bottom());
  // The pet at 16, 72; the name at indent 112, y 72; the title from y 112; the pips at y 192.
  const Box col = agentui::column(area);
  EXPECT_EQ(l.pet.x - area.x, 16);
  EXPECT_EQ(l.pet.y - top, 72);
  EXPECT_EQ(l.pet.w, agentui::PET);
  EXPECT_EQ(l.name.x - col.x, agentui::INDENT_PET);
  EXPECT_EQ(l.name.y - top, 72);
  EXPECT_EQ(l.title[0].y - top, 112);
  EXPECT_EQ(l.title[1].y - top, 144);
  EXPECT_EQ(l.pips.y - top, 192);
  EXPECT_EQ(l.pips.x - col.x, agentui::INDENT_PET);
  // The cover 150 x 226 at the column's edge; the text at indent 160; the gauge on the last line.
  EXPECT_EQ(l.cover.x, col.x);
  EXPECT_EQ(l.cover.w, 150);
  EXPECT_EQ(l.cover.h, 226);
  EXPECT_EQ(l.bookTitle.x - col.x, agentui::INDENT_COVER);
  EXPECT_EQ(l.author.x - col.x, agentui::INDENT_COVER);
  EXPECT_EQ(l.gauge.bottom(), l.book.bottom());
  // Every zone in the column; zones do not overlap.
  const std::vector<Box> zones{l.head.head, l.band, l.agents, l.rules[0], l.book, l.rules[1], l.recent, l.dock.dock};
  for (size_t i = 0; i < zones.size(); ++i) {
    EXPECT_TRUE(col.encloses(zones[i])) << i;
    for (size_t j = 0; j < i; ++j) EXPECT_FALSE(zones[i].overlaps(zones[j])) << i << "/" << j;
  }
}

TEST(Home, TheZoneBoxesAreEqualInEveryScene) {
  // Nothing folds (C7): every part has the same box whatever the scene shows.
  std::vector<Box> first;
  std::string firstName;
  for (const std::string& name : scenes::homeSceneNames()) {
    const auto sc = scenes::makeHomeScene(name);
    ASSERT_TRUE(sc) << name;
    RecordCanvas c;
    HomeLayout l;
    scenes::drawHomeScene(*sc, c, nullptr, &l);
    const std::vector<Box> z = zonesOf(l);
    if (first.empty()) {
      first = z;
      firstName = name;
      continue;
    }
    ASSERT_EQ(z.size(), first.size());
    for (size_t i = 0; i < z.size(); ++i) {
      EXPECT_TRUE(same(z[i], first[i])) << name << " against " << firstName << ": " << i;
    }
  }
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
        Built b;
        build(&m, in, b);
        const HomeLayout& l = b.layout;
        const std::string what =
            std::to_string(sessions) + " sessions, " + std::to_string(books) + " books, dock " + std::to_string(dock);
        EXPECT_EQ(l.recentCount, std::max(0, books - 1)) << what;
        EXPECT_EQ(l.dock.count, dock) << what;
        EXPECT_EQ(b.view.pipCount, std::max(0, sessions - 1)) << what;
        const std::vector<Box> taps = tappable(l);
        for (size_t i = 0; i < taps.size(); ++i) {
          EXPECT_GE(std::min(taps[i].w, taps[i].h), agentui::TOUCH_MIN) << what << " box " << i;
          EXPECT_TRUE(area.encloses(taps[i])) << what;
          for (size_t j = 0; j < i; ++j) EXPECT_FALSE(taps[i].overlaps(taps[j])) << what << " " << i << "/" << j;
        }
        EXPECT_TRUE(b.canvas.inside(area)) << what;
      }
    }
  }
}

TEST(Home, EverySceneDrawsInsideItsZones) {
  for (const std::string& name : scenes::homeSceneNames()) {
    const auto sc = scenes::makeHomeScene(name);
    ASSERT_TRUE(sc) << name;
    RecordCanvas c;
    HomeLayout l;
    scenes::drawHomeScene(*sc, c, nullptr, &l);
    EXPECT_TRUE(c.inside(scenes::X4PRO_AREA)) << name;
    for (const RecordCanvas::Op& op : c.ops()) {
      if (op.kind != RecordCanvas::Kind::Text && op.kind != RecordCanvas::Kind::Glyph) continue;
      // Every mark stays in its zone (REFINE.md 1.3: a question's body ran 6 px over its box).
      const bool in = l.head.head.encloses(op.box) || l.agents.encloses(op.box) || l.book.encloses(op.box) ||
                      l.recent.encloses(op.box) || l.dock.dock.encloses(op.box);
      EXPECT_TRUE(in) << name << ": " << op.text << " at " << op.box.x << "," << op.box.y;
      // The lead's words stay on its lines: none runs into the pips.
      if (op.kind == RecordCanvas::Kind::Text && l.lead.encloses(op.box)) {
        EXPECT_GE(op.box.y, l.name.y) << name << ": " << op.text;
        EXPECT_LE(op.box.bottom(), l.title[1].bottom()) << name << ": " << op.text;
      }
      // No figure: a book's progress is the gauge alone (REFINE.md 1.3: "100%" did not fit its box).
      EXPECT_EQ(op.text.find('%'), std::string::npos) << name << ": " << op.text;
    }
  }
}

TEST(Home, NothingLargeIsFilled) {
  // Panel life: no black area larger than a state mark; Blot is a glyph in his own box.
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

TEST(Home, TheLeadIsTheDecksAndTheOthersArePips) {
  const auto sc = scenes::makeHomeScene("home-request");
  ASSERT_TRUE(sc);
  RecordCanvas c;
  HomeView v;
  HomeLayout l;
  scenes::drawHomeScene(*sc, c, &v, &l);
  DeckView dv;
  buildDeckView(&sc->deck->model, sc->in.deck, dv);
  ASSERT_TRUE(v.hasLead);
  EXPECT_EQ(v.lead.sid, dv.lead.sid);
  EXPECT_STREQ(v.lead.name, dv.lead.name);
  EXPECT_EQ(v.lead.state, State::Wait);
  EXPECT_NE(v.lead.rid, 0u);
  EXPECT_EQ(v.lead.kind, dv.lead.kind);
  EXPECT_STREQ(v.lead.title, dv.lead.title);
  EXPECT_EQ(v.pipCount, dv.sessionCount - 1);
  EXPECT_EQ(v.mood, Mood::Alert);
  // Drawn once each: the name, the kind glyph, a pip an agent; nothing framed.
  const std::vector<std::string> texts = c.texts();
  EXPECT_EQ(std::count(texts.begin(), texts.end(), std::string(v.lead.name)), 1);
  EXPECT_EQ(count(c, kindGlyph<24>(v.lead.kind)), 1);
  int pips = 0;
  for (const RecordCanvas::Op& op : c.ops()) {
    if (op.kind == RecordCanvas::Kind::Glyph && l.pips.encloses(op.box)) ++pips;
    EXPECT_NE(op.kind, RecordCanvas::Kind::RoundFrame);
  }
  EXPECT_EQ(pips, v.pipCount);
  // Blot carries the state: the solid disc at his upper left, and no other 48 px glyph.
  EXPECT_EQ(count(c, ag::wait24), 1);
  EXPECT_EQ(large(c), 0);

  // Twelve agents: six pips, then "+5".
  const auto many = scenes::makeHomeScene("home-many");
  ASSERT_TRUE(many);
  RecordCanvas mc;
  HomeView mv;
  scenes::drawHomeScene(*many, mc, &mv);
  EXPECT_EQ(mv.pipCount, 11);
  const std::vector<std::string> mt = mc.texts();
  EXPECT_NE(std::find(mt.begin(), mt.end(), "+5"), mt.end());
}

TEST(Home, AWorkingLeadShowsItsTurnWithoutAKind) {
  // Its kind changes with every call; its turn's summary does not. Only a request or a job has a kind.
  const auto sc = scenes::makeHomeScene("home-working");
  ASSERT_TRUE(sc);
  RecordCanvas c;
  HomeView v;
  HomeLayout l;
  scenes::drawHomeScene(*sc, c, &v, &l);
  EXPECT_EQ(v.lead.state, State::Work);
  EXPECT_EQ(v.lead.kind, HOME_NO_KIND);
  EXPECT_STRNE(v.lead.title, "");
  for (const RecordCanvas::Op& op : c.ops()) {
    if (op.kind == RecordCanvas::Kind::Glyph) EXPECT_FALSE(l.title[0].overlaps(op.box));
    if (op.kind == RecordCanvas::Kind::Text && l.title[0].encloses(op.box)) EXPECT_EQ(op.box.x, l.title[0].x);
  }
}

TEST(Home, WithTheFunOffTheLeadsStateTakesHisBox) {
  const auto sc = scenes::makeHomeScene("home-plain");
  ASSERT_TRUE(sc);
  RecordCanvas c;
  HomeView v;
  HomeLayout l;
  scenes::drawHomeScene(*sc, c, &v, &l);
  EXPECT_FALSE(v.blot);
  EXPECT_EQ(count(c, ag::wait48), 1);
  EXPECT_EQ(count(c, ag::pet_body2_96), 0);
  for (const RecordCanvas::Op& op : c.ops()) {
    if (op.glyph == &ag::wait48) EXPECT_TRUE(l.pet.encloses(op.box));
  }
}

TEST(Home, NoAgentHeSleepsAndTheLinesAreEmpty) {
  const HomeShelf shelf = shelfOf(4);
  Model m;
  HomeInputs in = liveInputs(&shelf);
  Built b;
  build(&m, in, b);
  EXPECT_EQ(b.view.link, HomeLink::Live);
  EXPECT_FALSE(b.view.hasLead);
  EXPECT_EQ(b.view.mood, Mood::Asleep);
  EXPECT_EQ(b.layout.recentCount, 3);
  EXPECT_EQ(count(b.canvas, ag::pet_asleep48), 1);
  for (const RecordCanvas::Op& op : b.canvas.ops()) {
    if (op.kind == RecordCanvas::Kind::Text || op.kind == RecordCanvas::Kind::Glyph) {
      EXPECT_FALSE(b.layout.lead.overlaps(op.box)) << op.text;
      EXPECT_FALSE(b.layout.pipsHit.overlaps(op.box)) << op.text;
    }
  }
  // An ended session is not an agent to show.
  scenes::addSession(m, 9, "old", AL_SESS_STATE_ENDED, 60);
  buildHomeView(&m, in, b.view);
  EXPECT_FALSE(b.view.hasLead);
  // One agent: the lead's lines fill; no zone moves.
  scenes::addSession(m, 1, "webapp", AL_SESS_STATE_WORK, 60);
  Built one;
  build(&m, in, one);
  EXPECT_TRUE(one.view.hasLead);
  EXPECT_EQ(one.view.pipCount, 0);
  const std::vector<Box> a = zonesOf(b.layout), z = zonesOf(one.layout);
  for (size_t i = 0; i < a.size(); ++i) EXPECT_TRUE(same(a[i], z[i])) << i;
}

TEST(Home, EmptyAndLostStates) {
  const HomeShelf shelf = shelfOf(1);
  HomeInputs in = liveInputs(&shelf);
  in.deck.linked = false;
  struct Case {
    bool radioOff;
    bool paired;
    HomeLink link;
    const ag::Glyph* glyph;
    const char* word;
  };
  const Case cases[] = {
      {false, false, HomeLink::Never, &ag::bt48, "Pair with a PC"},
      {true, false, HomeLink::Off, &ag::bt_off48, "Bluetooth is off"},
      {true, true, HomeLink::Off, &ag::bt_off48, "Bluetooth is off"},
      {false, true, HomeLink::Absent, &ag::monitor_off48, "Waiting for the PC"},
  };
  for (const Case& k : cases) {
    in.radioOff = k.radioOff;
    in.paired = k.paired;
    Built b;
    build(nullptr, in, b);
    EXPECT_EQ(b.view.link, k.link) << k.word;
    EXPECT_FALSE(b.view.hasLead);
    EXPECT_EQ(b.view.shelf.count, 1);  // the books do not depend on the link
    // The pet, one 48 px glyph and one Label line in the agents zone.
    EXPECT_EQ(count(b.canvas, *k.glyph), 1) << k.word;
    EXPECT_EQ(large(b.canvas), 1) << k.word;
    EXPECT_EQ(count(b.canvas, ag::pet_asleep48), 1) << k.word;
    int labels = 0;
    for (const RecordCanvas::Op& op : b.canvas.ops()) {
      if (op.kind == RecordCanvas::Kind::Text && b.layout.agents.encloses(op.box)) {
        EXPECT_EQ(op.text, k.word);
        EXPECT_EQ(op.font, Font::Label);
        ++labels;
      }
      // The head says nothing of the link: the zone does, once.
      if (op.kind == RecordCanvas::Kind::Glyph) EXPECT_FALSE(b.layout.head.glyph.encloses(op.box)) << k.word;
    }
    EXPECT_EQ(labels, 1) << k.word;
    // The whole agents zone opens the Deck.
    EXPECT_EQ(hitHome(b.layout, b.layout.lead.x + 20, b.layout.lead.y + 20), HomeHit::Deck);
  }

  // Lost: the last content stays under the lost band, the link struck; the lead opens the Deck.
  in.radioOff = false;
  in.deck.linked = true;
  in.deck.linkMark = LinkMark::Ble;
  Model m;
  scenes::addSession(m, 1, "webapp", AL_SESS_STATE_INPUT, 60);
  request(m, 500, 1);
  HomeView v;
  buildHomeView(&m, in, v);
  HomeLayout l;
  layoutHome(scenes::X4PRO_AREA, v, l);
  EXPECT_TRUE(l.leadOpens);
  RecordCanvas live;
  drawHome(live, l, v);
  EXPECT_EQ(count(live, ag::bt24), 1);
  in.deck.linked = false;
  buildHomeView(nullptr, in, v);
  EXPECT_EQ(v.link, HomeLink::Lost);
  EXPECT_TRUE(v.hasLead);
  EXPECT_STREQ(v.lead.name, "webapp");
  layoutHome(scenes::X4PRO_AREA, v, l);
  EXPECT_FALSE(l.leadOpens);
  EXPECT_EQ(hitHome(l, l.lead.x + 20, l.lead.y + 20), HomeHit::Deck);
  RecordCanvas c;
  drawHome(c, l, v);
  int bands = 0;
  for (const RecordCanvas::Op& op : c.ops()) {
    if (op.kind == RecordCanvas::Kind::Hatch) {
      EXPECT_TRUE(same(op.box, l.band));
      ++bands;
    }
  }
  EXPECT_EQ(bands, 1);
  EXPECT_EQ(count(c, ag::bt_off24), 1);
  EXPECT_EQ(count(c, ag::bt24), 0);
  // The radio switched off under it: nothing of the agents stays.
  in.radioOff = true;
  buildHomeView(nullptr, in, v);
  EXPECT_EQ(v.link, HomeLink::Off);
  EXPECT_FALSE(v.hasLead);
}

TEST(Home, Taps) {
  const HomeShelf shelf = shelfOf(4);
  HomeInputs in = liveInputs(&shelf);
  Model m;
  scenes::addSession(m, 1, "webapp", AL_SESS_STATE_WORK, 60);
  scenes::addSession(m, 2, "firmware", AL_SESS_STATE_DONE, 120);
  Built b;
  build(&m, in, b);
  const HomeLayout& l = b.layout;
  // The pet and the pips open the Deck; the lead, working, opens Focus on it.
  EXPECT_EQ(hitHome(l, l.pet.x + 10, l.pet.y + 10), HomeHit::Deck);
  EXPECT_EQ(hitHome(l, l.pips.x + 4, l.pips.y + 4), HomeHit::Deck);
  EXPECT_EQ(hitHome(l, l.name.x + 5, l.name.y + 5), HomeHit::Lead);
  EXPECT_EQ(hitHome(l, l.title[1].x + 5, l.title[1].y + 5), HomeHit::Lead);
  EXPECT_EQ(hitHome(l, l.head.marks[0].x + 5, l.head.marks[0].y + 5), HomeHit::Legend);
  EXPECT_EQ(hitHome(l, l.head.glyph.x + 5, l.head.glyph.y + 5), HomeHit::None);
  EXPECT_EQ(hitHome(l, l.cover.x + 5, l.cover.y + 5), HomeHit::Book);
  EXPECT_EQ(hitHome(l, l.gauge.x + 5, l.gauge.y + 5), HomeHit::Book);
  int index = -1;
  EXPECT_EQ(hitHome(l, l.recents[1].x + 5, l.recents[1].y + 5, &index), HomeHit::Recent);
  EXPECT_EQ(index, 1);
  index = -1;
  EXPECT_EQ(hitHome(l, l.dock.cells[2].x + 5, l.dock.cells[2].y + 5, &index), HomeHit::Dock);
  EXPECT_EQ(index, 2);
  // Between the zones, nothing.
  EXPECT_EQ(hitHome(l, l.rules[0].x + 5, l.rules[0].y), HomeHit::None);
  EXPECT_EQ(hitHome(l, l.dock.dock.x + 100, l.recent.bottom() + 8), HomeHit::None);

  // A lead that waits opens Focus too; one that is done, failed or idle opens the Deck.
  for (const uint8_t state : {AL_SESS_STATE_DONE, AL_SESS_STATE_ERROR, AL_SESS_STATE_IDLE}) {
    Model d;
    scenes::addSession(d, 1, "webapp", state, 60);
    Built k;
    build(&d, in, k);
    EXPECT_FALSE(k.layout.leadOpens) << static_cast<int>(state);
    EXPECT_EQ(hitHome(k.layout, k.layout.name.x + 5, k.layout.name.y + 5), HomeHit::Deck);
  }
  Model w;
  scenes::addSession(w, 1, "webapp", AL_SESS_STATE_INPUT, 60);
  request(w, 500, 1);
  Built k;
  build(&w, in, k);
  EXPECT_TRUE(k.layout.leadOpens);
  EXPECT_EQ(hitHome(k.layout, k.layout.name.x + 5, k.layout.name.y + 5), HomeHit::Lead);

  // A recent row without a book takes no tap (a tap hits only what is drawn).
  const HomeShelf two = shelfOf(2);
  HomeInputs in2 = liveInputs(&two);
  Built r;
  build(&m, in2, r);
  EXPECT_EQ(r.layout.recentCount, 1);
  EXPECT_EQ(hitHome(r.layout, r.layout.recents[1].x + 5, r.layout.recents[1].y + 5), HomeHit::None);
}

TEST(Home, TheKeysChoiceIsTheUnderline) {
  const auto sc = scenes::makeHomeScene("home-keys");
  ASSERT_TRUE(sc);
  RecordCanvas c;
  HomeView v;
  HomeLayout l;
  scenes::drawHomeScene(*sc, c, &v, &l);
  EXPECT_EQ(l.dock.count, 5);
  EXPECT_EQ(v.dockSel, 1);
  int underlines = 0, frames = 0;
  for (const RecordCanvas::Op& op : c.ops()) {
    if (op.kind == RecordCanvas::Kind::Fill && op.box.w == agentui::GLYPH_M && op.box.h == agentui::W_HEAVY) {
      EXPECT_TRUE(l.dock.cells[1].encloses(op.box));
      ++underlines;
    }
    if ((op.kind == RecordCanvas::Kind::RoundFrame || op.kind == RecordCanvas::Kind::Frame) &&
        l.dock.dock.overlaps(op.box)) {
      ++frames;
    }
  }
  EXPECT_EQ(underlines, 1);
  EXPECT_EQ(frames, 0);  // the dock is unframed
}

TEST(Home, UrgentIsTheLinkTheLeadAndThePips) {
  const HomeShelf shelf = shelfOf(2);
  HomeInputs in = liveInputs(&shelf);
  Model m;
  HomeView v;
  buildHomeView(&m, in, v);
  const uint32_t quiet = urgentHash(v);

  // The link going: urgent (the empty state changes).
  HomeView down = v;
  HomeInputs off = in;
  off.deck.linked = false;
  buildHomeView(nullptr, off, down);
  EXPECT_EQ(down.link, HomeLink::Never);
  EXPECT_NE(urgentHash(down), quiet);

  // The first agent: urgent.
  scenes::addSession(m, 1, "webapp", AL_SESS_STATE_WORK, 60);
  buildHomeView(&m, in, v);
  const uint32_t one = urgentHash(v);
  EXPECT_NE(one, quiet);

  // Its tool, its age, the battery, the book's progress, the dock's choice: cosmetic.
  scenes::addSession(m, 1, "webapp", AL_SESS_STATE_WORK, 600);
  snprintf(find(m, 1).tool, sizeof(find(m, 1).tool), "Bash");
  in.deck.nowUnix = NOW + 600;
  in.deck.battery = 1;
  HomeShelf moved = shelf;
  moved.books[0].progress = 55;
  in.shelf = &moved;
  in.dockSel = 2;
  const uint32_t before = allHash(v);
  buildHomeView(&m, in, v);
  EXPECT_EQ(urgentHash(v), one);
  EXPECT_NE(allHash(v), before);

  // Its title, its state: urgent.
  snprintf(find(m, 1).sum, sizeof(find(m, 1).sum), "Fix the parser");
  buildHomeView(&m, in, v);
  const uint32_t titled = urgentHash(v);
  EXPECT_NE(titled, one);
  scenes::addSession(m, 1, "webapp", AL_SESS_STATE_DONE, 5);
  buildHomeView(&m, in, v);
  EXPECT_NE(urgentHash(v), titled);
  scenes::addSession(m, 1, "webapp", AL_SESS_STATE_WORK, 5);
  buildHomeView(&m, in, v);
  EXPECT_EQ(urgentHash(v), titled);

  // A second agent: a pip; its state: urgent.
  scenes::addSession(m, 2, "firmware", AL_SESS_STATE_WORK, 600);
  buildHomeView(&m, in, v);
  const uint32_t pip = urgentHash(v);
  EXPECT_NE(pip, titled);
  scenes::addSession(m, 2, "firmware", AL_SESS_STATE_DONE, 30);
  buildHomeView(&m, in, v);
  const uint32_t pipDone = urgentHash(v);
  EXPECT_NE(pipDone, pip);

  // A request on the lead: urgent; another in its place with the same title: urgent again.
  scenes::addSession(m, 1, "webapp", AL_SESS_STATE_INPUT, 5);
  request(m, 500, 1);
  buildHomeView(&m, in, v);
  const uint32_t waits = urgentHash(v);
  EXPECT_NE(waits, pipDone);
  EXPECT_EQ(v.lead.rid, 500u);
  m.clearAttention(500);
  request(m, 501, 1);
  buildHomeView(&m, in, v);
  EXPECT_NE(urgentHash(v), waits);

  // The link lost under the lead: urgent; back: urgent, to what it was.
  const uint32_t live = urgentHash(v);
  HomeInputs gone = in;
  gone.deck.linked = false;
  buildHomeView(nullptr, gone, v);
  EXPECT_EQ(v.link, HomeLink::Lost);
  EXPECT_NE(urgentHash(v), live);
  buildHomeView(&m, in, v);
  EXPECT_EQ(urgentHash(v), live);

  // Equal views hash alike.
  HomeView a, b;
  buildHomeView(&m, in, a);
  buildHomeView(&m, in, b);
  EXPECT_EQ(urgentHash(a), urgentHash(b));
  EXPECT_EQ(allHash(a), allHash(b));
}

TEST(Home, AnExpiredRequestsAlertGoesWithItsInput) {
  const HomeShelf shelf = shelfOf(2);
  const HomeInputs in = liveInputs(&shelf);
  Model m;
  HomeView v;
  scenes::addSession(m, 2, "kite", AL_SESS_STATE_INPUT, 5);
  request(m, 700, 2);
  buildHomeView(&m, in, v);
  EXPECT_EQ(v.mood, Mood::Alert);
  const uint32_t asks = urgentHash(v);

  // The daemon's clear first: the session still in input, nothing held here.
  m.clearAttention(700);
  buildHomeView(&m, in, v);
  const uint32_t cleared = urgentHash(v);
  EXPECT_NE(cleared, asks);

  // Then its delta out of input: the lead looks the same, but Blot's "!" goes, so it repaints.
  scenes::addSession(m, 2, "kite", AL_SESS_STATE_WORK, 5);
  buildHomeView(&m, in, v);
  EXPECT_NE(v.mood, Mood::Alert);
  EXPECT_NE(urgentHash(v), cleared);
}

TEST(Home, ThePetsTouchesAreInNeitherHash) {
  const auto sc = scenes::makeHomeScene("home-working");
  ASSERT_TRUE(sc);
  RecordCanvas c;
  HomeView v;
  scenes::drawHomeScene(*sc, c, &v);
  const uint32_t urgent = urgentHash(v), all = allHash(v);
  for (const PetTouch& t : {PetTouch{1, false, false}, PetTouch{3, true, true}, PetTouch{2, false, true}}) {
    v.pet = t;
    EXPECT_EQ(urgentHash(v), urgent);
    EXPECT_EQ(allHash(v), all);
  }
}

TEST(Home, TheGateLetsAWorkingHourPass) {
  // What the activity does with the hashes: calls and ages never repaint; a state change at most
  // once per URGENT_REPAINT_MS.
  const HomeShelf shelf = shelfOf(1);
  HomeInputs in = liveInputs(&shelf);
  Model m;
  scenes::addSession(m, 1, "webapp", AL_SESS_STATE_WORK, 60);
  snprintf(find(m, 1).sum, sizeof(find(m, 1).sum), "Fix the parser");
  scenes::addSession(m, 2, "firmware", AL_SESS_STATE_WORK, 60);
  HomeView v;
  buildHomeView(&m, in, v);
  agentlink::RepaintGate gate;
  EXPECT_TRUE(gate.due(urgentHash(v), allHash(v), 1000));
  gate.show(urgentHash(v), allHash(v), 1000);
  // An hour of calls: the tool changes, the ages grow.
  const char* tools[] = {"Read", "Edit", "Bash", "Grep"};
  for (uint32_t t = 2000; t < 3600000; t += 30000) {
    snprintf(find(m, 1).tool, sizeof(find(m, 1).tool), "%s", tools[(t / 30000) % 4]);
    in.deck.nowUnix = NOW + t / 1000;
    buildHomeView(&m, in, v);
    EXPECT_FALSE(gate.due(urgentHash(v), allHash(v), t)) << t;
  }
  // The other agent finishes 1 s after a paint: it waits for the floor.
  gate.show(urgentHash(v), allHash(v), 4000000);
  scenes::addSession(m, 2, "firmware", AL_SESS_STATE_DONE, 1);
  buildHomeView(&m, in, v);
  EXPECT_FALSE(gate.due(urgentHash(v), allHash(v), 4001000));
  EXPECT_TRUE(gate.due(urgentHash(v), allHash(v), 4000000 + agentlink::URGENT_REPAINT_MS));
}

TEST(Home, NoBookAndNoCover) {
  HomeInputs in = liveInputs(nullptr);
  Model m;
  Built b;
  build(&m, in, b);
  EXPECT_EQ(b.view.shelf.count, 0);
  EXPECT_EQ(b.layout.recentCount, 0);
  // The open book in the glyph column, one Label line at the glyph's indent.
  EXPECT_EQ(count(b.canvas, ag::book32), 1);
  int lines = 0;
  for (const RecordCanvas::Op& op : b.canvas.ops()) {
    if (op.kind == RecordCanvas::Kind::Glyph && op.glyph == &ag::book32) {
      EXPECT_EQ(op.box.x, b.layout.book.x + (agentui::GLYPH_COL - agentui::GLYPH_M) / 2);
    }
    if (op.kind == RecordCanvas::Kind::Text && b.layout.book.encloses(op.box)) {
      EXPECT_EQ(op.text, "No open book");
      EXPECT_EQ(op.font, Font::Label);
      EXPECT_EQ(op.box.x, b.layout.book.x + agentui::INDENT_GLYPH);
      ++lines;
    }
  }
  EXPECT_EQ(lines, 1);
  // The empty shelf still takes the tap (the activity opens the library).
  EXPECT_EQ(hitHome(b.layout, b.layout.book.x + b.layout.book.w / 2, b.layout.book.y + b.layout.book.h / 2),
            HomeHit::Book);

  // A book without a cover: the blank cover is drawn; with one, its box is left to the activity.
  HomeShelf shelf = shelfOf(1);
  shelf.cover = false;
  in.shelf = &shelf;
  Built blank;
  build(&m, in, blank);
  shelf.cover = true;
  Built covered;
  build(&m, in, covered);
  const auto inCover = [](const Built& x) {
    int n = 0;
    for (const RecordCanvas::Op& op : x.canvas.ops()) n += x.layout.cover.encloses(op.box) ? 1 : 0;
    return n;
  };
  EXPECT_GT(inCover(blank), 0);
  EXPECT_EQ(inCover(covered), 0);
  // An unknown progress draws no gauge (C5); a known one, the track and its fill.
  const auto gauge = [](const Built& x) {
    int n = 0;
    for (const RecordCanvas::Op& op : x.canvas.ops()) n += x.layout.gauge.encloses(op.box) ? 1 : 0;
    return n;
  };
  shelf.books[0].progress = -1;
  Built unknown;
  build(&m, in, unknown);
  EXPECT_EQ(gauge(unknown), 0);
  shelf.books[0].progress = 100;
  Built read;
  build(&m, in, read);
  EXPECT_EQ(gauge(read), 2);
}

TEST(Home, MetaPrivacyShowsNoText) {
  const auto sc = scenes::makeHomeScene("home-request");
  ASSERT_TRUE(sc);
  sc->in.deck.privacy = AL_PRIVACY_META;
  RecordCanvas c;
  HomeView v;
  scenes::drawHomeScene(*sc, c, &v);
  EXPECT_STREQ(v.lead.title, "");
  EXPECT_STRNE(v.lead.name, "");
}

#include <AgentUi/Deck.h>
#include <AgentUi/Tokens.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <string>
#include <vector>

#include "DeckScenes.h"
#include "RecordCanvas.h"
#include "Scenes.h"

using namespace agentui;
using agentlink::Model;
using scenes::NOW;
using Kind = RecordCanvas::Kind;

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
  std::vector<Box> out{l.head.back, l.legend};
  if (l.pinShown) out.push_back(l.pin);
  if (!l.tappable) return out;
  if (l.leadShown) out.push_back(l.lead);
  for (int i = 0; i < l.rowCount; ++i) out.push_back(l.rows[i].row);
  if (l.dockLive) out.push_back(l.usage);
  return out;
}

bool deckScene(const std::string& name) { return name.rfind("deck", 0) == 0; }

int count(const RecordCanvas& c, const agentglyph::Glyph& g) {
  int n = 0;
  for (const auto& op : c.ops()) n += op.kind == Kind::Glyph && op.glyph == &g;
  return n;
}

}  // namespace

TEST(Deck, ZonesAddUp) {
  const Box area = scenes::X4PRO_AREA;
  EXPECT_EQ(DECK_LEAD_Y + agentui::LEAD_H + agentui::UNIT, DECK_RULE_Y);
  EXPECT_EQ(DECK_ROWS_Y + DECK_ROWS_FIRST * agentui::ROW_H, DECK_FOOT_Y);
  EXPECT_EQ(DECK_LEAD_Y + DECK_ROWS_LATER * agentui::ROW_H, 640);  // a later page's rows end above the foot
  EXPECT_LE(DECK_FOOT_Y + agentui::FOOT_H, area.h - agentui::DOCK_H);
  DeckView v;
  DeckLayout l;
  layoutDeck(area, v, l);
  EXPECT_EQ(l.lead.y - area.y, 64);
  EXPECT_EQ(l.lead.h, 168);
  EXPECT_EQ(l.rule.y - area.y, 240);
  EXPECT_EQ(l.rowsZone.y - area.y, 248);
  EXPECT_EQ(l.foot.y - area.y, 680);
  EXPECT_EQ(l.dock.y - area.y, 716);
  EXPECT_EQ(l.dock.bottom(), area.bottom());
  // The dock's cells do not touch each other.
  EXPECT_FALSE(l.usage.overlaps(l.legend));
  EXPECT_FALSE(l.legend.overlaps(l.pin));
}

TEST(Deck, Pages) {
  for (const int n : {0, 1, 4, 6, 7}) EXPECT_EQ(deckPages(n), 1) << n;
  EXPECT_EQ(deckPages(8), 2);
  EXPECT_EQ(deckPages(12), 2);
  EXPECT_EQ(deckPages(15), 2);
  EXPECT_EQ(deckPages(16), 3);
  EXPECT_EQ(deckRowsOn(0), 6);
  EXPECT_EQ(deckRowsOn(1), 8);
}

// REFINE.md 6.2: twelve agents take two pages where they took three.
TEST(Deck, TwelveAgentsTakeTwoPages) {
  const auto first = scenes::makeDeckScene("deck-12");
  const auto second = scenes::makeDeckScene("deck-12-p2");
  DeckView a, b;
  DeckLayout la, lb;
  RecordCanvas ca, cb;
  scenes::drawDeckScene(*first, ca, &a, &la);
  scenes::drawDeckScene(*second, cb, &b, &lb);
  EXPECT_EQ(a.sessionCount, 12);
  EXPECT_EQ(a.pages, 2);
  EXPECT_EQ(a.rowCount, 6);
  EXPECT_TRUE(la.leadShown);
  EXPECT_EQ(b.page, 1);
  EXPECT_EQ(b.rowCount, 5);
  EXPECT_FALSE(lb.leadShown);
  // A later page's rows start at the lead's top; every agent is on one of the two pages, once.
  EXPECT_EQ(lb.rows[0].row.y, lb.lead.y);
  std::vector<uint32_t> seen{a.lead.sid};
  for (int i = 0; i < a.rowCount; ++i) seen.push_back(a.rows[i].sid);
  for (int i = 0; i < b.rowCount; ++i) seen.push_back(b.rows[i].sid);
  std::sort(seen.begin(), seen.end());
  EXPECT_EQ(std::unique(seen.begin(), seen.end()), seen.end());
  EXPECT_EQ(seen.size(), 12u);
  // No third page to turn to.
  DeckInputs in = first->in;
  in.page = 2;
  DeckView c;
  buildDeckView(&first->model, in, c);
  EXPECT_EQ(c.page, 1);
}

// C7: the lead is a row grown tall and keeps its box for any number of agents, in every state.
TEST(Deck, TheLeadsBoxIsEqualInEveryScene) {
  const Box col = agentui::column(scenes::X4PRO_AREA);
  const Box want{col.x, scenes::X4PRO_AREA.y + DECK_LEAD_Y, col.w, agentui::LEAD_H};
  for (const std::string& name : scenes::deckSceneNames()) {
    if (!deckScene(name)) continue;
    const auto sc = scenes::makeDeckScene(name);
    RecordCanvas c;
    DeckView v;
    DeckLayout l;
    scenes::drawDeckScene(*sc, c, &v, &l);
    EXPECT_TRUE(l.lead.x == want.x && l.lead.y == want.y && l.lead.w == want.w && l.lead.h == want.h) << name;
    EXPECT_TRUE(l.leadGlyph.x == col.x && l.leadGlyph.y == want.y + agentui::UNIT) << name;
    for (int i = 0; i < 2; ++i) EXPECT_TRUE(l.lead.encloses(l.title[i]) && l.lead.encloses(l.detail[i])) << name;
    EXPECT_TRUE(l.lead.encloses(l.pet)) << name;
  }
  for (const int n : {1, 2, 5, 7, 8, 12}) {
    Model m;
    fill(m, n, true);
    DeckView v;
    buildDeckView(&m, liveInputs(), v);
    DeckLayout l;
    layoutDeck(scenes::X4PRO_AREA, v, l);
    EXPECT_TRUE(l.lead.y == want.y && l.lead.h == want.h) << n;
  }
}

TEST(Deck, BoxesInsideAndTappableBoxesLargeAndApart) {
  const Box area = scenes::X4PRO_AREA;
  for (const DeskPin desk : {DeskPin::None, DeskPin::On}) {
    for (const int n : {0, 1, 4, 6, 7, 8, 12}) {
      for (int page = 0; page < deckPages(n); ++page) {
        Model m;
        fill(m, n, true);
        const agentlink::Usage usage = scenes::freshUsage();
        DeckInputs in = liveInputs(&usage);
        in.page = page;
        in.desk = desk;
        DeckView v;
        buildDeckView(&m, in, v);
        EXPECT_EQ(v.sessionCount, n);
        EXPECT_EQ(v.page, page);
        DeckLayout l;
        layoutDeck(area, v, l);
        const std::string what =
            std::to_string(n) + " sessions, page " + std::to_string(page) + (desk == DeskPin::On ? ", desk" : "");
        for (const Box& b : {l.head.head, l.lead, l.rule, l.rowsZone, l.foot, l.dock, l.usage, l.legend, l.pin}) {
          EXPECT_TRUE(area.encloses(b)) << what;
        }
        const int rows = n <= 1 ? 0 : std::min(deckRowsOn(page), n - 1 - (page == 0 ? 0 : DECK_ROWS_FIRST));
        EXPECT_EQ(l.rowCount, rows) << what;
        for (int i = 0; i < l.rowCount; ++i) {
          EXPECT_TRUE(area.encloses(l.rows[i].row)) << what;
          EXPECT_FALSE(l.rows[i].row.overlaps(l.foot)) << what;
          EXPECT_EQ(l.rows[i].row.h, desk == DeskPin::On ? agentui::ROW1_H : agentui::ROW_H) << what;
          if (page == 0) {
            EXPECT_FALSE(l.rows[i].row.overlaps(l.lead)) << what;
          }
        }
        const std::vector<Box> taps = tappable(l);
        for (size_t i = 0; i < taps.size(); ++i) {
          EXPECT_GE(std::min(taps[i].w, taps[i].h), TOUCH_MIN) << what << " box " << i;
          EXPECT_TRUE(area.encloses(taps[i])) << what;
          for (size_t j = 0; j < i; ++j) EXPECT_FALSE(taps[i].overlaps(taps[j])) << what << " " << i << "/" << j;
        }
        RecordCanvas c;
        drawDeck(c, l, v);
        EXPECT_TRUE(c.inside(area)) << what;
      }
    }
  }
}

TEST(Deck, EverySceneDrawsInsideTheArea) {
  for (const std::string& name : scenes::deckSceneNames()) {
    if (!deckScene(name)) continue;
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

// REFINE.md 6.2 and 1.3: no frame, corner tab, countdown, note, age, meta row, context, chips or
// figures on the Deck; no rule under an empty row; the page dots are the Kit's.
TEST(Deck, NoFiguresAgesOrFrames) {
  for (const std::string& name : scenes::deckSceneNames()) {
    if (!deckScene(name)) continue;
    const auto sc = scenes::makeDeckScene(name);
    RecordCanvas c;
    DeckView v;
    DeckLayout l;
    scenes::drawDeckScene(*sc, c, &v, &l);
    for (const auto& op : c.ops()) {
      if (op.kind == Kind::Text) {
        EXPECT_EQ(op.text.find('%'), std::string::npos) << name << ": " << op.text;
        const bool age = !l.usage.encloses(op.box) && op.text.size() <= 4 && !op.text.empty() &&
                         isdigit(static_cast<unsigned char>(op.text[0])) &&
                         std::string("smhd").find(op.text.back()) != std::string::npos;
        EXPECT_FALSE(age) << name << ": " << op.text;
      }
      // Frames: the battery, and the page dots' rings.
      if (op.kind == Kind::Frame) {
        EXPECT_TRUE(l.head.battery.encloses(op.box)) << name;
      }
      if (op.kind == Kind::RoundFrame) {
        EXPECT_TRUE(l.foot.encloses(op.box) && op.box.w == agentui::DOT) << name;
      }
      // Rules: only the one between the lead and the rows, when both are drawn.
      if (op.kind == Kind::Fill && op.box.h == agentui::W_LINE && op.box.w == l.rule.w && op.box.x == l.rule.x) {
        EXPECT_EQ(op.box.y, l.rule.y) << name;
        EXPECT_TRUE(l.leadShown && l.rowCount > 0) << name;
      }
    }
  }
}

TEST(Deck, TheLeadIsTheSessionThatNeedsYou) {
  const auto sc = scenes::makeDeckScene("deck-request");
  RecordCanvas c;
  DeckView v;
  DeckLayout l;
  scenes::drawDeckScene(*sc, c, &v, &l);
  ASSERT_TRUE(v.hasLead);
  EXPECT_EQ(v.lead.sid, 1u);
  EXPECT_EQ(v.lead.state, State::Wait);
  EXPECT_EQ(v.lead.kind, KIND_SHELL);
  EXPECT_STREQ(v.lead.title, "Run shell command");
  EXPECT_EQ(std::string(v.lead.detail).rfind("npm run build", 0), 0u);
  EXPECT_EQ(v.sessionCount, 6);
  EXPECT_EQ(v.rowCount, 5);
  // The lead: its 48 px state, its name, the kind glyph, the title on one line and the command on
  // two Fine lines; no note, no countdown.
  EXPECT_EQ(count(c, stateGlyph<48>(State::Wait)), 1);
  EXPECT_EQ(count(c, kindGlyph<24>(KIND_SHELL)), 1);
  const std::vector<std::string> texts = c.texts();
  EXPECT_EQ(std::count(texts.begin(), texts.end(), std::string("webapp")), 1);
  for (const std::string& t : texts) EXPECT_EQ(t.find("Build, then"), std::string::npos) << t;
  int fine = 0;
  for (const auto& op : c.ops()) fine += op.kind == Kind::Text && l.lead.encloses(op.box) && op.font == Font::Fine;
  EXPECT_EQ(fine, 2);
  // The other request waits too: its row says so, with the question's start.
  EXPECT_EQ(v.rows[0].sid, 5u);
  EXPECT_EQ(v.rows[0].state, State::Wait);
  EXPECT_EQ(std::string(v.rows[0].line).rfind("Which port", 0), 0u);
}

// REFINE.md 6.2: a row's one Fine line by state.
TEST(Deck, RowLinesByState) {
  const auto sc = scenes::makeDeckScene("deck-request");
  RecordCanvas c;
  DeckView v;
  DeckLayout l;
  scenes::drawDeckScene(*sc, c, &v, &l);
  ASSERT_EQ(v.rowCount, 5);
  for (int i = 0; i < v.rowCount; ++i) {
    const DeckRow& r = v.rows[i];
    switch (r.state) {
      case State::Work:
        EXPECT_STREQ(r.line, "Porting the display driver") << r.name;  // what it does
        break;
      case State::Error:
        EXPECT_STREQ(r.line, "npm test failed in 3 suites") << r.name;  // the error's start
        break;
      case State::Idle:
        EXPECT_STREQ(r.line, "") << r.name;  // nothing
        break;
      default:
        break;
    }
  }
  // Three marks a row: the state, the name, the line (an idle row two).
  for (int i = 0; i < l.rowCount; ++i) {
    int marks = 0;
    for (const auto& op : c.ops()) {
      marks += (op.kind == Kind::Text || op.kind == Kind::Glyph) && l.rows[i].row.encloses(op.box);
    }
    EXPECT_EQ(marks, v.rows[i].line[0] ? 3 : 2) << v.rows[i].name;
  }
  // How it ended: a done agent's last message.
  const auto d = scenes::makeDeckScene("deck-done-tall");
  DeckView dv;
  buildDeckView(&d->model, d->in, dv);
  EXPECT_EQ(dv.lead.state, State::Done);
  EXPECT_EQ(std::string(dv.lead.title).rfind("The retry now backs off", 0), 0u);
  // A job: its command, with the run glyph.
  const auto j = scenes::makeDeckScene("deck-job");
  DeckView jv;
  buildDeckView(&j->model, j->in, jv);
  EXPECT_EQ(jv.lead.kind, KIND_SHELL);
  EXPECT_EQ(std::string(jv.lead.title).rfind("cargo build", 0), 0u);
  EXPECT_STREQ(jv.rows[0].line, "mkdocs build");
}

TEST(Deck, PrivacyMetaHasNoTextLines) {
  const auto sc = scenes::makeDeckScene("deck-meta");
  DeckView v;
  buildDeckView(&sc->model, sc->in, v);
  EXPECT_STREQ(v.lead.title, "");
  EXPECT_STREQ(v.lead.detail, "");
  for (int i = 0; i < v.rowCount; ++i) EXPECT_STREQ(v.rows[i].line, "") << i;
  // What is drawn: names, the host, the dock's labels. Nothing longer than a name.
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
  EXPECT_EQ(v.lead.sid, 1u);
  EXPECT_EQ(v.sessionCount, 6);
  EXPECT_EQ(v.usage[0].state, DockState::Unknown);
  EXPECT_EQ(v.usage[0].fill, -1);
  EXPECT_NE(urgentHash(v), live);
  DeckLayout l;
  layoutDeck(scenes::X4PRO_AREA, v, l);
  EXPECT_FALSE(l.tappable);
  EXPECT_FALSE(l.dockLive);
  EXPECT_EQ(hitDeck(l, l.lead.x + 20, l.lead.y + 20), DeckHit::None);
  EXPECT_EQ(hitDeck(l, l.rows[0].row.x + 20, l.rows[0].row.y + 20), DeckHit::None);
  EXPECT_EQ(hitDeck(l, l.usage.x + 20, l.usage.y + 20), DeckHit::None);
  EXPECT_EQ(hitDeck(l, l.legend.x + 4, l.legend.y + 4), DeckHit::Legend);
  EXPECT_EQ(hitDeck(l, l.head.back.x + 4, l.head.back.y + 4), DeckHit::Back);
  // The content stays readable and only the lost band is hatched (audit P1-4).
  RecordCanvas c;
  drawDeck(c, l, v);
  int hatched = 0;
  bool name = false;
  for (const auto& op : c.ops()) {
    if (op.kind == Kind::Hatch) {
      EXPECT_TRUE(l.band.encloses(op.box));
      hatched += op.box.w * op.box.h;
    }
    name |= op.kind == Kind::Text && op.text.find(v.rows[0].name) != std::string::npos;
  }
  EXPECT_TRUE(name);
  EXPECT_EQ(hatched, l.band.w * l.band.h);
  // The link struck in the head.
  EXPECT_EQ(count(c, agentglyph::monitor_off24), 1);
  // Never linked: the empty state of the link, not Lost.
  DeckView never;
  buildDeckView(nullptr, down, never);
  EXPECT_EQ(never.link, DeckLink::Never);
  // Bluetooth switched off while lost: its empty state.
  DeckInputs off = down;
  off.radioOff = true;
  buildDeckView(nullptr, off, v);
  EXPECT_EQ(v.link, DeckLink::Off);
}

// REFINE.md 6.2: the empty states in the lead's place, a glyph and no sentence.
TEST(Deck, EmptyStatesAreAGlyphAndThePet) {
  struct Case {
    const char* scene;
    DeckLink link;
    const agentglyph::Glyph* glyph;  // beside the pet, or alone without him
    bool pet;
  };
  for (const Case& k :
       {Case{"deck-empty", DeckLink::Live, &agentglyph::monitor_ok48, false},
        Case{"deck-blot", DeckLink::Live, nullptr, true}, Case{"deck-never", DeckLink::Never, &agentglyph::bt48, true},
        Case{"deck-nopc", DeckLink::Absent, &agentglyph::monitor_off48, true},
        Case{"deck-btoff", DeckLink::Off, &agentglyph::bt_off48, true}}) {
    const auto sc = scenes::makeDeckScene(k.scene);
    RecordCanvas c;
    DeckView v;
    DeckLayout l;
    scenes::drawDeckScene(*sc, c, &v, &l);
    EXPECT_EQ(v.link, k.link) << k.scene;
    EXPECT_EQ(deckShowsPet(v), k.pet) << k.scene;
    EXPECT_EQ(count(c, agentglyph::pet_asleep48), k.pet ? 1 : 0) << k.scene;
    if (k.glyph) {
      EXPECT_EQ(count(c, *k.glyph), 1) << k.scene;
    }
    for (const auto& op : c.ops()) {
      EXPECT_FALSE(op.kind == Kind::Text && l.lead.overlaps(op.box)) << k.scene << ": " << op.text;
      if (op.kind == Kind::Glyph) {
        EXPECT_FALSE(op.box.overlaps(l.rowsZone)) << k.scene;
      }
    }
    EXPECT_FALSE(l.tappable && k.link != DeckLink::Live) << k.scene;
    EXPECT_EQ(hitDeck(l, l.lead.x + 20, l.lead.y + 20), DeckHit::None) << k.scene;
  }
}

TEST(Deck, HitsOpenWhatTheyShow) {
  const auto sc = scenes::makeDeckScene("deck-request");
  DeckView v;
  buildDeckView(&sc->model, sc->in, v);
  DeckLayout l;
  layoutDeck(scenes::X4PRO_AREA, v, l);
  EXPECT_EQ(hitDeck(l, l.lead.x + 100, l.lead.y + 100), DeckHit::Lead);
  int row = -1;
  EXPECT_EQ(hitDeck(l, l.rows[2].row.x + 100, l.rows[2].row.y + 10, &row), DeckHit::Row);
  EXPECT_EQ(row, 2);
  EXPECT_EQ(hitDeck(l, l.usage.x + 40, l.usage.y + 40), DeckHit::Dock);
  EXPECT_EQ(hitDeck(l, l.legend.x + 40, l.legend.y + 40), DeckHit::Legend);
  // Nothing drawn, nothing hit: the rule, the foot, the dock between its cells, the pin off the cable.
  EXPECT_EQ(hitDeck(l, l.rule.x + 100, l.rule.y), DeckHit::None);
  EXPECT_EQ(hitDeck(l, l.foot.x + 100, l.foot.y + 4), DeckHit::None);
  EXPECT_EQ(hitDeck(l, l.legend.right() + 8, l.dock.y + 20), DeckHit::None);
  EXPECT_EQ(hitDeck(l, l.pin.x + 20, l.pin.y + 20), DeckHit::None);
  // Below the last row there is nothing to open.
  const Box& last = l.rows[l.rowCount - 1].row;
  EXPECT_EQ(hitDeck(l, last.x + 100, last.bottom() + 8), DeckHit::None);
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

  // Rides along: the clock (the pace tick), usage, a summary, a state that keeps the lead.
  in.nowUnix = NOW + 1800;
  buildDeckView(&m, in, v);
  EXPECT_EQ(urgentHash(v), base);
  EXPECT_NE(allHash(v), baseAll);
  agentlink::Usage more = usage;
  more.h5 = 80;
  in.usage = &more;
  snprintf(m.sessionFor(3, false, 0)->sum, 20, "something else");
  buildDeckView(&m, in, v);
  EXPECT_EQ(urgentHash(v), base);

  // A new request: urgent (and a new lead).
  auto& a = scenes::addRequest(m, 900, 3, AL_ATT_KIND_APPROVAL);
  snprintf(a.title, sizeof(a.title), "Edit");
  buildDeckView(&m, in, v);
  const uint32_t withRequest = urgentHash(v);
  EXPECT_NE(withRequest, base);
  EXPECT_EQ(v.lead.sid, 3u);
  // A second request on another agent: urgent, the lead stays the first.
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

  // A new lead without a request: one that fails outranks the working ones.
  m.sessionFor(2, false, 0)->state = AL_SESS_STATE_ERROR;
  buildDeckView(&m, in, v);
  EXPECT_EQ(v.lead.sid, 2u);
  EXPECT_NE(urgentHash(v), base);

  // An ended session leaves the set.
  m.sessionFor(2, false, 0)->state = AL_SESS_STATE_ENDED;
  buildDeckView(&m, in, v);
  EXPECT_EQ(v.sessionCount, 2);
  EXPECT_NE(urgentHash(v), base);
}

// REFINE.md 6.3: deskHash holds no clock. A quiet desk is not repainted at all; a state, a name, a
// line or a usage bar that moved by a 5% step is.
TEST(Deck, DeskHashDoesNotMoveWithTheClock) {
  const auto sc = scenes::makeDeckScene("deck-desk");
  DeckInputs in = sc->in;
  DeckView v;
  buildDeckView(&sc->model, in, v);
  const uint32_t base = deskHash(v);
  // An hour of minutes while the reading stays fresh (it is a minute old at NOW): the pace tick and
  // every request's answer window move, the battery drains; nothing that deskHash sees.
  int changes = 0;
  for (int minute = 0; minute < 59; ++minute) {
    in.nowUnix = NOW + 60 * minute;
    in.nowMs = scenes::NOW_MS + 60000u * minute;
    in.battery = static_cast<int8_t>(4 - minute / 15);
    buildDeckView(&sc->model, in, v);
    changes += deskHash(v) != base;
  }
  EXPECT_EQ(changes, 0);
  EXPECT_NE(allHash(v), base);  // the pace tick did move
  in.nowUnix = NOW;
  in.nowMs = scenes::NOW_MS;
  in.battery = sc->in.battery;
  // A usage bar inside its 5% step does not move it; past the step it does.
  agentlink::Usage u = sc->usage;
  u.h5 = 44;  // 42 and 44 share the 40% step
  in.usage = &u;
  buildDeckView(&sc->model, in, v);
  EXPECT_EQ(deskHash(v), base);
  u.h5 = 46;
  buildDeckView(&sc->model, in, v);
  EXPECT_NE(deskHash(v), base);
  in.usage = &sc->usage;
  // A state change shows.
  agentlink::Model m = sc->model;
  m.sessionFor(2, false, 0)->state = AL_SESS_STATE_DONE;
  buildDeckView(&m, in, v);
  EXPECT_NE(deskHash(v), base);
  // A name.
  m = sc->model;
  snprintf(m.sessionFor(6, false, 0)->repo, 8, "manual");
  buildDeckView(&m, in, v);
  EXPECT_NE(deskHash(v), base);
  // The lead's title.
  m = sc->model;
  snprintf(scenes::addRequest(m, 101, 1, AL_ATT_KIND_APPROVAL).title, 8, "Edit");
  buildDeckView(&m, in, v);
  EXPECT_NE(deskHash(v), base);
  // A row's line is not drawn in Desk mode, so it does not count; off Desk mode it does.
  m = sc->model;
  snprintf(m.sessionFor(2, false, 0)->sum, 20, "something else");
  buildDeckView(&m, in, v);
  EXPECT_EQ(deskHash(v), base);
  DeckInputs off = in;
  off.desk = DeskPin::Off;
  buildDeckView(&sc->model, off, v);
  const uint32_t offBase = deskHash(v);
  buildDeckView(&m, off, v);
  EXPECT_NE(deskHash(v), offBase);
}

// The list's menu cell (proto 0.36): Live with a daemon that curates, between the Legend and the pin.
TEST(Deck, CurateCellNeedsALiveDaemonThatCurates) {
  auto sc = scenes::makeDeckScene("deck-desk");
  for (const bool curate : {false, true}) {
    DeckInputs in = sc->in;
    in.curate = curate;
    DeckView v;
    buildDeckView(&sc->model, in, v);
    DeckLayout l;
    layoutDeck(scenes::X4PRO_AREA, v, l);
    EXPECT_EQ(l.curateShown, curate);
    const int x = l.curate.x + l.curate.w / 2, y = l.curate.y + l.curate.h / 2;
    EXPECT_EQ(hitDeck(l, x, y), curate ? DeckHit::Curate : DeckHit::None);
    if (!curate) continue;
    EXPECT_GE(l.curate.w, TOUCH_MIN);
    EXPECT_LE(l.legend.right(), l.curate.x);
    EXPECT_LE(l.curate.right(), l.pin.x);
    RecordCanvas c;
    drawDeck(c, l, v);
    EXPECT_EQ(count(c, agentglyph::curate32), 1);
    DeckView off = v;
    off.curate = false;
    EXPECT_NE(urgentHash(off), urgentHash(v));
    // Lost: the cell goes with the other acts.
    buildDeckView(nullptr, in, v);
    layoutDeck(scenes::X4PRO_AREA, v, l);
    EXPECT_FALSE(l.curateShown);
  }
}

// Desk mode (PLAN 7.11): the pin shows only while a USB host is there and is underlined when on;
// the rows are one line with the name in ReadBold.
TEST(Deck, DeskModeIsOneLineRowsAndThePinUnderlined) {
  auto sc = scenes::makeDeckScene("deck-desk");
  RecordCanvas c;
  DeckView v;
  DeckLayout l;
  scenes::drawDeckScene(*sc, c, &v, &l);
  ASSERT_TRUE(l.pinShown);
  EXPECT_GE(l.pin.w, TOUCH_MIN);
  EXPECT_EQ(hitDeck(l, l.pin.x + l.pin.w / 2, l.pin.y + l.pin.h / 2), DeckHit::Pin);
  bool underline = false;
  for (const auto& op : c.ops()) {
    underline |=
        op.kind == Kind::Fill && op.box.h == agentui::W_HEAVY && op.box.w == agentui::GLYPH_M && l.pin.encloses(op.box);
  }
  EXPECT_TRUE(underline);
  EXPECT_EQ(count(c, agentglyph::pin32), 1);
  ASSERT_EQ(l.rowCount, 5);
  for (int i = 0; i < l.rowCount; ++i) {
    EXPECT_EQ(l.rows[i].row.h, agentui::ROW1_H);
    for (const auto& op : c.ops()) {
      if (op.kind != Kind::Text || !l.rows[i].row.encloses(op.box)) continue;
      EXPECT_EQ(op.font, Font::ReadBold) << op.text;
    }
  }
  // The lead is the same as off Desk mode.
  DeckInputs off = sc->in;
  off.desk = DeskPin::Off;
  DeckView ov;
  buildDeckView(&sc->model, off, ov);
  DeckLayout ol;
  layoutDeck(scenes::X4PRO_AREA, ov, ol);
  EXPECT_TRUE(ol.lead.y == l.lead.y && ol.lead.h == l.lead.h);
  EXPECT_EQ(ol.rows[0].row.h, agentui::ROW_H);
  RecordCanvas oc;
  drawDeck(oc, ol, ov);
  EXPECT_EQ(count(oc, agentglyph::pin32), 1);
  for (const auto& op : oc.ops()) {
    EXPECT_FALSE(op.kind == Kind::Fill && op.box.h == agentui::W_HEAVY && ol.pin.encloses(op.box));
  }
  // The pin's state is cosmetic, not urgent: the activity repaints it on the tap itself.
  EXPECT_EQ(urgentHash(v), urgentHash(ov));
  EXPECT_NE(allHash(v), allHash(ov));
  // Off the cable: no pin, and its cell takes no tap.
  DeckView none;
  sc->in.desk = DeskPin::None;
  buildDeckView(&sc->model, sc->in, none);
  layoutDeck(scenes::X4PRO_AREA, none, l);
  EXPECT_FALSE(l.pinShown);
  EXPECT_EQ(hitDeck(l, l.pin.x + l.pin.w / 2, l.pin.y + l.pin.h / 2), DeckHit::None);
}

// ---- The dock's trust rule (core docs/design/GAUGES.md section 2), unchanged in meaning.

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
  // In the view: no usage at all draws both tracks empty with their labels, no figure and no "0",
  // and the usage cell opens nothing (audit P1-1: Gauges would be blank).
  Model m;
  fill(m, 2);
  DeckView v;
  buildDeckView(&m, liveInputs(&none), v);
  DeckLayout l;
  layoutDeck(scenes::X4PRO_AREA, v, l);
  RecordCanvas c;
  drawDeck(c, l, v);
  int labels = 0;
  int tracks = 0;
  for (const auto& op : c.ops()) {
    if (!op.box.overlaps(l.usage)) continue;
    labels += op.kind == Kind::Text;
    if (op.kind == Kind::Text) {
      EXPECT_TRUE(op.text == "5h" || op.text == "wk") << op.text;
    }
    if (op.kind == Kind::Fill) {
      EXPECT_EQ(op.box.h, agentui::W_LINE);  // the track alone: no fill, no tick
      ++tracks;
    }
    EXPECT_NE(op.kind, Kind::Hatch);
  }
  EXPECT_EQ(labels, 2);
  EXPECT_EQ(tracks, 2);
  EXPECT_FALSE(l.dockLive);
  EXPECT_EQ(hitDeck(l, l.usage.x + 40, l.usage.y + 20), DeckHit::None);
  // A reading not trusted: the same empty tracks, but the cell opens Gauges.
  agentlink::Usage stale = scenes::freshUsage();
  stale.at = NOW - USAGE_STALE_S;
  buildDeckView(&m, liveInputs(&stale), v);
  EXPECT_EQ(v.usage[0].state, DockState::Unknown);
  EXPECT_EQ(v.usage[0].fill, -1);
  layoutDeck(scenes::X4PRO_AREA, v, l);
  EXPECT_EQ(hitDeck(l, l.usage.x + 40, l.usage.y + 20), DeckHit::Dock);
  // With a reading it opens Gauges.
  const agentlink::Usage fresh = scenes::freshUsage();
  buildDeckView(&m, liveInputs(&fresh), v);
  layoutDeck(scenes::X4PRO_AREA, v, l);
  EXPECT_EQ(hitDeck(l, l.usage.x + 40, l.usage.y + 20), DeckHit::Dock);
}

TEST(Dock, AWindowThatRunsOutShowsItsTailToTheTracksEnd) {
  const auto sc = scenes::makeDeckScene("deck-done-tall");  // the week runs out
  RecordCanvas c;
  DeckView v;
  DeckLayout l;
  scenes::drawDeckScene(*sc, c, &v, &l);
  EXPECT_EQ(v.usage[1].state, DockState::RunsOut);
  int tails = 0;
  for (const auto& op : c.ops()) {
    if (op.kind != Kind::Hatch || !l.usageTrack[1].encloses(op.box)) continue;
    ++tails;
    EXPECT_EQ(op.box.right(), l.usageTrack[1].right());
  }
  EXPECT_EQ(tails, 1);
}

// The user test (H12): a request that left the reader for the PC is marked as the PC's, and the
// lead's first content after it showed empty repaints once.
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
  ASSERT_TRUE(v.hasLead);
  EXPECT_EQ(v.lead.sid, 1u);
  EXPECT_TRUE(v.lead.onPc);
  EXPECT_EQ(v.lead.pcWhy, AL_CLEAR_WHY_EXPIRED);
  RecordCanvas c;
  DeckLayout l;
  layoutDeck(scenes::X4PRO_AREA, v, l);
  drawDeck(c, l, v);
  EXPECT_TRUE(c.inside(scenes::X4PRO_AREA));
  EXPECT_EQ(count(c, agentglyph::monitor24), 1);
  const std::vector<std::string> texts = c.texts();
  EXPECT_EQ(std::count(texts.begin(), texts.end(), std::string("Answer on PC")), 1);
  // Issue #6: the clear ran (no attention held), so the 48 px lead glyph must not still read
  // "needs you" (State::Wait) once the request has already left for the PC.
  EXPECT_EQ(v.lead.state, State::Work);
  EXPECT_EQ(count(c, stateGlyph<48>(State::Wait)), 0);
  EXPECT_EQ(count(c, stateGlyph<48>(State::Work)), 1);
}

// The bench: after Allow on the reader the daemon kept the session in input with no request until
// its next hook event, and Home showed Blot's "!" and "Answer on PC" for 14 minutes. A session whose
// last request was answered (here or on the PC) or withdrawn waits on nothing: no PC mark, no alert.
TEST(DeckUserTest, AnAnsweredRequestLeavesNothingForThePc) {
  Model m;
  fill(m, 2);
  agentlink::Session* s = m.sessionFor(1, false, 0);
  ASSERT_NE(s, nullptr);
  s->state = AL_SESS_STATE_INPUT;
  s->answered = true;  // the clear said answered: the input state is stale
  DeckInputs in = liveInputs();
  in.onPc = "Answer on PC";
  DeckView v;
  buildDeckView(&m, in, v);
  ASSERT_TRUE(v.hasLead);
  EXPECT_EQ(v.lead.sid, 1u);
  EXPECT_FALSE(v.lead.onPc);
  EXPECT_EQ(v.lead.state, State::Work);
  EXPECT_NE(moodOf(m), Mood::Alert);
  RecordCanvas c;
  DeckLayout l;
  layoutDeck(scenes::X4PRO_AREA, v, l);
  drawDeck(c, l, v);
  EXPECT_EQ(count(c, agentglyph::monitor24), 0);
  const std::vector<std::string> texts = c.texts();
  EXPECT_EQ(std::count(texts.begin(), texts.end(), std::string("Answer on PC")), 0);
  // Never held here (or expired, handed back): it still waits on the PC.
  s->answered = false;
  buildDeckView(&m, in, v);
  EXPECT_TRUE(v.lead.onPc);
  EXPECT_EQ(moodOf(m), Mood::Alert);
}

TEST(DeckUserTest, TheLeadsFirstContentIsUrgentOnce) {
  Model m;
  fill(m, 2);
  DeckView v;
  buildDeckView(&m, liveInputs(), v);
  EXPECT_FALSE(leadHasContent(v.lead));
  const uint32_t before = urgentHash(v);
  v.leadFilled = v.lead.sid;  // the activity's latch: the lead showed content
  EXPECT_NE(urgentHash(v), before);
  snprintf(m.sessionFor(1, false, 0)->sum, 20, "Reading the code");
  buildDeckView(&m, liveInputs(), v);
  EXPECT_TRUE(leadHasContent(v.lead));
}

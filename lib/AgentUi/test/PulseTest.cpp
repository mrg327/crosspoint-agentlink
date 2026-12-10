#include <AgentUi/Kinds.h>
#include <AgentUi/Pulse.h>
#include <gtest/gtest.h>

#include "DeckScenes.h"
#include "PulseScenes.h"
#include "RecordCanvas.h"
#include "Scenes.h"

using agentlink::Attention;
using agentlink::Model;
using agentlink::Session;
using namespace agentui;

namespace {

PulseInputs live() {
  PulseInputs in;
  in.linked = true;
  in.nowMs = scenes::NOW_MS;
  in.nowUnix = scenes::NOW;
  return in;
}

PulseView build(const Model& m, PulseMemory& mem, const PulseInputs& in = live()) {
  PulseView v;
  buildPulseView(&m, in, mem, v);
  return v;
}

Attention& request(Model& m, const uint32_t rid, const uint32_t sid, const uint32_t ageMs) {
  Attention& a = scenes::addRequest(m, rid, sid, AL_ATT_KIND_APPROVAL);
  a.arrivedMs = scenes::NOW_MS - ageMs;
  return a;
}

// A light as lib/hal's HalFrontlight behaves: brightness stored, applied only while lit.
class FakeLight final : public GlowLight {
 public:
  bool present() const override { return here; }
  bool isOn() const override { return lit; }
  uint8_t brightness() const override { return stored; }
  void setBrightness(const uint8_t p) override {
    stored = p;
    if (lit) shown = p;
  }
  void setOn(const bool on) override {
    lit = on;
    shown = on ? stored : 0;
  }
  bool here = true;
  bool lit = false;
  uint8_t stored = 40;
  uint8_t shown = 0;  // what the LEDs show
};

}  // namespace

// ---- The marks

TEST(Pulse, MarkForEveryState) {
  Session s;
  Pip p;
  s.state = AL_SESS_STATE_START;
  ASSERT_TRUE(pipOf(s, false, scenes::NOW, p));
  EXPECT_EQ(p, Pip::Working);
  s.state = AL_SESS_STATE_WORK;
  ASSERT_TRUE(pipOf(s, false, scenes::NOW, p));
  EXPECT_EQ(p, Pip::Working);
  s.state = AL_SESS_STATE_INPUT;
  ASSERT_TRUE(pipOf(s, true, scenes::NOW, p));
  EXPECT_EQ(p, Pip::NeedsYou);
  s.state = AL_SESS_STATE_IDLE;
  EXPECT_FALSE(pipOf(s, false, scenes::NOW, p));
  s.state = AL_SESS_STATE_ENDED;
  EXPECT_FALSE(pipOf(s, false, scenes::NOW, p));
  EXPECT_FALSE(pipOf(s, true, scenes::NOW, p));

  // Done and failed: a mark until seen.
  s.state = AL_SESS_STATE_DONE;
  s.seen = false;
  ASSERT_TRUE(pipOf(s, false, scenes::NOW, p));
  EXPECT_EQ(p, Pip::Finished);
  s.seen = true;
  EXPECT_FALSE(pipOf(s, false, scenes::NOW, p));
  s.state = AL_SESS_STATE_ERROR;
  s.seen = false;
  ASSERT_TRUE(pipOf(s, false, scenes::NOW, p));
  EXPECT_EQ(p, Pip::Failed);
  s.seen = true;
  EXPECT_FALSE(pipOf(s, false, scenes::NOW, p));

  // Snoozed: nothing until the snooze ends, a request included.
  s.state = AL_SESS_STATE_WORK;
  s.snz = scenes::NOW + 60;
  EXPECT_FALSE(pipOf(s, false, scenes::NOW, p));
  EXPECT_FALSE(pipOf(s, true, scenes::NOW, p));
  s.snz = scenes::NOW - 1;
  EXPECT_TRUE(pipOf(s, true, scenes::NOW, p));
  EXPECT_EQ(p, Pip::NeedsYou);
}

TEST(Pulse, PipsInDeckOrderWithAPlus) {
  Model m;
  PulseMemory mem;
  scenes::addSession(m, 1, "webapp", AL_SESS_STATE_WORK, 30);
  scenes::addSession(m, 2, "firmware", AL_SESS_STATE_IDLE, 30);
  Session& f = scenes::addSession(m, 3, "infra", AL_SESS_STATE_ERROR, 60);
  f.seen = false;
  scenes::addSession(m, 4, "notes", AL_SESS_STATE_INPUT, 10);
  request(m, 104, 4, 500).hush = true;  // not due yet, hushed: still a mark
  PulseView v = build(m, mem);
  EXPECT_EQ(v.kind, BannerKind::None);
  ASSERT_EQ(v.pipCount, 3);
  EXPECT_EQ(v.pips[0], Pip::NeedsYou);  // the rightmost: Deck order puts a request first
  EXPECT_EQ(v.pips[1], Pip::Failed);
  EXPECT_EQ(v.pips[2], Pip::Working);
  EXPECT_EQ(v.pipRid, 104u);
  EXPECT_EQ(v.pipSid, 4u);

  // Seven agents with marks: four pips are kept and the count says "+3".
  for (uint32_t sid = 10; sid < 14; ++sid) scenes::addSession(m, sid, "api", AL_SESS_STATE_WORK, sid);
  v = build(m, mem);
  ASSERT_EQ(v.pipCount, 7);
  EXPECT_EQ(v.pips[0], Pip::NeedsYou);
  EXPECT_EQ(v.pips[PULSE_PIPS - 1], Pip::Working);
  RecordCanvas c;
  drawPulse(c, scenes::X4PRO_AREA, v);
  int glyphs = 0;
  for (const auto& op : c.ops()) glyphs += op.kind == RecordCanvas::Kind::Glyph ? 1 : 0;
  EXPECT_EQ(glyphs, PULSE_PIPS);
  ASSERT_EQ(c.texts().size(), 1u);
  EXPECT_EQ(c.texts()[0], "+3");
  // Exactly four: no count.
  for (uint32_t sid = 11; sid < 14; ++sid) m.removeSession(sid);
  v = build(m, mem);
  ASSERT_EQ(v.pipCount, PULSE_PIPS);
  RecordCanvas four;
  drawPulse(four, scenes::X4PRO_AREA, v);
  EXPECT_TRUE(four.texts().empty());

  // The setting off, or no link: none.
  PulseInputs off = live();
  off.pips = false;
  EXPECT_EQ(build(m, mem, off).pipCount, 0);
  PulseInputs lost = live();
  lost.linked = false;
  EXPECT_EQ(build(m, mem, lost).pipCount, 0);
}

TEST(Pulse, TheHeadsAgentHasNoPipTheOthersDo) {
  Model m;
  PulseMemory mem;
  scenes::addSession(m, 1, "webapp", AL_SESS_STATE_INPUT, 5);
  scenes::addSession(m, 2, "firmware", AL_SESS_STATE_WORK, 5);
  request(m, 101, 1, 3000);
  const PulseView v = build(m, mem);
  EXPECT_EQ(v.kind, BannerKind::Request);
  ASSERT_EQ(v.pipCount, 1);
  EXPECT_EQ(v.pips[0], Pip::Working);
  EXPECT_EQ(v.pipRid, 0u);  // the head opens the request itself
  // Set aside (the library still can; the reader no longer does): the filled mark stays and a tap on
  // the head opens the request.
  mem.dismiss(101);
  const PulseView after = build(m, mem);
  EXPECT_EQ(after.kind, BannerKind::None);
  ASSERT_EQ(after.pipCount, 2);
  EXPECT_EQ(after.pips[0], Pip::NeedsYou);
  EXPECT_EQ(after.pipRid, 101u);
  EXPECT_NE(bannerHash(v), bannerHash(after));
  EXPECT_NE(pipsHash(v), pipsHash(after));
}

TEST(Pulse, AnotherRequestBehindTheHeadCostsNoRepaint) {
  // Audit P1-3: another request waiting shows as its agent's pip, which is not in the head's hash.
  Model m;
  PulseMemory mem;
  scenes::addSession(m, 1, "webapp", AL_SESS_STATE_INPUT, 5);
  scenes::addSession(m, 2, "firmware", AL_SESS_STATE_INPUT, 5);
  request(m, 101, 1, 3000);
  const PulseView one = build(m, mem);
  request(m, 102, 2, 3000);
  const PulseView two = build(m, mem);
  ASSERT_EQ(two.kind, BannerKind::Request);
  EXPECT_EQ(two.rid, one.rid);
  ASSERT_EQ(two.pipCount, 1);
  EXPECT_EQ(two.pips[0], Pip::NeedsYou);
  EXPECT_EQ(bannerHash(two), bannerHash(one));
  EXPECT_NE(pipsHash(two), pipsHash(one));
  // The strip a head-only paint shows holds the head and its pips: 48 px where it was 64.
  const Box area{0, 0, 480, 800};
  agentui::HeadLayout l;
  layoutPulse(area, l);
  EXPECT_LE(l.head.bottom(), area.y + PULSE_STRIP_H);
  EXPECT_EQ(PULSE_STRIP_H, 48);
}

// ---- When the page paints for the Pulse (PulseGate)

TEST(Pulse, ABookOpensWithOneRender) {
  // H10: the view taken as a book opens comes with its first page; the loop's polls after that render
  // find nothing new, so they ask for no second paint.
  Model m;
  PulseMemory mem;
  scenes::addSession(m, 1, "webapp", AL_SESS_STATE_INPUT, 5);
  scenes::addSession(m, 2, "firmware", AL_SESS_STATE_WORK, 5);
  request(m, 101, 1, 3000);
  const PulseView v = build(m, mem);
  ASSERT_EQ(v.kind, BannerKind::Request);
  PulseGate gate;
  const PulseStep opened = gate.offer(bannerHash(v), pipsHash(v), 1000, false, true);
  EXPECT_TRUE(opened.take);
  EXPECT_TRUE(opened.banner);
  EXPECT_FALSE(opened.paint);
  for (const uint32_t now : {1010u, 3400u, 9000u}) {
    const PulseStep later = gate.offer(bannerHash(v), pipsHash(v), now, true, false);
    EXPECT_FALSE(later.take);
    EXPECT_FALSE(later.paint);
  }
  // Without it, the first poll finds a banner that is new to the page and paints it again.
  PulseGate unopened;
  EXPECT_TRUE(unopened.offer(bannerHash(v), pipsHash(v), 3400, true, false).paint);
  // Nothing to show at all: the first poll still takes the empty view and paints its strip.
  PulseGate empty;
  const PulseView none;
  EXPECT_TRUE(empty.offer(bannerHash(none), pipsHash(none), 3400, true, false).paint);
}

TEST(Pulse, PipsRideAlongAndBannersSettle) {
  PulseView quiet;
  PulseView pips = quiet;
  pips.pips[0] = Pip::Working;
  pips.pipCount = 1;
  PulseView banner;
  banner.kind = BannerKind::Request;
  banner.rid = 101;
  banner.sid = 1;
  PulseGate gate;
  gate.offer(bannerHash(quiet), pipsHash(quiet), 1000, false, true);
  // A pip changes: taken for the next paint, no paint of its own.
  const PulseStep p = gate.offer(bannerHash(pips), pipsHash(pips), 2000, true, false);
  EXPECT_TRUE(p.take);
  EXPECT_TRUE(p.pips);
  EXPECT_FALSE(p.paint);
  // A banner comes: one strip paint.
  EXPECT_TRUE(gate.offer(bannerHash(banner), pipsHash(banner), 5000, true, false).paint);
  // It goes within 3 s: held, then painted once the floor has passed.
  EXPECT_FALSE(gate.offer(bannerHash(quiet), pipsHash(quiet), 6000, true, false).take);
  EXPECT_TRUE(gate.offer(bannerHash(quiet), pipsHash(quiet), 8000, true, false).paint);
  // Unsettled (a swipe, a screen closing over the page): at once.
  EXPECT_TRUE(gate.offer(bannerHash(banner), pipsHash(banner), 8100, false, false).paint);
  // A book opening over a change takes it without a paint and without holding the next one back
  // longer than the floor.
  const PulseStep o = gate.offer(bannerHash(quiet), pipsHash(quiet), 8200, true, true);
  EXPECT_TRUE(o.take);
  EXPECT_FALSE(o.paint);
  EXPECT_TRUE(gate.offer(bannerHash(banner), pipsHash(banner), 11200, true, false).paint);
}

// ---- When a request is due

TEST(Pulse, RequestDueAfterTwoSeconds) {
  Model m;
  PulseMemory mem;
  Session& s = scenes::addSession(m, 1, "webapp", AL_SESS_STATE_INPUT, 5);
  Attention& a = request(m, 101, 1, 1999);
  EXPECT_FALSE(requestDue(a, &s, scenes::NOW_MS, scenes::NOW));
  EXPECT_EQ(build(m, mem).kind, BannerKind::None);
  a.arrivedMs = scenes::NOW_MS - PULSE_DELAY_MS;
  EXPECT_TRUE(requestDue(a, &s, scenes::NOW_MS, scenes::NOW));
  PulseView v = build(m, mem);
  EXPECT_EQ(v.kind, BannerKind::Request);
  EXPECT_EQ(v.rid, 101u);
  EXPECT_EQ(v.sid, 1u);
  EXPECT_STREQ(v.name, "webapp");

  // Hushed: the user is at its terminal.
  a.hush = true;
  EXPECT_FALSE(requestDue(a, &s, scenes::NOW_MS, scenes::NOW));
  EXPECT_EQ(build(m, mem).kind, BannerKind::None);
  a.hush = false;
  // Snoozed.
  s.snz = scenes::NOW + 1800;
  EXPECT_FALSE(requestDue(a, &s, scenes::NOW_MS, scenes::NOW));
  EXPECT_EQ(build(m, mem).kind, BannerKind::None);
  s.snz = 0;
  // Dismissed: no banner, the mark only.
  mem.dismiss(101);
  v = build(m, mem);
  EXPECT_EQ(v.kind, BannerKind::None);
  EXPECT_EQ(v.pipRid, 101u);
  // Gone: the dismissal is forgotten.
  m.clearAttention(101);
  build(m, mem);
  EXPECT_FALSE(mem.isDismissed(101));
}

TEST(Pulse, RequestBeforeFinishAndThePips) {
  Model m;
  PulseMemory mem;
  Session& d = scenes::addSession(m, 3, "infra", AL_SESS_STATE_DONE, 5);
  d.finished = 1;
  d.seen = false;
  scenes::addSession(m, 1, "webapp", AL_SESS_STATE_INPUT, 5);
  scenes::addSession(m, 2, "notes", AL_SESS_STATE_INPUT, 5);
  request(m, 101, 1, 3000);
  scenes::addRequest(m, 102, 2, AL_ATT_KIND_QUESTION).arrivedMs = scenes::NOW_MS - 2500;
  PulseView v = build(m, mem);
  EXPECT_EQ(v.kind, BannerKind::Request);
  EXPECT_EQ(v.rid, 101u);
  ASSERT_EQ(v.pipCount, 2);  // the question and the finish, as pips
  EXPECT_EQ(v.pips[0], Pip::NeedsYou);
  mem.dismiss(101);
  v = build(m, mem);
  EXPECT_EQ(v.rid, 102u);
  mem.dismiss(102);
  v = build(m, mem);
  EXPECT_EQ(v.kind, BannerKind::Done);
  EXPECT_EQ(v.sid, 3u);
}

TEST(Pulse, FinishWantedRules) {
  Model m;
  PulseMemory mem;
  Session& s = scenes::addSession(m, 3, "infra", AL_SESS_STATE_DONE, 5);
  EXPECT_FALSE(finishWanted(s, mem, scenes::NOW));  // first seen finished: no finish watched
  s.finished = 2;
  s.seen = false;
  EXPECT_TRUE(finishWanted(s, mem, scenes::NOW));
  s.hush = true;
  EXPECT_FALSE(finishWanted(s, mem, scenes::NOW));
  s.hush = false;
  s.seen = true;
  EXPECT_FALSE(finishWanted(s, mem, scenes::NOW));
  s.seen = false;
  s.snz = scenes::NOW + 10;
  EXPECT_FALSE(finishWanted(s, mem, scenes::NOW));
  s.snz = 0;
  mem.hideDone(2);
  EXPECT_FALSE(finishWanted(s, mem, scenes::NOW));
  EXPECT_EQ(build(m, mem).kind, BannerKind::None);
  // The most recent finish takes the banner; an error has its own look.
  mem = PulseMemory{};
  Session& e = scenes::addSession(m, 4, "notes", AL_SESS_STATE_ERROR, 5);
  e.finished = 3;
  e.seen = false;
  const PulseView v = build(m, mem);
  EXPECT_EQ(v.kind, BannerKind::Error);
  EXPECT_EQ(v.sid, 4u);
  // Its head says the turn's summary, never the error's text (REFINE 6.9: the error's prose goes;
  // Focus shows it), and nothing under privacy meta.
  snprintf(e.er, sizeof(e.er), "%s", "API Error: 529 Overloaded");
  snprintf(e.sum, sizeof(e.sum), "%s", "Migrate the notes index");
  PulseInputs full = live();
  full.privacy = AL_PRIVACY_FULL;
  const PulseView withText = build(m, mem, full);
  EXPECT_STREQ(withText.title, "Migrate the notes index");
  PulseInputs meta = live();
  meta.privacy = AL_PRIVACY_META;
  EXPECT_STREQ(build(m, mem, meta).title, "");
  EXPECT_NE(bannerHash(withText), bannerHash(v));
}

// ---- The running head (REFINE 6.9)

// The user test: the marks sat over the book's first line. The head has its own band at the top of
// the page, 32 px where the banner's was 52, and the book's first line starts under it at the
// reader's smallest margin.
TEST(Pulse, TheFirstLineNeverLiesUnderTheHead) {
  EXPECT_EQ(PULSE_BAND_H, 32);
  EXPECT_EQ(PULSE_HEAD_H, 32);
  agentui::HeadLayout l;
  layoutPulse(scenes::X4PRO_AREA, l);
  EXPECT_EQ(l.head.h, PULSE_HEAD_H);
  EXPECT_EQ(l.head.y, scenes::X4PRO_AREA.y);
  // EpubReaderActivity: marginTop = the viewable top + screenMargin + agentbanner::band().
  for (int margin = 0; margin <= scenes::BOOK_MARGIN_MIN; ++margin) {
    EXPECT_GE(scenes::X4PRO_AREA.y + margin + PULSE_BAND_H, l.head.bottom());
  }
  for (const std::string& name : scenes::pulseSceneNames()) {
    SCOPED_TRACE(name);
    auto sc = scenes::makePulseScene(name);
    ASSERT_NE(sc, nullptr);
    if (!sc->in.pips) continue;  // the marks off keep no band: the head lies over the top line
    RecordCanvas c;
    PulseView v;
    scenes::drawPulseScene(*sc, c, &v);
    RecordCanvas head;
    drawPulse(head, scenes::X4PRO_AREA, v);
    const Box text = scenes::bookText(*sc);
    EXPECT_GE(text.y, l.head.bottom() + scenes::BOOK_MARGIN_MIN);
    for (const auto& op : head.ops()) {
      if (op.ink) EXPECT_LE(op.box.bottom(), text.y) << op.text;
    }
  }
}

// A page turn with the head up draws the page and the head in one pass (the reader's render calls
// agentbanner::draw() after the page), and the polls after it ask for no paint of their own.
TEST(Pulse, APageTurnDrawsTheHeadWithThePageInOnePass) {
  auto sc = scenes::makePulseScene("pulse-request");
  RecordCanvas page;
  PulseView v;
  scenes::drawPulseScene(*sc, page, &v);
  ASSERT_EQ(v.kind, BannerKind::Request);
  int lines = 0;
  bool name = false;
  for (const auto& op : page.ops()) {
    if (op.kind == RecordCanvas::Kind::Text && op.font == Font::Read) ++lines;
    name = name || (op.kind == RecordCanvas::Kind::Text && op.text == "webapp");
  }
  EXPECT_GT(lines, 10);
  EXPECT_TRUE(name);
  PulseGate gate;
  EXPECT_TRUE(gate.offer(bannerHash(v), pipsHash(v), 5000, true, false).paint);  // the head came: 1 strip
  // The page turns at 5 s, 6 s, 20 s: the same view, nothing to take, no strip paint.
  for (const uint32_t now : {5000u, 6000u, 20000u}) {
    const PulseView again = [&] {
      PulseView out;
      buildPulseView(&sc->model, sc->in, sc->memory, out);
      return out;
    }();
    EXPECT_FALSE(gate.offer(bannerHash(again), pipsHash(again), now, true, false).take);
  }
}

// A request while reading costs two strip paints: it comes, it goes. The gate keeps them 3 s apart.
TEST(Pulse, ARequestCostsTwoStripPaints) {
  Model m;
  PulseMemory mem;
  scenes::addSession(m, 1, "webapp", AL_SESS_STATE_WORK, 5);
  PulseGate gate;
  int paints = 0;
  PulseView v = build(m, mem);
  gate.offer(bannerHash(v), pipsHash(v), 0, false, true);  // the book opens with it
  scenes::addSession(m, 1, "webapp", AL_SESS_STATE_INPUT, 5);
  request(m, 101, 1, 3000);
  v = build(m, mem);
  paints += gate.offer(bannerHash(v), pipsHash(v), 10000, true, false).paint ? 1 : 0;
  m.clearAttention(101);
  v = build(m, mem);
  ASSERT_EQ(v.kind, BannerKind::None);
  EXPECT_FALSE(gate.offer(bannerHash(v), pipsHash(v), 11000, true, false).take);  // within 3 s: held
  paints += gate.offer(bannerHash(v), pipsHash(v), 13000, true, false).paint ? 1 : 0;
  EXPECT_EQ(paints, 2);
}

TEST(Pulse, TouchOnTheHead) {
  const Box area = scenes::X4PRO_AREA;
  const int under = area.y + PULSE_HEAD_H;  // the page's first row
  PulseView req;
  req.kind = BannerKind::Request;
  req.rid = 101;
  req.sid = 1;
  // A tap on the head, from the panel's edge to its bottom, across the width: Focus.
  for (const int y : {0, area.y, under - 1}) {
    EXPECT_EQ(pulseTouch(area, req, PulseGesture::Tap, area.x + 4, y), PulseAct::Open) << y;
    EXPECT_EQ(pulseTouch(area, req, PulseGesture::Tap, area.right() - 4, y), PulseAct::Open) << y;
  }
  // Under the band, the page's.
  EXPECT_EQ(pulseTouch(area, req, PulseGesture::Tap, area.x + 100, under), PulseAct::None);
  // A request's head does not go on a swipe.
  EXPECT_EQ(pulseTouch(area, req, PulseGesture::SwipeUp, 200, area.y + 10), PulseAct::None);
  EXPECT_EQ(pulseTouch(area, req, PulseGesture::SwipeSide, 200, area.y + 10), PulseAct::None);
  // A done or failed head goes on a swipe up or sideways that starts on it or just under it.
  for (const BannerKind k : {BannerKind::Done, BannerKind::Error}) {
    PulseView done;
    done.kind = k;
    done.sid = 3;
    done.finished = 4;
    EXPECT_EQ(pulseTouch(area, done, PulseGesture::Tap, 200, area.y + 10), PulseAct::Open);
    EXPECT_EQ(pulseTouch(area, done, PulseGesture::SwipeUp, 200, area.y + 10), PulseAct::Dismiss);
    EXPECT_EQ(pulseTouch(area, done, PulseGesture::SwipeSide, 200, under + PULSE_SWIPE_SLOP - 1), PulseAct::Dismiss);
    EXPECT_EQ(pulseTouch(area, done, PulseGesture::SwipeUp, 200, under + PULSE_SWIPE_SLOP), PulseAct::None);
  }
  // The pips alone: a tap opens a needs-you pip's request, else it is the page's.
  PulseView quiet;
  quiet.pips[0] = Pip::Working;
  quiet.pipCount = 1;
  EXPECT_EQ(pulseTouch(area, quiet, PulseGesture::Tap, 400, area.y + 10), PulseAct::None);
  quiet.pips[0] = Pip::NeedsYou;
  quiet.pipRid = 106;
  quiet.pipSid = 6;
  EXPECT_EQ(pulseTouch(area, quiet, PulseGesture::Tap, 400, area.y + 10), PulseAct::Open);
  EXPECT_EQ(pulseTouch(area, quiet, PulseGesture::SwipeUp, 400, area.y + 10), PulseAct::None);
}

// ---- Drawing

TEST(Pulse, ScenesDrawTheHeadOrThePipsAlone) {
  agentui::HeadLayout l;
  layoutPulse(scenes::X4PRO_AREA, l);
  const Box strip{scenes::X4PRO_AREA.x, scenes::X4PRO_AREA.y, scenes::X4PRO_AREA.w, PULSE_STRIP_H};
  for (const std::string& name : scenes::pulseSceneNames()) {
    SCOPED_TRACE(name);
    auto sc = scenes::makePulseScene(name);
    ASSERT_NE(sc, nullptr);
    RecordCanvas page;
    PulseView v;
    scenes::drawPulseScene(*sc, page, &v);
    RecordCanvas c;
    drawPulse(c, scenes::X4PRO_AREA, v);
    // Ink inside the head; with the marks off, the white under it to the strip's foot.
    for (const auto& op : c.ops()) EXPECT_TRUE((op.ink ? l.head : strip).encloses(op.box)) << op.text;
    bool rule = false;
    int glyphs = 0;
    for (const auto& op : c.ops()) {
      rule = rule || (op.kind == RecordCanvas::Kind::Fill && op.ink && op.box.y == l.rule.y && op.box.w == l.rule.w);
      if (op.kind == RecordCanvas::Kind::Glyph) {
        ++glyphs;
        EXPECT_TRUE(op.glyph->size == agentui::GLYPH_S || op.glyph->size == agentui::PIP) << op.glyph->size;
      }
    }
    if (v.kind == BannerKind::None) {
      // Quiet: the pips alone at the right, no rule, no words.
      EXPECT_FALSE(rule);
      if (v.pipCount > 0) EXPECT_TRUE(l.pips.encloses(c.ops().back().box));
      for (const std::string& t : c.texts()) EXPECT_EQ(t[0], '+');
    } else {
      // The head: one 24 px state glyph, the name and the title, the pips, a hairline. No frame, no
      // black tab, no kind glyph, no chevron, no figures.
      EXPECT_TRUE(rule);
      int frames = 0;
      for (const auto& op : c.ops())
        frames += op.kind == RecordCanvas::Kind::Frame || op.kind == RecordCanvas::Kind::RoundFrame ? 1 : 0;
      EXPECT_EQ(frames, 0);
      int states = 0;
      for (const auto& op : c.ops())
        states += op.kind == RecordCanvas::Kind::Glyph && op.glyph->size == agentui::GLYPH_S ? 1 : 0;
      EXPECT_EQ(states, 1);
      EXPECT_EQ(glyphs, 1 + (v.pipCount < PULSE_PIPS ? v.pipCount : PULSE_PIPS));
      for (const std::string& t : c.texts()) {
        EXPECT_TRUE(t == v.name || t[0] == '+' || (v.title[0] && std::string(v.title).find(t.substr(0, 3)) == 0)) << t;
      }
    }
  }
}

TEST(Pulse, HeadLooks) {
  struct Want {
    const char* scene;
    const agentglyph::Glyph* state;
    const char* title;
  };
  const Want wants[] = {
      {"pulse-request", &agentglyph::wait24, "Run shell command"},
      {"pulse-done", &agentglyph::done24, "Fix the flaky upload test"},
      {"pulse-error", &agentglyph::error24, "Migrate the notes index"},
  };
  for (const Want& w : wants) {
    SCOPED_TRACE(w.scene);
    auto sc = scenes::makePulseScene(w.scene);
    sc->in.privacy = AL_PRIVACY_FULL;
    RecordCanvas c;
    PulseView v;
    scenes::drawPulseScene(*sc, c, &v);
    bool state = false, title = false, nameBold = false;
    for (const auto& op : c.ops()) {
      state = state || (op.kind == RecordCanvas::Kind::Glyph && op.glyph == w.state);
      // The title in Fine, whole or cut at its end to the room.
      title = title || (op.kind == RecordCanvas::Kind::Text && op.font == Font::Fine && op.text.size() > 4 &&
                        std::string(w.title).compare(0, 4, op.text, 0, 4) == 0);
      nameBold = nameBold || (op.kind == RecordCanvas::Kind::Text && op.font == Font::FineBold && op.text == v.name);
      EXPECT_NE(op.text, "API Error: 529 Overloaded");
    }
    EXPECT_TRUE(state);
    EXPECT_TRUE(title);
    EXPECT_TRUE(nameBold);
  }
  // More requests: their agents are pips (needs you), not a "+2" pill.
  auto more = scenes::makePulseScene("pulse-request-more");
  RecordCanvas c;
  PulseView v;
  scenes::drawPulseScene(*more, c, &v);
  ASSERT_EQ(v.pipCount, 3);
  int waiting = 0;
  for (const auto& op : c.ops())
    waiting += op.kind == RecordCanvas::Kind::Glyph && op.glyph == &agentglyph::wait16 ? 1 : 0;
  EXPECT_EQ(waiting, 2);
  // The marks off: no pips in the head, which still shows.
  auto overlay = scenes::makePulseScene("pulse-overlay");
  RecordCanvas o;
  PulseView ov;
  scenes::drawPulseScene(*overlay, o, &ov);
  EXPECT_EQ(ov.kind, BannerKind::Request);
  EXPECT_EQ(ov.pipCount, 0);
}

// ---- Glow

TEST(Glow, RequestPulsesTwiceWithTheLightOn) {
  FakeLight light;
  light.lit = true;
  light.stored = 40;
  light.shown = 40;
  GlowPulse g;
  g.start(GlowPattern::Request, light, 0);
  EXPECT_EQ(light.shown, 75);
  g.tick(light, 100);
  EXPECT_EQ(light.shown, 75);
  g.tick(light, 150);
  EXPECT_EQ(light.shown, 40);
  g.tick(light, 300);
  EXPECT_EQ(light.shown, 75);
  g.tick(light, 450);
  EXPECT_EQ(light.shown, 40);
  EXPECT_FALSE(g.active());
  EXPECT_TRUE(light.lit);
  EXPECT_EQ(light.stored, 40);

  // Above 60 a pulse lowers it.
  light.setBrightness(80);
  g.start(GlowPattern::Finish, light, 1000);
  EXPECT_EQ(light.shown, 45);
  g.tick(light, 1299);
  EXPECT_EQ(light.shown, 45);
  g.tick(light, 1300);
  EXPECT_EQ(light.shown, 80);
  EXPECT_FALSE(g.active());
}

TEST(Glow, DarkLightLitAndPutOut) {
  FakeLight light;
  light.stored = 70;
  GlowPulse g;
  g.start(GlowPattern::Tick, light, 0);
  EXPECT_TRUE(light.lit);
  EXPECT_EQ(light.shown, GLOW_DARK);
  g.tick(light, 79);
  EXPECT_TRUE(light.lit);
  g.tick(light, 80);
  EXPECT_FALSE(light.lit);
  EXPECT_EQ(light.shown, 0);
  EXPECT_EQ(light.stored, 70);  // the stored brightness is back
  EXPECT_FALSE(g.active());
}

TEST(Glow, UserChangeStopsAndRestoresNothing) {
  FakeLight light;
  light.lit = true;
  light.stored = 30;
  light.shown = 30;
  GlowPulse g;
  g.start(GlowPattern::Request, light, 0);
  light.setBrightness(90);  // the user moves the slider mid-pulse
  g.tick(light, 150);
  EXPECT_FALSE(g.active());
  EXPECT_EQ(light.shown, 90);
  EXPECT_EQ(g.interrupted(), 1u);
  // A dark light lit by a pulse, then switched on by the user at its own brightness: stays.
  FakeLight dark;
  dark.stored = 50;
  g.start(GlowPattern::Request, dark, 1000);
  dark.setBrightness(50);
  g.tick(dark, 1150);
  EXPECT_FALSE(g.active());
  EXPECT_TRUE(dark.lit);
  EXPECT_EQ(dark.shown, 50);
  // Switched off by the user mid-pulse: off, and the stored brightness is not the pulse's.
  FakeLight off;
  off.stored = 50;
  g.start(GlowPattern::Finish, off, 2000);
  off.setOn(false);
  g.tick(off, 2010);
  EXPECT_FALSE(g.active());
  EXPECT_FALSE(off.lit);
  EXPECT_EQ(off.stored, 50);
  // A lit light switched off by the user mid-pulse: off, at its own brightness.
  FakeLight on;
  on.lit = true;
  on.stored = 50;
  g.start(GlowPattern::Finish, on, 3000);
  on.setOn(false);
  g.tick(on, 3010);
  EXPECT_FALSE(g.active());
  EXPECT_FALSE(on.lit);
  EXPECT_EQ(on.stored, 50);
}

// The way to sleep switches the light off before the pulse is cancelled: the brightness is put back.
TEST(Glow, CancelAfterTheLightWentOff) {
  FakeLight light;
  light.lit = true;
  light.stored = 50;
  GlowPulse g;
  g.start(GlowPattern::Request, light, 0);
  EXPECT_EQ(light.stored, 85);
  light.setOn(false);
  g.cancel(light);
  EXPECT_FALSE(g.active());
  EXPECT_FALSE(light.lit);
  EXPECT_EQ(light.stored, 50);
  // A dark light the pulse lit, cancelled while lit: out again, its brightness back.
  FakeLight dark;
  dark.stored = 70;
  g.start(GlowPattern::Finish, dark, 100);
  g.cancel(dark);
  EXPECT_FALSE(dark.lit);
  EXPECT_EQ(dark.stored, 70);
}

TEST(Glow, NoLightNoPulseAndOneAtATime) {
  FakeLight none;
  none.here = false;
  GlowPulse g;
  g.start(GlowPattern::Request, none, 0);
  EXPECT_FALSE(g.active());
  EXPECT_FALSE(none.lit);
  // A tick asked for during a pulse runs after it.
  FakeLight light;
  g.start(GlowPattern::Finish, light, 0);
  g.start(GlowPattern::Tick, light, 10);
  g.tick(light, 300);
  EXPECT_TRUE(g.active());
  EXPECT_TRUE(light.lit);
  g.tick(light, 380);
  EXPECT_FALSE(g.active());
  EXPECT_FALSE(light.lit);
  // Cancelled on the way to sleep: put back.
  g.start(GlowPattern::Request, light, 1000);
  g.cancel(light);
  EXPECT_FALSE(g.active());
  EXPECT_FALSE(light.lit);
  EXPECT_EQ(light.stored, 40);
}

TEST(Glow, WatchAsksOncePerRequestAndFinish) {
  Model m;
  GlowWatch w;
  GlowInputs in;
  in.linked = true;
  in.nowMs = scenes::NOW_MS;
  in.nowUnix = scenes::NOW;
  scenes::addSession(m, 1, "webapp", AL_SESS_STATE_INPUT, 5);
  Attention& a = request(m, 101, 1, 1000);
  EXPECT_EQ(w.update(&m, in), GlowPattern::None);  // not due yet
  a.arrivedMs = scenes::NOW_MS - 2000;
  EXPECT_EQ(w.update(&m, in), GlowPattern::Request);
  EXPECT_EQ(w.update(&m, in), GlowPattern::None);  // once
  // Hushed or snoozed: never.
  request(m, 102, 1, 5000).hush = true;
  EXPECT_EQ(w.update(&m, in), GlowPattern::None);

  // A finish: only with glow 2, or when it was armed to notify.
  Session& d = scenes::addSession(m, 3, "infra", AL_SESS_STATE_DONE, 5);
  d.finished = 1;
  d.seen = false;
  EXPECT_EQ(w.update(&m, in), GlowPattern::None);
  d.finished = 2;
  d.ntf = true;
  EXPECT_EQ(w.update(&m, in), GlowPattern::Finish);
  d.ntf = false;
  d.finished = 3;
  in.mode = GLOW_ALL;
  EXPECT_EQ(w.update(&m, in), GlowPattern::Finish);
  EXPECT_EQ(w.update(&m, in), GlowPattern::None);
}

TEST(Glow, SilentUnderAlertSilentQuietHoursAndOff) {
  for (int k = 0; k < 3; ++k) {
    SCOPED_TRACE(k);
    Model m;
    GlowWatch w;
    GlowInputs in;
    in.linked = true;
    in.mode = GLOW_ALL;
    in.nowMs = scenes::NOW_MS;
    in.nowUnix = scenes::NOW;
    if (k == 0) in.alert = AL_ALERT_MODE_SILENT;
    if (k == 1) in.quietUntil = scenes::NOW + 600;
    if (k == 2) in.mode = GLOW_OFF;
    scenes::addSession(m, 1, "webapp", AL_SESS_STATE_INPUT, 5);
    request(m, 101, 1, 3000);
    Session& d = scenes::addSession(m, 3, "infra", AL_SESS_STATE_DONE, 5);
    d.finished = 1;
    d.seen = false;
    EXPECT_EQ(w.update(&m, in), GlowPattern::None);
    // Taken while silent: no pulse later either.
    in.alert = AL_ALERT_MODE_FULL;
    in.quietUntil = 0;
    in.mode = GLOW_ALL;
    EXPECT_EQ(w.update(&m, in), GlowPattern::None);
  }
  // Quiet hours that ended: pulses again.
  Model m;
  GlowWatch w;
  GlowInputs in;
  in.linked = true;
  in.nowMs = scenes::NOW_MS;
  in.nowUnix = scenes::NOW;
  in.quietUntil = scenes::NOW - 1;
  scenes::addSession(m, 1, "webapp", AL_SESS_STATE_INPUT, 5);
  request(m, 101, 1, 3000);
  EXPECT_EQ(w.update(&m, in), GlowPattern::Request);
}

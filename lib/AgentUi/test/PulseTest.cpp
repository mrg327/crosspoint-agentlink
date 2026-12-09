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

  // Seven agents with marks: the sixth turns into a plus.
  for (uint32_t sid = 10; sid < 14; ++sid) scenes::addSession(m, sid, "api", AL_SESS_STATE_WORK, sid);
  v = build(m, mem);
  ASSERT_EQ(v.pipCount, MAX_PIPS);
  EXPECT_EQ(v.pips[MAX_PIPS - 1], Pip::More);
  // Exactly six: no plus.
  m.removeSession(13);
  v = build(m, mem);
  ASSERT_EQ(v.pipCount, MAX_PIPS);
  EXPECT_EQ(v.pips[MAX_PIPS - 1], Pip::Working);

  // The setting off, or no link: none.
  PulseInputs off = live();
  off.pips = false;
  EXPECT_EQ(build(m, mem, off).pipCount, 0);
  PulseInputs lost = live();
  lost.linked = false;
  EXPECT_EQ(build(m, mem, lost).pipCount, 0);
}

TEST(Pulse, NoPipsUnderABanner) {
  Model m;
  PulseMemory mem;
  scenes::addSession(m, 1, "webapp", AL_SESS_STATE_INPUT, 5);
  scenes::addSession(m, 2, "firmware", AL_SESS_STATE_WORK, 5);
  request(m, 101, 1, 3000);
  const PulseView v = build(m, mem);
  EXPECT_EQ(v.kind, BannerKind::Request);
  EXPECT_EQ(v.pipCount, 0);
  // Swiped away: the filled mark stays and a tap on it opens the request.
  mem.dismiss(101);
  const PulseView after = build(m, mem);
  EXPECT_EQ(after.kind, BannerKind::None);
  ASSERT_EQ(after.pipCount, 2);
  EXPECT_EQ(after.pips[0], Pip::NeedsYou);
  EXPECT_EQ(after.pipRid, 101u);
  EXPECT_NE(bannerHash(v), bannerHash(after));
  EXPECT_NE(pipsHash(v), pipsHash(after));
}

TEST(Pulse, AnotherRequestBehindTheBannerCostsNoRepaint) {
  // Audit P1-3: the "+n" count is drawn, not hashed; the request in front is.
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
  EXPECT_NE(two.more, one.more);
  EXPECT_EQ(bannerHash(two), bannerHash(one));
  // The strip a banner-only paint shows holds the banner and the pips' corner.
  const Box area{0, 0, 480, 800};
  EXPECT_LE(bannerBox(area).bottom(), BANNER_STRIP_H);
  EXPECT_LE(pipsCorner(area, MAX_PIPS).bottom(), BANNER_STRIP_H);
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
  EXPECT_EQ(v.more, 0);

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

TEST(Pulse, RequestBeforeFinishAndTheCount) {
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
  EXPECT_EQ(v.more, 1);
  mem.dismiss(101);
  v = build(m, mem);
  EXPECT_EQ(v.rid, 102u);
  EXPECT_EQ(v.ask, KIND_ASK);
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
  // Its error text (session er, proto 0.31) is what the failed banner says, and a change repaints it.
  snprintf(e.er, sizeof(e.er), "%s", "API Error: 529 Overloaded");
  PulseInputs full = live();
  full.privacy = AL_PRIVACY_FULL;
  const PulseView withText = build(m, mem, full);
  EXPECT_STREQ(withText.error, "API Error: 529 Overloaded");
  EXPECT_STREQ(v.error, "");  // under privacy meta: no text
  EXPECT_NE(bannerHash(withText), bannerHash(v));
}

// The user test: the pips and the banner sat over the book's first line. They have their own band
// at the top of the page now, and the banner fits it.
TEST(Pulse, TheBannerAndThePipsFitTheirBand) {
  const Box band{scenes::X4PRO_AREA.x, scenes::X4PRO_AREA.y, scenes::X4PRO_AREA.w, PULSE_BAND_H};
  EXPECT_TRUE(band.encloses(bannerBox(scenes::X4PRO_AREA)));
  EXPECT_GE(PULSE_BANNER_H, TOUCH_MIN - 8);
  EXPECT_LE(PIPS_INSET_Y + 12, PULSE_BAND_H);
}

// ---- Drawing

TEST(Pulse, ScenesDrawInsideTheirBoxes) {
  for (const std::string& name : scenes::pulseSceneNames()) {
    SCOPED_TRACE(name);
    auto sc = scenes::makePulseScene(name);
    ASSERT_NE(sc, nullptr);
    RecordCanvas page;
    PulseView v;
    scenes::drawPulseScene(*sc, page, &v);
    RecordCanvas c;
    drawPulse(c, scenes::X4PRO_AREA, v);
    ASSERT_FALSE(c.ops().empty());
    if (v.kind != BannerKind::None) {
      EXPECT_TRUE(c.inside(bannerBox(scenes::X4PRO_AREA)));
      // No title text: the name only, and the count.
      for (const std::string& t : c.texts()) EXPECT_TRUE(t == v.name || t[0] == '+' || t[0] == '-' || isdigit(t[0]));
    } else {
      EXPECT_TRUE(c.inside(pipsBox(scenes::X4PRO_AREA, v.pipCount).inset(-PIPS_PATCH)));
      EXPECT_TRUE(c.texts().empty());
      const Box corner = pipsCorner(scenes::X4PRO_AREA, v.pipCount);
      EXPECT_GE(corner.w, TOUCH_MIN);
      EXPECT_GE(corner.h, TOUCH_MIN);
      EXPECT_TRUE(corner.encloses(pipsBox(scenes::X4PRO_AREA, v.pipCount)));
    }
  }
  EXPECT_EQ(bannerBox(scenes::X4PRO_AREA).h, PULSE_BANNER_H);
}

TEST(Pulse, RequestLooks) {
  auto one = scenes::makePulseScene("pulse-request");
  auto more = scenes::makePulseScene("pulse-request-more");
  RecordCanvas c1, c2;
  PulseView v1, v2;
  scenes::drawPulseScene(*one, c1, &v1);
  scenes::drawPulseScene(*more, c2, &v2);
  EXPECT_EQ(v1.more, 0);
  EXPECT_EQ(v2.more, 2);
  EXPECT_EQ(v1.ask, KIND_SHELL);
  bool pill = false;
  for (const std::string& t : c2.texts()) pill = pill || t == "+2";
  EXPECT_TRUE(pill);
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

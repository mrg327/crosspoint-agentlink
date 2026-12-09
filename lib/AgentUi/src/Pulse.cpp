#include "AgentUi/Pulse.h"

#include <AgentLink/Repaint.h>

#include <cstdio>
#include <cstring>

#include "AgentUi/Kinds.h"
#include "AgentUi/Text.h"
#include "AgentUi/Tokens.h"

namespace agentui {

using agentlink::Attention;
using agentlink::Model;
using agentlink::Session;

namespace {

const Session* sessionOf(const Model& m, const uint32_t sid) {
  for (size_t i = 0; i < m.sessionCount(); ++i) {
    if (m.session(i).sid == sid) return &m.session(i);
  }
  return nullptr;
}

void copyName(char* dst, const size_t cap, const char* src) {
  agentlink::copyText(dst, cap, src ? src : "", src ? strlen(src) : 0);
}

}  // namespace

// ---- The rules

bool pulseSnoozed(const Session& s, const uint32_t nowUnix) { return s.snz != 0 && (nowUnix == 0 || s.snz > nowUnix); }

bool PulseMemory::isDismissed(const uint32_t rid) const {
  if (rid == 0) return false;
  for (const uint32_t d : dismissed) {
    if (d == rid) return true;
  }
  return false;
}

bool PulseMemory::isHiddenDone(const uint32_t finished) const {
  if (finished == 0) return false;
  for (const uint32_t h : hiddenDone) {
    if (h == finished) return true;
  }
  return false;
}

void PulseMemory::dismiss(const uint32_t rid) {
  if (rid == 0 || isDismissed(rid)) return;
  for (uint32_t& d : dismissed) {
    if (d == 0) {
      d = rid;
      return;
    }
  }
}

void PulseMemory::hideDone(const uint32_t finished) {
  if (finished == 0 || isHiddenDone(finished)) return;
  for (uint32_t& h : hiddenDone) {
    if (h == 0) {
      h = finished;
      return;
    }
  }
}

void PulseMemory::forget(const Model& m) {
  for (uint32_t& d : dismissed) {
    if (d && !m.attentionFor(d)) d = 0;
  }
  for (uint32_t& h : hiddenDone) {
    if (!h) continue;
    bool held = false;
    for (size_t i = 0; i < m.sessionCount() && !held; ++i) held = m.session(i).finished == h;
    if (!held) h = 0;
  }
}

bool requestDue(const Attention& a, const Session* s, const uint32_t nowMs, const uint32_t nowUnix) {
  if (nowMs - a.arrivedMs < PULSE_DELAY_MS) return false;  // may still be answered at the terminal
  if (a.hush) return false;
  return !(s && pulseSnoozed(*s, nowUnix));
}

bool finishWanted(const Session& s, const PulseMemory& memory, const uint32_t nowUnix) {
  return s.finished != 0 && agentlink::isFinished(s.state) && !s.seen && !s.hush && !memory.isHiddenDone(s.finished) &&
         !pulseSnoozed(s, nowUnix);
}

bool pipOf(const Session& s, const bool waiting, const uint32_t nowUnix, Pip& out) {
  if (s.state == AL_SESS_STATE_ENDED || pulseSnoozed(s, nowUnix)) return false;
  if (waiting) {
    out = Pip::NeedsYou;
    return true;
  }
  switch (s.state) {
    case AL_SESS_STATE_ERROR:
      out = Pip::Failed;
      return !s.seen;
    case AL_SESS_STATE_DONE:
      out = Pip::Finished;
      return !s.seen;
    case AL_SESS_STATE_START:
    case AL_SESS_STATE_WORK:
    case AL_SESS_STATE_INPUT:  // a request that did not fit in the model: the turn is live
      out = Pip::Working;
      return true;
    default:
      return false;
  }
}

// ---- The view

void buildPulseView(const Model* model, const PulseInputs& in, PulseMemory& memory, PulseView& out) {
  out = PulseView{};
  if (!model || !in.linked) return;
  const Model& m = *model;
  memory.forget(m);

  // A due request takes the banner, the first in arrival order that was not swiped away.
  for (size_t i = 0; i < m.attentionCount(); ++i) {
    const Attention& a = m.attention(i);
    const Session* s = sessionOf(m, a.sid);
    if (!requestDue(a, s, in.nowMs, in.nowUnix) || memory.isDismissed(a.rid)) continue;
    out.kind = BannerKind::Request;
    out.rid = a.rid;
    out.sid = a.sid;
    out.ask = a.kind == AL_ATT_KIND_QUESTION
                  ? static_cast<uint8_t>(KIND_ASK)
                  : toolKind(s ? s->tool : nullptr, in.privacy == AL_PRIVACY_META ? nullptr : a.text);
    const size_t waiting = m.waitingCount() + (m.attentionOverflow() ? 1 : 0);
    out.more = static_cast<uint8_t>(waiting > 1 ? (waiting - 1 > 99 ? 99 : waiting - 1) : 0);
    copyName(out.name, sizeof(out.name), s && s->repo[0] ? s->repo : a.title);
    break;
  }
  // Else the most recent finish nobody has seen. No delay: a turn that ends in front of its
  // terminal says so on the same delta (hush).
  if (out.kind == BannerKind::None) {
    for (size_t i = 0; i < m.sessionCount(); ++i) {
      const Session& s = m.session(i);
      if (!finishWanted(s, memory, in.nowUnix) || s.finished <= out.finished) continue;
      out.kind = s.state == AL_SESS_STATE_ERROR ? BannerKind::Error : BannerKind::Done;
      out.finished = s.finished;
      out.sid = s.sid;
      out.turn = turnChipsOf(s.turn);
      copyName(out.name, sizeof(out.name), s.repo);
      if (out.kind == BannerKind::Error && in.privacy != AL_PRIVACY_META) copyName(out.error, sizeof(out.error), s.er);
    }
  }
  if (out.kind != BannerKind::None || !in.pips) return;  // the pips' corner is under the banner

  // The pips, in Deck order; a seventh agent turns the sixth mark into a plus.
  uint8_t order[agentlink::MAX_SESSIONS];
  const size_t n = m.ordered(order, agentlink::MAX_SESSIONS);
  int count = 0;
  for (size_t i = 0; i < n; ++i) {
    const Session& s = m.session(order[i]);
    const Attention* a = m.attentionForSession(s.sid);
    Pip p;
    if (!pipOf(s, a != nullptr, in.nowUnix, p)) continue;
    if (count == MAX_PIPS) {
      out.pips[MAX_PIPS - 1] = Pip::More;
      break;
    }
    out.pips[count++] = p;
    if (p == Pip::NeedsYou && out.pipRid == 0) {
      out.pipRid = a->rid;
      out.pipSid = s.sid;
    }
  }
  out.pipCount = static_cast<uint8_t>(count);
}

uint32_t bannerHash(const PulseView& v) {
  agentlink::Fnv h;
  h.byte(static_cast<uint8_t>(v.kind));
  if (v.kind == BannerKind::None) return h.value();
  h.add(v.rid);
  h.add(v.sid);
  h.add(v.finished);
  h.byte(v.ask);
  // Not the "+n" count: another request waiting behind this one costs no page refresh (audit P1-3);
  // the count shows with the banner's next paint.
  h.byte(v.turn.has);
  h.byte(v.turn.tp ? 1 : 0);
  h.add(v.turn.fc);
  h.add(v.turn.la);
  h.add(v.turn.lr);
  h.add(v.turn.dur);
  h.add(v.name);
  h.add(v.error);
  return h.value();
}

uint32_t pipsHash(const PulseView& v) {
  agentlink::Fnv h;
  h.byte(v.pipCount);
  for (int i = 0; i < v.pipCount; ++i) h.byte(static_cast<uint8_t>(v.pips[i]));
  h.add(v.pipRid);
  return h.value();
}

PulseStep PulseGate::offer(const uint32_t banner, const uint32_t pips, const uint32_t nowMs, const bool settle,
                           const bool opening) {
  PulseStep s;
  s.banner = !taken || banner != shownBanner;
  s.pips = !taken || pips != shownPips;
  if (!s.banner && !s.pips) return s;
  // A banner that came or went moments ago keeps its page a little: a burst of requests, or a link
  // that flaps, costs one refresh (a later offer takes it up).
  if (settle && !opening && taken && s.banner && nowMs - bannerAt < agentlink::URGENT_REPAINT_MS) return PulseStep{};
  s.take = true;
  s.paint = s.banner && !opening;
  if (s.banner) bannerAt = nowMs;
  taken = true;
  shownBanner = banner;
  shownPips = pips;
  return s;
}

// ---- Layout

Box bannerBox(const Box& area) {
  return Box{area.x + BANNER_INSET_X, area.y + BANNER_INSET_Y, area.w - 2 * BANNER_INSET_X, PULSE_BANNER_H};
}

Box pipsBox(const Box& area, const int count) {
  const int w = pipsWidth(count);
  return Box{area.right() - PIPS_INSET_X - w, area.y + PIPS_INSET_Y, w, PIP};
}

Box pipsCorner(const Box& area, const int count) {
  const Box row = pipsBox(area, count);
  int w = row.w + PIPS_INSET_X + 2 * PIPS_PATCH;
  if (w < TOUCH_MIN + 16) w = TOUCH_MIN + 16;
  return Box{area.right() - w, area.y, w, TOUCH_MIN + 8};
}

// ---- Draw

namespace {

namespace ag = agentglyph;

// The name in Title, cut in the middle to `maxW`, vertically centred in `card`. Returns the width.
int drawName(Canvas& c, const Box& card, const int x, const int maxW, const char* name) {
  if (!name[0] || maxW <= 0) return 0;
  char buf[48];
  const size_t n = fitText(c, Font::BodyBold, name, strlen(name), maxW, Cut::Middle, buf, sizeof(buf));
  if (n == 0) return 0;
  c.text(Font::BodyBold, x, card.y + (card.h - LINE_H[static_cast<int>(Font::BodyBold)]) / 2, buf, n);
  return c.textWidth(Font::BodyBold, buf, n);
}

void drawRequest(Canvas& c, const Box& card, const PulseView& v) {
  // A white card in a 4 px frame, whose left part is a black tab with a white bang.
  c.roundFill(card, R_BTN);
  const Box inner{card.x + BANNER_TAB_W, card.y + W_RULE, card.w - BANNER_TAB_W - W_RULE, card.h - 2 * W_RULE};
  c.roundFill(inner, R_BTN - W_RULE, false);
  c.fill(Box{inner.x, inner.y, R_BTN, inner.h}, false);
  const int cx = card.x + BANNER_TAB_W / 2;
  c.fill(Box{cx - 3, card.y + 9, 6, 20}, false);
  c.fill(Box{cx - 3, card.y + 33, 6, 6}, false);

  // From the right: the open mark, the "+n" pill, the glyph of what is asked; the name takes the rest.
  int right = inner.right() - PAD;
  c.glyph(ag::next28, right - 28, card.y + (card.h - 28) / 2);
  right -= 28 + GAP;
  if (v.more > 0) {
    char more[6];
    snprintf(more, sizeof(more), "+%u", static_cast<unsigned>(v.more));
    const int pw = c.textWidth(Font::LabelBold, more, strlen(more)) + 2 * (R_CHIP / 2 + W_HAIR) + 8;
    drawPill(c, Box{right - pw, card.y + (card.h - 36) / 2, pw, 36}, more, Font::LabelBold);
    right -= pw + GAP;
  }
  const agentglyph::Glyph& ask = kindGlyph<28>(v.ask);
  c.glyph(ask, right - 28, card.y + (card.h - 28) / 2);
  right -= 28 + 2 * GAP;
  const int x = inner.x + PAD;
  drawName(c, card, x, right - x, v.name);
}

void drawFinish(Canvas& c, const Box& card, const PulseView& v) {
  const bool failed = v.kind == BannerKind::Error;
  c.roundFill(card, R_BTN, false);
  c.roundFrame(card, R_BTN, failed ? W_RULE : W_HAIR);
  const int gx = card.x + PAD;
  c.glyph(failed ? ag::error28 : ag::done28, gx, card.y + (card.h - 28) / 2);
  const int nextX = card.right() - PAD - 28;
  c.glyph(ag::next28, nextX, card.y + (card.h - 28) / 2);
  const int x = gx + 28 + PAD;
  const int room = nextX - GAP - x;
  // A failed turn: its error's start in place of the figures, and never the tests' mark (a passing
  // flask on a failed banner read as "tests passed"; user test).
  TurnChips turn = v.turn;
  if (failed) turn.has = static_cast<uint8_t>(turn.has & ~agentlink::TURN_TP);
  const bool error = failed && v.error[0];
  // The name takes at most half the room when there is more to show.
  const int nameW = drawName(c, card, x, turn.has || error ? room / 2 : room, v.name);
  const int cx = x + nameW + 2 * GAP;
  const int lineH = LINE_H[static_cast<int>(Font::Label)];
  const Box rest{cx, card.y + (card.h - lineH) / 2, nextX - GAP - cx, lineH};
  if (error) {
    char buf[64];
    const size_t n = fitText(c, Font::Label, v.error, strlen(v.error), rest.w, Cut::End, buf, sizeof(buf));
    if (n) c.text(Font::Label, rest.x, rest.y, buf, n);
    return;
  }
  if (turn.has) drawTurnChips(c, rest, turn);
}

}  // namespace

void drawPulse(Canvas& canvas, const Box& area, const PulseView& view) {
  switch (view.kind) {
    case BannerKind::Request:
      drawRequest(canvas, bannerBox(area), view);
      return;
    case BannerKind::Done:
    case BannerKind::Error:
      drawFinish(canvas, bannerBox(area), view);
      return;
    case BannerKind::None:
      break;
  }
  if (view.pipCount == 0) return;
  const Box row = pipsBox(area, view.pipCount);
  canvas.fill(row.inset(-PIPS_PATCH), false);
  drawPips(canvas, row, view.pips, view.pipCount);
}

// ---- Glow

bool GlowPulse::lightAsLeft(const GlowLight& light) const {
  return light.isOn() == expectOn && light.brightness() == expectBrightness;
}

void GlowPulse::lightUp(GlowLight& light) {
  if (wasOn) {
    const int up = stored > GLOW_STEP_ABOVE ? stored - GLOW_STEP : stored + GLOW_STEP;
    expectBrightness = static_cast<uint8_t>(up > 100 ? 100 : up);
    light.setBrightness(expectBrightness);
  } else {
    expectBrightness = GLOW_DARK;
    light.setBrightness(GLOW_DARK);
    light.setOn(true);
  }
  expectOn = true;
}

void GlowPulse::putBack(GlowLight& light) {
  if (wasOn) {
    light.setBrightness(stored);
  } else {
    light.setOn(false);
    light.setBrightness(stored);
  }
  expectOn = wasOn;
  expectBrightness = stored;
}

void GlowPulse::begin(const GlowPattern p, GlowLight& light, const uint32_t nowMs) {
  pattern = p;
  phase = 0;
  phases = p == GlowPattern::Request ? 3 : 1;
  phaseAt = nowMs;
  wasOn = light.isOn();
  stored = light.brightness();
  lightUp(light);
}

void GlowPulse::start(const GlowPattern p, GlowLight& light, const uint32_t nowMs) {
  if (p == GlowPattern::None || !light.present()) return;
  if (active()) {
    queued = p;
    return;
  }
  begin(p, light, nowMs);
}

void GlowPulse::tick(GlowLight& light, const uint32_t nowMs) {
  if (!active()) return;
  if (!lightAsLeft(light)) {
    // The user changed the light: theirs from now on. If only switched (the brightness is still
    // the pulse's), the stored brightness comes back, so the next switch-on is not at the pulse's.
    if (light.brightness() == expectBrightness) light.setBrightness(stored);
    pattern = GlowPattern::None;
    queued = GlowPattern::None;
    ++userStops;
    return;
  }
  const uint32_t len = (phase % 2) == 1                 ? GLOW_GAP_MS
                       : pattern == GlowPattern::Finish ? GLOW_FINISH_MS
                       : pattern == GlowPattern::Tick   ? GLOW_TICK_MS
                                                        : GLOW_PULSE_MS;
  if (nowMs - phaseAt < len) return;
  phaseAt = nowMs;
  if (phase % 2 == 0) {
    putBack(light);
  } else {
    lightUp(light);
  }
  if (++phase < phases) return;
  pattern = GlowPattern::None;
  if (queued != GlowPattern::None) {
    const GlowPattern next = queued;
    queued = GlowPattern::None;
    begin(next, light, nowMs);
  }
}

void GlowPulse::cancel(GlowLight& light) {
  queued = GlowPattern::None;
  if (!active()) return;
  // The light may have been switched off first (the way to sleep does): the brightness is put back
  // all the same, and a light the pulse lit goes out.
  if (light.brightness() == expectBrightness) light.setBrightness(stored);
  if (!wasOn && expectOn && light.isOn()) light.setOn(false);
  pattern = GlowPattern::None;
}

bool GlowWatch::pulsed(const uint32_t rid) const {
  for (const uint32_t r : rids) {
    if (r == rid) return true;
  }
  return false;
}

GlowPattern GlowWatch::update(const Model* model, const GlowInputs& in) {
  if (!model || !in.linked) {
    // A new link numbers its finishes from one again; its requests come again too.
    lastFinish = 0;
    for (uint32_t& r : rids) r = 0;
    return GlowPattern::None;
  }
  const Model& m = *model;
  const bool silent = in.mode == GLOW_OFF || in.alert == AL_ALERT_MODE_SILENT ||
                      (in.quietUntil != 0 && in.nowUnix != 0 && in.quietUntil > in.nowUnix);
  // Forget requests that are gone.
  for (uint32_t& r : rids) {
    if (r && !m.attentionFor(r)) r = 0;
  }
  GlowPattern want = GlowPattern::None;
  for (size_t i = 0; i < m.attentionCount(); ++i) {
    const Attention& a = m.attention(i);
    if (pulsed(a.rid) || !requestDue(a, sessionOf(m, a.sid), in.nowMs, in.nowUnix)) continue;
    for (uint32_t& r : rids) {
      if (r == 0) {
        r = a.rid;
        break;
      }
    }
    if (!silent) want = GlowPattern::Request;
  }
  const PulseMemory none;
  uint32_t newest = lastFinish;
  for (size_t i = 0; i < m.sessionCount(); ++i) {
    const Session& s = m.session(i);
    if (s.finished <= lastFinish || !finishWanted(s, none, in.nowUnix)) continue;
    if (s.finished > newest) newest = s.finished;
    if (!silent && want == GlowPattern::None && (in.mode == GLOW_ALL || s.ntf)) want = GlowPattern::Finish;
  }
  lastFinish = newest;
  return want;
}

}  // namespace agentui

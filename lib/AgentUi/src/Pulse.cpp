#include "AgentUi/Pulse.h"

#include <AgentLink/Repaint.h>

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

// A longer text is cut with an ellipsis, never silently (issue #9).
void copyName(char* dst, const size_t cap, const char* src) { cutAtWord(src ? src : "", dst, cap); }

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

namespace {

// The request's own words: its question, else its title, else its text.
const char* requestTitle(const Attention& a) {
  if (a.kind == AL_ATT_KIND_QUESTION && a.questionCount > 0) return a.questions[0].text;
  return a.title[0] ? a.title : a.text;
}

}  // namespace

void buildPulseView(const Model* model, const PulseInputs& in, PulseMemory& memory, PulseView& out) {
  out = PulseView{};
  if (!model || !in.linked) return;
  const Model& m = *model;
  memory.forget(m);
  const bool meta = in.privacy == AL_PRIVACY_META;
  out.overlay = !in.pips;

  // A due request takes the head, the first in arrival order that was not set aside.
  for (size_t i = 0; i < m.attentionCount(); ++i) {
    const Attention& a = m.attention(i);
    const Session* s = sessionOf(m, a.sid);
    if (!requestDue(a, s, in.nowMs, in.nowUnix) || memory.isDismissed(a.rid)) continue;
    out.kind = BannerKind::Request;
    out.rid = a.rid;
    out.sid = a.sid;
    copyName(out.name, sizeof(out.name), s && s->repo[0] ? s->repo : a.title);
    if (!meta) copyName(out.title, sizeof(out.title), requestTitle(a));
    break;
  }
  // Else the most recent finish nobody has seen, with its turn's summary (never the error's text: the
  // glyph says it failed, Focus says how). No delay: a turn that ends in front of its terminal says so
  // on the same delta (hush).
  if (out.kind == BannerKind::None) {
    for (size_t i = 0; i < m.sessionCount(); ++i) {
      const Session& s = m.session(i);
      if (!finishWanted(s, memory, in.nowUnix) || s.finished <= out.finished) continue;
      out.kind = s.state == AL_SESS_STATE_ERROR ? BannerKind::Error : BannerKind::Done;
      out.finished = s.finished;
      out.sid = s.sid;
      copyName(out.name, sizeof(out.name), s.repo);
      out.title[0] = '\0';
      if (!meta) copyName(out.title, sizeof(out.title), s.sum);
    }
  }
  if (!in.pips) return;

  // The pips of the other agents, in Deck order.
  uint8_t order[agentlink::MAX_SESSIONS];
  const size_t n = m.ordered(order, agentlink::MAX_SESSIONS);
  int count = 0;
  for (size_t i = 0; i < n; ++i) {
    const Session& s = m.session(order[i]);
    if (out.kind != BannerKind::None && s.sid == out.sid) continue;
    const Attention* a = m.attentionForSession(s.sid);
    Pip p;
    if (!pipOf(s, a != nullptr, in.nowUnix, p)) continue;
    if (count < PULSE_PIPS) out.pips[count] = p;
    ++count;
    if (p == Pip::NeedsYou && out.pipRid == 0 && out.kind == BannerKind::None) {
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
  h.add(v.name);
  h.add(v.title);
  return h.value();
}

uint32_t pipsHash(const PulseView& v) {
  // Not part of the head's hash: another agent's pip changing costs no strip paint (audit P1-3); it
  // shows with the page's next paint.
  agentlink::Fnv h;
  h.byte(v.pipCount);
  const int n = v.pipCount < PULSE_PIPS ? v.pipCount : PULSE_PIPS;
  for (int i = 0; i < n; ++i) h.byte(static_cast<uint8_t>(v.pips[i]));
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

// ---- Layout, touch and drawing

void layoutPulse(const Box& area, HeadLayout& out) {
  HeadSpec spec;
  spec.slim = true;
  spec.glyph = true;
  spec.pips = true;
  layoutHead(area, spec, out);
}

PulseAct pulseTouch(const Box& area, const PulseView& view, const PulseGesture gesture, const int x, const int y) {
  (void)x;  // the head spans the width
  const int bottom = area.y + PULSE_HEAD_H;
  if (gesture == PulseGesture::Tap) {
    if (y < 0 || y >= bottom) return PulseAct::None;
    if (view.kind == BannerKind::None) return view.pipRid != 0 ? PulseAct::Open : PulseAct::None;
    return PulseAct::Open;
  }
  if (view.kind != BannerKind::Done && view.kind != BannerKind::Error) return PulseAct::None;
  return y >= 0 && y < bottom + PULSE_SWIPE_SLOP ? PulseAct::Dismiss : PulseAct::None;
}

namespace {

State headState(const BannerKind kind) {
  switch (kind) {
    case BannerKind::Request:
      return State::Wait;
    case BannerKind::Error:
      return State::Error;
    default:
      return State::Done;
  }
}

State pipState(const Pip p) {
  switch (p) {
    case Pip::NeedsYou:
      return State::Wait;
    case Pip::Finished:
      return State::Done;
    case Pip::Failed:
      return State::Error;
    default:
      return State::Work;
  }
}

}  // namespace

void drawPulse(Canvas& canvas, const Box& area, const PulseView& view) {
  if (view.kind == BannerKind::None && view.pipCount == 0) return;
  HeadLayout l;
  layoutPulse(area, l);
  const agentglyph::Glyph* pips[PULSE_PIPS] = {};
  const int n = view.pipCount < PULSE_PIPS ? view.pipCount : PULSE_PIPS;
  for (int i = 0; i < n; ++i) pips[i] = &stateGlyph<16>(pipState(view.pips[i]));
  if (view.kind == BannerKind::None) {
    // Quiet: the pips alone at the head's right, no rule.
    drawPips(canvas, l.pips, pips, view.pipCount, PULSE_PIPS, true);
    return;
  }
  // The title takes the room fewer than four pips leave (all of it with none); with more, the count
  // needs the whole slot.
  if (view.pipCount == 0) {
    l.name.w = l.pips.right() - l.name.x;
  } else if (view.pipCount <= PULSE_PIPS) {
    l.name.w += l.pips.w - pipsWidth(view.pipCount);
  }
  canvas.fill(Box{area.x, area.y, area.w, view.overlay ? PULSE_STRIP_H : PULSE_HEAD_H}, false);
  HeadView hv;
  hv.glyph = &stateGlyph<24>(headState(view.kind));
  hv.name = view.name;
  hv.title = view.title[0] ? view.title : nullptr;
  hv.pips = pips;
  hv.pipCount = view.pipCount;
  drawHead(canvas, l, hv);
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

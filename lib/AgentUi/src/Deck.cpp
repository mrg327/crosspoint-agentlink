#include "AgentUi/Deck.h"

#include <AgentLink/Repaint.h>

#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <type_traits>

#include "AgentUi/Format.h"
#include "AgentUi/Parts.h"
#include "AgentUi/Text.h"

namespace agentui {

namespace {

namespace ag = agentglyph;
using agentlink::Attention;
using agentlink::Session;

int clampInt(const int v, const int lo, const int hi) { return v < lo ? lo : (v > hi ? hi : v); }
int lineH(const Font f) { return LINE_H[static_cast<int>(f)]; }

void copy(char* dst, const size_t cap, const char* src) {
  if (!src) {
    dst[0] = '\0';
    return;
  }
  agentlink::copyText(dst, cap, src, strlen(src));
}

bool isJob(const Session& s) { return s.agent == AL_AGENT_SHELL; }

// Seconds left in a request's answer window, 0 for none (or none left).
uint32_t secondsLeft(const Attention& a, const uint32_t nowMs, const uint32_t nowUnix) {
  if (a.leftMs > 0) {
    const uint32_t elapsed = nowMs - a.arrivedMs;
    return a.leftMs > elapsed ? (a.leftMs - elapsed + 999) / 1000 : 0;
  }
  if (a.expUnix > 0 && nowUnix > 0) return a.expUnix > nowUnix ? a.expUnix - nowUnix : 0;
  return 0;
}

void fillHero(HeroView& h, const Session& s, const Attention* att, const DeckInputs& in) {
  const bool meta = in.privacy == AL_PRIVACY_META;
  const bool asks = att && att->kind == AL_ATT_KIND_QUESTION;
  const uint8_t state = agentlink::shownState(s);
  h.sid = s.sid;
  h.look = sessionLook(state, att != nullptr, asks);
  h.onPc = agentlink::waitsOnPc(s, att != nullptr);
  h.pcWhy = h.onPc ? s.pcWhy : 0;
  h.pcWord = in.onPc;
  h.mark = isJob(s) ? AgentMark::Job : (s.agent == AL_AGENT_CLAUDE ? AgentMark::Spark : AgentMark::Bot);
  copy(h.name, sizeof(h.name), s.repo[0] ? s.repo : "?");
  formatAge(h.age, sizeof(h.age), in.nowUnix, s.tst);
  copy(h.model, sizeof(h.model), s.mdl);
  if (!meta) copy(h.branch, sizeof(h.branch), s.br);
  h.pm = s.pm;
  h.pr = s.pr;
  h.prs = s.prs;
  h.ctx = s.ctx == agentlink::CTX_UNKNOWN ? CTX_NONE : (s.ctx > 100 ? 100 : s.ctx);
  h.exitCode = exitCodeOf(s);
  h.turn = turnChipsOf(s.turn);

  if (att) {
    h.leftS = secondsLeft(*att, in.nowMs, in.nowUnix);
    if (asks) {
      h.body = HeroBody::Question;
      h.kind = KIND_ASK;
      const char* text = att->text;
      const char (*opts)[25] = nullptr;
      const char (*qopts)[49] = nullptr;
      int n = 0;
      if (att->questionCount > 0) {
        text = att->questions[0].text;
        qopts = att->questions[0].opts;
        n = att->questions[0].optCount;
      } else {
        opts = att->opts;
        n = att->optCount;
      }
      if (!meta) {
        copy(h.text, sizeof(h.text), text);
        const int keep = n < DECK_PILLS ? n : DECK_PILLS;
        for (int i = 0; i < keep; ++i) copy(h.pills[i], sizeof(h.pills[i]), qopts ? qopts[i] : opts[i]);
        h.pillCount = static_cast<uint8_t>(keep);
        h.pillMore = static_cast<uint8_t>(n - keep);
      }
    } else {
      h.body = HeroBody::Approval;
      h.kind = toolKind(s.tool, att->text);
      h.diff = att->rv == AL_REVIEW_KIND_DIFF;
      h.addN = att->addN;
      h.delN = att->delN;
      if (!meta) {
        copy(h.head, sizeof(h.head), att->title);
        copy(h.note, sizeof(h.note), att->note);
        h.hasNote = h.note[0] != '\0';
        copy(h.text, sizeof(h.text), att->text);
      }
    }
    return;
  }

  if (isJob(s)) {
    h.body = HeroBody::Job;
    if (!meta) copy(h.text, sizeof(h.text), s.sum);
    h.running = s.state == AL_SESS_STATE_WORK || s.state == AL_SESS_STATE_START;
    if (h.running) {
      h.jobS = (in.nowUnix > s.t0 && s.t0 > 0) ? in.nowUnix - s.t0 : 0;
      if (s.eta > 0 && s.t0 > 0 && in.nowUnix > 0) {
        h.jobFill = static_cast<int16_t>(h.jobS >= s.eta ? 1000 : h.jobS * 1000 / s.eta);
      }
    } else {
      h.jobS = (s.tst > s.t0 && s.t0 > 0) ? s.tst - s.t0 : 0;
    }
    return;
  }

  switch (state) {
    case AL_SESS_STATE_WORK:
    case AL_SESS_STATE_START: {
      h.body = HeroBody::Working;
      if (!meta) {
        copy(h.text, sizeof(h.text), s.sum);
        copy(h.head, sizeof(h.head), s.tool);
      }
      h.ribbonCount = static_cast<uint8_t>(ribbonFrom(s, in.graph, h.ribbon, DECK_RIBBON));
      break;
    }
    case AL_SESS_STATE_DONE:
      h.body = HeroBody::Done;
      if (!meta) {
        copy(h.text, sizeof(h.text), s.lp[0] ? s.lp : s.sum);
        copy(h.note, sizeof(h.note), s.q);
        const int keep = s.rpCount < DECK_PILLS ? s.rpCount : DECK_PILLS;
        for (int i = 0; i < keep; ++i) copy(h.pills[i], sizeof(h.pills[i]), s.rp[i]);
        h.pillCount = static_cast<uint8_t>(keep);
      }
      break;
    case AL_SESS_STATE_ERROR:
      // The error's own text first (proto 0.31), then what the agent last said.
      h.body = HeroBody::Failed;
      if (!meta) copy(h.text, sizeof(h.text), s.er[0] ? s.er : (s.sum[0] ? s.sum : s.lp));
      break;
    default:
      h.body = HeroBody::Idle;
      if (!meta) copy(h.text, sizeof(h.text), s.lp);
      break;
  }
}

void fillSpine(SpineView& v, const Session& s, const Attention* att, const DeckInputs& in) {
  const bool meta = in.privacy == AL_PRIVACY_META;
  const bool asks = att && att->kind == AL_ATT_KIND_QUESTION;
  const uint8_t state = agentlink::shownState(s);
  v.sid = s.sid;
  v.look = sessionLook(state, att != nullptr, asks);
  copy(v.name, sizeof(v.name), s.repo[0] ? s.repo : "?");
  formatAge(v.age, sizeof(v.age), in.nowUnix, s.tst);
  v.ctx = s.ctx == agentlink::CTX_UNKNOWN ? CTX_NONE : (s.ctx > 100 ? 100 : s.ctx);
  v.exitCode = exitCodeOf(s);
  v.turn = turnChipsOf(s.turn);
  if (att) {
    v.line = SpineLine::Request;
    if (asks) {
      v.kind = KIND_ASK;
      if (!meta) copy(v.text, sizeof(v.text), att->questionCount > 0 ? att->questions[0].text : att->text);
    } else {
      v.kind = toolKind(s.tool, att->text);
      if (!meta) copy(v.text, sizeof(v.text), att->title);
    }
    return;
  }
  if (agentlink::waitsOnPc(s, false)) {
    v.line = SpineLine::OnPc;
    v.pcWhy = s.pcWhy;
    copy(v.text, sizeof(v.text), in.onPc);
    return;
  }
  if (isJob(s) && v.exitCode != NO_EXIT) {
    v.line = SpineLine::Exit;
    return;
  }
  switch (state) {
    case AL_SESS_STATE_WORK:
    case AL_SESS_STATE_START:
      for (size_t i = 0; i < agentlink::MAX_STEPS && v.stepCount < DECK_STEPS; ++i) {
        if (s.steps[i] != agentlink::Step::None) v.steps[v.stepCount++] = stepCallKind(s.steps[i]);
      }
      if (v.stepCount > 0) {
        v.line = SpineLine::Calls;
      } else if (!meta && s.sum[0]) {
        v.line = SpineLine::Text;
        copy(v.text, sizeof(v.text), s.sum);
      }
      break;
    case AL_SESS_STATE_DONE:
      if (s.turn.has) {
        v.line = SpineLine::Turn;
      } else if (!meta && (s.lp[0] || s.sum[0])) {
        v.line = SpineLine::Text;
        copy(v.text, sizeof(v.text), s.lp[0] ? s.lp : s.sum);
      }
      break;
    case AL_SESS_STATE_ERROR:
      if (!meta && (s.er[0] || s.sum[0] || s.lp[0])) {
        v.line = SpineLine::Text;
        copy(v.text, sizeof(v.text), s.er[0] ? s.er : (s.sum[0] ? s.sum : s.lp));
      }
      break;
    default:
      break;
  }
}

void fillUsage(DeckView& out, const DeckInputs& in) {
  for (int w = 0; w < 2; ++w) {
    out.usage[w] =
        in.usage ? usageRow(*in.usage, w == 0 ? UsageWindow::FiveHour : UsageWindow::Week, in.nowUnix) : UsageRow{};
    UsageRow& r = out.usage[w];
    out.usageFigure[w][0] = '\0';
    out.usageTime[w][0] = '\0';
    if (r.state == DockState::Resets || r.state == DockState::RunsOut) {
      snprintf(out.usageFigure[w], sizeof(out.usageFigure[w]), "%u%%", static_cast<unsigned>(r.pct));
      if (r.state == DockState::RunsOut) {
        formatTimeLeft(out.usageTime[w], sizeof(out.usageTime[w]), r.toRunOut);
      } else if (r.resetAt) {
        formatTimeLeft(out.usageTime[w], sizeof(out.usageTime[w]), r.toReset);
      }
    }
  }
}

}  // namespace

// ---- Usage

UsageRow usageRow(const agentlink::Usage& u, const UsageWindow window, const uint32_t now) {
  UsageRow r;
  if (u.at == 0) return r;  // never came
  r.state = DockState::Unknown;
  const bool five = window == UsageWindow::FiveHour;
  const uint8_t hasPct = five ? agentlink::USAGE_H5 : agentlink::USAGE_WK;
  const uint8_t hasReset = five ? agentlink::USAGE_H5R : agentlink::USAGE_WKR;
  const uint8_t hasRunOut = five ? agentlink::USAGE_H5O : agentlink::USAGE_WKO;
  const uint32_t span = five ? WINDOW_5H_S : WINDOW_WEEK_S;
  if (now == 0 || !(u.has & hasPct)) return r;
  if (now > u.at && now - u.at >= USAGE_STALE_S) return r;
  const uint32_t reset = (u.has & hasReset) ? (five ? u.h5r : u.wkr) : 0;
  if (reset != 0 && now >= reset) return r;
  r.state = DockState::Resets;
  r.pct = five ? u.h5 : u.wk;
  r.fill = static_cast<int16_t>(clampInt(r.pct, 0, 100) * 10);
  if (reset != 0) {
    r.resetAt = reset;
    r.toReset = reset - now;
    const uint32_t left = r.toReset > span ? span : r.toReset;
    r.pace = static_cast<int16_t>(1000 - static_cast<int>(static_cast<uint64_t>(left) * 1000 / span));
  }
  const uint32_t runOut = (u.has & hasRunOut) ? (five ? u.h5o : u.wko) : 0;
  if (runOut != 0 && (reset == 0 || runOut < reset)) {
    r.state = DockState::RunsOut;
    r.runOutAt = runOut;
    r.toRunOut = runOut > now ? runOut - now : 0;
  }
  return r;
}

// ---- The hero on its own

void buildHero(HeroView& out, const Session& session, const Attention* request, const DeckInputs& in) {
  fillHero(out, session, request, in);
}

bool heroHasContent(const HeroView& h) {
  return h.text[0] || h.head[0] || h.ribbonCount > 0 || h.body == HeroBody::Approval || h.body == HeroBody::Question;
}

// ---- Build

int deckSpinesPerPage(const int sessions) { return sessions <= DECK_TALL_MAX ? DECK_SPINES_TALL : DECK_SPINES; }

int deckPages(const int sessions) {
  const int spines = sessions > 1 ? sessions - 1 : 0;
  const int per = deckSpinesPerPage(sessions);
  return spines > 0 ? (spines + per - 1) / per : 1;
}

void buildDeckView(const agentlink::Model* model, const DeckInputs& in, DeckView& out) {
  out.battery = in.battery;
  out.desk = in.desk;
  out.blot = in.blot;
  out.searching = in.searching;
  out.windowLabel[0] = in.windowLabel[0];
  out.windowLabel[1] = in.windowLabel[1];
  if (!model || !in.linked) {
    // The last content stays, hatched; figures are no longer trusted.
    out.link = out.sessionCount > 0 ? DeckLink::Lost : DeckLink::Never;
    for (UsageRow& r : out.usage) {
      if (r.state != DockState::None) r = UsageRow{DockState::Unknown};
    }
    for (int w = 0; w < 2; ++w) {
      out.usageFigure[w][0] = '\0';
      out.usageTime[w][0] = '\0';
    }
    return;
  }
  // Every byte known, so allHash() can hash the struct whole.
  memset(static_cast<void*>(&out), 0, sizeof(out));
  out.battery = in.battery;
  out.searching = in.searching;
  out.windowLabel[0] = in.windowLabel[0];
  out.windowLabel[1] = in.windowLabel[1];
  out.link = DeckLink::Live;
  out.linkMark = in.linkMark;
  out.desk = in.desk;
  out.blot = in.blot;
  copy(out.host, sizeof(out.host), in.host);

  uint8_t order[agentlink::MAX_SESSIONS];
  const size_t n = model->ordered(order, agentlink::MAX_SESSIONS);
  uint8_t live[agentlink::MAX_SESSIONS];
  int count = 0;
  for (size_t i = 0; i < n; ++i) {
    const Session& s = model->session(order[i]);
    if (s.state == AL_SESS_STATE_ENDED) continue;
    live[count] = order[i];
    out.sids[count] = s.sid;
    ++count;
  }
  out.sessionCount = static_cast<uint8_t>(count);
  for (size_t i = 0; i < model->attentionCount() && out.ridCount < agentlink::MAX_ATTENTIONS; ++i) {
    out.rids[out.ridCount++] = model->attention(i).rid;
  }
  out.waitCount = static_cast<uint8_t>(model->waitingCount() > 255 ? 255 : model->waitingCount());
  out.tall = count <= DECK_TALL_MAX;
  out.pages = static_cast<uint8_t>(deckPages(count));
  out.page = static_cast<uint8_t>(clampInt(in.page, 0, out.pages - 1));
  fillUsage(out, in);
  if (count == 0) return;

  const Session& hs = model->session(live[0]);
  out.hasHero = true;
  fillHero(out.hero, hs, model->attentionForSession(hs.sid), in);
  const int per = deckSpinesPerPage(count);
  const int first = 1 + out.page * per;
  for (int i = 0; i < per && first + i < count; ++i) {
    const Session& s = model->session(live[first + i]);
    fillSpine(out.spines[i], s, model->attentionForSession(s.sid), in);
    ++out.spineCount;
  }
}

// ---- Hashes

uint32_t urgentHash(const DeckView& v) {
  agentlink::Fnv h;
  h.byte(static_cast<uint8_t>(v.link));
  // The set of sessions and which requests wait, in an order that does not depend on the spines'.
  uint32_t sids[DECK_MAX_SESSIONS];
  const int n = v.sessionCount < DECK_MAX_SESSIONS ? v.sessionCount : static_cast<int>(DECK_MAX_SESSIONS);
  for (int i = 0; i < n; ++i) {
    uint32_t x = v.sids[i];
    int j = i;
    for (; j > 0 && sids[j - 1] > x; --j) sids[j] = sids[j - 1];
    sids[j] = x;
  }
  h.add(static_cast<uint32_t>(n));
  for (int i = 0; i < n; ++i) h.add(sids[i]);
  uint32_t rids[agentlink::MAX_ATTENTIONS];
  const int r = v.ridCount < agentlink::MAX_ATTENTIONS ? v.ridCount : static_cast<int>(agentlink::MAX_ATTENTIONS);
  for (int i = 0; i < r; ++i) {
    uint32_t x = v.rids[i];
    int j = i;
    for (; j > 0 && rids[j - 1] > x; --j) rids[j] = rids[j - 1];
    rids[j] = x;
  }
  h.add(static_cast<uint32_t>(r));
  for (int i = 0; i < r; ++i) h.add(rids[i]);
  h.add(v.waitCount);
  h.add(v.hasHero ? v.hero.sid : 0u);
  // A hero's first content after it showed empty: once per hero (the latch only ever moves to it).
  h.add(v.heroFilled);
  return h.value();
}

uint32_t allHash(const DeckView& v) {
  // Every byte up to the pet: his stage and touches never ask for a paint.
  agentlink::Fnv h;
  h.add(&v, offsetof(DeckView, pet));
  return h.value();
}

namespace {
// "12m" in 5-minute steps ("10m"); hours and days are steps already.
void stepAge(char* age, const size_t cap) {
  const size_t n = strlen(age);
  if (n < 2 || age[n - 1] != 'm') return;
  const unsigned m = static_cast<unsigned>(strtoul(age, nullptr, 10));
  memset(age, 0, cap);  // the hash reads every byte
  snprintf(age, cap, "%um", m / (DESK_AGE_STEP_S / 60) * (DESK_AGE_STEP_S / 60));
}
}  // namespace

uint32_t deskHash(const DeckView& v) {
  // A byte copy, padding included, as allHash() hashes the struct whole (about 2 KB of stack).
  static_assert(std::is_trivially_copyable<DeckView>::value, "DeckView is hashed as bytes");
  DeckView q;
  memcpy(static_cast<void*>(&q), &v, sizeof(q));
  q.battery = 0;
  q.hero.leftS = 0;
  q.hero.jobS /= DESK_AGE_STEP_S;
  if (q.hero.jobFill > 0) q.hero.jobFill = static_cast<int16_t>(q.hero.jobFill / 100);
  stepAge(q.hero.age, sizeof(q.hero.age));
  for (SpineView& s : q.spines) stepAge(s.age, sizeof(s.age));
  for (int w = 0; w < 2; ++w) {
    memset(q.usageTime[w], 0, sizeof(q.usageTime[w]));
    q.usage[w].toReset = 0;
    q.usage[w].toRunOut = 0;
    if (q.usage[w].pace > 0) q.usage[w].pace = static_cast<int16_t>(q.usage[w].pace / 50);  // 5% steps
  }
  return allHash(q);
}

// ---- Layout

void layoutDeck(const Box& area, const DeckView& view, DeckLayout& out) {
  out = DeckLayout{};
  layoutRail(area, DECK_RAIL_MARKS, out.rail);
  Box rest = area;
  rest.cutTop(RAIL_H);
  out.dock = rest.cutBottom(DOCK_H);
  out.strip = rest.cutBottom(STRIP_H);
  out.empty = rest;
  {
    Box d = out.dock;
    out.dockRows[0] = d.cutTop(DOCK_H / 2);
    out.dockRows[1] = d;
  }
  out.tappable = view.link == DeckLink::Live;
  // No usage ever came (Claude Code's status line does not feed the daemon): the dock draws its empty
  // tracks and the plug, and opens nothing (audit P1-1).
  out.dockLive = view.usage[0].state != DockState::None || view.usage[1].state != DockState::None;
  out.pin = view.desk != DeskPin::None;
  if (view.link == DeckLink::Never || !view.hasHero) return;
  rest.cutTop(GAP);
  out.hero = rest.cutTop(view.tall ? HERO_TALL_H : HERO_H);
  rest.cutTop(GAP);
  Box inner = out.hero.inset(W_RULE);
  out.heroHead = inner.cutTop(HERO_HEAD_H);
  out.heroMeta = inner.cutBottom(HERO_META_H);
  out.heroBody = inner;
  const int per = view.tall ? DECK_SPINES_TALL : DECK_SPINES;
  const int n = view.spineCount < per ? view.spineCount : per;
  for (int i = 0; i < n; ++i) out.spines[i] = rest.cutTop(SPINE_H);
  out.spineCount = static_cast<uint8_t>(n);
}

DeckHit hitDeck(const DeckLayout& l, const int x, const int y, int* spine) {
  if (l.rail.back.contains(x, y)) return DeckHit::Back;
  if (l.rail.marks[DECK_RAIL_LEGEND].contains(x, y)) return DeckHit::Legend;
  if (l.pin && l.rail.marks[DECK_RAIL_PIN].contains(x, y)) return DeckHit::Pin;
  if (!l.tappable) return DeckHit::None;
  if (!l.hero.empty() && l.hero.contains(x, y)) return DeckHit::Hero;
  for (int i = 0; i < l.spineCount; ++i) {
    if (l.spines[i].contains(x, y)) {
      if (spine) *spine = i;
      return DeckHit::Spine;
    }
  }
  if (l.dockLive && l.dock.contains(x, y)) return DeckHit::Dock;
  return DeckHit::None;
}

// ---- Draw

namespace {

// One line of `text` in `font`, cut to the box's width, at the box's top. Returns the width drawn.
int textLine(Canvas& c, const Font f, const Box& box, const char* text, const Cut cut = Cut::End,
             const bool ink = true) {
  if (!text || !*text || box.w <= 0) return 0;
  char buf[176];
  const size_t n = fitText(c, f, text, strlen(text), box.w, cut, buf, sizeof(buf));
  if (n == 0) return 0;
  c.text(f, box.x, box.y, buf, n, ink);
  return c.textWidth(f, buf, n);
}

// The same, vertically centred in the box.
int textMid(Canvas& c, const Font f, const Box& box, const char* text, const Cut cut = Cut::End) {
  return textLine(c, f, Box{box.x, box.y + (box.h - lineH(f)) / 2, box.w, lineH(f)}, text, cut);
}

// `text` wrapped into `box` in at most `maxLines` lines; the last one ends in an ellipsis when
// more follows. Returns the height used.
int wrapped(Canvas& c, const Font f, const Box& box, const char* text, const int maxLines, const Wrap mode) {
  if (!text || !*text || maxLines <= 0 || box.w <= 0) return 0;
  constexpr int CAP = 12;
  LineSpan spans[CAP];
  const size_t len = strlen(text);
  const int cap = maxLines + 1 < CAP ? maxLines + 1 : CAP;
  const WrapResult r = wrapText(c, f, text, len, box.w, mode, spans, cap);
  const int lines = static_cast<int>(r.count) < maxLines ? static_cast<int>(r.count) : maxLines;
  const bool more = static_cast<int>(r.count) > maxLines || r.truncated;
  const int lh = lineH(f);
  int y = box.y;
  for (int i = 0; i < lines && y + lh <= box.bottom(); ++i, y += lh) {
    const LineSpan& s = spans[i];
    const Box line{box.x + s.indent, y, box.w - s.indent, lh};
    if (i == lines - 1 && more) {
      // The rest of the source line from here, with an ellipsis, cut at the end to the line.
      size_t restLen = len - s.off;
      const char* nl = static_cast<const char*>(memchr(text + s.off, '\n', restLen));
      if (nl) restLen = static_cast<size_t>(nl - (text + s.off));
      char tmp[176];
      size_t t = restLen < sizeof(tmp) - 4 ? restLen : sizeof(tmp) - 4;
      memcpy(tmp, text + s.off, t);
      if (restLen <= s.len) {
        memcpy(tmp + t, ELLIPSIS, 3);
        t += 3;
      }
      char buf[176];
      const size_t n = fitText(c, f, tmp, t, line.w, Cut::End, buf, sizeof(buf));
      if (n) c.text(f, line.x, line.y, buf, n);
    } else if (s.len > 0) {
      c.text(f, line.x, line.y, text + s.off, s.len);
    }
  }
  return lines * lh;
}

void glyphMid(Canvas& c, const ag::Glyph& g, const int x, const Box& row, const bool ink = true) {
  c.glyph(g, x, row.y + (row.h - g.size) / 2, ink);
}

// Options or replies on one row, "+N" when not all fit. Plain Label parted by a dot, with no frames:
// a frame reads as a button, and a tap here opens Focus like the rest of the card (audit P1-21).
void pills(Canvas& c, const Box& row, const char (*texts)[25], const int count, const int more) {
  constexpr int MORE_W = 48;
  constexpr int DOT_W = 4;
  constexpr int SEP = 2 * GAP + DOT_W;
  int x = row.x;
  int shown = 0;
  const auto dot = [&](const int at) { c.fill(Box{at + GAP, row.y + (row.h - DOT_W) / 2, DOT_W, DOT_W}); };
  for (int i = 0; i < count; ++i) {
    int w = c.textWidth(Font::Label, texts[i], strlen(texts[i]));
    const bool last = i == count - 1 && more == 0;
    const int room = row.right() - x - (last ? 0 : MORE_W + SEP);
    if (w > room) {
      if (shown == 0 && room > 3 * PAD) {
        w = room;  // the first one, cut
      } else {
        break;
      }
    }
    if (shown > 0) dot(x - SEP);
    textMid(c, Font::Label, Box{x, row.y, w, row.h}, texts[i]);
    x += w + SEP;
    ++shown;
  }
  const int hidden = count - shown + more;
  if (hidden > 0 && x + MORE_W <= row.right()) {
    char fig[6];
    snprintf(fig, sizeof(fig), "+%d", hidden);
    if (shown > 0) dot(x - SEP);
    textMid(c, Font::Label, Box{x, row.y, MORE_W, row.h}, fig);
  }
}

const ag::Glyph& linkGlyph(const DeckView& v) {
  if (v.link != DeckLink::Live) return ag::monitor_off28;
  return v.linkMark == LinkMark::Ble ? ag::bt28 : ag::plug28;
}

// The mark of a session that waits on its PC: the monitor, and for a request that ran out of time the
// struck hourglass beside it.
int drawOnPcMark(Canvas& c, const int x, const Box& row, const uint8_t why) {
  glyphMid(c, ag::monitor20, x, row);
  if (why != AL_CLEAR_WHY_EXPIRED) return 20;
  glyphMid(c, ag::hourglass20, x + 24, row);
  drawSmallCross(c, x + 24 + 10, row.y + (row.h - 20) / 2 - 2);
  return 44;
}

void drawHeroHead(Canvas& c, const Box& head, const HeroView& h, const bool waits) {
  Box row = head.inset(PAD, 0);
  if (waits) row.cutLeft(28);  // clear of the corner tab
  const ag::Glyph& g = lookGlyph<44>(h.look);
  glyphMid(c, g, row.x, row);
  row.cutLeft(g.size + PAD);
  if (h.onPc) row.cutLeft(drawOnPcMark(c, row.x, row, h.pcWhy) + PAD);
  // The age and the agent's mark at the right.
  if (h.age[0]) {
    const int aw = c.textWidth(Font::Label, h.age, strlen(h.age));
    const Box a = row.cutRight(aw);
    textMid(c, Font::Label, a, h.age);
    row.cutRight(PAD);
  }
  const ag::Glyph& m = h.mark == AgentMark::Job ? ag::run28 : (h.mark == AgentMark::Spark ? ag::spark28 : ag::bot28);
  const Box mb = row.cutRight(m.size);
  glyphMid(c, m, mb.x, mb);
  row.cutRight(PAD);
  textMid(c, Font::Title, row, h.name, Cut::Middle);
}

void drawHeroMeta(Canvas& c, const Box& meta, const HeroView& h) {
  Box row = meta.inset(PAD, 0);
  c.fill(Box{row.x, row.y, row.w, W_HAIR});
  row.cutTop(W_HAIR);
  const int cw = drawCtxBar(c, row, h.ctx, 64);
  if (cw) row.cutRight(cw + PAD);
  MetaLine m;
  m.model = h.model;
  m.pm = h.pm;
  m.branch = h.branch;
  m.pr = h.pr;
  m.prs = h.prs;
  drawMetaLine(c, row, m);
}

void drawHeroBody(Canvas& c, const Box& body, const HeroView& h, const bool tall) {
  Box b = body.inset(PAD, 0);
  b.cutTop(4);
  b.cutBottom(4);
  switch (h.body) {
    case HeroBody::Approval: {
      Box row = b.cutTop(32);
      glyphMid(c, kindGlyph<28>(h.kind), row.x, row);
      row.cutLeft(28 + GAP);
      textMid(c, Font::LabelBold, row, h.head);
      if (h.hasNote) {
        Box n = b.cutTop(lineH(Font::Label));
        glyphMid(c, h.mark == AgentMark::Spark ? ag::spark20 : ag::bot20, n.x, n);
        n.cutLeft(24);
        textLine(c, Font::Label, n, h.note);
      }
      const Box foot = b.cutBottom(30);
      const int lines = h.hasNote ? (tall ? 8 : 2) : (tall ? 9 : 4);
      b.cutTop(4);
      wrapped(c, Font::Code, b, h.text, lines, Wrap::Code);
      Box f = foot;
      if (h.leftS > 0) {
        char left[10];
        formatTimeLeft(left, sizeof(left), countdownShown(h.leftS));
        const int w = chipWidth(c, &ag::hourglass20, left, Font::Label);
        drawChip(c, f.cutRight(w), &ag::hourglass20, left, Font::Label);
      }
      if (h.diff) {
        char fig[24], a[10], r[10];
        formatCount(a, sizeof(a), h.addN);
        formatCount(r, sizeof(r), h.delN);
        snprintf(fig, sizeof(fig), "+%s -%s", a, r);
        const int w = chipWidth(c, &ag::eye20, fig, Font::Label);
        drawChip(c, Box{f.x, f.y, w < f.w ? w : f.w, f.h}, &ag::eye20, fig, Font::Label);
      }
      break;
    }
    case HeroBody::Question: {
      const int lines = tall ? 6 : 3;
      const int used =
          wrapped(c, Font::Body, Box{b.x, b.y, b.w, lines * lineH(Font::Body)}, h.text, lines, Wrap::Prose);
      b.cutTop(used + GAP);
      if (h.pillCount > 0 || h.pillMore > 0) pills(c, b.cutTop(40), h.pills, h.pillCount, h.pillMore);
      break;
    }
    case HeroBody::Working: {
      Box rib = b.cutTop(56);
      if (h.ribbonCount > 0) drawRibbon(c, Box{rib.x, rib.y, rib.w, RIBBON_H}, h.ribbon, h.ribbonCount);
      const Box tool = b.cutBottom(lineH(Font::Code));
      textLine(c, Font::Code, tool, h.head);
      const int lines = tall ? 5 : 2;
      wrapped(c, Font::Body, b, h.text, lines, Wrap::Prose);
      break;
    }
    case HeroBody::Done: {
      const Box chips = b.cutTop(32);
      drawTurnChips(c, chips, h.turn, Font::Label);
      b.cutTop(GAP);
      if (!tall) {
        wrapped(c, Font::Body, b, h.text, 3, Wrap::Prose);
        break;
      }
      const bool asks = h.note[0] != '\0';
      const int extra = asks ? lineH(Font::BodyBold) + GAP + (h.pillCount ? 40 + GAP : 0) : 0;
      const int room = (b.h - extra) / lineH(Font::Body);
      const int lines = room < 4 ? room : 4;
      const int used =
          wrapped(c, Font::Body, Box{b.x, b.y, b.w, lines * lineH(Font::Body)}, h.text, lines, Wrap::Prose);
      b.cutTop(used + GAP);
      if (asks) {
        textLine(c, Font::BodyBold, b.cutTop(lineH(Font::BodyBold)), h.note);
        b.cutTop(GAP);
        if (h.pillCount) pills(c, b.cutTop(40), h.pills, h.pillCount, 0);
      }
      break;
    }
    case HeroBody::Failed: {
      const Box chips = b.cutTop(32);
      if (h.exitCode != NO_EXIT) {
        char fig[6];
        snprintf(fig, sizeof(fig), "%u", static_cast<unsigned>(h.exitCode));
        drawChip(c, chips, &ag::cross20, fig, Font::LabelBold);
      } else {
        drawTurnChips(c, chips, h.turn, Font::Label);
      }
      b.cutTop(GAP);
      wrapped(c, Font::Body, b, h.text, tall ? 6 : 3, Wrap::Prose);
      break;
    }
    case HeroBody::Idle:
      if (h.onPc) {
        // Nothing to answer here: the terminal asks. The PC and the word say where.
        Box row = b.cutTop(44);
        glyphMid(c, ag::monitor36, row.x, row);
        row.cutLeft(36 + PAD);
        textMid(c, Font::LabelBold, row, h.pcWord);
        b.cutTop(GAP);
      }
      wrapped(c, Font::Body, b, h.text, h.onPc ? (tall ? 5 : 2) : (tall ? 7 : 4), Wrap::Prose);
      break;
    case HeroBody::Job: {
      const Box foot = b.cutBottom(32);
      wrapped(c, Font::Code, b, h.text, tall ? 10 : 4, Wrap::Code);
      Box f = foot;
      char fig[10];
      if (h.running) {
        if (h.jobFill >= 0) {
          const int w = f.w * 2 / 3;
          drawBar(c, Box{f.x, f.y + (f.h - BAR_BOX_H) / 2, w, BAR_BOX_H}, BarSpec{h.jobFill, -1, -1});
          f.cutLeft(w + PAD);
        }
        formatDuration(fig, sizeof(fig), h.jobS);
        drawChip(c, f, &ag::clock20, fig, Font::Label);
      } else {
        if (h.exitCode != NO_EXIT) {
          snprintf(fig, sizeof(fig), "%u", static_cast<unsigned>(h.exitCode));
          const ag::Glyph* g = h.exitCode == 0 ? &ag::check20 : &ag::cross20;
          const int w = drawChip(c, f, g, fig, Font::LabelBold);
          f.cutLeft(w + 16);
        }
        if (h.jobS > 0) {
          formatDuration(fig, sizeof(fig), h.jobS);
          drawChip(c, f, &ag::clock20, fig, Font::Label);
        }
      }
      break;
    }
  }
}

void drawSpine(Canvas& c, const Box& box, const SpineView& s, const bool live) {
  Box row = box.inset(PAD, 0);
  const ag::Glyph& g = lookGlyph<36>(s.look);
  const Box gb = row.cutLeft(g.size);
  if (!live) clearPatch(c, Box{gb.x - 4, gb.y + (gb.h - g.size) / 2 - 4, g.size + 8, g.size + 8});
  glyphMid(c, g, gb.x, gb);
  row.cutLeft(PAD);
  Box top = row.cutTop(row.h / 2);
  Box line = row;
  top.cutTop(4);
  line.cutBottom(4);
  if (!live) {
    // Lost: the glyph and the name on a clear patch, nothing else.
    char buf[40];
    const size_t n = fitText(c, Font::LabelBold, s.name, strlen(s.name), top.w, Cut::Middle, buf, sizeof(buf));
    const int w = c.textWidth(Font::LabelBold, buf, n);
    const int y = top.y + (top.h - lineH(Font::LabelBold)) / 2;
    clearPatch(c, Box{top.x - 4, y, w + 8, lineH(Font::LabelBold)});
    c.text(Font::LabelBold, top.x, y, buf, n);
    return;
  }
  if (s.age[0]) {
    const int aw = c.textWidth(Font::Label, s.age, strlen(s.age));
    textMid(c, Font::Label, top.cutRight(aw), s.age);
    top.cutRight(PAD);
  }
  textMid(c, Font::LabelBold, top, s.name, Cut::Middle);
  const int cw = drawCtxBar(c, line, s.ctx, 48);
  if (cw) line.cutRight(cw + PAD);
  switch (s.line) {
    case SpineLine::Request:
      glyphMid(c, kindGlyph<20>(s.kind), line.x, line);
      line.cutLeft(20 + GAP);
      textMid(c, Font::Label, line, s.text);
      break;
    case SpineLine::Calls:
      for (int i = 0; i < s.stepCount; ++i) glyphMid(c, kindGlyph<20>(s.steps[i]), line.x + i * 28, line);
      break;
    case SpineLine::Turn:
      drawTurnChips(c, line, s.turn, Font::Label);
      break;
    case SpineLine::Exit: {
      char fig[6];
      snprintf(fig, sizeof(fig), "%u", static_cast<unsigned>(s.exitCode));
      drawChip(c, line, s.exitCode == 0 ? &ag::check20 : &ag::cross20, fig, Font::LabelBold);
      break;
    }
    case SpineLine::Text:
      textMid(c, Font::Label, line, s.text);
      break;
    case SpineLine::OnPc:
      line.cutLeft(drawOnPcMark(c, line.x, line, s.pcWhy) + GAP);
      textMid(c, Font::Label, line, s.text);
      break;
    case SpineLine::None:
      break;
  }
}

void drawDockRow(Canvas& c, const Box& box, const UsageRow& r, const char* label, const char* figure, const char* time,
                 const bool noData) {
  Box row = box.inset(PAD, 0);
  const Box lb = row.cutLeft(28);
  textMid(c, Font::Tiny, lb, label);
  row.cutLeft(GAP);
  const Box bar = row.cutLeft(250);
  BarSpec spec;
  if (r.state != DockState::Unknown && r.state != DockState::None) {
    spec.fill = r.fill;
    spec.pace = r.pace;
    if (r.state == DockState::RunsOut) spec.tail = 1000;
  }
  drawBar(c, Box{bar.x, bar.y + (bar.h - BAR_BOX_H) / 2 + 2, bar.w, BAR_BOX_H}, spec);
  if (noData) {
    // Never fed: the plug where the figure goes, for "connect the status line".
    row.cutLeft(PAD);
    const Box pb = row.cutLeft(20);
    c.glyph(ag::plug20, pb.x, pb.y + (pb.h - 20) / 2 + 2);
    return;
  }
  if (r.state == DockState::Unknown || r.state == DockState::None) return;
  row.cutLeft(PAD);
  const Box fb = row.cutLeft(52);
  textMid(c, Font::Label, fb, figure);
  row.cutLeft(4);
  if (time && *time) {
    drawChip(c, row, r.state == DockState::RunsOut ? &ag::warn20 : &ag::rerun20, time, Font::Label);
  }
}

void drawDots(Canvas& c, const Box& strip, const int page, const int pages) {
  if (pages <= 1) return;
  constexpr int D = 8, G = 10;
  const int w = pages * D + (pages - 1) * G;
  int x = strip.x + (strip.w - w) / 2;
  const int y = strip.y + (strip.h - D) / 2;
  for (int i = 0; i < pages; ++i, x += D + G) {
    const Box d{x, y, D, D};
    if (i == page) {
      c.roundFill(d, D / 2);
    } else {
      c.roundFrame(d, D / 2, W_HAIR);
    }
  }
}

}  // namespace

void drawHero(Canvas& c, const Box& head, const Box& body, const HeroView& h, const bool tall, const bool waits) {
  drawHeroHead(c, head, h, waits);
  drawHeroBody(c, body, h, tall);
}

bool deckShowsPet(const DeckView& v) { return v.link == DeckLink::Live && !v.hasHero && v.blot; }

void drawDeck(Canvas& c, const DeckLayout& l, const DeckView& v) {
  RailView rail;
  rail.titleGlyph = &linkGlyph(v);
  rail.title = v.host[0] ? v.host : nullptr;
  rail.titleFont = Font::Label;
  rail.marks[DECK_RAIL_LEGEND] = &ag::legend28;
  if (v.desk != DeskPin::None) rail.marks[DECK_RAIL_PIN] = v.desk == DeskPin::On ? &ag::pin_on28 : &ag::pin28;
  rail.markCount = DECK_RAIL_MARKS;
  rail.battery = v.battery;
  drawRail(c, l.rail, rail);

  const bool live = v.link == DeckLink::Live;
  if (v.link == DeckLink::Lost) {
    const Box& r = l.rail.rail;
    drawHatch(c, Box{r.x, r.bottom() - DECK_LOST_BAND_H, r.w, DECK_LOST_BAND_H});
  }
  if (v.link == DeckLink::Never) {
    const ag::Glyph& g = ag::monitor_off_thin120;
    const int textH = v.searching ? GAP * 2 + lineH(Font::Label) : 0;
    const Box gb = l.empty.centred(g.size, g.size + textH);
    c.glyph(g, gb.x, gb.y);
    if (v.searching) {
      char buf[64];
      const size_t n = fitText(c, Font::Label, v.searching, strlen(v.searching), l.empty.w, Cut::End, buf, sizeof(buf));
      const int w = c.textWidth(Font::Label, buf, n);
      c.text(Font::Label, l.empty.x + (l.empty.w - w) / 2, gb.y + g.size + GAP * 2, buf, n);
    }
    return;
  }

  if (!v.hasHero) {
    // Linked and nothing to show: Blot sleeps (happy once after an answer), or the PC's mark without him.
    if (deckShowsPet(v)) {
      v2::drawPet(c, l.empty.centred(BLOT, BLOT), petMood(Mood::Asleep, v.pet), v.pet.stage, false);
    } else {
      const ag::Glyph& g = live ? ag::monitor_ok120 : ag::monitor_off_thin120;
      const Box gb = l.empty.centred(g.size, g.size);
      c.glyph(g, gb.x, gb.y);
    }
  } else {
    const HeroView& h = v.hero;
    const bool waits = h.look == Look::NeedsYou || h.look == Look::Asks;
    drawCard(c, l.hero, waits && live ? CardStyle::NeedsYou : CardStyle::Hero);
    if (waits && live) {
      // The white "!" on the corner tab.
      c.fill(Box{l.hero.x + 15, l.hero.y + 3, 3, 9}, false);
      c.fill(Box{l.hero.x + 15, l.hero.y + 14, 3, 3}, false);
    }
    // Lost: the last content stays readable as it was (PLAN 7.2); nothing opens, the rail carries the
    // struck PC and a hatched band under it (audit P1-4: no full-screen hatch to draw and clear).
    drawHeroHead(c, l.heroHead, h, waits && live);
    drawHeroBody(c, l.heroBody, h, v.tall);
    drawHeroMeta(c, l.heroMeta, h);
    for (int i = 0; i < l.spineCount; ++i) {
      const Box& sb = l.spines[i];
      drawSpine(c, sb, v.spines[i], true);
      c.fill(Box{sb.x + PAD, sb.bottom() - W_HAIR, sb.w - 2 * PAD, W_HAIR});
    }
    drawDots(c, l.strip, v.page, v.pages);
  }

  for (int w = 0; w < 2; ++w) {
    drawDockRow(c, l.dockRows[w], v.usage[w], v.windowLabel[w], v.usageFigure[w], v.usageTime[w],
                w == 0 && !l.dockLive);
  }
}

}  // namespace agentui

#include "AgentUi/Focus.h"

#include <AgentLink/Repaint.h>

#include <cstdio>
#include <cstring>

#include "AgentUi/Format.h"

namespace agentui {

namespace {

namespace ag = agentglyph;
using agentlink::Attention;
using agentlink::Session;

int lineH(const Font f) { return LINE_H[static_cast<int>(f)]; }

void copy(char* dst, const size_t cap, const char* src) {
  if (!src) {
    dst[0] = '\0';
    return;
  }
  agentlink::copyText(dst, cap, src, strlen(src));
}

uint32_t textHash(const ReviewKind kind, const char* t, const size_t len, const bool cut) {
  agentlink::Fnv h;
  h.byte(static_cast<uint8_t>(kind));
  h.byte(cut ? 1 : 0);
  h.add(t, len);
  h.add(static_cast<uint32_t>(len));
  return h.value() | 1u;  // never 0, which means "not indexed"
}

// Seconds left in a request's answer window, 0 for none (or none left).
uint32_t secondsLeft(const Attention& a, const uint32_t nowMs, const uint32_t nowUnix) {
  if (a.leftMs > 0) {
    const uint32_t elapsed = nowMs - a.arrivedMs;
    return a.leftMs > elapsed ? (a.leftMs - elapsed + 999) / 1000 : 0;
  }
  if (a.expUnix > 0 && nowUnix > 0) return a.expUnix > nowUnix ? a.expUnix - nowUnix : 0;
  return 0;
}

uint8_t stepKind(const agentlink::Step step) {
  switch (step) {
    case agentlink::Step::Edit:
      return KIND_EDIT;
    case agentlink::Step::Run:
      return KIND_SHELL;
    case agentlink::Step::Read:
      return KIND_READ;
    case agentlink::Step::Search:
      return KIND_SEARCH;
    case agentlink::Step::Web:
      return KIND_WEB;
    default:
      return KIND_OTHER;
  }
}

size_t firstLine(const char* t) {
  size_t n = 0;
  while (t[n] && t[n] != '\n') ++n;
  return n;
}

}  // namespace

// ---- The excerpt

void setFocusExcerpt(FocusExcerpt& out, const ReviewKind kind, const char* text, size_t len, bool cut) {
  if (!text) len = 0;
  if (len > FOCUS_TEXT_MAX) {
    // Cut at the last line break that keeps most of it, else on a character.
    size_t at = FOCUS_TEXT_MAX;
    while (at > FOCUS_TEXT_MAX / 2 && text[at - 1] != '\n') --at;
    if (text[at - 1] != '\n') {
      at = FOCUS_TEXT_MAX;
      while (at > 0 && !isCharStart(text[at])) --at;
    }
    len = at;
    cut = true;
  }
  const uint32_t h = textHash(kind, text, len, cut);
  if (h == out.textHash && out.kind == kind && out.len == len) return;
  if (len) memcpy(out.text, text, len);
  out.text[len] = '\0';
  out.len = static_cast<uint16_t>(len);
  out.kind = kind;
  out.cut = cut;
  out.textHash = h;
  out.indexedFor = 0;
  out.count = 0;
  out.dropped = 0;
}

void indexFocusExcerpt(const Canvas& canvas, const int width, FocusExcerpt& ex) {
  agentlink::Fnv h;
  h.add(ex.textHash);
  h.add(static_cast<uint32_t>(width));
  const uint32_t key = h.value() | 1u;
  if (ex.indexedFor == key) return;
  const ReviewIndex r = indexReviewText(canvas, width, ex.kind, ex.text, ex.len, ex.spans, FOCUS_SPANS);
  ex.count = r.count;
  ex.dropped = r.dropped;
  ex.indexedFor = key;
}

// ---- From the model

void focusRequestFrom(const Attention& a, const Session* s, const agentlink::Detail* detail, const uint8_t privacy,
                      const uint32_t nowMs, const uint32_t nowUnix, FocusView& out, const bool reviewGone) {
  const bool meta = privacy == AL_PRIVACY_META;
  const bool options = a.offers(AL_ACTION_REPLY) && a.optCount > 0;
  out.rid = a.rid;
  out.hasRequest = true;
  out.asks = a.questionCount > 0 || a.kind == AL_ATT_KIND_QUESTION;
  if (a.questionCount > 1) {
    out.variant = FocusVariant::Form;
  } else if (a.questionCount == 1) {
    out.variant = FocusVariant::Question;
  } else if (options) {
    out.variant = FocusVariant::Options;
  } else if (!a.offers(AL_ACTION_APPROVE) && !a.offers(AL_ACTION_DENY) && a.offers(AL_ACTION_ACK)) {
    out.variant = FocusVariant::Notice;
  } else {
    out.variant = FocusVariant::Approval;
  }
  out.kind = toolKind(s ? s->tool : nullptr, a.text);
  out.failedNotice = a.kind == AL_ATT_KIND_ERROR;
  out.leftS = secondsLeft(a, nowMs, nowUnix);
  copy(out.note, sizeof(out.note), meta ? "" : a.note);
  copy(out.rule, sizeof(out.rule), a.hasRule ? a.rule : "");
  copy(out.project, sizeof(out.project), s ? s->repo : "");
  copy(out.branch, sizeof(out.branch), s ? s->br : "");
  out.hasCounts = a.rv == AL_REVIEW_KIND_DIFF && (a.addN || a.delN);
  out.addN = a.addN;
  out.delN = a.delN;
  out.loading = false;
  out.qCount = a.questionCount;
  if (out.qIndex >= out.qCount) out.qIndex = 0;

  if (a.questionCount > 0) {
    const agentlink::Question& q = a.questions[out.qIndex];
    copy(out.title, sizeof(out.title), q.header[0] ? q.header : a.title);
    copy(out.question, sizeof(out.question), q.text);
    out.content = FocusContent::None;
    setFocusExcerpt(out.excerpt, ReviewKind::Command, "", 0, false);
    return;
  }
  copy(out.title, sizeof(out.title), a.title);
  out.question[0] = '\0';

  const bool review = detail && detail->isReview(a.rid);
  const bool reviewIn = review && detail->done && !detail->failed;
  const bool reviewFailed = (review && detail->failed) || reviewGone;
  const bool text = detail && detail->rid == a.rid && detail->rv == 0;
  const bool textIn = text && detail->done && !detail->failed;
  const size_t held = strlen(a.text);
  if (a.rv == AL_REVIEW_KIND_DIFF && !reviewFailed) {
    out.content = FocusContent::Diff;
    if (reviewIn) {
      setFocusExcerpt(out.excerpt, ReviewKind::Diff, detail->text, detail->len, detail->len < a.rl);
    } else {
      // Until the body is in: the path (the request's text) and the counts.
      out.loading = true;
      setFocusExcerpt(out.excerpt, ReviewKind::Diff, a.text, firstLine(a.text), true);
    }
  } else if (a.rv == AL_REVIEW_KIND_PLAN && !reviewFailed) {
    out.content = FocusContent::Plan;
    if (reviewIn) {
      setFocusExcerpt(out.excerpt, ReviewKind::Plan, detail->text, detail->len, detail->len < a.rl);
    } else {
      setFocusExcerpt(out.excerpt, ReviewKind::Plan, a.text, held, true);
    }
  } else if (textIn) {
    out.content = FocusContent::Text;
    setFocusExcerpt(out.excerpt, ReviewKind::Command, detail->text, detail->len, false);
  } else {
    out.content = FocusContent::Text;
    setFocusExcerpt(out.excerpt, ReviewKind::Command, a.text, held, a.textLen > held);
  }
  if (out.excerpt.len == 0) out.content = FocusContent::None;
}

void focusNowFrom(const Session& s, const bool waiting, const bool asks, const uint32_t nowUnix, const uint8_t privacy,
                  FocusView& out) {
  const bool meta = privacy == AL_PRIVACY_META;
  out.look = sessionLook(s.state, waiting, asks);
  out.agent = s.agent;
  out.job = s.agent == AL_AGENT_SHELL;
  copy(out.name, sizeof(out.name), s.repo);
  formatAge(out.age, sizeof(out.age), nowUnix, s.tst);
  copy(out.summary, sizeof(out.summary), meta ? "" : s.sum);
  out.stepCount = 0;
  for (size_t i = 0; i < agentlink::MAX_STEPS && out.stepCount < FOCUS_STEPS; ++i) {
    if (s.steps[i] == agentlink::Step::None) break;
    out.steps[out.stepCount++] = stepKind(s.steps[i]);
  }
  copy(out.preview, sizeof(out.preview), meta ? "" : s.lp);
  // The start of a longer message ends in an ellipsis.
  const size_t held = strlen(out.preview);
  if (held > 0 && s.ll > held) {
    size_t at = held;
    const size_t room = sizeof(out.preview) - 1 - strlen(ELLIPSIS);
    if (at > room) {
      at = room;
      while (at > 0 && !isCharStart(out.preview[at])) --at;
    }
    memcpy(out.preview + at, ELLIPSIS, strlen(ELLIPSIS) + 1);
  }
  out.cardInert = s.lm != 0 && out.preview[0] == '\0';
  out.lm = s.lm;
}

// ---- Layout

namespace {

enum class Group : uint8_t { None, Primary, Second, Row, Quiet, Bar, Card };

Group groupOf(const FocusView& v, const FocusActView& a) {
  const bool asks = v.variant == FocusVariant::Question || v.variant == FocusVariant::Form;
  switch (a.act) {
    case FocusAct::Allow:
    case FocusAct::Deny:
    case FocusAct::Send:
      return Group::Primary;
    case FocusAct::Dismiss:
      return v.variant == FocusVariant::Notice ? Group::Primary : Group::Quiet;
    case FocusAct::OnPc:
      return asks ? Group::Primary : Group::Quiet;
    case FocusAct::Review:
      return Group::Quiet;
    case FocusAct::Always:
      return Group::Second;
    case FocusAct::Option:
      return Group::Row;
    case FocusAct::Toggle:
      return a.a == v.qIndex ? Group::Row : Group::None;
    default:
      return Group::None;
  }
}

// `n` cells side by side in `row`, GAP apart, into the acts listed in `idx`.
void splitRow(const Box& row, const int* idx, const int n, FocusLayout& out) {
  for (int k = 0; k < n; ++k) {
    const int x0 = row.x + (row.w + GAP) * k / n;
    const int x1 = row.x + (row.w + GAP) * (k + 1) / n - GAP;
    out.acts[idx[k]] = Box{x0, row.y, x1 - x0, row.h};
  }
}

struct Groups {
  int primary[FOCUS_ACTS];
  int quiet[FOCUS_ACTS];
  int rows[FOCUS_ACTS];
  int second = -1;
  int np = 0;
  int nq = 0;
  int nr = 0;
  bool send = false;
};

Groups groups(const FocusView& v) {
  Groups g;
  for (int i = 0; i < v.actCount && i < FOCUS_ACTS; ++i) {
    switch (groupOf(v, v.acts[i])) {
      case Group::Primary:
        if (v.acts[i].act == FocusAct::Send) g.send = true;
        // Send leads its row, on PC follows.
        if (v.acts[i].act == FocusAct::Send && g.np > 0) {
          for (int k = g.np; k > 0; --k) g.primary[k] = g.primary[k - 1];
          g.primary[0] = i;
          ++g.np;
        } else {
          g.primary[g.np++] = i;
        }
        break;
      case Group::Quiet:
        g.quiet[g.nq++] = i;
        break;
      case Group::Row:
        g.rows[g.nr++] = i;
        break;
      case Group::Second:
        g.second = i;
        break;
      default:
        break;
    }
  }
  return g;
}

// Places the content box's lines and foot inside `box`.
void placeContent(const Box& box, const FocusView& v, FocusLayout& out) {
  out.content = box;
  out.lineH = lineH(v.content == FocusContent::Plan ? Font::Body : Font::Code);
  const int room = box.h - 6 - 4 - FOCUS_FOOT_H;
  out.boxLines = room > 0 ? room / out.lineH : 0;
  out.text = Box{box.x + PAD, box.y + 6, box.w - 2 * PAD, out.boxLines * out.lineH};
  out.foot = Box{box.x + PAD, box.bottom() - 4 - FOCUS_FOOT_H, box.w - 2 * PAD, FOCUS_FOOT_H};
}

void layoutRequest(const Box& leaf, const FocusView& v, FocusLayout& out) {
  const Groups g = groups(v);
  const bool asks = v.variant == FocusVariant::Question || v.variant == FocusVariant::Form;
  Box b = leaf.inset(PAD, 0);

  // The actions, from the bottom up.
  if (asks) {
    // Send (off until every question is picked) and on PC side by side; the rest above.
    Box row = b.cutBottom(BTN_PRIMARY_H);
    int idx[2];
    int n = 0;
    for (int k = 0; k < g.np && n < 2; ++k) {
      if (v.acts[g.primary[k]].act == FocusAct::OnPc) idx[n++] = g.primary[k];
    }
    const bool pc = n > 0;
    if (pc) {
      const int half = (row.w - GAP) / 2;
      out.sendSlot = Box{row.x, row.y, half, row.h};
      out.acts[idx[0]] = Box{row.right() - half, row.y, half, row.h};
    } else {
      out.sendSlot = row;
    }
    for (int k = 0; k < g.np; ++k) {
      if (v.acts[g.primary[k]].act == FocusAct::Send) out.acts[g.primary[k]] = out.sendSlot;
    }
    if (g.nq > 0) {
      b.cutBottom(GAP);
      splitRow(b.cutBottom(BTN_QUIET_H), g.quiet, g.nq, out);
    }
    b.cutBottom(GAP);
    out.context = b.cutBottom(FOCUS_CONTEXT_H);  // a refused answer's reason
    b.cutBottom(GAP);
    const int titleH = v.variant == FocusVariant::Form ? TOUCH_MIN : FOCUS_TITLE_H;
    out.title = b.cutTop(titleH);
    if (v.variant == FocusVariant::Form) out.qpill = out.title.cutRight(FOCUS_PILL_W);
    b.cutTop(GAP);
    // The question takes what the rows leave, up to FOCUS_QUESTION_LINES of Body; the rows follow it.
    const int rowsH = g.nr > 0 ? g.nr * FOCUS_ROW_H + g.nr * GAP : 0;
    const int maxQ = FOCUS_QUESTION_LINES * lineH(Font::Body);
    const int qh = b.h - rowsH < maxQ ? b.h - rowsH : maxQ;
    out.question = b.cutTop(qh > 0 ? qh : 0);
    b.cutTop(GAP);
    for (int k = 0; k < g.nr; ++k) {
      out.acts[g.rows[k]] = b.cutTop(FOCUS_ROW_H);
      b.cutTop(GAP);
    }
    return;
  }

  Box block = b;
  if (g.nq > 0) {
    splitRow(block.cutBottom(BTN_QUIET_H), g.quiet, g.nq, out);
    block.cutBottom(GAP);
  }
  if (g.second >= 0) {
    out.acts[g.second] = block.cutBottom(BTN_SECOND_H);
    block.cutBottom(GAP);
  }
  if (g.nr > 0) {
    for (int k = g.nr - 1; k >= 0; --k) {
      out.acts[g.rows[k]] = block.cutBottom(FOCUS_ROW_H);
      block.cutBottom(GAP);
    }
  }
  if (g.np > 0) {
    splitRow(block.cutBottom(BTN_PRIMARY_H), g.primary, g.np, out);
    block.cutBottom(GAP);
  }
  out.title = block.cutTop(FOCUS_TITLE_H);
  // The note and the context give way, in that order, before the box drops under its minimum.
  const int codeH = lineH(Font::Code);
  const auto fits = [&](const bool note, const bool context) {
    const int h = block.h - (note ? FOCUS_NOTE_H : 0) - (context ? FOCUS_CONTEXT_H + GAP : 0) - GAP;
    return (h - 6 - 4 - FOCUS_FOOT_H) / codeH >= FOCUS_BOX_LINES_MIN;
  };
  const bool wantNote = v.note[0] != '\0';
  bool note = wantNote;
  bool context = true;
  if (!fits(note, context)) context = false;
  if (!fits(note, context)) note = false;
  if (note) out.note = block.cutTop(FOCUS_NOTE_H);
  if (context) {
    out.context = block.cutBottom(FOCUS_CONTEXT_H);
    block.cutBottom(GAP);
  }
  block.cutTop(GAP);
  placeContent(block, v, out);
}

void layoutNow(const Box& leaf, const FocusView& v, FocusLayout& out) {
  Box b = leaf.inset(PAD, 0);
  b.cutTop(GAP);
  // The bar at the foot: the keyboard and on PC.
  Box bar = b.cutBottom(BAR_H);
  const Box buttons = bar.inset(0, (BAR_H - BTN_SECOND_H) / 2);
  int idx[2];
  int n = 0;
  int card = -1;
  for (int i = 0; i < v.actCount && i < FOCUS_ACTS; ++i) {
    if ((v.acts[i].act == FocusAct::Keys || v.acts[i].act == FocusAct::OnPc) && n < 2) idx[n++] = i;
    if (v.acts[i].act == FocusAct::Message) card = i;
  }
  if (n > 0) splitRow(buttons, idx, n, out);
  b.cutBottom(GAP);
  out.state = b.cutTop(FOCUS_STATE_H);
  b.cutTop(GAP);
  out.summary = b.cutTop(FOCUS_SUMMARY_LINES * lineH(Font::Body));
  b.cutTop(GAP);
  if (card >= 0 || v.cardInert) {
    out.card = b;
    out.cardText = Box{b.x + PAD, b.y + PAD + 28 + GAP, b.w - 2 * PAD, 0};
    const int room = b.bottom() - PAD - out.cardText.y;
    out.cardLines = room > 0 ? room / lineH(Font::Body) : 0;
    out.cardText.h = out.cardLines * lineH(Font::Body);
    if (card >= 0) out.acts[card] = b;
  }
}

}  // namespace

void layoutFocus(const Box& area, const FocusView& v, FocusLayout& out) {
  out = FocusLayout{};
  layoutRail(area, 1, out.rail);
  out.mark = out.rail.marks[0];
  const bool request = v.leaf == FocusLeaf::Request && v.hasRequest;
  Box title = out.rail.title;
  if (request || v.lost) out.timer = title.cutRight(FOCUS_TIMER_W);
  if (v.waitCount > 1 && !v.lost) out.pill = title.cutRight(FOCUS_PILL_W);
  out.rail.title = title;

  Box rest = area;
  rest.cutTop(RAIL_H);
  if (v.tabs) {
    out.tabRow = rest.cutTop(TABS_H);
    if (v.hasRequest) out.tabLeaf[out.tabCount++] = FocusLeaf::Request;
    out.tabLeaf[out.tabCount++] = FocusLeaf::Now;
    for (int i = 0; i < out.tabCount; ++i) {
      out.tabs[i] = tabBox(out.tabRow, out.tabCount, i);
      if (out.tabLeaf[i] == (request ? FocusLeaf::Request : FocusLeaf::Now)) out.activeTab = static_cast<int8_t>(i);
    }
  }
  out.leaf = rest;
  if (request) {
    layoutRequest(rest, v, out);
  } else {
    layoutNow(rest, v, out);
  }
}

bool focusMore(const FocusLayout& l, const FocusView& v) {
  if (v.content == FocusContent::None || l.content.empty()) return false;
  const FocusExcerpt& ex = v.excerpt;
  return ex.cut || ex.dropped > 0 || ex.count > l.boxLines;
}

// ---- Draw

namespace {

void glyphIn(Canvas& c, const ag::Glyph& g, const Box& b, const bool ink = true) {
  c.glyph(g, b.x + (b.w - g.size) / 2, b.y + (b.h - g.size) / 2, ink);
}

// One line of `text` in `font`, cut to the box, vertically centred; returns the width drawn.
int textMid(Canvas& c, const Font f, const Box& b, const char* text, const Cut cut = Cut::End, const bool ink = true) {
  if (!text || !*text || b.w <= 0) return 0;
  char buf[192];
  const size_t n = fitText(c, f, text, strlen(text), b.w, cut, buf, sizeof(buf));
  if (!n) return 0;
  c.text(f, b.x, b.y + (b.h - lineH(f)) / 2, buf, n, ink);
  return c.textWidth(f, buf, n);
}

// Prose wrapped into `box` in `font`, at most `maxLines`; the last line takes the rest, cut.
void drawWrapped(Canvas& c, const Font f, const Box& box, const char* text, const int maxLines, const bool ink = true) {
  if (!text || !*text || maxLines <= 0) return;
  constexpr int CAP = 16;
  LineSpan spans[CAP];
  const size_t len = strlen(text);
  const WrapResult r = wrapText(c, f, text, len, box.w, Wrap::Prose, spans, CAP);
  const int lh = lineH(f);
  const int n = static_cast<int>(r.count) < maxLines ? static_cast<int>(r.count) : maxLines;
  const bool more = static_cast<int>(r.count) > maxLines || r.truncated;
  char buf[192];
  for (int i = 0; i < n; ++i) {
    const LineSpan& s = spans[i];
    const bool last = i == n - 1 && more;
    const size_t from = s.off;
    const size_t take = last ? len - from : s.len;
    const size_t k = fitText(c, f, text + from, take, box.w, Cut::End, buf, sizeof(buf));
    // A cut last line that still fits whole gets its ellipsis all the same.
    if (k) c.text(f, box.x + s.indent, box.y + i * lh, buf, k, ink);
  }
}

const ag::Glyph& titleGlyph(const FocusView& v) {
  switch (v.variant) {
    case FocusVariant::Question:
    case FocusVariant::Form:
      return ag::question36;
    case FocusVariant::Notice:
      return v.failedNotice ? ag::error36 : ag::done36;
    default:
      break;
  }
  if (v.content == FocusContent::Plan) return ag::plan36;
  return kindGlyph<36>(v.kind);
}

const ag::Glyph& agentMark28(const FocusView& v) { return v.job ? ag::run28 : agentGlyph<28>(v.agent); }

void drawRailPart(Canvas& c, const FocusLayout& l, const FocusView& v) {
  RailView rail;
  rail.title = v.name[0] ? v.name : nullptr;
  rail.battery = v.battery;
  rail.marks[0] = &agentMark28(v);
  rail.markCount = 1;
  drawRail(c, l.rail, rail);
  if (!l.timer.empty()) {
    if (v.lost) {
      glyphIn(c, ag::monitor_off28, l.timer);
    } else if (v.leftS) {
      char left[8];
      formatTimeLeft(left, sizeof(left), v.leftS);
      const int w = chipWidth(c, &ag::hourglass20, left, Font::Label);
      Box chip = l.timer;
      if (w < chip.w) chip.cutLeft(chip.w - w);
      drawChip(c, chip, &ag::hourglass20, left, Font::Label);
    }
  }
  if (!l.pill.empty()) {
    char fig[12];
    snprintf(fig, sizeof(fig), "%u/%u", static_cast<unsigned>(v.waitIndex), static_cast<unsigned>(v.waitCount));
    drawPill(c, l.pill.centred(l.pill.w - GAP, 36), fig, Font::Label);
  }
  if (l.tabCount > 0) {
    const ag::Glyph* glyphs[FOCUS_TABS] = {};
    for (int i = 0; i < l.tabCount; ++i) {
      // The Now tab beside a Request tab: the request carries the needs-you mark, Now the work.
      const bool waits = v.look == Look::NeedsYou || v.look == Look::Asks;
      const ag::Glyph* now = v.hasRequest && waits ? &ag::work28 : &lookGlyph<28>(v.look);
      glyphs[i] = l.tabLeaf[i] == FocusLeaf::Request ? (v.asks ? &ag::question28 : &ag::wait28) : now;
    }
    drawTabs(c, l.tabRow, glyphs, l.tabCount, l.activeTab);
  }
}

// The selection ring of a button board.
void ring(Canvas& c, const Box& b, const bool onInk) { c.roundFrame(b.inset(6), R_CHIP, W_HAIR, !onInk); }

void drawRow(Canvas& c, const Box& b, const FocusActView& a, const bool live, const bool refused, const bool armed) {
  const bool inverted = (a.picked || armed) && live;
  if (inverted) {
    c.roundFill(b, R_BTN);
  } else {
    c.roundFrame(b, R_BTN, W_HAIR);
  }
  if (!live) c.hatch(b.inset(W_HAIR + 2), 8);
  Box in = b.inset(PAD, 0);
  if (refused) glyphIn(c, ag::cross20, in.cutRight(20), !inverted);
  if (!live) {
    char buf[64];
    const size_t n = fitText(c, Font::LabelBold, a.label, strlen(a.label), in.w, Cut::End, buf, sizeof(buf));
    if (n) {
      const int w = c.textWidth(Font::LabelBold, buf, n);
      const int y = in.y + (in.h - lineH(Font::LabelBold)) / 2;
      clearPatch(c, Box{in.x - 4, y, w + 8, lineH(Font::LabelBold)});
      c.text(Font::LabelBold, in.x, y, buf, n);
    }
    return;
  }
  textMid(c, Font::LabelBold, in, a.label, Cut::End, !inverted);
}

void drawAlways(Canvas& c, const Box& b, const FocusView& v, const bool live, const bool refused, const bool armed) {
  const bool inverted = armed && live;
  if (inverted) {
    c.roundFill(b, R_BTN);
  } else {
    c.roundFrame(b, R_BTN, W_RULE);
  }
  if (!live) c.hatch(b.inset(W_RULE + 2), 8);
  Box in = b.inset(PAD, 0);
  const ag::Glyph& g = refused ? ag::cross44 : ag::always36;
  const Box gb = in.cutLeft(g.size);
  if (!live) clearPatch(c, gb.centred(g.size + 8, g.size + 8));
  glyphIn(c, g, gb, !inverted);
  in.cutLeft(GAP);
  const Box fb = in.cutRight(20);
  if (live) glyphIn(c, ag::folder20, fb, !inverted);
  in.cutRight(GAP);
  if (live) textMid(c, Font::Code, in, v.rule, Cut::End, !inverted);
}

void drawActs(Canvas& c, const FocusLayout& l, const FocusView& v) {
  const bool live = !v.lost;
  for (int i = 0; i < v.actCount && i < FOCUS_ACTS; ++i) {
    const Box& b = l.acts[i];
    if (b.empty()) continue;
    const FocusActView& a = v.acts[i];
    const bool refused = v.refused == i;
    const bool armed = v.armed == i && live;
    const ag::Glyph* g = nullptr;
    ButtonStyle style = ButtonStyle::Quiet;
    bool onInk = false;  // the button is black where the selection ring goes
    switch (a.act) {
      case FocusAct::Option:
      case FocusAct::Toggle:
        drawRow(c, b, a, live, refused, armed);
        if (v.selected == i) ring(c, b, a.picked || armed);
        continue;
      case FocusAct::Always:
        drawAlways(c, b, v, live, refused, armed);
        if (v.selected == i) ring(c, b, armed);
        continue;
      case FocusAct::Message:
        continue;  // the card, drawn with the Now leaf
      case FocusAct::Allow:
        style = ButtonStyle::Primary;
        g = &ag::check44;
        onInk = !armed;
        break;
      case FocusAct::Send:
        style = ButtonStyle::Primary;
        g = &ag::send36;
        onInk = !armed;
        break;
      case FocusAct::Keys:
        style = ButtonStyle::Primary;
        g = &ag::keyboard36;
        onInk = !armed;
        break;
      case FocusAct::Deny:
        style = ButtonStyle::Outline;
        g = &ag::cross44;
        onInk = armed;
        break;
      case FocusAct::Dismiss:
        style = v.variant == FocusVariant::Notice ? ButtonStyle::Outline : ButtonStyle::Quiet;
        g = &ag::check44;
        onInk = armed;
        break;
      case FocusAct::OnPc:
        g = &ag::monitor36;
        onInk = armed;
        break;
      case FocusAct::Review:
        g = &ag::eye36;
        onInk = armed;
        break;
    }
    if (!live) style = ButtonStyle::Off;
    if (refused) g = &ag::cross44;
    drawButton(c, b, style, g, armed);
    if (v.selected == i && live) ring(c, b, onInk);
  }
  // Send, until it is offered: drawn off where it will be.
  if (!l.sendSlot.empty()) {
    bool send = false;
    for (int i = 0; i < v.actCount; ++i) send |= v.acts[i].act == FocusAct::Send;
    if (!send) drawButton(c, l.sendSlot, ButtonStyle::Off, &ag::send36);
  }
}

void drawContent(Canvas& c, const FocusLayout& l, const FocusView& v) {
  if (l.content.empty()) return;
  drawCard(c, l.content, CardStyle::Plain);
  const FocusExcerpt& ex = v.excerpt;
  if (v.content == FocusContent::None || ex.count == 0) {
    glyphIn(c, titleGlyph(v), l.text);
    return;
  }
  const int n = ex.count < l.boxLines ? ex.count : l.boxLines;
  for (int i = 0; i < n; ++i) {
    const LineSpan& s = ex.spans[i];
    const int y = l.text.y + i * l.lineH;
    if (i == 0 && reviewLine(s) == RL_PATH && v.hasCounts) {
      // The path and "+12 -3" on the first line.
      char add[8], del[8], fig[20];
      formatCount(add, sizeof(add), v.addN);
      formatCount(del, sizeof(del), v.delN);
      snprintf(fig, sizeof(fig), "+%s -%s", add, del);
      const int fw = c.textWidth(Font::CodeBold, fig, strlen(fig));
      c.text(Font::CodeBold, l.text.right() - fw, y, fig, strlen(fig));
      const Box path{l.text.x, l.text.y, l.text.w - fw - GAP, l.text.h};
      drawReviewLine(c, path, l.lineH, ex.text, ex.dropped, s, y);
      continue;
    }
    drawReviewLine(c, l.text, l.lineH, ex.text, ex.dropped, s, y);
  }
  if (focusMore(l, v)) {
    Box foot = l.foot;
    glyphIn(c, ag::next24, foot.cutRight(24));
    foot.cutRight(4);
    glyphIn(c, ag::eye20, foot.cutRight(20));
  }
}

void drawContext(Canvas& c, const FocusLayout& l, const FocusView& v) {
  if (l.context.empty()) return;
  Box row = l.context;
  if (v.refused >= 0 && v.reason[0]) {
    glyphIn(c, ag::cross20, row.cutLeft(20));
    row.cutLeft(GAP);
    textMid(c, Font::Tiny, row, v.reason);
    return;
  }
  if (v.variant == FocusVariant::Question || v.variant == FocusVariant::Form) return;
  if (v.project[0]) {
    glyphIn(c, ag::folder20, row.cutLeft(20));
    row.cutLeft(4);
    const int w = textMid(c, Font::Tiny, Box{row.x, row.y, row.w / 2, row.h}, v.project, Cut::Middle);
    row.cutLeft(w + 2 * GAP);
  }
  if (v.branch[0] && row.w > 40) {
    glyphIn(c, ag::git20, row.cutLeft(20));
    row.cutLeft(4);
    textMid(c, Font::Tiny, row, v.branch, Cut::Middle);
  }
}

void drawQuestion(Canvas& c, const FocusLayout& l, const FocusView& v) {
  if (l.question.empty() || !v.question[0]) return;
  // Body when the question fits it, else the smaller Label.
  constexpr int CAP = 16;
  LineSpan spans[CAP];
  const WrapResult r = wrapText(c, Font::Body, v.question, strlen(v.question), l.question.w, Wrap::Prose, spans, CAP);
  const int bodyLines = l.question.h / lineH(Font::Body);
  const Font f = static_cast<int>(r.count) <= bodyLines ? Font::Body : Font::Label;
  drawWrapped(c, f, l.question, v.question, l.question.h / lineH(f));
}

void drawRequest(Canvas& c, const FocusLayout& l, const FocusView& v) {
  // The title: what is asked, and the daemon's title.
  Box t = l.title;
  const ag::Glyph& g = titleGlyph(v);
  glyphIn(c, g, t.cutLeft(g.size));
  t.cutLeft(GAP);
  textMid(c, Font::LabelBold, t, v.title);
  if (!l.qpill.empty()) {
    char fig[12];
    snprintf(fig, sizeof(fig), "%u/%u", static_cast<unsigned>(v.qIndex + 1), static_cast<unsigned>(v.qCount));
    drawPill(c, l.qpill.centred(l.qpill.w - GAP, 36), fig, Font::Label);
  }
  if (!l.note.empty()) {
    Box n = l.note;
    glyphIn(c, agentGlyph<20>(v.agent), n.cutLeft(20));
    n.cutLeft(GAP);
    textMid(c, Font::Label, n, v.note);
  }
  drawQuestion(c, l, v);
  drawContent(c, l, v);
  drawContext(c, l, v);
  drawActs(c, l, v);
}

void drawNow(Canvas& c, const FocusLayout& l, const FocusView& v) {
  Box s = l.state;
  const ag::Glyph& g = lookGlyph<52>(v.look);
  glyphIn(c, g, s.cutLeft(g.size));
  s.cutLeft(PAD);
  // The last calls at the right, newest at the right end and inverted.
  for (int i = 0; i < v.stepCount; ++i) {
    const Box cell = s.cutRight(36);
    const ag::Glyph& k = kindGlyph<28>(v.steps[i]);
    if (i == 0) {
      c.roundFill(cell.centred(36, 36), R_CHIP);
      glyphIn(c, k, cell, false);
    } else {
      glyphIn(c, k, cell);
    }
    s.cutRight(4);
  }
  textMid(c, Font::Title, s, v.age);
  drawWrapped(c, Font::Body, l.summary, v.summary, FOCUS_SUMMARY_LINES);
  if (!l.card.empty()) {
    drawCard(c, l.card, CardStyle::Plain);
    const Box head{l.card.x + PAD, l.card.y + PAD, l.card.w - 2 * PAD, 28};
    glyphIn(c, ag::bubble28, Box{head.x, head.y, 28, 28});
    if (!v.cardInert) {
      glyphIn(c, ag::next24, Box{head.right() - 24, head.y, 24, 28});
      drawWrapped(c, Font::Body, l.cardText, v.preview, l.cardLines);
    }
    for (int i = 0; i < v.actCount; ++i) {
      if (v.acts[i].act == FocusAct::Message && v.selected == i) ring(c, l.card, false);
    }
    if (v.lost) c.hatch(l.card.inset(W_HAIR + 2), 8);
  }
  drawActs(c, l, v);
}

}  // namespace

void drawFocus(Canvas& c, const FocusLayout& l, const FocusView& v) {
  drawRailPart(c, l, v);
  if (v.leaf == FocusLeaf::Request && v.hasRequest) {
    drawRequest(c, l, v);
  } else {
    drawNow(c, l, v);
  }
}

FocusHit hitFocus(const FocusLayout& l, const FocusView& v, const int x, const int y, int* index) {
  if (l.rail.back.contains(x, y)) return FocusHit::Back;
  if (v.lost) return FocusHit::None;
  if (l.pill.contains(x, y)) return FocusHit::Pill;
  for (int i = 0; i < l.tabCount; ++i) {
    if (l.tabs[i].contains(x, y)) {
      if (index) *index = i;
      return FocusHit::Tab;
    }
  }
  if (l.qpill.contains(x, y)) return FocusHit::QuestionPill;
  for (int i = 0; i < v.actCount && i < FOCUS_ACTS; ++i) {
    if (l.acts[i].contains(x, y)) {
      if (index) *index = i;
      return FocusHit::Act;
    }
  }
  if (v.leaf == FocusLeaf::Request && v.hasRequest && v.content != FocusContent::None && l.content.contains(x, y)) {
    return FocusHit::Content;
  }
  return FocusHit::None;
}

uint32_t urgentHash(const FocusView& v) {
  agentlink::Fnv h;
  h.byte(static_cast<uint8_t>(v.leaf));
  h.byte(static_cast<uint8_t>((v.tabs ? 1 : 0) | (v.hasRequest ? 2 : 0) | (v.asks ? 4 : 0) | (v.lost ? 8 : 0)));
  h.add(v.rid);
  h.byte(v.waitCount);
  // The Now leaf's state matters when it turns to something that needs a look.
  const bool notable =
      v.look == Look::NeedsYou || v.look == Look::Asks || v.look == Look::Done || v.look == Look::Failed;
  h.byte(notable ? static_cast<uint8_t>(v.look) : 0xFF);
  // The request's content and the last message's card each show on one leaf only: a change to the
  // other leaf's content repaints nothing.
  const bool request = v.leaf == FocusLeaf::Request && v.hasRequest;
  if (request) {
    h.byte(static_cast<uint8_t>(v.variant));
    h.byte(static_cast<uint8_t>(v.content));
    h.byte(v.loading ? 1 : 0);
    h.byte(v.qIndex);
    h.add(v.title);
    h.add(v.question);
    h.add(v.excerpt.textHash);
  }
  for (int i = 0; i < v.actCount && i < FOCUS_ACTS; ++i) {
    const FocusActView& a = v.acts[i];
    h.byte(static_cast<uint8_t>(a.act));
    h.byte(a.picked ? 1 : 0);
    h.add(a.label);
  }
  h.byte(static_cast<uint8_t>(v.armed));
  h.byte(static_cast<uint8_t>(v.refused));
  h.add(v.reason);
  if (!request) {
    h.byte(v.cardInert ? 1 : 0);
    h.add(v.lm);
  }
  return h.value();
}

uint32_t allHash(const FocusView& v) {
  agentlink::Fnv h;
  h.add(urgentHash(v));
  h.byte(static_cast<uint8_t>(v.look));
  h.byte(static_cast<uint8_t>(v.battery));
  h.byte(static_cast<uint8_t>(v.selected));
  h.byte(v.waitIndex);
  h.add(v.leftS);
  h.add(v.name);
  h.add(v.age);
  h.add(v.summary);
  h.add(v.preview);
  h.add(v.note);
  h.add(v.project);
  h.add(v.branch);
  h.add(v.rule);
  h.add(v.steps, v.stepCount);
  h.add(v.addN);
  h.add(v.delN);
  return h.value();
}

}  // namespace agentui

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

size_t firstLine(const char* t) {
  size_t n = 0;
  while (t[n] && t[n] != '\n') ++n;
  return n;
}

// The fixed cell of a tab (P1-13).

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
  // The sheet closes when the request under it changes, or its rule does; so does any hold shown.
  const char* rule = a.hasRule ? a.rule : "";
  if (out.sheet && (out.rid != a.rid || strcmp(out.rule, rule) != 0 || out.ruleScope != a.ruleScope ||
                    out.ruleWide != (a.hasRule && a.ruleWide))) {
    out.sheet = false;
    out.sheetRow = -1;
    out.armed = -1;
    out.holdHint = -1;
  }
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
  copy(out.rule, sizeof(out.rule), rule);
  out.ruleScope = a.ruleScope;
  out.ruleWide = a.hasRule && a.ruleWide;
  out.ruleLocked = false;  // fitFocusRule() measures it
  copy(out.project, sizeof(out.project), s ? s->repo : "");
  copy(out.branch, sizeof(out.branch), s ? s->br : "");
  out.hasCounts = a.rv == AL_REVIEW_KIND_DIFF && (a.addN || a.delN);
  out.addN = a.addN;
  out.delN = a.delN;
  out.loading = false;
  out.qCount = a.questionCount;
  // A Form (more than one question) has one more page: the summary.
  if (out.qIndex >= out.qCount + (out.qCount > 1 ? 1 : 0)) out.qIndex = 0;

  if (a.questionCount > 0) {
    for (uint8_t k = 0; k < a.questionCount && k < agentlink::MAX_QUESTIONS; ++k) {
      const agentlink::Question& qk = a.questions[k];
      copy(out.qHeads[k], sizeof(out.qHeads[k]), qk.header[0] ? qk.header : qk.text);
    }
    if (out.qIndex == out.qCount) {
      copy(out.title, sizeof(out.title), a.title);
      out.question[0] = '\0';
      out.content = FocusContent::None;
      setFocusExcerpt(out.excerpt, ReviewKind::Command, "", 0, false);
      return;
    }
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
                  FocusView& out, const agentlink::Graph* graph) {
  const bool meta = privacy == AL_PRIVACY_META;
  out.look = sessionLook(agentlink::shownState(s), waiting, asks);
  out.agent = s.agent;
  out.job = s.agent == AL_AGENT_SHELL;
  out.working = s.state == AL_SESS_STATE_WORK || s.state == AL_SESS_STATE_START;
  copy(out.name, sizeof(out.name), s.repo);
  formatAge(out.age, sizeof(out.age), nowUnix, s.tst);
  copy(out.summary, sizeof(out.summary), meta ? "" : s.sum);
  if (s.failedTurn && !out.working && !out.job) copy(out.summary, sizeof(out.summary), meta ? "" : s.er);
  out.ntf = s.ntf;
  out.snoozed = s.snz > nowUnix && nowUnix > 0;
  out.onPc = agentlink::waitsOnPc(s, waiting);
  out.pcWhy = out.onPc ? s.pcWhy : 0;
  out.failedTurn = s.failedTurn && !out.working && !out.job;
  out.ctx = s.ctx == agentlink::CTX_UNKNOWN ? CTX_NONE : (s.ctx > 100 ? 100 : s.ctx);
  out.pm = s.pm;
  out.prs = s.prs;
  out.pr = s.pr;
  copy(out.model, sizeof(out.model), s.mdl);
  copy(out.branch, sizeof(out.branch), s.br);
  // The ribbon while it works or has calls in this turn.
  const int calls = ribbonFrom(s, graph, out.ribbon, FOCUS_RIBBON);
  out.ribbonCount = static_cast<uint8_t>(out.working || s.n > 0 ? calls : 0);
  out.turn = turnChipsOf(s.turn);
  // A job: its time against its estimate while it runs, its exit status and length once it ended.
  out.jobRunning = out.job && out.working;
  out.exitCode = exitCodeOf(s);
  out.jobFill = -1;
  if (out.jobRunning) {
    out.jobS = (nowUnix > s.t0 && s.t0 > 0) ? nowUnix - s.t0 : 0;
    if (s.eta > 0 && s.t0 > 0 && nowUnix > 0) {
      out.jobFill = static_cast<int16_t>(out.jobS >= s.eta ? 1000 : out.jobS * 1000 / s.eta);
    }
  } else {
    out.jobS = (s.tst > s.t0 && s.t0 > 0) ? s.tst - s.t0 : 0;
  }
  copy(out.qd, sizeof(out.qd), s.qd);  // the owner's own words: shown under every privacy level
  copy(out.ask, sizeof(out.ask), meta ? "" : s.q);
  out.rpCount = 0;
  for (size_t i = 0; !meta && i < s.rpCount && i < agentlink::MAX_REPLIES; ++i) {
    copy(out.rp[out.rpCount++], sizeof(out.rp[0]), s.rp[i]);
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

  // The Trail: the graph when it is this session's.
  out.calls = s.n;
  out.graphIn = graph && graph->sid == s.sid;
  out.nodeCount = 0;
  out.drop = 0;
  if (out.graphIn) {
    out.nodeCount = graph->count < FOCUS_NODES ? graph->count : static_cast<uint8_t>(FOCUS_NODES);
    memcpy(out.nodes, graph->nodes, out.nodeCount * sizeof(out.nodes[0]));
    memcpy(out.la, graph->la, sizeof(out.la));
    out.drop = graph->drop;
  }
}

// ---- The Now leaf's acts

void focusNowActs(FocusView& v, const FocusNowCaps& caps) {
  v.actCount = 0;
  const auto add = [&v](const FocusAct act, const bool off, const uint8_t a = 0, const char* label = "") {
    if (v.actCount >= FOCUS_ACTS) return;
    FocusActView& out = v.acts[v.actCount++];
    out = FocusActView{};
    out.act = act;
    out.off = off;
    out.a = a;
    copy(out.label, sizeof(out.label), label);
  };
  if (v.lm && !v.cardInert) add(FocusAct::Message, false);
  if (v.qd[0]) add(FocusAct::Unqueue, false);
  // The suggested replies come with a finished turn; typing them needs a daemon that types.
  for (uint8_t i = 0; !v.working && i < v.rpCount; ++i) add(FocusAct::Reply, !caps.types, i, v.rp[i]);
  if (v.job && !v.working) {
    add(FocusAct::Rerun, false);
  } else {
    add(FocusAct::Keys, !caps.canType);
  }
  add(FocusAct::OnPc, false);
  add(FocusAct::Stop, !(v.working && caps.types));
  add(FocusAct::Bell, !v.working);
  add(FocusAct::Snooze, false);
}

FocusCommand focusCommand(const FocusView& v, const int act) {
  FocusCommand c;
  if (act < 0 || act >= v.actCount || act >= FOCUS_ACTS || v.lost) return c;
  const FocusActView& a = v.acts[act];
  if (a.off) return c;
  switch (a.act) {
    case FocusAct::Keys:
      c.cmd = FocusCmd::OpenKeys;
      break;
    case FocusAct::Message:
      c.cmd = FocusCmd::OpenMessage;
      break;
    case FocusAct::OnPc:
      c.cmd = FocusCmd::Focus;
      break;
    case FocusAct::Unqueue:
      c.cmd = FocusCmd::Unqueue;
      break;
    case FocusAct::Reply:
      c.cmd = FocusCmd::TypeReply;
      c.holdMs = static_cast<uint16_t>(agentlink::APPROVE_HOLD_MS);
      c.arg = a.a;
      break;
    case FocusAct::Rerun:
      c.cmd = FocusCmd::Rerun;
      c.holdMs = static_cast<uint16_t>(agentlink::STOP_HOLD_MS);
      break;
    case FocusAct::Stop:
      c.cmd = FocusCmd::Cancel;
      c.holdMs = static_cast<uint16_t>(agentlink::STOP_HOLD_MS);
      break;
    case FocusAct::Bell:
      c.cmd = v.ntf ? FocusCmd::NotifyOff : FocusCmd::NotifyOn;
      break;
    case FocusAct::Snooze:
      c.cmd = FocusCmd::Snooze;
      c.arg = FOCUS_SNOOZE_MIN;
      break;
    default:
      break;  // the Request leaf's answers: the activity's board
  }
  return c;
}

// ---- The Trail's marks

uint32_t focusActHoldMs(const FocusView& v, const int act) {
  if (act < 0 || act >= v.actCount || act >= FOCUS_ACTS) return 0;
  const FocusActView& a = v.acts[act];
  if (a.holdMs) return a.holdMs;
  switch (a.act) {
    case FocusAct::Allow:
    case FocusAct::Send:
      return agentlink::APPROVE_HOLD_MS;
    case FocusAct::Always:
      return agentlink::GRANT_HOLD_MS;
    default:
      return focusCommand(v, act).holdMs;
  }
}

TrailMark trailMark(const uint16_t node) {
  TrailMark m;
  const uint8_t k = agentlink::graphKind(node);
  const uint8_t kind = k < KIND_COUNT ? k : static_cast<uint8_t>(KIND_OTHER);
  const uint8_t state = agentlink::graphState(node);
  m.lane = agentlink::graphLane(node);
  m.glyph = m.lane ? &kindGlyph<20>(kind) : &kindGlyph<28>(kind);
  m.ring = m.lane != 0;
  m.dotted = state == 0;
  m.cross = state == 2;
  m.open = agentlink::graphFork(node);
  m.close = agentlink::graphMerge(node);
  return m;
}

const ag::Glyph* laneKindGlyph(const uint8_t laneKind) {
  switch (laneKind) {
    case 1:
      return &ag::search20;  // explore
    case 2:
    case 3:
      return &ag::agent20;  // task, general purpose
    case 4:
      return &ag::eye20;  // code review
    case 5:
      return &ag::web20;  // research
    case 6:
      return &ag::plan20;  // plan
    default:
      return nullptr;
  }
}

// ---- Layout

namespace {

// Where an act of the Request page goes.
enum class Place : uint8_t { None, Left, More, Right, Sheet, Row };

// Deny takes the left cell; Dismiss takes it when there is no Deny, else it is a row of the sheet.
Place placeOf(const FocusView& v, const FocusActView& a, const bool deny) {
  switch (a.act) {
    case FocusAct::Deny:
      return Place::Left;
    case FocusAct::Dismiss:
      return deny ? Place::Sheet : Place::Left;
    case FocusAct::Allow:
    case FocusAct::Send:
      return Place::Right;
    case FocusAct::More:
      return Place::More;
    case FocusAct::Always:
    case FocusAct::OnPc:
    case FocusAct::Review:
      return Place::Sheet;
    case FocusAct::Option:
      return Place::Row;
    case FocusAct::Toggle:
      return a.a == v.qIndex && !focusSummary(v) ? Place::Row : Place::None;
    default:
      return Place::None;
  }
}

// The sheet's rows in their order: Always allow, Answer on the PC, Read it all, Dismiss.
int sheetOrder(const FocusAct act) {
  switch (act) {
    case FocusAct::Always:
      return 0;
    case FocusAct::OnPc:
      return 1;
    case FocusAct::Review:
      return 2;
    default:
      return 3;
  }
}

void layoutRequest(const Box& area, const FocusView& v, FocusLayout& out) {
  bool deny = false;
  for (int i = 0; i < v.actCount && i < FOCUS_ACTS; ++i) deny = deny || v.acts[i].act == FocusAct::Deny;

  // The bar's slots and the sheet's rows. The first act of a slot takes it; the sheet's rows keep
  // their order whatever order the acts come in.
  int sheetActs[v2::SHEET_ROWS];
  bool tall[v2::SHEET_ROWS] = {};
  int rows = 0;
  for (int order = 0; order < FOCUS_SHEET_ROWS; ++order) {
    for (int i = 0; i < v.actCount && i < FOCUS_ACTS && rows < v2::SHEET_ROWS; ++i) {
      if (placeOf(v, v.acts[i], deny) != Place::Sheet || sheetOrder(v.acts[i].act) != order) continue;
      tall[rows] = v.acts[i].act == FocusAct::Always;
      sheetActs[rows++] = i;
    }
  }
  v2::layoutSheet(area, rows, tall, out.sheet);
  for (int k = 0; k < rows; ++k) out.sheetAct[k] = static_cast<int8_t>(sheetActs[k]);
  int optionActs[FOCUS_ACTS];
  int options = 0;
  for (int i = 0; i < v.actCount && i < FOCUS_ACTS; ++i) {
    const Place p = placeOf(v, v.acts[i], deny);
    if (p == Place::Row) optionActs[options++] = i;
    const int slot = p == Place::Left ? 0 : (p == Place::More ? 1 : (p == Place::Right ? 2 : -1));
    // More only when the sheet has a row.
    if (slot >= 0 && out.barAct[slot] < 0 && (p != Place::More || rows > 0)) out.barAct[slot] = static_cast<int8_t>(i);
  }

  // The title row: the kind in the glyph column, the title, the waiting requests' tag at the right
  // and a form's question tag before it.
  Box title = out.titleRow;
  title.cutLeft(v2::INDENT_GLYPH);
  if (v.waitCount > 1 && !v.lost) {
    out.pill = title.cutRight(FOCUS_TAG_W);
    title.cutRight(v2::GAP);
  }
  if (v.variant == FocusVariant::Form) out.qpill = title.cutRight(FOCUS_QTAG_W);

  // The content block: the option rows at its foot, a question or the text above them.
  Box block = out.block;
  if (focusSummary(v)) {
    out.question = block;
  } else {
    for (int k = options - 1; k >= 0; --k) {
      out.acts[optionActs[k]] = block.cutBottom(FOCUS_OPTION_H);
      block.cutBottom(k > 0 ? v2::GAP : v2::GAP_ZONE);
    }
    if (v.variant == FocusVariant::Question || v.variant == FocusVariant::Form) {
      const int maxQ = FOCUS_QUESTION_LINES * v2::PITCH_READ;
      out.question = block.cutTop(block.h < maxQ ? block.h : maxQ);
    } else {
      out.content = block;
      out.lineH = v.content == FocusContent::Plan ? v2::PITCH_READ : v2::PITCH_FINE;
      out.boxLines = block.h > 0 ? block.h / out.lineH : 0;
      out.text = Box{block.x, block.y, block.w, out.boxLines * out.lineH};
    }
  }

  if (v.sheet && rows > 0) {
    // The sheet covers the bar and holds the page under it: only its rows can be pressed.
    for (int i = 0; i < FOCUS_ACTS; ++i) out.acts[i] = Box{};
    for (int k = 0; k < rows; ++k) out.acts[sheetActs[k]] = out.sheet.rows[k];
    return;
  }
  for (int s = 0; s < v2::BAR_SLOTS; ++s) {
    if (out.barAct[s] >= 0) out.acts[out.barAct[s]] = out.bar.slots[s];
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

bool barAct(const FocusAct act) {
  return act == FocusAct::Keys || act == FocusAct::Rerun || act == FocusAct::OnPc || act == FocusAct::Stop ||
         act == FocusAct::Bell || act == FocusAct::Snooze;
}

void layoutNow(const Box& leaf, const FocusView& v, FocusLayout& out) {
  Box b = leaf.inset(PAD, 0);
  b.cutTop(GAP);
  // The bar at the foot: five quiet buttons in their act order.
  out.nowBar = b.cutBottom(BAR_H);
  int idx[FOCUS_ACTS];
  int n = 0;
  int message = -1;
  int unqueue = -1;
  int replies[FOCUS_REPLIES];
  int nr = 0;
  for (int i = 0; i < v.actCount && i < FOCUS_ACTS; ++i) {
    const FocusAct act = v.acts[i].act;
    if (barAct(act)) idx[n++] = i;
    if (act == FocusAct::Message) message = i;
    if (act == FocusAct::Unqueue) unqueue = i;
    if (act == FocusAct::Reply && nr < FOCUS_REPLIES) replies[nr++] = i;
  }
  if (n > 0) splitRow(out.nowBar.inset(0, (BAR_H - BTN_SECOND_H) / 2), idx, n, out);
  b.cutBottom(GAP);

  out.state = b.cutTop(FOCUS_STATE_H);
  out.meta = b.cutTop(FOCUS_META_H);
  if (v.ribbonCount > 0) out.ribbon = b.cutTop(FOCUS_RIBBON_H);
  // The summary while it works; a job's command line always.
  if ((v.working || v.job) && v.summary[0]) out.summary = b.cutTop(FOCUS_SUMMARY_LINES * lineH(Font::Body));
  b.cutTop(GAP);
  // What needs the owner first: a request that went to the PC, else a turn that failed.
  if (v.onPc || v.failedTurn) {
    out.status = b.cutTop(v.onPc || !v.summary[0] ? FOCUS_PC_H : FOCUS_FAILED_H);
    b.cutTop(GAP);
  }
  if (v.refused >= 0) {
    out.reason = b.cutBottom(FOCUS_REASON_H);
    b.cutBottom(GAP);
  }

  // The cards, in NowCard order (the order they are left out in when short of room).
  const bool ask = !v.working && v.ask[0] != '\0';
  const int askH = ask ? FOCUS_ASK_LINES * lineH(Font::Body) : 0;
  int h[5] = {};
  h[static_cast<int>(NowCard::Queued)] = v.qd[0] ? FOCUS_QUEUED_H : 0;
  h[static_cast<int>(NowCard::Figures)] = !v.working && !v.job && v.turn.has ? FOCUS_CHIPS_H : 0;
  h[static_cast<int>(NowCard::Question)] =
      ask || nr > 0 ? askH + (ask && nr > 0 ? GAP : 0) + nr * FOCUS_REPLY_H + (nr > 1 ? (nr - 1) * GAP : 0) : 0;
  h[static_cast<int>(NowCard::Job)] = v.job ? FOCUS_CHIPS_H : 0;
  h[static_cast<int>(NowCard::Message)] = message >= 0 ? FOCUS_CARD_H : (v.cardInert ? FOCUS_INERT_H : 0);
  int total = -GAP;
  for (const int k : h) total += k ? k + GAP : 0;
  for (int k = 0; k < 5 && total > b.h; ++k) {
    if (!h[k]) continue;
    total -= h[k] + GAP;
    h[k] = 0;
  }
  // Placed top down: the queued message, the figures, a job, the message card, the question.
  const auto take = [&b](const int height) {
    const Box box = b.cutTop(height);
    b.cutTop(GAP);
    return box;
  };
  if (const int q = h[static_cast<int>(NowCard::Queued)]) {
    out.queued = take(q);
    if (unqueue >= 0) out.acts[unqueue] = Box{out.queued.right() - TOUCH_MIN, out.queued.y, TOUCH_MIN, q};
  }
  if (const int f = h[static_cast<int>(NowCard::Figures)]) out.figures = take(f);
  if (const int j = h[static_cast<int>(NowCard::Job)]) out.job = take(j);
  if (const int m = h[static_cast<int>(NowCard::Message)]) {
    out.card = take(m);
    if (message >= 0) {
      out.cardLines = (m - 2 * PAD) / lineH(Font::Body);
      out.cardText = Box{out.card.x + PAD + 28 + GAP, out.card.y + PAD, out.card.w - 2 * PAD - 28 - GAP - 24 - GAP,
                         out.cardLines * lineH(Font::Body)};
      out.acts[message] = out.card;
    }
  }
  if (const int q = h[static_cast<int>(NowCard::Question)]) {
    Box box = take(q);
    if (ask) {
      out.ask = box.cutTop(askH);
      box.cutTop(GAP);
    }
    for (int k = 0; k < nr; ++k) {
      out.acts[replies[k]] = box.cutTop(FOCUS_REPLY_H);
      box.cutTop(GAP);
    }
  }
}

void layoutTrail(const Box& leaf, FocusLayout& out) {
  Box b = leaf;
  b.cutTop(GAP);
  out.trailHead = b.cutTop(FOCUS_TRAIL_HEAD_H).inset(PAD, 0);
  b.cutTop(GAP);
  out.trailFoot = b.cutBottom(FOCUS_TRAIL_FOOT_H).inset(PAD, 0);
  b.cutBottom(GAP);
  const int cols = b.w / FOCUS_CELL < FOCUS_TRAIL_COLS ? b.w / FOCUS_CELL : FOCUS_TRAIL_COLS;
  const int maxRows = (FOCUS_NODES + FOCUS_TRAIL_COLS - 1) / FOCUS_TRAIL_COLS;
  const int rows = b.h / FOCUS_CELL < maxRows ? b.h / FOCUS_CELL : maxRows;
  const int gw = cols * FOCUS_CELL;
  out.grid = Box{b.x + (b.w - gw) / 2, b.y, gw, rows * FOCUS_CELL};
}

}  // namespace

void focusTitle(const FocusLayout& l, Box* glyph, Box* title) {
  Box row = l.titleRow;
  *glyph = row.cutLeft(v2::GLYPH_COL);
  row.cutLeft(v2::INDENT_GLYPH - v2::GLYPH_COL);
  const Box& tag = !l.qpill.empty() ? l.qpill : l.pill;
  if (!tag.empty()) row.w = tag.x - v2::GAP - row.x;
  *title = row;
}

Box focusEar(const FocusLayout& l) { return l.content.empty() ? Box{} : v2::dogEar(l.content); }

void layoutFocus(const Box& area, const FocusView& v, FocusLayout& out) {
  out = FocusLayout{};
  const bool request = v.leaf == FocusLeaf::Request && v.hasRequest;
  const bool trail = !request && v.leaf == FocusLeaf::Trail && v.trail;
  const FocusLeaf shown = request ? FocusLeaf::Request : (trail ? FocusLeaf::Trail : FocusLeaf::Now);
  // The pages, in their order: a dot each in the head.
  if (v.paged) {
    if (v.hasRequest) out.pageLeaf[out.pageCount++] = FocusLeaf::Request;
    out.pageLeaf[out.pageCount++] = FocusLeaf::Now;
    if (v.trail) out.pageLeaf[out.pageCount++] = FocusLeaf::Trail;
    for (int i = 0; i < out.pageCount; ++i) {
      if (out.pageLeaf[i] == shown) out.page = static_cast<int8_t>(i);
    }
  }
  const bool expired = !request && v.onPc && v.pcWhy == AL_CLEAR_WHY_EXPIRED;
  v2::HeadSpec head;
  head.glyph = false;
  head.timer = request || expired;
  head.pages = out.pageCount;
  v2::HeadLayout hl;
  v2::layoutHead(area, head, hl);
  out.head = FocusHead{hl.head, hl.back, hl.timer, hl.dots};
  out.leaf = Box{area.x, out.head.head.bottom(), area.w, area.bottom() - out.head.head.bottom()};

  // The Request page's zones, the same for every request (REFINE.md 6.5).
  const Box col = v2::column(area);
  out.titleRow = Box{col.x, out.head.head.bottom() + v2::UNIT, col.w, v2::ROW1_H};
  out.note = Box{col.x, out.titleRow.bottom(), col.w, v2::FOOT_H};
  out.notice = v2::noticeLine(area);
  v2::layoutBar(area, out.bar);
  const int blockY = out.note.bottom() + v2::UNIT;
  out.block = Box{col.x, blockY, col.w, out.notice.y - v2::UNIT - blockY};

  if (v.handed) {
    return;  // the PC and its words fill the page; nothing to act on
  } else if (request) {
    layoutRequest(area, v, out);
  } else if (trail) {
    layoutTrail(out.leaf, out);
  } else {
    layoutNow(out.leaf, v, out);
  }
}

Box trailCell(const FocusLayout& l, const int i) {
  const int cols = l.grid.w / FOCUS_CELL;
  if (i < 0 || cols <= 0) return Box{};
  const int row = i / cols;
  const int col = i % cols;
  if ((row + 1) * FOCUS_CELL > l.grid.h) return Box{};
  return Box{l.grid.x + col * FOCUS_CELL, l.grid.y + row * FOCUS_CELL, FOCUS_CELL, FOCUS_CELL};
}

Box focusRuleBox(const Box& row) {
  // Under the row's Label, from the glyph indent to its right edge.
  const int x = row.x + v2::INDENT_GLYPH;
  return Box{x, row.y + v2::UNIT + v2::PITCH_LABEL, row.right() - v2::GAP_ZONE - x, FOCUS_RULE_LINES * v2::PITCH_FINE};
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

// Prose wrapped into `box` in `font`, at most `maxLines` on `pitch` (0: the font's line height); the
// last line takes the rest, cut.
void drawWrapped(Canvas& c, const Font f, const Box& box, const char* text, const int maxLines, const bool ink = true,
                 const int pitch = 0) {
  if (!text || !*text || maxLines <= 0) return;
  constexpr int CAP = 16;
  LineSpan spans[CAP];
  const size_t len = strlen(text);
  const WrapResult r = wrapText(c, f, text, len, box.w, Wrap::Prose, spans, CAP);
  const int lh = pitch > 0 ? pitch : lineH(f);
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
      return ag::question32;
    case FocusVariant::Notice:
      return v.failedNotice ? ag::error32 : ag::done32;
    default:
      break;
  }
  if (v.content == FocusContent::Plan) return ag::plan32;
  return kindGlyph<32>(v.kind);
}

const ag::Glyph* holdMark(const uint32_t holdMs) {
  if (!holdMs) return nullptr;
  return holdMs > agentlink::APPROVE_HOLD_MS ? &ag::hold_long24 : &ag::hold24;
}

// The head: back, the name, the countdown on the Request page (the struck hourglass on Now once a
// request ran out on the reader), the page dots, the battery; the lost band under it.
void drawShell(Canvas& c, const FocusLayout& l, const FocusView& v) {
  // The head again, from the boxes kept: the same spec gives the same boxes.
  v2::HeadSpec spec;
  spec.glyph = false;
  spec.timer = !l.head.timer.empty();
  spec.pages = l.pageCount;
  v2::HeadLayout hl;
  const Box& h = l.head.head;  // the column's width: the area is a margin wider each side
  v2::layoutHead(Box{h.x - v2::MARGIN, h.y, h.w + 2 * v2::MARGIN, h.h}, spec, hl);
  v2::HeadView head;
  head.back = &ag::back24;
  head.name = v.name[0] ? v.name : nullptr;
  head.battery = v.battery;
  head.page = l.page;
  head.pages = l.pageCount;
  char left[8] = {};
  const bool request = v.leaf == FocusLeaf::Request && v.hasRequest;
  if (request && v.leftS) {
    formatTimeLeft(left, sizeof(left), countdownShown(v.leftS));
    head.timerGlyph = &ag::hourglass24;
    head.timer = left;
  }
  v2::drawHead(c, hl, head);
  if (!request && !l.head.timer.empty() && !v.leftS) {
    // The window ran out: the struck hourglass where the time left was (the hourglass is time left).
    const Box g{l.head.timer.right() - v2::GLYPH_S, l.head.timer.y + (l.head.timer.h - v2::GLYPH_S) / 2, v2::GLYPH_S,
                v2::GLYPH_S};
    glyphIn(c, ag::hourglass24, g);
    drawSmallCross(c, g.right() - 4, g.y - 2);
  }
  if (v.lost) v2::drawLostBand(c, v2::lostBand(hl));
}

// The text in the open: the review body's first lines as Review draws them, or the request's text.
void drawContent(Canvas& c, const FocusLayout& l, const FocusView& v) {
  const FocusExcerpt& ex = v.excerpt;
  if (l.content.empty() || v.content == FocusContent::None || ex.count == 0) return;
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
      const int fw = c.textWidth(Font::FineBold, fig, strlen(fig));
      c.text(Font::FineBold, l.text.right() - fw, y, fig, strlen(fig));
      const Box path{l.text.x, l.text.y, l.text.w - fw - v2::GAP, l.text.h};
      drawReviewLine(c, path, l.lineH, ex.text, ex.dropped, s, y);
      continue;
    }
    drawReviewLine(c, l.text, l.lineH, ex.text, ex.dropped, s, y);
  }
  if (focusMore(l, v)) {
    // There is more: the dog-ear, on paper cleared under it.
    const Box ear = focusEar(l);
    c.fill(ear.inset(-v2::GAP / 2), false);
    v2::drawDogEar(c, ear);
  }
}

// The summary: each question's header and what was picked, a line each; a cross where nothing is.
void drawSummary(Canvas& c, const FocusLayout& l, const FocusView& v) {
  Box b = l.question;
  for (uint8_t q = 0; q < v.qCount && q < agentlink::MAX_QUESTIONS; ++q) {
    if (b.h < v2::PITCH_LABEL * 2) break;
    v2::textLeft(c, Font::LabelBold, b.cutTop(v2::PITCH_LABEL), v.qHeads[q]);
    char picked[120] = {};
    size_t n = 0;
    for (int i = 0; i < v.actCount && i < FOCUS_ACTS; ++i) {
      const FocusActView& a = v.acts[i];
      if (a.act != FocusAct::Toggle || a.a != q || !a.picked) continue;
      n += snprintf(picked + n, sizeof(picked) - n, "%s%s", n ? ", " : "", a.label);
      if (n >= sizeof(picked) - 1) break;
    }
    Box row = b.cutTop(v2::PITCH_LABEL);
    glyphIn(c, n ? ag::check24 : ag::cross24, row.cutLeft(v2::GLYPH_COL));
    row.cutLeft(v2::INDENT_GLYPH - v2::GLYPH_COL);
    if (n) v2::textLeft(c, Font::Label, row, picked);
    b.cutTop(v2::GAP_ZONE);
  }
}

void drawQuestion(Canvas& c, const FocusLayout& l, const FocusView& v) {
  if (focusSummary(v)) {
    drawSummary(c, l, v);
    return;
  }
  if (l.question.empty() || !v.question[0]) return;
  // Read when the question fits it, else Label.
  constexpr int CAP = 16;
  LineSpan spans[CAP];
  const WrapResult r = wrapText(c, Font::Read, v.question, strlen(v.question), l.question.w, Wrap::Prose, spans, CAP);
  const bool read = static_cast<int>(r.count) <= l.question.h / v2::PITCH_READ;
  const Font f = read ? Font::Read : Font::Label;
  const int pitch = read ? v2::PITCH_READ : v2::PITCH_LABEL;
  drawWrapped(c, f, l.question, v.question, l.question.h / pitch, true, pitch);
}

// The notice line: one thing at a time. A refusal's reason, else the hint after a short press on a
// cell, else that the standing rule is too long to be saved here.
void drawNoticeLine(Canvas& c, const FocusLayout& l, const FocusView& v) {
  if (v.refused >= 0) {
    v2::drawNotice(c, l.notice, &ag::warn24, v.reason);
    return;
  }
  bool sheetHint = false;
  for (int k = 0; k < l.sheet.count; ++k) sheetHint = sheetHint || l.sheetAct[k] == v.holdHint;
  if (v.holdHint >= 0 && !sheetHint) {
    v2::drawNotice(c, l.notice, &ag::hold24, v.holdText);
    return;
  }
  if (v.ruleLocked && v.ruleLong) v2::drawNotice(c, l.notice, &ag::monitor24, v.ruleLong);
}

// The option rows in the content block.
void drawOptions(Canvas& c, const FocusLayout& l, const FocusView& v) {
  for (int i = 0; i < v.actCount && i < FOCUS_ACTS; ++i) {
    const FocusActView& a = v.acts[i];
    if ((a.act != FocusAct::Option && a.act != FocusAct::Toggle) || l.acts[i].empty()) continue;
    v2::OptionView o;
    o.text = a.label;
    o.picked = a.picked;
    o.check = &ag::check24;
    o.hold = v.lost ? nullptr : holdMark(focusActHoldMs(v, i));
    o.held = v.armed == i && !v.lost;
    v2::drawOption(c, l.acts[i], o);
    if (v.selected == i && !v.lost) c.fill(Box{l.acts[i].x + v2::GAP_ZONE, l.acts[i].bottom() - 12, 32, v2::W_HEAVY});
  }
}

void drawBarCells(Canvas& c, const FocusLayout& l, const FocusView& v) {
  v2::BarView bar;
  for (int s = 0; s < v2::BAR_SLOTS; ++s) {
    const int i = l.barAct[s];
    if (i < 0 || l.acts[i].empty()) continue;
    const FocusActView& a = v.acts[i];
    v2::CellView& cell = bar.cells[s];
    switch (a.act) {
      case FocusAct::Deny:
        cell.glyph = &ag::cross48;
        break;
      case FocusAct::Allow:
      case FocusAct::Dismiss:
        cell.glyph = &ag::check48;
        break;
      case FocusAct::Send:
        cell.glyph = &ag::send32;
        break;
      default:
        cell.glyph = &ag::more32;
        break;
    }
    cell.hold = holdMark(focusActHoldMs(v, i));
    cell.held = v.armed == i;
    cell.chosen = v.selected == i;
    bar.present[s] = true;
  }
  v2::drawBar(c, l.bar, bar);
}

// The rule whole, on up to two Fine lines under the Always row's Label.
WrapResult wrapRule(const Canvas& c, const Box& box, const char* rule, LineSpan* spans) {
  return wrapText(c, Font::Fine, rule, strlen(rule), box.w, Wrap::Code, spans, FOCUS_RULE_LINES + 1);
}

void drawSheetPart(Canvas& c, const FocusLayout& l, const FocusView& v) {
  v2::SheetRow rows[v2::SHEET_ROWS];
  int always = -1;
  for (int k = 0; k < l.sheet.count; ++k) {
    const int i = l.sheetAct[k];
    const FocusActView& a = v.acts[i];
    v2::SheetRow& r = rows[k];
    r.text = a.label;
    r.held = v.armed == i;
    r.hint = v.holdHint == i;
    switch (a.act) {
      case FocusAct::Always:
        r.glyph = &ag::always32;
        if (v.ruleLocked) {
          r.lines[0] = v.ruleLong;  // no hold: it cannot be saved here
        } else {
          r.hold = holdMark(focusActHoldMs(v, i));
          r.marks[0] = v.ruleWide ? &ag::warn24 : nullptr;
          r.marks[1] = v.ruleScope == AL_RULE_SCOPE_PROJECT ? &ag::folder24 : &ag::hourglass24;
          always = k;
        }
        break;
      case FocusAct::OnPc:
        r.glyph = &ag::monitor32;
        break;
      case FocusAct::Review:
        r.glyph = &ag::eye32;
        break;
      default:
        r.glyph = &ag::check32;
        break;
    }
  }
  v2::drawSheet(c, l.sheet, rows, v.sheetRow);
  if (always < 0) return;
  const Box tb = focusRuleBox(l.sheet.rows[always]);
  LineSpan spans[FOCUS_RULE_LINES + 1];
  const WrapResult r = wrapRule(c, tb, v.rule, spans);
  const int n = static_cast<int>(r.count) < FOCUS_RULE_LINES ? static_cast<int>(r.count) : FOCUS_RULE_LINES;
  const bool ink = !rows[always].held;
  for (int i = 0; i < n; ++i) {
    const int y = tb.y + i * v2::PITCH_FINE + (v2::PITCH_FINE - c.lineHeight(Font::Fine)) / 2;
    c.text(Font::Fine, tb.x + spans[i].indent, y, v.rule + spans[i].off, spans[i].len, ink);
  }
}

void drawRequest(Canvas& c, const FocusLayout& l, const FocusView& v) {
  // The title row: what is asked, the daemon's title, the tags.
  Box glyph, title;
  focusTitle(l, &glyph, &title);
  glyphIn(c, titleGlyph(v), glyph);
  v2::textLeft(c, Font::LabelBold, title, v.title);
  if (!l.pill.empty()) {
    char fig[12];
    snprintf(fig, sizeof(fig), "%u/%u", static_cast<unsigned>(v.waitIndex), static_cast<unsigned>(v.waitCount));
    v2::drawTag(c, l.pill, nullptr, fig);
  }
  if (!l.qpill.empty() && focusSummary(v)) {
    v2::drawTag(c, l.qpill, &ag::check24, nullptr);  // every question seen
  } else if (!l.qpill.empty()) {
    char fig[12];
    snprintf(fig, sizeof(fig), "%u/%u", static_cast<unsigned>(v.qIndex + 1), static_cast<unsigned>(v.qCount));
    v2::drawTag(c, l.qpill, &ag::question24, fig);
  }
  if (v.note[0]) {
    v2::textLeft(c, Font::Fine, Box{l.note.x + v2::INDENT_GLYPH, l.note.y, l.note.w - v2::INDENT_GLYPH, l.note.h},
                 v.note);
  }
  drawQuestion(c, l, v);
  drawContent(c, l, v);
  drawOptions(c, l, v);
  if (v.sheet && l.sheet.count > 0 && !v.lost) {
    drawSheetPart(c, l, v);  // over the bar and the notice line
    return;
  }
  drawNoticeLine(c, l, v);
  if (!v.lost) drawBarCells(c, l, v);  // the link is down: nothing acts, nothing is offered
}

// The selection ring of a button board.
void ring(Canvas& c, const Box& b, const bool onInk) { c.roundFrame(b.inset(6), R_CHIP, W_HAIR, !onInk); }

void drawRow(Canvas& c, const Box& b, const FocusActView& a, const bool live, const bool refused, const bool armed,
             const uint32_t holdMs, const bool hint) {
  const bool inverted = (a.picked || armed) && live;
  if (inverted) {
    c.roundFill(b, R_BTN);
  } else {
    c.roundFrame(b, R_BTN, W_HAIR);
  }
  if (!live) c.hatch(b.inset(W_HAIR + 2), 8);
  Box in = b.inset(PAD, 0);
  if (refused) glyphIn(c, ag::warn20, in.cutRight(20), !inverted);
  if (live && holdMs) {
    // The hold mark at the right, mid-height (a row is too low for the corner).
    const Box hb = in.cutRight(20 + 4);
    if (hint) c.roundFill(hb.centred(28, 28), R_CHIP, !inverted);
    c.glyph(holdMs > 1000 ? ag::hold_long20 : ag::hold20, hb.right() - 20, hb.y + (hb.h - 20) / 2,
            hint ? inverted : !inverted);
  }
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

// The Now leaf's acts (the first pass's buttons, until R6).
void drawActs(Canvas& c, const FocusLayout& l, const FocusView& v) {
  const bool live = !v.lost;
  for (int i = 0; i < v.actCount && i < FOCUS_ACTS; ++i) {
    const Box& b = l.acts[i];
    if (b.empty()) continue;
    const FocusActView& a = v.acts[i];
    const bool refused = v.refused == i;
    const bool armed = v.armed == i && live && !a.off;
    const ag::Glyph* g = nullptr;
    ButtonStyle style = ButtonStyle::Quiet;
    switch (a.act) {
      case FocusAct::Reply:
        drawRow(c, b, a, live && !a.off, refused, armed, focusActHoldMs(v, i), v.holdHint == i);
        if (v.selected == i) ring(c, b, armed);
        continue;
      case FocusAct::Unqueue:
        // The cross at the queued card's right, behind a hairline.
        if (armed) c.roundFill(b.inset(4), R_CHIP);
        c.fill(Box{b.x, b.y + PAD, W_HAIR, b.h - 2 * PAD});
        glyphIn(c, refused ? ag::cross44 : ag::cross20, b, !armed);
        if (v.selected == i) ring(c, b, armed);
        continue;
      case FocusAct::Keys:
        g = &ag::keyboard36;
        break;
      case FocusAct::Rerun:
        g = &ag::rerun36;
        break;
      case FocusAct::Stop:
        g = &ag::stop36;
        break;
      case FocusAct::Bell:
        // Armed: the filled bell in the heavier frame, and its word says so.
        g = v.ntf ? &ag::bell_on36 : &ag::bell36;
        if (v.ntf) style = ButtonStyle::Outline;
        break;
      case FocusAct::Snooze:
        if (v.snoozed) style = ButtonStyle::Outline;
        g = &ag::snooze36;
        break;
      case FocusAct::OnPc:
        g = &ag::monitor36;
        break;
      default:
        continue;  // the message card is drawn with its card; the rest are the Request page's
    }
    if (!live || a.off) style = ButtonStyle::Off;
    if (a.label[0] && b.h >= 36 + lineH(Font::Tiny) + 12) {
      // The bar: each mark with its word under it (the user test could not guess them).
      drawButton(c, b, style, nullptr, armed);
      const bool ink = !armed;
      glyphIn(c, *g, Box{b.x, b.y + 6, b.w, 36}, ink);
      char word[24];
      const size_t n = fitText(c, Font::Tiny, a.label, strlen(a.label), b.w - 8, Cut::End, word, sizeof(word));
      const int w = c.textWidth(Font::Tiny, word, n);
      c.text(Font::Tiny, b.x + (b.w - w) / 2, b.bottom() - 6 - lineH(Font::Tiny), word, n, ink);
    } else {
      drawButton(c, b, style, g, armed);
    }
    // A refusal keeps the button's glyph (a cross would read as Deny): its warning and a dashed
    // frame. A hold button carries the hold mark (audit P1-8, P1-9).
    if (refused && style != ButtonStyle::Off) {
      drawRefusedMark(c, b, armed);
    } else {
      drawHoldMark(c, b, style, armed, focusActHoldMs(v, i), v.holdHint == i);
    }
    if (v.selected == i && live) ring(c, b, armed);
  }
}

void drawJob(Canvas& c, const Box& box, const FocusView& v) {
  Box f = box;
  char fig[10];
  if (v.jobRunning) {
    if (v.jobFill >= 0) {
      const int w = f.w * 2 / 3;
      drawBar(c, Box{f.x, f.y + (f.h - BAR_BOX_H) / 2, w, BAR_BOX_H}, BarSpec{v.jobFill, -1, -1});
      f.cutLeft(w + PAD);
    }
    formatDuration(fig, sizeof(fig), v.jobS);
    drawChip(c, f, &ag::clock20, fig, Font::Label);
    return;
  }
  if (v.exitCode != NO_EXIT) {
    snprintf(fig, sizeof(fig), "%u", static_cast<unsigned>(v.exitCode));
    const int w = drawChip(c, f, v.exitCode == 0 ? &ag::check20 : &ag::cross20, fig, Font::LabelBold);
    f.cutLeft(w + 16);
  }
  if (v.jobS > 0) {
    formatDuration(fig, sizeof(fig), v.jobS);
    drawChip(c, f, &ag::clock20, fig, Font::Label);
  }
}

void drawNow(Canvas& c, const FocusLayout& l, const FocusView& v) {
  // The state: its glyph, the age, the context bar and its figure.
  Box s = l.state;
  const ag::Glyph& g = lookGlyph<52>(v.look);
  glyphIn(c, g, s.cutLeft(g.size));
  s.cutLeft(PAD);
  const int cw = drawCtxBar(c, s, v.ctx, 120);
  if (cw) s.cutRight(cw + PAD);
  textMid(c, Font::Title, s, v.age);
  // The meta line, and a rule under it.
  MetaLine meta;
  meta.model = v.model;
  meta.pm = v.pm;
  meta.branch = v.branch;
  meta.pr = v.pr;
  meta.prs = v.prs;
  drawMetaLine(c, Box{l.meta.x, l.meta.y, l.meta.w, l.meta.h - W_HAIR}, meta);
  c.fill(Box{l.meta.x, l.meta.bottom() - W_HAIR, l.meta.w, W_HAIR});
  if (!l.ribbon.empty()) {
    drawRibbon(c, Box{l.ribbon.x, l.ribbon.y + (l.ribbon.h - RIBBON_H) / 2, l.ribbon.w, RIBBON_H}, v.ribbon,
               v.ribbonCount);
  }
  if (!l.summary.empty()) drawWrapped(c, Font::Body, l.summary, v.summary, FOCUS_SUMMARY_LINES);
  if (!l.status.empty()) {
    drawCard(c, l.status, CardStyle::Plain);
    Box row = l.status.inset(PAD, 0);
    if (v.onPc) {
      // The request is the PC's now: the monitor, the struck hourglass when its window ran out.
      glyphIn(c, ag::monitor36, row.cutLeft(36));
      row.cutLeft(GAP);
      if (v.pcWhy == AL_CLEAR_WHY_EXPIRED) {
        const Box g = row.cutLeft(20);
        glyphIn(c, ag::hourglass20, g);
        drawSmallCross(c, g.right() - 4, g.y + (g.h - 20) / 2 - 2);
        row.cutLeft(2 * GAP);
      }
      textMid(c, Font::BodyBold, row, v.pcWord);
    } else {
      glyphIn(c, ag::error36, Box{row.x, row.y, 36, v.summary[0] ? 36 + 2 * PAD : row.h});
      row.cutLeft(36 + GAP);
      if (v.summary[0]) drawWrapped(c, Font::Label, row.inset(0, PAD), v.summary, 2);
    }
  }
  if (!l.queued.empty()) {
    drawCard(c, l.queued, CardStyle::Plain);
    Box q = l.queued.inset(PAD, 0);
    glyphIn(c, ag::queue36, q.cutLeft(36));
    q.cutLeft(GAP);
    q.cutRight(TOUCH_MIN - PAD + GAP);
    textMid(c, Font::Label, q, v.qd);
  }
  if (!l.figures.empty()) drawTurnChips(c, l.figures, v.turn, Font::Label);
  if (!l.job.empty()) drawJob(c, l.job, v);
  if (!l.card.empty()) {
    drawCard(c, l.card, CardStyle::Plain);
    glyphIn(c, ag::bubble28,
            Box{l.card.x + PAD, l.card.y + PAD, 28, l.cardLines ? lineH(Font::Body) : l.card.h - 2 * PAD});
    if (!v.cardInert) {
      glyphIn(c, ag::next24, Box{l.card.right() - PAD - 24, l.card.y, 24, l.card.h});
      drawWrapped(c, Font::Body, l.cardText, v.preview, l.cardLines);
    }
    for (int i = 0; i < v.actCount; ++i) {
      if (v.acts[i].act == FocusAct::Message && v.selected == i) ring(c, l.card, false);
    }
    if (v.lost) c.hatch(l.card.inset(W_HAIR + 2), 8);
  }
  if (!l.ask.empty()) drawWrapped(c, Font::Body, l.ask, v.ask, FOCUS_ASK_LINES);
  if (v.refused >= 0) drawNoticeRow(c, l.reason, v.reason, nullptr, false);
  drawActs(c, l, v);
}

// A bracket on the right edge of a cell: an opening one (fork) has its ticks to the right, a
// closing one (merge) to the left.
void bracket(Canvas& c, const int x, const int top, const int bottom, const bool opening) {
  c.fill(Box{x, top, W_HAIR, bottom - top});
  const int tx = opening ? x : x - 4;
  c.fill(Box{tx, top, 6, W_HAIR});
  c.fill(Box{tx, bottom - W_HAIR, 6, W_HAIR});
}

void drawTrailCell(Canvas& c, const Box& cell, const FocusView& v, const uint16_t node) {
  const TrailMark m = trailMark(node);
  const int cx = cell.x + FOCUS_CELL / 2;
  const int cy = cell.y + 20;
  const int r = 18;  // the 36 px ring
  c.glyph(*m.glyph, cx - m.glyph->size / 2, cy - m.glyph->size / 2);
  if (m.dotted) {
    drawDottedRing(c, cx, cy, r);
  } else if (m.ring) {
    c.roundFrame(Box{cx - r, cy - r, 2 * r, 2 * r}, r, W_HAIR);
  }
  if (m.lane) {
    char fig[4];
    snprintf(fig, sizeof(fig), "%u", static_cast<unsigned>(m.lane));
    const int w = c.textWidth(Font::Tiny, fig, strlen(fig));
    c.text(Font::Tiny, cx - w / 2, cell.bottom() - lineH(Font::Tiny), fig, strlen(fig));
  }
  // At a fork, the sub-agent's kind at the cell's foot, left of its number.
  if (m.open && m.lane < FOCUS_LANES) {
    if (const ag::Glyph* k = laneKindGlyph(v.la[m.lane])) c.glyph(*k, cell.x + 2, cell.bottom() - k->size);
  }
  if (m.open) bracket(c, cell.right() - 8, cy - r, cy + r, true);
  if (m.close) bracket(c, cell.right() - 2, cy - r, cy + r, false);
  if (m.cross) drawSmallCross(c, cx + 8, cy - r - 2 < cell.y ? cell.y : cy - r - 2);
}

void drawTrail(Canvas& c, const FocusLayout& l, const FocusView& v) {
  // The header: the state, the calls in the turn, how many earlier ones were left out.
  Box h = l.trailHead;
  const ag::Glyph& g = lookGlyph<28>(v.look);
  glyphIn(c, g, h.cutLeft(g.size));
  h.cutLeft(PAD);
  const uint32_t calls = v.calls ? v.calls : (v.graphIn ? v.drop + v.nodeCount : 0);
  char fig[24];
  if (calls) {
    formatCount(fig, sizeof(fig), calls);
    const int w = textMid(c, Font::Title, h, fig);
    h.cutLeft(w + 2 * PAD);
  }
  if (v.drop) {
    char n[10];
    formatCount(n, sizeof(n), v.drop);
    snprintf(fig, sizeof(fig), "+%s %s", n, v.earlier ? v.earlier : "");
    textMid(c, Font::Label, h, fig);
  }
  c.fill(Box{l.trailHead.x, l.trailHead.bottom() - W_HAIR, l.trailHead.w, W_HAIR});

  if (!v.graphIn || v.nodeCount == 0) {
    // Not in yet: the hourglass; an empty turn: the trail's own mark.
    glyphIn(c, v.graphIn ? ag::trail36 : ag::hourglass36, l.grid);
    return;
  }
  for (int i = 0; i < v.nodeCount; ++i) {
    const Box cell = trailCell(l, i);
    if (cell.empty()) break;
    drawTrailCell(c, cell, v, v.nodes[i]);
  }

  // A tapped call: a ring round it, and in the footer its kind, how it went, its sub-agent and the PC,
  // where its detail is (the reader holds only the graph).
  if (v.trailSel >= 0 && v.trailSel < v.nodeCount) {
    const Box cell = trailCell(l, v.trailSel);
    if (!cell.empty()) c.roundFrame(cell.inset(2), R_CHIP, W_RULE);
    const uint16_t node = v.nodes[v.trailSel];
    Box f = l.trailFoot;
    c.fill(Box{f.x, f.y, f.w, W_HAIR});
    f.cutTop(W_HAIR);
    const uint8_t k = agentlink::graphKind(node);
    glyphIn(c, kindGlyph<28>(k < KIND_COUNT ? k : static_cast<uint8_t>(KIND_OTHER)), f.cutLeft(28));
    f.cutLeft(PAD);
    const uint8_t state = agentlink::graphState(node);
    glyphIn(c, state == 0 ? ag::work28 : (state == 2 ? ag::error28 : ag::check20), f.cutLeft(28));
    f.cutLeft(PAD);
    if (const uint8_t lane = agentlink::graphLane(node)) {
      if (const ag::Glyph* lk = lane < FOCUS_LANES ? laneKindGlyph(v.la[lane]) : nullptr) {
        glyphIn(c, *lk, f.cutLeft(lk->size));
        f.cutLeft(4);
      }
      snprintf(fig, sizeof(fig), "%u", static_cast<unsigned>(lane));
      const int w = textMid(c, Font::Label, f, fig);
      f.cutLeft(w + PAD);
    }
    glyphIn(c, ag::monitor28, f.cutRight(28));
    return;
  }
  // The footer: the calls by kind, most frequent first.
  uint8_t count[KIND_COUNT] = {};
  for (int i = 0; i < v.nodeCount; ++i) {
    const uint8_t k = agentlink::graphKind(v.nodes[i]);
    ++count[k < KIND_COUNT ? k : static_cast<uint8_t>(KIND_OTHER)];
  }
  Box f = l.trailFoot;
  c.fill(Box{f.x, f.y, f.w, W_HAIR});
  f.cutTop(W_HAIR);
  bool used[KIND_COUNT] = {};
  for (int shown = 0; shown < KIND_COUNT; ++shown) {
    int best = -1;
    for (int k = 0; k < KIND_COUNT; ++k) {
      if (!used[k] && count[k] && (best < 0 || count[k] > count[best])) best = k;
    }
    if (best < 0) break;
    used[best] = true;
    snprintf(fig, sizeof(fig), "%u", static_cast<unsigned>(count[best]));
    const ag::Glyph& kg = kindGlyph<20>(static_cast<uint8_t>(best));
    const int w = chipWidth(c, &kg, fig, Font::Label);
    if (w > f.w) break;
    drawChip(c, f.cutLeft(w), &kg, fig, Font::Label);
    f.cutLeft(PAD + 4);
  }
}

}  // namespace

void fitFocusRule(const Canvas& c, const FocusLayout& l, FocusView& v) {
  v.ruleLocked = false;
  for (int k = 0; k < l.sheet.count; ++k) {
    const int i = l.sheetAct[k];
    if (i < 0 || v.acts[i].act != FocusAct::Always) continue;
    const Box box = focusRuleBox(l.sheet.rows[k]);
    LineSpan spans[FOCUS_RULE_LINES + 1];
    const WrapResult r = wrapRule(c, box, v.rule, spans);
    v.ruleLocked = !v.rule[0] || r.truncated || static_cast<int>(r.count) > FOCUS_RULE_LINES;
    // A line wider than the box (one long word broken nowhere) does not fit either.
    for (size_t n = 0; !v.ruleLocked && n < r.count; ++n) {
      v.ruleLocked = spans[n].indent + c.textWidth(Font::Fine, v.rule + spans[n].off, spans[n].len) > box.w;
    }
    if (v.ruleLocked) v.acts[i].off = true;
  }
}

void drawFocus(Canvas& c, const FocusLayout& l, const FocusView& v) {
  drawShell(c, l, v);
  if (v.handed) {
    // Open on PC went through: the PC with its check, and where to answer now on the notice line.
    glyphIn(c, ag::monitor_ok48, l.block);
    v2::drawNotice(c, l.notice, nullptr, v.pcWord);
    return;
  }
  if (v.leaf == FocusLeaf::Request && v.hasRequest) {
    drawRequest(c, l, v);
  } else if (!l.grid.empty() || !l.trailHead.empty()) {
    drawTrail(c, l, v);
  } else {
    drawNow(c, l, v);
  }
}

FocusHit hitFocus(const FocusLayout& l, const FocusView& v, const int x, const int y, int* index) {
  const bool request = v.leaf == FocusLeaf::Request && v.hasRequest;
  if (request && v.sheet && l.sheet.count > 0 && !v.lost) {
    // The sheet: its rows, and anywhere off it closes it (back too) and does nothing else.
    for (int k = 0; k < l.sheet.count; ++k) {
      const int i = l.sheetAct[k];
      if (i < 0 || !l.acts[i].contains(x, y)) continue;
      if (v.acts[i].off) return FocusHit::None;  // a locked rule
      if (index) *index = i;
      return FocusHit::Act;
    }
    return l.sheet.sheet.contains(x, y) ? FocusHit::None : FocusHit::Close;
  }
  if (l.head.back.contains(x, y)) return FocusHit::Back;
  if (v.lost) return FocusHit::None;
  if (l.head.dots.contains(x, y) && l.pageCount > 1) return FocusHit::Dots;
  if (l.pill.contains(x, y)) return FocusHit::Pill;
  if (l.qpill.contains(x, y)) return FocusHit::QuestionPill;
  for (int i = 0; i < v.actCount && i < FOCUS_ACTS; ++i) {
    if (l.acts[i].contains(x, y)) {
      if (v.acts[i].off) return FocusHit::None;  // does nothing
      if (index) *index = i;
      return FocusHit::Act;
    }
  }
  if (request && v.content != FocusContent::None && l.content.contains(x, y)) return FocusHit::Content;
  if (!request && l.leaf.contains(x, y)) return FocusHit::Leaf;
  return FocusHit::None;
}

uint32_t focusBoardHash(const FocusLayout& l, const FocusView& v) {
  agentlink::Fnv h;
  const auto box = [&h](const Box& b) {
    h.add(static_cast<uint32_t>(b.x) | static_cast<uint32_t>(b.y) << 16);
    h.add(static_cast<uint32_t>(b.w) | static_cast<uint32_t>(b.h) << 16);
  };
  h.byte(static_cast<uint8_t>(v.leaf));
  h.byte(static_cast<uint8_t>((v.lost ? 1 : 0) | (v.sheet ? 2 : 0) | (v.handed ? 4 : 0)));
  h.add(v.rid);
  h.byte(v.qIndex);
  h.byte(l.pageCount);
  for (int i = 0; i < l.pageCount; ++i) h.byte(static_cast<uint8_t>(l.pageLeaf[i]));
  box(l.head.dots);
  box(l.pill);
  box(l.qpill);
  box(l.content);
  h.byte(static_cast<uint8_t>(v.content));
  h.byte(v.actCount);
  for (int i = 0; i < v.actCount && i < FOCUS_ACTS; ++i) {
    const FocusActView& a = v.acts[i];
    box(l.acts[i]);
    h.byte(static_cast<uint8_t>(a.act));
    h.byte(a.a);
    h.byte(a.b);
    h.byte(a.off ? 1 : 0);
    h.add(static_cast<uint32_t>(a.holdMs));
    h.add(a.label);
  }
  return h.value();
}

uint32_t urgentHash(const FocusView& v) {
  agentlink::Fnv h;
  h.byte(static_cast<uint8_t>(v.leaf));
  h.byte(static_cast<uint8_t>((v.paged ? 1 : 0) | (v.hasRequest ? 2 : 0) | (v.asks ? 4 : 0) | (v.lost ? 8 : 0) |
                              (v.trail ? 16 : 0) | (v.sheet ? 32 : 0)));
  h.add(v.rid);
  h.byte(v.waitCount);
  const bool request = v.leaf == FocusLeaf::Request && v.hasRequest;
  const bool now = !request && v.leaf != FocusLeaf::Trail;
  // The Now leaf's state matters when it turns to something that needs a look. The Trail never
  // repaints by itself.
  const bool notable =
      v.look == Look::NeedsYou || v.look == Look::Asks || v.look == Look::Done || v.look == Look::Failed;
  h.byte(now && notable ? static_cast<uint8_t>(v.look) : 0xFF);
  // The request's content and the last message's card each show on one leaf only: a change to the
  // other leaf's content repaints nothing.
  if (request) {
    h.byte(static_cast<uint8_t>(v.variant));
    h.byte(static_cast<uint8_t>(v.content));
    h.byte(v.loading ? 1 : 0);
    h.byte(v.qIndex);
    h.add(v.title);
    h.add(v.question);
    h.add(v.excerpt.textHash);
    // The time left steps down on its own while the request is open.
    h.add(countdownStep(v.leftS));
    // The answers and their picks (the Now leaf's buttons follow its state, which is hashed above).
    for (int i = 0; i < v.actCount && i < FOCUS_ACTS; ++i) {
      const FocusActView& a = v.acts[i];
      h.byte(static_cast<uint8_t>(a.act));
      h.byte(a.picked ? 1 : 0);
      h.add(a.label);
    }
  }
  // A command's result: an armed hold, a refusal and its reason.
  h.byte(static_cast<uint8_t>(v.armed));
  h.byte(static_cast<uint8_t>(v.refused));
  h.add(v.reason);
  h.byte(v.handed ? 1 : 0);
  if (now) {
    h.byte(v.cardInert ? 1 : 0);
    h.add(v.lm);
    // The PC card and the failed card: something the owner must see.
    h.byte(static_cast<uint8_t>((v.onPc ? 1 : 0) | (v.failedTurn ? 2 : 0) | (v.pcWhy << 2)));
    if (v.failedTurn) h.add(v.summary);
  }
  return h.value();
}

uint32_t allHash(const FocusView& v) {
  agentlink::Fnv h;
  h.add(urgentHash(v));
  h.byte(static_cast<uint8_t>(v.look));
  h.byte(static_cast<uint8_t>(v.battery));
  h.byte(static_cast<uint8_t>(v.selected));
  h.byte(static_cast<uint8_t>(v.sheetRow));
  h.byte(static_cast<uint8_t>(v.holdHint));
  h.byte(static_cast<uint8_t>(v.ruleScope | (v.ruleWide ? 0x80 : 0)));
  h.byte(v.waitIndex);
  h.add(countdownStep(v.leftS));
  h.add(v.name);
  h.add(v.age);
  h.add(v.summary);
  h.add(v.preview);
  h.add(v.note);
  h.add(v.project);
  h.add(v.branch);
  h.add(v.rule);
  h.add(v.addN);
  h.add(v.delN);
  for (int i = 0; i < v.actCount && i < FOCUS_ACTS; ++i) {
    const FocusActView& a = v.acts[i];
    h.byte(static_cast<uint8_t>(static_cast<uint8_t>(a.act) | (a.off ? 0x80 : 0)));
    h.byte(a.a);
    h.byte(a.picked ? 1 : 0);
    h.add(a.label);
  }
  // The Now leaf.
  h.byte(static_cast<uint8_t>((v.working ? 1 : 0) | (v.ntf ? 2 : 0) | (v.jobRunning ? 4 : 0) | (v.job ? 8 : 0) |
                              (v.snoozed ? 16 : 0)));
  h.byte(static_cast<uint8_t>(v.trailSel));
  h.byte(v.ctx);
  h.byte(v.pm);
  h.byte(v.prs);
  h.add(v.pr);
  h.add(v.model);
  h.byte(v.ribbonCount);
  for (int i = 0; i < v.ribbonCount && i < FOCUS_RIBBON; ++i) {
    const RibbonCall& r = v.ribbon[i];
    h.byte(static_cast<uint8_t>(r.kind | (r.sub ? 0x10 : 0) | (r.failed ? 0x20 : 0) | (r.running ? 0x40 : 0)));
  }
  h.byte(v.turn.has);
  h.byte(v.turn.tp ? 1 : 0);
  h.add(static_cast<uint32_t>(v.turn.fc));
  h.add(v.turn.la);
  h.add(v.turn.lr);
  h.add(v.turn.dur);
  h.byte(v.exitCode);
  h.add(static_cast<uint32_t>(v.jobFill));
  h.add(v.jobS);
  h.add(v.qd);
  h.add(v.ask);
  // The Trail leaf.
  h.byte(v.graphIn ? 1 : 0);
  h.byte(v.nodeCount);
  h.add(static_cast<uint32_t>(v.calls));
  h.add(v.drop);
  for (int i = 0; i < v.nodeCount && i < FOCUS_NODES; ++i) h.add(static_cast<uint32_t>(v.nodes[i]));
  h.add(v.la, sizeof(v.la));
  return h.value();
}

}  // namespace agentui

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
  // The start of a longer message: the dog-ear says there is more (a tap reads it all in Review).
  out.previewCut = out.preview[0] != '\0' && s.ll > strlen(out.preview);
  if (out.previewCut) {
    // It ends on its last whole word, not in the middle of one.
    char* space = strrchr(out.preview, ' ');
    if (space && space - out.preview > static_cast<ptrdiff_t>(strlen(out.preview) / 2)) *space = '\0';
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

// ---- The Now page's acts

bool focusSheetAct(const FocusAct act) {
  switch (act) {
    case FocusAct::Always:
    case FocusAct::OnPc:
    case FocusAct::Review:
    case FocusAct::Dismiss:
    case FocusAct::Bell:
    case FocusAct::Snooze:
    case FocusAct::Rerun:
      return true;
    default:
      return false;
  }
}

void focusNowActs(FocusView& v, const FocusNowCaps& caps) {
  v.actCount = 0;
  const auto add = [&v](const FocusAct act, const uint8_t a = 0, const char* label = "") {
    if (v.actCount >= FOCUS_ACTS) return;
    FocusActView& out = v.acts[v.actCount++];
    out = FocusActView{};
    out.act = act;
    out.a = a;
    copy(out.label, sizeof(out.label), label);
  };
  if (v.lm && !v.cardInert) add(FocusAct::Message);
  if (v.qd[0]) add(FocusAct::Unqueue);
  // The suggested replies come with a finished turn; typing them needs a daemon that types.
  for (uint8_t i = 0; !v.working && caps.types && i < v.rpCount; ++i) add(FocusAct::Reply, i, v.rp[i]);
  if (caps.canType) add(FocusAct::Keys);
  if (v.working && caps.types) add(FocusAct::Stop);
  add(FocusAct::OnPc);
  if (v.working) add(FocusAct::Bell);
  add(FocusAct::Snooze);
  if (v.job && !v.working) add(FocusAct::Rerun);
  add(FocusAct::More);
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
      c.arg = v.snoozed ? 0 : FOCUS_SNOOZE_MIN;  // again: the snooze ends
      break;
    default:
      break;  // the Request leaf's answers: the activity's board
  }
  return c;
}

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

// ---- The map's marks

TrailMark trailMark(const uint16_t node) {
  TrailMark m;
  const uint8_t k = agentlink::graphKind(node);
  const uint8_t kind = k < KIND_COUNT ? k : static_cast<uint8_t>(KIND_OTHER);
  const uint8_t state = agentlink::graphState(node);
  m.lane = agentlink::graphLane(node);
  m.glyph = &kindGlyph<24>(kind);
  m.sub = m.lane != 0;
  m.running = state == 0;
  m.failed = state == 2;
  m.open = agentlink::graphFork(node);
  m.close = agentlink::graphMerge(node);
  return m;
}

const ag::Glyph* laneKindGlyph(const uint8_t laneKind) {
  switch (laneKind) {
    case 1:
      return &ag::search24;  // explore
    case 2:
    case 3:
      return &ag::agent24;  // task, general purpose
    case 4:
      return &ag::eye24;  // code review
    case 5:
      return &ag::web24;  // research
    case 6:
      return &ag::plan24;  // plan
    default:
      return nullptr;
  }
}

// ---- Layout

namespace {

// Where an act goes: a cell of the bar, a row of the sheet, a row of the content block.
enum class Place : uint8_t { None, Left, More, Right, Sheet, Row };

// Deny takes the left cell; Dismiss takes it when there is no Deny, else it is a row of the sheet. On
// the Now page Type is the left cell and Stop the right (a hold is always on the right).
Place placeOf(const FocusView& v, const FocusActView& a, const bool deny) {
  switch (a.act) {
    case FocusAct::Deny:
    case FocusAct::Keys:
      return Place::Left;
    case FocusAct::Dismiss:
      return deny ? Place::Sheet : Place::Left;
    case FocusAct::Allow:
    case FocusAct::Send:
    case FocusAct::Stop:
      return Place::Right;
    case FocusAct::More:
      return Place::More;
    case FocusAct::Option:
    case FocusAct::Reply:
      return Place::Row;
    case FocusAct::Toggle:
      return a.a == v.qIndex && !focusSummary(v) ? Place::Row : Place::None;
    default:
      return focusSheetAct(a.act) ? Place::Sheet : Place::None;
  }
}

// The sheet's rows in their order: Always allow, Answer on the PC, Read it all, Dismiss; on the Now
// page Open on the PC, Notify when done, Snooze, Run again.
int sheetOrder(const FocusAct act) {
  switch (act) {
    case FocusAct::Always:
      return 0;
    case FocusAct::OnPc:
      return 1;
    case FocusAct::Review:
      return 2;
    case FocusAct::Dismiss:
      return 3;
    case FocusAct::Bell:
      return 4;
    case FocusAct::Snooze:
      return 5;
    default:
      return 6;
  }
}

// The bar's slots and the sheet's rows, the same on both pages; the acts that are rows of the content
// block into `rowActs`, in their order. The first act of a slot takes it; the sheet's rows keep their
// order whatever order the acts come in. Returns the sheet's rows.
int layoutFoot(const Box& area, const FocusView& v, FocusLayout& out, int* rowActs, int& rowCount) {
  bool deny = false;
  for (int i = 0; i < v.actCount && i < FOCUS_ACTS; ++i) deny = deny || v.acts[i].act == FocusAct::Deny;
  int sheetActs[v2::SHEET_ROWS];
  bool tall[v2::SHEET_ROWS] = {};
  int rows = 0;
  for (int order = 0; order < FOCUS_SHEET_ORDER; ++order) {
    for (int i = 0; i < v.actCount && i < FOCUS_ACTS && rows < v2::SHEET_ROWS; ++i) {
      if (placeOf(v, v.acts[i], deny) != Place::Sheet || sheetOrder(v.acts[i].act) != order) continue;
      tall[rows] = v.acts[i].act == FocusAct::Always;
      sheetActs[rows++] = i;
    }
  }
  v2::layoutSheet(area, rows, tall, out.sheet);
  for (int k = 0; k < rows; ++k) out.sheetAct[k] = static_cast<int8_t>(sheetActs[k]);
  rowCount = 0;
  for (int i = 0; i < v.actCount && i < FOCUS_ACTS; ++i) {
    const Place p = placeOf(v, v.acts[i], deny);
    if (p == Place::Row) rowActs[rowCount++] = i;
    const int slot = p == Place::Left ? 0 : (p == Place::More ? 1 : (p == Place::Right ? 2 : -1));
    // More only when the sheet has a row.
    if (slot >= 0 && out.barAct[slot] < 0 && (p != Place::More || rows > 0)) out.barAct[slot] = static_cast<int8_t>(i);
  }
  return rows;
}

// The sheet open covers the bar and holds the page under it: only its rows can be pressed. Else the
// bar's cells take their acts.
void placeFoot(const FocusView& v, const int rows, FocusLayout& out) {
  if (v.sheet && rows > 0) {
    for (int i = 0; i < FOCUS_ACTS; ++i) out.acts[i] = Box{};
    for (int k = 0; k < rows; ++k) out.acts[out.sheetAct[k]] = out.sheet.rows[k];
    return;
  }
  for (int s = 0; s < v2::BAR_SLOTS; ++s) {
    if (out.barAct[s] >= 0) out.acts[out.barAct[s]] = out.bar.slots[s];
  }
}

void layoutRequest(const Box& area, const FocusView& v, FocusLayout& out) {
  int optionActs[FOCUS_ACTS];
  int options = 0;
  const int rows = layoutFoot(area, v, out, optionActs, options);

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
  placeFoot(v, rows, out);
}

// The Now page's zones (REFINE.md 6.6): the state block under the head and the content block down to
// the notice line, the same for every state. In the block: a job's row at the top; the queued row at
// the foot, the reply rows over it; the text in whole lines of Read in what is left.
void layoutNow(const Box& area, const FocusView& v, FocusLayout& out) {
  int replies[FOCUS_ACTS];
  int nr = 0;
  const int rows = layoutFoot(area, v, out, replies, nr);
  int message = -1;
  int unqueue = -1;
  for (int i = 0; i < v.actCount && i < FOCUS_ACTS; ++i) {
    if (v.acts[i].act == FocusAct::Message) message = i;
    if (v.acts[i].act == FocusAct::Unqueue) unqueue = i;
  }
  const Box col = v2::column(area);
  out.state = Box{col.x, out.head.head.bottom() + v2::UNIT, col.w, v2::ROW_H};
  const int top = out.state.bottom() + v2::UNIT;
  out.block = Box{col.x, top, col.w, out.notice.y - v2::UNIT - top};
  Box b = out.block;
  if (v.job) {
    out.job = b.cutTop(v2::ROW1_H);
    b.cutTop(v2::GAP_ZONE);
  }
  if (v.qd[0]) {
    out.queued = b.cutBottom(v2::ROW1_H);
    b.cutBottom(v2::GAP_ZONE);
    if (unqueue >= 0) {
      out.acts[unqueue] = Box{out.queued.right() - v2::TOUCH_MIN, out.queued.y, v2::TOUCH_MIN, v2::ROW1_H};
    }
  }
  for (int k = nr - 1; k >= 0; --k) {
    out.acts[replies[k]] = b.cutBottom(FOCUS_OPTION_H);
    b.cutBottom(k > 0 ? v2::GAP : v2::GAP_ZONE);
  }
  out.lineH = v2::PITCH_READ;
  out.boxLines = b.h > 0 ? b.h / out.lineH : 0;
  out.content = Box{b.x, b.y, b.w, out.boxLines * out.lineH};
  out.text = out.content;
  // A tap on the text opens the message in Review; the error of a failed turn is not the message.
  if (message >= 0 && !v.failedTurn) out.acts[message] = out.content;
  placeFoot(v, rows, out);
}

// Details (6.7): four lines of tags under the head, a rule, the map, the foot line at the bottom.
void layoutTrail(const Box& area, FocusLayout& out) {
  const Box col = v2::column(area);
  const int top = out.head.head.bottom() + v2::UNIT;
  for (int k = 0; k < FOCUS_TAG_LINES; ++k) out.tagLines[k] = Box{col.x, top + k * v2::FOOT_H, col.w, v2::FOOT_H};
  const int ruleY = out.tagLines[FOCUS_TAG_LINES - 1].bottom() + v2::UNIT;
  out.rule = v2::ruleAt(area, ruleY);
  out.trailFoot = Box{col.x, area.bottom() - v2::FOOT_H, col.w, v2::FOOT_H};
  const int mapY = ruleY + v2::GAP_ZONE;
  const int fit = (out.trailFoot.y - v2::GAP_ZONE - mapY) / FOCUS_CELL_H;
  const int need = (FOCUS_NODES + FOCUS_TRAIL_COLS - 1) / FOCUS_TRAIL_COLS;
  const int cols = col.w / FOCUS_CELL_W < FOCUS_TRAIL_COLS ? col.w / FOCUS_CELL_W : FOCUS_TRAIL_COLS;
  out.grid = Box{col.x, mapY, cols * FOCUS_CELL_W, (fit < need ? fit : need) * FOCUS_CELL_H};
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
  const bool expired = shown == FocusLeaf::Now && v.onPc && v.pcWhy == AL_CLEAR_WHY_EXPIRED;
  v2::HeadSpec head;
  head.glyph = false;
  head.timer = request || expired;
  head.pages = out.pageCount;
  v2::HeadLayout hl;
  v2::layoutHead(area, head, hl);
  out.head = FocusHead{hl.head, hl.back, hl.timer, hl.dots};
  out.leaf = Box{area.x, out.head.head.bottom(), area.w, area.bottom() - out.head.head.bottom()};

  // The Request page's zones, the same for every request (REFINE.md 6.5); the notice line and the bar
  // are the Now page's too.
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
    layoutTrail(area, out);
  } else {
    layoutNow(area, v, out);
  }
}

Box trailCell(const FocusLayout& l, const int i) {
  const int cols = l.grid.w / FOCUS_CELL_W;
  if (i < 0 || i >= FOCUS_NODES || cols <= 0) return Box{};
  const int row = i / cols;
  const int col = i % cols;
  if ((row + 1) * FOCUS_CELL_H > l.grid.h) return Box{};
  return Box{l.grid.x + col * FOCUS_CELL_W, l.grid.y + row * FOCUS_CELL_H, FOCUS_CELL_W, FOCUS_CELL_H};
}

Box trailGlyphBox(const Box& cell, const bool sub) {
  // The agent's line runs through the upper glyph; a sub-agent's call hangs under it. The 16 px state
  // mark takes the cell's right.
  return Box{cell.x + v2::GAP / 2, cell.y + (sub ? v2::GLYPH_M : v2::GAP - 2), v2::GLYPH_S, v2::GLYPH_S};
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

// The option rows in the content block: a request's options and picks, the Now page's replies.
void drawOptions(Canvas& c, const FocusLayout& l, const FocusView& v) {
  for (int i = 0; i < v.actCount && i < FOCUS_ACTS; ++i) {
    const FocusActView& a = v.acts[i];
    const bool row = a.act == FocusAct::Option || a.act == FocusAct::Toggle || a.act == FocusAct::Reply;
    if (!row || l.acts[i].empty()) continue;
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

// The bar: the answers' 48 px glyphs; Type and Stop with their whole word beside the glyph.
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
      case FocusAct::Keys:
        cell.glyph = &ag::keyboard32;
        cell.word = a.label;
        break;
      case FocusAct::Stop:
        cell.glyph = &ag::stop32;
        cell.word = a.label;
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
    r.check = &ag::check24;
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
      case FocusAct::Bell:
        r.glyph = &ag::bell32;
        r.on = v.ntf;
        break;
      case FocusAct::Snooze:
        r.glyph = &ag::snooze32;
        r.on = v.snoozed;
        break;
      case FocusAct::Rerun:
        r.glyph = &ag::rerun32;
        r.hold = holdMark(focusActHoldMs(v, i));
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

// The foot of the Request and the Now page: the sheet over the bar and the notice line while it is
// open; else the notice line and the bar (none while the link is down: nothing acts, nothing is
// offered).
void drawFoot(Canvas& c, const FocusLayout& l, const FocusView& v) {
  if (v.sheet && l.sheet.count > 0 && !v.lost) {
    drawSheetPart(c, l, v);
    return;
  }
  drawNoticeLine(c, l, v);
  if (!v.lost) drawBarCells(c, l, v);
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
  drawFoot(c, l, v);
}

// ---- The Now page

// Read over the whole lines of `box` on PITCH_READ, never cut; true when the text goes on past them.
bool drawProse(Canvas& c, const Box& box, const char* text) {
  const int lines = box.h / v2::PITCH_READ;
  if (!text || !*text || lines <= 0) return false;
  constexpr int CAP = 16;
  LineSpan spans[CAP];
  const size_t len = strlen(text);
  const WrapResult r = wrapText(c, Font::Read, text, len, box.w, Wrap::Prose, spans, CAP);
  const int n = static_cast<int>(r.count) < lines ? static_cast<int>(r.count) : lines;
  const int dy = (v2::PITCH_READ - c.lineHeight(Font::Read)) / 2;
  for (int i = 0; i < n; ++i) {
    c.text(Font::Read, box.x + spans[i].indent, box.y + i * v2::PITCH_READ + dy, text + spans[i].off, spans[i].len);
  }
  return static_cast<int>(r.count) > lines || r.truncated;
}

// The state block: the 48 px state glyph, what it does (or that it waits on the PC) on one or two
// Label lines, its age as a tag at the right.
void drawState(Canvas& c, const FocusLayout& l, const FocusView& v) {
  Box s = l.state;
  glyphIn(c, stateGlyph<48>(stateOf(v.look)), s.cutLeft(v2::GLYPH_COL));
  s.cutLeft(v2::INDENT_GLYPH - v2::GLYPH_COL);
  const Box age = s.cutRight(FOCUS_AGE_W);
  if (v.age[0]) v2::drawTag(c, age, &ag::clock24, v.age);
  s.cutRight(v2::GAP);
  const char* what = v.onPc ? v.pcWord : (v.working || v.job ? v.summary : nullptr);
  if (!what || !*what || s.w <= 0) return;
  LineSpan spans[FOCUS_STATE_LINES + 1];
  const WrapResult r = wrapText(c, Font::Label, what, strlen(what), s.w, Wrap::Prose, spans, FOCUS_STATE_LINES + 1);
  const int n = r.count > 1 ? FOCUS_STATE_LINES : 1;
  Box lines[FOCUS_STATE_LINES];
  const int top = s.y + (s.h - n * v2::PITCH_LABEL) / 2;
  for (int k = 0; k < n; ++k) lines[k] = Box{s.x, top + k * v2::PITCH_LABEL, s.w, v2::PITCH_LABEL};
  v2::textLines(c, Font::Label, lines, n, 0, what);
}

// A job's row: while it runs its time against its estimate as a gauge (or its time alone); once it
// ended its exit status and its time.
void drawJob(Canvas& c, const Box& row, const FocusView& v) {
  char fig[12] = {};
  if (v.jobS > 0) formatDuration(fig, sizeof(fig), v.jobS);
  if (v.jobRunning && v.jobFill >= 0) {
    v2::GaugeLayout g;
    v2::layoutGauge(Box{row.x, row.y + (row.h - v2::GAUGE_H) / 2, row.w, v2::GAUGE_H}, g);
    v2::GaugeView gv;
    gv.fill = v.jobFill;
    gv.figure = fig;
    v2::drawGauge(c, g, gv);
    return;
  }
  Box r = row;
  if (!v.jobRunning && v.exitCode != NO_EXIT) {
    glyphIn(c, v.exitCode == 0 ? ag::check32 : ag::cross32, r.cutLeft(v2::GLYPH_COL));
    r.cutLeft(v2::INDENT_GLYPH - v2::GLYPH_COL);
    if (v.exitCode != 0) {
      char code[8];
      snprintf(code, sizeof(code), "%u", static_cast<unsigned>(v.exitCode));
      v2::textLeft(c, Font::Label, r, code);
    }
  }
  if (fig[0]) v2::drawTag(c, Box{row.right() - v2::TAG_W, row.y, v2::TAG_W, row.h}, &ag::clock24, fig);
}

// The queued row at the content block's foot: the queue, the owner's words, the cross that drops it.
void drawQueued(Canvas& c, const FocusLayout& l, const FocusView& v) {
  Box q = l.queued;
  glyphIn(c, ag::queue32, q.cutLeft(v2::GLYPH_COL));
  q.cutLeft(v2::INDENT_GLYPH - v2::GLYPH_COL);
  const Box cross = q.cutRight(v2::TOUCH_MIN);
  q.cutRight(v2::GAP);
  v2::textLeft(c, Font::Label, q, v.qd);
  glyphIn(c, ag::cross24, cross);
  for (int i = 0; i < v.actCount && i < FOCUS_ACTS; ++i) {
    if (v.acts[i].act == FocusAct::Unqueue && v.selected == i && !v.lost) c.fill(v2::underline(cross, v2::GLYPH_S));
  }
}

void drawNow(Canvas& c, const FocusLayout& l, const FocusView& v) {
  drawState(c, l, v);
  if (!l.job.empty()) drawJob(c, l.job, v);
  // The text: a failed turn's error, else the agent's closing question, else its last message. The
  // dog-ear: the message goes on, or it is behind the question.
  const bool ask = !v.failedTurn && !v.working && v.ask[0] != '\0';
  const bool message = v.lm != 0 && !v.cardInert;
  const char* text = v.failedTurn ? v.summary : (ask ? v.ask : v.preview);
  bool more = drawProse(c, l.content, text);
  if (!v.failedTurn && message && (ask || v.previewCut)) more = true;
  if (more && !l.content.empty()) {
    const Box ear = focusEar(l);
    c.fill(ear.inset(-v2::GAP / 2), false);
    v2::drawDogEar(c, ear);
  }
  if (!v.failedTurn && !ask && v.cardInert) {
    // A message whose words are withheld (privacy meta): its mark alone.
    glyphIn(c, ag::bubble32, Box{l.content.x, l.content.y, v2::GLYPH_COL, v2::PITCH_READ});
  }
  for (int i = 0; i < v.actCount && i < FOCUS_ACTS; ++i) {
    if (v.acts[i].act == FocusAct::Message && v.selected == i && !v.lost && !l.acts[i].empty()) {
      c.fill(Box{l.content.x, l.content.bottom() - v2::W_HEAVY, v2::GLYPH_M, v2::W_HEAVY});
    }
  }
  drawOptions(c, l, v);
  if (!l.queued.empty()) drawQueued(c, l, v);
  drawFoot(c, l, v);
}

// ---- Details

// A tag at the left of a line: its glyph in the glyph column, its word at the glyph indent, `room`
// wide at most.
void leadTag(Canvas& c, const Box& line, const ag::Glyph& g, const char* word, const int room) {
  glyphIn(c, g, Box{line.x, line.y, v2::GLYPH_COL, line.h});
  v2::textLeft(c, Font::Fine, Box{line.x + v2::INDENT_GLYPH, line.y, room, line.h}, word);
}

const ag::Glyph* modeGlyph24(const uint8_t pm) {
  switch (pm) {
    case AL_PERM_MODE_PLAN:
      return &ag::plan24;
    case AL_PERM_MODE_ACCEPT_EDITS:
      return &ag::accept24;
    case AL_PERM_MODE_AUTO:
    case AL_PERM_MODE_DONT_ASK:
      return &ag::bolt24;
    case AL_PERM_MODE_BYPASS:
      return &ag::warn24;
    default:
      return nullptr;
  }
}

// The four lines of tags: the model and its mode; the branch and its pull request; the context; the
// turn's time, files, diff and tests. A line with nothing to say is empty.
void drawTagLines(Canvas& c, const FocusLayout& l, const FocusView& v) {
  const Box& model = l.tagLines[0];
  if (v.model[0]) {
    leadTag(c, model, v.agent == AL_AGENT_CLAUDE ? ag::spark24 : ag::bot24, v.model,
            model.w - v2::INDENT_GLYPH - v2::GLYPH_COL);
  }
  if (const ag::Glyph* mode = modeGlyph24(v.pm)) v2::drawTag(c, model, mode, nullptr);

  const Box& branch = l.tagLines[1];
  constexpr int PR_W = 2 * v2::TAG_W;
  if (v.branch[0]) leadTag(c, branch, ag::git24, v.branch, branch.w - v2::INDENT_GLYPH - PR_W - v2::GAP);
  if (v.pr) {
    char n[12];
    snprintf(n, sizeof(n), "%u", static_cast<unsigned>(v.pr));
    const int w = v2::drawTag(c, Box{branch.right() - PR_W, branch.y, PR_W, branch.h}, &ag::pr24, n);
    // Its review: approved, or changes asked for.
    const ag::Glyph* review = v.prs == AL_PR_STATE_APPROVED  ? &ag::check24
                              : v.prs == AL_PR_STATE_CHANGES ? &ag::warn24
                                                             : nullptr;
    if (review)
      glyphIn(c, *review, Box{branch.right() - w - v2::GAP_ZONE - v2::GLYPH_S, branch.y, v2::GLYPH_S, branch.h});
  }

  const Box& ctx = l.tagLines[2];
  if (v.ctx != CTX_NONE) {
    glyphIn(c, ag::gauges24, Box{ctx.x, ctx.y, v2::GLYPH_COL, ctx.h});
    char fig[8];
    snprintf(fig, sizeof(fig), "%u%%", static_cast<unsigned>(v.ctx));
    v2::GaugeLayout g;
    v2::layoutGauge(Box{ctx.x + v2::INDENT_GLYPH, ctx.y, ctx.w - v2::INDENT_GLYPH, ctx.h}, g);
    v2::GaugeView gv;
    gv.fill = static_cast<int16_t>(v.ctx * 10);
    gv.figure = fig;
    v2::drawGauge(c, g, gv);
  }

  // The turn: each figure a glyph and its word, left to right from the glyph column.
  const Box& turn = l.tagLines[3];
  const TurnChips& t = v.turn;
  int x = turn.x;
  bool first = true;
  const auto tag = [&](const ag::Glyph& g, const char* word) {
    if (first) {
      leadTag(c, turn, g, word, turn.w - v2::INDENT_GLYPH);
      x = turn.x + v2::INDENT_GLYPH + (word ? c.textWidth(Font::Fine, word, strlen(word)) : 0);
      first = false;
      return;
    }
    x += v2::GAP_ZONE + v2::GAP;
    const int ww = word ? c.textWidth(Font::Fine, word, strlen(word)) : 0;
    if (x + g.size + (ww ? v2::GAP + ww : 0) > turn.right()) return;  // whole or not at all
    c.glyph(g, x, turn.y + (turn.h - g.size) / 2);
    x += g.size;
    if (ww) {
      x += v2::GAP;
      c.text(Font::Fine, x, turn.y + (turn.h - c.lineHeight(Font::Fine)) / 2, word, strlen(word));
      x += ww;
    }
  };
  char fig[24];
  if ((t.has & agentlink::TURN_DUR) && t.dur) {
    formatDuration(fig, sizeof(fig), t.dur);
    tag(ag::clock24, fig);
  }
  if ((t.has & agentlink::TURN_FC) && t.fc) {
    formatCount(fig, sizeof(fig), t.fc);
    tag(ag::files24, fig);
  }
  if ((t.has & (agentlink::TURN_LA | agentlink::TURN_LR)) && (t.la || t.lr)) {
    char add[8], del[8];
    formatCount(add, sizeof(add), t.la);
    formatCount(del, sizeof(del), t.lr);
    snprintf(fig, sizeof(fig), "+%s -%s", add, del);
    tag(ag::diff24, fig);
  }
  if ((t.has & agentlink::TURN_TP) && t.tp) tag(ag::tests24, nullptr);
}

// The map: a call a cell, oldest first, nine to a row. The agent's line runs through each row in the
// 2 px line, broken by its own calls' glyphs; a sub-agent's call hangs under it on a stem, joined to
// the next call of its lane in the cell beside it. Running and failed calls carry their state mark; a
// picked call the 4 px underline.
void drawMap(Canvas& c, const FocusLayout& l, const FocusView& v) {
  if (!v.graphIn || v.nodeCount == 0) {
    // Not in yet: the hourglass; an empty turn: the trail's own mark.
    glyphIn(c, v.graphIn ? ag::trail32 : ag::hourglass24, l.grid);
    return;
  }
  int shown = 0;
  while (shown < v.nodeCount && !trailCell(l, shown).empty()) ++shown;
  const int cols = l.grid.w / FOCUS_CELL_W;
  for (int i = 0; i < shown; ++i) {
    const Box cell = trailCell(l, i);
    const TrailMark m = trailMark(v.nodes[i]);
    const Box main = trailGlyphBox(cell, false);
    const Box g = trailGlyphBox(cell, m.sub);
    const int lineY = main.y + (v2::GLYPH_S - v2::W_LINE) / 2;
    const int mid = main.x + v2::GLYPH_S / 2;
    const int x0 = i == 0 ? mid : cell.x;
    const int x1 = i == shown - 1 ? mid : cell.right();
    if (m.sub) {
      c.fill(Box{x0, lineY, x1 - x0, v2::W_LINE});
      c.fill(Box{mid - v2::W_LINE / 2, lineY + v2::W_LINE, v2::W_LINE, g.y - v2::W_LINE - lineY - v2::W_LINE});
      // The next call of this lane in the cell beside it: the lane goes on.
      if (i + 1 < shown && (i + 1) % cols != 0) {
        const TrailMark next = trailMark(v.nodes[i + 1]);
        if (next.sub && next.lane == m.lane) {
          const Box ng = trailGlyphBox(trailCell(l, i + 1), true);
          c.fill(Box{g.right() + v2::W_LINE, g.y + (v2::GLYPH_S - v2::W_LINE) / 2, ng.x - g.right() - 2 * v2::W_LINE,
                     v2::W_LINE});
        }
      }
    } else {
      if (main.x - v2::W_LINE > x0) c.fill(Box{x0, lineY, main.x - v2::W_LINE - x0, v2::W_LINE});
      if (x1 > main.right() + v2::W_LINE)
        c.fill(Box{main.right() + v2::W_LINE, lineY, x1 - main.right() - v2::W_LINE, v2::W_LINE});
    }
    c.glyph(*m.glyph, g.x, g.y);
    if (m.running || m.failed) {
      const ag::Glyph& s = m.running ? ag::work16 : ag::error16;
      c.glyph(s, cell.right() - s.size, g.y - v2::GAP / 2 - 2);
    }
    if (i == v.trailSel) c.fill(v2::underline(g, v2::GLYPH_S));
  }
}

// The foot line: the picked call's kind, its word, how it went, its sub-agent's kind, and the PC,
// where its detail is (the reader holds only the graph). Empty when no call is picked.
void drawTrailFoot(Canvas& c, const FocusLayout& l, const FocusView& v) {
  if (v.trailSel < 0 || v.trailSel >= v.nodeCount) return;
  const TrailMark m = trailMark(v.nodes[v.trailSel]);
  Box f = l.trailFoot;
  glyphIn(c, *m.glyph, f.cutLeft(v2::GLYPH_COL));
  f.cutLeft(v2::INDENT_GLYPH - v2::GLYPH_COL);
  glyphIn(c, ag::monitor24, f.cutRight(v2::GLYPH_S));
  f.cutRight(v2::GAP_ZONE);
  const int marks = 2 * v2::GLYPH_S + v2::GAP + v2::GAP_ZONE;
  const int w = v2::textLeft(c, Font::Fine, Box{f.x, f.y, f.w - marks, f.h}, v.trailWord);
  if (w) f.cutLeft(w + v2::GAP_ZONE);
  glyphIn(c, m.running ? ag::work24 : (m.failed ? ag::error24 : ag::done24), f.cutLeft(v2::GLYPH_S));
  if (m.sub) {
    f.cutLeft(v2::GAP);
    const ag::Glyph* lane = m.lane < FOCUS_LANES ? laneKindGlyph(v.la[m.lane]) : nullptr;
    glyphIn(c, lane ? *lane : ag::agent24, f.cutLeft(v2::GLYPH_S));
  }
}

void drawDetails(Canvas& c, const FocusLayout& l, const FocusView& v) {
  drawTagLines(c, l, v);
  v2::drawRule(c, l.rule);
  drawMap(c, l, v);
  drawTrailFoot(c, l, v);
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
  } else if (!l.trailFoot.empty()) {
    drawDetails(c, l, v);
  } else {
    drawNow(c, l, v);
  }
}

FocusHit hitFocus(const FocusLayout& l, const FocusView& v, const int x, const int y, int* index) {
  const bool request = v.leaf == FocusLeaf::Request && v.hasRequest;
  if (v.sheet && l.sheet.count > 0 && !v.lost) {
    // The sheet, on either page: its rows, and anywhere off it closes it (back too) and does nothing
    // else.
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
  h.byte(static_cast<uint8_t>((v.previewCut ? 1 : 0) | (v.failedTurn ? 2 : 0) | (v.onPc ? 4 : 0)));
  h.byte(v.agent);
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

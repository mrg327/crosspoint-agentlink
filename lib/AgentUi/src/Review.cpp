#include "AgentUi/Review.h"

#include <AgentLink/Repaint.h>

#include <cstdio>
#include <cstring>

#include "AgentUi/Format.h"
#include "AgentUi/Kinds.h"
#include "AgentUi/Text.h"

namespace agentui {

namespace {

namespace ag = agentglyph;

constexpr int DASH = 8;
constexpr int DASH_GAP = 6;
constexpr int DOT_PITCH = 6;

int lineHeightOf(const Font f) { return LINE_H[static_cast<int>(f)]; }

bool isDigits(const char* t, const size_t n) {
  if (n == 0) return false;
  for (size_t i = 0; i < n; ++i) {
    if (t[i] < '0' || t[i] > '9') return false;
  }
  return true;
}

// Source lines from byte `from` to the end; a final newline ends the last line, it starts none.
uint16_t linesFrom(const char* t, const size_t len, size_t from) {
  if (from < len && t[from] == '\n') ++from;
  if (from >= len) return 0;
  uint32_t n = 1;
  for (size_t i = from; i + 1 < len; ++i) n += t[i] == '\n' ? 1 : 0;
  return static_cast<uint16_t>(n > 0xFFFF ? 0xFFFF : n);
}

// The number after a hunk's or a left-out line's mark: its offset and length, length 0 when the
// rest is not a plain number.
void markNumber(const char* t, size_t from, const size_t end, uint16_t& off, uint16_t& len) {
  while (from < end && t[from] == ' ') ++from;
  size_t e = end;
  while (e > from && t[e - 1] == ' ') --e;
  off = static_cast<uint16_t>(from);
  len = isDigits(t + from, e - from) && e - from <= 9 ? static_cast<uint16_t>(e - from) : 0;
}

// An index being built: the source and the caller's spans.
struct Ix {
  const char* t;
  size_t len;
  LineSpan* spans;
  size_t cap;
  ReviewKind kind;
  uint16_t count = 0;
  uint16_t dropped = 0;
};

// Room left for spans, keeping the last one for the cap's left-out line.
size_t room(const Ix& ix) { return ix.count + 1u < ix.cap ? ix.cap - 1 - ix.count : 0; }

void capAt(Ix& ix, const size_t fromByte) {
  ix.dropped = linesFrom(ix.t, ix.len, fromByte);
  if (ix.dropped == 0) return;
  ix.spans[ix.count++] = LineSpan{0, 0, RL_LEFT_OUT, 0};
}

void dropTrailingBlanks(Ix& ix) {
  while (ix.count > 0) {
    const LineSpan& s = ix.spans[ix.count - 1];
    const uint8_t k = reviewLine(s);
    if (s.len != 0 || reviewCont(s) || (k != RL_PROSE && k != RL_CODE && k != RL_CONTEXT)) break;
    --ix.count;
  }
}

void indexDiff(const Canvas& c, const int width, Ix& ix) {
  const char* t = ix.t;
  const size_t len = ix.len;
  size_t ls = 0;
  bool first = true;
  while (ls < len) {
    size_t le = ls;
    while (le < len && t[le] != '\n') ++le;
    size_t ce = le;
    if (ce > ls && t[ce - 1] == '\r') --ce;
    if (room(ix) == 0) {
      dropTrailingBlanks(ix);
      capAt(ix, ls > 0 ? ls - 1 : 0);
      return;
    }
    if (first) {
      ix.spans[ix.count++] = LineSpan{static_cast<uint16_t>(ls), static_cast<uint16_t>(ce - ls), RL_PATH, 0};
      first = false;
    } else {
      const char m = ce > ls ? t[ls] : ' ';
      if (m == '@' || m == '~') {
        LineSpan s{0, 0, m == '@' ? RL_HUNK : RL_LEFT_OUT, 0};
        markNumber(t, ls + 1, ce, s.off, s.len);
        ix.spans[ix.count++] = s;
      } else {
        uint8_t kind = RL_CONTEXT;
        size_t cs = ls + 1;
        if (m == '+') {
          kind = RL_ADDED;
        } else if (m == '-') {
          kind = RL_REMOVED;
        } else if (m != ' ') {
          cs = ls;  // no valid mark: the whole line is context
        }
        if (cs > ce) cs = ce;
        int indent = 0;
        while (cs < ce && (t[cs] == ' ' || t[cs] == '\t')) {
          indent += t[cs] == '\t' ? 2 * REVIEW_INDENT_STEP : REVIEW_INDENT_STEP;
          ++cs;
        }
        if (indent > REVIEW_INDENT_MAX) indent = REVIEW_INDENT_MAX;
        const Font f = kind == RL_ADDED ? Font::CodeBold : Font::Code;
        const int avail = width - REVIEW_GUTTER - indent;
        const uint16_t before = ix.count;
        const WrapResult r = wrapText(c, f, t + cs, ce - cs, avail > 1 ? avail : 1, Wrap::Code, ix.spans + ix.count,
                                      room(ix), REVIEW_HANG);
        if (r.truncated) {
          // The line does not fit whole: it goes with the rest into the left-out count.
          ix.count = before;
          dropTrailingBlanks(ix);
          capAt(ix, ls > 0 ? ls - 1 : 0);
          return;
        }
        for (size_t i = 0; i < r.count; ++i) {
          LineSpan& s = ix.spans[ix.count + i];
          const int in = indent + s.indent;
          s.off = static_cast<uint16_t>(s.off + cs);
          s.kind = static_cast<uint8_t>(kind | (s.kind == LINE_CONT ? REVIEW_CONT : 0));
          s.indent = static_cast<uint8_t>(in > 255 ? 255 : in);
        }
        ix.count = static_cast<uint16_t>(ix.count + r.count);
      }
    }
    if (le >= len) break;
    ls = le + 1;
  }
  dropTrailingBlanks(ix);
}

void indexWrapped(const Canvas& c, const int width, Ix& ix) {
  const bool code = ix.kind == ReviewKind::Command;
  const Font f = code ? Font::Code : Font::Body;
  const uint8_t kind = code ? RL_CODE : RL_PROSE;
  const WrapResult r =
      wrapText(c, f, ix.t, ix.len, width, code ? Wrap::Code : Wrap::Prose, ix.spans, ix.cap - 1, REVIEW_HANG);
  ix.count = static_cast<uint16_t>(r.count);
  for (size_t i = 0; i < r.count; ++i) {
    LineSpan& s = ix.spans[i];
    s.kind = static_cast<uint8_t>(kind | (s.kind == LINE_CONT ? REVIEW_CONT : 0));
  }
  dropTrailingBlanks(ix);
  if (r.truncated) {
    const LineSpan& last = ix.spans[r.count - 1];
    size_t next = static_cast<size_t>(last.off) + last.len;
    // The rest of a source line already begun counts as a line.
    while (next < ix.len && (ix.t[next] == ' ' || ix.t[next] == '\r')) ++next;
    capAt(ix, next);
  }
}

}  // namespace

void setReviewText(ReviewText& out, const ReviewKind kind, const char* text, size_t len) {
  if (!text) len = 0;
  if (len > REVIEW_TEXT_MAX) {
    len = REVIEW_TEXT_MAX;
    while (len > 0 && !isCharStart(text[len])) --len;
  }
  if (len) memcpy(out.text, text, len);
  out.text[len] = '\0';
  out.len = static_cast<uint16_t>(len);
  out.count = 0;
  out.dropped = 0;
  out.kind = kind;
}

ReviewIndex indexReviewText(const Canvas& canvas, const int width, const ReviewKind kind, const char* text,
                            const size_t len, LineSpan* spans, const size_t cap) {
  if (!text || len == 0 || width <= REVIEW_GUTTER || cap < 2) return ReviewIndex{};
  Ix ix{text, len, spans, cap, kind};
  if (kind == ReviewKind::Diff) {
    indexDiff(canvas, width, ix);
  } else {
    indexWrapped(canvas, width, ix);
  }
  return ReviewIndex{ix.count, ix.dropped};
}

void indexReview(const Canvas& canvas, const int width, ReviewText& rt) {
  const ReviewIndex r = indexReviewText(canvas, width, rt.kind, rt.text, rt.len, rt.spans, REVIEW_SPANS);
  rt.count = r.count;
  rt.dropped = r.dropped;
}

int reviewPages(const int count, const int perPage, const int perLast) {
  if (perPage <= 0) return 1;
  if (count <= perLast) return 1;
  // Full pages until what is left fits the last one (none left: a page of buttons alone).
  return (count - perLast + perPage - 1) / perPage + 1;
}

int reviewFirst(const ReviewText& rt) {
  return rt.kind == ReviewKind::Diff && rt.count > 0 && reviewLine(rt.spans[0]) == RL_PATH ? 1 : 0;
}

int reviewLines(const ReviewText& rt) { return rt.count - reviewFirst(rt); }

void layoutReview(const Box& area, const ReviewView& v, ReviewLayout& out) {
  out = ReviewLayout{};
  v2::HeadSpec head;
  head.glyph = false;
  head.timer = v.request;
  v2::layoutHead(area, head, out.head);
  const Box col = v2::column(area);
  out.path = Box{col.x, out.head.head.bottom(), col.w, v2::FOOT_H};
  out.body = Box{area.x, out.head.head.bottom(), area.w, area.bottom() - out.head.head.bottom()};
  out.foot = Box{col.x, area.bottom() - v2::FOOT_H, col.w, v2::FOOT_H};
  out.notice = v2::noticeLine(area);
  v2::layoutBar(area, out.bar);
  out.code = reviewIsCode(v.kind);
  out.lineH = out.code ? v2::PITCH_FINE : v2::PITCH_READ;
  const int top = out.path.bottom() + v2::UNIT;
  const int full = (out.foot.y - v2::UNIT - top) / out.lineH;
  const int capPage = out.code ? REVIEW_CODE_LINES : REVIEW_PROSE_LINES;
  out.perPage = full < capPage ? (full > 0 ? full : 1) : capPage;
  // The last line's face may stand a pixel below its pitch (Fine is 25 px on 24).
  const int face = lineHeightOf(out.code ? Font::Fine : Font::Read);
  out.text = Box{col.x, top, col.w, out.perPage * out.lineH + (face > out.lineH ? face - out.lineH : 0)};
  out.hasActions = v.actions != ReviewActions::None;
  out.perLast = out.perPage;
  if (!out.hasActions) return;
  const int fits = (out.notice.y - v2::UNIT - top) / out.lineH;
  const int capLast = out.code ? REVIEW_CODE_LAST : REVIEW_PROSE_LAST;
  out.perLast = fits < capLast ? (fits > 0 ? fits : 0) : capLast;
  // The Focus bar's side cells: Deny (a tap) in the left and Allow (a hold) in the right, as on the
  // Request page; a message keeps Type at the left and On PC at the right.
  const Box& left = out.bar.slots[static_cast<int>(v2::Slot::Left)];
  const Box& right = out.bar.slots[static_cast<int>(v2::Slot::Right)];
  if (v.actions == ReviewActions::Answer) {
    out.action[0] = right;
    out.action[1] = left;
  } else {
    if (v.keys) out.action[0] = left;
    out.action[1] = right;
  }
}

const Box& reviewFoot(const ReviewLayout& l, const ReviewView& v) {
  return l.hasActions && v.page + 1 >= v.pages ? l.notice : l.foot;
}

bool reviewCells(const ReviewLayout& l, const ReviewView& v) {
  return l.hasActions && v.page + 1 >= v.pages && v.state != ReviewState::Loading && !v.cleared && !v.lost;
}

namespace {

const ag::Glyph& kindGlyph24(const ReviewView& v) {
  switch (v.kind) {
    case ReviewKind::Diff:
      return ag::diff24;
    case ReviewKind::Plan:
      return ag::plan24;
    case ReviewKind::Message:
      return ag::bubble24;
    default:
      return kindGlyph<24>(v.tool);
  }
}

void glyphIn(Canvas& c, const ag::Glyph& g, const Box& b) {
  c.glyph(g, b.x + (b.w - g.size) / 2, b.y + (b.h - g.size) / 2);
}

// A hairline of dashes (a hunk) or dots (lines left out) from x0 to x1, centred on y.
void brokenRule(Canvas& c, const int x0, const int x1, const int y, const bool dotted) {
  const int on = dotted ? v2::W_LINE : DASH;
  const int pitch = dotted ? DOT_PITCH : DASH + DASH_GAP;
  for (int x = x0; x < x1; x += pitch) {
    const int w = x + on > x1 ? x1 - x : on;
    c.fill(Box{x, y - v2::W_LINE / 2, w, v2::W_LINE});
  }
}

}  // namespace

void drawReviewLine(Canvas& c, const Box& box, const int lineH, const char* source, const uint16_t dropped,
                    const LineSpan& s, const int y) {
  const char* t = source + s.off;
  char buf[256];
  const uint8_t k = reviewLine(s);
  switch (k) {
    case RL_PATH: {
      const size_t n = fitText(c, Font::CodeBold, t, s.len, box.w, Cut::Start, buf, sizeof(buf));
      if (n) c.text(Font::CodeBold, box.x, y, buf, n);
      return;
    }
    case RL_HUNK:
    case RL_LEFT_OUT: {
      char num[12];
      size_t n = 0;
      if (s.len) {
        n = s.len < sizeof(num) ? s.len : sizeof(num) - 1;
        memcpy(num, t, n);
      } else if (k == RL_LEFT_OUT && dropped) {
        n = static_cast<size_t>(snprintf(num, sizeof(num), "%u", static_cast<unsigned>(dropped)));
      }
      int right = box.right();
      if (n) {
        const int w = c.textWidth(Font::Fine, num, n);
        c.text(Font::Fine, right - w, y + (lineH - lineHeightOf(Font::Fine)) / 2, num, n);
        right -= w + GAP;
      }
      brokenRule(c, box.x + REVIEW_GUTTER, right, y + lineH / 2, k == RL_LEFT_OUT);
      return;
    }
    default:
      break;
  }
  const bool gutter = k == RL_CONTEXT || k == RL_ADDED || k == RL_REMOVED;
  const int x = box.x + (gutter ? REVIEW_GUTTER : 0) + s.indent;
  const Font f = k == RL_PROSE ? Font::Read : (k == RL_ADDED ? Font::FineBold : Font::Fine);
  if (k == RL_ADDED) c.fill(Box{box.x + 4, y + 2, REVIEW_BAR_W, lineH - 4});
  if (k == RL_REMOVED) c.frame(Box{box.x + 4, y + 2, REVIEW_BAR_W, lineH - 4}, 2);
  if (s.len == 0 || x >= box.right()) return;
  const size_t n = fitText(c, f, t, s.len, box.right() - x, Cut::End, buf, sizeof(buf));
  if (n == 0) return;
  // A removed line is not struck through (audit P1-17): it is what the owner most needs to read.
  // The hollow bar marks it, and the added line beside it is bold.
  c.text(f, x, y, buf, n);
}

void drawReview(Canvas& c, const ReviewLayout& l, const ReviewView& v) {
  v2::HeadView head;
  head.back = &ag::back24;
  head.name = v.name[0] ? v.name : nullptr;
  head.battery = v.battery;
  char left[8] = {};
  if (!l.head.timer.empty() && !v.cleared && v.leftS) {
    formatCountdown(left, sizeof(left), v.leftS);
    head.timerGlyph = &ag::hourglass24;
    head.timer = left;
  }
  v2::drawHead(c, l.head, head);
  if (v.lost) v2::drawLostBand(c, v2::lostBand(l.head));

  // The path line: the kind's glyph; a diff's path (cut at its start) and its counts at the right.
  Box path = l.path;
  if (v.lost) path.y += v2::UNIT / 2;  // clear of the lost band's hatch, which covers its top 8 px
  glyphIn(c, kindGlyph24(v), path.cutLeft(v2::GLYPH_COL));
  path.cutLeft(v2::INDENT_GLYPH - v2::GLYPH_COL);
  if (v.kind == ReviewKind::Diff && v.hasCounts) {
    char fig[20];
    formatDiff(fig, sizeof(fig), v.addN, v.delN);
    const int w = v2::textRight(c, Font::Fine, path, fig);
    path.cutRight(w + v2::GAP_ZONE);
  }
  const bool ready = v.state == ReviewState::Ready && v.body && v.body->count > 0;
  const int first = ready ? reviewFirst(*v.body) : 0;
  if (first > 0 && path.w > 0) {
    const LineSpan& s = v.body->spans[0];
    char buf[160];
    const size_t n = fitText(c, Font::Fine, v.body->text + s.off, s.len, path.w, Cut::Start, buf, sizeof(buf));
    if (n) c.text(Font::Fine, path.x, path.y + (path.h - c.lineHeight(Font::Fine)) / 2, buf, n);
  }

  const bool last = v.page + 1 >= v.pages;
  if (ready) {
    const int count = reviewLines(*v.body);
    const int from = v.page * l.perPage;
    const int lines = last && l.hasActions ? l.perLast : l.perPage;
    for (int i = 0; i < lines && from + i < count; ++i)
      drawReviewLine(c, l.text, l.lineH, v.body->text, v.body->dropped, v.body->spans[first + from + i],
                     l.text.y + i * l.lineH);
  }

  if (reviewCells(l, v)) {
    v2::BarView bar;
    const auto cell = [&](const v2::Slot slot, const ReviewButton which, const ag::Glyph& g, const char* word,
                          const bool hold) {
      v2::CellView& cv = bar.cells[static_cast<int>(slot)];
      cv.glyph = &g;
      cv.word = word;
      cv.held = v.armed == which;
      if (hold) cv.hold = &ag::hold24;
      bar.present[static_cast<int>(slot)] = true;
    };
    if (v.actions == ReviewActions::Answer) {
      cell(v2::Slot::Left, ReviewButton::Deny, ag::cross48, nullptr, false);
      cell(v2::Slot::Right, ReviewButton::Allow, ag::check48, nullptr, true);
    } else {
      if (v.keys) cell(v2::Slot::Left, ReviewButton::Keys, ag::keyboard32, v.keysWord, false);
      cell(v2::Slot::Right, ReviewButton::OnPc, ag::monitor32, v.pcWord, false);
    }
    v2::drawBar(c, l.bar, bar);
  }

  // The foot line, one thing at a time: a refusal's reason, else Allow let go too early, else the
  // request answered on the PC (one Label line), else the hourglass while the text comes, else the dots.
  const Box& foot = reviewFoot(l, v);
  const Box mark{foot.x, foot.y, v2::GLYPH_COL, foot.h};
  if (v.refused != ReviewButton::None) {
    v2::drawNotice(c, foot, &ag::warn24, v.reason);
  } else if (v.holdHint && reviewCells(l, v)) {
    v2::drawNotice(c, foot, &ag::hold24, v.holdText);
  } else if (v.cleared) {
    glyphIn(c, ag::monitor_ok24, mark);
    v2::textLeft(c, Font::Label, Box{foot.x + v2::INDENT_GLYPH, foot.y, foot.w - v2::INDENT_GLYPH, foot.h},
                 v.clearedText);
  } else if (v.state == ReviewState::Loading) {
    glyphIn(c, ag::hourglass24, mark);
  } else {
    v2::drawPageDots(c, foot, v.page, v.pages);
  }
}

ReviewHit hitReview(const ReviewLayout& l, const ReviewView& v, const int x, const int y) {
  if (l.head.back.contains(x, y)) return ReviewHit::Back;
  if (!l.body.contains(x, y)) return ReviewHit::None;
  if (reviewCells(l, v)) {
    const bool answer = v.actions == ReviewActions::Answer;
    if (l.action[0].contains(x, y)) return answer ? ReviewHit::Allow : ReviewHit::Keys;
    if (l.action[1].contains(x, y)) return answer ? ReviewHit::Deny : ReviewHit::OnPc;
  }
  return x < l.body.x + l.body.w / 3 ? ReviewHit::Prev : ReviewHit::Next;
}

uint32_t urgentHash(const ReviewView& v) {
  agentlink::Fnv h;
  h.byte(static_cast<uint8_t>(v.state));
  h.byte(v.cleared ? 1 : 0);
  h.byte(v.lost ? 1 : 0);
  h.byte(static_cast<uint8_t>(v.actions));
  h.byte(v.keys ? 1 : 0);
  // A request's time left, by the step it is drawn at (the user test: it froze; audit P1-10).
  if (v.request) h.add(countdownStep(v.leftS));
  return h.value();
}

uint32_t allHash(const ReviewView& v) {
  agentlink::Fnv h;
  h.add(urgentHash(v));
  h.byte(static_cast<uint8_t>(v.kind));
  h.byte(v.request ? 1 : 0);
  h.byte(v.hasCounts ? 1 : 0);
  h.byte(v.tool);
  h.byte(static_cast<uint8_t>(v.battery));
  h.byte(static_cast<uint8_t>(v.armed));
  h.byte(static_cast<uint8_t>(v.refused));
  h.byte(v.holdHint ? 1 : 0);
  h.add(countdownStep(v.leftS));
  h.add(v.clearedText);
  h.add(v.addN);
  h.add(v.delN);
  h.add(static_cast<uint32_t>(v.page) << 16 | v.pages);
  h.add(v.name);
  h.add(v.reason);
  if (v.body) {
    h.add(static_cast<uint32_t>(v.body->count) << 16 | v.body->len);
    h.add(v.body->dropped);
    h.add(v.body->text, v.body->len);
  }
  return h.value();
}

}  // namespace agentui

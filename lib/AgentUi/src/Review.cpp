#include "AgentUi/Review.h"

#include <AgentLink/Repaint.h>

#include <cstdio>
#include <cstring>

#include "AgentUi/Format.h"
#include "AgentUi/Kinds.h"

namespace agentui {

namespace {

namespace ag = agentglyph;

constexpr int TIMER_W = 88;    // the hourglass and "300s"
constexpr int COUNTS_W = 104;  // "+120 -45"
constexpr int DOTS_H = 32;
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

void layoutReview(const Box& area, const ReviewView& v, ReviewLayout& out) {
  out = ReviewLayout{};
  layoutRail(area, 0, out.rail);
  Box title = out.rail.title;
  if (v.request) out.timer = title.cutRight(TIMER_W);
  if (v.kind == ReviewKind::Diff && v.hasCounts) out.counts = title.cutRight(COUNTS_W);
  out.kind = title.cutRight(MARK_W);
  out.rail.title = title;

  Box rest = area;
  rest.cutTop(RAIL_H);
  out.body = rest;
  rest.cutTop(PAD);
  out.dots = rest.cutBottom(DOTS_H);
  out.code = reviewIsCode(v.kind);
  const Font f = out.code ? Font::Code : Font::Body;
  out.lineH = lineHeightOf(f);
  const int full = rest.h / out.lineH;
  const int capPage = out.code ? REVIEW_CODE_LINES : REVIEW_PROSE_LINES;
  out.perPage = full < capPage ? (full > 0 ? full : 1) : capPage;
  out.text = Box{rest.x + PAD, rest.y, rest.w - 2 * PAD, out.perPage * out.lineH};
  out.hasActions = v.actions != ReviewActions::None;
  out.perLast = out.perPage;
  if (out.hasActions) {
    Box row = rest.cutBottom(BTN_PRIMARY_H).inset(PAD, 0);
    const int fits = (rest.h - GAP) / out.lineH;
    const int capLast = out.code ? REVIEW_CODE_LAST : REVIEW_PROSE_LAST;
    out.perLast = fits < capLast ? (fits > 0 ? fits : 0) : capLast;
    if (v.actions == ReviewActions::Message && !v.keys) {
      out.action[1] = row;  // on PC alone
    } else {
      // An answer puts Deny (a tap) at the left and Allow (a hold) at the right, where a thumb turns
      // the page: a stray page tap there sends nothing. A message keeps the keyboard first.
      const int half = (row.w - GAP) / 2;
      const Box left{row.x, row.y, half, row.h};
      const Box right{row.right() - half, row.y, half, row.h};
      const bool answer = v.actions == ReviewActions::Answer;
      out.action[0] = answer ? right : left;
      out.action[1] = answer ? left : right;
    }
  }
}

namespace {

const ag::Glyph& kindGlyph28(const ReviewView& v) {
  switch (v.kind) {
    case ReviewKind::Diff:
      return ag::diff28;
    case ReviewKind::Plan:
      return ag::plan28;
    case ReviewKind::Message:
      return ag::bubble28;
    default:
      return kindGlyph<28>(v.tool);
  }
}

const ag::Glyph& kindGlyph36(const ReviewView& v) {
  switch (v.kind) {
    case ReviewKind::Diff:
      return ag::diff36;
    case ReviewKind::Plan:
      return ag::plan36;
    case ReviewKind::Message:
      return ag::bubble36;
    default:
      return kindGlyph<36>(v.tool);
  }
}

void glyphIn(Canvas& c, const ag::Glyph& g, const Box& b) {
  c.glyph(g, b.x + (b.w - g.size) / 2, b.y + (b.h - g.size) / 2);
}

// A hairline of dashes (a hunk) or dots (lines left out) from x0 to x1, centred on y.
void brokenRule(Canvas& c, const int x0, const int x1, const int y, const bool dotted) {
  const int on = dotted ? W_HAIR : DASH;
  const int pitch = dotted ? DOT_PITCH : DASH + DASH_GAP;
  for (int x = x0; x < x1; x += pitch) {
    const int w = x + on > x1 ? x1 - x : on;
    c.fill(Box{x, y - W_HAIR / 2, w, W_HAIR});
  }
}

ButtonStyle styleOf(const ReviewView& v, const ButtonStyle live) {
  return v.cleared || v.lost ? ButtonStyle::Off : live;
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
        const int w = c.textWidth(Font::Tiny, num, n);
        c.text(Font::Tiny, right - w, y + (lineH - lineHeightOf(Font::Tiny)) / 2, num, n);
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
  const Font f = k == RL_PROSE ? Font::Body : (k == RL_ADDED ? Font::CodeBold : Font::Code);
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
  RailView rail;
  rail.title = v.name[0] ? v.name : nullptr;
  // Beside a diff's counts the name takes the smaller face, so a short project name stays whole.
  rail.titleFont = l.counts.empty() ? Font::Title : Font::LabelBold;
  rail.battery = v.battery;
  drawRail(c, l.rail, rail);
  glyphIn(c, kindGlyph28(v), l.kind);
  if (!l.counts.empty()) {
    char add[8], del[8], fig[20];
    formatCount(add, sizeof(add), v.addN);
    formatCount(del, sizeof(del), v.delN);
    snprintf(fig, sizeof(fig), "+%s -%s", add, del);
    char buf[24];
    const size_t n = fitText(c, Font::Label, fig, strlen(fig), l.counts.w - GAP, Cut::End, buf, sizeof(buf));
    if (n) c.text(Font::Label, l.counts.x, l.counts.y + (l.counts.h - lineHeightOf(Font::Label)) / 2, buf, n);
  }
  if (!l.timer.empty()) {
    if (v.lost) {
      glyphIn(c, ag::monitor_off28, l.timer);
    } else if (v.cleared) {
      glyphIn(c, ag::monitor28, l.timer);
    } else if (v.leftS) {
      char left[8];
      formatTimeLeft(left, sizeof(left), countdownShown(v.leftS));
      const int w = chipWidth(c, &ag::hourglass20, left, Font::Label);
      Box chip = l.timer;
      if (w < chip.w) chip.cutLeft(chip.w - w);
      drawChip(c, chip, &ag::hourglass20, left, Font::Label);
    }
  }

  const bool last = v.page + 1 >= v.pages;
  if (v.state == ReviewState::Loading) {
    glyphIn(c, ag::hourglass36, l.text);
  } else if (v.state == ReviewState::Empty || !v.body || v.body->count == 0) {
    glyphIn(c, kindGlyph36(v), l.text);
  } else {
    const int count = v.body->count;
    const int from = v.page * l.perPage;
    const int lines = last && l.hasActions ? l.perLast : l.perPage;
    for (int i = 0; i < lines && from + i < count; ++i)
      drawReviewLine(c, l.text, l.lineH, v.body->text, v.body->dropped, v.body->spans[from + i],
                     l.text.y + i * l.lineH);
  }

  if (l.hasActions && last && v.state != ReviewState::Loading) {
    const auto button = [&](const Box& b, const ReviewButton which, const ButtonStyle live, const ag::Glyph& g) {
      if (b.empty()) return;
      // A refused answer keeps its glyph (a cross would read as Deny) and gets a dashed frame.
      const ButtonStyle style = styleOf(v, live);
      const bool armed = v.armed == which && !v.cleared && !v.lost;
      drawButton(c, b, style, &g, armed);
      if (v.refused == which) {
        drawRefusedMark(c, b, style == ButtonStyle::Primary ? !armed : armed);
      } else if (which == ReviewButton::Allow) {
        drawHoldMark(c, b, style, armed, agentlink::APPROVE_HOLD_MS, v.holdHint);
      }
    };
    if (v.actions == ReviewActions::Answer) {
      button(l.action[0], ReviewButton::Allow, ButtonStyle::Primary, ag::check44);
      button(l.action[1], ReviewButton::Deny, ButtonStyle::Outline, ag::cross44);
    } else {
      button(l.action[0], ReviewButton::Keys, ButtonStyle::Primary, ag::keyboard36);
      button(l.action[1], ReviewButton::OnPc, ButtonStyle::Quiet, ag::monitor36);
    }
  }
  if (v.refused != ReviewButton::None && v.reason[0]) {
    // The reason as a mark when it is a known one, else its words in Label (Tiny was too small).
    if (const ag::Glyph* g = refusalGlyph(v.reason)) {
      Box row = l.dots;
      const int w = 20 + GAP + 20;
      row = Box{row.x + (row.w - w) / 2, row.y, w, row.h};
      glyphIn(c, ag::warn20, row.cutLeft(20));
      row.cutLeft(GAP);
      glyphIn(c, *g, row);
    } else {
      char buf[64];
      const size_t n =
          fitText(c, Font::Label, v.reason, strlen(v.reason), l.dots.w - 2 * PAD, Cut::End, buf, sizeof(buf));
      if (n) {
        const int w = c.textWidth(Font::Label, buf, n);
        c.text(Font::Label, l.dots.x + (l.dots.w - w) / 2, l.dots.y + (l.dots.h - lineHeightOf(Font::Label)) / 2, buf,
               n);
      }
    }
  } else if (v.holdHint && v.holdText) {
    // Allow let go too early: its mark and what to do, in place of the page dots.
    char buf[64];
    const size_t n = fitText(c, Font::Label, v.holdText, strlen(v.holdText), l.dots.w - 2 * PAD - 20 - GAP, Cut::End,
                             buf, sizeof(buf));
    const int w = 20 + GAP + c.textWidth(Font::Label, buf, n);
    Box row{l.dots.x + (l.dots.w - w) / 2, l.dots.y, w, l.dots.h};
    glyphIn(c, ag::hold20, row.cutLeft(20));
    row.cutLeft(GAP);
    c.text(Font::Label, row.x, row.y + (row.h - lineHeightOf(Font::Label)) / 2, buf, n);
  } else {
    drawPageDots(c, l.dots, v.page, v.pages);
  }
}

ReviewHit hitReview(const ReviewLayout& l, const ReviewView& v, const int x, const int y) {
  if (l.rail.back.contains(x, y)) return ReviewHit::Back;
  if (l.kind.contains(x, y)) return ReviewHit::Kind;
  if (!l.body.contains(x, y)) return ReviewHit::None;
  if (l.hasActions && v.page + 1 >= v.pages && v.state != ReviewState::Loading) {
    const bool live = !v.cleared && !v.lost;
    const bool answer = v.actions == ReviewActions::Answer;
    if (l.action[0].contains(x, y)) return live ? (answer ? ReviewHit::Allow : ReviewHit::Keys) : ReviewHit::None;
    if (l.action[1].contains(x, y)) return live ? (answer ? ReviewHit::Deny : ReviewHit::OnPc) : ReviewHit::None;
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
  h.add(v.leftS);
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

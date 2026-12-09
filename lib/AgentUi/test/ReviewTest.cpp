#include <AgentUi/Review.h>
#include <AgentUi/Tokens.h>
#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <vector>

#include "RecordCanvas.h"
#include "ReviewScenes.h"
#include "Scenes.h"

using namespace agentui;

namespace {

constexpr int WIDTH = 442;  // the X4 Pro's text box (466 - 2 x PAD)

struct Indexed {
  std::unique_ptr<ReviewText> rt = std::make_unique<ReviewText>();
  std::vector<uint8_t> kinds() const {
    std::vector<uint8_t> out;
    for (int i = 0; i < rt->count; ++i) out.push_back(rt->spans[i].kind);
    return out;
  }
  std::string at(const int i) const { return std::string(rt->text + rt->spans[i].off, rt->spans[i].len); }
};

Indexed index(const std::string& body, const ReviewKind kind = ReviewKind::Diff, const int width = WIDTH) {
  RecordCanvas canvas;
  Indexed out;
  setReviewText(*out.rt, kind, body.data(), body.size());
  indexReview(canvas, width, *out.rt);
  return out;
}

int sourceLines(const std::string& s) {
  int n = 0;
  for (size_t i = 0; i < s.size(); ++i) n += s[i] == '\n' || i + 1 == s.size() ? 1 : 0;
  return n;
}

}  // namespace

TEST(Review, EveryMark) {
  const Indexed d = index("src/a.rs\n@ 41\n@\n ctx\n-old\n+new\n~ 9\n~\n");
  const std::vector<uint8_t> want = {RL_PATH,    RL_HUNK,  RL_HUNK,     RL_CONTEXT,
                                     RL_REMOVED, RL_ADDED, RL_LEFT_OUT, RL_LEFT_OUT};
  EXPECT_EQ(d.kinds(), want);
  EXPECT_EQ(d.at(0), "src/a.rs");
  EXPECT_EQ(d.at(1), "41");
  EXPECT_EQ(d.at(2), "");
  EXPECT_EQ(d.at(3), "ctx");
  EXPECT_EQ(d.at(4), "old");
  EXPECT_EQ(d.at(5), "new");
  EXPECT_EQ(d.at(6), "9");
  EXPECT_EQ(d.at(7), "");
  EXPECT_EQ(d.rt->dropped, 0);
}

TEST(Review, MalformedLinesReadAsContext) {
  // No mark, a mark alone, a hunk and a count that are not numbers, a blank line, no final newline.
  const Indexed d = index("p\nplain words\n+\n-\n@ x1\n~ many\n\n*star\n ok");
  const std::vector<uint8_t> want = {RL_PATH,     RL_CONTEXT, RL_ADDED,   RL_REMOVED, RL_HUNK,
                                     RL_LEFT_OUT, RL_CONTEXT, RL_CONTEXT, RL_CONTEXT};
  EXPECT_EQ(d.kinds(), want);
  EXPECT_EQ(d.at(1), "plain words");  // the whole line, its first byte included
  EXPECT_EQ(d.at(2), "");
  EXPECT_EQ(d.at(4), "");  // a hunk without a number draws none
  EXPECT_EQ(d.at(5), "");
  EXPECT_EQ(d.at(7), "*star");
  EXPECT_EQ(d.at(8), "ok");
  // Nothing at all, and a path alone.
  EXPECT_EQ(index("").rt->count, 0);
  EXPECT_EQ(index("only/a/path").kinds(), std::vector<uint8_t>{RL_PATH});
  // Trailing blank lines make no empty page.
  EXPECT_EQ(index("p\n+a\n\n\n \n").kinds(), (std::vector<uint8_t>{RL_PATH, RL_ADDED}));
}

TEST(Review, CrLfReadsAsLf) {
  const Indexed lf = index("src/a.rs\n@ 3\n a\n-b\n+c\n");
  const Indexed crlf = index("src/a.rs\r\n@ 3\r\n a\r\n-b\r\n+c\r\n");
  ASSERT_EQ(lf.kinds(), crlf.kinds());
  for (int i = 0; i < lf.rt->count; ++i) EXPECT_EQ(lf.at(i), crlf.at(i)) << i;
  const Indexed prose = index("one\r\ntwo\r\n", ReviewKind::Message);
  ASSERT_EQ(prose.rt->count, 2);
  EXPECT_EQ(prose.at(0), "one");
  EXPECT_EQ(prose.at(1), "two");
}

TEST(Review, IndentationAndWrapping) {
  const Indexed d = index("p\n+    four\n" + std::string(" ") + std::string(30, ' ') + "deep\n-\tTab\n");
  ASSERT_EQ(d.rt->count, 4);
  EXPECT_EQ(d.rt->spans[1].indent, 4 * REVIEW_INDENT_STEP);
  EXPECT_EQ(d.at(1), "four");
  EXPECT_EQ(d.rt->spans[2].indent, REVIEW_INDENT_MAX);  // 30 spaces, held at 80 px
  EXPECT_EQ(d.at(2), "deep");
  EXPECT_EQ(d.rt->spans[3].indent, 2 * REVIEW_INDENT_STEP);  // a tab is two spaces
  // A long added line wraps; each continuation is 10 px further in and keeps its mark.
  std::string line = "+        ";
  for (int i = 0; i < 12; ++i) line += "assert_eq!(value, " + std::to_string(i) + "); ";
  const Indexed w = index("p\n" + line + "\n");
  ASSERT_GT(w.rt->count, 3);
  EXPECT_EQ(w.rt->spans[1].kind, RL_ADDED);
  EXPECT_EQ(w.rt->spans[1].indent, 40);
  RecordCanvas canvas;
  for (int i = 2; i < w.rt->count; ++i) {
    EXPECT_EQ(w.rt->spans[i].kind, RL_ADDED | REVIEW_CONT) << i;
    EXPECT_EQ(w.rt->spans[i].indent, 40 + REVIEW_HANG) << i;
  }
  for (int i = 1; i < w.rt->count; ++i) {
    const LineSpan& s = w.rt->spans[i];
    EXPECT_LE(REVIEW_GUTTER + s.indent + canvas.textWidth(Font::CodeBold, w.rt->text + s.off, s.len), WIDTH) << i;
  }
  // Prose wraps between words, without indent.
  const Indexed p = index(scenes::REVIEW_MESSAGE, ReviewKind::Message);
  ASSERT_GT(p.rt->count, 8);
  for (int i = 0; i < p.rt->count; ++i) {
    const LineSpan& s = p.rt->spans[i];
    EXPECT_EQ(reviewLine(s), RL_PROSE);
    EXPECT_EQ(s.indent, 0);
    EXPECT_LE(canvas.textWidth(Font::Body, p.rt->text + s.off, s.len), WIDTH);
  }
}

TEST(Review, FullBodyStaysWithinTheSpansAndCountsTheRest) {
  // 4096 bytes of the shortest lines: far more lines than spans.
  std::string body = "src/big.rs\n";
  while (body.size() + 3 <= REVIEW_TEXT_MAX) body += "+a\n";
  ASSERT_LE(body.size(), REVIEW_TEXT_MAX);
  const Indexed d = index(body);
  ASSERT_EQ(d.rt->count, REVIEW_SPANS);
  const LineSpan& last = d.rt->spans[d.rt->count - 1];
  EXPECT_EQ(reviewLine(last), RL_LEFT_OUT);
  EXPECT_EQ(last.len, 0);
  // Every source line is either indexed or counted: none dropped silently.
  EXPECT_EQ(static_cast<int>(REVIEW_SPANS) - 1 + d.rt->dropped, sourceLines(body));
  // The same for prose.
  std::string prose;
  while (prose.size() + 2 <= REVIEW_TEXT_MAX) prose += "a\n";
  const Indexed p = index(prose, ReviewKind::Plan);
  ASSERT_EQ(p.rt->count, REVIEW_SPANS);
  EXPECT_EQ(reviewLine(p.rt->spans[p.rt->count - 1]), RL_LEFT_OUT);
  EXPECT_EQ(static_cast<int>(REVIEW_SPANS) - 1 + p.rt->dropped, sourceLines(prose));
  // The scene's 4 KB-class diff fits whole.
  const Indexed scene = index(scenes::REVIEW_DIFF);
  EXPECT_EQ(scene.rt->dropped, 0);
}

TEST(Review, TextIsCutAtTheLimitOnACharacter) {
  std::string body(REVIEW_TEXT_MAX - 1, 'a');
  body += "\xE2\x80\xA6tail";  // the ellipsis straddles the limit
  ReviewText rt;
  setReviewText(rt, ReviewKind::Message, body.data(), body.size());
  EXPECT_EQ(rt.len, REVIEW_TEXT_MAX - 1);
  EXPECT_EQ(rt.text[rt.len], '\0');
}

TEST(Review, PageCounts) {
  // Code: 27 a page, 22 on a request's last page.
  EXPECT_EQ(reviewPages(0, 27, 22), 1);
  EXPECT_EQ(reviewPages(22, 27, 22), 1);
  EXPECT_EQ(reviewPages(23, 27, 22), 2);  // fits a page, not with the buttons: they get one of their own
  EXPECT_EQ(reviewPages(49, 27, 22), 2);
  EXPECT_EQ(reviewPages(50, 27, 22), 3);
  // Without an action row.
  EXPECT_EQ(reviewPages(27, 27, 27), 1);
  EXPECT_EQ(reviewPages(28, 27, 27), 2);
  // Prose: 16 a page, 14 on a last page with buttons.
  EXPECT_EQ(reviewPages(14, 16, 14), 1);
  EXPECT_EQ(reviewPages(15, 16, 14), 2);
  EXPECT_EQ(reviewPages(30, 16, 14), 2);
  EXPECT_EQ(reviewPages(31, 16, 14), 3);
}

TEST(Review, LinesPerPageOnTheX4Pro) {
  const Box area = scenes::X4PRO_AREA;
  ReviewView v;
  ReviewLayout l;
  v.kind = ReviewKind::Diff;
  v.actions = ReviewActions::Answer;
  v.request = true;
  layoutReview(area, v, l);
  EXPECT_EQ(l.perPage, REVIEW_CODE_LINES);
  EXPECT_EQ(l.perLast, REVIEW_CODE_LAST);
  v.kind = ReviewKind::Plan;
  layoutReview(area, v, l);
  EXPECT_EQ(l.perPage, REVIEW_PROSE_LINES);
  EXPECT_EQ(l.perLast, REVIEW_PROSE_LAST);
  v.kind = ReviewKind::Message;
  v.actions = ReviewActions::None;
  v.request = false;
  layoutReview(area, v, l);
  EXPECT_EQ(l.perPage, REVIEW_PROSE_LINES);
  EXPECT_EQ(l.perLast, REVIEW_PROSE_LINES);
  // The last page's lines end above the buttons, every page's above the dots.
  v.kind = ReviewKind::Diff;
  v.actions = ReviewActions::Answer;
  layoutReview(area, v, l);
  EXPECT_LE(l.text.y + l.perLast * l.lineH + GAP, l.action[0].y);
  EXPECT_LE(l.text.bottom(), l.dots.y);
}

TEST(Review, ScenesStayInsideAndTappableBoxesAreLargeAndApart) {
  for (const std::string& name : scenes::reviewSceneNames()) {
    auto sc = scenes::makeReviewScene(name);
    ASSERT_TRUE(sc) << name;
    RecordCanvas canvas;
    ReviewLayout l;
    scenes::drawReviewScene(*sc, canvas, &l);
    EXPECT_TRUE(canvas.inside(scenes::X4PRO_AREA)) << name;
    std::vector<Box> taps{l.rail.back, l.kind};
    if (l.hasActions) {
      for (const Box& b : l.action) {
        if (!b.empty()) taps.push_back(b);
      }
    }
    for (size_t i = 0; i < taps.size(); ++i) {
      EXPECT_GE(taps[i].w, TOUCH_MIN) << name << " " << i;
      EXPECT_GE(taps[i].h, TOUCH_MIN) << name << " " << i;
      EXPECT_TRUE(scenes::X4PRO_AREA.encloses(taps[i])) << name;
      for (size_t j = i + 1; j < taps.size(); ++j) EXPECT_FALSE(taps[i].overlaps(taps[j])) << name << " " << i << j;
    }
    // Every text under the rail lies in the text box, the dots or the buttons.
    for (const auto& op : canvas.ops()) {
      if (op.kind != RecordCanvas::Kind::Text || op.box.y < l.body.y) continue;
      const bool ok = l.text.encloses(op.box) || l.dots.encloses(op.box);
      EXPECT_TRUE(ok) << name << ": " << op.text;
    }
  }
}

TEST(Review, ScenesDrawTheirMarks) {
  auto first = scenes::makeReviewScene("review-diff-1");
  RecordCanvas c;
  ReviewLayout l;
  scenes::drawReviewScene(*first, c, &l);
  EXPECT_EQ(first->view.pages, 2);
  const auto texts = c.texts();
  const auto has = [&](const std::string& t) {
    for (const auto& s : texts) {
      if (s == t) return true;
    }
    return false;
  };
  EXPECT_TRUE(has("src/net/retry.rs"));
  EXPECT_TRUE(has("41"));
  EXPECT_TRUE(has("9"));
  EXPECT_TRUE(has("+19 -2"));
  EXPECT_TRUE(has("31s"));
  // The last page holds allow and deny; cleared, they are hatched and nothing hits them.
  auto last = scenes::makeReviewScene("review-diff-last");
  RecordCanvas c2;
  scenes::drawReviewScene(*last, c2, &l);
  EXPECT_EQ(hitReview(l, last->view, l.action[0].x + 4, l.action[0].y + 4), ReviewHit::Allow);
  EXPECT_EQ(hitReview(l, last->view, l.action[1].x + 4, l.action[1].y + 4), ReviewHit::Deny);
  // Deny at the left, Allow (a hold) at the right, where a thumb pages: a stray tap sends nothing.
  EXPECT_LT(l.action[1].x, l.action[0].x);
  EXPECT_GT(l.action[0].right(), l.body.x + l.body.w * 2 / 3);
  EXPECT_EQ(hitReview(l, last->view, l.action[0].right() - 4, l.action[0].y + 4), ReviewHit::Allow);
  // Allow, a hold, carries the hold mark inside its box.
  bool mark = false;
  for (const auto& op : c2.ops()) mark |= op.glyph == &agentglyph::hold20 && l.action[0].encloses(op.box);
  EXPECT_TRUE(mark);
  auto cleared = scenes::makeReviewScene("review-cleared");
  RecordCanvas c3;
  scenes::drawReviewScene(*cleared, c3, &l);
  EXPECT_EQ(hitReview(l, cleared->view, l.action[0].x + 4, l.action[0].y + 4), ReviewHit::None);
  bool hatched = false;
  for (const auto& op : c3.ops()) hatched |= op.kind == RecordCanvas::Kind::Hatch;
  EXPECT_TRUE(hatched);
}

TEST(Review, Hits) {
  auto sc = scenes::makeReviewScene("review-diff-1");
  RecordCanvas c;
  ReviewLayout l;
  scenes::drawReviewScene(*sc, c, &l);
  const ReviewView& v = sc->view;
  EXPECT_EQ(hitReview(l, v, l.rail.back.x + 2, l.rail.back.y + 2), ReviewHit::Back);
  EXPECT_EQ(hitReview(l, v, l.kind.x + 2, l.kind.y + 2), ReviewHit::Kind);
  EXPECT_EQ(hitReview(l, v, l.body.x + 10, l.body.y + 300), ReviewHit::Prev);
  EXPECT_EQ(hitReview(l, v, l.body.right() - 10, l.body.y + 300), ReviewHit::Next);
  // Not the last page: where the buttons will be, a tap turns the page.
  EXPECT_EQ(hitReview(l, v, l.action[0].x + 200, l.action[0].y + 4), ReviewHit::Next);
}

TEST(Review, Hashes) {
  auto a = scenes::makeReviewScene("review-diff-1");
  auto b = scenes::makeReviewScene("review-diff-1");
  RecordCanvas c;
  scenes::drawReviewScene(*a, c);
  scenes::drawReviewScene(*b, c);
  EXPECT_EQ(urgentHash(a->view), urgentHash(b->view));
  EXPECT_EQ(allHash(a->view), allHash(b->view));
  // A page turn, a hold that armed, the seconds left: drawn, never urgent.
  ReviewView v = a->view;
  v.page = 1;
  EXPECT_EQ(urgentHash(v), urgentHash(a->view));
  EXPECT_NE(allHash(v), allHash(a->view));
  v = a->view;
  v.armed = ReviewButton::Allow;
  EXPECT_EQ(urgentHash(v), urgentHash(a->view));
  EXPECT_NE(allHash(v), allHash(a->view));
  v = a->view;
  v.leftS = 3;
  EXPECT_NE(allHash(v), allHash(a->view));
  // The text arriving and the request clearing are urgent.
  v = a->view;
  v.state = ReviewState::Loading;
  EXPECT_NE(urgentHash(v), urgentHash(a->view));
  v = a->view;
  v.cleared = true;
  EXPECT_NE(urgentHash(v), urgentHash(a->view));
}

// Audit P1-17: removed lines are not struck through; the hollow bar marks them.
TEST(Review, RemovedLinesAreNotStruck) {
  auto sc = scenes::makeReviewScene("review-diff-1");
  RecordCanvas c;
  ReviewLayout l;
  scenes::drawReviewScene(*sc, c, &l);
  const auto& ops = c.ops();
  for (size_t i = 0; i + 1 < ops.size(); ++i) {
    if (ops[i].kind != RecordCanvas::Kind::Text) continue;
    const auto& next = ops[i + 1];
    EXPECT_FALSE(next.kind == RecordCanvas::Kind::Fill && next.box.h == 1 && next.box.x == ops[i].box.x)
        << "a line through \"" << ops[i].text << "\"";
  }
}

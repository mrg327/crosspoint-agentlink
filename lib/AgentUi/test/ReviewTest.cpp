#include <AgentLink/Repaint.h>
#include <AgentUi/Focus.h>
#include <AgentUi/Review.h>
#include <AgentUi/Tokens.h>
#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <vector>

#include "FocusScenes.h"
#include "RecordCanvas.h"
#include "ReviewScenes.h"
#include "Scenes.h"

using namespace agentui;

namespace {

constexpr int WIDTH = 434;  // the X4 Pro's text box: the column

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

bool same(const Box& a, const Box& b) { return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h; }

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
    EXPECT_LE(REVIEW_GUTTER + s.indent + canvas.textWidth(Font::FineBold, w.rt->text + s.off, s.len), WIDTH) << i;
  }
  // Prose wraps between words, without indent.
  const Indexed p = index(scenes::REVIEW_MESSAGE, ReviewKind::Message);
  ASSERT_GT(p.rt->count, 8);
  for (int i = 0; i < p.rt->count; ++i) {
    const LineSpan& s = p.rt->spans[i];
    EXPECT_EQ(reviewLine(s), RL_PROSE);
    EXPECT_EQ(s.indent, 0);
    EXPECT_LE(canvas.textWidth(Font::Read, p.rt->text + s.off, s.len), WIDTH);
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
  // Code: 27 a page, 23 on a request's last page.
  EXPECT_EQ(reviewPages(0, 27, 23), 1);
  EXPECT_EQ(reviewPages(23, 27, 23), 1);
  EXPECT_EQ(reviewPages(24, 27, 23), 2);  // fits a page, not with the cells: they get one of their own
  EXPECT_EQ(reviewPages(50, 27, 23), 2);
  EXPECT_EQ(reviewPages(51, 27, 23), 3);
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
  // The last page's lines end above the notice line, every page's above the foot line; both are 32 px
  // and the code is Fine on 24, the prose Read on 40.
  v.kind = ReviewKind::Diff;
  v.actions = ReviewActions::Answer;
  layoutReview(area, v, l);
  EXPECT_EQ(l.lineH, agentui::PITCH_FINE);
  EXPECT_LE(l.text.y + l.perLast * l.lineH + agentui::UNIT, l.notice.y);
  EXPECT_LE(l.notice.bottom() + agentui::UNIT, l.action[0].y);
  EXPECT_LE(l.text.bottom() + agentui::UNIT - 1, l.foot.y);
  EXPECT_EQ(l.foot.bottom(), area.bottom());
  EXPECT_EQ(l.path.h, agentui::FOOT_H);
  EXPECT_EQ(l.foot.h, agentui::FOOT_H);
  EXPECT_EQ(l.path.y, l.head.head.bottom());
}

// The head is one font in every scene and the same boxes on every page: a diff's counts are on the
// path line, not in the head.
TEST(Review, TheHeadIsOneFontAndDoesNotMoveAsYouPage) {
  for (const std::string& name : scenes::reviewSceneNames()) {
    auto sc = scenes::makeReviewScene(name);
    RecordCanvas c;
    ReviewLayout l;
    scenes::drawReviewScene(*sc, c, &l);
    for (const auto& op : c.ops()) {
      if (op.kind != RecordCanvas::Kind::Text || !l.head.head.encloses(op.box)) continue;
      if (l.head.name.encloses(op.box)) {
        EXPECT_EQ(op.font, Font::Label) << name << ": " << op.text;
      } else {
        EXPECT_EQ(op.font, Font::Fine) << name << ": " << op.text;  // the countdown's tag
      }
    }
  }
  auto sc = scenes::makeReviewScene("review-diff-1");
  RecordCanvas a, b;
  ReviewLayout la, lb;
  scenes::drawReviewScene(*sc, a, &la);
  sc->page = 1;
  scenes::drawReviewScene(*sc, b, &lb);
  const auto headOps = [](const RecordCanvas& c, const ReviewLayout& l) {
    std::vector<std::string> out;
    for (const auto& op : c.ops()) {
      if (l.head.head.encloses(op.box) || l.path.encloses(op.box)) {
        out.push_back(op.text + "@" + std::to_string(op.box.x) + "," + std::to_string(op.box.y));
      }
    }
    return out;
  };
  EXPECT_EQ(headOps(a, la), headOps(b, lb));
}

TEST(Review, ScenesStayInsideAndTappableBoxesAreLargeAndApart) {
  for (const std::string& name : scenes::reviewSceneNames()) {
    auto sc = scenes::makeReviewScene(name);
    ASSERT_TRUE(sc) << name;
    RecordCanvas canvas;
    ReviewLayout l;
    scenes::drawReviewScene(*sc, canvas, &l);
    EXPECT_TRUE(canvas.inside(scenes::X4PRO_AREA)) << name;
    std::vector<Box> taps{l.head.back};
    if (reviewCells(l, sc->view)) {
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
    // Every text under the head lies in the path line, the text box, the foot line or a cell.
    const Box& foot = reviewFoot(l, sc->view);
    for (const auto& op : canvas.ops()) {
      if (op.kind != RecordCanvas::Kind::Text || op.box.y < l.body.y) continue;
      const bool cells = reviewCells(l, sc->view);
      const bool ok = l.path.encloses(op.box) || l.text.encloses(op.box) || foot.encloses(op.box) ||
                      (cells && (l.action[0].encloses(op.box) || l.action[1].encloses(op.box)));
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
  const auto has = [](const RecordCanvas& rc, const std::string& t, const Box& in) {
    for (const auto& op : rc.ops()) {
      if (op.kind == RecordCanvas::Kind::Text && op.text == t && in.encloses(op.box)) return true;
    }
    return false;
  };
  EXPECT_TRUE(has(c, "src/net/retry.rs", l.path));
  EXPECT_TRUE(has(c, "+19 -2", l.path));
  EXPECT_TRUE(has(c, "41", l.text));
  EXPECT_TRUE(has(c, "9", l.text));
  EXPECT_TRUE(has(c, "45s", l.head.timer));
  // The last page holds Deny and Allow; Allow, a hold, carries the hold mark inside its box.
  auto last = scenes::makeReviewScene("review-diff-last");
  RecordCanvas c2;
  scenes::drawReviewScene(*last, c2, &l);
  EXPECT_EQ(hitReview(l, last->view, l.action[0].x + 4, l.action[0].y + 4), ReviewHit::Allow);
  EXPECT_EQ(hitReview(l, last->view, l.action[1].x + 4, l.action[1].y + 4), ReviewHit::Deny);
  bool mark = false;
  for (const auto& op : c2.ops()) mark |= op.glyph == &agentglyph::hold24 && l.action[0].encloses(op.box);
  EXPECT_TRUE(mark);
  // Answered elsewhere: no cells, nothing hits where they were, the monitor with a check and one line.
  auto cleared = scenes::makeReviewScene("review-cleared");
  RecordCanvas c3;
  scenes::drawReviewScene(*cleared, c3, &l);
  EXPECT_FALSE(reviewCells(l, cleared->view));
  for (const Box& b : l.action) {
    const ReviewHit h = hitReview(l, cleared->view, b.x + 4, b.y + 4);
    EXPECT_TRUE(h == ReviewHit::Next || h == ReviewHit::Prev);
  }
  bool check = false, cell = false, line = false;
  for (const auto& op : c3.ops()) {
    check |= op.glyph == &agentglyph::monitor_ok24 && l.notice.encloses(op.box);
    cell |= op.kind == RecordCanvas::Kind::RoundFrame && op.box.h == agentui::CELL_H;
    line |= op.kind == RecordCanvas::Kind::Text && op.font == Font::Label && l.notice.encloses(op.box);
  }
  EXPECT_TRUE(check);
  EXPECT_FALSE(cell);
  EXPECT_TRUE(line);
  // The link lost: the lost band, no cells.
  auto lost = scenes::makeReviewScene("review-lost");
  RecordCanvas c4;
  scenes::drawReviewScene(*lost, c4, &l);
  EXPECT_FALSE(reviewCells(l, lost->view));
  bool band = false;
  for (const auto& op : c4.ops()) band |= op.kind == RecordCanvas::Kind::Hatch && op.box.y == l.head.head.bottom();
  EXPECT_TRUE(band);
}

// Deny's and Allow's boxes on Review's last page are those of the Request page: the answers are where
// the hand learned them (REFINE.md 6.8). Deny left, Allow (a hold) right, where a thumb pages (audit P0-2).
TEST(Review, DenyAndAllowAreInTheRequestPagesBoxes) {
  auto focus = scenes::makeFocusScene("focus-request-diff");
  ASSERT_TRUE(focus);
  RecordCanvas fc;
  FocusLayout fl;
  focus->view.sheet = false;
  scenes::drawFocusScene(*focus, fc, &fl);
  int deny = -1, allow = -1;
  for (int i = 0; i < focus->view.actCount; ++i) {
    if (focus->view.acts[i].act == FocusAct::Deny) deny = i;
    if (focus->view.acts[i].act == FocusAct::Allow) allow = i;
  }
  ASSERT_GE(deny, 0);
  ASSERT_GE(allow, 0);
  for (const char* name : {"review-diff-last", "review-text", "review-refused", "review-hint"}) {
    auto sc = scenes::makeReviewScene(name);
    RecordCanvas c;
    ReviewLayout l;
    scenes::drawReviewScene(*sc, c, &l);
    SCOPED_TRACE(name);
    EXPECT_TRUE(same(l.action[1], fl.acts[deny]));
    EXPECT_TRUE(same(l.action[0], fl.acts[allow]));
    EXPECT_LT(l.action[1].x, l.action[0].x);
    EXPECT_GT(l.action[0].right(), l.body.x + l.body.w * 2 / 3);
    // Equal weight: two 2 px cells with 48 px glyphs, no black at rest, no More between them.
    int frames = 0, answers = 0;
    for (const auto& op : c.ops()) {
      if (op.kind == RecordCanvas::Kind::RoundFrame && op.box.h == agentui::CELL_H) {
        ++frames;
        EXPECT_EQ(op.weight, agentui::W_LINE);
      }
      if (op.kind == RecordCanvas::Kind::RoundFill && op.box.h == agentui::CELL_H) ADD_FAILURE() << "a black cell";
      answers += op.glyph == &agentglyph::check48 || op.glyph == &agentglyph::cross48 ? 1 : 0;
    }
    EXPECT_EQ(frames, 2);
    EXPECT_EQ(answers, 2);
  }
}

// Audit P0-2: no press for TOUCH_SETTLE_MS (500 ms) after the paint that turned to the last page. The
// turn changes what a tap there would hit (Next becomes Allow), so the activity arms its guard with
// that paint, and the guard keeps every touch off until the paint is on the panel and settled.
TEST(Review, TheLastPageTakesNoPressFor500MsAfterTheTurn) {
  EXPECT_EQ(agentlink::TOUCH_SETTLE_MS, 500u);
  auto sc = scenes::makeReviewScene("review-diff-1");
  RecordCanvas c;
  ReviewLayout l;
  scenes::drawReviewScene(*sc, c, &l);
  ASSERT_EQ(sc->view.pages, 2);
  const Box allow = l.bar.slots[static_cast<int>(agentui::Slot::Right)];
  const Box deny = l.bar.slots[static_cast<int>(agentui::Slot::Left)];
  EXPECT_FALSE(reviewCells(l, sc->view));
  EXPECT_EQ(hitReview(l, sc->view, allow.x + 8, allow.y + 8), ReviewHit::Next);
  EXPECT_EQ(hitReview(l, sc->view, deny.x + 8, deny.y + 8), ReviewHit::Prev);
  ReviewView v = sc->view;
  v.page = 1;
  EXPECT_TRUE(reviewCells(l, v));
  EXPECT_EQ(hitReview(l, v, allow.x + 8, allow.y + 8), ReviewHit::Allow);

  agentlink::TouchGuard guard;
  guard.arm();  // the paint of the last page
  const uint32_t seq = guard.drawing();
  EXPECT_FALSE(guard.live(1000));  // asked for, not yet on the panel
  guard.shown(seq, 2000);
  EXPECT_FALSE(guard.live(2000 + agentlink::TOUCH_SETTLE_MS - 1));
  EXPECT_TRUE(guard.live(2000 + agentlink::TOUCH_SETTLE_MS));
}

// A message's last page: Type at the left and On PC at the right, each a cell with its whole word.
TEST(Review, AMessageKeepsTypeAndOnPc) {
  auto sc = scenes::makeReviewScene("review-message-last");
  RecordCanvas c;
  ReviewLayout l;
  scenes::drawReviewScene(*sc, c, &l);
  EXPECT_EQ(hitReview(l, sc->view, l.action[0].x + 4, l.action[0].y + 4), ReviewHit::Keys);
  EXPECT_EQ(hitReview(l, sc->view, l.action[1].x + 4, l.action[1].y + 4), ReviewHit::OnPc);
  EXPECT_LT(l.action[0].x, l.action[1].x);
  bool type = false, pc = false;
  for (const auto& op : c.ops()) {
    type |= op.text == "Type" && l.action[0].encloses(op.box);
    pc |= op.text == "On PC" && l.action[1].encloses(op.box);
  }
  EXPECT_TRUE(type);
  EXPECT_TRUE(pc);
  // Without a keyboard path Type is absent and its slot hits nothing of its own.
  ReviewView v = sc->view;
  v.keys = false;
  layoutReview(scenes::X4PRO_AREA, v, l);
  EXPECT_TRUE(l.action[0].empty());
  const Box left = l.bar.slots[static_cast<int>(agentui::Slot::Left)];
  EXPECT_EQ(hitReview(l, v, left.x + 4, left.y + 4), ReviewHit::Prev);
}

TEST(Review, Hits) {
  auto sc = scenes::makeReviewScene("review-diff-1");
  RecordCanvas c;
  ReviewLayout l;
  scenes::drawReviewScene(*sc, c, &l);
  const ReviewView& v = sc->view;
  EXPECT_EQ(hitReview(l, v, l.head.back.x + 2, l.head.back.y + 2), ReviewHit::Back);
  EXPECT_EQ(hitReview(l, v, l.body.x + 10, l.body.y + 300), ReviewHit::Prev);
  EXPECT_EQ(hitReview(l, v, l.body.right() - 10, l.body.y + 300), ReviewHit::Next);
  // Not the last page: where the cells will be, a tap turns the page.
  EXPECT_EQ(hitReview(l, v, l.action[0].x + 4, l.action[0].y + 4), ReviewHit::Next);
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

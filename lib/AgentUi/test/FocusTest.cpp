// Focus's shell and Request page (REFINE.md 6.5): the head, the zones, the bar of three slots, the
// sheet, and the answer safety of 6.12 (audit P0-1 to P0-4, the user test's fixes) on that layout.
#include <AgentLink/Repaint.h>
#include <AgentUi/Focus.h>
#include <AgentUi/Tokens.h>
#include <gtest/gtest.h>

#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "DeckScenes.h"
#include "FocusScenes.h"
#include "RecordCanvas.h"
#include "ReviewScenes.h"
#include "Scenes.h"

using namespace agentui;

namespace agentui {
bool operator==(const Box& a, const Box& b) { return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h; }
}  // namespace agentui

namespace {

struct Tap {
  std::string what;
  Box box;
};

bool request(const FocusView& v) { return v.leaf == FocusLeaf::Request && v.hasRequest; }

// Everything a finger can act on in this layout.
std::vector<Tap> taps(const FocusLayout& l, const FocusView& v) {
  std::vector<Tap> out;
  if (!(v.sheet && l.sheet.count > 0)) {
    out.push_back({"back", l.head.back});
    if (l.pageCount > 1) out.push_back({"dots", l.head.dots});
    if (!l.pill.empty()) out.push_back({"pill", l.pill});
    if (!l.qpill.empty()) out.push_back({"qpill", l.qpill});
  }
  for (int i = 0; i < v.actCount; ++i) {
    if (!l.acts[i].empty()) out.push_back({"act" + std::to_string(i), l.acts[i]});
  }
  if (request(v) && !v.sheet && v.content != FocusContent::None && !l.content.empty()) {
    out.push_back({"content", l.content});
  }
  return out;
}

// The act of `kind` (-1: none).
int actOf(const FocusView& v, const FocusAct kind) {
  for (int i = 0; i < v.actCount; ++i) {
    if (v.acts[i].act == kind) return i;
  }
  return -1;
}

bool onSheet(const FocusView& v, const FocusAct a) {
  return a == FocusAct::Always || a == FocusAct::OnPc || a == FocusAct::Review ||
         (a == FocusAct::Dismiss && actOf(v, FocusAct::Deny) >= 0);
}

// The checks every layout must pass: inside the area, the zones of 6.5, 6.6 or 6.7 in their place,
// tappable boxes at least TOUCH_MIN and apart, every act of the page shown with a box (the sheet's
// only while it is open).
void checkLayout(const std::string& name, const FocusLayout& l, const FocusView& v, const Box& area) {
  SCOPED_TRACE(name);
  const Box zones[] = {l.head.head, l.leaf,   l.titleRow, l.note,     l.block,     l.notice,    l.bar.bar,
                       focusEar(l), l.pill,   l.qpill,    l.question, l.content,   l.text,      l.state,
                       l.job,       l.queued, l.rule,     l.grid,     l.trailFoot, l.head.timer};
  for (const Box& z : zones) {
    if (z.empty()) continue;
    EXPECT_TRUE(area.encloses(z)) << z.x << "," << z.y << " " << z.w << "x" << z.h;
  }
  // REFINE.md 6.5 and 6.6: y from the top of the screen area.
  EXPECT_EQ(l.head.head.h, agentui::HEAD_H);
  EXPECT_EQ(l.titleRow.y - area.y, 64);
  EXPECT_EQ(l.titleRow.bottom() - area.y, 120);
  EXPECT_EQ(l.note.bottom() - area.y, 152);
  if (!l.state.empty()) {
    EXPECT_EQ(l.state.y - area.y, 64);
    EXPECT_EQ(l.state.bottom() - area.y, 136);
    EXPECT_EQ(l.block.y - area.y, 144);
  } else {
    EXPECT_EQ(l.block.y - area.y, 160);
  }
  EXPECT_EQ(l.block.bottom() - area.y, 668);
  EXPECT_EQ(l.notice.y - area.y, 676);
  EXPECT_EQ(l.notice.bottom() - area.y, 708);
  EXPECT_EQ(l.bar.bar.y - area.y, 716);
  EXPECT_EQ(l.bar.bar.bottom(), area.bottom());
  const std::vector<Tap> t = taps(l, v);
  for (size_t i = 0; i < t.size(); ++i) {
    EXPECT_TRUE(area.encloses(t[i].box)) << t[i].what;
    EXPECT_GE(t[i].box.w < t[i].box.h ? t[i].box.w : t[i].box.h, TOUCH_MIN) << t[i].what;
    for (size_t j = i + 1; j < t.size(); ++j) {
      EXPECT_FALSE(t[i].box.overlaps(t[j].box)) << t[i].what << " and " << t[j].what;
    }
  }
  if (!l.content.empty()) {
    EXPECT_TRUE(l.block.encloses(l.content));
    EXPECT_TRUE(l.content.encloses(l.text));
    EXPECT_TRUE(l.block.encloses(focusEar(l)));
  }
  if (!request(v) || v.handed) return;
  bool rows = false;
  for (int i = 0; i < v.actCount; ++i) rows = rows || onSheet(v, v.acts[i].act);
  for (int i = 0; i < v.actCount; ++i) {
    const FocusActView& a = v.acts[i];
    if ((a.act == FocusAct::Toggle || a.act == FocusAct::Answer) && (a.a != v.qIndex || focusSummary(v))) {
      EXPECT_TRUE(l.acts[i].empty()) << "act " << i;  // another question's rows
      continue;
    }
    if (a.act == FocusAct::More && !rows) {
      EXPECT_TRUE(l.acts[i].empty()) << "act " << i;  // More only when the sheet has a row
      continue;
    }
    if (v.sheet && rows) {
      EXPECT_EQ(l.acts[i].empty(), !onSheet(v, a.act)) << "act " << i;
      if (!l.acts[i].empty()) EXPECT_TRUE(l.sheet.sheet.encloses(l.acts[i])) << "act " << i;
    } else {
      EXPECT_EQ(l.acts[i].empty(), onSheet(v, a.act)) << "act " << i;
    }
  }
}

std::unique_ptr<scenes::FocusScene> scene(const std::string& name) {
  auto sc = scenes::makeFocusScene(name);
  EXPECT_NE(sc, nullptr) << name;
  return sc;
}

Box mid(const Box& b) { return Box{b.x + b.w / 2, b.y + b.h / 2, 1, 1}; }

std::vector<std::string> requestScenes() {
  std::vector<std::string> out;
  for (const std::string& name : scenes::focusSceneNames()) {
    auto sc = scene(name);
    if (request(sc->view)) out.push_back(name);
  }
  return out;
}

bool says(const RecordCanvas& c, const std::string& t) {
  for (const auto& op : c.ops())
    if (op.kind == RecordCanvas::Kind::Text && op.text == t) return true;
  return false;
}

}  // namespace

TEST(Focus, EverySceneLaysOutAndDrawsInside) {
  for (const std::string& name : scenes::focusSceneNames()) {
    auto sc = scene(name);
    RecordCanvas canvas;
    FocusLayout l;
    scenes::drawFocusScene(*sc, canvas, &l);
    checkLayout(name, l, sc->view, scenes::X4PRO_AREA);
    EXPECT_TRUE(canvas.inside(scenes::X4PRO_AREA)) << name;
    EXPECT_FALSE(canvas.ops().empty()) << name;
  }
}

// Every approval board rebuild() can make, with and without a note, the sheet open and closed.
TEST(Focus, EveryApprovalVariant) {
  const FocusAct optional[] = {FocusAct::Always, FocusAct::Dismiss, FocusAct::OnPc, FocusAct::Review};
  for (int mask = 0; mask < 64; ++mask) {
    for (const bool note : {false, true}) {
      for (const bool open : {false, true}) {
        FocusView v;
        v.leaf = FocusLeaf::Request;
        v.hasRequest = true;
        v.variant = FocusVariant::Approval;
        v.content = FocusContent::Text;
        v.sheet = open;
        if (note) snprintf(v.note, sizeof(v.note), "%s", "a note");
        if (mask & 16) scenes::addAct(v, FocusAct::Allow);
        if (mask & 32) scenes::addAct(v, FocusAct::Deny);
        for (int k = 0; k < 4; ++k) {
          if (mask & (1 << k)) scenes::addAct(v, optional[k]);
        }
        scenes::addAct(v, FocusAct::More);
        for (const bool paged : {true, false}) {
          v.paged = paged;
          FocusLayout l;
          layoutFocus(scenes::X4PRO_AREA, v, l);
          checkLayout("approval " + std::to_string(mask) + (note ? " note" : "") + (open ? " sheet" : "") +
                          (paged ? "" : " only"),
                      l, v, scenes::X4PRO_AREA);
        }
      }
    }
  }
}

// An act the request does not offer has no cell and no hit box: its slot stays empty, nothing moves.
TEST(Focus, AnAbsentActHasNoHitBox) {
  FocusLayout full;
  {
    FocusView v;
    v.leaf = FocusLeaf::Request;
    v.hasRequest = true;
    scenes::addAct(v, FocusAct::Allow);
    scenes::addAct(v, FocusAct::Deny);
    scenes::addAct(v, FocusAct::OnPc);
    scenes::addAct(v, FocusAct::More);
    layoutFocus(scenes::X4PRO_AREA, v, full);
  }
  for (int mask = 0; mask < 8; ++mask) {
    FocusView v;
    v.leaf = FocusLeaf::Request;
    v.hasRequest = true;
    if (mask & 1) scenes::addAct(v, FocusAct::Deny);
    if (mask & 2) scenes::addAct(v, FocusAct::OnPc);
    if (mask & 4) scenes::addAct(v, FocusAct::Allow);
    scenes::addAct(v, FocusAct::More);
    FocusLayout l;
    layoutFocus(scenes::X4PRO_AREA, v, l);
    for (int s = 0; s < agentui::BAR_SLOTS; ++s) {
      const Box slot = l.bar.slots[s];
      EXPECT_EQ(slot, full.bar.slots[s]);  // no cell moves
      int index = -1;
      const FocusHit hit = hitFocus(l, v, slot.x + slot.w / 2, slot.y + slot.h / 2, &index);
      const bool present = (mask >> s) & 1;
      EXPECT_EQ(hit == FocusHit::Act, present) << "mask " << mask << " slot " << s;
      if (present) EXPECT_EQ(l.acts[index], slot);
      // No act has a box in an empty slot.
      for (int i = 0; !present && i < v.actCount; ++i) EXPECT_FALSE(l.acts[i].overlaps(slot)) << "mask " << mask;
    }
  }
}

// Deny and Allow have equal weight: equal boxes, 2 px frames, 48 px glyphs, no black at rest. Deny is
// left, Allow (a hold) right (audit P0-2).
TEST(Focus, DenyAndAllowAreEqualInEveryRequestScene) {
  int pairs = 0;
  for (const std::string& name : requestScenes()) {
    auto sc = scene(name);
    RecordCanvas c;
    FocusLayout l;
    sc->view.sheet = false;
    scenes::drawFocusScene(*sc, c, &l);
    const int deny = actOf(sc->view, FocusAct::Deny);
    const int allow = actOf(sc->view, FocusAct::Allow);
    if (deny < 0 || allow < 0 || sc->view.lost) continue;
    ++pairs;
    SCOPED_TRACE(name);
    const Box d = l.acts[deny];
    const Box a = l.acts[allow];
    EXPECT_EQ(d.w, a.w);
    EXPECT_EQ(d.h, a.h);
    EXPECT_EQ(d.y, a.y);
    EXPECT_EQ(d.h, agentui::CELL_H);
    EXPECT_LT(d.x, a.x);
    EXPECT_EQ(d.x, agentui::column(scenes::X4PRO_AREA).x);
    EXPECT_EQ(a.right(), agentui::column(scenes::X4PRO_AREA).right());
    int frames = 0;
    for (const auto& op : c.ops()) {
      if (op.box == d || op.box == a) {
        EXPECT_NE(op.kind, RecordCanvas::Kind::RoundFill) << "a black answer at rest";
        if (op.kind == RecordCanvas::Kind::RoundFrame) {
          EXPECT_EQ(op.weight, agentui::W_LINE);
          ++frames;
        }
      }
      if (op.kind == RecordCanvas::Kind::Glyph && (d.encloses(op.box) || a.encloses(op.box)) &&
          op.glyph->size >= agentui::GLYPH_M) {
        EXPECT_EQ(op.glyph->size, agentui::GLYPH_L);
      }
    }
    EXPECT_EQ(frames, 2);
  }
  EXPECT_GE(pairs, 5);
}

TEST(Focus, OptionsAndNotices) {
  for (int n = 1; n <= static_cast<int>(agentlink::MAX_OPTS); ++n) {
    for (const bool note : {false, true}) {
      FocusView v;
      v.leaf = FocusLeaf::Request;
      v.hasRequest = true;
      v.variant = FocusVariant::Options;
      v.waitCount = 2;
      if (note) snprintf(v.note, sizeof(v.note), "%s", "a note");
      for (int i = 0; i < n; ++i) scenes::addAct(v, FocusAct::Option, "Yes", static_cast<uint8_t>(i));
      scenes::addAct(v, FocusAct::Dismiss);
      scenes::addAct(v, FocusAct::OnPc);
      scenes::addAct(v, FocusAct::Review);
      scenes::addAct(v, FocusAct::More);
      FocusLayout l;
      layoutFocus(scenes::X4PRO_AREA, v, l);
      checkLayout("options " + std::to_string(n), l, v, scenes::X4PRO_AREA);
      // Option rows of 56 px in the content block, the text above them.
      for (int i = 0; i < n; ++i) {
        EXPECT_EQ(l.acts[i].h, FOCUS_OPTION_H);
        EXPECT_TRUE(l.block.encloses(l.acts[i]));
        EXPECT_LE(l.content.bottom(), l.acts[i].y);
      }
      EXPECT_EQ(l.acts[n], l.bar.slots[0]);  // Dismiss, with no Deny, takes the left cell
    }
  }
  FocusView v;
  v.leaf = FocusLeaf::Request;
  v.hasRequest = true;
  v.variant = FocusVariant::Notice;
  scenes::addAct(v, FocusAct::Dismiss);
  scenes::addAct(v, FocusAct::OnPc);
  scenes::addAct(v, FocusAct::More);
  FocusLayout l;
  layoutFocus(scenes::X4PRO_AREA, v, l);
  checkLayout("notice", l, v, scenes::X4PRO_AREA);
  EXPECT_EQ(l.acts[0], l.bar.slots[0]);
  EXPECT_TRUE(l.acts[1].empty());  // on the sheet
  EXPECT_EQ(l.acts[2], l.bar.slots[1]);
}

// focusRequestFrom() carries the shown question's multi-select flag and option descriptions (proto
// 0.32's d): the activity has no other way to read them for an always-pure-renderer FocusView.
TEST(Focus, FocusRequestFromCarriesMultiAndDescriptions) {
  agentlink::Attention a{};
  a.rid = 1;
  a.questionCount = 1;
  agentlink::Question& q = a.questions[0];
  q.multi = true;
  q.optCount = 2;
  snprintf(q.opts[0], sizeof(q.opts[0]), "A");
  snprintf(q.opts[1], sizeof(q.opts[1]), "B");
  if (agentlink::QUESTION_DESC_CAP > 1) snprintf(q.descs[0], sizeof(q.descs[0]), "first");
  FocusView v;
  focusRequestFrom(a, nullptr, nullptr, AL_PRIVACY_FULL, 0, 0, v);
  EXPECT_TRUE(v.qMulti);
  if (agentlink::QUESTION_DESC_CAP > 1) {
    EXPECT_STREQ(v.optDescs[0], "first");
  }
  EXPECT_STREQ(v.optDescs[1], "");  // no description: empty, not stale from another question

  q.multi = false;
  FocusView single;
  focusRequestFrom(a, nullptr, nullptr, AL_PRIVACY_FULL, 0, 0, single);
  EXPECT_FALSE(single.qMulti);
}

// Issue #9: a form header keeps all 16 bytes the daemon sends ("Q1 Очень…"), and a question
// without one shows its text cut with an ellipsis, never silently.
TEST(Focus, FormHeadersKeepTheirEllipsis) {
  agentlink::Attention a{};
  a.rid = 1;
  a.questionCount = 2;
  snprintf(a.questions[0].header, sizeof(a.questions[0].header), "%s",
           "Q1 \xD0\x9E\xD1\x87\xD0\xB5\xD0\xBD\xD1\x8C\xE2\x80\xA6");
  snprintf(a.questions[1].text, sizeof(a.questions[1].text), "%s",
           "Which of these many options would you like to choose today?");
  FocusView v;
  focusRequestFrom(a, nullptr, nullptr, AL_PRIVACY_FULL, 0, 0, v);
  EXPECT_STREQ(v.qHeads[0], a.questions[0].header);
  const std::string second = v.qHeads[1];
  ASSERT_GE(second.size(), 3u);
  EXPECT_EQ(second.substr(second.size() - 3), "\xE2\x80\xA6");
}

// An Answer act (a Text/Number box, or Choice/Bool's "Other" row) shares Toggle's placement: shown
// only on its own question, hidden elsewhere (including the summary).
TEST(Focus, AnswerActSharesToggleRowPlacement) {
  FocusView v;
  v.leaf = FocusLeaf::Request;
  v.hasRequest = true;
  v.variant = FocusVariant::Form;
  v.qCount = 2;
  v.qIndex = 0;
  scenes::addAct(v, FocusAct::Toggle, "A", 0, 0);
  scenes::addAct(v, FocusAct::Answer, "Other", 0);
  scenes::addAct(v, FocusAct::Toggle, "C", 1, 0);
  scenes::addAct(v, FocusAct::Answer, "42", 1);
  scenes::addAct(v, FocusAct::OnPc);
  FocusLayout l;
  layoutFocus(scenes::X4PRO_AREA, v, l);
  checkLayout("answer-q0", l, v, scenes::X4PRO_AREA);
  EXPECT_FALSE(l.acts[0].empty());  // question 0's Toggle
  EXPECT_FALSE(l.acts[1].empty());  // question 0's Answer (Other)
  EXPECT_TRUE(l.acts[2].empty());   // question 1's Toggle: not shown
  EXPECT_TRUE(l.acts[3].empty());   // question 1's Answer: not shown

  v.qIndex = 1;
  layoutFocus(scenes::X4PRO_AREA, v, l);
  checkLayout("answer-q1", l, v, scenes::X4PRO_AREA);
  EXPECT_TRUE(l.acts[0].empty());
  EXPECT_TRUE(l.acts[1].empty());
  EXPECT_FALSE(l.acts[2].empty());
  EXPECT_FALSE(l.acts[3].empty());
}

// Choice/Bool rows draw their pick as a shape (a circle for single-select, a square for multi), not a
// glyph: the font has no radio/checkbox character.
TEST(Focus, TogglePickIsDrawnAsAShapeNotAGlyph) {
  for (const bool multi : {false, true}) {
    FocusView v;
    v.leaf = FocusLeaf::Request;
    v.hasRequest = true;
    v.variant = FocusVariant::Question;
    v.qCount = 1;
    v.qIndex = 0;
    v.qMulti = multi;
    v.question[0] = '\0';
    scenes::addAct(v, FocusAct::Toggle, "Yes", 0, 0, true);
    scenes::addAct(v, FocusAct::Toggle, "No", 0, 1, false);
    scenes::addAct(v, FocusAct::OnPc);
    FocusLayout l;
    layoutFocus(scenes::X4PRO_AREA, v, l);
    RecordCanvas c;
    drawFocus(c, l, v);
    bool sawGlyphInRow = false;
    bool sawMarkShape = false;
    for (const auto& op : c.ops()) {
      if (op.kind == RecordCanvas::Kind::Glyph && (l.acts[0].encloses(op.box) || l.acts[1].encloses(op.box))) {
        sawGlyphInRow = true;
      }
      if ((op.kind == RecordCanvas::Kind::Frame || op.kind == RecordCanvas::Kind::RoundFrame ||
           op.kind == RecordCanvas::Kind::Fill || op.kind == RecordCanvas::Kind::RoundFill) &&
          l.acts[0].encloses(op.box) && op.box.w <= GLYPH_S && op.box.h <= GLYPH_S) {
        sawMarkShape = true;
      }
    }
    EXPECT_FALSE(sawGlyphInRow) << (multi ? "multi" : "single");
    EXPECT_TRUE(sawMarkShape) << (multi ? "multi" : "single");
  }
}

// The summary shows a typed answer (Text/Number, or an unpicked-option "Other") in place of picks
// when there is one and no option is picked.
TEST(Focus, SummaryShowsATypedAnswerWhenThereIsNoPick) {
  FocusView v;
  v.leaf = FocusLeaf::Request;
  v.hasRequest = true;
  v.variant = FocusVariant::Form;
  v.qCount = 2;
  v.qIndex = 2;  // the summary page
  snprintf(v.qHeads[0], sizeof(v.qHeads[0]), "Port");
  snprintf(v.qHeads[1], sizeof(v.qHeads[1]), "Reason");
  scenes::addAct(v, FocusAct::Toggle, "3000", 0, 0, false);
  scenes::addAct(v, FocusAct::Answer, "A custom reason", 1, 0, true);
  FocusLayout l;
  layoutFocus(scenes::X4PRO_AREA, v, l);
  RecordCanvas c;
  drawFocus(c, l, v);
  EXPECT_TRUE(says(c, "A custom reason"));
}

// Forms of up to four questions of four options, each question shown in turn, and the summary.
TEST(Focus, EveryFormPage) {
  for (int questions = 1; questions <= static_cast<int>(agentlink::MAX_QUESTIONS); ++questions) {
    for (int q = 0; q <= questions; ++q) {
      if (q == questions && questions < 2) continue;  // a single question has no summary
      for (const bool send : {false, true}) {
        FocusView v;
        v.leaf = FocusLeaf::Request;
        v.hasRequest = true;
        v.variant = questions > 1 ? FocusVariant::Form : FocusVariant::Question;
        v.content = FocusContent::None;
        v.qCount = static_cast<uint8_t>(questions);
        v.qIndex = static_cast<uint8_t>(q);
        for (int i = 0; i < questions; ++i) {
          for (int o = 0; o < static_cast<int>(agentlink::MAX_QUESTION_OPTS); ++o) {
            scenes::addAct(v, FocusAct::Toggle, "opt", static_cast<uint8_t>(i), static_cast<uint8_t>(o));
          }
        }
        if (send) scenes::addAct(v, FocusAct::Send);
        scenes::addAct(v, FocusAct::OnPc);
        scenes::addAct(v, FocusAct::More);
        FocusLayout l;
        layoutFocus(scenes::X4PRO_AREA, v, l);
        checkLayout("form " + std::to_string(questions) + "/" + std::to_string(q), l, v, scenes::X4PRO_AREA);
        EXPECT_GE(l.question.h, agentui::PITCH_READ * 2);
        EXPECT_EQ(!l.qpill.empty(), questions > 1);
        // Send takes the right cell once offered; until then its slot is empty.
        const int s = actOf(v, FocusAct::Send);
        if (s >= 0) EXPECT_EQ(l.acts[s], l.bar.slots[2]);
      }
    }
  }
}

TEST(Focus, TheContentHoldsTwentyOneLinesOfFine) {
  for (const char* name : {"focus-request-diff", "focus-request-norule", "focus-request-command"}) {
    auto sc = scene(name);
    FocusLayout l;
    layoutFocus(scenes::X4PRO_AREA, sc->view, l);
    EXPECT_EQ(l.boxLines, 21) << name;
    EXPECT_EQ(l.lineH, agentui::PITCH_FINE) << name;
  }
  auto plan = scene("focus-request-plan");
  FocusLayout l;
  layoutFocus(scenes::X4PRO_AREA, plan->view, l);
  EXPECT_EQ(l.boxLines, 12);  // Read on 40
}

// The content is in the open: no frame round it.
TEST(Focus, TheContentHasNoFrame) {
  for (const char* name : {"focus-request-diff", "focus-request-norule", "focus-request-plan"}) {
    auto sc = scene(name);
    RecordCanvas c;
    FocusLayout l;
    scenes::drawFocusScene(*sc, c, &l);
    for (const auto& op : c.ops()) {
      const bool frame = op.kind == RecordCanvas::Kind::Frame || op.kind == RecordCanvas::Kind::RoundFrame;
      if (frame) EXPECT_FALSE(op.box.encloses(l.text)) << name;
    }
  }
}

TEST(Focus, TheBarHasThreeSlotsAndTheRestIsOnTheSheet) {
  auto sc = scene("focus-request-diff");
  FocusLayout l;
  layoutFocus(scenes::X4PRO_AREA, sc->view, l);
  // Allow, deny, always, on PC, review, more.
  ASSERT_EQ(sc->view.actCount, 6);
  EXPECT_EQ(l.acts[0], l.bar.slots[2]);  // Allow right
  EXPECT_EQ(l.acts[1], l.bar.slots[0]);  // Deny left
  EXPECT_EQ(l.acts[5], l.bar.slots[1]);  // More in the middle
  for (const int i : {2, 3, 4}) EXPECT_TRUE(l.acts[i].empty());
  EXPECT_EQ(l.sheet.count, 3);
  EXPECT_EQ(l.sheet.sheet.h, 264);  // the Always row is 104
  EXPECT_EQ(l.sheet.sheet.bottom(), scenes::X4PRO_AREA.bottom());
  EXPECT_EQ(l.sheet.rows[0].h, agentui::SHEET_TALL_H);
  EXPECT_EQ(l.leaf.y, scenes::X4PRO_AREA.y + agentui::HEAD_H);  // 56 px of chrome
  EXPECT_EQ(l.pageCount, 2);
  EXPECT_EQ(l.pageLeaf[l.page], FocusLeaf::Request);
  // The sheet open: its rows in their order, nothing under it.
  sc->view.sheet = true;
  layoutFocus(scenes::X4PRO_AREA, sc->view, l);
  EXPECT_EQ(l.acts[2], l.sheet.rows[0]);
  EXPECT_EQ(l.acts[3], l.sheet.rows[1]);
  EXPECT_EQ(l.acts[4], l.sheet.rows[2]);
  for (const int i : {0, 1, 5}) EXPECT_TRUE(l.acts[i].empty());
  // Without a sheet row there is no More.
  auto plain = scene("focus-request-norule");
  FocusView v = plain->view;
  v.actCount = 0;
  scenes::addAct(v, FocusAct::Allow);
  scenes::addAct(v, FocusAct::Deny);
  scenes::addAct(v, FocusAct::More);
  layoutFocus(scenes::X4PRO_AREA, v, l);
  EXPECT_TRUE(l.acts[2].empty());
  EXPECT_EQ(l.sheet.count, 0);
}

TEST(Focus, RequestOnlyHasNoDots) {
  auto sc = scene("focus-request-diff");
  sc->view.paged = false;
  FocusLayout l;
  layoutFocus(scenes::X4PRO_AREA, sc->view, l);
  EXPECT_EQ(l.pageCount, 0);
  EXPECT_TRUE(l.head.dots.empty());
  EXPECT_EQ(l.leaf.h, scenes::X4PRO_AREA.h - agentui::HEAD_H);
}

TEST(Focus, FromTheModel) {
  auto diff = scene("focus-request-diff");
  EXPECT_EQ(diff->view.variant, FocusVariant::Approval);
  EXPECT_EQ(diff->view.content, FocusContent::Diff);
  EXPECT_FALSE(diff->view.loading);
  EXPECT_TRUE(diff->view.hasCounts);
  EXPECT_EQ(diff->view.kind, KIND_EDIT);
  EXPECT_STREQ(diff->view.project, "webapp");
  EXPECT_STREQ(diff->view.branch, "feat/login");
  EXPECT_STREQ(diff->view.rule, "Edit(src/net/**)");
  EXPECT_EQ(diff->view.leftS, 46u);  // 48 s on arrival, 2 s ago
  EXPECT_EQ(diff->view.waitCount, 3);
  EXPECT_EQ(diff->view.waitIndex, 1);

  auto loading = scene("focus-request-loading");
  EXPECT_TRUE(loading->view.loading);
  EXPECT_STREQ(loading->view.excerpt.text, "src/net/retry.rs");

  EXPECT_EQ(scene("focus-request-plan")->view.content, FocusContent::Plan);
  EXPECT_EQ(scene("focus-options")->view.variant, FocusVariant::Options);
  EXPECT_EQ(scene("focus-question")->view.variant, FocusVariant::Question);
  EXPECT_EQ(scene("focus-form")->view.variant, FocusVariant::Form);
  EXPECT_STREQ(scene("focus-form")->view.title, "Database");
  EXPECT_EQ(scene("focus-notice")->view.variant, FocusVariant::Notice);
  EXPECT_TRUE(scene("focus-notice")->view.failedNotice);

  // The text held is the preview: more to read; the fetched text is whole.
  auto cut = scene("focus-request-command");
  EXPECT_TRUE(cut->view.excerpt.cut);
  auto whole = scene("focus-request-norule");
  EXPECT_FALSE(whole->view.excerpt.cut);
  EXPECT_EQ(whole->view.excerpt.len, strlen(scenes::REVIEW_COMMAND));
}

TEST(Focus, ReviewThatFailsFallsBackToTheText) {
  scenes::FocusScene sc;
  agentlink::Session& s = scenes::addSession(sc.model, 1, "webapp", AL_SESS_STATE_INPUT, 60);
  snprintf(s.tool, sizeof(s.tool), "%s", "Edit");
  agentlink::Attention& a = scenes::addRequest(sc.model, 9, 1, AL_ATT_KIND_APPROVAL);
  snprintf(a.text, sizeof(a.text), "%s", "src/a.rs");
  a.rv = AL_REVIEW_KIND_DIFF;
  sc.detail->rid = 9;
  sc.detail->rv = AL_REVIEW_KIND_DIFF;
  sc.detail->failed = true;
  focusRequestFrom(a, &s, sc.detail.get(), AL_PRIVACY_FULL, 0, 0, sc.view);
  EXPECT_EQ(sc.view.content, FocusContent::Text);
  EXPECT_STREQ(sc.view.excerpt.text, "src/a.rs");
}

TEST(Focus, PrivacyMetaShowsNoNote) {
  scenes::FocusScene sc;
  agentlink::Session& s = scenes::addSession(sc.model, 1, "webapp", AL_SESS_STATE_INPUT, 60);
  agentlink::Attention& a = scenes::addRequest(sc.model, 9, 1, AL_ATT_KIND_APPROVAL);
  snprintf(a.note, sizeof(a.note), "%s", "what I do");
  focusRequestFrom(a, &s, nullptr, AL_PRIVACY_META, 0, 0, sc.view);
  EXPECT_STREQ(sc.view.note, "");
  EXPECT_EQ(sc.view.content, FocusContent::None);  // no text came
}

TEST(Focus, LongTextIsCutOnALine) {
  FocusExcerpt ex;
  std::string text;
  while (text.size() < 3000) text += "a line of text that goes on\n";
  setFocusExcerpt(ex, ReviewKind::Command, text.data(), text.size(), false);
  EXPECT_TRUE(ex.cut);
  EXPECT_LE(ex.len, FOCUS_TEXT_MAX);
  EXPECT_EQ(ex.text[ex.len - 1], '\n');
  RecordCanvas canvas;
  indexFocusExcerpt(canvas, 400, ex);
  EXPECT_GT(ex.count, 0);
  EXPECT_LE(ex.count, FOCUS_SPANS);
  // Indexing again for the same text and width keeps the index.
  const uint32_t key = ex.indexedFor;
  indexFocusExcerpt(canvas, 400, ex);
  EXPECT_EQ(ex.indexedFor, key);
  // The same text set again keeps it too; another clears it.
  setFocusExcerpt(ex, ReviewKind::Command, text.data(), text.size(), false);
  EXPECT_EQ(ex.indexedFor, key);
  setFocusExcerpt(ex, ReviewKind::Command, "x", 1, false);
  EXPECT_EQ(ex.indexedFor, 0u);
}

// Read before answer (PLAN 7.9): when the content is cut, a dog-ear says so, and a tap on the text
// opens Review. A text that fits whole has none.
TEST(Focus, TheDogEarWhenTheContentIsCut) {
  const auto ear = [](const RecordCanvas& c, const FocusLayout& l) {
    int lines = 0;
    for (const auto& op : c.ops()) lines += op.kind == RecordCanvas::Kind::Line && focusEar(l).encloses(op.box);
    return lines;
  };
  for (const char* name : {"focus-request-diff", "focus-request-command", "focus-request-plan"}) {
    auto sc = scene(name);
    RecordCanvas canvas;
    FocusLayout l;
    scenes::drawFocusScene(*sc, canvas, &l);
    EXPECT_TRUE(focusMore(l, sc->view)) << name;
    EXPECT_EQ(ear(canvas, l), 3) << name;
    const Box ear = focusEar(l);
    EXPECT_EQ(ear.w, agentui::GLYPH_S);
    EXPECT_EQ(ear.right(), l.block.right());
    EXPECT_EQ(ear.bottom(), l.block.bottom());
    EXPECT_EQ(hitFocus(l, sc->view, mid(l.text).x, mid(l.text).y), FocusHit::Content) << name;
  }
  // A shell command of five lines: all of it on the page, no dog-ear (H17 1).
  scenes::FocusScene sc;
  agentlink::Session& s = scenes::addSession(sc.model, 1, "infra", AL_SESS_STATE_INPUT, 60);
  snprintf(s.tool, sizeof(s.tool), "%s", "Bash");
  agentlink::Attention& a = scenes::addRequest(sc.model, 9, 1, AL_ATT_KIND_APPROVAL);
  snprintf(a.text, sizeof(a.text), "%s", "cd daemon &&\ncargo build --release &&\ncargo test &&\n./run.sh\necho done");
  a.textLen = static_cast<uint32_t>(strlen(a.text));
  focusRequestFrom(a, &s, nullptr, AL_PRIVACY_FULL, 0, 0, sc.view);
  sc.view.leaf = FocusLeaf::Request;
  scenes::addAct(sc.view, FocusAct::Allow);
  scenes::addAct(sc.view, FocusAct::Deny);
  RecordCanvas canvas;
  FocusLayout l;
  scenes::drawFocusScene(sc, canvas, &l);
  EXPECT_EQ(sc.view.excerpt.count, 5);
  EXPECT_FALSE(focusMore(l, sc.view));
  EXPECT_EQ(ear(canvas, l), 0);
  auto notice = scene("focus-notice");
  RecordCanvas c2;
  scenes::drawFocusScene(*notice, c2, &l);
  EXPECT_FALSE(focusMore(l, notice->view));
}

// Audit P0-3: a tap hits only what is drawn. Each act's box holds what is drawn for it, and the
// notice line, the note and the gaps hit nothing.
TEST(Focus, Hits) {
  auto sc = scene("focus-request-diff");
  RecordCanvas canvas;
  FocusLayout l;
  scenes::drawFocusScene(*sc, canvas, &l);
  int index = -1;
  Box p = mid(l.content);
  EXPECT_EQ(hitFocus(l, sc->view, p.x, p.y), FocusHit::Content);
  p = mid(l.acts[0]);
  EXPECT_EQ(hitFocus(l, sc->view, p.x, p.y, &index), FocusHit::Act);
  EXPECT_EQ(index, 0);
  p = mid(l.head.dots);
  EXPECT_EQ(hitFocus(l, sc->view, p.x, p.y), FocusHit::Dots);
  p = mid(l.pill);
  EXPECT_EQ(hitFocus(l, sc->view, p.x, p.y), FocusHit::Pill);
  p = mid(l.head.back);
  EXPECT_EQ(hitFocus(l, sc->view, p.x, p.y), FocusHit::Back);
  p = mid(l.notice);
  EXPECT_EQ(hitFocus(l, sc->view, p.x, p.y), FocusHit::None);
  p = mid(l.note);
  EXPECT_EQ(hitFocus(l, sc->view, p.x, p.y), FocusHit::None);
  EXPECT_EQ(hitFocus(l, sc->view, l.bar.slots[0].right() + 2, l.bar.bar.y + 30), FocusHit::None);
  for (int i = 0; i < sc->view.actCount; ++i) {
    if (l.acts[i].empty()) continue;
    bool drawn = false;
    for (const auto& op : canvas.ops()) drawn = drawn || l.acts[i].encloses(op.box);
    EXPECT_TRUE(drawn) << "act " << i;
  }

  // Link lost: nothing acts but back, and no answer is drawn.
  auto lost = scene("focus-lost");
  FocusLayout ll;
  RecordCanvas lc;
  scenes::drawFocusScene(*lost, lc, &ll);
  p = mid(ll.acts[0]);
  EXPECT_EQ(hitFocus(ll, lost->view, p.x, p.y), FocusHit::None);
  p = mid(ll.content);
  EXPECT_EQ(hitFocus(ll, lost->view, p.x, p.y), FocusHit::None);
  p = mid(ll.head.back);
  EXPECT_EQ(hitFocus(ll, lost->view, p.x, p.y), FocusHit::Back);
  for (const auto& op : lc.ops()) EXPECT_FALSE(ll.bar.bar.overlaps(op.box));
  bool band = false;  // the lost band under the head
  for (const auto& op : lc.ops())
    band = band || (op.kind == RecordCanvas::Kind::Hatch && op.box.y == ll.head.head.bottom());
  EXPECT_TRUE(band);
}

// The sheet: its rows act, a tap anywhere off it (back too) closes it, its own paper hits nothing.
TEST(Focus, TheSheetHitsItsRowsAndATapOffItClosesIt) {
  auto sc = scene("focus-sheet");
  ASSERT_TRUE(sc->view.sheet);
  RecordCanvas c;
  FocusLayout l;
  scenes::drawFocusScene(*sc, c, &l);
  ASSERT_EQ(l.sheet.count, 3);
  for (int k = 0; k < l.sheet.count; ++k) {
    int index = -1;
    const Box p = mid(l.sheet.rows[k]);
    EXPECT_EQ(hitFocus(l, sc->view, p.x, p.y, &index), FocusHit::Act);
    EXPECT_EQ(index, l.sheetAct[k]);
  }
  EXPECT_EQ(hitFocus(l, sc->view, l.sheet.sheet.x + 2, l.sheet.sheet.y + 2), FocusHit::None);
  for (const Box& b : {l.head.back, l.head.dots, l.titleRow, l.text}) {
    const Box p = mid(b);
    EXPECT_EQ(hitFocus(l, sc->view, p.x, p.y), FocusHit::Close);
  }
  EXPECT_EQ(hitFocus(l, sc->view, l.sheet.sheet.x + 40, l.sheet.sheet.y - 1), FocusHit::Close);
  // It covers the bar and the notice line: nothing of them is drawn.
  EXPECT_TRUE(l.sheet.sheet.encloses(l.bar.bar));
  EXPECT_TRUE(l.sheet.sheet.encloses(l.notice));
  for (const auto& op : c.ops()) {
    if (op.kind == RecordCanvas::Kind::Glyph) EXPECT_NE(op.glyph, &agentglyph::cross48);
  }
  // Its words are whole: the rows' Labels as given.
  EXPECT_TRUE(says(c, "Always allow"));
  EXPECT_TRUE(says(c, "Answer on the PC"));
  EXPECT_TRUE(says(c, "Read it all"));
  // The side keys' frame is 4 px, on the framed row.
  sc->view.sheetRow = 1;
  RecordCanvas framed;
  scenes::drawFocusScene(*sc, framed, &l);
  bool heavy = false;
  for (const auto& op : framed.ops()) {
    heavy = heavy ||
            (op.kind == RecordCanvas::Kind::RoundFrame && op.weight == agentui::W_HEAVY && op.box == l.sheet.rows[1]);
  }
  EXPECT_TRUE(heavy);
}

// Audit P0-2 and REFINE.md 6.12: no press for TOUCH_SETTLE_MS (500 ms) after the paint that opened the
// sheet. Opening it changes what a touch would hit, so the activity arms its guard with that paint;
// the guard keeps every touch off until the paint is on the panel and settled.
TEST(Focus, TheSheetTakesNoPressFor500MsAfterItsPaint) {
  EXPECT_EQ(agentlink::TOUCH_SETTLE_MS, 500u);
  auto sc = scene("focus-request-command");
  FocusLayout closed, open;
  layoutFocus(scenes::X4PRO_AREA, sc->view, closed);
  const uint32_t before = focusBoardHash(closed, sc->view);
  FocusView v = sc->view;
  v.sheet = true;
  layoutFocus(scenes::X4PRO_AREA, v, open);
  const uint32_t after = focusBoardHash(open, v);
  EXPECT_NE(before, after);
  // Moving the side keys' frame moves no target.
  FocusView framed = v;
  framed.sheetRow = 2;
  EXPECT_EQ(focusBoardHash(open, framed), after);

  agentlink::TouchGuard guard;
  guard.arm();  // the paint that shows the sheet
  const uint32_t seq = guard.drawing();
  EXPECT_FALSE(guard.live(1000));  // asked for, not yet on the panel
  guard.shown(seq, 2000);
  EXPECT_FALSE(guard.live(2000));
  EXPECT_FALSE(guard.live(2000 + agentlink::TOUCH_SETTLE_MS - 1));
  EXPECT_TRUE(guard.live(2000 + agentlink::TOUCH_SETTLE_MS));
}

// Audit P0-1: the sheet closes, and the hold shown on it drops, when the request (another request,
// another session's) or its rule changes under it. The same request with the same rule keeps it.
TEST(Focus, TheSheetClosesWhenTheRequestOrTheRuleChanges) {
  auto sc = scene("focus-sheet");
  const agentlink::Attention* a = sc->model.attentionForSession(3);
  ASSERT_NE(a, nullptr);
  const agentlink::Session* s = nullptr;
  for (size_t i = 0; i < sc->model.sessionCount(); ++i) {
    if (sc->model.session(i).sid == 3) s = &sc->model.session(i);
  }
  const auto opened = [](FocusView& v) {
    v.sheet = true;
    v.sheetRow = 0;
    v.armed = 0;
    v.holdHint = 0;
  };
  FocusView v = sc->view;
  opened(v);
  focusRequestFrom(*a, s, sc->detail.get(), AL_PRIVACY_FULL, 0, 0, v);
  EXPECT_TRUE(v.sheet);  // nothing changed

  agentlink::Attention other = *a;
  other.rid = a->rid + 1;
  other.sid = a->sid + 1;
  opened(v);
  focusRequestFrom(other, s, sc->detail.get(), AL_PRIVACY_FULL, 0, 0, v);
  EXPECT_FALSE(v.sheet);
  EXPECT_EQ(v.sheetRow, -1);
  EXPECT_EQ(v.armed, -1);
  EXPECT_EQ(v.holdHint, -1);

  for (int change = 0; change < 3; ++change) {
    agentlink::Attention ruled = *a;
    if (change == 0) snprintf(ruled.rule, sizeof(ruled.rule), "%s", "Bash(cargo:*)");
    if (change == 1) ruled.ruleScope = ruled.ruleScope == AL_RULE_SCOPE_PROJECT ? 0 : AL_RULE_SCOPE_PROJECT;
    if (change == 2) ruled.ruleWide = !ruled.ruleWide;
    FocusView w = sc->view;
    focusRequestFrom(*a, s, sc->detail.get(), AL_PRIVACY_FULL, 0, 0, w);
    opened(w);
    focusRequestFrom(ruled, s, sc->detail.get(), AL_PRIVACY_FULL, 0, 0, w);
    EXPECT_FALSE(w.sheet) << change;
    EXPECT_EQ(w.armed, -1) << change;
  }
}

TEST(Focus, UrgentHashFollowsWhatIsUrgent) {
  auto sc = scene("focus-request-diff");
  const FocusView base = sc->view;
  const uint32_t u = urgentHash(base);
  const uint32_t all = allHash(base);
  EXPECT_EQ(urgentHash(base), u);

  // Not urgent: the age, the battery, the selection, the sheet's frame, the countdown within its step.
  FocusView v = base;
  snprintf(v.age, sizeof(v.age), "%s", "9m");
  v.battery = 1;
  v.selected = 2;
  v.sheetRow = 1;
  EXPECT_EQ(urgentHash(v), u);
  EXPECT_NE(allHash(v), all);
  FocusView a = base;
  FocusView b = base;
  a.leftS = 170;
  b.leftS = 125;  // both "2m"
  EXPECT_EQ(urgentHash(a), urgentHash(b));
  EXPECT_EQ(allHash(a), allHash(b));
  // Urgent on the request: the countdown stepping (a minute, then 15 s in the last one).
  b.leftS = 119;  // "1m"
  EXPECT_NE(urgentHash(a), urgentHash(b));
  a.leftS = 44;
  b.leftS = 31;  // the same 15 s step
  EXPECT_EQ(urgentHash(a), urgentHash(b));

  // Urgent: the request clearing, its body arriving, a result, an armed hold, a pick, the link, the
  // sheet opening.
  v = base;
  v.hasRequest = false;
  v.rid = 0;
  EXPECT_NE(urgentHash(v), u);
  auto loading = scene("focus-request-loading");
  EXPECT_NE(urgentHash(loading->view), u);
  v = base;
  v.refused = 0;
  snprintf(v.reason, sizeof(v.reason), "%s", "stale");
  EXPECT_NE(urgentHash(v), u);
  v = base;
  v.armed = 0;
  EXPECT_NE(urgentHash(v), u);
  v = base;
  v.lost = true;
  EXPECT_NE(urgentHash(v), u);
  v = base;
  v.actCount = 2;  // an answer went
  EXPECT_NE(urgentHash(v), u);
  v = base;
  v.sheet = true;
  EXPECT_NE(urgentHash(v), u);

  auto q = scene("focus-question");
  FocusView picked = q->view;
  picked.acts[0].picked = !picked.acts[0].picked;
  EXPECT_NE(urgentHash(picked), urgentHash(q->view));

  // The Now leaf: a new message is urgent, the age is not.
  auto now = scene("focus-now-working");
  FocusView n = now->view;
  snprintf(n.age, sizeof(n.age), "%s", "20m");
  EXPECT_EQ(urgentHash(n), urgentHash(now->view));
  n.lm = 8;
  EXPECT_NE(urgentHash(n), urgentHash(now->view));
}

TEST(Focus, UrgentHashIgnoresTheOtherLeaf) {
  // The Request page draws no message card or queued row: a new message or queued one repaints nothing.
  auto sc = scene("focus-request-diff");
  FocusView v = sc->view;
  v.lm = v.lm + 7;
  snprintf(v.qd, sizeof(v.qd), "%s", "run the tests next");
  EXPECT_EQ(urgentHash(v), urgentHash(sc->view));

  // The Now leaf with a request waiting draws none of its content: the body arriving repaints nothing.
  FocusView now = sc->view;
  now.leaf = FocusLeaf::Now;
  auto loading = scene("focus-request-loading");
  FocusView nowLoading = loading->view;
  nowLoading.leaf = FocusLeaf::Now;
  EXPECT_EQ(nowLoading.rid, now.rid);
  EXPECT_EQ(urgentHash(nowLoading), urgentHash(now));
  // Turning the page is urgent.
  EXPECT_NE(urgentHash(now), urgentHash(sc->view));
}

// Audit P0-4: the rule is shown whole in the sheet's Always row, on up to two Fine lines, with its
// scope and breadth marks and the 1.5 s hold mark.
TEST(Focus, TheRuleIsShownWholeOrNotOffered) {
  auto wide = scene("focus-rule-wide");
  wide->view.sheet = true;
  RecordCanvas c;
  FocusLayout l;
  scenes::drawFocusScene(*wide, c, &l);
  EXPECT_FALSE(wide->view.ruleLocked);
  EXPECT_TRUE(wide->view.ruleWide);
  EXPECT_EQ(wide->view.ruleScope, AL_RULE_SCOPE_PROJECT);
  const int always = actOf(wide->view, FocusAct::Always);
  ASSERT_GE(always, 0);
  EXPECT_FALSE(wide->view.acts[always].off);
  // No ellipsis anywhere in the row, and the whole rule is drawn, in Fine.
  std::string drawn;
  bool warn = false, folder = false, hold = false;
  const Box rule = focusRuleBox(l.acts[always]);
  for (const auto& op : c.ops()) {
    if (!l.acts[always].contains(op.box.x, op.box.y)) continue;
    if (op.kind == RecordCanvas::Kind::Text && rule.contains(op.box.x, op.box.y)) {
      drawn += op.text;
      EXPECT_EQ(op.font, Font::Fine);
    }
    if (op.kind == RecordCanvas::Kind::Glyph) {
      warn |= op.glyph == &agentglyph::warn24;
      folder |= op.glyph == &agentglyph::folder24;
      hold |= op.glyph == &agentglyph::hold_long24;
    }
  }
  EXPECT_EQ(drawn, wide->view.rule);
  EXPECT_TRUE(warn);
  EXPECT_TRUE(folder);
  EXPECT_TRUE(hold);
  EXPECT_EQ(focusActHoldMs(wide->view, always), agentlink::GRANT_HOLD_MS);

  // A session rule shows the hourglass, not the folder.
  auto session = scene("focus-sheet");
  RecordCanvas c3;
  FocusLayout l3;
  scenes::drawFocusScene(*session, c3, &l3);
  EXPECT_FALSE(session->view.ruleLocked);
  bool hourglass = false;
  for (const auto& op : c3.ops())
    hourglass |=
        op.kind == RecordCanvas::Kind::Glyph && op.glyph == &agentglyph::hourglass24 && l3.sheet.sheet.encloses(op.box);
  EXPECT_TRUE(hourglass);
}

// A rule that does not fit two lines locks its row: it cannot be pressed, so never held, has no hold
// mark, and says why (on the row, and on the notice line while the sheet is closed).
TEST(Focus, ALockedRuleRowCannotBeHeld) {
  for (const char* name : {"focus-rule-locked", "focus-sheet-locked"}) {
    auto locked = scene(name);
    locked->view.sheet = true;
    RecordCanvas c;
    FocusLayout l;
    scenes::drawFocusScene(*locked, c, &l);
    EXPECT_TRUE(locked->view.ruleLocked) << name;
    const int i = actOf(locked->view, FocusAct::Always);
    ASSERT_GE(i, 0);
    EXPECT_TRUE(locked->view.acts[i].off);
    ASSERT_FALSE(l.acts[i].empty());
    for (int y = l.acts[i].y; y < l.acts[i].bottom(); y += 8) {
      for (int x = l.acts[i].x; x < l.acts[i].right(); x += 16) {
        EXPECT_EQ(hitFocus(l, locked->view, x, y), FocusHit::None);
      }
    }
    for (const auto& op : c.ops()) {
      if (op.kind == RecordCanvas::Kind::Glyph && l.acts[i].encloses(op.box)) {
        EXPECT_NE(op.glyph, &agentglyph::hold_long24) << name;
      }
    }
    EXPECT_TRUE(says(c, locked->view.ruleLong)) << name;
  }
  auto closed = scene("focus-rule-locked");
  RecordCanvas c;
  FocusLayout l;
  scenes::drawFocusScene(*closed, c, &l);
  bool onNotice = false;
  for (const auto& op : c.ops()) {
    onNotice = onNotice ||
               (op.kind == RecordCanvas::Kind::Text && l.notice.encloses(op.box) && op.text == closed->view.ruleLong);
  }
  EXPECT_TRUE(onNotice);
}

// The sheet's rule runs from the glyph indent to the row's right edge: wider than the first pass's
// Always row (322 px of Code), so no rule that fitted two lines then is locked now.
TEST(Focus, NoRuleThatFittedTheFirstPassIsLockedNow) {
  constexpr int FIRST_PASS_W = 322;
  std::vector<std::string> rules;
  for (const char* name : {"focus-rule-wide", "focus-rule-locked", "focus-request-command", "focus-request-diff"}) {
    rules.push_back(scene(name)->view.rule);
  }
  std::string grown = "Bash(cargo build";
  for (const char* part : {" --release", " --locked", " --features tracing", ",metrics", " --target aarch64",
                           "-unknown-linux-gnu", " --manifest-path daemon/Cargo.toml", " --jobs 4"}) {
    grown += part;
    rules.push_back(grown + ":*)");
  }
  int fittedBefore = 0;
  for (const std::string& rule : rules) {
    RecordCanvas c;
    LineSpan spans[FOCUS_RULE_LINES + 1];
    const WrapResult r =
        wrapText(c, Font::Fine, rule.c_str(), rule.size(), FIRST_PASS_W, Wrap::Code, spans, FOCUS_RULE_LINES + 1);
    bool fitted = !r.truncated && static_cast<int>(r.count) <= FOCUS_RULE_LINES;
    for (size_t k = 0; fitted && k < r.count; ++k) {
      fitted = spans[k].indent + c.textWidth(Font::Fine, rule.c_str() + spans[k].off, spans[k].len) <= FIRST_PASS_W;
    }
    auto sc = scene("focus-rule-wide");
    snprintf(sc->view.rule, sizeof(sc->view.rule), "%s", rule.c_str());
    RecordCanvas c2;
    scenes::drawFocusScene(*sc, c2);
    if (fitted) {
      ++fittedBefore;
      EXPECT_FALSE(sc->view.ruleLocked) << rule;
    }
  }
  EXPECT_GE(fittedBefore, 4);
}

// The head turns the pages: a dot each, the shown one filled; a tap on the dots is the next page.
TEST(Focus, TheDotsFollowThePages) {
  auto withRequest = scene("focus-request-diff");
  auto without = scene("focus-now-working");
  FocusLayout a, b;
  layoutFocus(scenes::X4PRO_AREA, withRequest->view, a);
  layoutFocus(scenes::X4PRO_AREA, without->view, b);
  EXPECT_EQ(a.head.dots.right(), b.head.dots.right());
  EXPECT_EQ(a.pageCount, 2);  // Request, Now (no graphs in this scene)
  EXPECT_EQ(b.pageCount, 2);  // Now, Trail
  EXPECT_EQ(b.pageLeaf[b.page], FocusLeaf::Now);
  FocusView v = withRequest->view;
  v.trail = true;
  for (const FocusLeaf leaf : {FocusLeaf::Request, FocusLeaf::Now, FocusLeaf::Trail}) {
    v.leaf = leaf;
    FocusLayout l;
    layoutFocus(scenes::X4PRO_AREA, v, l);
    ASSERT_EQ(l.pageCount, 3);
    EXPECT_EQ(l.pageLeaf[l.page], leaf);
    RecordCanvas c;
    drawFocus(c, l, v);
    int filled = 0, rings = 0;
    for (const auto& op : c.ops()) {
      if (!l.head.dots.encloses(op.box)) continue;
      filled += op.kind == RecordCanvas::Kind::RoundFill;
      rings += op.kind == RecordCanvas::Kind::RoundFrame;
    }
    EXPECT_EQ(filled, 1);
    EXPECT_EQ(rings, 2);
  }
}

TEST(Focus, HoldHintMovesNothing) {
  // On the Now leaf the hint is the inverted mark only: its acts keep their place.
  for (const char* name : {"focus-now-done-ask", "focus-now-working", "focus-now-queued"}) {
    auto sc = scene(name);
    FocusLayout before;
    layoutFocus(scenes::X4PRO_AREA, sc->view, before);
    for (int i = 0; i < sc->view.actCount; ++i) {
      FocusView v = sc->view;
      v.holdHint = static_cast<int8_t>(i);
      v.holdText = "Hold to confirm";
      FocusLayout after;
      layoutFocus(scenes::X4PRO_AREA, v, after);
      for (int j = 0; j < v.actCount; ++j) EXPECT_EQ(after.acts[j], before.acts[j]) << name;
    }
  }
  // On the Request page it is the notice line, which has its own place: nothing moves either.
  auto sc = scene("focus-request-diff");
  FocusLayout before, after;
  layoutFocus(scenes::X4PRO_AREA, sc->view, before);
  sc->view.holdHint = 0;
  layoutFocus(scenes::X4PRO_AREA, sc->view, after);
  for (int j = 0; j < sc->view.actCount; ++j) EXPECT_EQ(after.acts[j], before.acts[j]);
}

// The user test (H12): a short press on Allow says to hold, on the notice line; a refusal's reason
// takes its place; a short press on the sheet's Always shows on its hold mark (the notice line is
// under the sheet).
TEST(Focus, HoldHintSaysToHoldAndARefusalWins) {
  auto sc = scene("focus-request-diff");
  sc->view.holdHint = 0;
  {
    RecordCanvas canvas;
    FocusLayout l;
    scenes::drawFocusScene(*sc, canvas, &l);
    bool onNotice = false;
    for (const auto& op : canvas.ops()) {
      onNotice = onNotice || (op.text == "Hold to confirm" && l.notice.encloses(op.box));
    }
    EXPECT_TRUE(onNotice);
  }
  sc->view.refused = 0;
  snprintf(sc->view.reason, sizeof(sc->view.reason), "%s", "not now");
  {
    RecordCanvas canvas;
    scenes::drawFocusScene(*sc, canvas);
    EXPECT_FALSE(says(canvas, "Hold to confirm"));
    EXPECT_TRUE(says(canvas, "not now"));
  }
  auto sheet = scene("focus-sheet");
  const int always = actOf(sheet->view, FocusAct::Always);
  sheet->view.holdHint = static_cast<int8_t>(always);
  RecordCanvas canvas;
  FocusLayout l;
  scenes::drawFocusScene(*sheet, canvas, &l);
  bool patch = false, white = false;
  for (const auto& op : canvas.ops()) {
    if (!l.acts[always].encloses(op.box)) continue;
    patch = patch || (op.kind == RecordCanvas::Kind::RoundFill && op.box.w == 32);
    white = white || (op.kind == RecordCanvas::Kind::Glyph && op.glyph == &agentglyph::hold_long24 && !op.ink);
  }
  EXPECT_TRUE(patch);
  EXPECT_TRUE(white);
}

// A hold shows black for its length: the held cell (Allow) and the held sheet row (Always).
TEST(Focus, AHeldCellIsBlack) {
  auto sc = scene("focus-request-command");
  const int allow = actOf(sc->view, FocusAct::Allow);
  sc->view.armed = static_cast<int8_t>(allow);
  RecordCanvas c;
  FocusLayout l;
  scenes::drawFocusScene(*sc, c, &l);
  bool black = false, white = false;
  for (const auto& op : c.ops()) {
    black = black || (op.kind == RecordCanvas::Kind::RoundFill && op.box == l.acts[allow]);
    white = white || (op.kind == RecordCanvas::Kind::Glyph && op.glyph == &agentglyph::check48 && !op.ink);
  }
  EXPECT_TRUE(black);
  EXPECT_TRUE(white);
  auto sheet = scene("focus-sheet");
  const int always = actOf(sheet->view, FocusAct::Always);
  sheet->view.armed = static_cast<int8_t>(always);
  RecordCanvas c2;
  scenes::drawFocusScene(*sheet, c2, &l);
  bool row = false;
  for (const auto& op : c2.ops()) row = row || (op.kind == RecordCanvas::Kind::RoundFill && op.box == l.acts[always]);
  EXPECT_TRUE(row);
}

TEST(Focus, CountdownStepsAsItIsDrawn) {
  // From a day it is drawn in hours ("1d2h"): no repaint within an hour.
  FocusView a = scene("focus-request-diff")->view;
  FocusView b = a;
  a.leftS = 93600 + 3500;
  b.leftS = 93600 + 100;
  EXPECT_EQ(urgentHash(a), urgentHash(b));
  b.leftS = 93600 - 100;
  EXPECT_NE(urgentHash(a), urgentHash(b));
  // Under a day, minutes ("2h05").
  a.leftS = 7500;
  b.leftS = 7530;
  EXPECT_EQ(urgentHash(a), urgentHash(b));
  b.leftS = 7440;
  EXPECT_NE(urgentHash(a), urgentHash(b));
  // The countdown is a tag in the head while the Request page shows.
  auto sc = scene("focus-request-diff");
  RecordCanvas c;
  FocusLayout l;
  scenes::drawFocusScene(*sc, c, &l);
  EXPECT_FALSE(l.head.timer.empty());
  bool tag = false;
  for (const auto& op : c.ops()) tag = tag || (op.kind == RecordCanvas::Kind::Text && l.head.timer.encloses(op.box));
  EXPECT_TRUE(tag);
}

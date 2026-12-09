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

namespace {

constexpr int CODE_H = LINE_H[static_cast<int>(Font::Code)];

struct Tap {
  std::string what;
  Box box;
};

// Everything a finger can act on in this layout.
std::vector<Tap> taps(const FocusLayout& l, const FocusView& v) {
  std::vector<Tap> out;
  out.push_back({"back", l.rail.back});
  if (!l.pill.empty()) out.push_back({"pill", l.pill});
  for (int i = 0; i < l.tabCount; ++i) out.push_back({"tab" + std::to_string(i), l.tabs[i]});
  if (!l.qpill.empty()) out.push_back({"qpill", l.qpill});
  for (int i = 0; i < v.actCount; ++i) {
    if (!l.acts[i].empty()) out.push_back({"act" + std::to_string(i), l.acts[i]});
  }
  if (v.leaf == FocusLeaf::Request && v.hasRequest && v.content != FocusContent::None && !l.content.empty()) {
    out.push_back({"content", l.content});
  }
  return out;
}

// The checks every layout must pass: inside the area, tappable boxes at least TOUCH_MIN and apart,
// the content box at least FOCUS_BOX_LINES_MIN lines of Code.
void checkLayout(const std::string& name, const FocusLayout& l, const FocusView& v, const Box& area) {
  SCOPED_TRACE(name);
  const Box zones[] = {l.rail.rail, l.tabRow, l.leaf,    l.title, l.note,     l.question, l.content, l.text, l.foot,
                       l.context,   l.state,  l.summary, l.card,  l.cardText, l.sendSlot, l.timer,   l.pill, l.qpill};
  for (const Box& z : zones) {
    if (z.empty()) continue;
    EXPECT_TRUE(area.encloses(z)) << z.x << "," << z.y << " " << z.w << "x" << z.h;
  }
  const std::vector<Tap> t = taps(l, v);
  for (size_t i = 0; i < t.size(); ++i) {
    EXPECT_TRUE(area.encloses(t[i].box)) << t[i].what;
    EXPECT_GE(t[i].box.w < t[i].box.h ? t[i].box.w : t[i].box.h, TOUCH_MIN) << t[i].what;
    for (size_t j = i + 1; j < t.size(); ++j) {
      // The content box and the acts never overlap; nor do two acts.
      EXPECT_FALSE(t[i].box.overlaps(t[j].box)) << t[i].what << " and " << t[j].what;
    }
  }
  if (!l.content.empty()) {
    EXPECT_GE(l.text.h / CODE_H, FOCUS_BOX_LINES_MIN);
    EXPECT_TRUE(l.content.encloses(l.text));
    EXPECT_TRUE(l.content.encloses(l.foot));
    EXPECT_LE(l.text.bottom(), l.foot.y);
  }
  // Every act of the shown leaf has a box, except the rows of other questions.
  for (int i = 0; i < v.actCount; ++i) {
    const FocusActView& a = v.acts[i];
    const bool otherQuestion = a.act == FocusAct::Toggle && a.a != v.qIndex;
    const bool request = v.leaf == FocusLeaf::Request && v.hasRequest;
    const bool nowAct = static_cast<uint8_t>(a.act) >= static_cast<uint8_t>(FocusAct::Keys);
    // A card's act (the message, the queued cross, a reply) is left out with its card.
    const bool card = a.act == FocusAct::Message || a.act == FocusAct::Unqueue || a.act == FocusAct::Reply;
    if (otherQuestion || request == nowAct || card) continue;
    EXPECT_FALSE(l.acts[i].empty()) << "act " << i;
  }
}

std::unique_ptr<scenes::FocusScene> scene(const std::string& name) {
  auto sc = scenes::makeFocusScene(name);
  EXPECT_NE(sc, nullptr) << name;
  return sc;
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

// Every approval board rebuild() can make, with and without a note.
TEST(Focus, EveryApprovalVariant) {
  const FocusAct optional[] = {FocusAct::Always, FocusAct::Dismiss, FocusAct::OnPc, FocusAct::Review};
  for (int mask = 0; mask < 64; ++mask) {
    for (const bool note : {false, true}) {
      FocusView v;
      v.leaf = FocusLeaf::Request;
      v.hasRequest = true;
      v.variant = FocusVariant::Approval;
      v.content = FocusContent::Text;
      if (note) snprintf(v.note, sizeof(v.note), "%s", "a note");
      if (mask & 16) scenes::addAct(v, FocusAct::Allow);
      if (mask & 32) scenes::addAct(v, FocusAct::Deny);
      for (int k = 0; k < 4; ++k) {
        if (mask & (1 << k)) scenes::addAct(v, optional[k]);
      }
      for (const bool tabs : {true, false}) {
        v.tabs = tabs;
        FocusLayout l;
        layoutFocus(scenes::X4PRO_AREA, v, l);
        checkLayout("approval " + std::to_string(mask) + (note ? " note" : "") + (tabs ? "" : " only"), l, v,
                    scenes::X4PRO_AREA);
      }
    }
  }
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
      FocusLayout l;
      layoutFocus(scenes::X4PRO_AREA, v, l);
      checkLayout("options " + std::to_string(n), l, v, scenes::X4PRO_AREA);
    }
  }
  FocusView v;
  v.leaf = FocusLeaf::Request;
  v.hasRequest = true;
  v.variant = FocusVariant::Notice;
  scenes::addAct(v, FocusAct::Dismiss);
  scenes::addAct(v, FocusAct::OnPc);
  FocusLayout l;
  layoutFocus(scenes::X4PRO_AREA, v, l);
  checkLayout("notice", l, v, scenes::X4PRO_AREA);
  EXPECT_EQ(l.acts[0].h, BTN_PRIMARY_H);
  EXPECT_EQ(l.acts[1].h, BTN_QUIET_H);
}

// Forms of up to four questions of four options, each question shown in turn.
TEST(Focus, EveryFormPage) {
  for (int questions = 1; questions <= static_cast<int>(agentlink::MAX_QUESTIONS); ++questions) {
    for (int q = 0; q < questions; ++q) {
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
        scenes::addAct(v, FocusAct::Dismiss);
        scenes::addAct(v, FocusAct::OnPc);
        FocusLayout l;
        layoutFocus(scenes::X4PRO_AREA, v, l);
        checkLayout("form " + std::to_string(questions) + "/" + std::to_string(q), l, v, scenes::X4PRO_AREA);
        EXPECT_FALSE(l.sendSlot.empty());
        EXPECT_GE(l.question.h, LINE_H[static_cast<int>(Font::Label)] * 2);
        EXPECT_EQ(!l.qpill.empty(), questions > 1);
      }
    }
  }
}

TEST(Focus, BoxHoldsTenLinesWithNoteAndRuleFifteenWithout) {
  {
    auto sc = scene("focus-request-diff");
    FocusLayout l;
    layoutFocus(scenes::X4PRO_AREA, sc->view, l);
    EXPECT_EQ(l.boxLines, 10);
  }
  {
    auto sc = scene("focus-request-norule");
    FocusLayout l;
    layoutFocus(scenes::X4PRO_AREA, sc->view, l);
    EXPECT_EQ(l.boxLines, 15);
  }
}

TEST(Focus, ButtonsKeepTheirSizes) {
  auto sc = scene("focus-request-diff");
  FocusLayout l;
  layoutFocus(scenes::X4PRO_AREA, sc->view, l);
  // Allow, deny, always, on PC, review.
  ASSERT_EQ(sc->view.actCount, 5);
  EXPECT_EQ(l.acts[0].h, BTN_PRIMARY_H);
  EXPECT_EQ(l.acts[1].h, BTN_PRIMARY_H);
  EXPECT_EQ(l.acts[2].h, BTN_SECOND_H);
  EXPECT_EQ(l.acts[3].h, BTN_QUIET_H);
  EXPECT_EQ(l.acts[4].h, BTN_QUIET_H);
  // Deny at the left, Allow (a hold) at the right (audit P0-2).
  EXPECT_LT(l.acts[1].x, l.acts[0].x);
  EXPECT_LT(l.acts[0].y, l.acts[2].y);
  EXPECT_LT(l.acts[2].y, l.acts[3].y);
  // The leaf is 676 px under the rail and the tabs.
  EXPECT_EQ(l.leaf.h, scenes::X4PRO_AREA.h - RAIL_H - TABS_H);
  EXPECT_EQ(l.tabCount, 2);
  EXPECT_EQ(l.tabLeaf[l.activeTab], FocusLeaf::Request);
}

TEST(Focus, RequestOnlyHasNoTabs) {
  auto sc = scene("focus-request-diff");
  sc->view.tabs = false;
  FocusLayout l;
  layoutFocus(scenes::X4PRO_AREA, sc->view, l);
  EXPECT_EQ(l.tabCount, 0);
  EXPECT_TRUE(l.tabRow.empty());
  EXPECT_EQ(l.leaf.h, scenes::X4PRO_AREA.h - RAIL_H);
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

TEST(Focus, MoreWhenTheBoxCannotHoldIt) {
  for (const char* name : {"focus-request-diff", "focus-request-command", "focus-request-plan"}) {
    auto sc = scene(name);
    RecordCanvas canvas;
    FocusLayout l;
    scenes::drawFocusScene(*sc, canvas, &l);
    EXPECT_TRUE(focusMore(l, sc->view)) << name;
    // The cut is plain (audit P1-14): a dotted rule in the foot, and the hidden lines' count when known.
    int dots = 0;
    bool count = false;
    const auto& ex = sc->view.excerpt;
    const int shown = ex.count < l.boxLines ? ex.count : l.boxLines;
    const std::string hidden = std::to_string(ex.count - shown + ex.dropped);
    for (const auto& op : canvas.ops()) {
      if (!l.foot.overlaps(op.box)) continue;
      EXPECT_TRUE(l.content.encloses(op.box)) << name;
      dots += op.kind == RecordCanvas::Kind::Fill && op.box.w == 2 && op.box.h == 2;
      count |= op.kind == RecordCanvas::Kind::Text && op.text == hidden;
    }
    EXPECT_GT(dots, 10) << name;
    if (hidden != "0") EXPECT_TRUE(count) << name << " hides " << hidden;
  }
  auto notice = scene("focus-notice");
  RecordCanvas canvas;
  FocusLayout l;
  scenes::drawFocusScene(*notice, canvas, &l);
  EXPECT_FALSE(focusMore(l, notice->view));
}

TEST(Focus, Hits) {
  auto sc = scene("focus-request-diff");
  RecordCanvas canvas;
  FocusLayout l;
  scenes::drawFocusScene(*sc, canvas, &l);
  int index = -1;
  const auto mid = [](const Box& b, int& x, int& y) {
    x = b.x + b.w / 2;
    y = b.y + b.h / 2;
  };
  int x = 0, y = 0;
  mid(l.content, x, y);
  EXPECT_EQ(hitFocus(l, sc->view, x, y), FocusHit::Content);
  mid(l.acts[0], x, y);
  EXPECT_EQ(hitFocus(l, sc->view, x, y, &index), FocusHit::Act);
  EXPECT_EQ(index, 0);
  mid(l.tabs[1], x, y);
  EXPECT_EQ(hitFocus(l, sc->view, x, y, &index), FocusHit::Tab);
  EXPECT_EQ(l.tabLeaf[index], FocusLeaf::Now);
  mid(l.pill, x, y);
  EXPECT_EQ(hitFocus(l, sc->view, x, y), FocusHit::Pill);
  mid(l.rail.back, x, y);
  EXPECT_EQ(hitFocus(l, sc->view, x, y), FocusHit::Back);

  // Link lost: nothing acts but back.
  auto lost = scene("focus-lost");
  FocusLayout ll;
  layoutFocus(scenes::X4PRO_AREA, lost->view, ll);
  mid(ll.acts[0], x, y);
  EXPECT_EQ(hitFocus(ll, lost->view, x, y), FocusHit::None);
  mid(ll.content, x, y);
  EXPECT_EQ(hitFocus(ll, lost->view, x, y), FocusHit::None);
  mid(ll.rail.back, x, y);
  EXPECT_EQ(hitFocus(ll, lost->view, x, y), FocusHit::Back);
}

TEST(Focus, UrgentHashFollowsWhatIsUrgent) {
  auto sc = scene("focus-request-diff");
  const FocusView base = sc->view;
  const uint32_t u = urgentHash(base);
  const uint32_t all = allHash(base);
  EXPECT_EQ(urgentHash(base), u);

  // Not urgent: the age, the battery, the selection, the countdown within the step it shows.
  FocusView v = base;
  snprintf(v.age, sizeof(v.age), "%s", "9m");
  v.battery = 1;
  v.selected = 2;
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

  // Urgent: the request clearing, its body arriving, a result, an armed hold, a pick, the link.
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
  // The Request leaf draws no message card: a new last message repaints nothing there.
  auto sc = scene("focus-request-diff");
  FocusView v = sc->view;
  v.lm = v.lm + 7;
  EXPECT_EQ(urgentHash(v), urgentHash(sc->view));

  // The Now leaf with a request waiting draws none of its content: the body arriving repaints nothing.
  FocusView now = sc->view;
  now.leaf = FocusLeaf::Now;
  auto loading = scene("focus-request-loading");
  FocusView nowLoading = loading->view;
  nowLoading.leaf = FocusLeaf::Now;
  EXPECT_EQ(nowLoading.rid, now.rid);
  EXPECT_EQ(urgentHash(nowLoading), urgentHash(now));
  // Turning the leaf is urgent.
  EXPECT_NE(urgentHash(now), urgentHash(sc->view));
}

TEST(Focus, TheRuleIsShownWholeOrNotOffered) {
  // Audit P0-4: two lines of Code, the scope and the breadth; a rule that needs more is off.
  auto wide = scene("focus-rule-wide");
  RecordCanvas c;
  FocusLayout l;
  scenes::drawFocusScene(*wide, c, &l);
  EXPECT_FALSE(wide->view.ruleLocked);
  EXPECT_TRUE(wide->view.ruleWide);
  EXPECT_EQ(wide->view.ruleScope, AL_RULE_SCOPE_PROJECT);
  int always = -1;
  for (int i = 0; i < wide->view.actCount; ++i) {
    if (wide->view.acts[i].act == FocusAct::Always) always = i;
  }
  ASSERT_GE(always, 0);
  EXPECT_FALSE(wide->view.acts[always].off);
  // No ellipsis anywhere in the row, and the whole rule is drawn.
  std::string drawn;
  bool warn = false, folder = false;
  for (const auto& op : c.ops()) {
    if (!l.acts[always].contains(op.box.x, op.box.y)) continue;
    if (op.kind == RecordCanvas::Kind::Text) drawn += op.text;
    if (op.kind == RecordCanvas::Kind::Glyph) {
      warn |= op.glyph == &agentglyph::warn20;
      folder |= op.glyph == &agentglyph::folder20;
    }
  }
  EXPECT_EQ(drawn, wide->view.rule);
  EXPECT_TRUE(warn);
  EXPECT_TRUE(folder);

  auto locked = scene("focus-rule-locked");
  RecordCanvas c2;
  FocusLayout l2;
  scenes::drawFocusScene(*locked, c2, &l2);
  EXPECT_TRUE(locked->view.ruleLocked);
  for (int i = 0; i < locked->view.actCount; ++i) {
    if (locked->view.acts[i].act != FocusAct::Always) continue;
    EXPECT_TRUE(locked->view.acts[i].off);
    EXPECT_EQ(hitFocus(l2, locked->view, l2.acts[i].x + 8, l2.acts[i].y + 8), FocusHit::None);
  }

  // A session rule shows the hourglass, not the folder.
  auto session = scene("focus-request-command");
  RecordCanvas c3;
  FocusLayout l3;
  scenes::drawFocusScene(*session, c3, &l3);
  EXPECT_FALSE(session->view.ruleLocked);
  bool hourglass = false;
  for (const auto& op : c3.ops())
    hourglass |= op.kind == RecordCanvas::Kind::Glyph && op.glyph == &agentglyph::hourglass20;
  EXPECT_TRUE(hourglass);
}

// Audit P1-13: the Now tab keeps its cell whether a request waits or not.
TEST(Focus, TabsKeepTheirCells) {
  auto withRequest = scene("focus-request-diff");
  auto without = scene("focus-now-working");
  FocusLayout a, b;
  layoutFocus(scenes::X4PRO_AREA, withRequest->view, a);
  layoutFocus(scenes::X4PRO_AREA, without->view, b);
  const auto nowBox = [](const FocusLayout& l) {
    for (int i = 0; i < l.tabCount; ++i) {
      if (l.tabLeaf[i] == FocusLeaf::Now) return l.tabs[i];
    }
    return Box{};
  };
  ASSERT_FALSE(nowBox(a).empty());
  ASSERT_FALSE(nowBox(b).empty());
  EXPECT_EQ(nowBox(a).x, nowBox(b).x);
  EXPECT_EQ(nowBox(a).w, nowBox(b).w);
  for (int i = 0; i < a.tabCount; ++i) EXPECT_EQ(a.tabs[i].w, a.tabRow.w / FOCUS_TAB_CELLS);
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
      EXPECT_TRUE(after.reason.empty()) << name;
      for (int j = 0; j < v.actCount; ++j) {
        EXPECT_EQ(after.acts[j].x, before.acts[j].x) << name;
        EXPECT_EQ(after.acts[j].y, before.acts[j].y) << name;
        EXPECT_EQ(after.acts[j].h, before.acts[j].h) << name;
      }
    }
  }
}

TEST(Focus, HoldHintSaysToHoldAndARefusalWins) {
  auto sc = scene("focus-request-diff");
  sc->view.holdHint = 0;
  sc->view.holdText = "Hold to confirm";
  auto says = [](const RecordCanvas& c, const std::string& t) {
    for (const auto& op : c.ops())
      if (op.kind == RecordCanvas::Kind::Text && op.text == t) return true;
    return false;
  };
  {
    RecordCanvas canvas;
    scenes::drawFocusScene(*sc, canvas);
    EXPECT_TRUE(says(canvas, "Hold to confirm"));
  }
  sc->view.refused = 0;
  snprintf(sc->view.reason, sizeof(sc->view.reason), "%s", "not now");
  RecordCanvas canvas;
  scenes::drawFocusScene(*sc, canvas);
  EXPECT_FALSE(says(canvas, "Hold to confirm"));
  EXPECT_TRUE(says(canvas, "not now"));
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
}

// The Now page and Details (REFINE.md 6.6, 6.7): the zones that every state shares, what the content
// block holds, the bar of Type, More and Stop, the sheet's rows, what each act sends, the map's marks
// and grid, the tag lines, and what repaints by itself.
#include <AgentUi/Focus.h>
#include <AgentUi/Tokens.h>
#include <gtest/gtest.h>

#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "DeckScenes.h"
#include "FocusScenes.h"
#include "RecordCanvas.h"
#include "Scenes.h"

using namespace agentui;

namespace {

template <size_t N>
void put(char (&dst)[N], const char* src) {
  snprintf(dst, N, "%s", src);
}

int actOf(const FocusView& v, const FocusAct act, const uint8_t a = 0) {
  for (int i = 0; i < v.actCount; ++i) {
    if (v.acts[i].act == act && (act != FocusAct::Reply || v.acts[i].a == a)) return i;
  }
  return -1;
}

bool same(const Box& a, const Box& b) { return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h; }

std::vector<std::string> nowScenes() {
  std::vector<std::string> out;
  for (const std::string& name : scenes::focusSceneNames()) {
    if (name.rfind("focus-now-", 0) == 0) out.push_back(name);
  }
  return out;
}

// A Now view with the content asked for, its acts as the activity lists them.
struct Content {
  bool working = false;
  bool queued = false;
  bool ask = false;
  int replies = 0;
  bool message = false;
  bool job = false;
  bool failed = false;
  bool canType = true;
  bool types = true;
};

FocusView nowView(const Content& c) {
  FocusView v;
  v.leaf = FocusLeaf::Now;
  v.state = c.failed ? State::Error : (c.working ? State::Work : State::Done);
  v.working = c.working;
  v.job = c.job;
  v.jobRunning = c.job && c.working;
  v.failedTurn = c.failed && !c.working && !c.job;
  put(v.name, "webapp");
  put(v.age, "4m");
  if (c.working || c.job) put(v.summary, "Applying the patch to the second slot and checking its hash");
  if (v.failedTurn) put(v.summary, "API Error: 529 Overloaded");
  if (c.queued) put(v.qd, "also bump the version");
  if (c.ask) put(v.ask, "Shall I remove the old constant too?");
  v.rpCount = static_cast<uint8_t>(c.replies);
  for (int i = 0; i < c.replies; ++i) snprintf(v.rp[i], sizeof(v.rp[i]), "Reply %d", i + 1);
  if (c.message) {
    v.lm = 9;
    put(v.preview, "The retry now backs off from 1 s to 30 s and gives up after five tries.");
  }
  FocusNowCaps caps;
  caps.canType = c.canType;
  caps.types = c.types;
  focusNowActs(v, caps);
  return v;
}

bool drewIn(const RecordCanvas& c, const char* text, const Box& box) {
  for (const RecordCanvas::Op& op : c.ops()) {
    if (op.kind == RecordCanvas::Kind::Text && op.text.find(text) != std::string::npos && box.encloses(op.box)) {
      return true;
    }
  }
  return false;
}

bool drew(const RecordCanvas& c, const char* text) {
  for (const std::string& t : c.texts()) {
    if (t.find(text) != std::string::npos) return true;
  }
  return false;
}

bool cutText(const std::string& t) {
  return (t.size() >= 3 && t.compare(t.size() - 3, 3, "...") == 0) ||
         (t.size() >= 3 && t.compare(t.size() - 3, 3, "\xE2\x80\xA6") == 0);
}

}  // namespace

// REFINE.md 6.6: head 0 to 56, state 64 to 136, content 144 to 668, notice 676 to 708, bar 716 to 788,
// the same boxes in every focus-now scene; only the inside of the content block differs.
TEST(FocusNow, ZonesAreTheSameInEveryState) {
  const Box& area = scenes::X4PRO_AREA;
  FocusLayout first;
  bool have = false;
  const std::vector<std::string> names = nowScenes();
  ASSERT_GE(names.size(), 10u);
  for (const std::string& name : names) {
    SCOPED_TRACE(name);
    auto sc = scenes::makeFocusScene(name);
    RecordCanvas canvas;
    FocusLayout l;
    scenes::drawFocusScene(*sc, canvas, &l);
    EXPECT_TRUE(canvas.inside(area));
    EXPECT_EQ(l.head.head.y - area.y, 0);
    EXPECT_EQ(l.head.head.bottom() - area.y, 56);
    EXPECT_EQ(l.state.y - area.y, 64);
    EXPECT_EQ(l.state.bottom() - area.y, 136);
    EXPECT_EQ(l.block.y - area.y, 144);
    EXPECT_EQ(l.block.bottom() - area.y, 668);
    EXPECT_EQ(l.notice.y - area.y, 676);
    EXPECT_EQ(l.notice.bottom() - area.y, 708);
    EXPECT_EQ(l.bar.bar.y - area.y, 716);
    EXPECT_EQ(l.bar.bar.bottom(), area.bottom());
    if (!have) {
      first = l;
      have = true;
    } else {
      EXPECT_TRUE(same(l.head.head, first.head.head));
      EXPECT_TRUE(same(l.state, first.state));
      EXPECT_TRUE(same(l.block, first.block));
      EXPECT_TRUE(same(l.notice, first.notice));
      EXPECT_TRUE(same(l.bar.bar, first.bar.bar));
      for (int s = 0; s < agentui::BAR_SLOTS; ++s) EXPECT_TRUE(same(l.bar.slots[s], first.bar.slots[s]));
    }
    // What the block holds stays in it.
    for (const Box& b : {l.job, l.queued, l.content}) {
      if (!b.empty()) EXPECT_TRUE(l.block.encloses(b));
    }
    for (int i = 0; i < sc->view.actCount; ++i) {
      const FocusAct a = sc->view.acts[i].act;
      if ((a == FocusAct::Message || a == FocusAct::Reply || a == FocusAct::Unqueue) && !l.acts[i].empty()) {
        EXPECT_TRUE(l.block.encloses(l.acts[i])) << i;
      }
    }
    // The state glyph at 48 px, once, in the state block.
    int states = 0;
    for (const RecordCanvas::Op& op : canvas.ops()) {
      if (op.kind == RecordCanvas::Kind::Glyph && op.glyph->size == agentui::GLYPH_L && l.state.encloses(op.box))
        ++states;
    }
    EXPECT_EQ(states, 1);
  }
}

// One content block whatever the state: the job's row at its top, the queued row at its foot, the
// reply rows over it, the text in whole lines of Read in the rest: 13 lines, 11 with a queued message.
TEST(FocusNow, TheContentBlockHoldsItsPartsInOrder) {
  int combos = 0;
  for (int bits = 0; bits < (1 << 6); ++bits) {
    for (int replies = 0; replies <= FOCUS_REPLIES; ++replies) {
      Content c;
      c.working = bits & 1;
      c.queued = bits & 2;
      c.ask = bits & 4;
      c.message = bits & 8;
      c.job = bits & 16;
      c.failed = bits & 32;
      c.replies = replies;
      const FocusView v = nowView(c);
      FocusLayout l;
      layoutFocus(scenes::X4PRO_AREA, v, l);
      ++combos;
      SCOPED_TRACE(std::to_string(bits) + "/" + std::to_string(replies));
      EXPECT_EQ(l.job.empty(), !c.job);
      EXPECT_EQ(l.queued.empty(), !c.queued);
      if (c.queued) EXPECT_EQ(l.queued.bottom(), l.block.bottom());
      const bool rowsShown = !c.working && replies > 0;
      if (!c.job && !rowsShown) EXPECT_EQ(l.boxLines, c.queued ? 11 : 13);
      EXPECT_EQ(l.lineH, agentui::PITCH_READ);
      std::vector<Box> parts = {l.job, l.content, l.queued};
      int rows = 0;
      for (int i = 0; i < v.actCount; ++i) {
        if (v.acts[i].act != FocusAct::Reply) continue;
        ++rows;
        EXPECT_EQ(l.acts[i].h, FOCUS_OPTION_H);
        EXPECT_GE(l.acts[i].y, l.content.bottom());
        if (c.queued) EXPECT_LE(l.acts[i].bottom(), l.queued.y);
        parts.push_back(l.acts[i]);
      }
      EXPECT_EQ(rows, rowsShown ? replies : 0);
      for (size_t a = 0; a < parts.size(); ++a) {
        for (size_t b = a + 1; b < parts.size(); ++b) {
          if (!parts[a].empty() && !parts[b].empty()) EXPECT_FALSE(parts[a].overlaps(parts[b])) << a << " " << b;
        }
      }
      // The message's tap is the text; a failed turn's error is not the message.
      const int m = actOf(v, FocusAct::Message);
      if (m >= 0) EXPECT_EQ(same(l.acts[m], l.content), !v.failedTurn);
      if (m >= 0 && v.failedTurn) EXPECT_TRUE(l.acts[m].empty());
      // Drawn inside the area, the text never cut with an ellipsis.
      RecordCanvas canvas;
      drawFocus(canvas, l, v);
      EXPECT_TRUE(canvas.inside(scenes::X4PRO_AREA));
      for (const RecordCanvas::Op& op : canvas.ops()) {
        if (op.kind == RecordCanvas::Kind::Text && l.content.encloses(op.box)) EXPECT_FALSE(cutText(op.text));
      }
    }
  }
  EXPECT_EQ(combos, 64 * (FOCUS_REPLIES + 1));
}

// A message longer than its start shows a dog-ear at the text's bottom right; one that is whole, none.
TEST(FocusNow, TheDogEarWhenTheMessageGoesOn) {
  auto sc = scenes::makeFocusScene("focus-now-working");
  ASSERT_TRUE(sc->view.previewCut);
  const auto ear = [](scenes::FocusScene& s) {
    RecordCanvas canvas;
    FocusLayout l;
    scenes::drawFocusScene(s, canvas, &l);
    const Box e = focusEar(l);
    int lines = 0;
    for (const RecordCanvas::Op& op : canvas.ops()) lines += op.kind == RecordCanvas::Kind::Line && e.encloses(op.box);
    return lines;
  };
  EXPECT_EQ(ear(*sc), 3);
  auto whole = scenes::makeFocusScene("focus-now-onpc");
  EXPECT_FALSE(whole->view.previewCut);
  EXPECT_EQ(ear(*whole), 0);
}

// The bar: Type left, More in the middle, Stop right only while the agent works. An act the PC does
// not offer has no cell and no hit box, and no cell moves when one goes.
TEST(FocusNow, TheBarIsTypeMoreAndStop) {
  struct Case {
    const char* name;
    bool working, job, canType, types;
    bool left, right;  // Type, Stop
  };
  const Case cases[] = {
      {"working, typing", true, false, true, true, true, true},
      {"working, no typing", true, false, true, false, true, false},
      {"working, no keys", true, false, false, true, false, true},
      {"done", false, false, true, true, true, false},
      {"job running", true, true, false, true, false, true},
      {"job ended", false, true, false, true, false, false},
  };
  FocusLayout ref;
  layoutFocus(scenes::X4PRO_AREA, nowView(Content{}), ref);
  for (const Case& k : cases) {
    SCOPED_TRACE(k.name);
    Content c;
    c.working = k.working;
    c.job = k.job;
    c.canType = k.canType;
    c.types = k.types;
    const FocusView v = nowView(c);
    FocusLayout l;
    layoutFocus(scenes::X4PRO_AREA, v, l);
    const int keys = actOf(v, FocusAct::Keys);
    const int stop = actOf(v, FocusAct::Stop);
    const int more = actOf(v, FocusAct::More);
    EXPECT_EQ(keys >= 0, k.left);
    EXPECT_EQ(stop >= 0, k.right);
    ASSERT_GE(more, 0);
    if (keys >= 0) EXPECT_TRUE(same(l.acts[keys], l.bar.slots[0]));
    if (stop >= 0) EXPECT_TRUE(same(l.acts[stop], l.bar.slots[2]));
    EXPECT_TRUE(same(l.acts[more], l.bar.slots[1]));
    for (int s = 0; s < agentui::BAR_SLOTS; ++s) EXPECT_TRUE(same(l.bar.slots[s], ref.bar.slots[s]));
    // An empty slot hits nothing that acts.
    for (const int s : {0, 2}) {
      if ((s == 0 && k.left) || (s == 2 && k.right)) continue;
      const Box& b = l.bar.slots[s];
      EXPECT_NE(hitFocus(l, v, b.x + b.w / 2, b.y + b.h / 2), FocusHit::Act) << s;
    }
    // Drawn: a cell a slot that has an act, none in an empty one; held, the cell is black.
    for (const bool armed : {false, true}) {
      FocusView a = v;
      a.armed = static_cast<int8_t>(armed && stop >= 0 ? stop : -1);
      RecordCanvas canvas;
      drawFocus(canvas, l, a);
      for (int s = 0; s < agentui::BAR_SLOTS; ++s) {
        int frames = 0, fills = 0;
        for (const RecordCanvas::Op& op : canvas.ops()) {
          if (!same(op.box, l.bar.slots[s])) continue;
          frames += op.kind == RecordCanvas::Kind::RoundFrame;
          fills += op.kind == RecordCanvas::Kind::RoundFill;
        }
        const bool present = s == 1 || (s == 0 && k.left) || (s == 2 && k.right);
        EXPECT_EQ(frames + fills, present ? 1 : 0) << s;
        EXPECT_EQ(fills, armed && s == 2 && k.right ? 1 : 0) << s;
      }
    }
  }
}

// Stop needs its hold: 1 s, the hold mark at its cell's right end, and nothing sent for a tap (the
// activity sends only when the hold reached focusActHoldMs()).
TEST(FocusNow, StopNeedsItsHold) {
  auto sc = scenes::makeFocusScene("focus-now-working");
  const FocusView& v = sc->view;
  const int stop = actOf(v, FocusAct::Stop);
  ASSERT_GE(stop, 0);
  EXPECT_EQ(focusActHoldMs(v, stop), agentlink::STOP_HOLD_MS);
  EXPECT_EQ(focusCommand(v, stop).holdMs, agentlink::STOP_HOLD_MS);
  EXPECT_EQ(focusActHoldMs(v, actOf(v, FocusAct::Keys)), 0u);
  RecordCanvas canvas;
  FocusLayout l;
  scenes::drawFocusScene(*sc, canvas, &l);
  bool mark = false;
  for (const RecordCanvas::Op& op : canvas.ops()) {
    mark = mark ||
           (op.kind == RecordCanvas::Kind::Glyph && op.glyph == &agentglyph::hold24 && l.acts[stop].encloses(op.box));
  }
  EXPECT_TRUE(mark);
  EXPECT_TRUE(drewIn(canvas, "Stop", l.acts[stop]));
}

// C9: a word in a cell is whole or left out, never cut, in every Now scene and with a word too long
// for its cell.
TEST(FocusNow, NoWordInACellIsCut) {
  for (const std::string& name : nowScenes()) {
    for (const bool longWords : {false, true}) {
      SCOPED_TRACE(name + (longWords ? " long" : ""));
      auto sc = scenes::makeFocusScene(name);
      if (longWords) {
        for (int i = 0; i < sc->view.actCount; ++i) put(sc->view.acts[i].label, "Unterbrechungsanforderung");
      }
      RecordCanvas canvas;
      FocusLayout l;
      scenes::drawFocusScene(*sc, canvas, &l);
      for (const RecordCanvas::Op& op : canvas.ops()) {
        if (op.kind != RecordCanvas::Kind::Text) continue;
        for (const Box& cell : l.bar.slots) {
          if (cell.encloses(op.box)) EXPECT_FALSE(cutText(op.text)) << op.text;
          if (longWords) EXPECT_FALSE(cell.encloses(op.box)) << op.text;
        }
      }
    }
  }
}

// The sheet's rows: Open on the PC, Notify when done (while it works), Snooze, Run again (a job that
// ended, hold 1 s), in that order, with whole words; open, only its rows can be pressed.
TEST(FocusNow, TheSheetHoldsWhatTheBarGaveUp) {
  struct Case {
    const char* scene;
    std::vector<FocusAct> rows;
  };
  const Case cases[] = {
      {"focus-now-working", {FocusAct::OnPc, FocusAct::Bell, FocusAct::Snooze}},
      {"focus-now-done-ask", {FocusAct::OnPc, FocusAct::Snooze}},
      {"focus-now-job-ended", {FocusAct::OnPc, FocusAct::Snooze, FocusAct::Rerun}},
  };
  for (const Case& k : cases) {
    SCOPED_TRACE(k.scene);
    auto sc = scenes::makeFocusScene(k.scene);
    FocusView v = sc->view;
    FocusLayout closed;
    layoutFocus(scenes::X4PRO_AREA, v, closed);
    ASSERT_EQ(closed.sheet.count, static_cast<int>(k.rows.size()));
    for (size_t r = 0; r < k.rows.size(); ++r) {
      const int i = closed.sheetAct[r];
      EXPECT_EQ(v.acts[i].act, k.rows[r]) << r;
      EXPECT_TRUE(closed.acts[i].empty()) << r;  // closed: no box
      EXPECT_TRUE(focusSheetAct(v.acts[i].act));
    }
    v.sheet = true;
    FocusLayout open;
    layoutFocus(scenes::X4PRO_AREA, v, open);
    for (int i = 0; i < v.actCount; ++i) {
      bool row = false;
      for (int r = 0; r < open.sheet.count; ++r) row = row || open.sheetAct[r] == i;
      EXPECT_EQ(open.acts[i].empty(), !row) << i;
    }
    int index = -1;
    const Box& first = open.sheet.rows[0];
    EXPECT_EQ(hitFocus(open, v, first.x + first.w / 2, first.y + first.h / 2, &index), FocusHit::Act);
    EXPECT_EQ(index, open.sheetAct[0]);
    EXPECT_EQ(hitFocus(open, v, open.state.x + 4, open.state.y + 4), FocusHit::Close);
    RecordCanvas canvas;
    drawFocus(canvas, open, v);
    for (const RecordCanvas::Op& op : canvas.ops()) {
      if (op.kind == RecordCanvas::Kind::Text && open.sheet.sheet.encloses(op.box)) EXPECT_FALSE(cutText(op.text));
    }
    const int rerun = actOf(v, FocusAct::Rerun);
    if (rerun >= 0) EXPECT_EQ(focusActHoldMs(v, rerun), agentlink::STOP_HOLD_MS);
  }
}

// A sheet toggle changes one row: Notify on is that row's 4 px frame and its check, and nothing else
// on the screen moves or changes.
TEST(FocusNow, ASheetToggleChangesOneRow) {
  auto sc = scenes::makeFocusScene("focus-now-sheet");
  ASSERT_TRUE(sc->view.sheet);
  ASSERT_TRUE(sc->view.ntf);
  const int bell = actOf(sc->view, FocusAct::Bell);
  ASSERT_GE(bell, 0);
  FocusLayout l;
  layoutFocus(scenes::X4PRO_AREA, sc->view, l);
  const Box row = l.acts[bell];
  ASSERT_FALSE(row.empty());
  const auto draw = [&l](const FocusView& v) {
    RecordCanvas canvas;
    drawFocus(canvas, l, v);
    return canvas;
  };
  FocusView off = sc->view;
  off.ntf = false;
  FocusLayout lo;
  layoutFocus(scenes::X4PRO_AREA, off, lo);
  EXPECT_EQ(focusBoardHash(lo, off), focusBoardHash(l, sc->view));  // nothing to press moved
  const RecordCanvas a = draw(sc->view);
  const RecordCanvas b = draw(off);
  std::vector<const RecordCanvas::Op*> outA, outB;
  int heavy = 0, checks = 0;
  for (const RecordCanvas::Op& op : a.ops()) {
    if (!row.encloses(op.box)) outA.push_back(&op);
    heavy += op.kind == RecordCanvas::Kind::RoundFrame && op.weight == agentui::W_HEAVY && same(op.box, row);
    checks += op.kind == RecordCanvas::Kind::Glyph && op.glyph == &agentglyph::check24 && row.encloses(op.box);
  }
  for (const RecordCanvas::Op& op : b.ops()) {
    if (!row.encloses(op.box)) outB.push_back(&op);
    EXPECT_FALSE(op.kind == RecordCanvas::Kind::RoundFrame && op.weight == agentui::W_HEAVY && same(op.box, row));
  }
  EXPECT_EQ(heavy, 1);
  EXPECT_EQ(checks, 1);
  ASSERT_EQ(outA.size(), outB.size());
  for (size_t i = 0; i < outA.size(); ++i) {
    EXPECT_TRUE(same(outA[i]->box, outB[i]->box) && outA[i]->kind == outB[i]->kind && outA[i]->text == outB[i]->text)
        << i;
  }
  // The toggle's command follows its state; Snooze again ends the snooze.
  EXPECT_EQ(focusCommand(sc->view, bell).cmd, FocusCmd::NotifyOff);
  EXPECT_EQ(focusCommand(off, bell).cmd, FocusCmd::NotifyOn);
  const int snooze = actOf(off, FocusAct::Snooze);
  EXPECT_EQ(focusCommand(off, snooze).arg, FOCUS_SNOOZE_MIN);
  off.snoozed = true;
  EXPECT_EQ(focusCommand(off, snooze).cmd, FocusCmd::Snooze);
  EXPECT_EQ(focusCommand(off, snooze).arg, 0);
}

// Each act sends exactly one command, with the daemon's hold floor. (The activity's switch from a
// FocusCmd to the Link call is read, not tested: AgentDetailActivity::activate.)
TEST(FocusNow, EachActSendsOneCommandWithItsHold) {
  auto sc = scenes::makeFocusScene("focus-now-done-ask");
  FocusView v = sc->view;
  put(v.qd, "also this");
  FocusNowCaps caps;
  caps.canType = true;
  caps.types = true;
  focusNowActs(v, caps);
  struct Want {
    FocusAct act;
    uint8_t a;
    FocusCmd cmd;
    uint32_t hold;
    uint8_t arg;
  };
  const Want wants[] = {
      {FocusAct::Message, 0, FocusCmd::OpenMessage, 0, 0},
      {FocusAct::Unqueue, 0, FocusCmd::Unqueue, 0, 0},
      {FocusAct::Reply, 0, FocusCmd::TypeReply, agentlink::APPROVE_HOLD_MS, 0},
      {FocusAct::Reply, 1, FocusCmd::TypeReply, agentlink::APPROVE_HOLD_MS, 1},
      {FocusAct::Keys, 0, FocusCmd::OpenKeys, 0, 0},
      {FocusAct::OnPc, 0, FocusCmd::Focus, 0, 0},
      {FocusAct::Snooze, 0, FocusCmd::Snooze, 0, FOCUS_SNOOZE_MIN},
  };
  for (const Want& w : wants) {
    const int i = actOf(v, w.act, w.a);
    ASSERT_GE(i, 0) << static_cast<int>(w.act);
    const FocusCommand c = focusCommand(v, i);
    EXPECT_EQ(c.cmd, w.cmd) << static_cast<int>(w.act);
    EXPECT_EQ(c.holdMs, w.hold) << static_cast<int>(w.act);
    EXPECT_EQ(c.arg, w.arg) << static_cast<int>(w.act);
  }
  // Every act on the page maps to one command; no two acts send the same one (bar a reply's index).
  for (int i = 0; i < v.actCount; ++i) {
    for (int j = i + 1; j < v.actCount; ++j) {
      const FocusCommand a = focusCommand(v, i), b = focusCommand(v, j);
      if (a.cmd != FocusCmd::None) EXPECT_FALSE(a.cmd == b.cmd && a.arg == b.arg) << i << " " << j;
    }
  }
  // More sends nothing: it opens the sheet (the activity's).
  EXPECT_EQ(focusCommand(v, actOf(v, FocusAct::More)).cmd, FocusCmd::None);
  // Stop, the bell and Run again.
  auto w = scenes::makeFocusScene("focus-now-working");
  const int stop = actOf(w->view, FocusAct::Stop);
  EXPECT_EQ(focusCommand(w->view, stop).cmd, FocusCmd::Cancel);
  EXPECT_EQ(focusCommand(w->view, stop).holdMs, agentlink::STOP_HOLD_MS);
  EXPECT_EQ(focusCommand(w->view, actOf(w->view, FocusAct::Bell)).cmd, FocusCmd::NotifyOn);
  auto q = scenes::makeFocusScene("focus-now-queued");
  EXPECT_EQ(focusCommand(q->view, actOf(q->view, FocusAct::Bell)).cmd, FocusCmd::NotifyOff);
  auto job = scenes::makeFocusScene("focus-now-job-ended");
  const int rerun = actOf(job->view, FocusAct::Rerun);
  ASSERT_GE(rerun, 0);
  EXPECT_EQ(focusCommand(job->view, rerun).cmd, FocusCmd::Rerun);
  EXPECT_EQ(focusCommand(job->view, rerun).holdMs, agentlink::STOP_HOLD_MS);
  EXPECT_LT(actOf(job->view, FocusAct::Keys), 0);
  EXPECT_LT(actOf(job->view, FocusAct::Stop), 0);
  // Link lost: nothing sends.
  FocusView lost = w->view;
  lost.lost = true;
  for (int i = 0; i < lost.actCount; ++i) EXPECT_EQ(focusCommand(lost, i).cmd, FocusCmd::None);
  // Out of range, and the Request leaf's answers: none.
  EXPECT_EQ(focusCommand(v, -1).cmd, FocusCmd::None);
  EXPECT_EQ(focusCommand(v, v.actCount).cmd, FocusCmd::None);
  auto req = scenes::makeFocusScene("focus-request-diff");
  EXPECT_EQ(focusCommand(req->view, 0).cmd, FocusCmd::None);  // Allow: the activity's board
}

// Replies need a daemon that types into terminals; without one they are not offered (no row, no box).
TEST(FocusNow, RepliesNeedADaemonThatTypes) {
  auto sc = scenes::makeFocusScene("focus-now-done-ask");
  FocusView v = sc->view;
  FocusNowCaps caps;
  caps.canType = true;
  caps.types = false;
  focusNowActs(v, caps);
  EXPECT_LT(actOf(v, FocusAct::Reply), 0);
  caps.types = true;
  focusNowActs(v, caps);
  EXPECT_GE(actOf(v, FocusAct::Reply, 1), 0);
  // While it works there are no replies at all.
  v.working = true;
  focusNowActs(v, caps);
  EXPECT_LT(actOf(v, FocusAct::Reply), 0);
}

// Remove from this reader (proto 0.36): a sheet row behind a 1 s hold, only with a daemon that
// curates, working or not.
TEST(FocusNow, EvictNeedsADaemonThatCuratesAndAHold) {
  auto sc = scenes::makeFocusScene("focus-now-done-ask");
  FocusView v = sc->view;
  FocusNowCaps caps;
  focusNowActs(v, caps);
  EXPECT_LT(actOf(v, FocusAct::Evict), 0);
  caps.evicts = true;
  for (const bool working : {false, true}) {
    v.working = working;
    focusNowActs(v, caps);
    const int at = actOf(v, FocusAct::Evict);
    ASSERT_GE(at, 0);
    EXPECT_TRUE(focusSheetAct(FocusAct::Evict));
    const FocusCommand c = focusCommand(v, at);
    EXPECT_EQ(c.cmd, FocusCmd::Evict);
    EXPECT_EQ(c.holdMs, agentlink::STOP_HOLD_MS);
    EXPECT_EQ(v.acts[v.actCount - 1].act, FocusAct::More);
    // The open sheet shows it, as its last row.
    v.sheet = true;
    FocusLayout l;
    layoutFocus(scenes::X4PRO_AREA, v, l);
    ASSERT_GT(l.sheet.count, 0);
    EXPECT_EQ(l.sheetAct[l.sheet.count - 1], at);
    EXPECT_FALSE(l.acts[at].empty());
    v.sheet = false;
  }
}

// The graph's bits to the mark drawn, for every kind and state, in and out of a lane.
TEST(FocusNow, NodeBitsToMarks) {
  for (uint8_t kind = 0; kind < 16; ++kind) {
    for (uint8_t state = 0; state < 3; ++state) {
      for (uint8_t lane = 0; lane < 8; ++lane) {
        for (int bits = 0; bits < 4; ++bits) {
          const bool fork = bits & 1, merge = bits & 2;
          const uint16_t node = scenes::graphNode(kind, state, lane, fork, merge);
          const TrailMark m = trailMark(node);
          const uint8_t k = kind < KIND_COUNT ? kind : static_cast<uint8_t>(KIND_OTHER);
          EXPECT_EQ(m.glyph, &kindGlyph<24>(k));
          EXPECT_EQ(m.sub, lane != 0);
          EXPECT_EQ(m.lane, lane);
          EXPECT_EQ(m.running, state == 0);
          EXPECT_EQ(m.failed, state == 2);
          EXPECT_EQ(m.open, fork);
          EXPECT_EQ(m.close, merge);
        }
      }
    }
  }
  EXPECT_EQ(laneKindGlyph(0), nullptr);
  EXPECT_EQ(laneKindGlyph(7), nullptr);
  for (uint8_t la = 1; la <= 6; ++la) {
    ASSERT_NE(laneKindGlyph(la), nullptr);
    EXPECT_EQ(laneKindGlyph(la)->size, agentui::GLYPH_S);
  }
}

// A full graph: 64 cells, nine to a row of 48 px, inside the map and the column, none overlapping; the
// 65th has no cell. Each call's glyph sits in its cell; a sub-agent's under the agent's line.
TEST(FocusNow, SixtyFourCallsFitTheMap) {
  auto sc = scenes::makeFocusScene("focus-trail-full");
  ASSERT_EQ(sc->view.nodeCount, 64);
  FocusLayout l;
  layoutFocus(scenes::X4PRO_AREA, sc->view, l);
  const Box col = agentui::column(scenes::X4PRO_AREA);
  EXPECT_EQ(l.grid.w, FOCUS_TRAIL_COLS * FOCUS_CELL_W);
  EXPECT_TRUE(col.encloses(l.grid));
  EXPECT_GE(l.grid.y, l.rule.bottom() + agentui::GAP);
  EXPECT_LE(l.grid.bottom(), l.trailFoot.y);
  for (int i = 0; i < 64; ++i) {
    const Box c = trailCell(l, i);
    ASSERT_FALSE(c.empty()) << i;
    EXPECT_TRUE(l.grid.encloses(c)) << i;
    EXPECT_EQ(c.w, FOCUS_CELL_W);
    EXPECT_EQ(c.x, l.grid.x + (i % FOCUS_TRAIL_COLS) * FOCUS_CELL_W);
    if (i > 0) EXPECT_FALSE(c.overlaps(trailCell(l, i - 1)));
    for (const bool sub : {false, true}) {
      const Box g = trailGlyphBox(c, sub);
      EXPECT_TRUE(c.encloses(g));
      EXPECT_TRUE(c.encloses(agentui::underline(g, agentui::GLYPH_S)));
    }
    EXPECT_GE(trailGlyphBox(c, true).y, trailGlyphBox(c, false).bottom());
  }
  EXPECT_TRUE(trailCell(l, 64).empty());
  RecordCanvas canvas;
  drawFocus(canvas, l, sc->view);
  EXPECT_TRUE(canvas.inside(scenes::X4PRO_AREA));
  // Every kind glyph in the map is 24 px (a state mark 16); every line is 2 px.
  for (const RecordCanvas::Op& op : canvas.ops()) {
    if (!l.grid.encloses(op.box)) continue;
    if (op.kind == RecordCanvas::Kind::Glyph) EXPECT_TRUE(op.glyph->size == 24 || op.glyph->size == 16);
    if (op.kind == RecordCanvas::Kind::Fill) EXPECT_TRUE(op.box.w == agentui::W_LINE || op.box.h == agentui::W_LINE);
  }
  // Three lanes, each with one fork and one merge; a failed call; the running one last.
  int forks = 0, merges = 0, failed = 0;
  for (int i = 0; i < 64; ++i) {
    const TrailMark m = trailMark(sc->view.nodes[i]);
    forks += m.open;
    merges += m.close;
    failed += m.failed;
  }
  EXPECT_EQ(forks, 3);
  EXPECT_EQ(merges, 3);
  EXPECT_GE(failed, 1);
  EXPECT_TRUE(trailMark(sc->view.nodes[63]).running);
}

// Details (6.7): four lines of tags under the head, a rule, the map, the foot line at the bottom. The
// model, the branch, the context and the turn's figures are drawn here and nowhere else in Focus.
TEST(FocusNow, DetailsHoldsTheFactsTheOtherPagesGaveUp) {
  const Box& area = scenes::X4PRO_AREA;
  auto sc = scenes::makeFocusScene("focus-trail-full");
  RecordCanvas canvas;
  FocusLayout l;
  scenes::drawFocusScene(*sc, canvas, &l);
  for (int k = 0; k < FOCUS_TAG_LINES; ++k) {
    EXPECT_EQ(l.tagLines[k].y - area.y, 64 + k * agentui::FOOT_H);
    EXPECT_EQ(l.tagLines[k].h, agentui::FOOT_H);
  }
  EXPECT_EQ(l.rule.y - area.y, 200);
  EXPECT_EQ(l.trailFoot.bottom(), area.bottom());
  EXPECT_TRUE(drewIn(canvas, "<model>", l.tagLines[0]));
  EXPECT_TRUE(drewIn(canvas, "ota-delta", l.tagLines[1]));
  EXPECT_TRUE(drewIn(canvas, "77", l.tagLines[1]));
  EXPECT_TRUE(drewIn(canvas, "71%", l.tagLines[2]));
  EXPECT_TRUE(drewIn(canvas, "14m", l.tagLines[3]));
  EXPECT_TRUE(drewIn(canvas, "+40 -12", l.tagLines[3]));
  // The foot line is empty until a call is picked; the footer's counts are gone.
  for (const RecordCanvas::Op& op : canvas.ops()) EXPECT_FALSE(l.trailFoot.encloses(op.box)) << op.text;
  // The Now page draws none of them.
  for (const std::string& name : nowScenes()) {
    auto now = scenes::makeFocusScene(name);
    RecordCanvas c;
    scenes::drawFocusScene(*now, c);
    SCOPED_TRACE(name);
    for (const char* fact : {"<model>", "ota-delta", "fix/retry", "feature/session", "71%", "93%"}) {
      EXPECT_FALSE(drew(c, fact)) << fact;
    }
  }
}

// Details only when the daemon serves graphs and the session is not a job (the view's flag); the
// empty and the waiting map draw one mark.
TEST(FocusNow, DetailsPageAndEmptyMap) {
  auto sc = scenes::makeFocusScene("focus-now-working");
  FocusLayout l;
  layoutFocus(scenes::X4PRO_AREA, sc->view, l);
  ASSERT_EQ(l.pageCount, 2);
  EXPECT_EQ(l.pageLeaf[1], FocusLeaf::Trail);
  FocusView v = sc->view;
  v.trail = false;
  v.leaf = FocusLeaf::Trail;  // asked for, but not served: Now
  layoutFocus(scenes::X4PRO_AREA, v, l);
  EXPECT_EQ(l.pageCount, 1);
  EXPECT_FALSE(l.state.empty());
  EXPECT_TRUE(l.grid.empty());
  auto job = scenes::makeFocusScene("focus-now-job");
  EXPECT_FALSE(job->view.trail);

  auto empty = scenes::makeFocusScene("focus-trail-empty");
  layoutFocus(scenes::X4PRO_AREA, empty->view, l);
  for (const bool in : {true, false}) {
    FocusView e = empty->view;
    e.graphIn = in;
    RecordCanvas canvas;
    drawFocus(canvas, l, e);
    int glyphsInGrid = 0;
    for (const RecordCanvas::Op& op : canvas.ops()) {
      if (op.kind == RecordCanvas::Kind::Glyph && l.grid.encloses(op.box)) ++glyphsInGrid;
    }
    EXPECT_EQ(glyphsInGrid, 1);
  }
}

// Now repaints by itself for its state into input, done or error, a new last message, a queued message
// and a command's result; Details for nothing of its own.
TEST(FocusNow, UrgentOnlyForWhatIsListed) {
  auto sc = scenes::makeFocusScene("focus-now-working");
  const FocusView base = sc->view;
  const uint32_t u = urgentHash(base);
  const uint32_t all = allHash(base);
  // Not urgent: the context, the summary, the meta, the figures, the bell, the
  // age, the graph, the job's time.
  const auto quiet = [&](const char* what, const auto& change) {
    FocusView v = base;
    change(v);
    EXPECT_EQ(urgentHash(v), u) << what;
    EXPECT_NE(allHash(v), all) << what;
  };
  quiet("ctx", [](FocusView& v) { v.ctx = 80; });
  quiet("summary", [](FocusView& v) { put(v.summary, "Something else"); });
  quiet("model", [](FocusView& v) { put(v.model, "other"); });
  quiet("branch", [](FocusView& v) { put(v.branch, "main"); });
  quiet("pr", [](FocusView& v) { v.prs = AL_PR_STATE_APPROVED; });
  quiet("figures", [](FocusView& v) { v.turn.has = agentlink::TURN_FC; });
  quiet("bell", [](FocusView& v) { v.ntf = true; });
  quiet("age", [](FocusView& v) { put(v.age, "15m"); });
  quiet("graph", [](FocusView& v) { v.nodes[0] = 3; });
  quiet("job", [](FocusView& v) { v.jobS = 99; });
  quiet("idle", [](FocusView& v) { v.state = State::Idle; });
  // Urgent: done, error, input; a new message; a queued message (#8); a refusal; an armed hold; the sheet.
  const auto urgent = [&](const char* what, const auto& change) {
    FocusView v = base;
    change(v);
    EXPECT_NE(urgentHash(v), u) << what;
  };
  urgent("done", [](FocusView& v) { v.state = State::Done; });
  urgent("error", [](FocusView& v) { v.state = State::Error; });
  urgent("input", [](FocusView& v) { v.state = State::Wait; });
  urgent("message", [](FocusView& v) { v.lm = 99; });
  urgent("queued", [](FocusView& v) { put(v.qd, "later"); });
  urgent("refused", [](FocusView& v) {
    v.refused = 2;
    put(v.reason, "stale");
  });
  urgent("armed", [](FocusView& v) { v.armed = 2; });
  urgent("sheet", [](FocusView& v) { v.sheet = true; });

  // Details: its graph and the state change nothing urgent; leaving it is urgent.
  auto t = scenes::makeFocusScene("focus-trail-small");
  const uint32_t tu = urgentHash(t->view);
  FocusView v = t->view;
  v.nodes[0] = 5;
  v.nodeCount = static_cast<uint8_t>(v.nodeCount + 1);
  v.calls = 40;
  v.drop = 3;
  v.state = State::Done;
  v.lm = 77;
  EXPECT_EQ(urgentHash(v), tu);
  EXPECT_NE(allHash(v), allHash(t->view));
  v = t->view;
  v.leaf = FocusLeaf::Now;
  EXPECT_NE(urgentHash(v), tu);
}

// From the model: what the Now page and Details take from a session and its graph.
TEST(FocusNow, FromTheModel) {
  auto sc = scenes::makeFocusScene("focus-now-working");
  const FocusView& v = sc->view;
  EXPECT_TRUE(v.working);
  EXPECT_EQ(v.ctx, 71);
  EXPECT_STREQ(v.model, "<model>");
  EXPECT_STREQ(v.branch, "ota-delta");
  EXPECT_EQ(v.pr, 77u);
  EXPECT_EQ(v.pm, AL_PERM_MODE_ACCEPT_EDITS);
  EXPECT_TRUE(v.graphIn);
  EXPECT_EQ(v.nodeCount, 13);
  // The message's start, whole; that it goes on is the dog-ear's.
  EXPECT_TRUE(v.previewCut);
  EXPECT_EQ(strstr(v.preview, "\xE2\x80\xA6"), nullptr);

  agentlink::Session& s = scenes::addSession(sc->model, 2, "firmware", AL_SESS_STATE_WORK, 14 * 60);
  FocusView w;
  // Another session's graph is not this one's.
  agentlink::Graph g = sc->graph;
  g.sid = 99;
  focusNowFrom(s, false, scenes::NOW, AL_PRIVACY_FULL, w, &g);
  EXPECT_FALSE(w.graphIn);
  // Privacy meta: no question or replies, no summary, no message; the queued message is the owner's
  // own.
  s.state = AL_SESS_STATE_IDLE;
  put(s.q, "Shall I?");
  put(s.rp[0], "Yes");
  s.rpCount = 1;
  put(s.qd, "mine");
  put(s.lp, "secret");
  s.lm = 4;
  s.ll = 400;
  focusNowFrom(s, false, scenes::NOW, AL_PRIVACY_META, w, nullptr);
  EXPECT_STREQ(w.ask, "");
  EXPECT_EQ(w.rpCount, 0);
  EXPECT_STREQ(w.summary, "");
  EXPECT_STREQ(w.qd, "mine");
  EXPECT_TRUE(w.cardInert);
  EXPECT_FALSE(w.previewCut);
  // A job: its time against its estimate.
  auto job = scenes::makeFocusScene("focus-now-job");
  EXPECT_TRUE(job->view.jobRunning);
  EXPECT_EQ(job->view.jobS, 25u);
  EXPECT_EQ(job->view.jobFill, 625);
  auto ended = scenes::makeFocusScene("focus-now-job-ended");
  EXPECT_EQ(ended->view.exitCode, 101);
  EXPECT_EQ(ended->view.jobS, 42u);
}

// The user test (H12): a request that left for the PC, a failed turn's error, Open on PC's
// confirmation, the bar's words, a call tapped on Details, the form's summary.
TEST(FocusUserTest, AnExpiredRequestSaysAnswerOnPcAndStrikesTheHourglass) {
  auto sc = scenes::makeFocusScene("focus-now-onpc");
  ASSERT_TRUE(sc);
  EXPECT_TRUE(sc->view.onPc);
  EXPECT_EQ(sc->view.pcWhy, AL_CLEAR_WHY_EXPIRED);
  FocusLayout l;
  layoutFocus(scenes::X4PRO_AREA, sc->view, l);
  EXPECT_FALSE(l.head.timer.empty());  // the struck hourglass, where the time left was
  RecordCanvas c;
  drawFocus(c, l, sc->view);
  EXPECT_TRUE(drewIn(c, "Answer on PC", l.state));
  EXPECT_TRUE(c.inside(scenes::X4PRO_AREA));
  // It is urgent: the owner must see the request is the PC's now.
  FocusView before = sc->view;
  before.onPc = false;
  EXPECT_NE(urgentHash(before), urgentHash(sc->view));
}

TEST(FocusUserTest, AFailedTurnShowsItsErrorUntilTheNextTurn) {
  auto sc = scenes::makeFocusScene("focus-now-failed");
  ASSERT_TRUE(sc);
  EXPECT_EQ(sc->view.state, State::Error);  // idle after a failure still reads failed
  EXPECT_TRUE(sc->view.failedTurn);
  FocusLayout l;
  layoutFocus(scenes::X4PRO_AREA, sc->view, l);
  RecordCanvas c;
  drawFocus(c, l, sc->view);
  EXPECT_TRUE(drewIn(c, "API Error", l.content));
  bool disc = false;
  for (const RecordCanvas::Op& op : c.ops()) {
    disc =
        disc || (op.kind == RecordCanvas::Kind::Glyph && op.glyph == &agentglyph::error48 && l.state.encloses(op.box));
  }
  EXPECT_TRUE(disc);
}

TEST(FocusUserTest, OpenOnPcConfirmsWithNothingToPress) {
  auto sc = scenes::makeFocusScene("focus-handed");
  ASSERT_TRUE(sc);
  FocusLayout l;
  layoutFocus(scenes::X4PRO_AREA, sc->view, l);
  for (const Box& b : l.acts) EXPECT_TRUE(b.empty());
  RecordCanvas c;
  drawFocus(c, l, sc->view);
  EXPECT_TRUE(drew(c, "Answer on PC"));
  FocusView v = sc->view;
  v.handed = false;
  EXPECT_NE(urgentHash(v), urgentHash(sc->view));
}

TEST(FocusUserTest, TheBarNamesItsMarks) {
  auto sc = scenes::makeFocusScene("focus-now-working");
  FocusLayout l;
  layoutFocus(scenes::X4PRO_AREA, sc->view, l);
  RecordCanvas c;
  drawFocus(c, l, sc->view);
  EXPECT_TRUE(drewIn(c, "Type", l.bar.slots[0]));
  EXPECT_TRUE(drewIn(c, "Stop", l.bar.slots[2]));
  for (int i = 0; i < sc->view.actCount; ++i) {
    if (l.acts[i].empty()) continue;
    EXPECT_TRUE(scenes::X4PRO_AREA.encloses(l.acts[i]));
  }
  // The sheet's rows in whole words.
  auto open = scenes::makeFocusScene("focus-now-sheet");
  FocusLayout lo;
  RecordCanvas co;
  scenes::drawFocusScene(*open, co, &lo);
  for (const char* word : {"Open on the PC", "Notify when done", "Snooze 30 min"}) {
    EXPECT_TRUE(drewIn(co, word, lo.sheet.sheet)) << word;
  }
}

TEST(FocusUserTest, ATappedCallShowsInTheFootLine) {
  auto sc = scenes::makeFocusScene("focus-trail-picked");
  FocusLayout l;
  layoutFocus(scenes::X4PRO_AREA, sc->view, l);
  RecordCanvas c;
  drawFocus(c, l, sc->view);
  EXPECT_TRUE(c.inside(scenes::X4PRO_AREA));
  EXPECT_TRUE(drewIn(c, "Tests", l.trailFoot));
  int glyphs = 0;
  for (const RecordCanvas::Op& op : c.ops()) {
    glyphs += op.kind == RecordCanvas::Kind::Glyph && l.trailFoot.encloses(op.box);
  }
  EXPECT_GE(glyphs, 3);  // its kind, how it went, the PC
  // The picked call: its 4 px underline in the map.
  const Box g = trailGlyphBox(trailCell(l, sc->view.trailSel), false);
  bool under = false;
  for (const RecordCanvas::Op& op : c.ops()) under = under || same(op.box, agentui::underline(g, agentui::GLYPH_S));
  EXPECT_TRUE(under);
  FocusView v = sc->view;
  v.trailSel = -1;
  EXPECT_NE(allHash(v), allHash(sc->view));
}

TEST(FocusUserTest, TheFormEndsOnASummaryWithSend) {
  auto sc = scenes::makeFocusScene("focus-form-summary");
  ASSERT_TRUE(focusSummary(sc->view));
  FocusLayout l;
  layoutFocus(scenes::X4PRO_AREA, sc->view, l);
  int send = -1;
  for (int i = 0; i < sc->view.actCount; ++i) {
    if (sc->view.acts[i].act == FocusAct::Send) send = i;
    if (sc->view.acts[i].act == FocusAct::Toggle) EXPECT_TRUE(l.acts[i].empty());  // no rows on the summary
  }
  ASSERT_GE(send, 0);
  EXPECT_FALSE(l.acts[send].empty());
  RecordCanvas c;
  drawFocus(c, l, sc->view);
  EXPECT_TRUE(drew(c, "Port"));
  EXPECT_TRUE(drew(c, "Database"));
  EXPECT_TRUE(drew(c, "3000"));  // question 1's pick
}

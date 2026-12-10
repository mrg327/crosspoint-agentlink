// The Now and Trail leaves (PLAN 7.7, 7.8, 12 S7): the cards and their order, the bar's buttons in
// their on, off and armed states, what each act sends, the graph's marks, the Trail's grid and what
// repaints by itself.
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

// A Now view with the cards asked for.
struct Cards {
  bool working = false;
  bool queued = false;
  bool figures = false;
  bool ask = false;
  int replies = 0;
  bool message = false;
  bool inert = false;
  bool job = false;
  bool refused = false;
  bool ribbon = false;
};

FocusView nowView(const Cards& c) {
  FocusView v;
  v.leaf = FocusLeaf::Now;
  v.look = c.working ? Look::Working : Look::Done;
  v.working = c.working;
  v.jobRunning = c.job && c.working;
  v.job = c.job;
  put(v.name, "webapp");
  put(v.age, "4m");
  if (c.working) put(v.summary, "Applying the patch to the second slot and checking its hash");
  if (c.ribbon) {
    v.ribbonCount = 5;
    for (int i = 0; i < 5; ++i) v.ribbon[i].kind = static_cast<uint8_t>(i + 1);
  }
  if (c.queued) put(v.qd, "also bump the version");
  if (c.figures) {
    v.turn.has = agentlink::TURN_FC | agentlink::TURN_DUR;
    v.turn.fc = 3;
    v.turn.dur = 90;
  }
  if (c.ask) put(v.ask, "Shall I remove the old constant too?");
  v.rpCount = static_cast<uint8_t>(c.replies);
  for (int i = 0; i < c.replies; ++i) snprintf(v.rp[i], sizeof(v.rp[i]), "Reply %d", i + 1);
  if (c.message || c.inert) {
    v.lm = 9;
    v.cardInert = c.inert;
    if (!c.inert) put(v.preview, "The retry now backs off from 1 s to 30 s and gives up after five tries.");
  }
  FocusNowCaps caps;
  caps.canType = true;
  caps.types = true;
  focusNowActs(v, caps);
  if (c.refused) {
    v.refused = static_cast<int8_t>(actOf(v, FocusAct::OnPc));
    put(v.reason, "stale");
  }
  return v;
}

// Each card's box, in NowCard order.
std::vector<Box> cardBoxes(const FocusLayout& l, const FocusView& v) {
  Box question = l.ask;
  for (int i = 0; i < v.actCount; ++i) {
    if (v.acts[i].act == FocusAct::Reply && !l.acts[i].empty()) {
      question = question.empty() ? l.acts[i] : question;
      const Box& r = l.acts[i];
      const int top = question.y < r.y ? question.y : r.y;
      const int bottom = question.bottom() > r.bottom() ? question.bottom() : r.bottom();
      question = Box{question.x, top, question.w, bottom - top};
    }
  }
  return {l.queued, l.figures, question, l.job, l.card};
}

}  // namespace

// Every combination of cards §7.7 allows: the cards sit between the rows above and the bar (and a
// refusal's reason) and never overlap; a card that does not fit is left out whole, in the order
// queued, figures, question, job, message.
TEST(FocusNow, CardsNeverOverlapTheBarAndAreLeftOutInOrder) {
  int combos = 0;
  int dropped = 0;
  for (int bits = 0; bits < (1 << 9); ++bits) {
    for (int replies = 0; replies <= FOCUS_REPLIES; ++replies) {
      Cards c;
      c.working = bits & 1;
      c.queued = bits & 2;
      c.figures = bits & 4;
      c.ask = bits & 8;
      c.message = bits & 16;
      c.inert = (bits & 32) && !c.message;
      c.job = bits & 64;
      c.refused = bits & 128;
      c.ribbon = bits & 256;
      c.replies = replies;
      const FocusView v = nowView(c);
      FocusLayout l;
      layoutFocus(scenes::X4PRO_AREA, v, l);
      ++combos;
      SCOPED_TRACE(std::to_string(bits) + "/" + std::to_string(replies));
      // What the leaf wants, in NowCard order.
      const bool replyRows = !c.working && replies > 0;
      const bool wants[5] = {c.queued, c.figures && !c.working && !c.job, (c.ask && !c.working) || replyRows, c.job,
                             c.message || c.inert};
      const std::vector<Box> boxes = cardBoxes(l, v);
      int floor = l.nowBar.y;
      if (!l.reason.empty()) {
        EXPECT_LE(l.reason.bottom(), l.nowBar.y);
        floor = l.reason.y;
      }
      const int top = (l.summary.empty() ? (l.ribbon.empty() ? l.meta : l.ribbon) : l.summary).bottom();
      bool keptEarlier = false;
      for (int k = 0; k < 5; ++k) {
        const Box& b = boxes[k];
        if (!wants[k]) {
          EXPECT_TRUE(b.empty()) << "card " << k;
          continue;
        }
        if (b.empty()) {
          // Left out: every card before it in the order went first.
          EXPECT_FALSE(keptEarlier) << "card " << k << " left out after an earlier one was kept";
          ++dropped;
          continue;
        }
        keptEarlier = true;
        EXPECT_GE(b.y, top) << "card " << k;
        EXPECT_LE(b.bottom(), floor) << "card " << k;
        for (int j = k + 1; j < 5; ++j) {
          if (!boxes[j].empty()) EXPECT_FALSE(b.overlaps(boxes[j])) << k << " and " << j;
        }
      }
      // The bar's five buttons, inside the bar.
      int inBar = 0;
      for (int i = 0; i < v.actCount; ++i) {
        const FocusAct a = v.acts[i].act;
        if (a == FocusAct::Message || a == FocusAct::Unqueue || a == FocusAct::Reply) continue;
        EXPECT_TRUE(l.nowBar.encloses(l.acts[i]));
        EXPECT_GE(l.acts[i].w, TOUCH_MIN);
        EXPECT_EQ(l.acts[i].h, BTN_SECOND_H);
        ++inBar;
      }
      EXPECT_EQ(inBar, 5);
    }
  }
  EXPECT_EQ(combos, 512 * 4);
  EXPECT_GT(dropped, 0);  // some combinations do not fit
}

// The fullest finished turn: the question goes before the message card.
TEST(FocusNow, TheMessageCardGoesLast) {
  Cards c;
  c.queued = true;
  c.figures = true;
  c.ask = true;
  c.replies = 3;
  c.message = true;
  const FocusView v = nowView(c);
  FocusLayout l;
  layoutFocus(scenes::X4PRO_AREA, v, l);
  // Under the 56 px head the page holds the question and the card; the queue goes first.
  EXPECT_TRUE(l.queued.empty());
  EXPECT_FALSE(l.card.empty());
  EXPECT_FALSE(l.ask.empty());
  // A refusal's reason takes a row: the figures go before the question, the message card stays.
  FocusView r = v;
  r.refused = static_cast<int8_t>(actOf(r, FocusAct::OnPc));
  layoutFocus(scenes::X4PRO_AREA, r, l);
  EXPECT_TRUE(l.figures.empty() || !l.ask.empty());
  EXPECT_FALSE(l.card.empty());
}

// The bar in its states: which buttons are on and off, and what is drawn for each.
TEST(FocusNow, BarButtonsOnOffArmed) {
  struct Case {
    const char* name;
    bool working, job, canType, types, ntf;
    // keyboard-or-rerun, on PC, stop, bell, snooze: on (true) or off
    FocusAct first;
    bool on[5];
  };
  const Case cases[] = {
      {"working, typing", true, false, true, true, false, FocusAct::Keys, {true, true, true, true, true}},
      {"working, no typing", true, false, true, false, false, FocusAct::Keys, {true, true, false, true, true}},
      {"working, no keys", true, false, false, true, true, FocusAct::Keys, {false, true, true, true, true}},
      {"done", false, false, true, true, false, FocusAct::Keys, {true, true, false, false, true}},
      {"job running", true, true, false, true, false, FocusAct::Keys, {false, true, true, true, true}},
      {"job ended", false, true, false, true, false, FocusAct::Rerun, {true, true, false, false, true}},
  };
  const FocusAct order[5] = {FocusAct::Keys, FocusAct::OnPc, FocusAct::Stop, FocusAct::Bell, FocusAct::Snooze};
  for (const Case& k : cases) {
    SCOPED_TRACE(k.name);
    FocusView v;
    v.leaf = FocusLeaf::Now;
    v.working = k.working;
    v.job = k.job;
    v.jobRunning = k.job && k.working;
    v.ntf = k.ntf;
    FocusNowCaps caps;
    caps.canType = k.canType;
    caps.types = k.types;
    focusNowActs(v, caps);
    ASSERT_EQ(v.actCount, 5);
    for (int i = 0; i < 5; ++i) {
      EXPECT_EQ(v.acts[i].act, i == 0 ? k.first : order[i]) << i;
      EXPECT_EQ(!v.acts[i].off, k.on[i]) << i;
      // Off does nothing; on sends its command.
      EXPECT_EQ(focusCommand(v, i).cmd == FocusCmd::None, !k.on[i]) << i;
    }
    FocusLayout l;
    layoutFocus(scenes::X4PRO_AREA, v, l);
    for (int i = 0; i < 5; ++i) {
      const Box& b = l.acts[i];
      int index = -1;
      const FocusHit hit = hitFocus(l, v, b.x + b.w / 2, b.y + b.h / 2, &index);
      EXPECT_EQ(hit, k.on[i] ? FocusHit::Act : FocusHit::None) << i;
      // Drawn: off is hatched; armed is filled black (the glyph in white); plain is a hairline frame.
      for (const bool armed : {false, true}) {
        FocusView a = v;
        a.armed = armed ? static_cast<int8_t>(i) : -1;
        RecordCanvas canvas;
        drawFocus(canvas, l, a);
        bool hatched = false, filled = false;
        for (const RecordCanvas::Op& op : canvas.ops()) {
          if (op.kind == RecordCanvas::Kind::Hatch && b.encloses(op.box)) hatched = true;
          if (op.kind == RecordCanvas::Kind::RoundFill && op.box.x == b.x && op.box.y == b.y && op.box.w == b.w) {
            filled = true;
          }
        }
        EXPECT_EQ(hatched, !k.on[i]) << i << (armed ? " armed" : "");
        EXPECT_EQ(filled, armed && k.on[i]) << i << (armed ? " armed" : "");
      }
    }
    // The bell's glyph follows ntf.
    v.ntf = !v.ntf;
    if (k.on[3]) EXPECT_EQ(focusCommand(v, 3).cmd, v.ntf ? FocusCmd::NotifyOff : FocusCmd::NotifyOn);
  }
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
  // Every act on the leaf maps to one command; no two acts send the same one (bar a reply's index).
  for (int i = 0; i < v.actCount; ++i) {
    for (int j = i + 1; j < v.actCount; ++j) {
      const FocusCommand a = focusCommand(v, i), b = focusCommand(v, j);
      if (a.cmd != FocusCmd::None) EXPECT_FALSE(a.cmd == b.cmd && a.arg == b.arg) << i << " " << j;
    }
  }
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

// Replies need a daemon that types into terminals; without one they are drawn off.
TEST(FocusNow, RepliesOffWithoutTyping) {
  auto sc = scenes::makeFocusScene("focus-now-done-ask");
  FocusView v = sc->view;
  FocusNowCaps caps;
  caps.canType = true;
  caps.types = false;
  focusNowActs(v, caps);
  const int r = actOf(v, FocusAct::Reply, 0);
  ASSERT_GE(r, 0);
  EXPECT_TRUE(v.acts[r].off);
  EXPECT_EQ(focusCommand(v, r).cmd, FocusCmd::None);
  // While it works there are no replies at all.
  v.working = true;
  focusNowActs(v, caps);
  EXPECT_LT(actOf(v, FocusAct::Reply), 0);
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
          EXPECT_EQ(m.glyph, lane ? &kindGlyph<20>(k) : &kindGlyph<28>(k));
          EXPECT_EQ(m.ring, lane != 0);
          EXPECT_EQ(m.lane, lane);
          EXPECT_EQ(m.dotted, state == 0);
          EXPECT_EQ(m.cross, state == 2);
          EXPECT_EQ(m.open, fork);
          EXPECT_EQ(m.close, merge);
          // The ribbon reads the same bits.
          const RibbonCall r = ribbonCall(node);
          EXPECT_EQ(r.kind, k);
          EXPECT_EQ(r.sub, lane != 0);
          EXPECT_EQ(r.running, state == 0);
          EXPECT_EQ(r.failed, state == 2);
        }
      }
    }
  }
  EXPECT_EQ(laneKindGlyph(0), nullptr);
  EXPECT_EQ(laneKindGlyph(7), nullptr);
  for (uint8_t la = 1; la <= 6; ++la) EXPECT_NE(laneKindGlyph(la), nullptr);
}

// A full graph: 64 cells, eight to a row of 56 px, inside the grid and the leaf, none overlapping;
// the 65th has no cell.
TEST(FocusNow, SixtyFourNodesFitTheGrid) {
  auto sc = scenes::makeFocusScene("focus-trail-full");
  ASSERT_EQ(sc->view.nodeCount, 64);
  FocusLayout l;
  layoutFocus(scenes::X4PRO_AREA, sc->view, l);
  EXPECT_EQ(l.grid.w, FOCUS_TRAIL_COLS * FOCUS_CELL);
  EXPECT_TRUE(l.leaf.encloses(l.grid));
  EXPECT_TRUE(l.leaf.encloses(l.trailHead));
  EXPECT_TRUE(l.leaf.encloses(l.trailFoot));
  EXPECT_LE(l.trailHead.bottom(), l.grid.y);
  EXPECT_LE(l.grid.bottom(), l.trailFoot.y);
  for (int i = 0; i < 64; ++i) {
    const Box c = trailCell(l, i);
    ASSERT_FALSE(c.empty()) << i;
    EXPECT_TRUE(l.grid.encloses(c)) << i;
    EXPECT_EQ(c.w, FOCUS_CELL);
    EXPECT_EQ(c.x, l.grid.x + (i % 8) * FOCUS_CELL);
    if (i > 0) EXPECT_FALSE(c.overlaps(trailCell(l, i - 1)));
  }
  EXPECT_TRUE(trailCell(l, 64).empty());
  // Every drawing call stays in the screen; each cell's marks stay inside the leaf.
  RecordCanvas canvas;
  drawFocus(canvas, l, sc->view);
  EXPECT_TRUE(canvas.inside(scenes::X4PRO_AREA));
  // Three lanes, each with one fork and one merge; a failed call; the running one last.
  int forks = 0, merges = 0, failed = 0;
  for (int i = 0; i < 64; ++i) {
    const TrailMark m = trailMark(sc->view.nodes[i]);
    forks += m.open;
    merges += m.close;
    failed += m.cross;
  }
  EXPECT_EQ(forks, 3);
  EXPECT_EQ(merges, 3);
  EXPECT_GE(failed, 1);
  EXPECT_TRUE(trailMark(sc->view.nodes[63]).dotted);
}

// The Trail page: only when the daemon serves graphs and the session is not a job (the view's flag);
// the empty and the waiting Trail draw one mark.
TEST(FocusNow, TrailTabAndEmptyTrail) {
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
  EXPECT_FALSE(l.nowBar.empty());
  EXPECT_TRUE(l.grid.empty());
  auto job = scenes::makeFocusScene("focus-now-job");
  EXPECT_FALSE(job->view.trail);

  auto empty = scenes::makeFocusScene("focus-trail-empty");
  layoutFocus(scenes::X4PRO_AREA, empty->view, l);
  RecordCanvas canvas;
  drawFocus(canvas, l, empty->view);
  int glyphsInGrid = 0;
  for (const RecordCanvas::Op& op : canvas.ops()) {
    if (op.kind == RecordCanvas::Kind::Glyph && l.grid.encloses(op.box)) ++glyphsInGrid;
  }
  EXPECT_EQ(glyphsInGrid, 1);
}

// Now repaints by itself for its state into input, done or error, a new last message and a
// command's result; the Trail for nothing of its own.
TEST(FocusNow, UrgentOnlyForWhatIsListed) {
  auto sc = scenes::makeFocusScene("focus-now-working");
  const FocusView base = sc->view;
  const uint32_t u = urgentHash(base);
  const uint32_t all = allHash(base);
  // Not urgent: the context, the ribbon, the summary, the meta, the figures, the queued message,
  // the bell, the age, the graph, the job's time, a button going off.
  const auto quiet = [&](const char* what, const auto& change) {
    FocusView v = base;
    change(v);
    EXPECT_EQ(urgentHash(v), u) << what;
    EXPECT_NE(allHash(v), all) << what;
  };
  quiet("ctx", [](FocusView& v) { v.ctx = 80; });
  quiet("ribbon", [](FocusView& v) { v.ribbon[0].kind = KIND_WEB; });
  quiet("ribbon grows", [](FocusView& v) { v.ribbonCount = static_cast<uint8_t>(v.ribbonCount - 1); });
  quiet("summary", [](FocusView& v) { put(v.summary, "Something else"); });
  quiet("model", [](FocusView& v) { put(v.model, "other"); });
  quiet("branch", [](FocusView& v) { put(v.branch, "main"); });
  quiet("pr", [](FocusView& v) { v.prs = AL_PR_STATE_APPROVED; });
  quiet("figures", [](FocusView& v) { v.turn.has = agentlink::TURN_FC; });
  quiet("queued", [](FocusView& v) { put(v.qd, "later"); });
  quiet("bell", [](FocusView& v) { v.ntf = true; });
  quiet("age", [](FocusView& v) { put(v.age, "15m"); });
  quiet("graph", [](FocusView& v) { v.nodes[0] = 3; });
  quiet("job", [](FocusView& v) { v.jobS = 99; });
  quiet("stop off", [](FocusView& v) { v.acts[actOf(v, FocusAct::Stop)].off = true; });
  quiet("idle", [](FocusView& v) { v.look = Look::Idle; });
  // Urgent: done, error, input; a new message; a refusal; an armed hold.
  const auto urgent = [&](const char* what, const auto& change) {
    FocusView v = base;
    change(v);
    EXPECT_NE(urgentHash(v), u) << what;
  };
  urgent("done", [](FocusView& v) { v.look = Look::Done; });
  urgent("error", [](FocusView& v) { v.look = Look::Failed; });
  urgent("input", [](FocusView& v) { v.look = Look::NeedsYou; });
  urgent("message", [](FocusView& v) { v.lm = 99; });
  urgent("refused", [](FocusView& v) {
    v.refused = 2;
    put(v.reason, "stale");
  });
  urgent("armed", [](FocusView& v) { v.armed = 2; });

  // The Trail: its graph and the state change nothing urgent; leaving it is urgent.
  auto t = scenes::makeFocusScene("focus-trail-small");
  const uint32_t tu = urgentHash(t->view);
  FocusView v = t->view;
  v.nodes[0] = 5;
  v.nodeCount = static_cast<uint8_t>(v.nodeCount + 1);
  v.calls = 40;
  v.drop = 3;
  v.look = Look::Done;
  v.lm = 77;
  EXPECT_EQ(urgentHash(v), tu);
  EXPECT_NE(allHash(v), allHash(t->view));
  v = t->view;
  v.leaf = FocusLeaf::Now;
  EXPECT_NE(urgentHash(v), tu);
}

// From the model: what the Now and Trail leaves take from a session and its graph.
TEST(FocusNow, FromTheModel) {
  auto sc = scenes::makeFocusScene("focus-now-working");
  const FocusView& v = sc->view;
  EXPECT_TRUE(v.working);
  EXPECT_EQ(v.ctx, 71);
  EXPECT_STREQ(v.model, "<model>");
  EXPECT_STREQ(v.branch, "ota-delta");
  EXPECT_EQ(v.pr, 77u);
  EXPECT_EQ(v.pm, AL_PERM_MODE_ACCEPT_EDITS);
  // The ribbon: the newest 12 of the graph's 13, oldest first, the running one last.
  EXPECT_EQ(v.ribbonCount, FOCUS_RIBBON);
  EXPECT_TRUE(v.ribbon[FOCUS_RIBBON - 1].running);
  EXPECT_TRUE(v.graphIn);
  EXPECT_EQ(v.nodeCount, 13);

  // Without a graph: the device's own last steps.
  agentlink::Session& s = scenes::addSession(sc->model, 2, "firmware", AL_SESS_STATE_WORK, 14 * 60);
  agentlink::pushStep(s, agentlink::Step::Read, scenes::NOW - 9);
  agentlink::pushStep(s, agentlink::Step::Edit, scenes::NOW - 2);
  FocusView w;
  focusNowFrom(s, false, false, scenes::NOW, AL_PRIVACY_FULL, w, nullptr);
  EXPECT_EQ(w.ribbonCount, 2);
  EXPECT_EQ(w.ribbon[1].kind, KIND_EDIT);
  EXPECT_FALSE(w.graphIn);
  // Another session's graph is not this one's.
  agentlink::Graph g = sc->graph;
  g.sid = 99;
  focusNowFrom(s, false, false, scenes::NOW, AL_PRIVACY_FULL, w, &g);
  EXPECT_FALSE(w.graphIn);
  // A finished turn without calls has no ribbon.
  s.state = AL_SESS_STATE_IDLE;
  s.n = 0;
  focusNowFrom(s, false, false, scenes::NOW, AL_PRIVACY_FULL, w, &sc->graph);
  EXPECT_EQ(w.ribbonCount, 0);
  // Privacy meta: no question or replies, no summary; the queued message is the owner's own.
  put(s.q, "Shall I?");
  put(s.rp[0], "Yes");
  s.rpCount = 1;
  put(s.qd, "mine");
  focusNowFrom(s, false, false, scenes::NOW, AL_PRIVACY_META, w, nullptr);
  EXPECT_STREQ(w.ask, "");
  EXPECT_EQ(w.rpCount, 0);
  EXPECT_STREQ(w.summary, "");
  EXPECT_STREQ(w.qd, "mine");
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
// confirmation, the bar's words, a Trail call tapped, the form's summary.
namespace {
bool drew(const RecordCanvas& c, const char* text) {
  for (const std::string& t : c.texts()) {
    if (t.find(text) != std::string::npos) return true;
  }
  return false;
}
}  // namespace

TEST(FocusUserTest, AnExpiredRequestShowsThePcCardAndTheStruckHourglass) {
  auto sc = scenes::makeFocusScene("focus-now-onpc");
  ASSERT_TRUE(sc);
  EXPECT_TRUE(sc->view.onPc);
  EXPECT_EQ(sc->view.pcWhy, AL_CLEAR_WHY_EXPIRED);
  FocusLayout l;
  layoutFocus(scenes::X4PRO_AREA, sc->view, l);
  EXPECT_FALSE(l.status.empty());
  EXPECT_FALSE(l.head.timer.empty());  // the struck hourglass, where the time left was
  RecordCanvas c;
  drawFocus(c, l, sc->view);
  EXPECT_TRUE(drew(c, "Answer on PC"));
  EXPECT_TRUE(c.inside(scenes::X4PRO_AREA));
  // It is urgent: the owner must see the request is the PC's now.
  FocusView before = sc->view;
  before.onPc = false;
  EXPECT_NE(urgentHash(before), urgentHash(sc->view));
}

TEST(FocusUserTest, AFailedTurnShowsItsErrorUntilTheNextTurn) {
  auto sc = scenes::makeFocusScene("focus-now-failed");
  ASSERT_TRUE(sc);
  EXPECT_EQ(sc->view.look, Look::Failed);  // idle after a failure still reads failed
  EXPECT_TRUE(sc->view.failedTurn);
  FocusLayout l;
  layoutFocus(scenes::X4PRO_AREA, sc->view, l);
  EXPECT_EQ(l.status.h, FOCUS_FAILED_H);
  RecordCanvas c;
  drawFocus(c, l, sc->view);
  EXPECT_TRUE(drew(c, "API Error"));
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

TEST(FocusUserTest, TheBarNamesEachMark) {
  auto sc = scenes::makeFocusScene("focus-now-working");
  FocusLayout l;
  layoutFocus(scenes::X4PRO_AREA, sc->view, l);
  RecordCanvas c;
  drawFocus(c, l, sc->view);
  EXPECT_TRUE(drew(c, "Stop"));
  EXPECT_TRUE(drew(c, "Notify"));
  EXPECT_TRUE(drew(c, "Snooze"));
  for (int i = 0; i < sc->view.actCount; ++i) {
    if (l.acts[i].empty()) continue;
    EXPECT_TRUE(scenes::X4PRO_AREA.encloses(l.acts[i]));
  }
}

TEST(FocusUserTest, ATappedTrailCallShowsInTheFooter) {
  auto sc = scenes::makeFocusScene("focus-trail-picked");
  FocusLayout l;
  layoutFocus(scenes::X4PRO_AREA, sc->view, l);
  RecordCanvas c;
  drawFocus(c, l, sc->view);
  EXPECT_TRUE(c.inside(scenes::X4PRO_AREA));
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

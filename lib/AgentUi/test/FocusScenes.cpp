#include "FocusScenes.h"

#include <cstdio>
#include <cstring>

#include "DeckScenes.h"
#include "ReviewScenes.h"
#include "Scenes.h"

using agentlink::Attention;
using agentlink::Model;
using agentlink::Session;
using agentlink::Step;
using agentui::FocusAct;
using agentui::FocusLeaf;

namespace scenes {

namespace {

template <size_t N>
void put(char (&dst)[N], const char* src) {
  agentlink::copyText(dst, N, src, strlen(src));
}

void offer(Attention& a, std::initializer_list<uint8_t> acts) {
  for (const uint8_t act : acts) a.acts = static_cast<uint8_t>(a.acts | (1u << act));
}

void window(Attention& a, const uint32_t leftS) {
  a.leftMs = leftS * 1000;
  a.arrivedMs = NOW_MS;
}

void meta(Session& s, const char* branch) {
  put(s.br, branch);
  put(s.mdl, "<model>");
}

// A detail holding `text` as `rid`'s review body (rv) or its full text (rv 0), whole.
void fetched(agentlink::Detail& d, const uint32_t rid, const uint8_t rv, const char* text) {
  d = agentlink::Detail{};
  d.rid = rid;
  d.rv = rv;
  d.len = static_cast<uint32_t>(strlen(text));
  d.total = d.len;
  d.done = true;
  memcpy(d.text, text, d.len);
}

// The shell and the request leaf from the model, as the activity builds them.
void build(FocusScene& sc, const uint32_t sid, const uint8_t privacy = AL_PRIVACY_FULL) {
  agentui::FocusView& v = sc.view;
  const Model& m = sc.model;
  const Session* s = nullptr;
  for (size_t i = 0; i < m.sessionCount(); ++i) {
    if (m.session(i).sid == sid) s = &m.session(i);
  }
  const Attention* a = m.attentionForSession(sid);
  v.battery = 3;
  v.waitCount = static_cast<uint8_t>(m.attentionCount());
  if (a) {
    for (size_t i = 0; i < m.attentionCount(); ++i) {
      if (m.attention(i).rid == a->rid) v.waitIndex = static_cast<uint8_t>(i + 1);
    }
  }
  if (s) agentui::focusNowFrom(*s, a != nullptr, a && a->questionCount > 0, NOW, privacy, v, &sc.graph);
  if (a) {
    agentui::focusRequestFrom(*a, s, sc.detail.get(), privacy, NOW_MS + 2000, NOW, v);
    v.leaf = FocusLeaf::Request;
  } else {
    v.leaf = FocusLeaf::Now;
  }
}

Attention& edit(Model& m, const bool withRule) {
  Session& s = addSession(m, 1, "webapp", AL_SESS_STATE_INPUT, 120);
  meta(s, "feat/login");
  put(s.tool, "Edit");
  Attention& a = addRequest(m, 101, 1, AL_ATT_KIND_APPROVAL);
  put(a.title, "Edit file");
  put(a.text, "src/net/retry.rs");
  put(a.note, "Back off between retries");
  a.rv = AL_REVIEW_KIND_DIFF;
  a.rl = static_cast<uint32_t>(strlen(REVIEW_DIFF));
  a.addN = 19;
  a.delN = 2;
  offer(a, {AL_ACTION_APPROVE, AL_ACTION_DENY, AL_ACTION_FOCUS});
  if (withRule) {
    a.hasRule = true;
    put(a.rule, "Edit(src/net/**)");
  }
  window(a, 48);
  return a;
}

Attention& command(Model& m, const bool noteAndRule) {
  Session& s = addSession(m, 3, "infra", AL_SESS_STATE_INPUT, 60);
  meta(s, "fix/retry");
  put(s.tool, "Bash");
  Attention& a = addRequest(m, 103, 3, AL_ATT_KIND_APPROVAL);
  put(a.title, "Run shell command");
  put(a.text, REVIEW_COMMAND);  // cut at 160 bytes, as the daemon's preview is
  a.textLen = static_cast<uint32_t>(strlen(REVIEW_COMMAND));
  offer(a, {AL_ACTION_APPROVE, AL_ACTION_DENY, AL_ACTION_FOCUS});
  if (noteAndRule) {
    put(a.note, "Build the release and run it with tracing");
    a.hasRule = true;
    put(a.rule, "Bash(cargo build:*)");
  }
  window(a, 52);
  return a;
}

void others(Model& m) {
  Session& fw = addSession(m, 2, "firmware", AL_SESS_STATE_INPUT, 300);
  put(fw.tool, "Bash");
  Attention& a = addRequest(m, 102, 2, AL_ATT_KIND_APPROVAL);
  put(a.title, "Run shell command");
  put(a.text, "pio run -e agentlink-x4pro");
  offer(a, {AL_ACTION_APPROVE, AL_ACTION_DENY});
  Session& api = addSession(m, 5, "api", AL_SESS_STATE_INPUT, 30);
  put(api.tool, "Bash");
  Attention& b = addRequest(m, 105, 5, AL_ATT_KIND_APPROVAL);
  put(b.title, "Run shell command");
  put(b.text, "npm test");
  offer(b, {AL_ACTION_APPROVE, AL_ACTION_DENY});
}

// The approval's acts, in rebuild()'s order: allow, deny, always, (dismiss), on PC, review.
void approvalActs(FocusScene& sc, const Attention& a, const bool review) {
  agentui::FocusView& v = sc.view;
  if (a.offers(AL_ACTION_APPROVE)) addAct(v, FocusAct::Allow);
  if (a.offers(AL_ACTION_DENY)) addAct(v, FocusAct::Deny);
  if (a.offers(AL_ACTION_APPROVE) && a.hasRule) addAct(v, FocusAct::Always);
  if (a.offers(AL_ACTION_ACK)) addAct(v, FocusAct::Dismiss);
  if (a.offers(AL_ACTION_FOCUS)) addAct(v, FocusAct::OnPc);
  if (review) addAct(v, FocusAct::Review);
}

// The words and More, as rebuild() gives them: the sheet's rows say what they do in whole words, and
// More comes last when the sheet has a row.
void sheet(agentui::FocusView& v) {
  bool deny = false;
  bool rows = false;
  for (int i = 0; i < v.actCount; ++i) deny = deny || v.acts[i].act == FocusAct::Deny;
  for (int i = 0; i < v.actCount; ++i) {
    agentui::FocusActView& a = v.acts[i];
    switch (a.act) {
      case FocusAct::Always:
        put(a.label, "Always allow");
        rows = true;
        break;
      case FocusAct::OnPc:
        put(a.label, "Answer on the PC");
        rows = true;
        break;
      case FocusAct::Review:
        put(a.label, "Read it all");
        rows = true;
        break;
      case FocusAct::Dismiss:
        put(a.label, "Dismiss");
        rows = rows || deny;
        break;
      default:
        break;
    }
  }
  if (rows) addAct(v, FocusAct::More);
  v.ruleLong = "Too long: answer on the PC";
  v.holdText = "Hold to confirm";
}

void question(Attention& a, const uint8_t q, const char* header, const char* text,
              std::initializer_list<const char*> opts) {
  agentlink::Question& qu = a.questions[q];
  put(qu.header, header);
  put(qu.text, text);
  for (const char* o : opts) put(qu.opts[qu.optCount++], o);
  if (a.questionCount <= q) a.questionCount = static_cast<uint8_t>(q + 1);
}

// The Now leaf for `sid`, its acts as the activity lists them.
void now(FocusScene& sc, const uint32_t sid, const bool canType = true, const bool types = true) {
  build(sc, sid);
  agentui::FocusNowCaps caps;
  caps.canType = canType;
  caps.types = types;
  agentui::focusNowActs(sc.view, caps);
  sc.view.trail = !sc.view.job;  // as against a daemon that serves graphs
  sc.view.pcWord = "Answer on PC";
  sc.view.holdText = "Hold to confirm";
  // The bar's and the sheet's words, as the activity sets them.
  for (int i = 0; i < sc.view.actCount; ++i) {
    agentui::FocusActView& a = sc.view.acts[i];
    const char* word = nullptr;
    switch (a.act) {
      case FocusAct::Keys:
        word = "Type";
        break;
      case FocusAct::Rerun:
        word = "Run again";
        break;
      case FocusAct::OnPc:
        word = "Open on the PC";
        break;
      case FocusAct::Stop:
        word = "Stop";
        break;
      case FocusAct::Bell:
        word = "Notify when done";
        break;
      case FocusAct::Snooze:
        word = "Snooze 30 min";
        break;
      default:
        break;
    }
    if (word) put(a.label, word);
  }
}

// A turn's graph for `sid`: `n` nodes, the last running.
void graphOf(FocusScene& sc, const uint32_t sid, std::initializer_list<uint16_t> nodes, const uint32_t drop = 0) {
  agentlink::Graph& g = sc.graph;
  g = agentlink::Graph{};
  g.sid = sid;
  g.drop = drop;
  g.hasGen = true;
  g.gen = 7;
  for (const uint16_t n : nodes) {
    if (g.count < agentlink::GRAPH_MAX_NODES) g.nodes[g.count++] = n;
  }
}

// A working agent: model, branch, context, a pull request, a graph with a sub-agent, a summary, a
// last message.
Session& working(FocusScene& sc) {
  Session& s = addSession(sc.model, 2, "firmware", AL_SESS_STATE_WORK, 14 * 60);
  meta(s, "ota-delta");
  s.ctx = 71;
  s.pm = AL_PERM_MODE_ACCEPT_EDITS;
  s.pr = 77;
  s.n = 13;
  put(s.tool, "Bash");
  put(s.sum, "Applying the patch to the second slot and checking its hash");
  s.lm = 7;
  s.ll = static_cast<uint32_t>(strlen(REVIEW_MESSAGE));
  put(s.lp, REVIEW_MESSAGE);
  using namespace agentui;
  graphOf(sc, 2,
          {graphNode(KIND_READ), graphNode(KIND_SEARCH), graphNode(KIND_EDIT), graphNode(KIND_SHELL),
           graphNode(KIND_AGENT, 1, 0, false, false), graphNode(KIND_READ, 1, 1, true), graphNode(KIND_SEARCH, 1, 1),
           graphNode(KIND_READ, 1, 1, false, true), graphNode(KIND_EDIT), graphNode(KIND_TEST, 2),
           graphNode(KIND_SHELL), graphNode(KIND_EDIT), graphNode(KIND_SHELL, 0)});
  return s;
}

}  // namespace

uint16_t graphNode(const uint8_t kind, const uint8_t state, const uint8_t lane, const bool fork, const bool merge) {
  return static_cast<uint16_t>((kind & 0x0F) | ((state & 3) << 4) | ((lane & 7) << 6) | (fork ? 1 << 9 : 0) |
                               (merge ? 1 << 10 : 0));
}

void addAct(agentui::FocusView& v, const FocusAct act, const char* label, const uint8_t a, const uint8_t b,
            const bool picked) {
  if (v.actCount >= agentui::FOCUS_ACTS) return;
  agentui::FocusActView& out = v.acts[v.actCount++];
  out = agentui::FocusActView{};
  out.act = act;
  out.a = a;
  out.b = b;
  out.picked = picked;
  put(out.label, label);
}

std::vector<std::string> focusSceneNames() {
  return {"focus-request-diff",    "focus-request-plan", "focus-request-command", "focus-request-norule",
          "focus-request-loading", "focus-options",      "focus-question",        "focus-form",
          "focus-notice",          "focus-lost",         "focus-refused",         "focus-now-working",
          "focus-now-done-ask",    "focus-now-queued",   "focus-now-job",         "focus-now-job-ended",
          "focus-now-error",       "focus-now-meta",     "focus-now-refused",     "focus-trail-small",
          "focus-trail-full",      "focus-trail-empty",  "focus-rule-wide",       "focus-rule-locked",
          "focus-now-onpc",        "focus-now-failed",   "focus-handed",          "focus-form-summary",
          "focus-trail-picked",    "focus-sheet",        "focus-sheet-locked",    "focus-now-sheet"};
}

std::unique_ptr<FocusScene> makeFocusScene(const std::string& name) {
  auto sc = std::make_unique<FocusScene>();
  sc->name = name;
  Model& m = sc->model;
  if (name == "focus-request-diff" || name == "focus-lost" || name == "focus-request-loading" ||
      name == "focus-refused") {
    const Attention& a = edit(m, true);
    others(m);
    if (name != "focus-request-loading") fetched(*sc->detail, a.rid, AL_REVIEW_KIND_DIFF, REVIEW_DIFF);
    build(*sc, 1);
    approvalActs(*sc, a, true);
    if (name == "focus-lost") {
      sc->view.lost = true;
    } else if (name == "focus-refused") {
      sc->view.refused = 0;
      put(sc->view.reason, "hold too short");
    }
  } else if (name == "focus-rule-wide" || name == "focus-rule-locked" || name == "focus-sheet-locked") {
    // A project rule that matches anything, over two lines; one too long for the row.
    Attention& a = command(m, true);
    a.ruleScope = AL_RULE_SCOPE_PROJECT;
    if (name == "focus-rule-wide") {
      a.ruleWide = true;
      put(a.rule, "Bash(cargo build --release --features tracing,metrics:*)");
    } else {
      put(a.rule,
          "Bash(cargo build --release --features tracing,metrics --target aarch64-unknown-linux-gnu "
          "--manifest-path daemon/Cargo.toml:*)");
    }
    build(*sc, 3);
    approvalActs(*sc, a, true);
  } else if (name == "focus-request-plan") {
    Session& s = addSession(m, 5, "api", AL_SESS_STATE_INPUT, 90);
    meta(s, "main");
    put(s.tool, "ExitPlanMode");
    Attention& a = addRequest(m, 105, 5, AL_ATT_KIND_APPROVAL);
    put(a.title, "Review plan");
    put(a.text, "Move the session store to SQLite");
    a.rv = AL_REVIEW_KIND_PLAN;
    a.rl = static_cast<uint32_t>(strlen(REVIEW_PLAN));
    offer(a, {AL_ACTION_APPROVE, AL_ACTION_DENY, AL_ACTION_FOCUS});
    window(a, 44);
    fetched(*sc->detail, a.rid, AL_REVIEW_KIND_PLAN, REVIEW_PLAN);
    build(*sc, 5);
    approvalActs(*sc, a, true);
  } else if (name == "focus-request-command" || name == "focus-sheet") {
    const Attention& a = command(m, true);
    build(*sc, 3);
    approvalActs(*sc, a, true);
  } else if (name == "focus-request-norule") {
    const Attention& a = command(m, false);
    fetched(*sc->detail, a.rid, 0, REVIEW_COMMAND);
    build(*sc, 3);
    approvalActs(*sc, a, false);
  } else if (name == "focus-options") {
    Session& s = addSession(m, 4, "notes", AL_SESS_STATE_INPUT, 40, AL_AGENT_COPILOT);
    put(s.tool, "bash");
    Attention& a = addRequest(m, 104, 4, AL_ATT_KIND_APPROVAL);
    put(a.title, "Run shell command");
    put(a.text, "rm -rf node_modules && npm ci");
    put(a.opts[0], "Yes");
    put(a.opts[1], "Yes, and don't ask again");
    put(a.opts[2], "No, and tell me why");
    a.optCount = 3;
    a.grantMask = 0x3;
    offer(a, {AL_ACTION_REPLY, AL_ACTION_FOCUS});
    build(*sc, 4);
    for (uint8_t i = 0; i < a.optCount; ++i) {
      addAct(sc->view, FocusAct::Option, a.opts[i], i);
      if (a.grantMask & (1u << i)) sc->view.acts[sc->view.actCount - 1].holdMs = agentlink::GRANT_HOLD_MS;
    }
    addAct(sc->view, FocusAct::OnPc);
  } else if (name == "focus-question") {
    Session& s = addSession(m, 5, "api", AL_SESS_STATE_INPUT, 52);
    put(s.tool, "AskUserQuestion");
    Attention& a = addRequest(m, 105, 5, AL_ATT_KIND_QUESTION);
    put(a.title, "Question");
    question(a, 0, "Port", "Which port should the dev server use?", {"3000", "8080", "5173"});
    offer(a, {AL_ACTION_FOCUS});
    window(a, 52);
    build(*sc, 5);
    for (uint8_t o = 0; o < 3; ++o) addAct(sc->view, FocusAct::Toggle, a.questions[0].opts[o], 0, o, o == 1);
    addAct(sc->view, FocusAct::Send);
    addAct(sc->view, FocusAct::OnPc);
  } else if (name == "focus-form" || name == "focus-form-summary") {
    Session& s = addSession(m, 5, "api", AL_SESS_STATE_INPUT, 52);
    put(s.tool, "AskUserQuestion");
    Attention& a = addRequest(m, 105, 5, AL_ATT_KIND_QUESTION);
    put(a.title, "Questions");
    question(a, 0, "Port", "Which port should the dev server use?", {"3000", "8080", "5173"});
    question(a, 1, "Database", "Which database should the tests run against while the staging one is being migrated?",
             {"SQLite in memory", "The local Postgres", "Staging (read only)", "Skip those tests"});
    question(a, 2, "Lint", "Fix lint warnings in files you did not touch?", {"Yes", "No"});
    offer(a, {AL_ACTION_FOCUS});
    window(a, 52);
    const bool summary = name == "focus-form-summary";
    sc->view.qIndex = summary ? 3 : 1;
    build(*sc, 5);
    for (uint8_t q = 0; q < a.questionCount; ++q) {
      for (uint8_t o = 0; o < a.questions[q].optCount; ++o) {
        addAct(sc->view, FocusAct::Toggle, a.questions[q].opts[o], q, o, summary ? o == q % 2 : q == 0 && o == 1);
      }
    }
    if (summary) addAct(sc->view, FocusAct::Send);  // every question picked: the summary and Send
    addAct(sc->view, FocusAct::OnPc);               // no Send on the form: not every question is picked
  } else if (name == "focus-notice") {
    Session& s = addSession(m, 4, "notes", AL_SESS_STATE_ERROR, 600);
    put(s.tool, "Bash");
    Attention& a = addRequest(m, 104, 4, AL_ATT_KIND_ERROR);
    put(a.title, "Tests failed");
    put(a.text, "npm test: 3 suites failed, 41 passed. The first failure is in auth/session.test.ts.");
    offer(a, {AL_ACTION_ACK, AL_ACTION_FOCUS});
    build(*sc, 4);
    addAct(sc->view, FocusAct::Dismiss);
    addAct(sc->view, FocusAct::OnPc);
  } else if (name == "focus-now-working" || name == "focus-now-refused" || name == "focus-now-sheet") {
    Session& s = working(*sc);
    if (name == "focus-now-sheet") s.ntf = true;  // the sheet open, Notify when done on
    now(*sc, 2);
    if (name == "focus-now-sheet") sc->view.sheet = true;
    if (name == "focus-now-refused") {
      for (int i = 0; i < sc->view.actCount; ++i) {
        if (sc->view.acts[i].act == FocusAct::Stop) sc->view.refused = static_cast<int8_t>(i);
      }
      put(sc->view.reason, "hold too short");
    }
  } else if (name == "focus-now-queued") {
    Session& s = working(*sc);
    put(s.qd, "also bump the version in the manifest before you tag it");
    s.ntf = true;
    now(*sc, 2);
  } else if (name == "focus-now-done-ask") {
    Session& s = addSession(m, 3, "infra", AL_SESS_STATE_DONE, 3600);
    meta(s, "fix/retry");
    s.ctx = 31;
    s.pr = 131;
    s.prs = AL_PR_STATE_APPROVED;
    s.turn.has =
        agentlink::TURN_FC | agentlink::TURN_LA | agentlink::TURN_LR | agentlink::TURN_TP | agentlink::TURN_DUR;
    s.turn.fc = 3;
    s.turn.la = 40;
    s.turn.lr = 12;
    s.turn.tp = true;
    s.turn.dur = 12 * 60;
    put(s.lp,
        "The retry now backs off from 1 s to 30 s and gives up after five tries. The tests pass, and the "
        "old constant is no longer used anywhere.");
    s.lm = 9;
    s.ll = 400;
    put(s.q, "Shall I remove the old constant too?");
    put(s.rp[0], "Yes, remove it");
    put(s.rp[1], "Keep it");
    s.rpCount = 2;
    now(*sc, 3);
  } else if (name == "focus-now-job" || name == "focus-now-job-ended") {
    const bool ended = name == "focus-now-job-ended";
    Session& s =
        addSession(m, 6, "webapp", ended ? AL_SESS_STATE_DONE : AL_SESS_STATE_WORK, ended ? 20 : 25, AL_AGENT_SHELL);
    put(s.sum, "cargo test --release --workspace");
    s.t0 = ended ? NOW - 62 : NOW - 25;
    s.eta = 40;
    if (ended) s.exit = 101;
    now(*sc, 6, !ended, true);
  } else if (name == "focus-now-error") {
    Session& s = addSession(m, 4, "notes", AL_SESS_STATE_ERROR, 300, AL_AGENT_COPILOT);
    meta(s, "main");
    s.ctx = 54;
    s.n = 6;
    s.turn.has = agentlink::TURN_FC | agentlink::TURN_TP | agentlink::TURN_DUR;
    s.turn.fc = 1;
    s.turn.tp = false;
    s.turn.dur = 95;
    put(s.lp, "The build fails: the linker cannot find the new symbol in the notes index.");
    s.lm = 11;
    s.ll = static_cast<uint32_t>(strlen(s.lp));
    using namespace agentui;
    graphOf(*sc, 4,
            {graphNode(KIND_READ), graphNode(KIND_EDIT), graphNode(KIND_SHELL), graphNode(KIND_READ),
             graphNode(KIND_EDIT), graphNode(KIND_SHELL, 2)});
    now(*sc, 4);
  } else if (name == "focus-now-onpc" || name == "focus-handed") {
    // A request that ran out on the reader: the agent waits on the PC.
    Session& s = addSession(m, 3, "docs", AL_SESS_STATE_INPUT, 40);
    meta(s, "main");
    put(s.lp, "Shall I also update the changelog?");
    s.lm = 5;
    s.ll = static_cast<uint32_t>(strlen(s.lp));
    s.pcWhy = AL_CLEAR_WHY_EXPIRED;
    now(*sc, 3);
    if (name == "focus-handed") {
      sc->view.handed = true;
      sc->view.actCount = 0;
    }
  } else if (name == "focus-now-failed") {
    Session& s = addSession(m, 4, "notes", AL_SESS_STATE_IDLE, 120);
    meta(s, "main");
    s.failedTurn = true;
    put(s.er, "API Error: 529 Overloaded. The model is busy; try again in a moment.");
    now(*sc, 4);
  } else if (name == "focus-now-meta") {
    Session& s = addSession(m, 5, "api", AL_SESS_STATE_IDLE, 2 * 3600);
    put(s.br, "feature/session-store-on-sqlite-with-migrations");
    put(s.mdl, "<model>");
    s.pm = AL_PERM_MODE_BYPASS;
    s.ctx = 93;
    s.pr = 2048;
    s.prs = AL_PR_STATE_CHANGES;
    put(s.lp, "Moved the session store to SQLite.");
    s.lm = 3;
    s.ll = static_cast<uint32_t>(strlen(s.lp));
    now(*sc, 5, true, false);
  } else if (name == "focus-trail-small" || name == "focus-trail-full" || name == "focus-trail-empty" ||
             name == "focus-trail-picked") {
    Session& s = addSession(m, 2, "firmware", AL_SESS_STATE_WORK, 14 * 60);
    meta(s, "ota-delta");
    using namespace agentui;
    if (name == "focus-trail-small" || name == "focus-trail-picked") {
      s.n = 7;
      graphOf(*sc, 2,
              {graphNode(KIND_READ), graphNode(KIND_SEARCH), graphNode(KIND_READ), graphNode(KIND_EDIT),
               graphNode(KIND_TEST, 2), graphNode(KIND_EDIT), graphNode(KIND_SHELL, 0)});
    } else if (name == "focus-trail-full") {
      // 76 calls in the turn, the newest 64 held; three sub-agents (explore, task, code review). The
      // model and its mode, the pull request, the context and the last turn's figures.
      s.n = 76;
      s.ctx = 71;
      s.pm = AL_PERM_MODE_ACCEPT_EDITS;
      s.pr = 77;
      s.prs = AL_PR_STATE_APPROVED;
      s.turn.has =
          agentlink::TURN_FC | agentlink::TURN_LA | agentlink::TURN_LR | agentlink::TURN_TP | agentlink::TURN_DUR;
      s.turn.fc = 3;
      s.turn.la = 40;
      s.turn.lr = 12;
      s.turn.tp = true;
      s.turn.dur = 14 * 60;
      agentlink::Graph& g = sc->graph;
      g = agentlink::Graph{};
      g.sid = 2;
      g.drop = 12;
      g.hasGen = true;
      const uint8_t mainKinds[] = {KIND_READ, KIND_EDIT, KIND_SHELL, KIND_SEARCH, KIND_EDIT, KIND_GIT, KIND_READ};
      const uint8_t subKinds[] = {KIND_READ, KIND_SEARCH, KIND_READ, KIND_WEB, KIND_READ};
      int k = 0;
      const auto push = [&g](const uint16_t node) {
        if (g.count < agentlink::GRAPH_MAX_NODES) g.nodes[g.count++] = node;
      };
      for (int i = 0; i < 6; ++i) push(graphNode(mainKinds[k++ % 7]));
      push(graphNode(KIND_AGENT));
      push(graphNode(KIND_AGENT));
      push(graphNode(KIND_AGENT));
      // Three lanes interleaved, each forking and merging.
      for (int i = 0; i < 9; ++i) {
        for (uint8_t lane = 1; lane <= 3; ++lane) {
          const bool fork = i == 0;
          const bool merge = i == 8 - lane;  // they stop one after another
          if (i > 8 - lane) continue;
          push(graphNode(subKinds[(i + lane) % 5], lane == 2 && i == 3 ? 2 : 1, lane, fork, merge));
        }
      }
      while (g.count < 62) push(graphNode(mainKinds[k++ % 7], g.count == 50 ? 2 : 1));
      push(graphNode(KIND_TEST));
      push(graphNode(KIND_SHELL, 0));
      g.la[1] = 1;
      g.la[2] = 2;
      g.la[3] = 4;
      g.lanes = 4;
    } else {
      s.n = 0;
      sc->graph = agentlink::Graph{};
      sc->graph.sid = 2;
    }
    now(*sc, 2);
    sc->view.trail = true;
    sc->view.leaf = FocusLeaf::Trail;
    sc->view.actCount = 0;  // Details has nothing to press
    if (name == "focus-trail-picked") {
      sc->view.trailSel = 4;  // the tests, which failed
      sc->view.trailWord = "Tests";
    }
  } else {
    return nullptr;
  }
  if (sc->view.leaf == FocusLeaf::Request && sc->view.hasRequest) sheet(sc->view);
  if (name == "focus-sheet" || name == "focus-sheet-locked") sc->view.sheet = true;
  return sc;
}

void drawFocusScene(FocusScene& scene, RecordCanvas& canvas, agentui::FocusLayout* layoutOut) {
  agentui::FocusLayout layout;
  agentui::layoutFocus(X4PRO_AREA, scene.view, layout);
  agentui::indexFocusExcerpt(canvas, layout.text.w, scene.view.excerpt);
  agentui::fitFocusRule(canvas, layout, scene.view);
  agentui::drawFocus(canvas, layout, scene.view);
  if (layoutOut) *layoutOut = layout;
}

}  // namespace scenes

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
  if (s) agentui::focusNowFrom(*s, a != nullptr, a && a->questionCount > 0, NOW, privacy, v);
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

void question(Attention& a, const uint8_t q, const char* header, const char* text,
              std::initializer_list<const char*> opts) {
  agentlink::Question& qu = a.questions[q];
  put(qu.header, header);
  put(qu.text, text);
  for (const char* o : opts) put(qu.opts[qu.optCount++], o);
  if (a.questionCount <= q) a.questionCount = static_cast<uint8_t>(q + 1);
}

}  // namespace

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
  return {"focus-request-diff",
          "focus-request-plan",
          "focus-request-command",
          "focus-request-norule",
          "focus-request-loading",
          "focus-options",
          "focus-question",
          "focus-form",
          "focus-notice",
          "focus-now-basic",
          "focus-lost",
          "focus-refused"};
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
  } else if (name == "focus-request-command") {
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
    for (uint8_t i = 0; i < a.optCount; ++i) addAct(sc->view, FocusAct::Option, a.opts[i], i);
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
  } else if (name == "focus-form") {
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
    sc->view.qIndex = 1;
    build(*sc, 5);
    for (uint8_t q = 0; q < a.questionCount; ++q) {
      for (uint8_t o = 0; o < a.questions[q].optCount; ++o) {
        addAct(sc->view, FocusAct::Toggle, a.questions[q].opts[o], q, o, q == 0 && o == 1);
      }
    }
    addAct(sc->view, FocusAct::OnPc);  // no Send: not every question is picked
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
  } else if (name == "focus-now-basic") {
    Session& s = addSession(m, 2, "firmware", AL_SESS_STATE_WORK, 14 * 60);
    meta(s, "ota-delta");
    agentlink::pushStep(s, Step::Read, NOW - 90);
    agentlink::pushStep(s, Step::Run, NOW - 40);
    agentlink::pushStep(s, Step::Edit, NOW - 5);
    put(s.sum, "Porting the display driver to the new panel");
    s.lm = 7;
    s.ll = static_cast<uint32_t>(strlen(REVIEW_MESSAGE));
    put(s.lp, REVIEW_MESSAGE);
    build(*sc, 2);
    addAct(sc->view, FocusAct::Message);
    addAct(sc->view, FocusAct::Keys);
    addAct(sc->view, FocusAct::OnPc);
  } else {
    return nullptr;
  }
  return sc;
}

void drawFocusScene(FocusScene& scene, RecordCanvas& canvas, agentui::FocusLayout* layoutOut) {
  agentui::FocusLayout layout;
  agentui::layoutFocus(X4PRO_AREA, scene.view, layout);
  agentui::indexFocusExcerpt(canvas, layout.text.w, scene.view.excerpt);
  agentui::drawFocus(canvas, layout, scene.view);
  if (layoutOut) *layoutOut = layout;
}

}  // namespace scenes

#include "DeckScenes.h"

#include <cstdio>
#include <cstring>

#include "Scenes.h"

using agentlink::Attention;
using agentlink::Model;
using agentlink::Session;
using agentlink::Step;

namespace scenes {

namespace {

void put(char* dst, const size_t cap, const char* src) { agentlink::copyText(dst, cap, src, strlen(src)); }
template <size_t N>
void put(char (&dst)[N], const char* src) {
  put(dst, N, src);
}

void steps(Session& s, Step a, Step b, Step c) {
  agentlink::pushStep(s, c, NOW - 90);
  agentlink::pushStep(s, b, NOW - 40);
  agentlink::pushStep(s, a, NOW - 5);
}

void doneTurn(Session& s) {
  s.turn.has = agentlink::TURN_FC | agentlink::TURN_LA | agentlink::TURN_LR | agentlink::TURN_TP | agentlink::TURN_DUR;
  s.turn.fc = 3;
  s.turn.la = 40;
  s.turn.lr = 12;
  s.turn.tp = true;
  s.turn.dur = 720;
}

void approval(Model& m, const uint32_t sid) {
  Attention& a = addRequest(m, 100 + sid, sid, AL_ATT_KIND_APPROVAL);
  put(a.title, "Run shell command");
  put(a.note, "Build, then run the unit tests once");
  put(a.text, "npm run build && npm test -- --watch=false --reporter=dot --bail");
  a.leftMs = 48000;
  a.arrivedMs = NOW_MS;
  Session* s = m.sessionFor(sid, false, 0);
  put(s->tool, "Bash");
}

void question(Model& m, const uint32_t sid) {
  Attention& a = addRequest(m, 100 + sid, sid, AL_ATT_KIND_QUESTION);
  put(a.title, "Question");
  a.questionCount = 1;
  put(a.questions[0].header, "Port");
  put(a.questions[0].text, "Which port should the server use while the old one is still taken?");
  put(a.questions[0].opts[0], "8080");
  put(a.questions[0].opts[1], "3000");
  put(a.questions[0].opts[2], "5173");
  put(a.questions[0].opts[3], "Pick a free one");
  a.questions[0].optCount = 4;
  Session* s = m.sessionFor(sid, false, 0);
  put(s->tool, "AskUserQuestion");
}

void meta(Session& s, const char* branch, const uint8_t ctx) {
  put(s.mdl, "<model>");
  put(s.br, branch);
  s.ctx = ctx;
}

// The six agents of PLAN 7.2's mockup.
void sixAgents(Model& m) {
  Session& web = addSession(m, 1, "webapp", AL_SESS_STATE_INPUT, 120);
  meta(web, "feat/login", 62);
  web.pm = AL_PERM_MODE_PLAN;
  web.pr = 128;
  approval(m, 1);
  Session& fw = addSession(m, 2, "firmware", AL_SESS_STATE_WORK, 14 * 60);
  meta(fw, "main", 48);
  steps(fw, Step::Edit, Step::Run, Step::Read);
  put(fw.sum, "Porting the display driver");
  Session& infra = addSession(m, 3, "infra", AL_SESS_STATE_DONE, 3600);
  meta(infra, "fix/retry", 31);
  doneTurn(infra);
  Session& notes = addSession(m, 4, "notes", AL_SESS_STATE_ERROR, 3 * 3600);
  put(notes.sum, "npm test failed in 3 suites");
  notes.ctx = 12;
  Session& api = addSession(m, 5, "api", AL_SESS_STATE_INPUT, 5 * 60);
  meta(api, "main", 88);
  question(m, 5);
  addSession(m, 6, "docs", AL_SESS_STATE_IDLE, 2 * 86400);
}

void inputs(DeckScene& sc) {
  agentui::DeckInputs& in = sc.in;
  in.linked = true;
  in.linkMark = agentui::LinkMark::Usb;
  in.host = "<pc>";
  in.privacy = AL_PRIVACY_FULL;
  in.nowUnix = NOW;
  in.nowMs = NOW_MS + 2000;
  in.battery = 3;
  in.tzOffsetMin = 60;
  in.usage = &sc.usage;
  in.graph = &sc.graph;
  in.searching = "Waiting for the PC";
  in.windowLabel[0] = "5h";
  in.windowLabel[1] = "wk";
}

}  // namespace

Session& addSession(Model& m, const uint32_t sid, const char* repo, const uint8_t state, const uint32_t ageS,
                    const uint8_t agent) {
  Session probe;
  probe.state = state;
  Session* s = m.sessionFor(sid, true, agentlink::sessionRank(probe) + 1);
  s->state = state;
  s->agent = agent;
  s->tst = NOW - ageS;
  s->t0 = s->tst - 600;
  if (state == AL_SESS_STATE_INPUT) s->sub = AL_INPUT_SUB_APPROVAL;
  put(s->repo, sizeof(s->repo), repo);
  return *s;
}

Attention& addRequest(Model& m, const uint32_t rid, const uint32_t sid, const uint8_t kind) {
  Attention* a = m.addAttention(rid);
  a->sid = sid;
  a->kind = kind;
  return *a;
}

agentlink::Usage freshUsage() {
  agentlink::Usage u;
  u.at = NOW - 60;
  u.rxMs = NOW_MS - 60000;
  u.has = agentlink::USAGE_H5 | agentlink::USAGE_H5R | agentlink::USAGE_WK | agentlink::USAGE_WKR;
  u.h5 = 42;
  u.h5r = NOW + 2 * 3600 + 10 * 60;
  u.wk = 18;
  u.wkr = NOW + 3 * 86400 + 5 * 3600;
  return u;
}

std::vector<std::string> deckSceneNames() {
  return {"deck-request", "deck-question", "deck-working", "deck-done-tall", "deck-error",
          "deck-job",     "deck-12",       "deck-12-p2",   "deck-lost",      "deck-empty",
          "deck-never",   "deck-nopc",     "deck-btoff",   "deck-blot",      "deck-meta",
          "deck-desk",    "deck-nousage",  "gauges",       "gauges-unknown", "gauges-lost"};
}

std::unique_ptr<DeckScene> makeDeckScene(const std::string& name) {
  auto sc = std::make_unique<DeckScene>();
  sc->name = name;
  sc->usage = freshUsage();
  inputs(*sc);
  Model& m = sc->model;
  if (name == "deck-request" || name == "deck-lost" || name == "deck-meta" || name == "deck-nousage" ||
      name == "deck-desk") {
    if (name == "deck-nousage") sc->usage = agentlink::Usage{};  // the status line never fed the daemon
    sixAgents(m);
    if (name == "deck-lost") sc->lost = true;
    if (name == "deck-meta") {
      sc->in.privacy = AL_PRIVACY_META;
      sc->in.linkMark = agentui::LinkMark::Ble;
    }
    if (name == "deck-desk") {
      // Desk mode on a USB host: one-line rows, the pin underlined.
      sc->in.linkMark = agentui::LinkMark::Usb;
      sc->in.desk = agentui::DeskPin::On;
    }
  } else if (name == "deck-question") {
    Session& api = addSession(m, 5, "api", AL_SESS_STATE_INPUT, 5 * 60);
    meta(api, "main", 88);
    question(m, 5);
    Session& fw = addSession(m, 2, "firmware", AL_SESS_STATE_WORK, 14 * 60);
    steps(fw, Step::Edit, Step::Run, Step::Read);
    fw.ctx = 48;
    addSession(m, 6, "docs", AL_SESS_STATE_IDLE, 2 * 86400);
  } else if (name == "deck-working") {
    Session& web = addSession(m, 1, "webapp", AL_SESS_STATE_WORK, 3 * 60);
    meta(web, "feat/login", 62);
    put(web.sum, "Wiring the login form to the session API and adding its tests");
    put(web.tool, "Edit");
    steps(web, Step::Edit, Step::Read, Step::Search);
    // The daemon's graph: the main lane, a sub-agent's calls raised, one failure, the last running.
    agentlink::Graph& g = sc->graph;
    g.sid = 1;
    const uint16_t nodes[] = {1 | 16, 4 | 16,  6 | 16 | 512, 1 | 16 | 64, 5 | 16 | 64, 4 | 16 | 64 | 1024,
                              2 | 16, 10 | 32, 2 | 16,       9 | 16,      2 | 16,      3};
    g.count = sizeof(nodes) / sizeof(nodes[0]);
    for (int i = 0; i < g.count; ++i) g.nodes[i] = nodes[i];
    addSession(m, 6, "docs", AL_SESS_STATE_IDLE, 2 * 86400);
  } else if (name == "deck-done-tall") {
    Session& infra = addSession(m, 3, "infra", AL_SESS_STATE_DONE, 3600);
    meta(infra, "fix/retry", 31);
    infra.pr = 131;
    infra.prs = AL_PR_STATE_APPROVED;
    doneTurn(infra);
    put(infra.lp,
        "The retry now backs off from 1 s to 30 s and gives up after five tries. The tests pass. I left the old "
        "constant in place because the worker still reads it.");
    put(infra.q, "Shall I remove the old constant too?");
    put(infra.rp[0], "Yes, remove it");
    put(infra.rp[1], "Keep it");
    infra.rpCount = 2;
    // The highest rank first: put the others below it in time.
    Session& fw = addSession(m, 2, "firmware", AL_SESS_STATE_DONE, 14 * 60 + 3600);
    fw.ctx = 48;
    fw.turn.has = agentlink::TURN_FC | agentlink::TURN_DUR;
    fw.turn.fc = 2;
    fw.turn.dur = 300;
    addSession(m, 6, "docs", AL_SESS_STATE_IDLE, 2 * 86400);
    sc->usage.has |= agentlink::USAGE_WKO;
    sc->usage.wk = 91;
    sc->usage.wko = NOW + 86400 + 2 * 3600;
  } else if (name == "deck-error") {
    Session& notes = addSession(m, 4, "notes", AL_SESS_STATE_ERROR, 3 * 60);
    meta(notes, "main", 12);
    put(notes.sum, "npm test failed in 3 suites: the date parser rejects ISO weeks");
    notes.turn.has = agentlink::TURN_TP | agentlink::TURN_DUR;
    notes.turn.tp = false;
    notes.turn.dur = 260;
    addSession(m, 6, "docs", AL_SESS_STATE_IDLE, 2 * 86400);
  } else if (name == "deck-job") {
    Session& job = addSession(m, 7, "firmware", AL_SESS_STATE_WORK, 0, AL_AGENT_SHELL);
    job.t0 = NOW - 340;
    job.eta = 600;
    put(job.tool, "cargo");
    put(job.sum, "cargo build --release --target thumbv7em-none-eabihf");
    put(job.br, "main");
    Session& ok = addSession(m, 9, "docs", AL_SESS_STATE_DONE, 1800, AL_AGENT_SHELL);
    ok.exit = 0;
    ok.t0 = ok.tst - 95;
    put(ok.sum, "mkdocs build");
    addSession(m, 1, "webapp", AL_SESS_STATE_IDLE, 3 * 3600);
  } else if (name == "deck-12" || name == "deck-12-p2") {
    sixAgents(m);
    const char* more[] = {"cli", "site", "bench", "proto", "ops", "lab"};
    for (int i = 0; i < 6; ++i) {
      Session& s = addSession(m, 20 + i, more[i], i % 2 ? AL_SESS_STATE_WORK : AL_SESS_STATE_IDLE, 600 * (i + 1));
      if (i % 2) steps(s, Step::Read, Step::Search, Step::Edit);
      s.ctx = static_cast<uint8_t>(10 + 13 * i);
    }
    sc->in.page = name == "deck-12" ? 0 : 1;
  } else if (name == "deck-empty") {
    // Linked, no sessions.
  } else if (name == "deck-blot") {
    // The same with the fun on (FUN.md): Blot sleeps where the PC's mark was.
    sc->in.blot = true;
  } else if (name == "deck-never" || name == "deck-nopc" || name == "deck-btoff") {
    // Not linked: never paired, a PC known and not there, Bluetooth off.
    sc->in.linked = false;
    sc->in.paired = name == "deck-nopc";
    sc->in.radioOff = name == "deck-btoff";
    sc->in.blot = true;
    sc->usage = agentlink::Usage{};
  } else if (name == "gauges" || name == "gauges-lost") {
    sixAgents(m);
    sc->lost = name == "gauges-lost";
    sc->usage.has |= agentlink::USAGE_WKO;
    sc->usage.wk = 91;
    sc->usage.wko = NOW + 86400 + 2 * 3600;
  } else if (name == "gauges-unknown") {
    addSession(m, 6, "docs", AL_SESS_STATE_IDLE, 2 * 86400);
    sc->usage.at = NOW - 2 * 3600;  // stale
  } else {
    return nullptr;
  }
  return sc;
}

void drawDeckScene(const DeckScene& sc, RecordCanvas& canvas, agentui::DeckView* viewOut,
                   agentui::DeckLayout* layoutOut) {
  agentui::DeckView view;
  agentui::buildDeckView(sc.in.linked ? &sc.model : nullptr, sc.in, view);
  if (sc.lost) {
    agentui::DeckInputs down = sc.in;
    down.linked = false;
    agentui::buildDeckView(nullptr, down, view);
  }
  agentui::DeckLayout layout;
  agentui::layoutDeck(X4PRO_AREA, view, layout);
  agentui::drawDeck(canvas, layout, view);
  if (viewOut) *viewOut = view;
  if (layoutOut) *layoutOut = layout;
}

void drawGaugesScene(const DeckScene& sc, RecordCanvas& canvas, agentui::GaugesView* viewOut,
                     agentui::GaugesLayout* layoutOut) {
  agentui::GaugesView view;
  agentui::buildGaugesView(sc.in.linked ? &sc.model : nullptr, sc.in, view);
  if (sc.lost) {
    agentui::DeckInputs down = sc.in;
    down.linked = false;
    agentui::buildGaugesView(nullptr, down, view);
  }
  agentui::GaugesLayout layout;
  agentui::layoutGauges(X4PRO_AREA, view, layout);
  agentui::drawGauges(canvas, layout, view);
  if (viewOut) *viewOut = view;
  if (layoutOut) *layoutOut = layout;
}

}  // namespace scenes

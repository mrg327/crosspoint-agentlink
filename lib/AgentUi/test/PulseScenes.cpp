#include "PulseScenes.h"

#include <cstring>

#include "DeckScenes.h"
#include "Scenes.h"

using agentlink::Model;
using agentlink::Session;

namespace scenes {

namespace {

void put(char* dst, const size_t cap, const char* src) { agentlink::copyText(dst, cap, src, strlen(src)); }

void turn(Session& s) {
  s.turn.has = agentlink::TURN_FC | agentlink::TURN_LA | agentlink::TURN_LR | agentlink::TURN_TP;
  s.turn.fc = 3;
  s.turn.la = 40;
  s.turn.lr = 12;
  s.turn.tp = true;
}

// A finish this link watched, not seen anywhere.
void finished(Session& s, const uint32_t n) {
  s.finished = n;
  s.seen = false;
}

// The lines of a book page, as the reader sets them in its own font.
constexpr const char* PAGE[] = {
    "It was the best of times, it",    "was the worst of times, it was",  "the age of wisdom, it was the",
    "age of foolishness, it was the",  "epoch of belief, it was the",     "epoch of incredulity, it was",
    "the season of Light, it was the", "season of Darkness, it was the",  "spring of hope, it was the",
    "winter of despair, we had",       "everything before us, we had",    "nothing before us, we were all",
    "going direct to Heaven, we were", "all going direct the other way.",
};

}  // namespace

std::vector<std::string> pulseSceneNames() {
  return {"pulse-page", "pulse-pips",  "pulse-request", "pulse-request-more",
          "pulse-done", "pulse-error", "pulse-overlay"};
}

std::unique_ptr<PulseScene> makePulseScene(const std::string& name) {
  auto sc = std::make_unique<PulseScene>();
  sc->name = name;
  sc->in.linked = true;
  sc->in.nowUnix = NOW;
  sc->in.nowMs = NOW_MS;
  sc->in.privacy = AL_PRIVACY_FULL;
  Model& m = sc->model;
  if (name == "pulse-page") {
    // The page alone: one agent, idle (no mark).
    addSession(m, 5, "docs", AL_SESS_STATE_IDLE, 3000);
  } else if (name == "pulse-pips") {
    // Two at work, one finished and one failed unseen, one waiting at its terminal (no head), one idle
    // (no mark): five pips, four and "+1".
    addSession(m, 1, "webapp", AL_SESS_STATE_WORK, 30);
    addSession(m, 2, "firmware", AL_SESS_STATE_WORK, 90);
    finished(addSession(m, 3, "infra", AL_SESS_STATE_DONE, 200), 1);
    finished(addSession(m, 4, "notes", AL_SESS_STATE_ERROR, 400), 2);
    addSession(m, 5, "docs", AL_SESS_STATE_IDLE, 3000);
    addSession(m, 6, "api", AL_SESS_STATE_INPUT, 10);
    agentlink::Attention& a = addRequest(m, 106, 6, AL_ATT_KIND_APPROVAL);
    a.arrivedMs = NOW_MS - 60000;
    a.hush = true;
    sc->memory.hideDone(1);  // the done head was swiped away; the pip stays until it is seen
    sc->memory.hideDone(2);
  } else if (name == "pulse-request" || name == "pulse-request-more" || name == "pulse-overlay") {
    addSession(m, 1, "webapp", AL_SESS_STATE_INPUT, 5);
    put(m.sessionFor(1, false, 0)->tool, sizeof(Session::tool), "Bash");
    agentlink::Attention& a = addRequest(m, 101, 1, AL_ATT_KIND_APPROVAL);
    a.arrivedMs = NOW_MS - 3000;
    put(a.title, sizeof(a.title), "Run shell command");
    put(a.text, sizeof(a.text), "npm test");
    addSession(m, 2, "firmware", AL_SESS_STATE_WORK, 90);
    if (name == "pulse-overlay") sc->in.pips = false;  // the marks off: no band, no pips
    if (name == "pulse-request-more") {
      addSession(m, 3, "infra", AL_SESS_STATE_INPUT, 20);
      addRequest(m, 103, 3, AL_ATT_KIND_QUESTION).arrivedMs = NOW_MS - 2500;
      addSession(m, 4, "notes", AL_SESS_STATE_INPUT, 40);
      addRequest(m, 104, 4, AL_ATT_KIND_APPROVAL).arrivedMs = NOW_MS - 1000;
    }
  } else if (name == "pulse-done") {
    Session& s = addSession(m, 3, "infra", AL_SESS_STATE_DONE, 5);
    finished(s, 4);
    turn(s);
    put(s.sum, sizeof(Session::sum), "Fix the flaky upload test");
    addSession(m, 1, "webapp", AL_SESS_STATE_WORK, 30);
  } else if (name == "pulse-error") {
    Session& s = addSession(m, 4, "notes", AL_SESS_STATE_ERROR, 5);
    finished(s, 5);
    s.turn.has = agentlink::TURN_FC | agentlink::TURN_LA | agentlink::TURN_LR;
    s.turn.fc = 1;
    s.turn.la = 6;
    s.turn.lr = 2;
    put(s.sum, sizeof(Session::sum), "Migrate the notes index");
    put(s.er, sizeof(Session::er), "API Error: 529 Overloaded");
  } else {
    return nullptr;
  }
  return sc;
}

int bookBand(const PulseScene& scene) { return scene.in.pips ? agentui::PULSE_BAND_H : 0; }

agentui::Box bookText(const PulseScene& scene) {
  const agentui::Box area = X4PRO_AREA;
  const int top = area.y + bookBand(scene) + BOOK_MARGIN_MIN;
  return agentui::Box{area.x, top, area.w, area.bottom() - 40 - top};
}

void drawPulseScene(PulseScene& scene, RecordCanvas& canvas, agentui::PulseView* view) {
  const agentui::Box text = bookText(scene);
  const int lineH = agentui::LINE_H[static_cast<int>(agentui::Font::Read)];
  int y = text.y;
  for (const char* line : PAGE) {
    if (y + lineH > text.bottom()) break;
    canvas.text(agentui::Font::Read, text.x + agentui::v2::MARGIN, y, line, strlen(line), true);
    y += lineH + 8;
  }
  agentui::PulseView v;
  agentui::buildPulseView(&scene.model, scene.in, scene.memory, v);
  agentui::drawPulse(canvas, X4PRO_AREA, v);
  if (view) *view = v;
}

}  // namespace scenes

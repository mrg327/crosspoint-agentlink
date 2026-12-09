#include "ColophonScenes.h"

#include <AgentLink/Model.h>

#include "DeckScenes.h"
#include "Scenes.h"

using agentlink::Model;
using agentlink::Session;
using agentui::DayLedger;
using agentui::Mood;

namespace scenes {

namespace {

struct Finish {
  int hour;
  int minute;
  bool failed;
  uint16_t files;
  uint32_t added;
  uint32_t removed;
  uint32_t seconds;
};

// One finish seen by the reader: the session sits finished in the model, the ledger scans it.
void see(DayLedger& ledger, const uint32_t sid, const Finish& f, const int daysAgo, const uint32_t nowUnix) {
  Model m;
  Session* s = m.sessionFor(sid, true, 0);
  s->state = f.failed ? AL_SESS_STATE_ERROR : AL_SESS_STATE_DONE;
  s->tst = colophonAt(f.hour, f.minute, daysAgo);
  if (f.seconds) {
    s->turn.has = agentlink::TURN_FC | agentlink::TURN_LA | agentlink::TURN_LR | agentlink::TURN_DUR;
    s->turn.fc = f.files;
    s->turn.la = f.added;
    s->turn.lr = f.removed;
    s->turn.dur = f.seconds;
  }
  agentui::ledgerScan(ledger, m, nowUnix, COLOPHON_TZ_MIN);
}

// `days` earlier days with a finished turn each, the oldest first, then today's finishes.
void fill(ColophonScene& sc, const int days, const Finish* today, const size_t count) {
  uint32_t sid = 1;
  for (int ago = days; ago >= 1; --ago) {
    see(sc.ledger, sid++, Finish{16, 0, false, 2, 30, 4, 600}, ago, colophonAt(18, 0, ago));
  }
  for (size_t i = 0; i < count; ++i) see(sc.ledger, sid++, today[i], 0, sc.nowUnix);
  // The day has begun even when nothing finished in it.
  agentui::ledgerRoll(sc.ledger, sc.nowUnix, COLOPHON_TZ_MIN);
}

}  // namespace

uint32_t colophonAt(const int hour, const int minute, const int daysAgo) {
  const uint32_t local = NOW + COLOPHON_TZ_MIN * 60;
  const uint32_t midnight = local - local % 86400 - COLOPHON_TZ_MIN * 60;
  return midnight - static_cast<uint32_t>(daysAgo) * 86400 + static_cast<uint32_t>(hour * 3600 + minute * 60);
}

std::vector<std::string> colophonSceneNames() {
  return {"colophon-day", "colophon-busy", "colophon-alert", "colophon-failed", "colophon-first"};
}

std::unique_ptr<ColophonScene> makeColophonScene(const std::string& name) {
  auto sc = std::make_unique<ColophonScene>();
  sc->name = name;
  if (name == "colophon-day") {
    // A full working day, put down at 21:40: thirty-one turns, one failed, a fifth day in a row.
    static constexpr Finish DAY[] = {
        {8, 10, false, 2, 40, 6, 420},     {8, 50, false, 1, 12, 3, 300},     {9, 5, false, 4, 120, 30, 900},
        {9, 20, false, 3, 64, 10, 600},    {9, 40, false, 2, 31, 8, 500},     {10, 2, false, 6, 210, 44, 1300},
        {10, 30, false, 1, 9, 2, 240},     {10, 44, false, 2, 51, 12, 520},   {10, 58, false, 3, 70, 9, 610},
        {11, 15, false, 5, 180, 60, 1500}, {11, 50, true, 0, 0, 0, 380},      {13, 5, false, 2, 22, 4, 330},
        {13, 40, false, 3, 48, 16, 700},   {14, 1, false, 1, 15, 1, 200},     {14, 12, false, 4, 96, 21, 840},
        {14, 25, false, 2, 33, 5, 410},    {14, 39, false, 3, 61, 17, 650},   {14, 50, false, 1, 8, 8, 180},
        {14, 58, false, 2, 27, 3, 300},    {15, 10, false, 6, 240, 80, 1700}, {15, 44, false, 2, 19, 6, 280},
        {16, 3, false, 3, 55, 12, 560},    {16, 20, false, 1, 11, 2, 210},    {16, 41, false, 2, 37, 9, 450},
        {16, 55, false, 4, 88, 26, 900},   {17, 30, false, 2, 24, 7, 390},    {17, 48, false, 1, 6, 1, 150},
        {19, 15, false, 3, 72, 14, 800},   {20, 5, false, 2, 41, 11, 500},    {20, 40, false, 1, 13, 4, 260},
        {21, 10, false, 2, 29, 5, 340},
    };
    sc->nowUnix = colophonAt(21, 40);
    sc->mood = Mood::Happy;
    fill(*sc, 4, DAY, sizeof(DAY) / sizeof(DAY[0]));
  } else if (name == "colophon-busy") {
    // Lunch: agents still at work, a run of twelve days.
    static constexpr Finish DAY[] = {
        {9, 12, false, 3, 80, 20, 700}, {9, 48, false, 1, 14, 2, 260},  {10, 31, false, 5, 310, 95, 2100},
        {11, 7, false, 2, 45, 12, 480}, {11, 52, false, 2, 38, 6, 520},
    };
    sc->nowUnix = colophonAt(12, 30);
    sc->mood = Mood::Busy;
    fill(*sc, 11, DAY, sizeof(DAY) / sizeof(DAY[0]));
  } else if (name == "colophon-alert") {
    // Put down while a request waits; yesterday was a day off.
    static constexpr Finish DAY[] = {
        {14, 20, false, 2, 60, 15, 600},
        {15, 5, false, 1, 20, 0, 300},
        {15, 30, false, 3, 90, 40, 1100},
    };
    sc->nowUnix = colophonAt(16, 10);
    sc->mood = Mood::Alert;
    see(sc->ledger, 90, Finish{11, 0, false, 1, 5, 1, 100}, 3, colophonAt(12, 0, 3));
    see(sc->ledger, 91, Finish{11, 0, false, 1, 5, 1, 100}, 2, colophonAt(12, 0, 2));
    fill(*sc, 0, DAY, sizeof(DAY) / sizeof(DAY[0]));
  } else if (name == "colophon-failed") {
    // A hard evening: the last turns failed.
    static constexpr Finish DAY[] = {
        {17, 20, false, 2, 60, 15, 600},
        {18, 5, true, 0, 0, 0, 240},
        {18, 30, true, 0, 0, 0, 900},
    };
    sc->nowUnix = colophonAt(18, 50);
    sc->mood = Mood::Sad;
    fill(*sc, 2, DAY, sizeof(DAY) / sizeof(DAY[0]));
  } else if (name == "colophon-first") {
    // The first day: one turn, from an agent that sends no figures, and nothing running.
    static constexpr Finish DAY[] = {{7, 30, false, 0, 0, 0, 0}};
    sc->nowUnix = colophonAt(7, 45);
    sc->mood = Mood::Asleep;
    fill(*sc, 0, DAY, 1);
  } else {
    return nullptr;
  }
  return sc;
}

void drawColophonScene(const ColophonScene& scene, RecordCanvas& canvas, agentui::ColophonView* view,
                       agentui::ColophonLayout* layout) {
  agentui::ColophonView v;
  agentui::buildColophon(v, scene.ledger, scene.nowUnix, COLOPHON_TZ_MIN, scene.mood);
  agentui::ColophonLayout l;
  agentui::layoutColophon(X4PRO_AREA, l);
  agentui::drawColophon(canvas, l, v);
  if (view) *view = v;
  if (layout) *layout = l;
}

}  // namespace scenes

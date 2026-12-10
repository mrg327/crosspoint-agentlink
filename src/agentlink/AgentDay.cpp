#if defined(CROSSPOINT_AGENTLINK)
#include "AgentDay.h"

#include <AgentUi/Colophon.h>
#include <Arduino.h>
#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Preferences.h>
#include <TrustedTime.h>

#include <atomic>
#include <cstring>

#include "AgentLinkService.h"
#include "activities/agentlink/AgentCanvas.h"
#include "activities/agentlink/AgentScreens.h"

namespace agentday {
namespace {

constexpr const char* PREFS_NAMESPACE = "alink";
constexpr const char* PREFS_DAY = "day";
constexpr const char* PREFS_AGE = "age";
constexpr uint32_t SCAN_MS = 2000;

// What is stored: the ledger and the zone it was counted in, for a sleep without a link.
struct Stored {
  agentui::DayLedger ledger;
  int16_t tzMin = 0;
  uint16_t reserved = 0;
};

Stored stored;
bool dirty = false;
uint32_t scannedAt = 0;
// The page's inputs, taken on the way to sleep.
agentui::Mood mood = agentui::Mood::Asleep;
uint32_t pageUnix = 0;
bool live = false;
// Blot II: his age in days, and the two touches. The flags are set on the main loop and cleared by
// the paint that shows them, on the render task.
uint16_t petAge = 0;
std::atomic<bool> petWaking{false};
std::atomic<bool> petThanks{false};

void savePetAge() {
  Preferences prefs;
  if (!prefs.begin(PREFS_NAMESPACE, /*readOnly=*/false)) return;
  prefs.putUShort(PREFS_AGE, petAge);
  prefs.end();
}

// The ledger is about to roll (or not): a day on which a turn finished, left behind, ages Blot.
void rolled(const bool dayCounted, const uint32_t dayBefore) {
  if (!dayCounted || stored.ledger.day == dayBefore || petAge == UINT16_MAX) return;
  ++petAge;
  savePetAge();
  LOG_INF("ALINK", "blot: day %u", static_cast<unsigned>(petAge));
}

void scan(const agentlink::Link& link) {
  const uint32_t now = link.unixNow();
  if (now == 0) return;  // no welcome yet: no clock
  if (stored.tzMin != link.tzOffsetMin()) {
    stored.tzMin = link.tzOffsetMin();
    dirty = true;
  }
  // A ledger from a day that has not come (it was counted on a wrong clock) would never roll: the
  // PC's clock is the one to trust, so it starts again.
  if (stored.ledger.day > agentui::localDay(now, stored.tzMin) + 1) {
    LOG_INF("ALINK", "day %u is ahead of the PC's clock: ledger cleared", static_cast<unsigned>(stored.ledger.day));
    stored.ledger = agentui::DayLedger{};
    dirty = true;
  }
  const bool counted = agentui::ledgerDayCounts(stored.ledger);
  const uint32_t before = stored.ledger.day;
  const bool changed = agentui::ledgerScan(stored.ledger, link.model(), now, stored.tzMin);
  rolled(counted, before);
  if (!changed) return;
  dirty = true;
  LOG_INF("ALINK", "day %u: done %u failed %u run %u", static_cast<unsigned>(stored.ledger.day),
          static_cast<unsigned>(stored.ledger.done), static_cast<unsigned>(stored.ledger.failed),
          static_cast<unsigned>(agentui::ledgerStreak(stored.ledger)));
}

}  // namespace

void begin() {
  Preferences prefs;
  if (!prefs.begin(PREFS_NAMESPACE, /*readOnly=*/true)) return;  // never saved
  Stored read;
  const size_t n = prefs.getBytes(PREFS_DAY, &read, sizeof(read));
  petAge = prefs.getUShort(PREFS_AGE, 0);
  prefs.end();
  // Another size or version: start again rather than read it wrong.
  if (n == sizeof(read) && read.ledger.version == agentui::LEDGER_VERSION) stored = read;
}

void tick(const agentlink::Link& link) {
  const uint32_t now = millis();
  if (now - scannedAt < SCAN_MS) return;
  scannedAt = now;
  if (link.state() == agentlink::LinkState::Linked) scan(link);
}

void beforeSleep(const agentlink::Link* link) {
  mood = agentui::Mood::Asleep;
  live = false;
  pageUnix = 0;
  if (link && link->state() == agentlink::LinkState::Linked && link->unixNow()) {
    scan(*link);
    mood = agentui::moodOf(link->model());
    live = mood != agentui::Mood::Asleep;
    pageUnix = link->unixNow();
  } else {
    // No PC in reach: the reader's own clock, when it can be trusted, and Blot asleep.
    const int64_t t = trustedtime::trustedNow();
    if (t > 0) pageUnix = static_cast<uint32_t>(t);
    const bool counted = agentui::ledgerDayCounts(stored.ledger);
    const uint32_t before = stored.ledger.day;
    if (agentui::ledgerRoll(stored.ledger, pageUnix, stored.tzMin)) dirty = true;
    rolled(counted, before);
  }
  if (!dirty) return;
  Preferences prefs;
  if (!prefs.begin(PREFS_NAMESPACE, /*readOnly=*/false)) return;
  prefs.putBytes(PREFS_DAY, &stored, sizeof(stored));
  prefs.end();
  dirty = false;
}

bool posterDue() {
  return agentlinksvc::funMode() >= 2 && agentui::colophonDue(stored.ledger, pageUnix, stored.tzMin, live);
}

void drawPoster(GfxRenderer& renderer) {
  const uint32_t started = millis();
  agentui::ColophonView view;
  agentui::buildColophon(view, stored.ledger, pageUnix, stored.tzMin, petAge);
  view.dayWord = tr(STR_AGENTS_DAY);
  const agentscreens::Box a = agentscreens::screenArea(renderer);
  agentui::ColophonLayout layout;
  agentui::layoutColophon(agentui::Box{a.x, a.y, a.w, a.h}, layout);
  GfxCanvas canvas(renderer);
  agentui::drawColophon(canvas, layout, view);
  LOG_INF("ALINK", "ui colophon draw=%u done %u failed %u run %u day %u", static_cast<unsigned>(millis() - started),
          static_cast<unsigned>(view.done), static_cast<unsigned>(view.failed), static_cast<unsigned>(view.streak),
          static_cast<unsigned>(view.age));
}

void dump() {
  const agentui::DayLedger& l = stored.ledger;
  char hours[24 * 3 + 1] = {};
  for (int h = 0; h < 24; ++h) snprintf(hours + h * 3, 4, "%02x ", l.hours[h]);
  logSerial.printf(
      "ALINK day day=%u tz=%d done=%u failed=%u files=%u added=%u removed=%u secs=%u days=%08x run=%u "
      "hours=%s\n",
      static_cast<unsigned>(l.day), static_cast<int>(stored.tzMin), static_cast<unsigned>(l.done),
      static_cast<unsigned>(l.failed), static_cast<unsigned>(l.files), static_cast<unsigned>(l.added),
      static_cast<unsigned>(l.removed), static_cast<unsigned>(l.seconds), static_cast<unsigned>(l.days),
      static_cast<unsigned>(agentui::ledgerStreak(l)), hours);
}

agentui::PetTouch petTouch() {
  agentui::PetTouch t;
  t.stage = agentui::petStage(petAge);
  t.waking = petWaking.load();
  t.thanks = petThanks.load();
  return t;
}

void petWake() { petWaking.store(true); }

void petThank() { petThanks.store(true); }

void petShown(const bool waking, const bool thanks) {
  if (waking) petWaking.store(false);
  if (thanks) petThanks.store(false);
}

void setPetAge(const uint16_t days) {
  petAge = days;
  savePetAge();
  LOG_INF("ALINK", "blot: day %u, stage %u", static_cast<unsigned>(petAge),
          static_cast<unsigned>(agentui::petStage(petAge)));
}

}  // namespace agentday
#endif

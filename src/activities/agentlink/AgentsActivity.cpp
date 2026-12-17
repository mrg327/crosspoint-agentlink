#if defined(CROSSPOINT_AGENTLINK)
#include "AgentsActivity.h"

#include <Arduino.h>
#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <utility>

#include "AgentCanvas.h"
#include "AgentDetailActivity.h"
#include "AgentGaugesActivity.h"
#include "AgentLegendActivity.h"
#include "MappedInputManager.h"
#include "agentlink/AgentDay.h"
#include "agentlink/AgentLinkService.h"

namespace {

agentui::Box toUi(const agentscreens::Box& b) { return agentui::Box{b.x, b.y, b.w, b.h}; }
agentscreens::Box fromUi(const agentui::Box& b) { return agentscreens::Box{b.x, b.y, b.w, b.h}; }

// The link as the screens show it: lost only after it has been down a while (audit P1-4).
bool linkLive(const agentlink::Link* link) { return link && !agentscreens::linkLost(); }

// Desk mode (REFINE.md 6.3): the view is built again this often, so a usage reading that went stale
// shows; deskHash() decides whether that is worth a paint.
constexpr uint32_t DESK_BUILD_MS = 30000;

// A Confirm held this long opens the list's menu (the dock cell's, for button boards).
constexpr unsigned long CURATE_HOLD_MS = 1000;

// Desk mode applies: on, and a USB host on the cable.
bool deskLive() { return agentlinksvc::deskOn() && agentlinksvc::usbHostPresent(); }

agentui::DeskPin deskPin() {
  if (!agentlinksvc::usbHostPresent()) return agentui::DeskPin::None;
  return agentlinksvc::deskOn() ? agentui::DeskPin::On : agentui::DeskPin::Off;
}

}  // namespace

AgentsActivity::AgentsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("Agents", renderer, mappedInput) {}

bool AgentsActivity::preventAutoSleep() { return agentscreens::requestWaiting() || deskLive(); }

void AgentsActivity::onEnter() {
  Activity::onEnter();
  // A sel that came while the reader was elsewhere is stale: the user opened the Deck on purpose.
  if (agentlink::Link* link = agentlinksvc::link()) link->followDone();
  show();
}

void AgentsActivity::onExit() {
  agentscreens::leaving(renderer);  // a Deck left up for long: the next screen opens clean
  Activity::onExit();
}

void AgentsActivity::build() {
  const agentlink::Link* link = agentlinksvc::link();
  const bool live = linkLive(link);
  agentui::DeckInputs in;
  agentscreens::deckInputs(in);
  in.linked = live;
  in.page = page;
  in.desk = deskPin();
  in.radioOff = agentlinksvc::radioOff();
  in.paired = agentlinksvc::knowsPc();
  in.curate = live && link->curateOffered();
  agentui::buildDeckView(live ? &link->model() : nullptr, in, next);
  // A lead that showed empty (an agent starting, no summary yet) and now has content: urgent once, so
  // its first line does not wait for the next tap (user test: the hero stayed empty 18 s).
  if (live && next.hasLead && agentui::leadHasContent(next.lead)) leadFilled = next.lead.sid;
  next.leadFilled = leadFilled;
  // Hashed once per build, not on every loop pass.
  nextUrgent = agentui::urgentHash(next);
  nextAll = agentui::allHash(next);
  nextDesk = agentui::deskHash(next);
  if (live) page = next.page;
  built = true;
  builtLive = live;
  builtVersion = link ? link->version() : 0;
  builtUsage = link ? link->usageVersion() : 0;
  builtOff = in.radioOff;
  builtAt = millis();
}

void AgentsActivity::show() {
  build();
  {
    RenderLock lock(*this);
    shown = next;
    agentui::layoutDeck(toUi(agentscreens::screenArea(renderer)), shown, layout);
  }
  const uint32_t urgent = nextUrgent;
  shownAll = nextAll;
  LOG_INF("ALINK", "deck repaint: urgent %08x desk %08x link %u sessions %u waiting %u lead %u page %u",
          static_cast<unsigned>(urgent), static_cast<unsigned>(nextDesk), static_cast<unsigned>(next.link),
          static_cast<unsigned>(next.sessionCount), static_cast<unsigned>(next.waitCount),
          static_cast<unsigned>(next.hasLead ? next.lead.sid : 0), static_cast<unsigned>(next.page));
  gate.show(urgent, nextDesk, millis());
  requestUpdate();
}

void AgentsActivity::returned() {
  build();
  {
    RenderLock lock(*this);
    shown = next;
    agentui::layoutDeck(toUi(agentscreens::screenArea(renderer)), shown, layout);
  }
  shownAll = nextAll;
  gate.show(nextUrgent, nextDesk, millis());
}

void AgentsActivity::loop() {
  agentlink::Link* link = agentlinksvc::link();
  const bool live = linkLive(link);
  if (curateMenu.isActive()) {
    // The link went, or the daemon no longer curates: the menu goes.
    if (!live || !link->curateOffered()) {
      curateMenu.dismiss();
      show();
      return;
    }
    curateMenu.handleInput(mappedInput, [this] { requestUpdate(); });
    return;
  }
  // Proto 0.34: a session chosen on another device opens; one not here yet waits for its upd.
  if (live && link->followPending() && link->model().find(link->followPending())) {
    const uint32_t to = link->followPending();
    link->followDone();
    openSession(to);
    return;
  }
  if (!built || live != builtLive || agentlinksvc::radioOff() != builtOff ||
      (link && (link->version() != builtVersion || link->usageVersion() != builtUsage))) {
    build();
  }
  // Desk mode: built again every DESK_BUILD_MS, and cosmetic changes repaint, at most every
  // COSMETIC_REPAINT_MS and only for what deskHash() sees (no clock).
  // The pin comes and goes with the USB host at once.
  const bool desk = deskLive();
  if (desk != gate.cosmeticOn()) {
    // Desk mode ends: the frame it held all day goes with a clean refresh (audit P1-6).
    if (!desk) agentscreens::cleanNext();
    gate.setCosmetic(desk);
    LOG_INF("ALINK", "deck desk %s", desk ? "live" : "off");
  }
  if (desk && millis() - builtAt >= DESK_BUILD_MS) build();
  if (deskPin() != shown.desk) {
    show();
  } else if (gate.due(nextUrgent, nextDesk, millis())) {
    show();
  }
  // Waiting for the PC (never linked, or lost): a PC that lost its bond may pair again while this
  // shows, and 2 min after.
  if (!live) agentlinksvc::holdPairWindow();

  if (agentscreens::wentBack(mappedInput, fromUi(layout.head.back))) {
    finish();
    return;
  }

  const bool acts = shown.link == agentui::DeckLink::Live;
  // The side keys (and the front ones on button boards) turn the page; so does a swipe up or down.
  int step = 0;
  if (mappedInput.wasReleased(MappedInputManager::Button::Down) ||
      mappedInput.wasReleased(MappedInputManager::Button::Right)) {
    step = 1;
  } else if (mappedInput.wasReleased(MappedInputManager::Button::Up) ||
             mappedInput.wasReleased(MappedInputManager::Button::Left)) {
    step = -1;
  } else if (mappedInput.hasTouch()) {
    const auto swipe = mappedInput.wasSwipe();
    if (swipe == MappedInputManager::SwipeDir::Up) step = 1;
    if (swipe == MappedInputManager::SwipeDir::Down) step = -1;
  }
  if (step != 0) {
    if (!acts) return;
    const int to = std::clamp(page + step, 0, static_cast<int>(shown.pages) - 1);
    if (to != page) {
      page = to;
      show();
    }
    return;
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    if (acts && shown.curate && mappedInput.getHeldTime() >= CURATE_HOLD_MS) {
      openCurate();
    } else if (acts && shown.hasLead) {
      openSession(shown.lead.sid);
    }
    return;
  }

  int x = 0, y = 0;
  if (!mappedInput.hasTouch() || !mappedInput.wasScreenTapped(x, y)) return;
  int row = -1;
  switch (agentui::hitDeck(layout, x, y, &row)) {
    case agentui::DeckHit::Legend:
      openLegend();
      return;
    case agentui::DeckHit::Lead:
      openSession(shown.lead.sid);
      return;
    case agentui::DeckHit::Row:
      if (row >= 0 && row < shown.rowCount) openSession(shown.rows[row].sid);
      return;
    case agentui::DeckHit::Dock:
      openGauges();
      return;
    case agentui::DeckHit::Pin:
      agentlinksvc::setDesk(!agentlinksvc::deskOn());
      show();
      return;
    case agentui::DeckHit::Curate:
      openCurate();
      return;
    case agentui::DeckHit::Back:
      return;  // wentBack() took it
    case agentui::DeckHit::None:
      // A touch elsewhere brings the titles and the usage up to date, when they moved.
      build();
      if (nextAll != shownAll) show();
      return;
  }
}

void AgentsActivity::openSession(const uint32_t sid) {
  if (sid == 0) return;
  auto detail = makeUniqueNoThrow<AgentDetailActivity>(renderer, mappedInput, sid);
  if (!detail) {
    LOG_ERR("ALINK", "OOM: detail screen (%u bytes)", static_cast<unsigned>(sizeof(AgentDetailActivity)));
    return;
  }
  startActivityForResult(std::move(detail), [this](const ActivityResult&) { returned(); });
}

void AgentsActivity::openCurate() {
  // Cancel first and chosen: a stray Confirm or tap changes nothing.
  const char* const options[] = {tr(STR_CANCEL), tr(STR_AGENTS_CLEAR_RESTING), tr(STR_AGENTS_RESTORE_ALL)};
  curateMenu.showMessage(tr(STR_AGENTS_LIST_TITLE), tr(STR_AGENTS_LIST_NOTE), options, 3, 0, [this](const int pick) {
    agentlink::Link* link = agentlinksvc::link();
    if (!link || pick == 0) return;
    const uint32_t id = pick == 1 ? link->tidy() : link->restore();
    LOG_INF("ALINK", "deck list: %s cmd %u", pick == 1 ? "tidy" : "restore", static_cast<unsigned>(id));
  });
  requestUpdate();
}

void AgentsActivity::openLegend() {
  auto legend = makeUniqueNoThrow<AgentLegendActivity>(renderer, mappedInput);
  if (!legend) {
    LOG_ERR("ALINK", "OOM: legend screen (%u bytes)", static_cast<unsigned>(sizeof(AgentLegendActivity)));
    return;
  }
  startActivityForResult(std::move(legend), [this](const ActivityResult&) { returned(); });
}

void AgentsActivity::openGauges() {
  auto gauges = makeUniqueNoThrow<AgentGaugesActivity>(renderer, mappedInput);
  if (!gauges) {
    LOG_ERR("ALINK", "OOM: gauges screen (%u bytes)", static_cast<unsigned>(sizeof(AgentGaugesActivity)));
    return;
  }
  startActivityForResult(std::move(gauges), [this](const ActivityResult&) { returned(); });
}

void AgentsActivity::render(RenderLock&&) {
  const uint32_t started = millis();
  renderer.clearScreen();
  GfxCanvas canvas(renderer);
  // Blot's stage and thanks ride this paint; the Deck has no waking face. No hash reads them.
  shown.pet = agentday::petTouch();
  shown.pet.waking = false;
  agentui::drawDeck(canvas, layout, shown);
  if (agentui::deckShowsPet(shown)) agentday::petShown(false, shown.pet.thanks);
  // The list's menu over the Deck, with its own key hints, on the agent screens' refresh cadence.
  if (curateMenu.isActive()) {
    const auto hints = mappedInput.mapLabels(tr(STR_BACK), tr(STR_SELECT), tr(STR_DIR_UP), tr(STR_DIR_DOWN));
    GUI.drawButtonHints(renderer, hints.btn1, hints.btn2, hints.btn3, hints.btn4);
    curateMenu.render(renderer);
    agentscreens::present(renderer, "deck-menu", started);
    opened = true;
    return;
  }
  // Black tabs at the side keys while they turn the page; hide a tab past either end.
  if (shown.link == agentui::DeckLink::Live && shown.pages > 1)
    agentscreens::drawSideTabs(renderer, shown.page > 0, shown.page + 1 < shown.pages);
  agentscreens::present(renderer, "deck", started, !opened);
  opened = true;
}
#endif

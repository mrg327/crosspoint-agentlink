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

// Desk mode (PLAN 7.11): the view is built again this often so its ages move, and the hero's graph
// is asked for again at most this often.
constexpr uint32_t DESK_BUILD_MS = 30000;
constexpr uint32_t DESK_GRAPH_MS = 30000;

// Desk mode applies: on, and a USB host on the cable.
bool deskLive() { return agentlinksvc::deskOn() && agentlinksvc::usbHostPresent(); }

agentui::DeskPin deskPin() {
  if (!agentlinksvc::usbHostPresent()) return agentui::DeskPin::None;
  return agentlinksvc::deskOn() ? agentui::DeskPin::On : agentui::DeskPin::Off;
}

const agentlink::Session* sessionOf(const agentlink::Model& m, const uint32_t sid) {
  for (size_t i = 0; i < m.sessionCount(); ++i) {
    if (m.session(i).sid == sid) return &m.session(i);
  }
  return nullptr;
}

}  // namespace

AgentsActivity::AgentsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("Agents", renderer, mappedInput) {}

bool AgentsActivity::preventAutoSleep() { return agentscreens::requestWaiting() || deskLive(); }

void AgentsActivity::onEnter() {
  Activity::onEnter();
  show();
}

void AgentsActivity::onExit() {
  agentscreens::leaving(renderer);  // a Deck left up for long: the next screen opens clean
  Activity::onExit();
}

void AgentsActivity::build() {
  agentlink::Link* link = agentlinksvc::link();
  const bool live = linkLive(link);
  agentui::DeckInputs in;
  agentscreens::deckInputs(in);
  in.page = page;
  in.desk = deskPin();
  agentui::buildDeckView(live ? &link->model() : nullptr, in, next);
  // A hero that showed empty (an agent starting, no call yet) and now has content: urgent once, so the
  // first call does not wait for the next tap (user test: the hero stayed empty 18 s).
  if (live && next.hasHero && agentui::heroHasContent(next.hero)) heroFilled = next.hero.sid;
  next.heroFilled = heroFilled;
  // Hashed once per build, not on every loop pass.
  nextUrgent = agentui::urgentHash(next);
  nextAll = agentui::allHash(next);
  nextDesk = agentui::deskHash(next);
  if (live) page = next.page;
  built = true;
  builtLive = live;
  builtVersion = link ? link->version() : 0;
  builtUsage = link ? link->usageVersion() : 0;
  builtGraph = link ? link->graphVersion() : 0;
  builtAt = millis();
  // The hero's calls from the daemon's graph: asked for once when the hero changes, never on a timer.
  // In Desk mode also when its call count moved, at most every DESK_GRAPH_MS.
  if (!live || !next.hasHero || next.hero.body != agentui::HeroBody::Working) return;
  const agentlink::Session* hero = sessionOf(link->model(), next.hero.sid);
  const uint16_t n = hero ? hero->n : 0;
  const bool moved = next.hero.sid == graphFor && n != graphN && deskLive() && builtAt - graphAt >= DESK_GRAPH_MS;
  if (next.hero.sid != graphFor || moved) {
    graphFor = next.hero.sid;
    graphN = n;
    graphAt = builtAt;
    if (moved) LOG_INF("ALINK", "deck desk: graph again for sid %u (n %u)", static_cast<unsigned>(graphFor), n);
    link->fetchGraph(graphFor);
  }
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
  LOG_INF("ALINK", "deck repaint: urgent %08x sessions %u waiting %u hero %u", static_cast<unsigned>(urgent),
          static_cast<unsigned>(next.sessionCount), static_cast<unsigned>(next.waitCount),
          static_cast<unsigned>(next.hasHero ? next.hero.sid : 0));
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
  const agentlink::Link* link = agentlinksvc::link();
  const bool live = linkLive(link);
  if (!built || live != builtLive ||
      (link &&
       (link->version() != builtVersion || link->usageVersion() != builtUsage || link->graphVersion() != builtGraph))) {
    build();
  }
  // Desk mode: built again every DESK_BUILD_MS, and cosmetic changes repaint, at most every
  // COSMETIC_REPAINT_MS and only for what deskHash() sees (ages in 5-minute steps, no countdowns).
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

  if (agentscreens::wentBack(mappedInput, fromUi(layout.rail.back))) {
    finish();
    return;
  }

  const bool acts = shown.link == agentui::DeckLink::Live;
  // The side keys (and the front ones on button boards) page the spines; so does a swipe up or down.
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
    if (acts && shown.hasHero) openSession(shown.hero.sid);
    return;
  }

  int x = 0, y = 0;
  if (!mappedInput.hasTouch() || !mappedInput.wasScreenTapped(x, y)) return;
  int spine = -1;
  switch (agentui::hitDeck(layout, x, y, &spine)) {
    case agentui::DeckHit::Legend:
      openLegend();
      return;
    case agentui::DeckHit::Hero:
      openSession(shown.hero.sid);
      return;
    case agentui::DeckHit::Spine:
      if (spine >= 0 && spine < shown.spineCount) openSession(shown.spines[spine].sid);
      return;
    case agentui::DeckHit::Dock:
      openGauges();
      return;
    case agentui::DeckHit::Pin:
      agentlinksvc::setDesk(!agentlinksvc::deskOn());
      show();
      return;
    case agentui::DeckHit::Back:
      return;  // wentBack() took it
    case agentui::DeckHit::None:
      // A touch elsewhere brings ages and figures up to date, when they moved.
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
  // Black tabs at the side keys while they page the spines.
  if (shown.link == agentui::DeckLink::Live && shown.pages > 1) agentscreens::drawSideTabs(renderer);
  agentscreens::present(renderer, "deck", started, !opened);
  opened = true;
}
#endif

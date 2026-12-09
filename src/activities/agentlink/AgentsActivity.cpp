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
#include "agentlink/AgentLinkService.h"

namespace {

agentui::Box toUi(const agentscreens::Box& b) { return agentui::Box{b.x, b.y, b.w, b.h}; }
agentscreens::Box fromUi(const agentui::Box& b) { return agentscreens::Box{b.x, b.y, b.w, b.h}; }

bool linkLive(const agentlink::Link* link) { return link && link->state() == agentlink::LinkState::Linked; }

}  // namespace

AgentsActivity::AgentsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("Agents", renderer, mappedInput) {}

bool AgentsActivity::preventAutoSleep() { return agentscreens::requestWaiting(); }

void AgentsActivity::onEnter() {
  Activity::onEnter();
  show();
}

void AgentsActivity::build() {
  agentlink::Link* link = agentlinksvc::link();
  const bool live = linkLive(link);
  agentui::DeckInputs in;
  agentscreens::deckInputs(in);
  in.page = page;
  agentui::buildDeckView(live ? &link->model() : nullptr, in, next);
  // Hashed once per build, not on every loop pass.
  nextUrgent = agentui::urgentHash(next);
  nextAll = agentui::allHash(next);
  if (live) page = next.page;
  built = true;
  builtLive = live;
  builtVersion = link ? link->version() : 0;
  builtUsage = link ? link->usageVersion() : 0;
  builtGraph = link ? link->graphVersion() : 0;
  // The hero's calls from the daemon's graph: asked for once when the hero changes, never on a timer.
  if (live && next.hasHero && next.hero.body == agentui::HeroBody::Working && next.hero.sid != graphFor) {
    graphFor = next.hero.sid;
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
  gate.show(urgent, nextAll, millis());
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
  gate.show(nextUrgent, nextAll, millis());
}

void AgentsActivity::loop() {
  const agentlink::Link* link = agentlinksvc::link();
  const bool live = linkLive(link);
  if (!built || live != builtLive ||
      (link &&
       (link->version() != builtVersion || link->usageVersion() != builtUsage || link->graphVersion() != builtGraph))) {
    build();
  }
  if (gate.due(nextUrgent, nextAll, millis())) show();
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
  agentui::drawDeck(canvas, layout, shown);
  // Black tabs at the side keys while they page the spines.
  if (shown.link == agentui::DeckLink::Live && shown.pages > 1) agentscreens::drawSideTabs(renderer);
  agentscreens::present(renderer, "deck", started, !opened);
  opened = true;
}
#endif

#if defined(CROSSPOINT_AGENTLINK)
#include "AgentGaugesActivity.h"

#include <Arduino.h>
#include <GfxRenderer.h>

#include "AgentCanvas.h"
#include "MappedInputManager.h"
#include "agentlink/AgentLinkService.h"

AgentGaugesActivity::AgentGaugesActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("AgentGauges", renderer, mappedInput) {}

void AgentGaugesActivity::onEnter() {
  Activity::onEnter();
  show();
}

void AgentGaugesActivity::show() {
  agentui::DeckInputs in;
  agentscreens::deckInputs(in);
  const agentlink::Link* link = agentlinksvc::link();
  {
    RenderLock lock(*this);
    agentui::buildGaugesView(in.linked ? &link->model() : nullptr, in, view);
    const agentscreens::Box a = agentscreens::screenArea(renderer);
    agentui::layoutGauges(agentui::Box{a.x, a.y, a.w, a.h}, view, layout);
  }
  shownLive = in.linked;
  requestUpdate();
}

void AgentGaugesActivity::loop() {
  // The link's state is the one change that repaints: lost, the band over the last values; back, the
  // values of now.
  const agentlink::Link* link = agentlinksvc::link();
  if ((link && !agentscreens::linkLost()) != shownLive) show();

  // Only back leaves (REFINE.md 6.4): the back key, the back mark, the left-edge swipe, Confirm. A tap
  // elsewhere hits nothing: nothing else is drawn to be pressed.
  const agentui::Box& b = layout.head.back;
  if (agentscreens::wentBack(mappedInput, agentscreens::Box{b.x, b.y, b.w, b.h}) ||
      mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    finish();
  }
}

void AgentGaugesActivity::render(RenderLock&&) {
  const uint32_t started = millis();
  renderer.clearScreen();
  GfxCanvas canvas(renderer);
  agentui::drawGauges(canvas, layout, view);
  agentscreens::present(renderer, "gauges", started, true);
}
#endif

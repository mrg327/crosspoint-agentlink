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
  agentui::DeckInputs in;
  agentscreens::deckInputs(in);
  const agentlink::Link* link = agentlinksvc::link();
  agentui::buildGaugesView(in.linked ? &link->model() : nullptr, in, view);
  {
    RenderLock lock(*this);
    const agentscreens::Box a = agentscreens::screenArea(renderer);
    agentui::layoutGauges(agentui::Box{a.x, a.y, a.w, a.h}, view, layout);
  }
  requestUpdate();
}

void AgentGaugesActivity::loop() {
  const agentui::Box& b = layout.rail.back;
  if (agentscreens::wentBack(mappedInput, agentscreens::Box{b.x, b.y, b.w, b.h}) ||
      mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    finish();
    return;
  }
  int x = 0, y = 0;
  if (mappedInput.hasTouch() && mappedInput.wasScreenTapped(x, y)) finish();
}

void AgentGaugesActivity::render(RenderLock&&) {
  const uint32_t started = millis();
  renderer.clearScreen();
  GfxCanvas canvas(renderer);
  agentui::drawGauges(canvas, layout, view);
  agentscreens::present(renderer, "gauges", started, true);
}
#endif

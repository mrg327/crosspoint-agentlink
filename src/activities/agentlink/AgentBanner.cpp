#if defined(CROSSPOINT_AGENTLINK)
#include "AgentBanner.h"

#include <AgentLink/Link.h>
#include <AgentLink/Repaint.h>
#include <AgentUi/Pulse.h>
#include <Arduino.h>
#include <GfxRenderer.h>
#include <Logging.h>

#include <algorithm>

#include "AgentCanvas.h"
#include "AgentScreens.h"
#include "MappedInputManager.h"
#include "activities/RenderLock.h"
#include "agentlink/AgentLinkService.h"

namespace agentbanner {
namespace {

using agentscreens::Box;

// What the page shows (agentui::PulseView): written on the main loop under the render lock, read by
// draw() on the render task.
agentui::PulseView shown;
agentui::PulseGate gate;  // main loop only
// Finishes hidden here (main loop only).
agentui::PulseMemory memory;

agentui::Box toUi(const Box& b) { return agentui::Box{b.x, b.y, b.w, b.h}; }

}  // namespace

Strip stripBox(const GfxRenderer& renderer) {
  const Box area = agentscreens::screenArea(renderer);
  return Strip{0, 0, renderer.getScreenWidth(), std::min(area.y + agentui::PULSE_STRIP_H, renderer.getScreenHeight())};
}

int band() { return agentlinksvc::pipsOn() ? agentui::PULSE_BAND_H : 0; }

namespace {

bool offer(const bool settle, const bool opening) {
  const agentlink::Link* link = agentlinksvc::link();
  agentui::PulseInputs in;
  in.linked = link && !agentscreens::linkLost();
  in.pips = agentlinksvc::pipsOn();
  in.nowMs = millis();
  if (link) {
    in.nowUnix = link->unixNow();
    in.privacy = link->privacy();
  }
  agentui::PulseView next;
  agentui::buildPulseView(in.linked ? &link->model() : nullptr, in, memory, next);
  const agentui::PulseStep step =
      gate.offer(agentui::bannerHash(next), agentui::pipsHash(next), in.nowMs, settle, opening);
  if (!step.take) return false;
  {
    RenderLock lock;
    shown = next;
  }
  if (step.pips) {
    LOG_INF("ALINK", "pips: %u marks, needs you rid %u", static_cast<unsigned>(next.pipCount),
            static_cast<unsigned>(next.pipRid));
  }
  if (step.banner) {
    LOG_INF("ALINK", "head: kind %u rid %u sid %u%s", static_cast<unsigned>(next.kind), static_cast<unsigned>(next.rid),
            static_cast<unsigned>(next.sid), opening ? ", with the page" : "");
  }
  return step.paint;
}

}  // namespace

bool poll(const bool settle) { return offer(settle, false); }

void open() { offer(false, true); }

void draw(const GfxRenderer& renderer) {
  if (shown.kind == agentui::BannerKind::None && shown.pipCount == 0) return;
  GfxCanvas canvas(renderer);
  agentui::drawPulse(canvas, toUi(agentscreens::screenArea(renderer)), shown);
}

Touch touch(const GfxRenderer& renderer, const MappedInputManager& input, uint32_t& sid) {
  if (!input.hasTouch()) return Touch::None;
  if (shown.kind == agentui::BannerKind::None && shown.pipRid == 0) return Touch::None;
  const agentui::Box area = toUi(agentscreens::screenArea(renderer));
  int x = 0, y = 0;
  agentui::PulseAct act = agentui::PulseAct::None;
  const auto swipe = input.wasSwipe(&x, &y);
  if (swipe == MappedInputManager::SwipeDir::Up) {
    act = agentui::pulseTouch(area, shown, agentui::PulseGesture::SwipeUp, x, y);
  } else if (swipe == MappedInputManager::SwipeDir::Left || swipe == MappedInputManager::SwipeDir::Right) {
    act = agentui::pulseTouch(area, shown, agentui::PulseGesture::SwipeSide, x, y);
  } else if (input.wasScreenTapped(x, y)) {
    act = agentui::pulseTouch(area, shown, agentui::PulseGesture::Tap, x, y);
  }
  const bool finish = shown.kind == agentui::BannerKind::Done || shown.kind == agentui::BannerKind::Error;
  agentlink::Link* link = agentlinksvc::link();
  switch (act) {
    case agentui::PulseAct::Dismiss:
      memory.hideDone(shown.finished);
      // Seen everywhere: the watch and the other screens drop it too.
      if (link) link->ack(shown.sid);
      return Touch::Dismissed;
    case agentui::PulseAct::Open:
      if (shown.kind == agentui::BannerKind::None) {
        if (link && !link->model().attentionFor(shown.pipRid)) return Touch::None;  // answered since
        sid = shown.pipSid;
        return Touch::Open;
      }
      sid = shown.sid;
      if (finish) {
        memory.hideDone(shown.finished);
        if (link) link->ack(shown.sid);
      }
      return Touch::Open;
    case agentui::PulseAct::None:
      break;
  }
  return Touch::None;
}

}  // namespace agentbanner
#endif

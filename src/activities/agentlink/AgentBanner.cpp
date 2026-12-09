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

constexpr int TAP_SLOP = 16;
constexpr int SWIPE_SLOP = 56;

// What the page shows (agentui::PulseView): written on the main loop under the render lock, read by
// draw() on the render task.
agentui::PulseView shown;
agentui::PulseGate gate;  // main loop only
// Requests swiped away and finishes hidden here (main loop only).
agentui::PulseMemory memory;

agentui::Box toUi(const Box& b) { return agentui::Box{b.x, b.y, b.w, b.h}; }

Box fromUi(const agentui::Box& b) { return Box{b.x, b.y, b.w, b.h}; }

}  // namespace

Strip stripBox(const GfxRenderer& renderer) {
  const Box area = agentscreens::screenArea(renderer);
  return Strip{0, 0, renderer.getScreenWidth(), std::min(area.y + agentui::BANNER_STRIP_H, renderer.getScreenHeight())};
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
    LOG_INF("ALINK", "banner: kind %u rid %u sid %u more %u%s", static_cast<unsigned>(next.kind),
            static_cast<unsigned>(next.rid), static_cast<unsigned>(next.sid), static_cast<unsigned>(next.more),
            opening ? ", with the page" : "");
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
  const agentui::Box area = toUi(agentscreens::screenArea(renderer));
  if (shown.kind == agentui::BannerKind::None) {
    // A needs-you mark: a tap on the corner opens its request (the MVP's dot).
    if (shown.pipRid == 0) return Touch::None;
    const Box corner = fromUi(agentui::pipsCorner(area, shown.pipCount));
    int x = 0, y = 0;
    if (!input.wasScreenTapped(x, y) || !corner.contains(x, y)) return Touch::None;
    if (agentlink::Link* link = agentlinksvc::link()) {
      if (!link->model().attentionFor(shown.pipRid)) return Touch::None;  // answered since
    }
    sid = shown.pipSid;
    return Touch::Open;
  }
  // Touch boxes larger than the drawn banner: a finger aimed at a 56 px strip lands a little low,
  // and a swipe meant for it would otherwise turn the page. While the banner shows, a sideways
  // swipe that starts anywhere in the top band (to SWIPE_SLOP below it) hides it.
  const Box drawn = fromUi(agentui::bannerBox(area));
  const Box band{area.x, area.y, area.w, drawn.y + drawn.h + SWIPE_SLOP - area.y};
  const bool request = shown.kind == agentui::BannerKind::Request;
  const Box b{drawn.x - TAP_SLOP, area.y, drawn.w + 2 * TAP_SLOP, drawn.y + drawn.h + TAP_SLOP - area.y};
  int sx = 0, sy = 0;
  const auto swipe = input.wasSwipe(&sx, &sy);
  // Sideways hides either banner; up hides a done or failed one too (its pip stays while unseen).
  const bool sideways = swipe == MappedInputManager::SwipeDir::Left || swipe == MappedInputManager::SwipeDir::Right;
  const bool up = swipe == MappedInputManager::SwipeDir::Up && !request;
  if ((sideways || up) && band.contains(sx, sy)) {
    if (request) {
      memory.dismiss(shown.rid);  // its needs-you mark stays
    } else {
      memory.hideDone(shown.finished);
      // Seen everywhere: the watch and the other screens drop it too.
      if (agentlink::Link* link = agentlinksvc::link()) link->ack(shown.sid);
    }
    return Touch::Dismissed;
  }
  int x = 0, y = 0;
  if (input.wasScreenTapped(x, y) && b.contains(x, y)) {
    sid = shown.sid;
    if (request) return Touch::Open;
    memory.hideDone(shown.finished);
    if (agentlink::Link* link = agentlinksvc::link()) link->ack(shown.sid);
    // A failed turn has no message to read: Focus shows the error's text (user test).
    return shown.kind == agentui::BannerKind::Error ? Touch::Open : Touch::OpenMessage;
  }
  return Touch::None;
}

}  // namespace agentbanner
#endif

#if defined(CROSSPOINT_AGENTLINK)
#include "AgentGlow.h"

#include <AgentUi/Pulse.h>
#include <Arduino.h>
#include <HalFrontlight.h>
#include <Logging.h>

#include "AgentLinkService.h"
#include "util/SlideSwitch.h"

namespace agentglow {
namespace {

// lib/hal's frontlight as the glow uses it. A slide switch that owns the light keeps it.
class HalGlowLight final : public agentui::GlowLight {
 public:
  bool present() const override { return Frontlight.present() && !slideSwitchOwnsLight(); }
  bool isOn() const override { return Frontlight.isOn(); }
  uint8_t brightness() const override { return Frontlight.brightness(); }
  void setBrightness(const uint8_t percent) override { Frontlight.setBrightness(percent); }
  void setOn(const bool on) override { Frontlight.setOn(on); }
};

HalGlowLight light;
agentui::GlowPulse pulse;
agentui::GlowWatch watch;
uint32_t stopsLogged = 0;

const char* patternName(const agentui::GlowPattern p) {
  switch (p) {
    case agentui::GlowPattern::Request:
      return "request";
    case agentui::GlowPattern::Finish:
      return "finish";
    case agentui::GlowPattern::Tick:
      return "tick";
    case agentui::GlowPattern::None:
      break;
  }
  return "none";
}

agentui::GlowInputs inputs(const agentlink::Link* link) {
  agentui::GlowInputs in;
  in.mode = agentlinksvc::glowMode();
  in.nowMs = millis();
  in.linked = link && link->state() == agentlink::LinkState::Linked;
  if (link) {
    in.alert = link->alertMode();
    in.quietUntil = link->quietUntil();
    in.nowUnix = link->unixNow();
  }
  return in;
}

void start(const agentui::GlowPattern p, const uint32_t now) {
  if (p == agentui::GlowPattern::None || !light.present()) return;
  LOG_INF("ALINK", "glow %s (light %s %u%%)", patternName(p), light.isOn() ? "on" : "off",
          static_cast<unsigned>(light.brightness()));
  pulse.start(p, light, now);
}

}  // namespace

void tick() {
  const agentlink::Link* link = agentlinksvc::link();
  const agentui::GlowInputs in = inputs(link);
  start(watch.update(in.linked ? &link->model() : nullptr, in), in.nowMs);
  pulse.tick(light, in.nowMs);
  if (pulse.interrupted() != stopsLogged) {
    stopsLogged = pulse.interrupted();
    LOG_INF("ALINK", "glow stopped: the light was changed (now %s %u%%)", light.isOn() ? "on" : "off",
            static_cast<unsigned>(light.brightness()));
  }
}

void holdArmed() {
  const agentui::GlowInputs in = inputs(agentlinksvc::link());
  const bool quiet = in.quietUntil != 0 && in.nowUnix != 0 && in.quietUntil > in.nowUnix;
  if (in.mode == agentui::GLOW_OFF || in.alert == AL_ALERT_MODE_SILENT || quiet) return;
  start(agentui::GlowPattern::Tick, in.nowMs);
}

void cancel() { pulse.cancel(light); }

}  // namespace agentglow
#endif

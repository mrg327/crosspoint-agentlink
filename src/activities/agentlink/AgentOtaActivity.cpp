#if defined(CROSSPOINT_AGENTLINK) && defined(CROSSPOINT_AGENTLINK_OTA)
#include "AgentOtaActivity.h"

#include <AgentUi/Parts.h>
#include <Arduino.h>
#include <GfxRenderer.h>
#include <Logging.h>
#include <Memory.h>

#include <cstdio>
#include <string>

#include "AgentCanvas.h"
#include "MappedInputManager.h"
#include "agentlink/AgentLinkOta.h"
#include "fontIds.h"

using agentlink::OtaEnd;
using agentscreens::Box;

namespace {
namespace ui = agentui;

constexpr int GLYPH = ui::GLYPH_L;

// `g` centred in `box`.
void centred(const GfxRenderer& renderer, const agentglyph::Glyph& g, const Box& box) {
  agentscreens::drawGlyph(renderer, g, box.x + (box.w - g.size) / 2, box.y + (box.h - g.size) / 2);
}
}  // namespace

bool AgentOtaActivity::shown = false;

AgentOtaActivity::AgentOtaActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("AgentOta", renderer, mappedInput) {}

void AgentOtaActivity::showIfUpdating(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  if (shown || agentlinkota::engine().phase() != agentlink::OtaPhase::Receiving || activityManager.hasPendingAction()) {
    return;
  }
  auto screen = makeUniqueNoThrow<AgentOtaActivity>(renderer, mappedInput);
  if (!screen) {
    LOG_ERR("ALINK", "OOM: update screen (%u bytes)", static_cast<unsigned>(sizeof(AgentOtaActivity)));
    return;
  }
  shown = true;  // set here, so a second pass before onEnter does not push another
  activityManager.pushActivity(std::move(screen));
}

void AgentOtaActivity::onEnter() {
  Activity::onEnter();
  shown = true;
  const agentlink::Ota& o = agentlinkota::engine();
  {
    RenderLock lock(*this);
    startEnds = o.endCount();
    decile = static_cast<uint8_t>(o.percent() / 10);
    waiting = o.waiting();
    snprintf(ver, sizeof(ver), "%s", o.version());
    firstPaint = true;
  }
  requestUpdate();
}

void AgentOtaActivity::onExit() {
  shown = false;
  Activity::onExit();
}

void AgentOtaActivity::loop() {
  agentlink::Ota& o = agentlinkota::engine();
  const uint32_t now = millis();
  const bool back = agentscreens::wentBack(mappedInput, backBox);
  if (ended) {
    // A finished update restarts from agentlinkota::tick(); any other ending goes back to the page.
    if (end != OtaEnd::Done && (back || now - endedAtMs >= ENDING_SHOWN_MS)) finish();
    return;
  }
  if (o.endCount() != startEnds) {
    {
      RenderLock lock(*this);
      ended = true;
      end = o.lastEnd();
      snprintf(msg, sizeof(msg), "%s", o.lastMessage());
      if (end == OtaEnd::Done) decile = 10;
    }
    endedAtMs = now;
    requestUpdate();
    return;
  }
  if (back) {
    o.cancel(now);  // the daemon hears `stopped`; the next pass shows the ending
    return;
  }
  const auto d = static_cast<uint8_t>(o.percent() / 10);
  const bool w = o.waiting();
  if (d != decile || w != waiting) {
    {
      RenderLock lock(*this);
      decile = d;
      waiting = w;
    }
    requestUpdate();
  }
}

void AgentOtaActivity::render(RenderLock&&) {
  renderer.clearScreen();
  backBox = agentscreens::drawHeader(renderer, "", &agentglyph::update24);
  const Box area = agentscreens::screenArea(renderer);
  GfxCanvas canvas(renderer);
  // Kit II (REFINE.md 6.11): the 48 px glyph, the gauge in the column, the version in Label, the
  // state as one 48 px glyph (32 while the PC is away) and a failure's words in Label.
  const int top = area.y + agentscreens::HEADER_H;
  const int lineH = ui::PITCH_LABEL;
  const bool failText = ended && end == OtaEnd::Failed && msg[0];
  const int badgeH = GLYPH + (failText ? ui::GAP_ZONE + lineH : 0);
  const int blockH = GLYPH + 2 * ui::GAP_ZONE + ui::GAUGE_H + ui::GAP + lineH + 2 * ui::GAP_ZONE + badgeH;
  int y = top + (area.y + area.h - top - blockH) / 2 / ui::UNIT * ui::UNIT;
  const ui::Box col = ui::column(ui::Box{area.x, area.y, area.w, area.h});

  centred(renderer, agentglyph::update48, Box{col.x, y, col.w, GLYPH});
  y += GLYPH + 2 * ui::GAP_ZONE;

  ui::GaugeLayout gauge;
  ui::layoutGauge(ui::Box{col.x, y, col.w, ui::GAUGE_H}, gauge);
  ui::GaugeView fill;
  fill.fill = static_cast<int16_t>((decile > 10 ? 10 : decile) * 100);
  ui::drawGauge(canvas, gauge, fill);
  y += ui::GAUGE_H + ui::GAP;

  if (ver[0]) {
    const std::string v = agentscreens::middleCut(renderer, UI_12_FONT_ID, ver, col.w, false);
    renderer.drawCenteredText(UI_12_FONT_ID, y + (lineH - renderer.getLineHeight(UI_12_FONT_ID)) / 2, v.c_str());
  }
  y += lineH + 2 * ui::GAP_ZONE;

  // What is happening now, as one glyph under the gauge.
  const agentglyph::Glyph* badge = nullptr;
  if (ended) {
    switch (end) {
      case OtaEnd::Done:
        badge = &agentglyph::check48;
        break;
      case OtaEnd::TimedOut:
        badge = &agentglyph::hourglass32;
        break;
      case OtaEnd::Failed:
        badge = &agentglyph::error48;
        break;
      default:  // cancelled here, or stopped by the PC
        badge = &agentglyph::cross48;
        break;
    }
  } else if (waiting) {
    badge = &agentglyph::monitor_off32;  // the link is away: it resumes if the PC is back in 30 s
  }
  if (badge) centred(renderer, *badge, Box{col.x, y, col.w, GLYPH});
  if (failText) {
    const std::string m = agentscreens::middleCut(renderer, UI_12_FONT_ID, msg, col.w, false);
    renderer.drawCenteredText(UI_12_FONT_ID, y + GLYPH + ui::GAP_ZONE, m.c_str());
  }

  // Half refresh on entry and for the ending; the progress in between is fast.
  const bool half = firstPaint || ended;
  firstPaint = false;
  renderer.displayBuffer(half ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
  if (ended && end == OtaEnd::Done) agentlinkota::finalShown();
}
#endif

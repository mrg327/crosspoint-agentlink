#if defined(CROSSPOINT_AGENTLINK) && defined(CROSSPOINT_AGENTLINK_OTA)
#include "AgentOtaActivity.h"

#include <Arduino.h>
#include <GfxRenderer.h>
#include <Logging.h>
#include <Memory.h>

#include <cstdio>
#include <string>

#include "MappedInputManager.h"
#include "agentlink/AgentLinkOta.h"
#include "fontIds.h"

using agentlink::OtaEnd;
using agentscreens::Box;

namespace {
constexpr int GLYPH = 96;
constexpr int GLYPH_GAP = 48;
constexpr int BAR_H = 28;
constexpr int BAR_BORDER = 3;
constexpr int BAR_MARGIN = 48;
constexpr int TEXT_GAP = 20;
constexpr int BADGE_GAP = 36;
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
  backBox = agentscreens::drawHeader(renderer, "", &agentglyph::update28);
  const Box area = agentscreens::screenArea(renderer);
  const int top = area.y + agentscreens::HEADER_H;
  const int lineH = renderer.getLineHeight(UI_12_FONT_ID);
  const int badgeH = 52 + (end == OtaEnd::Failed && msg[0] ? TEXT_GAP + lineH : 0);
  const int blockH = GLYPH + GLYPH_GAP + BAR_H + TEXT_GAP + lineH + BADGE_GAP + badgeH;
  int y = top + (area.y + area.h - top - blockH) / 2;

  agentscreens::drawGlyph(renderer, agentglyph::update96, area.x + (area.w - GLYPH) / 2, y);
  y += GLYPH + GLYPH_GAP;

  const int barX = area.x + BAR_MARGIN;
  const int barW = area.w - 2 * BAR_MARGIN;
  renderer.drawRect(barX, y, barW, BAR_H, BAR_BORDER, true);
  const int inner = barW - 4 * BAR_BORDER;
  const int fill = inner * (decile > 10 ? 10 : decile) / 10;
  if (fill > 0) renderer.fillRect(barX + 2 * BAR_BORDER, y + 2 * BAR_BORDER, fill, BAR_H - 4 * BAR_BORDER, true);
  y += BAR_H + TEXT_GAP;

  if (ver[0]) {
    const std::string v = agentscreens::middleCut(renderer, UI_12_FONT_ID, ver, barW, false);
    renderer.drawCenteredText(UI_12_FONT_ID, y, v.c_str());
  }
  y += lineH + BADGE_GAP;

  // What is happening now, as one glyph under the bar.
  const agentglyph::Glyph* badge = nullptr;
  if (ended) {
    switch (end) {
      case OtaEnd::Done:
        badge = &agentglyph::check36;
        break;
      case OtaEnd::TimedOut:
        badge = &agentglyph::hourglass36;
        break;
      case OtaEnd::Failed:
        badge = &agentglyph::error52;
        break;
      default:  // cancelled here, or stopped by the PC
        badge = &agentglyph::cross36;
        break;
    }
  } else if (waiting) {
    badge = &agentglyph::monitor_off28;  // the link is away: it resumes if the PC is back in 30 s
  }
  if (badge) agentscreens::drawGlyph(renderer, *badge, area.x + (area.w - badge->size) / 2, y + (52 - badge->size) / 2);
  if (ended && end == OtaEnd::Failed && msg[0]) {
    const std::string m = agentscreens::middleCut(renderer, UI_12_FONT_ID, msg, barW, false);
    renderer.drawCenteredText(UI_12_FONT_ID, y + 52 + TEXT_GAP, m.c_str());
  }

  // Half refresh on entry and for the ending; the progress in between is fast.
  const bool half = firstPaint || ended;
  firstPaint = false;
  renderer.displayBuffer(half ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
  if (ended && end == OtaEnd::Done) agentlinkota::finalShown();
}
#endif

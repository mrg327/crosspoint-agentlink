#if defined(CROSSPOINT_AGENTLINK)
#include "AgentLegendActivity.h"

#include <Arduino.h>
#include <GfxRenderer.h>
#include <HalPowerManager.h>
#include <I18n.h>

#include <algorithm>

#include "AgentCanvas.h"
#include "AgentScreens.h"
#include "MappedInputManager.h"
#include "agentlink/AgentLinkService.h"

namespace {

using W = agentui::LegendWord;

// The Legend's words, in the order of agentui::LegendWord.
constexpr StrId WORDS[] = {
    StrId::STR_AGENTS_NEEDS_YOU,
    StrId::STR_AGENTS_ASKS,
    StrId::STR_AGENTS_WORKING,
    StrId::STR_AGENTS_DONE,
    StrId::STR_AGENTS_FAILED,
    StrId::STR_AGENTS_IDLE,
    StrId::STR_AGENTS_RUN,
    StrId::STR_AGENTS_EDIT,
    StrId::STR_AGENTS_READ,
    StrId::STR_SEARCH,
    StrId::STR_AGENTS_WEB,
    StrId::STR_AGENTS_SUB_AGENT,
    StrId::STR_AGENTS_PLAN,
    StrId::STR_AGENTS_GIT,
    StrId::STR_AGENTS_TESTS,
    StrId::STR_AGENTS_MCP,
    StrId::STR_AGENTS_OTHER,
    StrId::STR_AGENTS_APPROVE,
    StrId::STR_AGENTS_DENY,
    StrId::STR_AGENTS_ALWAYS,
    StrId::STR_AGENTS_OPEN_ON_PC,
    StrId::STR_AGENTS_REVIEW,
    StrId::STR_AGENTS_TYPE,
    StrId::STR_AGENTS_SEND_SHORT,
    StrId::STR_AGENTS_STOP,
    StrId::STR_AGENTS_NOTIFY,
    StrId::STR_AGENTS_NOTIFY_ON,
    StrId::STR_AGENTS_SNOOZE,
    StrId::STR_AGENTS_RUN_AGAIN,
    StrId::STR_AGENTS_QUEUED,
    StrId::STR_LIBRARY,
    StrId::STR_FILE_TRANSFER,
    StrId::STR_AGENTS_BACK,
    StrId::STR_AGENTS_USB,
    StrId::STR_BLUETOOTH,
    StrId::STR_AGENTS_PC_LOST,
    StrId::STR_AGENTS_DESK,
    StrId::STR_AGENTS_LEGEND,
    StrId::STR_AGENTS_CLAUDE,
    StrId::STR_AGENTS_OTHER_AGENT,
    StrId::STR_AGENTS_PULL_REQUEST,
    StrId::STR_AGENTS_FILES,
    StrId::STR_CLOCK,
    StrId::STR_AGENTS_TIME_LEFT,
    StrId::STR_AGENTS_WARNING,
    StrId::STR_AGENTS_PROJECT,
    StrId::STR_AGENTS_MESSAGE,
    StrId::STR_AGENTS_DIFF,
    StrId::STR_AGENTS_ACCEPT_EDITS,
    StrId::STR_AGENTS_AUTO,
    StrId::STR_AGENTS_TRAIL,
    StrId::STR_SETTINGS_TITLE,
    StrId::STR_PLUGINS,
    StrId::STR_AGENTS_EXPIRED,
    StrId::STR_AGENTS_HOLD_HINT,
    StrId::STR_AGENTS_USAGE_5H,
    StrId::STR_AGENTS_USAGE_WEEK,
    StrId::STR_AGENTS_PACE,
};
static_assert(sizeof(WORDS) / sizeof(WORDS[0]) == agentui::LEGEND_WORDS, "one word per Legend item");
static_assert(static_cast<size_t>(W::Pace) + 1 == agentui::LEGEND_WORDS, "the Legend's words end with Pace");

agentui::Box toUi(const agentscreens::Box& b) { return agentui::Box{b.x, b.y, b.w, b.h}; }
agentscreens::Box fromUi(const agentui::Box& b) { return agentscreens::Box{b.x, b.y, b.w, b.h}; }

}  // namespace

AgentLegendActivity::AgentLegendActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("AgentLegend", renderer, mappedInput) {}

void AgentLegendActivity::onEnter() {
  Activity::onEnter();
  for (size_t i = 0; i < agentui::LEGEND_WORDS; ++i) view.words[i] = I18n::getInstance().get(WORDS[i]);
  view.windowLabel[0] = tr(STR_AGENTS_WINDOW_5H);
  view.windowLabel[1] = tr(STR_AGENTS_WINDOW_WEEK);
  view.settingWords[static_cast<int>(agentui::LegendSetting::Pips)] = tr(STR_AGENTS_PIPS);
  view.settingWords[static_cast<int>(agentui::LegendSetting::Glow)] = tr(STR_AGENTS_GLOW);
  view.settingWords[static_cast<int>(agentui::LegendSetting::Fun)] = tr(STR_AGENTS_BLOT);
  view.settingWords[static_cast<int>(agentui::LegendSetting::Home)] = tr(STR_AGENTS_HOME);
  show(0);
}

void AgentLegendActivity::show(const int page) {
  {
    RenderLock lock(*this);
    agentui::layoutLegend(toUi(agentscreens::screenArea(renderer)), page, layout);
    view.page = layout.page;
    view.settings[static_cast<int>(agentui::LegendSetting::Pips)] = agentlinksvc::pipsOn() ? 1 : 0;
    view.settings[static_cast<int>(agentui::LegendSetting::Glow)] = agentlinksvc::glowMode();
    view.settings[static_cast<int>(agentui::LegendSetting::Fun)] = agentlinksvc::funMode();
    view.settings[static_cast<int>(agentui::LegendSetting::Home)] = agentlinksvc::homeOn() ? 1 : 0;
  }
  requestUpdate();
}

void AgentLegendActivity::loop() {
  if (agentscreens::wentBack(mappedInput, fromUi(layout.rail.back))) {
    finish();
    return;
  }
  int step = 0;
  if (mappedInput.wasReleased(MappedInputManager::Button::Down) ||
      mappedInput.wasReleased(MappedInputManager::Button::Right)) {
    step = 1;
  } else if (mappedInput.wasReleased(MappedInputManager::Button::Up) ||
             mappedInput.wasReleased(MappedInputManager::Button::Left)) {
    step = -1;
  } else if (mappedInput.hasTouch()) {
    const auto swipe = mappedInput.wasSwipe();
    if (swipe == MappedInputManager::SwipeDir::Up || swipe == MappedInputManager::SwipeDir::Left) step = 1;
    if (swipe == MappedInputManager::SwipeDir::Down || swipe == MappedInputManager::SwipeDir::Right) step = -1;
  }
  if (step != 0) {
    const int next = std::clamp(static_cast<int>(layout.page) + step, 0, static_cast<int>(layout.pages) - 1);
    if (next != layout.page) show(next);
    return;
  }
  // The last page's settings: a tap moves a row to its next value (one repaint).
  int x = 0, y = 0;
  if (!mappedInput.hasTouch() || !mappedInput.wasScreenTapped(x, y)) return;
  switch (agentui::hitLegendSetting(layout, x, y)) {
    case static_cast<int>(agentui::LegendSetting::Pips):
      agentlinksvc::setPips(!agentlinksvc::pipsOn());
      break;
    case static_cast<int>(agentui::LegendSetting::Glow):
      agentlinksvc::setGlow(static_cast<uint8_t>((agentlinksvc::glowMode() + 1) % 3));
      break;
    case static_cast<int>(agentui::LegendSetting::Fun):
      agentlinksvc::setFun(static_cast<uint8_t>((agentlinksvc::funMode() + 1) % 3));
      break;
    case static_cast<int>(agentui::LegendSetting::Home):
      // Home itself changes when the reader is next taken there.
      agentlinksvc::setHome(!agentlinksvc::homeOn());
      break;
    default:
      return;
  }
  show(layout.page);
}

void AgentLegendActivity::render(RenderLock&&) {
  const uint32_t started = millis();
  renderer.clearScreen();
  // Quarters, as the old header draws them.
  view.battery = static_cast<int8_t>((std::min<int>(powerManager.getBatteryPercentage(), 100) + 12) / 25);
  GfxCanvas canvas(renderer);
  agentui::drawLegend(canvas, layout, view);
  agentscreens::present(renderer, "legend", started, !opened);
  opened = true;
}
#endif

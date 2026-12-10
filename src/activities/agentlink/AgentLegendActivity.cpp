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

// The Legend's phrases, in the order of agentui::LegendWord, and its captions, in the order of
// agentui::LegendGroup.
constexpr StrId WORDS[] = {
    StrId::STR_LEGEND_NEEDS_YOU,    StrId::STR_LEGEND_WORKING,      StrId::STR_LEGEND_DONE,
    StrId::STR_LEGEND_FAILED,       StrId::STR_LEGEND_IDLE,         StrId::STR_LEGEND_RUN,
    StrId::STR_LEGEND_EDIT,         StrId::STR_LEGEND_READ,         StrId::STR_LEGEND_SEARCH,
    StrId::STR_LEGEND_WEB,          StrId::STR_LEGEND_SUB_AGENT,    StrId::STR_LEGEND_QUESTION,
    StrId::STR_LEGEND_PLAN,         StrId::STR_LEGEND_GIT,          StrId::STR_LEGEND_TESTS,
    StrId::STR_LEGEND_MCP,          StrId::STR_LEGEND_OTHER,        StrId::STR_LEGEND_ALLOW,
    StrId::STR_LEGEND_DENY,         StrId::STR_LEGEND_ALWAYS,       StrId::STR_LEGEND_MORE,
    StrId::STR_LEGEND_ON_PC,        StrId::STR_AGENTS_REVIEW,       StrId::STR_LEGEND_TYPE,
    StrId::STR_LEGEND_SEND,         StrId::STR_LEGEND_STOP,         StrId::STR_AGENTS_NOTIFY,
    StrId::STR_LEGEND_NOTIFY_ON,    StrId::STR_AGENTS_SNOOZE,       StrId::STR_LEGEND_RUN_AGAIN,
    StrId::STR_LEGEND_QUEUED,       StrId::STR_AGENTS_BACK,         StrId::STR_LEGEND_USAGE,
    StrId::STR_LEGEND_LEGEND,       StrId::STR_LEGEND_DESK,         StrId::STR_LIBRARY,
    StrId::STR_FILE_TRANSFER,       StrId::STR_SETTINGS_TITLE,      StrId::STR_PLUGINS,
    StrId::STR_LEGEND_BOOK,         StrId::STR_LEGEND_USB,          StrId::STR_LEGEND_BLUETOOTH,
    StrId::STR_AGENTS_BT_OFF,       StrId::STR_LEGEND_PC_ABSENT,    StrId::STR_AGENTS_ANSWERED_PC,
    StrId::STR_AGENTS_CLAUDE,       StrId::STR_LEGEND_OTHER_AGENT,  StrId::STR_LEGEND_PROJECT,
    StrId::STR_LEGEND_PULL_REQUEST, StrId::STR_LEGEND_FILES,        StrId::STR_LEGEND_DIFF,
    StrId::STR_LEGEND_CLOCK,        StrId::STR_LEGEND_TIME_LEFT,    StrId::STR_LEGEND_WARNING,
    StrId::STR_LEGEND_MESSAGE,      StrId::STR_LEGEND_ACCEPT_EDITS, StrId::STR_LEGEND_AUTO,
    StrId::STR_LEGEND_TRAIL,        StrId::STR_LEGEND_GLOW,         StrId::STR_LEGEND_PET,
    StrId::STR_LEGEND_PIPS,         StrId::STR_LEGEND_DOG_EAR,      StrId::STR_LEGEND_HOLD,
    StrId::STR_LEGEND_HOLD_LONG,    StrId::STR_LEGEND_EXPIRED,      StrId::STR_LEGEND_LOST,
    StrId::STR_LEGEND_GAUGE,        StrId::STR_LEGEND_PACE,
};
static_assert(sizeof(WORDS) / sizeof(WORDS[0]) == agentui::LEGEND_WORDS, "one phrase per Legend item");
static_assert(static_cast<size_t>(W::Pace) + 1 == agentui::LEGEND_WORDS, "the Legend's phrases end with Pace");
constexpr StrId GROUPS[] = {
    StrId::STR_LEGEND_STATES, StrId::STR_LEGEND_KINDS, StrId::STR_LEGEND_ACTS,
    StrId::STR_LEGEND_MARKS,  StrId::STR_LEGEND_DRAWN, StrId::STR_SETTINGS_TITLE,
};
static_assert(sizeof(GROUPS) / sizeof(GROUPS[0]) == agentui::LEGEND_GROUPS, "one caption per Legend group");

agentui::Box toUi(const agentscreens::Box& b) { return agentui::Box{b.x, b.y, b.w, b.h}; }
agentscreens::Box fromUi(const agentui::Box& b) { return agentscreens::Box{b.x, b.y, b.w, b.h}; }

}  // namespace

AgentLegendActivity::AgentLegendActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("AgentLegend", renderer, mappedInput) {}

void AgentLegendActivity::onEnter() {
  Activity::onEnter();
  for (size_t i = 0; i < agentui::LEGEND_WORDS; ++i) view.words[i] = I18n::getInstance().get(WORDS[i]);
  for (size_t i = 0; i < agentui::LEGEND_GROUPS; ++i) view.groups[i] = I18n::getInstance().get(GROUPS[i]);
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
    view.settings[static_cast<int>(agentui::LegendSetting::Pips)] = agentlinksvc::pipsOn() ? 1 : 0;
    view.settings[static_cast<int>(agentui::LegendSetting::Glow)] = agentlinksvc::glowMode();
    view.settings[static_cast<int>(agentui::LegendSetting::Fun)] = agentlinksvc::funMode();
    view.settings[static_cast<int>(agentui::LegendSetting::Home)] = agentlinksvc::homeOn() ? 1 : 0;
  }
  requestUpdate();
}

void AgentLegendActivity::loop() {
  if (agentscreens::wentBack(mappedInput, fromUi(layout.head.back))) {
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
  // A tap on the head's dots turns to the next page (from the last, the first). On the last page a tap
  // on a settings row moves it to its next value (one repaint). The rows of symbols take no tap.
  int x = 0, y = 0;
  if (!mappedInput.hasTouch() || !mappedInput.wasScreenTapped(x, y)) return;
  if (layout.head.dots.contains(x, y)) {
    show((layout.page + 1) % layout.pages);
    return;
  }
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

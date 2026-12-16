#include "MainLoopActions.h"

#include <HalDisplay.h>
#include <HalFrontlight.h>
#include <HalGPIO.h>
#include <Logging.h>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "activities/ActivityManager.h"
#include "activities/RenderLock.h"

namespace mainloop {
namespace {

void toggleFrontlight() {
  if (!Frontlight.present()) return;
  const bool lightOn = !Frontlight.isOn();
  Frontlight.setOn(lightOn);
  SETTINGS.frontlightOn = lightOn ? 1 : 0;
  SETTINGS.saveToFile();
  LOG_INF("LIGHT", "Frontlight toggled %s", lightOn ? "on" : "off");
}

}  // namespace

void screenActions(GfxRenderer& renderer, MappedInputManager& mappedInput, ActivityManager& activities) {
  // Refresh screen when power button is short-pressed with FORCE_REFRESH setting.
  if (mappedInput.homeButtonAction() == HomeButtonAction::ToggleFrontlight) {
    toggleFrontlight();
  }
  if (mappedInput.homeButtonAction() == HomeButtonAction::Refresh ||
      (SETTINGS.shortPwrBtn == CrossPointSettings::SHORT_PWRBTN::FORCE_REFRESH && mappedInput.wasPowerSingleClick())) {
    LOG_DBG("MAIN", "Manual screen refresh triggered");
    if (!activities.handleForcedRefresh()) {
      RenderLock lock;
      renderer.displayBuffer(HalDisplay::HALF_REFRESH);
    }
  }

  // Refresh the battery icon when USB is plugged or unplugged.
  // Placed after sleep guards so we never queue a render that won't be processed.
  // Not while reading: there a repaint is a full page re-render (visible
  // flash, the AA pass re-running, and a frontlight dip under the refresh
  // load); the reader's status bar picks the charging state up on the next
  // page turn instead.
  if (gpio.wasUsbStateChanged() && !activities.isReaderActivity()) {
    activities.requestUpdate();
  }
}

}  // namespace mainloop

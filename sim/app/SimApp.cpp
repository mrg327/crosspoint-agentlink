// The sim's main.cpp: the device's globals and fonts, the AgentLink parts of setup() and loop().
#include "SimApp.h"

#include "activities/ActivityManager.h"
#include <BoardConfig.h>
#include <EpdFont.h>
#include <EpdFontFamily.h>
#include <FontCacheManager.h>
#include <FontDecompressor.h>
#include <GfxRenderer.h>
#include <HalClock.h>
#include <HalDisplay.h>
#include <HalFrontlight.h>
#include <HalGPIO.h>
#include <HalPowerManager.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <builtinFonts/all.h>

#include <chrono>
#include <thread>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "SimHost.h"
#include "activities/agentlink/AgentOtaActivity.h"
#include "activities/agentlink/AgentPairActivity.h"
#include "agentlink/AgentLinkService.h"
#include "components/UITheme.h"
#include "fontIds.h"

GfxRenderer renderer(display);
MappedInputManager mappedInputManager(gpio, renderer);
ActivityManager activityManager(renderer, mappedInputManager);
FontDecompressor fontDecompressor;
FontCacheManager fontCacheManager(renderer.getFontMap(), renderer.getSdCardFonts(), renderer.getTtfFonts());

// The device's fonts (src/main.cpp), without the SD card fonts the agent screens do not use.
EpdFont notosans14RegularFont(&notosans_14_regular);
EpdFont notosans14BoldFont(&notosans_14_bold);
EpdFont notosans14ItalicFont(&notosans_14_italic);
EpdFont notosans14BoldItalicFont(&notosans_14_bolditalic);
EpdFontFamily notosans14FontFamily(14, &notosans14RegularFont, &notosans14BoldFont, &notosans14ItalicFont,
                                   &notosans14BoldItalicFont);
EpdFont notosans12RegularFont(&notosans_12_regular);
EpdFont notosans12BoldFont(&notosans_12_bold);
EpdFont notosans12ItalicFont(&notosans_12_italic);
EpdFont notosans12BoldItalicFont(&notosans_12_bolditalic);
EpdFontFamily notosans12FontFamily(12, &notosans12RegularFont, &notosans12BoldFont, &notosans12ItalicFont,
                                   &notosans12BoldItalicFont);
EpdFont notosans16RegularFont(&notosans_16_regular);
EpdFont notosans16BoldFont(&notosans_16_bold);
EpdFont notosans16ItalicFont(&notosans_16_italic);
EpdFont notosans16BoldItalicFont(&notosans_16_bolditalic);
EpdFontFamily notosans16FontFamily(16, &notosans16RegularFont, &notosans16BoldFont, &notosans16ItalicFont,
                                   &notosans16BoldItalicFont);
EpdFont notosans18RegularFont(&notosans_18_regular);
EpdFont notosans18BoldFont(&notosans_18_bold);
EpdFont notosans18ItalicFont(&notosans_18_italic);
EpdFont notosans18BoldItalicFont(&notosans_18_bolditalic);
EpdFontFamily notosans18FontFamily(18, &notosans18RegularFont, &notosans18BoldFont, &notosans18ItalicFont,
                                   &notosans18BoldItalicFont);
EpdFont smallFont(&ubuntu_8_regular);
EpdFontFamily smallFontFamily(8, &smallFont);
EpdFont ui10RegularFont(&ubuntu_10_regular);
EpdFont ui10BoldFont(&ubuntu_10_bold);
EpdFontFamily ui10FontFamily(10, &ui10RegularFont, &ui10BoldFont);
EpdFont ui12RegularFont(&ubuntu_12_regular);
EpdFont ui12BoldFont(&ubuntu_12_bold);
EpdFontFamily ui12FontFamily(12, &ui12RegularFont, &ui12BoldFont);

namespace sim::app {

extern std::string gTopActivity;  // SimActivityManager.cpp

namespace {

bool gUsbPower = true;

void syncOrientation() {
  int rot = 1;
  switch (renderer.getOrientation()) {
    case GfxRenderer::Portrait:
      rot = 1;
      break;
    case GfxRenderer::LandscapeClockwise:
      rot = 2;
      break;
    case GfxRenderer::PortraitInverted:
      rot = 3;
      break;
    case GfxRenderer::LandscapeCounterClockwise:
      rot = 0;
      break;
  }
  sim::setLogicalSize(renderer.getScreenWidth(), renderer.getScreenHeight(), rot);
}

// Text lines the link hands back (main.cpp's handleSerialLine): the sim has no serial console.
void onAgentLinkLine(const char* text, size_t len, void*) { LOG_INF("SIM", "serial line: %.*s", int(len), text); }

}  // namespace

void notReachable(const char* what) { LOG_INF("SIM", "not in the sim: %s (stays on %s)", what, gTopActivity.c_str()); }

void boot(const BootOptions& opts) {
  gUsbPower = opts.usbPower;
  sim::setUsbPower(opts.usbPower);
  agentlinksvc::setupSerial();
  gpio.begin();
  powerManager.begin();
  halClock.begin();
  if (!Storage.begin()) LOG_ERR("SIM", "storage: no SD dir");
  SETTINGS.loadFromFile();
  I18N.setLanguage(static_cast<Language>(SETTINGS.language));
  UITheme::getInstance().reload();

  display.begin(false);
  renderer.begin();
  activityManager.begin();
  if (!fontDecompressor.init()) LOG_ERR("SIM", "font decompressor init failed");
  fontCacheManager.setFontDecompressor(&fontDecompressor);
  renderer.setFontCacheManager(&fontCacheManager);
  renderer.insertFont(NOTOSANS_14_FONT_ID, notosans14FontFamily);
  renderer.insertFont(NOTOSANS_12_FONT_ID, notosans12FontFamily);
  renderer.insertFont(NOTOSANS_16_FONT_ID, notosans16FontFamily);
  renderer.insertFont(NOTOSANS_18_FONT_ID, notosans18FontFamily);
  renderer.insertFont(UI_10_FONT_ID, ui10FontFamily);
  renderer.insertFont(UI_12_FONT_ID, ui12FontFamily);
  renderer.insertFont(SMALL_FONT_ID, smallFontFamily);
  syncOrientation();

  activityManager.goHome();
  loopOnce();
}

void loopOnce() {
  mappedInputManager.update();
  gUsbPower = gpio.isUsbConnected();
  bool remoteActed = false;
  agentlinksvc::tick(gUsbPower, &onAgentLinkLine, &remoteActed);
  AgentPairActivity::showIfPairing(renderer, mappedInputManager);
  AgentOtaActivity::showIfUpdating(renderer, mappedInputManager);
  // As in src/main.cpp loop(): home-button actions and the USB plug repaint.
  if (mappedInputManager.homeButtonAction() == HomeButtonAction::ToggleFrontlight && Frontlight.present()) {
    const bool lightOn = !Frontlight.isOn();
    Frontlight.setOn(lightOn);
    SETTINGS.frontlightOn = lightOn ? 1 : 0;
  }
  if (mappedInputManager.homeButtonAction() == HomeButtonAction::Refresh ||
      (SETTINGS.shortPwrBtn == CrossPointSettings::SHORT_PWRBTN::FORCE_REFRESH &&
       mappedInputManager.wasPowerSingleClick())) {
    if (!activityManager.handleForcedRefresh()) renderer.displayBuffer(HalDisplay::HALF_REFRESH);
  }
  if (gpio.wasUsbStateChanged() && !activityManager.isReaderActivity()) activityManager.requestUpdate();
  activityManager.loop();
  syncOrientation();
}

void run(uint32_t ms, uint32_t stepMs) {
  if (stepMs == 0) stepMs = 1;
  for (uint32_t done = 0; done < ms; done += stepMs) {
    const uint32_t step = ms - done < stepMs ? ms - done : stepMs;
    if (sim::wallClock()) {
      std::this_thread::sleep_for(std::chrono::milliseconds(step));
    } else {
      sim::advanceMs(step);
    }
    loopOnce();
  }
}

agentlink::Link* link() { return agentlinksvc::link(); }

std::string topActivity() { return gTopActivity; }

}  // namespace sim::app

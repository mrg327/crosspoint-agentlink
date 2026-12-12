// ActivityManager for the sim. Same screen-stack rules as src/activities/ActivityManager.cpp
// (pending push/pop/replace handled after the activity's loop), but the render runs on the
// caller's thread right where the device would wake its render task: the sim has one thread and a
// virtual clock, so every run is the same. Screens outside AgentLink (reader, settings, library,
// ...) are not in the sim; asking for one logs it and stays put.
//
// Keep in step with ActivityManager.cpp when its stack handling changes.
#include <HalDisplay.h>
#include <HalPowerManager.h>
#include <Logging.h>

#include "activities/Activity.h"
#include "activities/ActivityManager.h"
#include "CrossPointSettings.h"
#include "activities/agentlink/AgentHomeActivity.h"
#include "agentlink/AgentLinkService.h"
#include "activities/util/FrontlightPanelActivity.h"
#include "components/HeaderBackTapTarget.h"

namespace sim::app {
// sim/app/SimApp.cpp: the name of a screen the firmware asked for that the sim does not have.
void notReachable(const char* what);
// The top activity's name, kept here because only ActivityManager may read Activity::name.
std::string gTopActivity;
}  // namespace sim::app

ActivityManager::ActivityManager(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : renderer(renderer), mappedInput(mappedInput), renderingMutex(xSemaphoreCreateMutex()) {
  stackActivities.reserve(10);
}

ActivityManager::~ActivityManager() = default;

// No render task: renderTaskHandle stays null and renders run inline (renderTaskTrampoline).
void ActivityManager::begin() {}

// One render pass (the body of the device's render task loop).
void ActivityManager::renderTaskTrampoline(void* param) {
  auto* self = static_cast<ActivityManager*>(param);
  // A render that asks for another: run it after this one, as the device's task would.
  static bool rendering = false;
  if (rendering) {
    self->requestedUpdate = true;
    return;
  }
  rendering = true;
  RenderLock lock;
  if (self->currentActivity) {
    HalPowerManager::Lock powerLock;
    display.setInverted(SETTINGS.screenInverted != 0);
    const uint32_t renderingVisit = self->screenVisit;
    self->currentActivity->render(std::move(lock));
    self->paintedVisit.store(renderingVisit, std::memory_order_release);
    self->renderedAt.store(millis(), std::memory_order_relaxed);
  }
  rendering = false;
}

void ActivityManager::renderTaskLoop() {
  for (;;) renderTaskTrampoline(this);
}

void ActivityManager::loop() {
  if (mappedInput.consumeSuppressedRelease()) return;

  if (currentActivity && pendingAction == PendingAction::None) {
    if (!currentActivity->isHomeActivity() && mappedInput.wasHomeGesture()) {
      if (currentActivity->handleHomeGesture()) return;
      goHome();
      return;
    }
    // Same as ActivityManager.cpp: the status-bar tap and top-edge swipe open the light panel.
    bool statusBarTap = false;
    if (mappedInput.hasTouch() && (currentActivity->name == "Home" || currentActivity->name == "FileBrowser" ||
                                   currentActivity->name == "Settings" || currentActivity->name == "SettingsList" ||
                                   currentActivity->name == "NetworkModeSelection")) {
      int tx = 0;
      int ty = 0;
      statusBarTap = mappedInput.wasScreenTapped(tx, ty) && ty < 44 && !HeaderBackTapTarget::contains(tx, ty);
    }
    if (mappedInput.hasTouch() && currentActivity->name != "FrontlightPanel" &&
        (statusBarTap || mappedInput.wasLightPanelGesture())) {
      pushActivity(std::make_unique<FrontlightPanelActivity>(renderer, mappedInput));
      return;
    }
    currentActivity->loop();
  }

  while (pendingAction != PendingAction::None) {
    if (pendingAction == PendingAction::Pop) {
      RenderLock lock;
      if (!currentActivity) {
        pendingAction = PendingAction::None;
        continue;
      }
      ++screenVisit;
      ActivityResult pendingResult = std::move(currentActivity->result);
      exitActivity(lock);
      pendingAction = PendingAction::None;
      if (stackActivities.empty()) {
        lock.unlock();
        goHome();
        continue;
      }
      currentActivity = std::move(stackActivities.back());
      stackActivities.pop_back();
      if (currentActivity->resultHandler) {
        auto handler = std::move(currentActivity->resultHandler);
        currentActivity->resultHandler = nullptr;
        lock.unlock();
        handler(pendingResult);
      }
      if (pendingAction == PendingAction::None) requestUpdate();
      continue;
    } else if (pendingActivity) {
      RenderLock lock;
      if (pendingAction == PendingAction::Replace || pendingAction == PendingAction::ReplaceForSleep) {
        exitActivity(lock);
        while (!stackActivities.empty()) {
          stackActivities.back()->onExit();
          stackActivities.pop_back();
        }
      } else if (pendingAction == PendingAction::Push) {
        stackActivities.push_back(std::move(currentActivity));
        HeaderBackTapTarget::clear();
      }
      ++screenVisit;
      pendingAction = PendingAction::None;
      currentActivity = std::move(pendingActivity);
      lock.unlock();
      currentActivity->onEnter();
      continue;
    } else {
      pendingAction = PendingAction::None;
    }
  }

  if (requestedUpdate.exchange(false)) renderTaskTrampoline(this);
  sim::app::gTopActivity = currentActivity ? currentActivity->name : std::string();
}

void ActivityManager::exitActivity(const RenderLock&) {
  if (currentActivity) {
    currentActivity->onExit();
    currentActivity.reset();
  }
  HeaderBackTapTarget::clear();
}

void ActivityManager::replaceActivity(std::unique_ptr<Activity>&& newActivity) {
  mappedInput.resetHomeButtonInput();
  if (currentActivity) {
    pendingActivity = std::move(newActivity);
    pendingAction = PendingAction::Replace;
  } else {
    currentActivity = std::move(newActivity);
    currentActivity->onEnter();
  }
}

void ActivityManager::goToFileTransfer() { sim::app::notReachable("FileTransfer"); }
void ActivityManager::goToJoinNetwork() { sim::app::notReachable("JoinNetwork"); }
void ActivityManager::goToUsbDrive() { sim::app::notReachable("UsbDrive"); }
void ActivityManager::goToSettings(SettingsSection) { sim::app::notReachable("Settings"); }
void ActivityManager::goToFileBrowser(std::string) { sim::app::notReachable("FileBrowser"); }
void ActivityManager::goToLibrary() { sim::app::notReachable("Library"); }
void ActivityManager::goToBrowser() { sim::app::notReachable("OpdsBrowser"); }
void ActivityManager::goToPlugins() { sim::app::notReachable("Plugins"); }
void ActivityManager::goToReader(std::string, bool) { sim::app::notReachable("Reader"); }
void ActivityManager::goToSleep(bool) { sim::app::notReachable("Sleep"); }
void ActivityManager::goToBoot() { sim::app::notReachable("Boot"); }
void ActivityManager::goToFullScreenMessage(std::string message, EpdFontFamily::Style) {
  LOG_INF("SIM", "full screen message: %s", message.c_str());
  sim::app::notReachable("FullScreenMessage");
}
void ActivityManager::goToCrashReport() { sim::app::notReachable("CrashReport"); }

void ActivityManager::goHome(HomeMenuItem, bool cleanInitialRefresh) {
  // The sim always runs the agent home (agentlinksvc::homeOn() is on in the sim's settings).
  replaceActivity(std::make_unique<AgentHomeActivity>(renderer, mappedInput, cleanInitialRefresh));
}

void ActivityManager::pushActivity(std::unique_ptr<Activity>&& activity) {
  mappedInput.resetHomeButtonInput();
  pendingActivity = std::move(activity);
  pendingAction = PendingAction::Push;
}

void ActivityManager::popActivity() {
  mappedInput.resetHomeButtonInput();
  pendingActivity.reset();
  pendingAction = PendingAction::Pop;
}

bool ActivityManager::preventAutoSleep() const { return currentActivity && currentActivity->preventAutoSleep(); }
bool ActivityManager::requiresExclusiveStorageLoop() const { return false; }
bool ActivityManager::isReaderActivity() const { return false; }
bool ActivityManager::isForegroundReader() const { return false; }
bool ActivityManager::isForegroundAgentScreen() const {
  return currentActivity && currentActivity->name.rfind("Agent", 0) == 0;
}
bool ActivityManager::isRemoteReaderContext() const { return false; }
bool ActivityManager::remoteClick(RemoteButton) { return false; }
bool ActivityManager::isForegroundHomeShown() const {
  return pendingAction == PendingAction::None && currentActivity && currentActivity->name == "Home" &&
         paintedVisit.load(std::memory_order_acquire) == screenVisit;
}
bool ActivityManager::remoteTurn(bool, bool) { return false; }
bool ActivityManager::remoteShortcut(bool) { return false; }
bool ActivityManager::handleForcedRefresh() { return currentActivity && currentActivity->handleForcedRefresh(); }
bool ActivityManager::skipLoopDelay() const { return currentActivity && currentActivity->skipLoopDelay(); }
ScreenshotInfo ActivityManager::getScreenshotInfo() const {
  return currentActivity ? currentActivity->getScreenshotInfo() : ScreenshotInfo{};
}
void ActivityManager::prepareForSleep() {}

void ActivityManager::requestUpdate(bool immediate) {
  if (immediate) {
    renderTaskTrampoline(this);
  } else {
    requestedUpdate = true;
  }
}

void ActivityManager::requestUpdateAndWait() { renderTaskTrampoline(this); }

RenderLock::RenderLock(Mode mode) {
  isLocked = xSemaphoreTake(activityManager.renderingMutex, mode == Mode::Try ? 0 : portMAX_DELAY) == pdTRUE;
}
RenderLock::RenderLock(Activity&) : RenderLock(Mode::Blocking) {}
RenderLock::~RenderLock() { unlock(); }
void RenderLock::unlock() {
  if (isLocked) {
    xSemaphoreGive(activityManager.renderingMutex);
    isLocked = false;
  }
}
const char* RenderLock::holderName() { return "none"; }
bool RenderLock::peek() { return false; }

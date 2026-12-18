// The sim's half of ActivityManager. The screen stack, loop and render pass are the real
// src/activities/ActivityManager.cpp; this file gives the routes to screens the sim does not have
// (src/activities/ActivityManagerRoutes.cpp on the device) and the inline render scheduler.
#include <Logging.h>

#include "InlineRenderScheduler.h"
#include "activities/ActivityManager.h"
#include "activities/agentlink/AgentHomeActivity.h"

namespace sim::app {
// sim/app/SimApp.cpp: the name of a screen the firmware asked for that the sim does not have.
void notReachable(const char* what);
}  // namespace sim::app

// The device's global is not destroyed (it asserts); the sim returns from main, so this runs.
ActivityManager::~ActivityManager() = default;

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

// No reader in the sim, so no remote page turns.
bool ActivityManager::remoteTurn(bool, bool) { return false; }
bool ActivityManager::remoteShortcut(bool) { return false; }

namespace sim::app {

// Renders on the caller's thread where the device would wake its render task: the sim has one
// thread and a virtual clock, so every run is the same.
void InlineRenderScheduler::request() {
  // A render that asks for another: run it after the current loop pass, as the task would.
  if (rendering) {
    manager->requestUpdate();
    return;
  }
  rendering = true;
  manager->renderFrame();
  rendering = false;
}

}  // namespace sim::app

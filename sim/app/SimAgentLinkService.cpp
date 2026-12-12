// agentlinksvc for the sim: the same API as src/agentlink/AgentLinkService.cpp, with the link on
// the sim's port (sim::port(): a scripted daemon, or a pty to a real agentlinkd) instead of USB CDC
// or BLE. The link exists while USB power is on and a port is set, as a USB link does on the
// device. Settings live in memory with the device's defaults. No radio, no OTA.
#include "agentlink/AgentLinkService.h"

#include <BoardConfig.h>
#include <Logging.h>

#include <cstdio>
#include <cstring>
#include <memory>

#include "SimHost.h"
#include "agentlink/AgentDay.h"
#include "agentlink/AgentGlow.h"

namespace agentlinksvc {
namespace {

using agentlink::Transport;
using agentlink::TransportMode;

std::unique_ptr<agentlink::Link> gLink;
agentlink::LinkPort* gLinkPort = nullptr;
bool stopped = false;
bool usbHost = false;
bool typing = false;
TransportMode currentMode = TransportMode::Usb;
bool pipsSetting = true;
uint8_t glowSetting = 1;
uint8_t funSetting = 2;
bool homeSetting = true;
bool deskSetting = false;
char lastHost[33] = {};

// The device's makeConfig() (AgentLinkService.cpp), with a fixed uid.
agentlink::LinkConfig makeConfig() {
  agentlink::LinkConfig cfg;
  cfg.board = BoardConfig::ACTIVE.name;
  cfg.fw = CROSSPOINT_VERSION;
  const uint8_t uid[8] = {0x51, 0xA5, 0x1A, 0x00, 0x00, 0x01, 0, 0};
  memcpy(cfg.uid, uid, sizeof(uid));
  cfg.dispW = BoardConfig::ACTIVE.displayWidth;
  cfg.dispH = BoardConfig::ACTIVE.displayHeight;
  cfg.nbtn = 7;
  cfg.touch = BoardConfig::hasTouch();
  cfg.keys = cfg.touch;
  cfg.battery = true;
#if defined(CROSSPOINT_AGENTLINK_OTA)
  cfg.ota = true;
  cfg.fwMinor = 21;
#endif
#if defined(CROSSPOINT_AGENTLINK_DRAINLOG)
  cfg.power = true;
#endif
  cfg.graph = true;
  cfg.usage = true;
  return cfg;
}

void freeLink(const char* why) {
  if (!gLink) return;
  gLink.reset();
  gLinkPort = nullptr;
  LOG_INF("ALINK", "link down transport usb (%s)", why);
}

}  // namespace

void setupSerial() { agentday::begin(); }

bool tick(const bool usbPower, const agentlink::Link::LineFn lineFn, void* lineCtx) {
  agentglow::tick();
  usbHost = usbPower && sim::port() != nullptr && !stopped;
  if (gLink && (!usbHost || gLinkPort != sim::port())) freeLink("USB gone");
  if (!gLink && usbHost) {
    gLinkPort = sim::port();
    gLink = std::make_unique<agentlink::Link>(*gLinkPort, makeConfig());
    LOG_INF("ALINK", "link up transport usb");
  }
  if (!gLink) return false;
  gLink->setLineHandler(lineFn, lineCtx);
  gLink->tick(millis());
  agentday::tick(*gLink);
  if (gLink->hostName()[0]) snprintf(lastHost, sizeof(lastHost), "%s", gLink->hostName());
  return true;
}

void stop() {
  stopped = true;
  freeLink("USB Drive");
}
void beforeSleep() {
  agentglow::cancel();
  agentday::beforeSleep(gLink.get());
  freeLink("sleep");
}
bool usbDriveActive() { return stopped; }
agentlink::Link* link() { return gLink.get(); }
Transport transport() { return gLink ? Transport::Usb : Transport::None; }
uint8_t waitingCount() {
  if (!gLink) return 0;
  const size_t n = gLink->model().waitingCount();
  return static_cast<uint8_t>(n > 255 ? 255 : n);
}
void setMode(TransportMode m) { currentMode = m; }
TransportMode mode() { return currentMode; }
void describe(char* out, size_t cap) {
  snprintf(out, cap, "mode usb transport %s linked %d host %s (sim)", gLink ? "usb" : "none",
           gLink && gLink->state() == agentlink::LinkState::Linked ? 1 : 0, lastHost[0] ? lastHost : "-");
}
bool command(const char*) { return false; }

bool pipsOn() { return pipsSetting; }
void setPips(bool on) { pipsSetting = on; }
uint8_t glowMode() { return glowSetting; }
void setGlow(uint8_t m) { glowSetting = m > 2 ? 1 : m; }
bool deskOn() { return deskSetting; }
void setDesk(bool on) { deskSetting = on; }
uint8_t funMode() { return funSetting; }
void setFun(uint8_t m) { funSetting = m > 2 ? 2 : m; }
bool homeOn() { return homeSetting; }
void setHome(bool on) { homeSetting = on; }
bool radioOff() { return false; }
bool knowsPc() { return lastHost[0] != 0; }

bool radioUp() { return false; }
bool bleConnected() { return false; }
uint16_t bleInterval() { return 0; }
bool usbHostPresent() { return usbHost; }
bool busy() { return typing; }
bool holdsCpu() { return typing || usbHost; }
void setTyping(bool on) { typing = on; }
bool releaseRadio() { return true; }
void yieldRadio() {}

Pairing pairing() {
  Pairing p;
  p.host = lastHost;
  return p;
}
void cancelPairing() {}
bool forgetPeer() { return false; }
bool openPairWindow(const char*) { return false; }
void holdPairWindow() {}
void bluetoothSwitched(bool) {}
void migrateBluetooth() {}

}  // namespace agentlinksvc

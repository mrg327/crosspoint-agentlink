// The sim's half of agentlinksvc: AgentLinkCore (src/agentlink/AgentLinkCore.cpp, the device's own
// link policy) over one USB transport on the sim's port (sim::port(): a scripted daemon, or a pty to
// a real agentlinkd). The link exists while USB power is on and a port is set, as a USB link does on
// the device. Settings go to the Preferences shim. No radio: its functions answer as with none.
#include <cstring>

#include "SimHost.h"
#include "agentlink/AgentLinkCore.h"
#include "agentlink/AgentLinkService.h"

namespace agentlinksvc {
namespace {

using agentlink::Transport;

class SimUsbTransport final : public ITransport {
 public:
  Transport kind() const override { return Transport::Usb; }
  void sense(unsigned long, const bool usbPower, LinkView, agentlink::TransportInputs& in) override {
    in.usbHost = usbPower && sim::port() != nullptr && !in.stopped;
  }
  LinkStep linkStep(const Transport want, const bool hasLink) const override {
    return want == Transport::Usb && !hasLink ? LinkStep::Alloc : LinkStep::Keep;
  }
  agentlink::LinkPort& openPort() override { return *sim::port(); }
};

agentlink::LinkConfig makeConfig() {
  agentlink::LinkConfig cfg = baseConfig();
  const uint8_t uid[8] = {0x51, 0xA5, 0x1A, 0x00, 0x00, 0x01, 0, 0};
  memcpy(cfg.uid, uid, sizeof(uid));
  return cfg;
}

SimUsbTransport usbTransport;
ITransport* const transports[] = {&usbTransport};
PrefsSettingsStore settingsStore("alink");
AgentLinkCore linkCore(transports, 1, settingsStore, &makeConfig);
}  // namespace

AgentLinkCore& core() { return linkCore; }

void setupSerial() { linkCore.begin(); }

bool radioOff() { return false; }
bool radioUp() { return false; }
bool bleConnected() { return false; }
uint16_t bleInterval() { return 0; }
bool releaseRadio() { return true; }
void yieldRadio() {}

Pairing pairing() {
  Pairing p;
  p.host = linkCore.lastHost();
  return p;
}
void cancelPairing() {}
bool forgetPeer() { return false; }
bool openPairWindow(const char*) { return false; }
void holdPairWindow() {}
void bluetoothSwitched(bool) {}
void migrateBluetooth() {}

}  // namespace agentlinksvc

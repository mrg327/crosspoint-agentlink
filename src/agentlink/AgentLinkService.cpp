#if defined(CROSSPOINT_AGENTLINK)
#include "AgentLinkService.h"

#include <AgentLink/Frame.h>
#include <AgentLink/LinkPower.h>
#include <AgentLink/UsbPort.h>
#include <Arduino.h>
#include <HalMemory.h>
#include <Logging.h>
#include <Preferences.h>
#include <esp_app_desc.h>
#include <esp_mac.h>

#include <atomic>
#include <cstdio>
#include <cstring>

#include "AgentLinkCore.h"

#if defined(CROSSPOINT_AGENTLINK_BLE)
#include <BlePageTurner.h>
#include <HalPowerManager.h>
#include <WiFi.h>

#include "../../lib/BlePageTurner/src/RadioPolicy.h"
#include "AgentLinkBle.h"
#include "CrossPointSettings.h"
#endif

// The device's transports and settings store for AgentLinkCore, and the radio's part of
// agentlinksvc. The link policy itself is in AgentLinkCore.cpp, which the host simulator runs too.
namespace agentlinksvc {

using agentlink::Transport;
using agentlink::TransportMode;

namespace {
// The USB RX queue must hold the largest frame (MAX_CHUNK and its two 0x00) plus what follows it while
// the main loop is busy; bytes past it are lost and the link resyncs. 6 KB for a 4 KB max_msg.
constexpr size_t RX_QUEUE_BYTES = agentlink::MAX_PAYLOAD > 4096 ? agentlink::MAX_CHUNK + 2 + 2048 : 6144;
// A host that stops sending SOF for this long is gone; shorter gaps are the SOF watchdog flapping.
constexpr unsigned long HOST_GONE_MS = 2000;
constexpr const char* PREFS_NAMESPACE = "alink";
#if defined(CROSSPOINT_AGENTLINK_BLE)
// Set once the Bluetooth switch was turned on for the update that made it the master switch
// (migrateBluetooth): a later choice of off is the user's and sticks.
constexpr const char* PREFS_BT_MIGRATED = "btmaster";
// A refused or failed radio start waits this long before the next try.
constexpr unsigned long BLE_RETRY_MS = 10000;
#endif

// USB Serial/JTAG.
class UsbTransport final : public ITransport {
 public:
  Transport kind() const override { return Transport::Usb; }
  void sense(unsigned long, const bool usbPower, LinkView, agentlink::TransportInputs& in) override {
    in.usbHost = hostPresent(usbPower);
  }
  LinkStep linkStep(const Transport want, const bool hasLink) const override {
    return want == Transport::Usb && !hasLink ? LinkStep::Alloc : LinkStep::Keep;
  }
  agentlink::LinkPort& openPort() override { return port_; }

 private:
  // Whether a USB host is there to talk to. The C3 boards have a USB detect line. S3 boards may
  // not (the X4 Pro infers USB from the charger, which reads "unplugged" once the battery is full),
  // so they use the USB Serial/JTAG SOF watchdog instead: it also reads false while USB Drive has
  // the PHY. It flaps for a few ms on a healthy link, so only a long silence counts as gone.
  bool hostPresent(const bool usbPower) {
#if CONFIG_IDF_TARGET_ESP32S3
    (void)usbPower;
    if (HWCDC::isPlugged()) {
      lastSeen_ = millis();
      seen_ = true;
    }
    return seen_ && millis() - lastSeen_ < HOST_GONE_MS;
#else
    return usbPower;
#endif
  }

  agentlink::UsbPort port_{logSerial};
  unsigned long lastSeen_ = 0;
  bool seen_ = false;
};

#if defined(CROSSPOINT_AGENTLINK_BLE)
// agentlinkble's radio, shared with the page turner (BlePageTurner).
class BleTransport final : public ITransport {
 public:
  Transport kind() const override { return Transport::Ble; }

  void sense(const unsigned long now, bool, const LinkView link, agentlink::TransportInputs& in) override {
    // Auto with a USB host that does not answer: BLE after a while (agentlink::UsbFallback).
    const bool onUsb = link.via == Transport::Usb;
    in.usbSilent = usbFallback_.update(now, in.mode == TransportMode::Auto, in.usbHost, onUsb, onUsb && link.linked,
                                       agentlinkble::connected());
    in.wifiOn = WiFi.getMode() != WIFI_MODE_NULL;
    // The Bluetooth switch (the panel's tile, SETTINGS.ble.enabled) is the radio's master switch in
    // this build: off, neither agentlink nor the page turner may have it.
    in.bluetoothOff = SETTINGS.ble.enabled == 0;
    if (in.bluetoothOff != bluetoothWasOff) {
      bluetoothWasOff = in.bluetoothOff;
      LOG_INF("ALINK", "bluetooth %s", in.bluetoothOff ? "off: no radio, USB only" : "on");
    }
    const bool turnerBusy = pageTurnerBusy();
    // A start still in flight asks again on each of its waits; an old request goes once it is done.
    if (!turnerBusy) turnerWants.store(false);
    in.pageTurner = turnerBusy || turnerWants.load();
    in.bleUp = agentlinkble::running();
    if (!in.bleUp) {
      // The heap is looked at only when BLE would be chosen, and then at most every BLE_RETRY_MS.
      in.heapFits = true;
      if (agentlink::pickTransport(in) == Transport::Ble) in.heapFits = bleStartable(now);
    }
  }

  void steer(const unsigned long now, const Transport want, const agentlink::TransportInputs& in) override {
    if (want != Transport::Ble) {
      stopBle(in.bluetoothOff          ? "bluetooth off"
              : in.wifiOn              ? "wifi"
              : in.pageTurner          ? "page turner"
              : want == Transport::Usb ? "usb"
                                       : "off");
    } else if (!agentlinkble::running()) {
      startBle(now);
    }
    if (agentlinkble::running()) agentlinkble::tick(now);
  }

  LinkStep linkStep(const Transport want, const bool hasLink) const override {
    if (!agentlinkble::running() || want != Transport::Ble) return LinkStep::Keep;
    if (hasLink && !agentlinkble::ready()) return LinkStep::Free;
    if (!hasLink && agentlinkble::ready()) return LinkStep::Alloc;
    return LinkStep::Keep;
  }
  const char* goneReason() const override { return "BLE central gone"; }

  agentlink::LinkPort& openPort() override {
    port_ = agentlinkble::BlePort{};
    return port_;
  }

  // After the link has read its input, so a welcome already queued counts.
  void afterLinkRead(const unsigned long now, const LinkView link) override {
    const bool held = agentlinkble::connected() && !agentlinkble::pairing().active;
    const bool linked = link.via == Transport::Ble && link.linked;
    if (bleUnanswered_.update(now, held, linked)) {
      LOG_INF("ALINK", "ble central sent no welcome: dropped");
      agentlinkble::dropCentral();
    }
  }

  void settle(const agentlink::StandbyInputs& in) override {
    if (!agentlinkble::running()) return;
    agentlink::StandbyInputs s = in;
    s.pairing = agentlinkble::pairing().active;
    agentlinkble::setStandby(agentlink::wantStandby(s));
  }
  void linkFreed() override { agentlinkble::setStandby(false); }
  void shutdown(const char* why) override { stopBle(why); }
  bool pairingActive() const override { return agentlinkble::pairing().active; }
  bool knowsPeer() const override { return agentlinkble::hasBond(); }
  const char* modeNote() const override { return usbFallback_.silentNow() ? " (usb silent)" : ""; }
  void describeRadio(char* out, const size_t cap) const override {
    snprintf(out, cap, "%s%s reconnects %u", agentlinkble::running() ? agentlinkble::name() : "off",
             agentlinkble::ready() ? " ready" : "", static_cast<unsigned>(agentlinkble::reconnects()));
  }

  void stopBle(const char* why) {
    if (!agentlinkble::running()) return;
    powerManager.setPowerSaving(false);  // as for the start: the stack changes state at full speed
    agentlinkble::end();
    bleOwned.store(false);
    const auto heap = HalMemory::getInternalHeap();
    LOG_INF("ALINK", "ble off (%s): heap free %zu", why, heap.freeBytes);
  }

  // The page turner asked for the radio (its start task, releaseRadio()); and whether agentlink
  // holds it. Sequentially consistent: either the start task sees bleOwned and waits, or the main
  // loop sees the page turner starting before it brings its own stack up.
  std::atomic<bool> turnerWants{false};
  std::atomic<bool> bleOwned{false};
  bool bluetoothWasOff = false;  // the switch at the last tick, for its log line

 private:
  static bool pageTurnerBusy() {
    const bleturner::Status st = bleturner::status();
    return st.running || st.starting || st.stopping;
  }

  static bool heapFitsRadio() {
    const auto heap = HalMemory::getInternalHeap();
    const bleturner::Profile& p = bleturner::activeProfile();
    return heap.freeBytes >= p.startFreeBytes && heap.largestBlockBytes >= p.minimumLargest;
  }

  void deferBle(const unsigned long now) {
    retryArmed_ = true;
    retryAt_ = now + BLE_RETRY_MS;
  }

  // Whether the radio may come up now: not inside the wait after a refusal, and room in the heap for
  // the stack plus what the reader needs beside it (the page turner's RadioPolicy profile).
  bool bleStartable(const unsigned long now) {
    if (retryArmed_ && static_cast<long>(now - retryAt_) < 0) return false;
    retryArmed_ = false;
    if (heapFitsRadio()) return true;
    const auto heap = HalMemory::getInternalHeap();
    LOG_INF("ALINK", "ble deferred: heap free %zu, largest %zu", heap.freeBytes, heap.largestBlockBytes);
    deferBle(now);
    return false;
  }

  void startBle(const unsigned long now) {
    // Claim first, then look again: a page turner start that passed releaseRadio() before the claim
    // is already "starting" here.
    bleOwned.store(true);
    if (turnerWants.load() || pageTurnerBusy()) {
      bleOwned.store(false);
      return;
    }
    powerManager.setPowerSaving(false);  // the radio needs a steady clock
    const auto before = HalMemory::getInternalHeap();
    if (!agentlinkble::begin()) {
      bleOwned.store(false);
      deferBle(now);
      LOG_ERR("ALINK", "ble start failed: heap free %zu, largest %zu", before.freeBytes, before.largestBlockBytes);
      return;
    }
    const auto after = HalMemory::getInternalHeap();
    LOG_INF("ALINK", "ble on as %s: heap free %zu -> %zu, largest %zu", agentlinkble::name(), before.freeBytes,
            after.freeBytes, after.largestBlockBytes);
  }

  agentlinkble::BlePort port_;
  agentlink::UsbFallback usbFallback_;
  agentlink::UnansweredCentral bleUnanswered_;
  unsigned long retryAt_ = 0;
  bool retryArmed_ = false;
};
#endif

agentlink::LinkConfig makeConfig() {
  agentlink::LinkConfig cfg = baseConfig();
#if defined(CROSSPOINT_AGENTLINK_OTA)
  // The version embedded in the running image, exactly: core compares it with an image's own to
  // tell an update from a rollback (agentlinkota, the app description).
  cfg.fw = esp_app_get_description()->version;
#endif
  // uid: the factory MAC (6 bytes) then two zero bytes; status shows it as hex. The same on USB and
  // BLE, so the daemon sees one device whichever transport it uses.
  uint8_t mac[6] = {};
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  memcpy(cfg.uid, mac, sizeof(mac));
  return cfg;
}

// In declaration order: the transports and the store exist before the core that holds them.
UsbTransport usbTransport;
#if defined(CROSSPOINT_AGENTLINK_BLE)
BleTransport bleTransport;
ITransport* const transports[] = {&usbTransport, &bleTransport};
#else
ITransport* const transports[] = {&usbTransport};
#endif
PrefsSettingsStore settingsStore(PREFS_NAMESPACE);
AgentLinkCore linkCore(transports, sizeof(transports) / sizeof(transports[0]), settingsStore, &makeConfig);
}  // namespace

AgentLinkCore& core() { return linkCore; }

void setupSerial() {
  logSerial.setRxBufferSize(RX_QUEUE_BYTES);
  linkCore.begin();
}

bool radioUp() {
#if defined(CROSSPOINT_AGENTLINK_BLE)
  return agentlinkble::running();
#else
  return false;
#endif
}

bool bleConnected() {
#if defined(CROSSPOINT_AGENTLINK_BLE)
  return agentlinkble::connected();
#else
  return false;
#endif
}

uint16_t bleInterval() {
#if defined(CROSSPOINT_AGENTLINK_BLE)
  return agentlinkble::interval();
#else
  return 0;
#endif
}

bool radioOff() {
#if defined(CROSSPOINT_AGENTLINK_BLE)
  return SETTINGS.ble.enabled == 0 && !linkCore.usbHost();
#else
  return false;
#endif
}

bool releaseRadio() {
#if defined(CROSSPOINT_AGENTLINK_BLE)
  bleTransport.turnerWants.store(true);
  return !bleTransport.bleOwned.load();
#else
  return true;
#endif
}

Pairing pairing() {
  Pairing p;
#if defined(CROSSPOINT_AGENTLINK_BLE)
  const agentlinkble::Pairing b = agentlinkble::pairing();
  p.active = b.active;
  p.passkey = b.passkey;
  p.seq = b.seq;
  p.ageMs = b.ageMs;
#endif
  p.host = linkCore.lastHost();
  return p;
}

void cancelPairing() {
#if defined(CROSSPOINT_AGENTLINK_BLE)
  agentlinkble::cancelPairing();
#endif
}

bool forgetPeer() {
#if defined(CROSSPOINT_AGENTLINK_BLE)
  return agentlinkble::forgetPeer();
#else
  return false;
#endif
}

bool openPairWindow(const char* why) {
#if defined(CROSSPOINT_AGENTLINK_BLE)
  agentlinkble::openPairWindow(why);
  return true;
#else
  (void)why;
  return false;
#endif
}

void yieldRadio() {
#if defined(CROSSPOINT_AGENTLINK_BLE)
  bleTransport.turnerWants.store(true);  // kept until the page turner's start is done (tick)
  linkCore.dropLink(Transport::Ble, "page turner");
  bleTransport.stopBle("page turner");
#endif
}

void holdPairWindow() {
#if defined(CROSSPOINT_AGENTLINK_BLE)
  agentlinkble::holdPairWindow("Agents screen waits for the PC");
#endif
}

void bluetoothSwitched(const bool on) {
#if defined(CROSSPOINT_AGENTLINK_BLE)
  // Turning it on is the user asking for the link: a PC that lost its bond may pair again.
  if (on) agentlinkble::openPairWindow("bluetooth on");
#else
  (void)on;
#endif
}

void migrateBluetooth() {
#if defined(CROSSPOINT_AGENTLINK_BLE)
  Preferences prefs;
  if (!prefs.begin(PREFS_NAMESPACE, /*readOnly=*/false)) return;
  if (!prefs.getBool(PREFS_BT_MIGRATED, false)) {
    // Before the switch covered agentlink, its 0 (the page turner's default) left the link on; once.
    if (SETTINGS.ble.enabled == 0) {
      SETTINGS.ble.enabled = 1;
      SETTINGS.saveToFile();
      LOG_INF("ALINK", "bluetooth switch on (once, for the agentlink BLE link)");
    }
    prefs.putBool(PREFS_BT_MIGRATED, true);
  }
  prefs.end();
  bleTransport.bluetoothWasOff = SETTINGS.ble.enabled == 0;
  if (bleTransport.bluetoothWasOff) LOG_INF("ALINK", "bluetooth off (saved): no radio, USB only");
#endif
}

}  // namespace agentlinksvc
#endif

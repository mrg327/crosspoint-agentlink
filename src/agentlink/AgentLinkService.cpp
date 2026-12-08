#if defined(CROSSPOINT_AGENTLINK)
#include "AgentLinkService.h"

#include <AgentLink/UsbPort.h>
#include <Arduino.h>
#include <BoardConfig.h>
#include <HalMemory.h>
#include <Logging.h>
#include <Memory.h>
#include <Preferences.h>
#include <esp_app_desc.h>
#include <esp_mac.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <memory>

#if defined(CROSSPOINT_AGENTLINK_BLE)
#include <BlePageTurner.h>
#include <HalPowerManager.h>
#include <WiFi.h>

#include "../../lib/BlePageTurner/src/RadioPolicy.h"
#include "AgentLinkBle.h"
#include "CrossPointSettings.h"
#endif
#if defined(CROSSPOINT_AGENTLINK_OTA)
#include "AgentLinkOta.h"
#endif

#ifndef CROSSPOINT_AGENTLINK_TRANSPORT
#define CROSSPOINT_AGENTLINK_TRANSPORT 0  // agentlink::TransportMode::Auto
#endif

namespace agentlinksvc {

using agentlink::Transport;
using agentlink::TransportMode;

namespace {
// The USB RX queue must hold the largest frame (4115 bytes encoded) plus what follows it while the
// main loop is busy; bytes past it are lost and the link resyncs.
constexpr size_t RX_QUEUE_BYTES = 6144;
constexpr unsigned long ALLOC_RETRY_MS = 10000;
// A host that stops sending SOF for this long is gone; shorter gaps are the SOF watchdog flapping.
constexpr unsigned long HOST_GONE_MS = 2000;
#if defined(CROSSPOINT_AGENTLINK_BLE)
constexpr bool BLE_COMPILED = true;
// A refused or failed radio start waits this long before the next try.
constexpr unsigned long BLE_RETRY_MS = 10000;
#else
constexpr bool BLE_COMPILED = false;
#endif

// One link on one transport. Both ports are a pointer or two, so the bundle holds both and the
// link uses the one it was made for.
struct Bundle {
  agentlink::UsbPort usb;
#if defined(CROSSPOINT_AGENTLINK_BLE)
  agentlinkble::BlePort ble;
#endif
  Transport via;
  agentlink::Link link;
  Bundle(HWCDC& serial, const Transport t, const agentlink::LinkConfig& cfg)
      : usb(serial), via(t), link(portFor(t), cfg) {}

 private:
  // The ports are members declared before `link`, so they exist when the link takes one.
  agentlink::LinkPort& portFor(const Transport t) {
#if defined(CROSSPOINT_AGENTLINK_BLE)
    if (t == Transport::Ble) return ble;
#endif
    (void)t;
    return usb;
  }
};

std::unique_ptr<Bundle> bundle;
std::atomic<uint8_t> waiting{0};
unsigned long lastAllocFail = 0;
bool allocFailed = false;
bool stopped = false;
bool sleeping = false;
bool usbHost = false;  // hostPresent() at the last tick
bool typing = false;   // setTyping()
TransportMode currentMode = static_cast<TransportMode>(CROSSPOINT_AGENTLINK_TRANSPORT);
Transport chosen = Transport::None;
#if defined(CROSSPOINT_AGENTLINK_BLE)
agentlink::UsbFallback usbFallback;
#endif
// A mode set with CMD:ALINK that differs from the build default is kept in NVS across reboots; one
// equal to it removes the key.
constexpr const char* PREFS_NAMESPACE = "alink";
constexpr const char* PREFS_MODE = "mode";
// Set once the Bluetooth switch was turned on for the update that made it the master switch
// (migrateBluetooth): a later choice of off is the user's and sticks.
constexpr const char* PREFS_BT_MIGRATED = "btmaster";
char lastHost[33] = {};

#if defined(CROSSPOINT_AGENTLINK_BLE)
// The page turner asked for the radio (its start task, releaseRadio()); and whether agentlink holds
// it. Sequentially consistent: either the start task sees bleOwned and waits, or the main loop sees
// the page turner starting before it brings its own stack up.
std::atomic<bool> turnerWants{false};
std::atomic<bool> bleOwned{false};
unsigned long bleRetryAt = 0;
bool bleRetryArmed = false;
bool bluetoothWasOff = false;  // the switch at the last tick, for its log line

bool pageTurnerBusy() {
  const bleturner::Status st = bleturner::status();
  return st.running || st.starting || st.stopping;
}

bool heapFitsRadio() {
  const auto heap = HalMemory::getInternalHeap();
  const bleturner::Profile& p = bleturner::activeProfile();
  return heap.freeBytes >= p.startFreeBytes && heap.largestBlockBytes >= p.minimumLargest;
}

void stopBle(const char* why) {
  if (!agentlinkble::running()) return;
  powerManager.setPowerSaving(false);  // as for the start: the stack changes state at full speed
  agentlinkble::end();
  bleOwned.store(false);
  const auto heap = HalMemory::getInternalHeap();
  LOG_INF("ALINK", "ble off (%s): heap free %zu", why, heap.freeBytes);
}

void deferBle(const unsigned long now) {
  bleRetryArmed = true;
  bleRetryAt = now + BLE_RETRY_MS;
}

// Whether the radio may come up now: not inside the wait after a refusal, and room in the heap for
// the stack plus what the reader needs beside it (the page turner's RadioPolicy profile).
bool bleStartable(const unsigned long now) {
  if (bleRetryArmed && static_cast<long>(now - bleRetryAt) < 0) return false;
  bleRetryArmed = false;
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
#endif

// Whether a USB host is there to talk to. The C3 boards have a USB detect line. S3 boards may
// not (the X4 Pro infers USB from the charger, which reads "unplugged" once the battery is full),
// so they use the USB Serial/JTAG SOF watchdog instead: it also reads false while USB Drive has
// the PHY. It flaps for a few ms on a healthy link, so only a long silence counts as gone.
bool hostPresent(const bool usbPower) {
#if CONFIG_IDF_TARGET_ESP32S3
  (void)usbPower;
  static unsigned long lastSeen = 0;
  static bool seen = false;
  if (HWCDC::isPlugged()) {
    lastSeen = millis();
    seen = true;
  }
  return seen && millis() - lastSeen < HOST_GONE_MS;
#else
  return usbPower;
#endif
}

void freeLink(const char* why) {
  if (!bundle) return;
  const Transport via = bundle->via;
  bundle.reset();
  waiting.store(0);
#if defined(CROSSPOINT_AGENTLINK_OTA)
  agentlinkota::engine().fwLinked(false, millis());  // a transfer waits 30 s for the next link
#endif
  LOG_INF("ALINK", "%s: link freed", why);
  LOG_INF("ALINK", "link down transport %s (%s)", agentlink::transportName(via), why);
}

agentlink::LinkConfig makeConfig() {
  agentlink::LinkConfig cfg;
  cfg.board = BoardConfig::ACTIVE.name;
#if defined(CROSSPOINT_AGENTLINK_OTA)
  // The version embedded in the running image, exactly: core compares it with an image's own to
  // tell an update from a rollback (agentlinkota, the app description).
  cfg.fw = esp_app_get_description()->version;
#else
  cfg.fw = CROSSPOINT_VERSION;
#endif
  // uid: the factory MAC (6 bytes) then two zero bytes; status shows it as hex. The same on USB and
  // BLE, so the daemon sees one device whichever transport it uses.
  uint8_t mac[6] = {};
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  memcpy(cfg.uid, mac, sizeof(mac));
  cfg.dispW = BoardConfig::ACTIVE.displayWidth;
  cfg.dispH = BoardConfig::ACTIVE.displayHeight;
  cfg.nbtn = 7;
  cfg.touch = BoardConfig::hasTouch();
  cfg.keys = cfg.touch;  // the tap keyboard needs the touch screen
  cfg.battery = true;
#if defined(CROSSPOINT_AGENTLINK_OTA)
  cfg.ota = true;
  cfg.fwMinor = 21;  // whole images and detools patches (ext/fw.cddl as of proto 0.21)
#endif
#if defined(CROSSPOINT_AGENTLINK_DRAINLOG)
  cfg.power = true;  // the drain log's spans (DrainLog.h)
#endif
  return cfg;
}

void allocLink(const Transport via) {
  if (allocFailed && millis() - lastAllocFail < ALLOC_RETRY_MS) return;
  bundle = makeUniqueNoThrow<Bundle>(logSerial, via, makeConfig());
  if (!bundle) {
    LOG_ERR("ALINK", "OOM: link (%u bytes)", static_cast<unsigned>(sizeof(Bundle)));
    allocFailed = true;
    lastAllocFail = millis();
    return;
  }
  allocFailed = false;
#if defined(CROSSPOINT_AGENTLINK_OTA)
  bundle->link.setFwHandler(&agentlinkota::engine());
#endif
  const auto heap = HalMemory::getInternalHeap();
  if (via == Transport::Usb) {
    LOG_INF("ALINK", "USB up: link %u bytes, heap free %zu, largest %zu", static_cast<unsigned>(sizeof(Bundle)),
            heap.freeBytes, heap.largestBlockBytes);
  }
  LOG_INF("ALINK", "link up transport %s: link %u bytes, heap free %zu, largest %zu", agentlink::transportName(via),
          static_cast<unsigned>(sizeof(Bundle)), heap.freeBytes, heap.largestBlockBytes);
}

const char* modeName(const TransportMode m) {
  return m == TransportMode::Usb ? "usb" : m == TransportMode::Ble ? "ble" : "auto";
}

void loadMode() {
  Preferences prefs;
  if (!prefs.begin(PREFS_NAMESPACE, /*readOnly=*/true)) return;  // never saved: no namespace yet
  const uint8_t v = prefs.getUChar(PREFS_MODE, 0xFF);
  prefs.end();
  if (v > static_cast<uint8_t>(TransportMode::Ble)) return;
  currentMode = static_cast<TransportMode>(v);
  LOG_INF("ALINK", "transport mode %s (saved)", modeName(currentMode));
}

void saveMode(const TransportMode m) {
  Preferences prefs;
  if (!prefs.begin(PREFS_NAMESPACE, /*readOnly=*/false)) return;
  if (m == static_cast<TransportMode>(CROSSPOINT_AGENTLINK_TRANSPORT)) {
    prefs.remove(PREFS_MODE);
  } else {
    prefs.putUChar(PREFS_MODE, static_cast<uint8_t>(m));
  }
  prefs.end();
}
}  // namespace

void setupSerial() {
  logSerial.setRxBufferSize(RX_QUEUE_BYTES);
  loadMode();
}

bool tick(const bool usbPower, const agentlink::Link::LineFn lineFn, void* lineCtx) {
  const unsigned long now = millis();
  agentlink::TransportInputs in;
  in.mode = currentMode;
  in.stopped = stopped;
  in.usbHost = hostPresent(usbPower);
  usbHost = in.usbHost;
  in.bleCompiled = BLE_COMPILED;
  in.sleeping = sleeping;
#if defined(CROSSPOINT_AGENTLINK_BLE)
  // Auto with a USB host that does not answer: BLE after a while (agentlink::UsbFallback).
  const bool onUsb = bundle && bundle->via == Transport::Usb;
  in.usbSilent =
      usbFallback.update(now, currentMode == TransportMode::Auto, in.usbHost, onUsb,
                         onUsb && bundle->link.state() == agentlink::LinkState::Linked, agentlinkble::connected());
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
#endif
  const Transport want = agentlink::pickTransport(in);
  if (want != chosen) {
    LOG_INF("ALINK", "transport %s -> %s (mode %s, usb host %d%s)", agentlink::transportName(chosen),
            agentlink::transportName(want), modeName(currentMode), in.usbHost ? 1 : 0,
            in.usbHost && in.usbSilent ? ", no welcome on usb" : "");
    chosen = want;
    allocFailed = false;
  }

  // One link at a time: drop the one on the wrong transport before anything else.
  if (bundle && bundle->via != want) {
    freeLink(bundle->via == Transport::Usb && !in.usbHost ? "USB gone"
             : in.usbSilent                               ? "no welcome on USB"
                                                          : "transport change");
  }

#if defined(CROSSPOINT_AGENTLINK_BLE)
  if (want != Transport::Ble) {
    stopBle(in.bluetoothOff          ? "bluetooth off"
            : in.wifiOn              ? "wifi"
            : in.pageTurner          ? "page turner"
            : want == Transport::Usb ? "usb"
                                     : "off");
  } else if (!agentlinkble::running()) {
    startBle(now);
  }
  if (agentlinkble::running()) {
    agentlinkble::tick(now);
    if (want == Transport::Ble) {
      if (bundle && !agentlinkble::ready()) freeLink("BLE central gone");
      if (!bundle && agentlinkble::ready()) allocLink(Transport::Ble);
    }
  }
#else
  (void)now;
#endif

  if (want == Transport::Usb && !bundle) allocLink(Transport::Usb);
#if defined(CROSSPOINT_AGENTLINK_OTA)
  static bool otaBooted = false;
  if (!otaBooted) {
    otaBooted = true;
    agentlinkota::begin();
  }
#endif
  if (!bundle) {
#if defined(CROSSPOINT_AGENTLINK_OTA)
    agentlinkota::tick();  // timeouts and the rollback guard run without a link too
#endif
    return false;
  }

  if (bundle->via == Transport::Usb) bundle->link.setLineHandler(lineFn, lineCtx);
  bundle->link.tick(millis());
#if defined(CROSSPOINT_AGENTLINK_OTA)
  agentlinkota::tick();
#endif
  const size_t n = bundle->link.model().waitingCount();
  waiting.store(static_cast<uint8_t>(n > 255 ? 255 : n));
  if (bundle->link.hostName()[0]) snprintf(lastHost, sizeof(lastHost), "%s", bundle->link.hostName());
  // USB: the link owns serial input. BLE: the main loop keeps reading CMD: lines itself.
  return bundle->via == Transport::Usb;
}

void stop() {
  stopped = true;
  freeLink("USB Drive");
#if defined(CROSSPOINT_AGENTLINK_BLE)
  stopBle("USB Drive");
#endif
}

void beforeSleep() {
#if defined(CROSSPOINT_AGENTLINK_OTA)
  agentlinkota::beforeSleep();
#endif
  sleeping = true;
  freeLink("sleep");
#if defined(CROSSPOINT_AGENTLINK_BLE)
  stopBle("sleep");
#endif
}

agentlink::Link* link() { return bundle ? &bundle->link : nullptr; }

bool usbDriveActive() { return stopped; }

Transport transport() { return bundle ? bundle->via : Transport::None; }

uint8_t waitingCount() { return waiting.load(); }

void setMode(const TransportMode m) {
  if (m == currentMode) return;
  currentMode = m;
  saveMode(m);
  LOG_INF("ALINK", "transport mode %s", modeName(m));
}

TransportMode mode() { return currentMode; }

void describe(char* out, const size_t cap) {
  const agentlink::Link* l = link();
#if defined(CROSSPOINT_AGENTLINK_BLE)
  snprintf(out, cap, "mode %s%s transport %s linked %d ble %s%s reconnects %u host %s", modeName(currentMode),
           usbFallback.silentNow() ? " (usb silent)" : "", agentlink::transportName(transport()),
           l && l->state() == agentlink::LinkState::Linked ? 1 : 0,
           agentlinkble::running() ? agentlinkble::name() : "off", agentlinkble::ready() ? " ready" : "",
           static_cast<unsigned>(agentlinkble::reconnects()), lastHost[0] ? lastHost : "-");
#else
  snprintf(out, cap, "mode %s transport %s linked %d ble none host %s", modeName(currentMode),
           agentlink::transportName(transport()), l && l->state() == agentlink::LinkState::Linked ? 1 : 0,
           lastHost[0] ? lastHost : "-");
#endif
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

bool usbHostPresent() { return usbHost; }

bool busy() {
#if defined(CROSSPOINT_AGENTLINK_OTA)
  if (agentlinkota::engine().active()) return true;
#endif
  return typing;
}

bool holdsCpu() {
  // A host on the port: HWCDC's SOF watchdog flaps at 80 MHz (the screenshot hook), and the cable
  // pays for the clock.
  return typing || usbHost || pairing().active;
}

void setTyping(const bool on) { typing = on; }

bool releaseRadio() {
#if defined(CROSSPOINT_AGENTLINK_BLE)
  turnerWants.store(true);
  return !bleOwned.load();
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
  p.host = lastHost;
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
  turnerWants.store(true);  // kept until the page turner's start is done (tick)
  if (bundle && bundle->via == Transport::Ble) freeLink("page turner");
  stopBle("page turner");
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
  bluetoothWasOff = SETTINGS.ble.enabled == 0;
  if (bluetoothWasOff) LOG_INF("ALINK", "bluetooth off (saved): no radio, USB only");
#endif
}

}  // namespace agentlinksvc
#endif

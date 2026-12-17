#if defined(CROSSPOINT_AGENTLINK)
#include "AgentLinkService.h"

#include <AgentLink/Frame.h>
#include <AgentLink/LinkPower.h>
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
#include "AgentDay.h"
#include "AgentGlow.h"

#ifndef CROSSPOINT_AGENTLINK_TRANSPORT
#define CROSSPOINT_AGENTLINK_TRANSPORT 0  // agentlink::TransportMode::Auto
#endif

namespace agentlinksvc {

using agentlink::Transport;
using agentlink::TransportMode;

namespace {
// The USB RX queue must hold the largest frame (MAX_CHUNK and its two 0x00) plus what follows it while
// the main loop is busy; bytes past it are lost and the link resyncs. 6 KB for a 4 KB max_msg.
constexpr size_t RX_QUEUE_BYTES = agentlink::MAX_PAYLOAD > 4096 ? agentlink::MAX_CHUNK + 2 + 2048 : 6144;
constexpr unsigned long ALLOC_RETRY_MS = 10000;
// A host that stops sending SOF for this long is gone; shorter gaps are the SOF watchdog flapping.
constexpr unsigned long HOST_GONE_MS = 2000;
// CMD:ALINK DUMP's graph line: 64 nodes of up to 4 digits and a comma.
constexpr size_t GRAPH_DUMP_CHARS = agentlink::GRAPH_MAX_NODES * 5 + 1;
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
bool usbHost = false;    // hostPresent() at the last tick
bool typing = false;     // setTyping()
uint32_t lastInput = 0;  // noteInput(); reset when a link comes up
TransportMode currentMode = static_cast<TransportMode>(CROSSPOINT_AGENTLINK_TRANSPORT);
Transport chosen = Transport::None;
#if defined(CROSSPOINT_AGENTLINK_BLE)
agentlink::UsbFallback usbFallback;
agentlink::UnansweredCentral bleUnanswered;
#endif
// A mode set with CMD:ALINK that differs from the build default is kept in NVS across reboots; one
// equal to it removes the key.
constexpr const char* PREFS_NAMESPACE = "alink";
constexpr const char* PREFS_MODE = "mode";
// Set once the Bluetooth switch was turned on for the update that made it the master switch
// (migrateBluetooth): a later choice of off is the user's and sticks.
constexpr const char* PREFS_BT_MIGRATED = "btmaster";
// Folio's settings (pipsOn(), glowMode(), deskOn()).
constexpr const char* PREFS_PIPS = "pips";
constexpr const char* PREFS_GLOW = "glow";
constexpr const char* PREFS_DESK = "desk";
constexpr const char* PREFS_FUN = "fun";
constexpr const char* PREFS_HOME = "home";
constexpr uint8_t GLOW_MAX = 2;  // agentui::GLOW_ALL
constexpr uint8_t FUN_MAX = 2;   // Blot and the Colophon
bool pipsSetting = true;
uint8_t glowSetting = 1;  // agentui::GLOW_REQUESTS
uint8_t funSetting = FUN_MAX;
bool homeSetting = true;
bool deskSetting = false;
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
#if defined(CROSSPOINT_AGENTLINK_BLE)
  agentlinkble::setStandby(false);
#endif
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
  // Folio's data (docs/agentlink/overhaul/PLAN.md §9.4): plan usage and the agent graph.
  cfg.graph = true;
  cfg.usage = true;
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
  lastInput = millis();  // a new link starts active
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

void loadSettings() {
  Preferences prefs;
  if (!prefs.begin(PREFS_NAMESPACE, /*readOnly=*/true)) return;  // never saved: the defaults
  pipsSetting = prefs.getUChar(PREFS_PIPS, 1) != 0;
  const uint8_t g = prefs.getUChar(PREFS_GLOW, 1);
  glowSetting = g > GLOW_MAX ? 1 : g;
  deskSetting = prefs.getUChar(PREFS_DESK, 0) != 0;
  const uint8_t f = prefs.getUChar(PREFS_FUN, FUN_MAX);
  funSetting = f > FUN_MAX ? FUN_MAX : f;
  homeSetting = prefs.getUChar(PREFS_HOME, 1) != 0;
  prefs.end();
}

void saveSetting(const char* key, const uint8_t v) {
  Preferences prefs;
  if (!prefs.begin(PREFS_NAMESPACE, /*readOnly=*/false)) return;
  prefs.putUChar(key, v);
  prefs.end();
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
  loadSettings();
  agentday::begin();
}

#if defined(CROSSPOINT_AGENTLINK_BLE)
// After the link has read its input, so a welcome already queued counts.
void dropUnansweredCentral(const uint32_t now) {
  const bool held = agentlinkble::connected() && !agentlinkble::pairing().active;
  const bool linked = bundle && bundle->via == Transport::Ble && bundle->link.state() == agentlink::LinkState::Linked;
  if (bleUnanswered.update(now, held, linked)) {
    LOG_INF("ALINK", "ble central sent no welcome: dropped");
    agentlinkble::dropCentral();
  }
}
#endif

bool tick(const bool usbPower, const agentlink::Link::LineFn lineFn, void* lineCtx) {
  // The frontlight's pulses step here, whatever screen is in front, link or not.
  agentglow::tick();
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
#if defined(CROSSPOINT_AGENTLINK_BLE)
    dropUnansweredCentral(now);
#endif
#if defined(CROSSPOINT_AGENTLINK_OTA)
    agentlinkota::tick();  // timeouts and the rollback guard run without a link too
#endif
    return false;
  }

  if (bundle->via == Transport::Usb) bundle->link.setLineHandler(lineFn, lineCtx);
  bundle->link.tick(millis());
#if defined(CROSSPOINT_AGENTLINK_BLE)
  dropUnansweredCentral(now);
#endif
  agentday::tick(bundle->link);
#if defined(CROSSPOINT_AGENTLINK_OTA)
  agentlinkota::tick();
#endif
  const size_t n = bundle->link.model().waitingCount();
  waiting.store(static_cast<uint8_t>(n > 255 ? 255 : n));
#if defined(CROSSPOINT_AGENTLINK_BLE)
  if (bundle->via == Transport::Ble && agentlinkble::running()) {
    bool updating = false;
#if defined(CROSSPOINT_AGENTLINK_OTA)
    updating = agentlinkota::engine().active();
#endif
    agentlinkble::setStandby(
        agentlink::wantStandby({static_cast<uint32_t>(now - lastInput), typing, n > 0, updating, pairing().active}));
  }
#endif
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
  agentglow::cancel();
  agentday::beforeSleep(bundle ? &bundle->link : nullptr);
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
  snprintf(out, cap,
           "mode %s%s transport %s linked %d ble %s%s reconnects %u host %s pips %d glow %u desk %d fun %u home %d",
           modeName(currentMode), usbFallback.silentNow() ? " (usb silent)" : "", agentlink::transportName(transport()),
           l && l->state() == agentlink::LinkState::Linked ? 1 : 0,
           agentlinkble::running() ? agentlinkble::name() : "off", agentlinkble::ready() ? " ready" : "",
           static_cast<unsigned>(agentlinkble::reconnects()), lastHost[0] ? lastHost : "-", pipsSetting ? 1 : 0,
           static_cast<unsigned>(glowSetting), deskSetting ? 1 : 0, static_cast<unsigned>(funSetting),
           homeSetting ? 1 : 0);
#else
  snprintf(out, cap, "mode %s transport %s linked %d ble none host %s pips %d glow %u desk %d fun %u home %d",
           modeName(currentMode), agentlink::transportName(transport()),
           l && l->state() == agentlink::LinkState::Linked ? 1 : 0, lastHost[0] ? lastHost : "-", pipsSetting ? 1 : 0,
           static_cast<unsigned>(glowSetting), deskSetting ? 1 : 0, static_cast<unsigned>(funSetting),
           homeSetting ? 1 : 0);
#endif
}

namespace {
// One line per session for CMD:ALINK DUMP; names as the model keeps them (cut, never quoted). The
// user's and the agent's own words (qd, note) show as their length only, as core's trace shows them
// <private>: a serial log is easy to paste somewhere.
void dumpSession(const agentlink::Session& s) {
  const auto& t = s.turn;
  logSerial.printf(
      "ALINK dump s sid=%u st=%u ag=%u repo=%s br=%s mdl=%s pm=%u ctx=%u pr=%u prs=%u snz=%u ntf=%d n=%u ok=%u "
      "rp=%u eta=%u exit=%d qd=%u turn=%02x fc=%u la=%u lr=%u tp=%d dur=%u lm=%u\n",
      static_cast<unsigned>(s.sid), s.state, s.agent, s.repo, s.br, s.mdl, s.pm, s.ctx, static_cast<unsigned>(s.pr),
      s.prs, static_cast<unsigned>(s.snz), s.ntf ? 1 : 0, s.n, static_cast<unsigned>(s.ok), s.rpCount,
      static_cast<unsigned>(s.eta), s.exit, static_cast<unsigned>(strlen(s.qd)), t.has, t.fc,
      static_cast<unsigned>(t.la), static_cast<unsigned>(t.lr), t.tp ? 1 : 0, static_cast<unsigned>(t.dur),
      static_cast<unsigned>(s.lm));
}

void dump(const agentlink::Link& l) {
  const agentlink::Model& m = l.model();
  logSerial.printf(
      "ALINK dump link linked=%d proto=0.%u replies=%d tz=%d alert=%u quiet=%u buzz=%u privacy=%u sessions=%u "
      "requests=%u v=%u uv=%u gv=%u\n",
      l.state() == agentlink::LinkState::Linked ? 1 : 0, static_cast<unsigned>(l.peerMinor()),
      l.repliesOffered() ? 1 : 0, l.tzOffsetMin(), l.alertMode(), static_cast<unsigned>(l.quietUntil()), l.doneBuzz(),
      l.privacy(), static_cast<unsigned>(m.sessionCount()), static_cast<unsigned>(m.attentionCount()),
      static_cast<unsigned>(l.version()), static_cast<unsigned>(l.usageVersion()),
      static_cast<unsigned>(l.graphVersion()));
  for (size_t i = 0; i < m.sessionCount(); ++i) dumpSession(m.session(i));
  for (size_t i = 0; i < m.attentionCount(); ++i) {
    const agentlink::Attention& a = m.attention(i);
    logSerial.printf("ALINK dump r rid=%u sid=%u kind=%u rv=%u rl=%u la=%u lr=%u len=%u note=%u\n",
                     static_cast<unsigned>(a.rid), static_cast<unsigned>(a.sid), a.kind, a.rv,
                     static_cast<unsigned>(a.rl), static_cast<unsigned>(a.addN), static_cast<unsigned>(a.delN),
                     static_cast<unsigned>(a.textLen), static_cast<unsigned>(strlen(a.note)));
  }
  const agentlink::Usage& u = l.usage();
  logSerial.printf("ALINK dump usage at=%u age=%us has=%02x h5=%u h5r=%u h5o=%u wk=%u wkr=%u wko=%u\n",
                   static_cast<unsigned>(u.at), static_cast<unsigned>(u.at ? (millis() - u.rxMs) / 1000 : 0), u.has,
                   u.h5, static_cast<unsigned>(u.h5r), static_cast<unsigned>(u.h5o), u.wk, static_cast<unsigned>(u.wkr),
                   static_cast<unsigned>(u.wko));
  const agentlink::Graph& g = l.graph();
  char nodes[GRAPH_DUMP_CHARS] = {};
  size_t at = 0;
  for (uint8_t i = 0; i < g.count && at + 6 < sizeof(nodes); ++i) {
    at += static_cast<size_t>(snprintf(nodes + at, sizeof(nodes) - at, i ? ",%u" : "%u", g.nodes[i]));
  }
  logSerial.printf("ALINK dump graph sid=%u gen=%u drop=%u n=%u lanes=%u nodes=%s\n", static_cast<unsigned>(g.sid),
                   static_cast<unsigned>(g.gen), static_cast<unsigned>(g.drop), g.count, g.lanes, at ? nodes : "-");
}
}  // namespace

bool command(const char* verbAndArgs) {
  // PIPS 0|1, GLOW 0|1|2, DESK 0|1, FUN 0|1|2, HOME 0|1: Folio's settings; the status line that follows shows
  // them.
  unsigned v = 0;
  char extra = 0;
  if (sscanf(verbAndArgs, "PIPS %u%c", &v, &extra) == 1 && v <= 1) {
    setPips(v != 0);
    return true;
  }
  if (sscanf(verbAndArgs, "GLOW %u%c", &v, &extra) == 1 && v <= GLOW_MAX) {
    setGlow(static_cast<uint8_t>(v));
    return true;
  }
  if (sscanf(verbAndArgs, "DESK %u%c", &v, &extra) == 1 && v <= 1) {
    setDesk(v != 0);
    return true;
  }
  if (sscanf(verbAndArgs, "FUN %u%c", &v, &extra) == 1 && v <= FUN_MAX) {
    setFun(static_cast<uint8_t>(v));
    return true;
  }
  if (sscanf(verbAndArgs, "HOME %u%c", &v, &extra) == 1 && v <= 1) {
    setHome(v != 0);
    return true;
  }
  if (strcmp(verbAndArgs, "DAY") == 0) {
    agentday::dump();
    return true;
  }
  // AGE <n>: Blot's age in days, for the hardware test of his three bodies.
  if (sscanf(verbAndArgs, "AGE %u%c", &v, &extra) == 1 && v <= UINT16_MAX) {
    agentday::setPetAge(static_cast<uint16_t>(v));
    return true;
  }
  if (strcmp(verbAndArgs, "DUMP") == 0) {
    const agentlink::Link* l = link();
    if (!l) {
      logSerial.print("ALINK dump no link\n");
      return false;
    }
    dump(*l);
    return true;
  }
  return false;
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

bool pipsOn() { return pipsSetting; }

void setPips(const bool on) {
  if (on == pipsSetting) return;
  pipsSetting = on;
  saveSetting(PREFS_PIPS, on ? 1 : 0);
  LOG_INF("ALINK", "pips %d", on ? 1 : 0);
}

uint8_t glowMode() { return glowSetting; }

void setGlow(const uint8_t mode) {
  const uint8_t m = mode > GLOW_MAX ? GLOW_MAX : mode;
  if (m == glowSetting) return;
  glowSetting = m;
  saveSetting(PREFS_GLOW, m);
  LOG_INF("ALINK", "glow %u", static_cast<unsigned>(m));
}

bool deskOn() { return deskSetting; }

void setDesk(const bool on) {
  if (on == deskSetting) return;
  deskSetting = on;
  saveSetting(PREFS_DESK, on ? 1 : 0);
  LOG_INF("ALINK", "desk %d", on ? 1 : 0);
}

uint8_t funMode() { return funSetting; }

void setFun(const uint8_t mode) {
  const uint8_t m = mode > FUN_MAX ? FUN_MAX : mode;
  if (m == funSetting) return;
  funSetting = m;
  saveSetting(PREFS_FUN, m);
  LOG_INF("ALINK", "fun %u", static_cast<unsigned>(m));
}

bool homeOn() { return homeSetting; }

void setHome(const bool on) {
  if (on == homeSetting) return;
  homeSetting = on;
  saveSetting(PREFS_HOME, on ? 1 : 0);
  LOG_INF("ALINK", "home %d", on ? 1 : 0);
}

bool radioOff() {
#if defined(CROSSPOINT_AGENTLINK_BLE)
  return SETTINGS.ble.enabled == 0 && !usbHost;
#else
  return false;
#endif
}

bool knowsPc() {
  if (lastHost[0]) return true;
#if defined(CROSSPOINT_AGENTLINK_BLE)
  return agentlinkble::hasBond();
#else
  return false;
#endif
}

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

void noteInput(const uint32_t nowMs) { lastInput = nowMs; }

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

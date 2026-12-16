#if defined(CROSSPOINT_AGENTLINK)
#include "AgentLinkCore.h"

#include <Arduino.h>
#include <BoardConfig.h>
#include <HalMemory.h>
#include <Logging.h>
#include <Memory.h>
#include <Preferences.h>

#include <cstdio>
#include <cstring>

#include "AgentDay.h"
#include "AgentGlow.h"
#include "AgentLinkService.h"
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
constexpr unsigned long ALLOC_RETRY_MS = 10000;
// CMD:ALINK DUMP's graph line: 64 nodes of up to 4 digits and a comma.
constexpr size_t GRAPH_DUMP_CHARS = agentlink::GRAPH_MAX_NODES * 5 + 1;
constexpr TransportMode BUILD_MODE = static_cast<TransportMode>(CROSSPOINT_AGENTLINK_TRANSPORT);

// A mode set with CMD:ALINK that differs from the build default is kept across reboots; one equal
// to it removes the key.
constexpr const char* PREFS_MODE = "mode";
// Folio's settings (pipsOn(), glowMode(), deskOn()).
constexpr const char* PREFS_PIPS = "pips";
constexpr const char* PREFS_GLOW = "glow";
constexpr const char* PREFS_DESK = "desk";
constexpr const char* PREFS_FUN = "fun";
constexpr const char* PREFS_HOME = "home";
constexpr uint8_t GLOW_MAX = 2;  // agentui::GLOW_ALL
constexpr uint8_t FUN_MAX = 2;   // Blot and the Colophon

const char* modeName(const TransportMode m) {
  return m == TransportMode::Usb ? "usb" : m == TransportMode::Ble ? "ble" : "auto";
}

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

AgentLinkCore::AgentLinkCore(ITransport* const* transports, const size_t count, ISettingsStore& store,
                             const ConfigFn config)
    : transports_(transports),
      count_(count > MAX_TRANSPORTS ? MAX_TRANSPORTS : count),
      store_(store),
      config_(config),
      mode_(BUILD_MODE) {
  for (size_t i = 0; i < count_; ++i) {
    if (transports_[i]->kind() == Transport::Ble) hasBle_ = true;
  }
}

void AgentLinkCore::begin() {
  const uint8_t m = store_.getU8(PREFS_MODE, 0xFF);
  if (m <= static_cast<uint8_t>(TransportMode::Ble)) {
    mode_ = static_cast<TransportMode>(m);
    LOG_INF("ALINK", "transport mode %s (saved)", modeName(mode_));
  }
  pips_ = store_.getU8(PREFS_PIPS, 1) != 0;
  const uint8_t g = store_.getU8(PREFS_GLOW, 1);
  glow_ = g > GLOW_MAX ? 1 : g;
  desk_ = store_.getU8(PREFS_DESK, 0) != 0;
  const uint8_t f = store_.getU8(PREFS_FUN, FUN_MAX);
  fun_ = f > FUN_MAX ? FUN_MAX : f;
  home_ = store_.getU8(PREFS_HOME, 1) != 0;
  agentday::begin();
}

Transport AgentLinkCore::transport() const { return link_ ? via_->kind() : Transport::None; }

LinkView AgentLinkCore::view() const {
  LinkView v;
  v.via = transport();
  v.linked = link_ && link_->state() == agentlink::LinkState::Linked;
  return v;
}

void AgentLinkCore::freeLink(const char* why) {
  if (!link_) return;
  const Transport via = via_->kind();
  link_.reset();
  via_ = nullptr;
  waiting_.store(0);
  for (size_t i = 0; i < count_; ++i) transports_[i]->linkFreed();
#if defined(CROSSPOINT_AGENTLINK_OTA)
  agentlinkota::engine().fwLinked(false, millis());  // a transfer waits 30 s for the next link
#endif
  LOG_INF("ALINK", "%s: link freed", why);
  LOG_INF("ALINK", "link down transport %s (%s)", agentlink::transportName(via), why);
}

void AgentLinkCore::allocLink(ITransport& t) {
  if (allocFailed_ && millis() - lastAllocFail_ < ALLOC_RETRY_MS) return;
  const Transport via = t.kind();
  link_ = makeUniqueNoThrow<agentlink::Link>(t.openPort(), config_());
  if (!link_) {
    LOG_ERR("ALINK", "OOM: link (%u bytes)", static_cast<unsigned>(sizeof(agentlink::Link)));
    allocFailed_ = true;
    lastAllocFail_ = millis();
    return;
  }
  via_ = &t;
  allocFailed_ = false;
  lastInput_ = millis();  // a new link starts active
#if defined(CROSSPOINT_AGENTLINK_OTA)
  link_->setFwHandler(&agentlinkota::engine());
#endif
  const auto heap = HalMemory::getInternalHeap();
  if (via == Transport::Usb) {
    LOG_INF("ALINK", "USB up: link %u bytes, heap free %zu, largest %zu",
            static_cast<unsigned>(sizeof(agentlink::Link)), heap.freeBytes, heap.largestBlockBytes);
  }
  LOG_INF("ALINK", "link up transport %s: link %u bytes, heap free %zu, largest %zu", agentlink::transportName(via),
          static_cast<unsigned>(sizeof(agentlink::Link)), heap.freeBytes, heap.largestBlockBytes);
}

bool AgentLinkCore::tick(const bool usbPower, const agentlink::Link::LineFn lineFn, void* lineCtx) {
  // The frontlight's pulses step here, whatever screen is in front, link or not.
  agentglow::tick();
  const unsigned long now = millis();
  agentlink::TransportInputs in;
  in.mode = mode_;
  in.stopped = stopped_;
  in.bleCompiled = hasBle_;
  in.sleeping = sleeping_;
  const LinkView before = view();
  for (size_t i = 0; i < count_; ++i) transports_[i]->sense(now, usbPower, before, in);
  usbHost_ = in.usbHost;
  const Transport want = agentlink::pickTransport(in);
  if (want != chosen_) {
    LOG_INF("ALINK", "transport %s -> %s (mode %s, usb host %d%s)", agentlink::transportName(chosen_),
            agentlink::transportName(want), modeName(mode_), in.usbHost ? 1 : 0,
            in.usbHost && in.usbSilent ? ", no welcome on usb" : "");
    chosen_ = want;
    allocFailed_ = false;
  }

  // One link at a time: drop the one on the wrong transport before anything else.
  if (link_ && via_->kind() != want) {
    freeLink(via_->kind() == Transport::Usb && !in.usbHost ? "USB gone"
             : in.usbSilent                                ? "no welcome on USB"
                                                           : "transport change");
  }

  for (size_t i = 0; i < count_; ++i) transports_[i]->steer(now, want, in);
  for (size_t i = 0; i < count_; ++i) {
    ITransport& t = *transports_[i];
    switch (t.linkStep(want, link_ != nullptr)) {
      case LinkStep::Free:
        freeLink(t.goneReason());
        break;
      case LinkStep::Alloc:
        allocLink(t);
        break;
      case LinkStep::Keep:
        break;
    }
  }

#if defined(CROSSPOINT_AGENTLINK_OTA)
  if (!otaBooted_) {
    otaBooted_ = true;
    agentlinkota::begin();
  }
#endif
  if (!link_) {
    for (size_t i = 0; i < count_; ++i) transports_[i]->afterLinkRead(now, view());
#if defined(CROSSPOINT_AGENTLINK_OTA)
    agentlinkota::tick();  // timeouts and the rollback guard run without a link too
#endif
    return false;
  }

  const bool onUsb = via_->kind() == Transport::Usb;
  if (onUsb) link_->setLineHandler(lineFn, lineCtx);
  link_->tick(millis());
  for (size_t i = 0; i < count_; ++i) transports_[i]->afterLinkRead(now, view());
  agentday::tick(*link_);
#if defined(CROSSPOINT_AGENTLINK_OTA)
  agentlinkota::tick();
#endif
  const size_t n = link_->model().waitingCount();
  waiting_.store(static_cast<uint8_t>(n > 255 ? 255 : n));
  bool updating = false;
#if defined(CROSSPOINT_AGENTLINK_OTA)
  updating = agentlinkota::engine().active();
#endif
  via_->settle({static_cast<uint32_t>(now - lastInput_), typing_, n > 0, updating, false});
  if (link_->hostName()[0]) snprintf(lastHost_, sizeof(lastHost_), "%s", link_->hostName());
  // USB: the link owns serial input. BLE: the main loop keeps reading CMD: lines itself.
  return onUsb;
}

void AgentLinkCore::stop() {
  stopped_ = true;
  freeLink("USB Drive");
  for (size_t i = 0; i < count_; ++i) transports_[i]->shutdown("USB Drive");
}

void AgentLinkCore::beforeSleep() {
  agentglow::cancel();
  agentday::beforeSleep(link_.get());
#if defined(CROSSPOINT_AGENTLINK_OTA)
  agentlinkota::beforeSleep();
#endif
  sleeping_ = true;
  freeLink("sleep");
  for (size_t i = 0; i < count_; ++i) transports_[i]->shutdown("sleep");
}

void AgentLinkCore::dropLink(const Transport kind, const char* why) {
  if (link_ && via_->kind() == kind) freeLink(why);
}

void AgentLinkCore::setMode(const TransportMode m) {
  if (m == mode_) return;
  mode_ = m;
  if (m == BUILD_MODE) {
    store_.remove(PREFS_MODE);
  } else {
    store_.putU8(PREFS_MODE, static_cast<uint8_t>(m));
  }
  LOG_INF("ALINK", "transport mode %s", modeName(m));
}

void AgentLinkCore::describe(char* out, const size_t cap) const {
  const char* note = "";
  char radio[48] = "none";
  for (size_t i = 0; i < count_; ++i) {
    const ITransport& t = *transports_[i];
    if (t.modeNote()[0]) note = t.modeNote();
    if (t.kind() == Transport::Ble) t.describeRadio(radio, sizeof(radio));
  }
  const LinkView v = view();
  snprintf(out, cap, "mode %s%s transport %s linked %d ble %s host %s pips %d glow %u desk %d fun %u home %d",
           modeName(mode_), note, agentlink::transportName(v.via), v.linked ? 1 : 0, radio,
           lastHost_[0] ? lastHost_ : "-", pips_ ? 1 : 0, static_cast<unsigned>(glow_), desk_ ? 1 : 0,
           static_cast<unsigned>(fun_), home_ ? 1 : 0);
}

bool AgentLinkCore::command(const char* verbAndArgs) {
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
    if (!link_) {
      logSerial.print("ALINK dump no link\n");
      return false;
    }
    dump(*link_);
    return true;
  }
  return false;
}

void AgentLinkCore::saveSetting(const char* key, const uint8_t v) { store_.putU8(key, v); }

void AgentLinkCore::setPips(const bool on) {
  if (on == pips_) return;
  pips_ = on;
  saveSetting(PREFS_PIPS, on ? 1 : 0);
  LOG_INF("ALINK", "pips %d", on ? 1 : 0);
}

void AgentLinkCore::setGlow(const uint8_t mode) {
  const uint8_t m = mode > GLOW_MAX ? GLOW_MAX : mode;
  if (m == glow_) return;
  glow_ = m;
  saveSetting(PREFS_GLOW, m);
  LOG_INF("ALINK", "glow %u", static_cast<unsigned>(m));
}

void AgentLinkCore::setDesk(const bool on) {
  if (on == desk_) return;
  desk_ = on;
  saveSetting(PREFS_DESK, on ? 1 : 0);
  LOG_INF("ALINK", "desk %d", on ? 1 : 0);
}

void AgentLinkCore::setFun(const uint8_t mode) {
  const uint8_t m = mode > FUN_MAX ? FUN_MAX : mode;
  if (m == fun_) return;
  fun_ = m;
  saveSetting(PREFS_FUN, m);
  LOG_INF("ALINK", "fun %u", static_cast<unsigned>(m));
}

void AgentLinkCore::setHome(const bool on) {
  if (on == home_) return;
  home_ = on;
  saveSetting(PREFS_HOME, on ? 1 : 0);
  LOG_INF("ALINK", "home %d", on ? 1 : 0);
}

bool AgentLinkCore::knowsPc() const {
  if (lastHost_[0]) return true;
  for (size_t i = 0; i < count_; ++i) {
    if (transports_[i]->knowsPeer()) return true;
  }
  return false;
}

bool AgentLinkCore::busy() const {
#if defined(CROSSPOINT_AGENTLINK_OTA)
  if (agentlinkota::engine().active()) return true;
#endif
  return typing_;
}

bool AgentLinkCore::holdsCpu() const {
  // A host on the port: HWCDC's SOF watchdog flaps at 80 MHz (the screenshot hook), and the cable
  // pays for the clock.
  if (typing_ || usbHost_) return true;
  for (size_t i = 0; i < count_; ++i) {
    if (transports_[i]->pairingActive()) return true;
  }
  return false;
}

agentlink::LinkConfig baseConfig() {
  agentlink::LinkConfig cfg;
  cfg.board = BoardConfig::ACTIVE.name;
  cfg.fw = CROSSPOINT_VERSION;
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

uint8_t PrefsSettingsStore::getU8(const char* key, const uint8_t def) {
  Preferences prefs;
  if (!prefs.begin(ns_, /*readOnly=*/true)) return def;  // never saved: no namespace yet
  const uint8_t v = prefs.getUChar(key, def);
  prefs.end();
  return v;
}

void PrefsSettingsStore::putU8(const char* key, const uint8_t v) {
  Preferences prefs;
  if (!prefs.begin(ns_, /*readOnly=*/false)) return;
  prefs.putUChar(key, v);
  prefs.end();
}

void PrefsSettingsStore::remove(const char* key) {
  Preferences prefs;
  if (!prefs.begin(ns_, /*readOnly=*/false)) return;
  prefs.remove(key);
  prefs.end();
}

// agentlinksvc's platform-independent half: the core does the work.
bool tick(const bool usbPower, const agentlink::Link::LineFn lineFn, void* lineCtx) {
  return core().tick(usbPower, lineFn, lineCtx);
}
void stop() { core().stop(); }
void beforeSleep() { core().beforeSleep(); }
agentlink::Link* link() { return core().link(); }
bool usbDriveActive() { return core().stopped(); }
Transport transport() { return core().transport(); }
uint8_t waitingCount() { return core().waitingCount(); }
void setMode(const TransportMode m) { core().setMode(m); }
TransportMode mode() { return core().mode(); }
void describe(char* out, const size_t cap) { core().describe(out, cap); }
bool command(const char* verbAndArgs) { return core().command(verbAndArgs); }
bool usbHostPresent() { return core().usbHost(); }
bool pipsOn() { return core().pipsOn(); }
void setPips(const bool on) { core().setPips(on); }
uint8_t glowMode() { return core().glowMode(); }
void setGlow(const uint8_t mode) { core().setGlow(mode); }
bool deskOn() { return core().deskOn(); }
void setDesk(const bool on) { core().setDesk(on); }
uint8_t funMode() { return core().funMode(); }
void setFun(const uint8_t mode) { core().setFun(mode); }
bool homeOn() { return core().homeOn(); }
void setHome(const bool on) { core().setHome(on); }
bool knowsPc() { return core().knowsPc(); }
bool busy() { return core().busy(); }
bool holdsCpu() { return core().holdsCpu(); }
void setTyping(const bool on) { core().setTyping(on); }
void noteInput(const uint32_t nowMs) { core().noteInput(nowMs); }

}  // namespace agentlinksvc
#endif

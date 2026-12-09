#if defined(CROSSPOINT_AGENTLINK_DRAINLOG)
#include "DrainLog.h"

#include <Arduino.h>
#include <BatteryMonitor.h>
#include <DrainLog/Clock.h>
#include <DrainLog/Report.h>
#include <DrainLog/Sender.h>
#include <DrainLog/Span.h>
#include <DrainLog/SpanRing.h>
#include <DrainLog/SpanStore.h>
#include <HalPowerHooks.h>
#include <HalPowerManager.h>
#include <Logging.h>
#include <Preferences.h>
#include <esp_attr.h>
#include <esp_partition.h>
#include <esp_rtc_time.h>
#include <esp_system.h>
#include <freertos/FreeRTOS.h>

#include <algorithm>
#include <cstddef>
#include <cstring>

#include "AgentLinkService.h"
#include "activities/RenderLock.h"

namespace drainlog {

namespace {
constexpr uint32_t SPAN_MS = 5 * 60 * 1000;
// A charger change closes the span, but not one younger than this: a STAT pin that flickers near
// full would otherwise write a record a second. The span's chg and usb flags say "at some time".
constexpr uint32_t CHARGER_MIN_MS = 30000;
// The open span's counters are copied to RTC memory this often (and at every close): a soft reset
// loses at most this much of them.
constexpr uint32_t RTC_SAVE_MS = 10000;
// The ring: the last 256 KB of the "spiffs" partition, 64 sectors of 51 spans (docs/agentlink/MVP.md,
// Drain log). FlashBlobCache, on boards without PSRAM, uses at most its directory and 8 slots of
// 128 KB from the partition's start; the ring is refused on a partition that could overlap them.
constexpr uint32_t REGION_BYTES = 64 * SECTOR;
constexpr uint32_t BLOB_CACHE_BYTES = 9 * 128 * 1024;
// Sending (SpanSender): one span in flight; the next after its result, paced so a backfill leaves the
// link free.
constexpr uint32_t PACE_BLE_MS = 250;
constexpr uint32_t PACE_USB_MS = 50;
// A span the ring refused is tried again this often (SpanStore).
constexpr uint32_t STORE_RETRY_MS = 5000;
constexpr uint32_t RTC_MAGIC = 0xD1A60002;
constexpr const char* PREFS_NAMESPACE = "drainlog";
constexpr const char* PREFS_BOOT = "boot";

// The ring's region on the partition.
class PartitionRegion final : public FlashRegion {
 public:
  bool open() {
    part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, nullptr);
    if (!part || part->size < BLOB_CACHE_BYTES + REGION_BYTES) return false;
    base = part->size - REGION_BYTES;
    return true;
  }
  uint32_t size() const override { return part ? REGION_BYTES : 0; }
  bool read(const uint32_t offset, void* buf, const size_t len) override {
    return ok("read", offset, esp_partition_read(part, base + offset, buf, len));
  }
  bool write(const uint32_t offset, const void* buf, const size_t len) override {
    return ok("write", offset, esp_partition_write(part, base + offset, buf, len));
  }
  bool erase(const uint32_t sectorOffset) override {
    return ok("erase", sectorOffset, esp_partition_erase_range(part, base + sectorOffset, SECTOR));
  }

 private:
  // A flash call that fails says why (the A' run lost spans to failed writes with no cause logged).
  static bool ok(const char* op, const uint32_t offset, const esp_err_t e) {
    if (e != ESP_OK) {
      LOG_ERR("DRAIN", "flash %s at %u: %s (cpu %u MHz)", op, static_cast<unsigned>(offset), esp_err_to_name(e),
              static_cast<unsigned>(getCpuFrequencyMhz()));
    }
    return e == ESP_OK;
  }
  const esp_partition_t* part = nullptr;
  uint32_t base = 0;
};

// What RTC memory keeps across a deep sleep or a soft reset. Copied whole into `rtcImage`; read
// back at boot only when its magic and CRC hold and the boot was not a power-on.
struct RtcState {
  uint32_t magic;
  SpanHead head;
  Counters counters;
  uint8_t open;          // head and counters are a span not yet written
  uint8_t sleeping;      // went into deep sleep at sleepRtcUs
  uint8_t sleptPlugged;  // external power was there when it went to sleep
  uint8_t nWaiting;      // closed spans the ring has not taken yet (SpanStore)
  uint8_t lastPct;
  uint16_t lastMv;  // the last reading, carried into the next span's start
  uint64_t sleepRtcUs;
  uint64_t clockUnixMs;  // the span clock (unix ms) at clockRtcUs; 0 = never set
  uint64_t clockRtcUs;
  SpanRecord waiting[SpanStore::MAX];
  uint32_t crc;
};
RTC_NOINIT_ATTR alignas(8) uint8_t rtcImage[sizeof(RtcState)];

PartitionRegion region;
SpanRing ring(region);
SpanStore store(ring);
SpanSender sender(ring);
SpanClock spanClock;
bool ringOk = false;
bool began = false;
bool ended = false;  // closed for a sleep or a restart: nothing more is kept

RtcState rtc;
portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
Meter meter;  // under mux: the HAL hooks run on the render task too
SpanHead head;
uint32_t spanStartMs = 0;
uint32_t lastSaveMs = 0;
bool mv0Pending = true;
bool closeWanted = false;
const char* closeWhy = "";
bool recoveredPending = false;  // a span RTC memory held at a reset, written at the first reading
SpanHead recHead;
Counters recCounters{};
// A deep sleep's wake: the open span covers the sleep and closes at the first reading.
bool wakePending = false;
bool wakeExternal = false;  // external power seen since the wake, before that reading
bool sleptPlugged = false;
bool powerSeen = false;
bool powered = false;
// The charger's own status (STAT pin or gauge) has been read: chg follows it, not the power input.
bool chargeKnown = false;
uint32_t lastStoreTryMs = 0;
// The span clock follows each welcome: the link it came on and how many it had seen.
bool clockLinked = false;
uint32_t clockWelcomes = 0;

// The sender's view of the link.
class LinkPower final : public PowerLink {
 public:
  agentlink::Link* l = nullptr;
  bool linked() const override { return l && l->state() == agentlink::LinkState::Linked; }
  uint32_t peerMinor() const override { return l->peerMinor(); }
  bool answers() const override { return l->powerAnswered(); }
  uint32_t sendPower(const agentlink::PowerReport& r) override { return l->sendPower(r); }
  agentlink::PowerAck powerAck(const uint32_t id) const override { return l->powerAck(id); }
};
LinkPower linkPower;

void onClock(const bool high) {
  const uint32_t now = millis();
  taskENTER_CRITICAL(&mux);
  meter.set(T_HI, high, now);
  taskEXIT_CRITICAL(&mux);
}

void onPanel(const bool on, const bool refreshed) {
  const uint32_t now = millis();
  taskENTER_CRITICAL(&mux);
  meter.set(T_PANEL, on, now);
  if (refreshed) meter.addRefresh();
  taskEXIT_CRITICAL(&mux);
}

void commitRtc() {
  rtc.magic = RTC_MAGIC;
  rtc.crc = crc32(&rtc, offsetof(RtcState, crc));
  memcpy(rtcImage, &rtc, sizeof(rtc));
}

uint32_t unixNow() { return spanClock.unixAt(millis()); }

// What RTC memory keeps of the clock and the store's queue, at `now`.
void keepClockAndQueue(const uint32_t now) {
  rtc.clockUnixMs = spanClock.at(now);
  rtc.clockRtcUs = esp_rtc_get_time_us();
  rtc.nWaiting = store.waiting();
  memcpy(rtc.waiting, store.queue(), sizeof(SpanRecord) * store.waiting());
}

// The open span's counters into RTC memory.
void saveOpen(const uint32_t now) {
  taskENTER_CRITICAL(&mux);
  meter.fold(now);
  rtc.counters = meter.counters();
  taskEXIT_CRITICAL(&mux);
  rtc.head = head;
  rtc.open = 1;
  keepClockAndQueue(now);
  commitRtc();
  lastSaveMs = now;
}

// The gauge shares its bus with the themes' reads on the render task: under the render lock.
// `charging`: the charger said so (where it can).
bool readBattery(uint16_t& mv, uint8_t& pct, bool& charging) {
  RenderLock lock(RenderLock::Mode::Try);
  if (!lock.ownsLock()) return false;
  static const BatteryMonitor battery;
  const BatteryMonitor::Status s = battery.readStatus();
  mv = s.millivoltsKnown ? s.millivolts : 0;
  pct = s.percentageKnown ? static_cast<uint8_t>(std::min<uint16_t>(s.percentage, 100)) : PCT_UNKNOWN;
  charging = s.chargingKnown && s.charging;
  if (s.chargingKnown) chargeKnown = true;
  if (mv) {
    rtc.lastMv = mv;
    rtc.lastPct = pct;
  }
  return true;
}

// Into the ring, or into the store's queue when the ring refuses it: a span is never dropped there.
void keep(const SpanRecord& r) {
  if (!ringOk) return;
  if (store.put(r)) sender.stored();
  if (store.waiting()) {
    LOG_ERR("DRAIN", "span %u.%u not stored yet: %u waiting, %u failures, %u dropped", static_cast<unsigned>(r.boot),
            static_cast<unsigned>(r.seq), static_cast<unsigned>(store.waiting()),
            static_cast<unsigned>(store.failures()), static_cast<unsigned>(store.dropped()));
  }
}

void writeRecovered(const uint16_t mv, const uint8_t pct) {
  recoveredPending = false;
  SpanEnd end;
  end.mv = mv;
  end.pct = pct;
  end.t = unixNow();
  const SpanRecord r = makeRecord(recHead, recCounters, end);
  keep(r);
  LOG_INF("DRAIN", "span %u.%u kept across the reset: %u ms awake", static_cast<unsigned>(r.boot),
          static_cast<unsigned>(r.seq), static_cast<unsigned>(r.ms[T_AWAKE]));
}

// Writes the open span with `end` and opens the next one at `now`, starting from `mv0`/`pct0`.
void closeSpan(const SpanEnd& end0, const uint16_t mv0, const uint8_t pct0, const uint32_t now, const char* why) {
  taskENTER_CRITICAL(&mux);
  const Counters c = meter.take(now);
  taskEXIT_CRITICAL(&mux);
  SpanEnd end = end0;
  end.t = unixNow();
  end.itvl = agentlinksvc::bleInterval();
  const SpanRecord r = makeRecord(head, c, end);
  keep(r);
  sender.closed(r.boot, r.seq, now);
  LOG_INF("DRAIN", "span %u.%u (%s): %u ms awake, %u -> %u mV, hi %u pnl %u lt %u radio %u ms",
          static_cast<unsigned>(r.boot), static_cast<unsigned>(r.seq), why, static_cast<unsigned>(r.ms[T_AWAKE]),
          static_cast<unsigned>(r.mv0), static_cast<unsigned>(r.mv), static_cast<unsigned>(r.ms[T_HI]),
          static_cast<unsigned>(r.ms[T_PANEL]), static_cast<unsigned>(r.ms[T_LIGHT]),
          static_cast<unsigned>(r.ms[T_RADIO]));
  ++head.seq;
  head.flags = 0;
  head.deep = 0;
  head.mv0 = mv0;
  head.pct0 = pct0;
  mv0Pending = mv0 == 0;
  spanStartMs = now;
  closeWanted = false;
}

SpanEnd endAt(const uint16_t mv, const uint8_t pct) {
  SpanEnd e;
  e.mv = mv;
  e.pct = pct;
  return e;
}

// The first reading after a deep sleep's wake closes the span that covers the sleep: from the reading
// before the sleep (mv0) to this one, unless external power came with the wake. It is "unplugged"
// unless it went to sleep plugged in; the next span starts from this reading.
void closeWake(const uint16_t mv, const uint8_t pct, const bool external, const uint32_t now) {
  wakePending = false;
  head.flags = static_cast<uint8_t>((head.flags & F_DEEP) | (sleptPlugged ? F_USB : 0));
  closeSpan(wakeEnd(mv, pct, external), mv, pct, now, external ? "wake, power in" : "wake");
}

// The last close of this boot: the span is written and RTC memory keeps only the carry-over.
void finish(const bool sleeping, const char* why) {
  if (!began || ended) return;
  uint16_t mv = rtc.lastMv;
  uint8_t pct = rtc.lastPct;
  bool charging = false;
  readBattery(mv, pct, charging);
  const uint32_t now = millis();
  if (recoveredPending) writeRecovered(mv, pct);
  if (wakePending) closeWake(mv, pct, wakeExternal || powered || charging, now);
  if (charging) head.flags |= F_CHG;
  closeSpan(endAt(mv, pct), mv, pct, now, why);
  if (store.waiting() && store.flush()) sender.stored();
  ended = true;
  rtc.open = 0;
  rtc.sleeping = sleeping ? 1 : 0;
  rtc.sleptPlugged = powered ? 1 : 0;
  rtc.sleepRtcUs = esp_rtc_get_time_us();
  if (mv) {
    rtc.lastMv = mv;
    rtc.lastPct = pct;
  }
  keepClockAndQueue(now);
  commitRtc();
}

// Each welcome sets the span clock: a new link, or a re-handshake on this one.
void syncClock(const agentlink::Link* link, const bool linked) {
  if (!linked) {
    clockLinked = false;
    return;
  }
  const uint32_t w = link->welcomeCount();
  if (clockLinked && w == clockWelcomes) return;
  clockLinked = true;
  clockWelcomes = w;
  uint32_t unix = 0;
  uint32_t atMs = 0;
  if (link->timeSync(unix, atMs)) spanClock.sync(unix, atMs);
}

void printRecord(const char* tag, const SpanRecord& r) {
  logSerial.printf(
      "%s boot %u seq %u rst %u t %u on %u hi %u pnl %u lt %u ltp %u drf %u tch %u rd %u ag %u radio %u ble %u lk %u "
      "deep %u nd %d mv0 %u mv %u pct0 %d pct %d chg %d usb %d itvl %u rec %d sent %d\n",
      tag, static_cast<unsigned>(r.boot), static_cast<unsigned>(r.seq), static_cast<unsigned>(r.rst),
      static_cast<unsigned>(r.t), static_cast<unsigned>(r.ms[T_AWAKE]), static_cast<unsigned>(r.ms[T_HI]),
      static_cast<unsigned>(r.ms[T_PANEL]), static_cast<unsigned>(r.ms[T_LIGHT]), static_cast<unsigned>(r.ltp),
      static_cast<unsigned>(r.drf), static_cast<unsigned>(r.tch), static_cast<unsigned>(r.ms[T_READER]),
      static_cast<unsigned>(r.ms[T_AGENT]), static_cast<unsigned>(r.ms[T_RADIO]), static_cast<unsigned>(r.ms[T_BLE]),
      static_cast<unsigned>(r.ms[T_LINKED]), static_cast<unsigned>(r.deep), (r.flags & F_DEEP) ? 1 : 0,
      static_cast<unsigned>(r.mv0), static_cast<unsigned>(r.mv), r.pct0 == PCT_UNKNOWN ? -1 : r.pct0,
      r.pct == PCT_UNKNOWN ? -1 : r.pct, (r.flags & F_CHG) ? 1 : 0, (r.flags & F_USB) ? 1 : 0,
      static_cast<unsigned>(r.itvl) * 1250u, (r.flags & F_RECOVERED) ? 1 : 0, r.sent == SENT ? 1 : 0);
}
}  // namespace

void begin() {
  const esp_reset_reason_t rst = esp_reset_reason();
  memcpy(&rtc, rtcImage, sizeof(rtc));
  const bool kept = rst != ESP_RST_POWERON && rtc.magic == RTC_MAGIC && rtc.crc == crc32(&rtc, offsetof(RtcState, crc));
  if (!kept) {
    memset(&rtc, 0, sizeof(rtc));
    rtc.head = SpanHead{};
  }

  ringOk = region.open() && ring.scan();
  if (!ringOk) LOG_ERR("DRAIN", "no flash region for the drain log");
  if (kept) store.restore(rtc.waiting, std::min<uint8_t>(rtc.nWaiting, SpanStore::MAX));

  // The boot counter: NVS, and never behind what the ring, the store's queue or RTC memory saw.
  uint32_t boot = ring.maxBoot();
  if (kept && rtc.open) boot = std::max(boot, rtc.head.boot);
  for (uint8_t i = 0; i < store.waiting(); ++i) boot = std::max(boot, store.queue()[i].boot);
  Preferences prefs;
  const bool prefsOk = prefs.begin(PREFS_NAMESPACE, /*readOnly=*/false);
  if (prefsOk) boot = std::max(boot, static_cast<uint32_t>(prefs.getULong(PREFS_BOOT, 0)));
  ++boot;
  if (prefsOk) {
    prefs.putULong(PREFS_BOOT, boot);
    prefs.end();
  }

  const uint32_t now = millis();
  const uint64_t rtcNow = esp_rtc_get_time_us();
  if (kept && rtc.clockUnixMs && rtcNow >= rtc.clockRtcUs) {
    // The span clock goes on across the gap by the RTC timer's measure; the next welcome sets it again.
    spanClock.resume(rtc.clockUnixMs, (rtcNow - rtc.clockRtcUs) / 1000ULL, now);
  }

  if (kept && rtc.open) {
    recoveredPending = true;
    recHead = rtc.head;
    recHead.flags |= F_RECOVERED;
    recCounters = rtc.counters;
  }

  head = SpanHead{};
  head.boot = boot;
  head.rst = static_cast<uint8_t>(rst);
  if (kept && !rtc.open && rtc.lastMv) {
    // After a deep sleep or an update's restart the span starts from the reading before it.
    head.mv0 = rtc.lastMv;
    head.pct0 = rtc.lastPct;
    mv0Pending = false;
  }
  if (kept && rtc.sleeping && rst == ESP_RST_DEEPSLEEP) {
    // This span covers the sleep: it closes at the first reading (closeWake).
    const uint64_t slept = rtcNow >= rtc.sleepRtcUs ? (rtcNow - rtc.sleepRtcUs) / 1000ULL : 0;
    head.deep = slept > UINT32_MAX ? UINT32_MAX : static_cast<uint32_t>(slept);
    head.flags |= F_DEEP;
    sleptPlugged = rtc.sleptPlugged != 0;
    wakePending = true;
  }
  rtc.sleeping = 0;

  meter.start(now);
  meter.set(T_HI, getCpuFrequencyMhz() > static_cast<uint32_t>(HalPowerManager::LOW_POWER_FREQ), now);
  spanStartMs = now;
  halPowerHooks.cpuClock = &onClock;
  halPowerHooks.panel = &onPanel;
  began = true;
  if (store.waiting() && store.flush()) sender.stored();
  lastStoreTryMs = now;
  saveOpen(now);
  LOG_INF("DRAIN", "boot %u rst %d: %u spans in %u slots%s, %u waiting, deep %u ms", static_cast<unsigned>(boot),
          static_cast<int>(rst), static_cast<unsigned>(ring.count()), static_cast<unsigned>(ring.slots()),
          recoveredPending ? ", one kept across the reset" : "", static_cast<unsigned>(store.waiting()),
          static_cast<unsigned>(head.deep));
}

void tick(const Inputs& in) {
  if (!began || ended) return;
  const uint32_t now = millis();
  agentlink::Link* link = agentlinksvc::link();
  const bool linked = link && link->state() == agentlink::LinkState::Linked;
  syncClock(link, linked);
  taskENTER_CRITICAL(&mux);
  meter.setLight(in.lightOn, in.lightPct, now);
  meter.set(T_READER, in.reader && !in.agent, now);
  meter.set(T_AGENT, in.agent, now);
  meter.set(T_RADIO, agentlinksvc::radioUp(), now);
  meter.set(T_BLE, agentlinksvc::bleConnected(), now);
  meter.set(T_LINKED, linked, now);
  if (in.touched) meter.addTouch();
  taskEXIT_CRITICAL(&mux);

  const bool usbHost = agentlinksvc::usbHostPresent();
  const bool ext = in.usbPower || usbHost;
  if (wakePending && ext) wakeExternal = true;
  if (powerSeen && ext != powered) {
    closeWanted = true;
    closeWhy = ext ? "charger in" : "charger out";
  }
  powerSeen = true;
  powered = ext;
  const uint32_t age = now - spanStartMs;
  if (age >= SPAN_MS) {
    closeWanted = true;
    closeWhy = "5 min";
  }
  const bool closeDue = closeWanted && age >= CHARGER_MIN_MS;
  if (recoveredPending || mv0Pending || wakePending || closeDue) {
    uint16_t mv = 0;
    uint8_t pct = PCT_UNKNOWN;
    bool charging = false;
    if (readBattery(mv, pct, charging)) {
      if (recoveredPending) writeRecovered(mv, pct);
      bool woke = false;
      if (wakePending) {
        closeWake(mv, pct, ext || charging || wakeExternal, now);
        woke = true;
      } else if (mv0Pending) {
        head.mv0 = mv;
        head.pct0 = pct;
        mv0Pending = false;
      }
      if (charging) head.flags |= F_CHG;
      if (closeDue && !woke) closeSpan(endAt(mv, pct), mv, pct, now, closeWhy);
      saveOpen(now);
    }
  }
  if (in.usbPower && !chargeKnown) head.flags |= F_CHG;  // no charger status: power in counts as charging
  if (ext) head.flags |= F_USB;
  if (store.waiting() && now - lastStoreTryMs >= STORE_RETRY_MS) {
    lastStoreTryMs = now;
    const uint8_t n = store.flush();
    if (n) sender.stored();
    LOG_INF("DRAIN", "store retry: %u stored, %u waiting, %u failures", static_cast<unsigned>(n),
            static_cast<unsigned>(store.waiting()), static_cast<unsigned>(store.failures()));
    saveOpen(now);
  }
  if (now - lastSaveMs >= RTC_SAVE_MS) saveOpen(now);

  linkPower.l = link;
  sender.tick(ringOk && link ? &linkPower : nullptr, agentlinksvc::busy(),
              agentlinksvc::transport() == agentlink::Transport::Ble ? PACE_BLE_MS : PACE_USB_MS, now);
}

void beforeSleep() { finish(true, "sleep"); }

void beforeRestart() { finish(false, "restart"); }

void printLog() {
  logSerial.printf("BATT_LOG %u\n", static_cast<unsigned>(ringOk ? ring.count() : 0));
  if (ringOk) {
    ring.forEach(
        [](const SpanRecord& r, void*) {
          printRecord("S", r);
          return true;
        },
        nullptr);
  }
  if (began && !ended) {
    taskENTER_CRITICAL(&mux);
    meter.fold(millis());
    const Counters c = meter.counters();
    taskEXIT_CRITICAL(&mux);
    SpanEnd end;
    end.mv = rtc.lastMv;
    end.pct = rtc.lastPct;
    end.t = unixNow();
    end.itvl = agentlinksvc::bleInterval();
    printRecord("BATT_OPEN", makeRecord(head, c, end));
  }
  for (uint8_t i = 0; i < store.waiting(); ++i) printRecord("W", store.queue()[i]);
  logSerial.printf("BATT_STORE waiting %u failures %u dropped %u\n", static_cast<unsigned>(store.waiting()),
                   static_cast<unsigned>(store.failures()), static_cast<unsigned>(store.dropped()));
  logSerial.print("BATT_END\n");
}

bool clear() {
  if (!ringOk || !ring.clear()) return false;
  store.clear();
  sender.cleared();
  return true;
}

}  // namespace drainlog
#endif

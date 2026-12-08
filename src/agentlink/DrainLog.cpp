#if defined(CROSSPOINT_AGENTLINK_DRAINLOG)
#include "DrainLog.h"

#include <Arduino.h>
#include <BatteryMonitor.h>
#include <DrainLog/Report.h>
#include <DrainLog/Span.h>
#include <DrainLog/SpanRing.h>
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
// Sending: one span in flight; the next after its result, paced so a backfill leaves the link free.
constexpr uint32_t ACK_TIMEOUT_MS = 10000;
constexpr uint32_t RETRY_MS = 30000;
constexpr uint32_t PACE_BLE_MS = 250;
constexpr uint32_t PACE_USB_MS = 50;
// A span sent within this long of its close goes as live (bf false).
constexpr uint32_t LIVE_MS = 60000;
constexpr uint32_t RTC_MAGIC = 0xD1A60001;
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
    return esp_partition_read(part, base + offset, buf, len) == ESP_OK;
  }
  bool write(const uint32_t offset, const void* buf, const size_t len) override {
    return esp_partition_write(part, base + offset, buf, len) == ESP_OK;
  }
  bool erase(const uint32_t sectorOffset) override {
    return esp_partition_erase_range(part, base + sectorOffset, SECTOR) == ESP_OK;
  }

 private:
  const esp_partition_t* part = nullptr;
  uint32_t base = 0;
};

// What RTC memory keeps across a deep sleep or a soft reset. Copied whole into `rtcImage`; read
// back at boot only when its magic and CRC hold and the boot was not a power-on.
struct RtcState {
  uint32_t magic;
  SpanHead head;
  Counters counters;
  uint8_t open;        // head and counters are a span not yet written
  uint8_t sleeping;    // went into deep sleep at sleepRtcUs
  uint8_t clockValid;  // unixAt was the daemon's time at unixRtcUs
  uint8_t lastPct;
  uint16_t lastMv;  // the last reading, carried into the next span's start
  uint64_t sleepRtcUs;
  uint64_t unixRtcUs;
  uint32_t unixAt;
  uint32_t crc;
};
RTC_NOINIT_ATTR alignas(8) uint8_t rtcImage[sizeof(RtcState)];

PartitionRegion region;
SpanRing ring(region);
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
bool powerSeen = false;
bool powered = false;
// The charger's own status (STAT pin or gauge) has been read: chg follows it, not the power input.
bool chargeKnown = false;

// Sending.
bool wasLinked = false;
bool maybeUnsent = true;
bool liveValid = false;
bool liveTried = false;
uint32_t liveIx = 0;
uint32_t liveSlot = 0;
uint32_t liveAtMs = 0;
bool inflight = false;
uint32_t inflightId = 0;
uint32_t inflightSlot = 0;
uint32_t inflightIx = 0;
uint32_t inflightAtMs = 0;
uint32_t nextSendMs = 0;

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

// The open span's counters into RTC memory.
void saveOpen(const uint32_t now) {
  taskENTER_CRITICAL(&mux);
  meter.fold(now);
  rtc.counters = meter.counters();
  taskEXIT_CRITICAL(&mux);
  rtc.head = head;
  rtc.open = 1;
  commitRtc();
  lastSaveMs = now;
}

uint32_t unixNow() {
  if (!rtc.clockValid) return 0;
  return rtc.unixAt + static_cast<uint32_t>((esp_rtc_get_time_us() - rtc.unixRtcUs) / 1000000ULL);
}

// The gauge shares its bus with the themes' reads on the render task: under the render lock.
bool readBattery(uint16_t& mv, uint8_t& pct) {
  RenderLock lock(RenderLock::Mode::Try);
  if (!lock.ownsLock()) return false;
  static const BatteryMonitor battery;
  const BatteryMonitor::Status s = battery.readStatus();
  mv = s.millivoltsKnown ? s.millivolts : 0;
  pct = s.percentageKnown ? static_cast<uint8_t>(std::min<uint16_t>(s.percentage, 100)) : PCT_UNKNOWN;
  if (s.chargingKnown) {
    chargeKnown = true;
    if (s.charging) head.flags |= F_CHG;  // the open span: a reading at its close counts for it
  }
  if (mv) {
    rtc.lastMv = mv;
    rtc.lastPct = pct;
  }
  return true;
}

bool store(SpanRecord& r, uint32_t* slot) {
  if (!ringOk) return false;
  if (!ring.append(r, slot)) {
    LOG_ERR("DRAIN", "span %u.%u not stored", static_cast<unsigned>(r.boot), static_cast<unsigned>(r.seq));
    return false;
  }
  maybeUnsent = true;
  return true;
}

void writeRecovered(const uint16_t mv, const uint8_t pct) {
  recoveredPending = false;
  SpanEnd end;
  end.mv = mv;
  end.pct = pct;
  end.t = unixNow();
  SpanRecord r = makeRecord(recHead, recCounters, end);
  if (store(r, nullptr)) {
    LOG_INF("DRAIN", "span %u.%u kept across the reset: %u ms awake", static_cast<unsigned>(r.boot),
            static_cast<unsigned>(r.seq), static_cast<unsigned>(r.ms[T_AWAKE]));
  }
}

// Writes the open span and opens the next one at `now`.
void closeSpan(const uint16_t mv, const uint8_t pct, const uint32_t now, const char* why) {
  taskENTER_CRITICAL(&mux);
  const Counters c = meter.take(now);
  taskEXIT_CRITICAL(&mux);
  SpanEnd end;
  end.mv = mv;
  end.pct = pct;
  end.t = unixNow();
  end.itvl = agentlinksvc::bleInterval();
  SpanRecord r = makeRecord(head, c, end);
  uint32_t slot = 0;
  if (store(r, &slot)) {
    liveValid = true;
    liveTried = false;
    liveIx = r.ix;
    liveSlot = slot;
    liveAtMs = now;
  }
  LOG_INF("DRAIN", "span %u.%u (%s): %u ms awake, %u -> %u mV, hi %u pnl %u lt %u radio %u ms",
          static_cast<unsigned>(r.boot), static_cast<unsigned>(r.seq), why, static_cast<unsigned>(r.ms[T_AWAKE]),
          static_cast<unsigned>(r.mv0), static_cast<unsigned>(r.mv), static_cast<unsigned>(r.ms[T_HI]),
          static_cast<unsigned>(r.ms[T_PANEL]), static_cast<unsigned>(r.ms[T_LIGHT]),
          static_cast<unsigned>(r.ms[T_RADIO]));
  ++head.seq;
  head.flags = 0;
  head.deep = 0;
  head.mv0 = mv;
  head.pct0 = pct;
  mv0Pending = mv == 0;
  spanStartMs = now;
  closeWanted = false;
}

// The last close of this boot: the span is written and RTC memory keeps only the carry-over.
void finish(const bool sleeping, const char* why) {
  if (!began || ended) return;
  uint16_t mv = rtc.lastMv;
  uint8_t pct = rtc.lastPct;
  readBattery(mv, pct);
  if (recoveredPending) writeRecovered(mv, pct);
  closeSpan(mv, pct, millis(), why);
  ended = true;
  rtc.open = 0;
  rtc.sleeping = sleeping ? 1 : 0;
  rtc.sleepRtcUs = esp_rtc_get_time_us();
  if (mv) {
    rtc.lastMv = mv;
    rtc.lastPct = pct;
  }
  commitRtc();
}

void sendTick(const uint32_t now) {
  agentlink::Link* link = agentlinksvc::link();
  const bool linked = link && link->state() == agentlink::LinkState::Linked;
  if (linked && !wasLinked) {
    // A welcome: its time sync sets the clock, and every unsent span goes, oldest first.
    const uint32_t u = link->unixNow();
    if (u) {
      rtc.unixAt = u;
      rtc.unixRtcUs = esp_rtc_get_time_us();
      rtc.clockValid = 1;
    }
    maybeUnsent = true;
    inflight = false;
    nextSendMs = now;
  }
  wasLinked = linked;
  if (!linked || !ringOk) {
    inflight = false;
    return;
  }
  if (link->peerMinor() < agentlink::POWER_MINOR) return;
  if (!link->powerAnswered()) {
    // A daemon of 0.19-0.28 answers nothing and keeps no (boot, seq): the live span only, marked sent
    // once it went out.
    if (!liveValid || liveTried) return;
    liveTried = true;
    SpanRecord r;
    if (ring.at(liveSlot, liveIx, r) && r.sent == UNSENT && link->sendPower(toReport(r, false))) {
      ring.markSent(liveSlot, liveIx);
    }
    return;
  }
  if (inflight) {
    const agentlink::PowerAck a = link->powerAck(inflightId);
    if (a == agentlink::PowerAck::Ok) {
      ring.markSent(inflightSlot, inflightIx);
      inflight = false;
      nextSendMs = now + (agentlinksvc::transport() == agentlink::Transport::Ble ? PACE_BLE_MS : PACE_USB_MS);
    } else if (a == agentlink::PowerAck::Refused || now - inflightAtMs >= ACK_TIMEOUT_MS) {
      inflight = false;
      nextSendMs = now + RETRY_MS;
    }
    return;
  }
  if (!maybeUnsent || static_cast<int32_t>(now - nextSendMs) < 0 || agentlinksvc::busy()) return;
  SpanRecord r;
  uint32_t slot = 0;
  if (!ring.oldestUnsent(r, slot)) {
    maybeUnsent = false;
    return;
  }
  const bool live = liveValid && r.ix == liveIx && now - liveAtMs < LIVE_MS;
  const uint32_t id = link->sendPower(toReport(r, !live));
  if (!id) {
    nextSendMs = now + RETRY_MS;
    return;
  }
  inflight = true;
  inflightId = id;
  inflightSlot = slot;
  inflightIx = r.ix;
  inflightAtMs = now;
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

  // The boot counter: NVS, and never behind what the ring or RTC memory saw.
  uint32_t boot = ring.maxBoot();
  if (kept && rtc.open) boot = std::max(boot, rtc.head.boot);
  Preferences prefs;
  const bool prefsOk = prefs.begin(PREFS_NAMESPACE, /*readOnly=*/false);
  if (prefsOk) boot = std::max(boot, static_cast<uint32_t>(prefs.getULong(PREFS_BOOT, 0)));
  ++boot;
  if (prefsOk) {
    prefs.putULong(PREFS_BOOT, boot);
    prefs.end();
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
    const uint64_t slept = (esp_rtc_get_time_us() - rtc.sleepRtcUs) / 1000ULL;
    head.deep = slept > UINT32_MAX ? UINT32_MAX : static_cast<uint32_t>(slept);
    head.flags |= F_DEEP;
  }
  rtc.sleeping = 0;

  const uint32_t now = millis();
  meter.start(now);
  meter.set(T_HI, getCpuFrequencyMhz() > static_cast<uint32_t>(HalPowerManager::LOW_POWER_FREQ), now);
  spanStartMs = now;
  halPowerHooks.cpuClock = &onClock;
  halPowerHooks.panel = &onPanel;
  began = true;
  saveOpen(now);
  LOG_INF("DRAIN", "boot %u rst %d: %u spans in %u slots%s, deep %u ms", static_cast<unsigned>(boot),
          static_cast<int>(rst), static_cast<unsigned>(ring.count()), static_cast<unsigned>(ring.slots()),
          recoveredPending ? ", one kept across the reset" : "", static_cast<unsigned>(head.deep));
}

void tick(const Inputs& in) {
  if (!began || ended) return;
  const uint32_t now = millis();
  const agentlink::Link* link = agentlinksvc::link();
  const bool linked = link && link->state() == agentlink::LinkState::Linked;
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
  if (recoveredPending || mv0Pending || closeDue) {
    uint16_t mv = 0;
    uint8_t pct = PCT_UNKNOWN;
    if (readBattery(mv, pct)) {
      if (recoveredPending) writeRecovered(mv, pct);
      if (mv0Pending) {
        head.mv0 = mv;
        head.pct0 = pct;
        mv0Pending = false;
      }
      if (closeDue) closeSpan(mv, pct, now, closeWhy);
      saveOpen(now);
    }
  }
  if (in.usbPower && !chargeKnown) head.flags |= F_CHG;  // no charger status: power in counts as charging
  if (ext) head.flags |= F_USB;
  if (now - lastSaveMs >= RTC_SAVE_MS) saveOpen(now);

  sendTick(now);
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
  logSerial.print("BATT_END\n");
}

bool clear() {
  if (!ringOk || !ring.clear()) return false;
  liveValid = false;
  maybeUnsent = false;
  inflight = false;
  return true;
}

}  // namespace drainlog
#endif

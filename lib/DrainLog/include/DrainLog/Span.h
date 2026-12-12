#pragma once

#include <cstddef>
#include <cstdint>

// The battery drain log (docs/agentlink/MVP.md, Drain log): what the reader did while it was awake, cut
// into spans of at most 5 minutes awake. A span is closed every 5 minutes, at deep sleep, at the first
// reading after a wake (that span covers the sleep), before an update's restart and when the charger
// comes or goes; each closed span is one SpanRecord in flash.
namespace drainlog {

// What the meter times within a span. Each runs while its state holds.
enum Timer : uint8_t {
  T_AWAKE,   // the reader is running (the span's own length)
  T_HI,      // the CPU above the low-power clock
  T_PANEL,   // the panel powered (PON to POF)
  T_LIGHT,   // the frontlight on
  T_READER,  // a book open (the reader activity)
  T_AGENT,   // the AgentLink screens in front
  T_RADIO,   // the BLE radio up, advertising or connected
  T_BLE,     // a BLE central connected
  T_LINKED,  // welcomed by a daemon
  T_COUNT
};

// The counters of one span. Plain data: the open span's copy lives in RTC memory.
struct Counters {
  uint32_t ms[T_COUNT];
  uint64_t lightPctMs;  // brightness percent x ms while the light is on, for the mean
  uint16_t refreshes;
  uint16_t touches;
};

// Accumulates the counters on state changes: each set() that changes a state adds the time since the
// last change. Nothing polls. Not thread safe: the device wraps it in a lock.
class Meter {
 public:
  // Starts the span's clock at `now` (ms) with every state off but T_AWAKE.
  void start(uint32_t now);
  void set(Timer t, bool on, uint32_t now);
  // The frontlight: on/off and its brightness (percent).
  void setLight(bool on, uint8_t percent, uint32_t now);
  void addRefresh() {
    if (c.refreshes != UINT16_MAX) ++c.refreshes;
  }
  void addTouch() {
    if (c.touches != UINT16_MAX) ++c.touches;
  }
  // Adds the running states' time up to `now`.
  void fold(uint32_t now);
  // fold(now), then the counters; they start again from zero, the states keep running.
  Counters take(uint32_t now);
  const Counters& counters() const { return c; }
  // A span kept across a reset (RTC memory): its counters go on from these.
  void restore(const Counters& from) { c = from; }
  bool on(Timer t) const { return (mask & (1u << t)) != 0; }

 private:
  Counters c{};
  uint32_t since[T_COUNT] = {};
  uint16_t mask = 0;
  uint8_t lightPct = 0;
};

// Record flags.
enum : uint8_t {
  F_CHG = 1 << 0,        // the charger said charging at a reading in the span (power in, where it has no status)
  F_USB = 1 << 1,        // external power or a USB host at some time in the span
  F_DEEP = 1 << 2,       // the span covers a deep sleep, to the wake's first reading (nd = 1, deep set)
  F_RECOVERED = 1 << 3,  // closed after a reset, from RTC memory: its end reading is the next boot's first
};

constexpr uint16_t MAGIC = 0xD5A1;
constexpr uint8_t VERSION = 1;
constexpr uint8_t PCT_UNKNOWN = 0xFF;
constexpr uint8_t UNSENT = 0xFF;
constexpr uint8_t SENT = 0x00;

// One closed span as it sits in flash: 80 bytes, little-endian, written once. `sent` is outside the CRC
// and starts erased (0xFF); marking it sent programs it to 0x00 in place, with no erase.
struct SpanRecord {
  uint16_t magic;        // MAGIC
  uint8_t version;       // VERSION
  uint8_t flags;         // F_*
  uint32_t ix;           // ring index, one more than the newest record's when written
  uint32_t boot;         // the persistent boot counter of the span's boot
  uint16_t seq;          // the span's number within its boot, from 0
  uint8_t rst;           // esp_reset_reason() of that boot
  uint8_t ltp;           // mean frontlight brightness while on (percent)
  uint32_t t;            // unix s at the span's end; 0 = unknown
  uint32_t ms[T_COUNT];  // T_* times (ms)
  uint32_t deep;         // ms in deep sleep before the boot (first span of a wake only)
  uint16_t itvl;         // BLE connection interval at the end (1.25 ms units, as BLE gives it); 0 = none
  uint16_t mv0;          // battery at the start (mV); 0 = unknown
  uint16_t mv;           // battery at the end (mV); 0 = unknown
  uint16_t drf;          // panel refreshes
  uint16_t tch;          // touch presses
  uint8_t pct0;          // gauge percent at the start; PCT_UNKNOWN = unknown
  uint8_t pct;           // gauge percent at the end
  uint32_t crc;          // CRC-32 of every byte before it
  uint8_t sent;          // UNSENT or SENT
  uint8_t pad[3];        // 0xFF
};
static_assert(sizeof(SpanRecord) == 80, "SpanRecord is the 80-byte flash layout");
constexpr size_t CRC_BYTES = offsetof(SpanRecord, crc);
constexpr size_t SENT_OFFSET = offsetof(SpanRecord, sent);

uint32_t crc32(const void* data, size_t len, uint32_t crc = 0);

// The fixed part of a span, known when it opens.
struct SpanHead {
  uint32_t boot = 0;
  uint16_t seq = 0;
  uint8_t rst = 0;
  uint8_t flags = 0;  // F_DEEP, and F_CHG / F_USB as they are seen
  uint16_t mv0 = 0;
  uint8_t pct0 = PCT_UNKNOWN;
  uint32_t deep = 0;
};

// What is read when a span closes.
struct SpanEnd {
  uint16_t mv = 0;
  uint8_t pct = PCT_UNKNOWN;
  uint32_t t = 0;
  uint16_t itvl = 0;  // 1.25 ms units
};

// A record ready for SpanRing::append (ix is set there).
SpanRecord makeRecord(const SpanHead& head, const Counters& c, const SpanEnd& end);
// The end of the span that covers a deep sleep: the wake's first reading. With external power there at
// the wake (the charger woke it, or charges it) that reading is the charger's, not the sleep's: the end
// level is unknown (mv 0), so the drain over the sleep is not counted, while its time still is.
SpanEnd wakeEnd(uint16_t mv, uint8_t pct, bool external);
// The magic, the version and the CRC hold.
bool valid(const SpanRecord& r);

}  // namespace drainlog

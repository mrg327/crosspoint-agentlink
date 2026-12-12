#pragma once

#include <cstdint>

#include "DrainLog/Span.h"
#include "DrainLog/SpanRing.h"

namespace drainlog {

// Closed spans on their way into the ring. A record the ring refuses (its write or the read-back
// check failed) waits here and is tried again; every later record queues behind it, so the ring keeps
// the spans in the order they closed and none is dropped while the queue has room. Only the sender
// reads the ring, so a span that never reached it would never be sent or backfilled. The device keeps
// the queue in RTC memory across a sleep or a reset.
class SpanStore {
 public:
  // An hour of 5-minute spans: the field loss (run A', boot 1) was five in a row.
  static constexpr uint8_t MAX = 12;

  explicit SpanStore(SpanRing& ring) : ring(ring) {}

  // Queues `r` behind any waiting record, then stores what it can. A full queue drops its oldest record
  // (counted in dropped()). The number stored now.
  uint8_t put(const SpanRecord& r);
  // Tries the waiting records again, oldest first, until one fails; the number stored.
  uint8_t flush();

  uint8_t waiting() const { return n; }
  // The waiting records, oldest first, for RTC memory; restore() puts them back after a boot.
  const SpanRecord* queue() const { return q; }
  void restore(const SpanRecord* recs, uint8_t count);
  void clear() { n = 0; }

  // Appends the ring refused, and records dropped from a full queue, since boot.
  uint32_t failures() const { return failed; }
  uint32_t dropped() const { return lost; }

 private:
  SpanRing& ring;
  SpanRecord q[MAX] = {};
  uint8_t n = 0;
  uint32_t failed = 0;
  uint32_t lost = 0;
};

}  // namespace drainlog

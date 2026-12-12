#pragma once

#include <cstdint>

namespace drainlog {

// The unix time a span ends at: the daemon's time from the last welcome, run forward on the ms clock
// while awake (the crystal), and across a deep sleep or a reset by the RTC timer's measure of the gap
// (its RC slow clock is a few percent out, so only the gap is trusted to it). Every welcome sets it
// again.
class SpanClock {
 public:
  // The daemon's time `unix` (s) at `nowMs`.
  void sync(uint32_t unix, uint32_t nowMs);
  // Goes on from `unixMs` (unix ms, as at() gave it before the gap) after `gapMs` that the ms clock
  // did not see; `nowMs` is the ms clock now.
  void resume(uint64_t unixMs, uint64_t gapMs, uint32_t nowMs);
  bool valid() const { return baseMs != 0; }
  // Unix ms at `nowMs`, 0 when never set.
  uint64_t at(uint32_t nowMs) const { return baseMs ? baseMs + static_cast<uint32_t>(nowMs - atMs) : 0; }
  // Unix s at `nowMs`, 0 when never set.
  uint32_t unixAt(uint32_t nowMs) const { return static_cast<uint32_t>(at(nowMs) / 1000); }

 private:
  uint64_t baseMs = 0;
  uint32_t atMs = 0;
};

}  // namespace drainlog

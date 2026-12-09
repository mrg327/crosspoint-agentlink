#include "DrainLog/Clock.h"

namespace drainlog {

void SpanClock::sync(const uint32_t unix, const uint32_t nowMs) {
  if (!unix) return;
  baseMs = static_cast<uint64_t>(unix) * 1000;
  atMs = nowMs;
}

void SpanClock::resume(const uint64_t unixMs, const uint64_t gapMs, const uint32_t nowMs) {
  if (!unixMs) return;
  baseMs = unixMs + gapMs;
  atMs = nowMs;
}

}  // namespace drainlog

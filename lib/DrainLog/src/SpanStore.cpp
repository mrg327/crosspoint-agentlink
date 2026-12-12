#include "DrainLog/SpanStore.h"

#include <algorithm>

namespace drainlog {

uint8_t SpanStore::put(const SpanRecord& r) {
  if (n == MAX) {
    std::copy(q + 1, q + MAX, q);
    --n;
    ++lost;
  }
  q[n++] = r;
  return flush();
}

uint8_t SpanStore::flush() {
  uint8_t stored = 0;
  while (stored < n) {
    SpanRecord r = q[stored];
    if (!ring.append(r)) {
      ++failed;
      break;
    }
    ++stored;
  }
  std::copy(q + stored, q + n, q);
  n = static_cast<uint8_t>(n - stored);
  return stored;
}

void SpanStore::restore(const SpanRecord* recs, const uint8_t count) {
  n = 0;
  for (uint8_t i = 0; i < count && i < MAX; ++i) {
    if (valid(recs[i])) q[n++] = recs[i];
  }
}

}  // namespace drainlog

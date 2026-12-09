#include "DrainLog/Span.h"

#include <algorithm>
#include <cstring>
#include <iterator>

namespace drainlog {

void Meter::start(const uint32_t now) {
  c = Counters{};
  mask = 1u << T_AWAKE;
  std::fill(std::begin(since), std::end(since), now);
  lightPct = 0;
}

void Meter::set(const Timer t, const bool on, const uint32_t now) {
  if (t >= T_COUNT || this->on(t) == on) return;
  if (on) {
    mask |= 1u << t;
  } else {
    c.ms[t] += now - since[t];
    if (t == T_LIGHT) c.lightPctMs += static_cast<uint64_t>(lightPct) * (now - since[t]);
    mask &= ~(1u << t);
  }
  since[t] = now;
}

void Meter::setLight(const bool on, const uint8_t percent, const uint32_t now) {
  const uint8_t pct = percent > 100 ? 100 : percent;
  if (on && this->on(T_LIGHT) && pct != lightPct) {
    // A new brightness: what ran so far counts at the old one.
    c.ms[T_LIGHT] += now - since[T_LIGHT];
    c.lightPctMs += static_cast<uint64_t>(lightPct) * (now - since[T_LIGHT]);
    since[T_LIGHT] = now;
  }
  set(T_LIGHT, on, now);
  if (on) lightPct = pct;
}

void Meter::fold(const uint32_t now) {
  for (uint8_t t = 0; t < T_COUNT; ++t) {
    if (!on(static_cast<Timer>(t))) continue;
    const uint32_t d = now - since[t];
    c.ms[t] += d;
    if (t == T_LIGHT) c.lightPctMs += static_cast<uint64_t>(lightPct) * d;
    since[t] = now;
  }
}

Counters Meter::take(const uint32_t now) {
  fold(now);
  const Counters out = c;
  c = Counters{};
  return out;
}

uint32_t crc32(const void* data, const size_t len, uint32_t crc) {
  const auto* p = static_cast<const uint8_t*>(data);
  crc = ~crc;
  for (size_t i = 0; i < len; ++i) {
    crc ^= p[i];
    for (int k = 0; k < 8; ++k) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
  }
  return ~crc;
}

SpanRecord makeRecord(const SpanHead& head, const Counters& c, const SpanEnd& end) {
  SpanRecord r;
  memset(&r, 0xFF, sizeof(r));
  r.magic = MAGIC;
  r.version = VERSION;
  r.flags = head.flags;
  r.ix = 0;
  r.boot = head.boot;
  r.seq = head.seq;
  r.rst = head.rst;
  const uint32_t lt = c.ms[T_LIGHT];
  r.ltp = lt ? static_cast<uint8_t>((c.lightPctMs + lt / 2) / lt) : 0;
  r.t = end.t;
  memcpy(r.ms, c.ms, sizeof(r.ms));
  r.deep = head.deep;
  r.itvl = end.itvl;
  r.mv0 = head.mv0;
  r.mv = end.mv;
  r.drf = c.refreshes;
  r.tch = c.touches;
  r.pct0 = head.pct0;
  r.pct = end.pct;
  r.crc = crc32(&r, CRC_BYTES);
  r.sent = UNSENT;
  return r;
}

SpanEnd wakeEnd(const uint16_t mv, const uint8_t pct, const bool external) {
  SpanEnd e;
  if (!external) {
    e.mv = mv;
    e.pct = pct;
  }
  return e;
}

bool valid(const SpanRecord& r) { return r.magic == MAGIC && r.version == VERSION && r.crc == crc32(&r, CRC_BYTES); }

}  // namespace drainlog

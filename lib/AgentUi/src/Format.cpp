#include "AgentUi/Format.h"

#include <cstdio>

namespace agentui {

namespace {

size_t done(char* out, const size_t cap, const int n) {
  if (n < 0) {
    out[0] = '\0';
    return 0;
  }
  return static_cast<size_t>(n) < cap ? static_cast<size_t>(n) : cap - 1;
}

size_t none(char* out, const size_t cap) {
  if (cap > 0) out[0] = '\0';
  return 0;
}

}  // namespace

size_t formatAge(char* out, const size_t cap, const uint32_t nowUnix, const uint32_t thenUnix) {
  if (cap == 0) return 0;
  if (nowUnix == 0 || thenUnix == 0) return none(out, cap);
  const uint32_t s = nowUnix > thenUnix ? nowUnix - thenUnix : 0;
  if (s < 60) return done(out, cap, snprintf(out, cap, "now"));
  if (s < 3600) return done(out, cap, snprintf(out, cap, "%um", static_cast<unsigned>(s / 60)));
  if (s < 86400) return done(out, cap, snprintf(out, cap, "%uh", static_cast<unsigned>(s / 3600)));
  return done(out, cap, snprintf(out, cap, "%ud", static_cast<unsigned>(s / 86400)));
}

size_t formatDuration(char* out, const size_t cap, const uint32_t seconds) {
  if (cap == 0) return 0;
  if (seconds < 60) return done(out, cap, snprintf(out, cap, "%us", static_cast<unsigned>(seconds)));
  if (seconds < 3600) return done(out, cap, snprintf(out, cap, "%um", static_cast<unsigned>(seconds / 60)));
  const unsigned h = seconds / 3600;
  if (h >= 10) return done(out, cap, snprintf(out, cap, "%uh", h));
  return done(out, cap, snprintf(out, cap, "%uh%02u", h, static_cast<unsigned>(seconds % 3600 / 60)));
}

size_t formatTimeLeft(char* out, const size_t cap, const uint32_t seconds) {
  if (cap == 0) return 0;
  if (seconds < 60) return done(out, cap, snprintf(out, cap, "%us", static_cast<unsigned>(seconds)));
  if (seconds < 3600) return done(out, cap, snprintf(out, cap, "%um", static_cast<unsigned>(seconds / 60)));
  if (seconds < 86400) {
    return done(out, cap,
                snprintf(out, cap, "%uh%02u", static_cast<unsigned>(seconds / 3600),
                         static_cast<unsigned>(seconds % 3600 / 60)));
  }
  return done(out, cap,
              snprintf(out, cap, "%ud%uh", static_cast<unsigned>(seconds / 86400),
                       static_cast<unsigned>(seconds % 86400 / 3600)));
}

uint32_t countdownStep(const uint32_t leftS) {
  if (leftS < 60) return (leftS + 14) / 15;
  if (leftS < 86400) return 1000 + leftS / 60;
  return 100000 + leftS / 3600;
}

uint32_t countdownShown(const uint32_t leftS) { return leftS >= 60 ? leftS : (leftS + 14) / 15 * 15; }

size_t formatCountdown(char* out, const size_t cap, const uint32_t leftS) {
  return formatTimeLeft(out, cap, countdownShown(leftS));
}

size_t formatCount(char* out, const size_t cap, const uint32_t n) {
  if (cap == 0) return 0;
  if (n < 1000) return done(out, cap, snprintf(out, cap, "%u", static_cast<unsigned>(n)));
  if (n < 10000) {
    return done(out, cap,
                snprintf(out, cap, "%u.%uk", static_cast<unsigned>(n / 1000), static_cast<unsigned>(n % 1000 / 100)));
  }
  if (n < 1000000) return done(out, cap, snprintf(out, cap, "%uk", static_cast<unsigned>(n / 1000)));
  if (n < 10000000) {
    return done(
        out, cap,
        snprintf(out, cap, "%u.%uM", static_cast<unsigned>(n / 1000000), static_cast<unsigned>(n % 1000000 / 100000)));
  }
  return done(out, cap, snprintf(out, cap, "%uM", static_cast<unsigned>(n / 1000000)));
}

size_t formatDiff(char* out, const size_t cap, const uint32_t added, const uint32_t removed) {
  if (cap == 0) return 0;
  char a[8], r[8];
  formatCount(a, sizeof(a), added);
  formatCount(r, sizeof(r), removed);
  return done(out, cap, snprintf(out, cap, "+%s -%s", a, r));
}

size_t formatClock(char* out, const size_t cap, const uint32_t unixSeconds, const int offsetMinutes) {
  if (cap == 0) return 0;
  if (unixSeconds == 0) return none(out, cap);
  const int64_t local = static_cast<int64_t>(unixSeconds) + static_cast<int64_t>(offsetMinutes) * 60;
  const int64_t day = 86400;
  const int64_t ofDay = ((local % day) + day) % day;
  return done(
      out, cap,
      snprintf(out, cap, "%02u:%02u", static_cast<unsigned>(ofDay / 3600), static_cast<unsigned>(ofDay % 3600 / 60)));
}

}  // namespace agentui

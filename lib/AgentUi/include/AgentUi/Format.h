#pragma once

#include <cstddef>
#include <cstdint>

// Short figures for the panel. Each writes into `out` (`cap` bytes with its NUL), returns the
// bytes written, and writes "" for a figure it does not have (principle 6: unknown is never zero).
namespace agentui {

// Since `then`: "now" under a minute, "14m", "3h", "2d". "" when either time is 0.
size_t formatAge(char* out, size_t cap, uint32_t nowUnix, uint32_t thenUnix);

// A span of time: "45s", "12m", "1h05", "26h".
size_t formatDuration(char* out, size_t cap, uint32_t seconds);

// Time left: "48s", "12m", "2h10", "3d5h".
size_t formatTimeLeft(char* out, size_t cap, uint32_t seconds);

// A count: "999", "1.2k", "12k", "1.2M", "12M"; rounded down, so it never says more than there is.
size_t formatCount(char* out, size_t cap, uint32_t n);

// A time of day on the 24-hour clock, "14:45", from unix seconds and the zone's offset in minutes.
// "" for 0.
size_t formatClock(char* out, size_t cap, uint32_t unixSeconds, int offsetMinutes);

}  // namespace agentui

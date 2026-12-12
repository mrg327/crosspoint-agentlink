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

// The countdown at the steps it repaints for, as formatTimeLeft draws it: 15 s steps in the last
// minute, then minutes, then hours from a day. Focus and Review hash it, not the seconds.
uint32_t countdownStep(uint32_t leftS);
// The seconds a countdown shows: as they are from a minute up (formatTimeLeft shows minutes), else
// rounded up to its 15 s step (15, 30, 45, then "1m"), so the figure is right for the whole step
// it is painted for (countdownStep) and never up to 15 s stale.
uint32_t countdownShown(uint32_t leftS);
// The countdown as Focus's and Review's heads draw it: formatTimeLeft of countdownShown.
size_t formatCountdown(char* out, size_t cap, uint32_t leftS);

// A count: "999", "1.2k", "12k", "1.2M", "12M"; rounded down, so it never says more than there is.
size_t formatCount(char* out, size_t cap, uint32_t n);

// A diff's counts, "+19 -2", each as formatCount writes it. Focus's content and Review's path line.
size_t formatDiff(char* out, size_t cap, uint32_t added, uint32_t removed);

// A time of day on the 24-hour clock, "14:45", from unix seconds and the zone's offset in minutes.
// "" for 0.
size_t formatClock(char* out, size_t cap, uint32_t unixSeconds, int offsetMinutes);

}  // namespace agentui

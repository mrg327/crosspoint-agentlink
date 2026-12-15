#pragma once

#include <algorithm>
#include <cstdint>

// Average time per page from consecutive forward turns, for the status bar's
// chapter time estimate. Held by the reader activity, so it restarts per session.
class ReadingPace {
 public:
  struct Position {
    int spine = -1;
    int page = -1;
    bool operator==(const Position& other) const { return spine == other.spine && page == other.page; }
  };

  static constexpr uint32_t kMinPageMs = 2000;             // faster turns are skimming
  static constexpr uint32_t kMaxPageMs = 10 * 60 * 1000;   // slower turns include a break
  static constexpr uint32_t kMaxSampleFactor = 3;          // one long pause moves the average a little
  static constexpr uint32_t kMaxWarmupPageMs = 60 * 1000;  // before an average exists, a pause counts as 1 min
  static constexpr uint8_t kMinSamples = 3;

  // An interval counts only when the turn starts on the page the previous
  // forward turn led to, so jumps, backward turns and link follows drop out.
  void forwardTurn(const uint32_t nowMs, const Position from, const Position to) {
    if (hasLastTurn_ && from == lastTo_) {
      // Unsigned subtraction stays correct across a millis() wrap.
      uint32_t elapsed = nowMs - lastTurnMs_;
      if (elapsed >= kMinPageMs && elapsed <= kMaxPageMs) {
        elapsed = std::min(elapsed, ready() ? avgPageMs_ * kMaxSampleFactor : kMaxWarmupPageMs);
        // Moving average weighted 1/4 to the newest page.
        avgPageMs_ = samples_ == 0 ? elapsed : (avgPageMs_ * 3 + elapsed) / 4;
        if (samples_ < kMinSamples) samples_++;
      }
    }
    lastTurnMs_ = nowMs;
    lastTo_ = to;
    hasLastTurn_ = true;
  }

  bool ready() const { return samples_ >= kMinSamples; }

  // Whole minutes, rounded up, to read pagesLeft pages; -1 when unknown.
  int minutesFor(const int pagesLeft) const {
    if (!ready() || pagesLeft <= 0) return -1;
    const uint64_t totalMs = static_cast<uint64_t>(avgPageMs_) * static_cast<uint64_t>(pagesLeft);
    return static_cast<int>((totalMs + 59999) / 60000);
  }

 private:
  uint32_t lastTurnMs_ = 0;
  uint32_t avgPageMs_ = 0;
  Position lastTo_;
  uint8_t samples_ = 0;
  bool hasLastTurn_ = false;
};

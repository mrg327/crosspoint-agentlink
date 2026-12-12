#pragma once

#include <cstdint>

// BLE connection profiles and when the reader should rest on the slow one. Pure, no radio calls.
namespace agentlink {

struct ConnParams {
  uint16_t itvlMin, itvlMax;  // 1.25 ms units
  uint16_t latency;           // connection events the reader may skip
  uint16_t timeout;           // 10 ms units
};

// Interactive: 15-30 ms, no latency, 4 s timeout.
constexpr ConnParams ACTIVE{12, 24, 0, 400};
// Idle: 60-75 ms, latency 4, 5 s timeout. Meets Apple's rules: 75 ms x 5 = 375 ms <= 2 s, and the
// timeout is over three times that.
constexpr ConnParams STANDBY{48, 60, 4, 500};

constexpr uint32_t STANDBY_AFTER_MS = 10000;

struct StandbyInputs {
  uint32_t idleMs;  // since the last user input
  bool typing;
  bool waiting;  // a request waits for an answer
  bool updating;
  bool pairing;
};

constexpr bool wantStandby(const StandbyInputs& in) {
  return in.idleMs >= STANDBY_AFTER_MS && !in.typing && !in.waiting && !in.updating && !in.pairing;
}

// The live parameters are good enough: interval inside the asked range, the same latency, at least
// the asked timeout.
constexpr bool paramsMeet(const ConnParams& want, const uint16_t itvl, const uint16_t latency, const uint16_t timeout) {
  return itvl >= want.itvlMin && itvl <= want.itvlMax && latency == want.latency && timeout >= want.timeout;
}

}  // namespace agentlink

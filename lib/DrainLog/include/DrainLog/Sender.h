#pragma once

#include <AgentLink/Link.h>

#include <cstdint>

#include "DrainLog/SpanRing.h"

namespace drainlog {

// What the sender needs of the link: agentlink::Link on the device, a fake in the host tests.
class PowerLink {
 public:
  virtual ~PowerLink() = default;
  virtual bool linked() const = 0;
  virtual uint32_t peerMinor() const = 0;
  // A daemon of proto >= 0.29: it answers each span it kept.
  virtual bool answers() const = 0;
  // The envelope id, or 0 when nothing went out.
  virtual uint32_t sendPower(const agentlink::PowerReport& r) = 0;
  virtual agentlink::PowerAck powerAck(uint32_t id) const = 0;
};

// Sends the ring's spans to the daemon (docs/agentlink/MVP.md, Drain log): one in flight, oldest unsent
// first, each marked sent only when the daemon's result says it kept it. A span sent within LIVE_MS of
// its close goes as live, the rest with `bf`. A daemon of 0.19-0.28 answers nothing: it gets the span
// that just closed, marked sent once it went out.
class SpanSender {
 public:
  static constexpr uint32_t ACK_TIMEOUT_MS = 10000;
  static constexpr uint32_t RETRY_MS = 30000;
  static constexpr uint32_t LIVE_MS = 60000;

  explicit SpanSender(SpanRing& ring) : ring(ring) {}

  // A span closed at `now`: the live one.
  void closed(uint32_t boot, uint16_t seq, uint32_t now);
  // Records went into the ring.
  void stored() { maybeUnsent = true; }
  // The ring was erased.
  void cleared();

  // Once a pass. `link` is null without one; `busy`: the link has something more urgent (nothing new
  // goes out); `paceMs`: the gap after an acknowledged span.
  void tick(PowerLink* link, bool busy, uint32_t paceMs, uint32_t now);

  bool inFlight() const { return inflight; }

 private:
  SpanRing& ring;
  bool wasLinked = false;
  bool maybeUnsent = true;
  bool liveValid = false;
  bool liveTried = false;
  uint32_t liveBoot = 0;
  uint16_t liveSeq = 0;
  uint32_t liveAtMs = 0;
  bool inflight = false;
  uint32_t inflightId = 0;
  uint32_t inflightSlot = 0;
  uint32_t inflightIx = 0;
  uint32_t inflightAtMs = 0;
  uint32_t nextSendMs = 0;
};

}  // namespace drainlog

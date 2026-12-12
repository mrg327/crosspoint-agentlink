#include "DrainLog/Sender.h"

#include "DrainLog/Report.h"

namespace drainlog {

void SpanSender::closed(const uint32_t boot, const uint16_t seq, const uint32_t now) {
  liveValid = true;
  liveTried = false;
  liveBoot = boot;
  liveSeq = seq;
  liveAtMs = now;
}

void SpanSender::cleared() {
  liveValid = false;
  maybeUnsent = false;
  inflight = false;
}

void SpanSender::tick(PowerLink* link, const bool busy, const uint32_t paceMs, const uint32_t now) {
  const bool linked = link && link->linked();
  if (linked && !wasLinked) {
    // A welcome: every unsent span goes, oldest first.
    maybeUnsent = true;
    inflight = false;
    nextSendMs = now;
  }
  wasLinked = linked;
  if (!linked) {
    inflight = false;
    return;
  }
  if (link->peerMinor() < agentlink::POWER_MINOR) return;
  if (!link->answers()) {
    // A daemon of 0.19-0.28 keeps no (boot, seq): the live span only, marked sent once it went out.
    if (!liveValid || liveTried) return;
    SpanRecord r;
    uint32_t slot = 0;
    if (!ring.newest(r, slot) || r.boot != liveBoot || r.seq != liveSeq) return;  // not stored yet
    liveTried = true;
    if (r.sent == UNSENT && link->sendPower(toReport(r, false))) ring.markSent(slot, r.ix);
    return;
  }
  if (inflight) {
    const agentlink::PowerAck a = link->powerAck(inflightId);
    if (a == agentlink::PowerAck::Ok) {
      ring.markSent(inflightSlot, inflightIx);
      inflight = false;
      nextSendMs = now + paceMs;
    } else if (a == agentlink::PowerAck::Refused || now - inflightAtMs >= ACK_TIMEOUT_MS) {
      inflight = false;
      nextSendMs = now + RETRY_MS;
    }
    return;
  }
  if (!maybeUnsent || static_cast<int32_t>(now - nextSendMs) < 0 || busy) return;
  SpanRecord r;
  uint32_t slot = 0;
  if (!ring.oldestUnsent(r, slot)) {
    maybeUnsent = false;
    return;
  }
  const bool live = liveValid && r.boot == liveBoot && r.seq == liveSeq && now - liveAtMs < LIVE_MS;
  const uint32_t id = link->sendPower(toReport(r, !live));
  if (!id) {
    nextSendMs = now + RETRY_MS;
    return;
  }
  inflight = true;
  inflightId = id;
  inflightSlot = slot;
  inflightIx = r.ix;
  inflightAtMs = now;
}

}  // namespace drainlog

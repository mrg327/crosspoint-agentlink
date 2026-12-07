#include "AgentLink/Ota.h"

#include <cstdio>
#include <cstring>

namespace agentlink {

namespace {
void copyMsg(char* dst, const size_t cap, const char* src) {
  if (!src) src = "";
  snprintf(dst, cap, "%s", src);
}
}  // namespace

Ota::Ota(OtaHal& hal, FwAckSink& sink) : hal(hal), sink(sink) {}

Ota::~Ota() {
  if (pendBuf) hal.release(pendBuf);
}

void Ota::boot(const uint32_t nowMs, const bool unconfirmed, const bool fromLink) {
  bootMs = nowMs;
  notConfirmed = unconfirmed;
  confirmFromLink = fromLink;
}

uint8_t Ota::percent() const {
  if (imgSize == 0) return 0;
  return static_cast<uint8_t>(static_cast<uint64_t>(nextOff) * 100 / imgSize);
}

bool Ota::restartDue(const uint32_t nowMs) const {
  return st == OtaPhase::Restart && static_cast<int32_t>(nowMs - restartAt) >= 0;
}

uint32_t Ota::received() const {
  uint32_t r = nextOff;
  for (size_t i = 0; i < pendCount; ++i) r += pend[(pendHead + i) % OTA_PENDING].len;
  return r;
}

void Ota::ack(const FwStatus s, const char* msg, const uint32_t re) {
  sink.fwAck(s, st == OtaPhase::Idle ? 0 : nextOff, msg, re);
}

// Ends the transfer (the slot is already dropped or finished) and gives the radio and the buffers
// back.
void Ota::close(const OtaEnd why, const char* msg) {
  if (st != OtaPhase::Idle) hal.bulk(false);
  st = OtaPhase::Idle;
  pendCount = 0;
  pendHead = 0;
  if (pendBuf) {
    hal.release(pendBuf);
    pendBuf = nullptr;
  }
  endWhy = why;
  copyMsg(endMsg, sizeof(endMsg), msg);
  ++ends;
}

void Ota::stop(const OtaEnd why, const bool tell) {
  hal.abort();
  // `next` as it stood: the ack goes before the state is dropped.
  if (tell) sink.fwAck(FwStatus::Stopped, nextOff, nullptr, 0);
  close(why, nullptr);
}

void Ota::failTransfer(const FwStatus s, const char* msg, const uint32_t re) {
  hal.abort();
  sink.fwAck(s, nextOff, msg, re);
  close(OtaEnd::Failed, msg);
}

void Ota::failFromHal(const OtaResult r, const char* fallbackBad, const uint32_t re) {
  const char* e = hal.error();
  const bool fail = r == OtaResult::Fail;
  const char* msg = e && e[0] ? e : (fail ? "Flash error" : fallbackBad);
  failTransfer(fail ? FwStatus::Fail : FwStatus::Bad, msg, re);
}

void Ota::fwBegin(const FwBegin& b, const uint32_t id, const uint32_t nowMs) {
  if (b.size == 0) {
    if (st == OtaPhase::Receiving) {
      hal.abort();
      sink.fwAck(FwStatus::Stopped, nextOff, nullptr, id);
      close(OtaEnd::Stopped, nullptr);
    } else {
      if (st == OtaPhase::Idle) hal.abort();
      ack(FwStatus::Stopped, nullptr, id);
    }
    return;
  }
  if (b.shaLen != SHA256_LEN || b.hasPatch) {
    // A patch needs proto 0.21's delta decoder, which this build does not claim (caps.ext fw).
    ack(FwStatus::Bad, b.hasPatch ? "Patches not supported" : "Bad update request", id);
    return;
  }
  if (st == OtaPhase::Receiving && b.size == imgSize && memcmp(b.sha, sha, SHA256_LEN) == 0) {
    // The daemon came back: write what is waiting, then carry on from there.
    flushPending(nowMs);
    if (st != OtaPhase::Receiving) return;  // a write failed: already told
    lastMs = nowMs;
    linkDown = false;
    ack(FwStatus::Go, nullptr, id);
    return;
  }
  const char* busy = nullptr;
  if (st != OtaPhase::Idle) {
    busy = "Already updating";
  } else if (const char* blocked = hal.blocker()) {
    busy = blocked;
  } else {
    const OtaPower p = hal.power();
    if (p.hasBattery && p.percent < OTA_MIN_BATTERY && !p.charging) busy = "Battery too low";
  }
  if (busy) {
    ack(FwStatus::Busy, busy, id);
    return;
  }
  pendBuf = hal.alloc(OTA_PENDING * OTA_CHUNK_MAX);
  if (!pendBuf) {
    ack(FwStatus::Fail, "Out of memory", id);
    return;
  }
  const OtaResult r = hal.begin(b.size);
  if (r != OtaResult::Ok) {
    const char* e = hal.error();
    const char* msg = e && e[0]                     ? e
                      : r == OtaResult::Unsupported ? "This device can't update itself"
                      : r == OtaResult::Fail        ? "Flash error"
                                                    : "Update refused";
    hal.abort();
    hal.release(pendBuf);
    pendBuf = nullptr;
    ack(r == OtaResult::Fail ? FwStatus::Fail : FwStatus::Bad, msg, id);
    return;
  }
  st = OtaPhase::Receiving;
  imgSize = b.size;
  nextOff = 0;
  memcpy(sha, b.sha, SHA256_LEN);
  copyMsg(ver, sizeof(ver), b.ver);
  hash.reset();
  lastMs = beginMs = nowMs;
  linkDown = false;
  pendHead = pendCount = 0;
  endWhy = OtaEnd::None;
  endMsg[0] = '\0';
  hal.bulk(true);
  ack(FwStatus::Go, nullptr, id);
}

void Ota::fwChunk(const uint32_t off, const uint8_t* data, const size_t len, const uint32_t id, const uint32_t nowMs) {
  if (st != OtaPhase::Receiving) {
    if (st == OtaPhase::Idle) ack(FwStatus::Stopped, nullptr, id);
    return;
  }
  lastMs = nowMs;
  linkDown = false;
  const uint32_t want = received();
  // A duplicate or a gap: not kept; the ack's `next` (what is written) is where the daemon resends
  // from. A full queue is the same: the daemon sent more than it may have unanswered.
  if (off != want || pendCount == OTA_PENDING) {
    ack(FwStatus::Go, nullptr, id);
    return;
  }
  if (len == 0) {
    ack(FwStatus::Go, nullptr, id);
    return;
  }
  if (len > OTA_CHUNK_MAX || len > imgSize - want) {
    failTransfer(FwStatus::Bad, "Too much data", id);
    return;
  }
  const size_t slot = (pendHead + pendCount) % OTA_PENDING;
  memcpy(pendBuf + slot * OTA_CHUNK_MAX, data, len);
  pend[slot].off = off;
  pend[slot].len = static_cast<uint32_t>(len);
  pend[slot].id = id;
  ++pendCount;
}

bool Ota::writeOne(const uint32_t nowMs) {
  const Pending p = pend[pendHead];
  const uint8_t* data = pendBuf + pendHead * OTA_CHUNK_MAX;
  pendHead = (pendHead + 1) % OTA_PENDING;
  --pendCount;
  const OtaResult r = hal.write(data, p.len);
  if (r != OtaResult::Ok) {
    failFromHal(r, "Update refused", p.id);
    return false;
  }
  hash.update(data, p.len);
  nextOff += p.len;
  lastMs = nowMs;
  if (nextOff == imgSize) {
    finish(nowMs, p.id);
    return false;
  }
  ack(FwStatus::Go, nullptr, p.id);
  return true;
}

void Ota::flushPending(const uint32_t nowMs) {
  while (st == OtaPhase::Receiving && pendCount > 0) writeOne(nowMs);
}

void Ota::finish(const uint32_t nowMs, const uint32_t re) {
  uint8_t got[SHA256_LEN];
  hash.finish(got);
  if (memcmp(got, sha, SHA256_LEN) != 0) {
    failTransfer(FwStatus::Bad, "Checksum mismatch", re);
    return;
  }
  const OtaResult r = hal.finish();
  if (r != OtaResult::Ok) {
    failFromHal(r, "Update refused", re);
    return;
  }
  ack(FwStatus::Done, nullptr, re);
  hal.bulk(false);
  st = OtaPhase::Restart;
  restartAt = nowMs + OTA_RESTART_DELAY_MS;
  if (pendBuf) {
    hal.release(pendBuf);
    pendBuf = nullptr;
  }
  endWhy = OtaEnd::Done;
  endMsg[0] = '\0';
  ++ends;
}

void Ota::fwLinked(const bool welcomed, const uint32_t nowMs) {
  (void)nowMs;
  if (welcomed && notConfirmed) {
    notConfirmed = false;
    hal.confirm();
  }
  if (st == OtaPhase::Receiving) linkDown = !welcomed;
}

void Ota::cancel(const uint32_t nowMs) {
  (void)nowMs;
  if (st != OtaPhase::Receiving) return;
  stop(OtaEnd::Cancelled, true);
}

void Ota::tick(const uint32_t nowMs) {
  for (size_t i = 0; i < OTA_WRITES_PER_TICK && st == OtaPhase::Receiving && pendCount > 0; ++i) {
    if (!writeOne(nowMs)) break;
  }
  if (st == OtaPhase::Receiving && nowMs - lastMs >= OTA_IDLE_TIMEOUT_MS) stop(OtaEnd::TimedOut, true);
  if (notConfirmed) {
    const uint32_t up = nowMs - bootMs;
    if (!confirmFromLink && up >= OTA_HEALTHY_MS) {
      notConfirmed = false;
      hal.confirm();
    } else if (confirmFromLink && up >= OTA_CONFIRM_MS) {
      notConfirmed = false;
      hal.rollback();  // the bootloader boots the previous image: this one was never welcomed
    }
  }
}

}  // namespace agentlink

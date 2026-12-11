#include "AgentLink/Ota.h"

#include <AlPatch.h>

#include <cstdio>
#include <cstring>
#include <initializer_list>

namespace agentlink {

namespace {
void copyMsg(char* dst, const size_t cap, const char* src) {
  if (!src) src = "";
  snprintf(dst, cap, "%s", src);
}
size_t clampWin(const size_t w) { return w < 1 ? 1 : (w > OTA_PENDING_MAX ? OTA_PENDING_MAX : w); }
}  // namespace

Ota::Ota(OtaHal& hal, FwAckSink& sink) : hal(hal), sink(sink) {}

Ota::~Ota() { releaseBuffers(); }

void Ota::releaseBuffers() {
  for (uint8_t** p : {&pendBuf, &patchBuf, &decoder, &outBuf}) {
    if (*p) hal.release(*p);
    *p = nullptr;
  }
  pend = nullptr;
}

void Ota::boot(const uint32_t nowMs, const bool unconfirmed, const bool fromLink) {
  bootMs = nowMs;
  notConfirmed = unconfirmed;
  confirmFromLink = fromLink;
}

// A patch's progress is the image rebuilt so far: patch bytes say little about the work left.
uint8_t Ota::percent() const {
  if (imgSize == 0) return 0;
  return static_cast<uint8_t>(static_cast<uint64_t>(psize ? out : nextOff) * 100 / imgSize);
}

bool Ota::restartDue(const uint32_t nowMs) const {
  return st == OtaPhase::Restart && static_cast<int32_t>(nowMs - restartAt) >= 0;
}

uint32_t Ota::received() const {
  uint32_t r = nextOff;
  for (size_t i = 0; i < pendCount; ++i) r += pend[(pendHead + i) % cap].len;
  return r;
}

// Every go while receiving carries `win`: the daemon reads it from the first go after its fw_begin,
// and after a resync hello that can be a cumulative ack still in flight, not the begin's answer.
void Ota::ack(const FwStatus s, const char* msg, const uint32_t re) {
  const uint8_t win = s == FwStatus::Go && st == OtaPhase::Receiving ? ackWindow() : 0;
  sink.fwAck(s, st == OtaPhase::Idle ? 0 : nextOff, msg, re, win);
}

uint8_t Ota::ackWindow() const {
  const size_t w = clampWin(hal.window());
  return static_cast<uint8_t>(psize ? w : (w < cap ? w : cap));
}

// Ends the transfer (the slot is already dropped or finished) and gives the radio and the buffers
// back.
void Ota::close(const OtaEnd why, const char* msg) {
  if (st != OtaPhase::Idle) hal.bulk(false);
  st = OtaPhase::Idle;
  pendCount = 0;
  pendHead = 0;
  releaseBuffers();
  psize = 0;
  endWhy = why;
  copyMsg(endMsg, sizeof(endMsg), msg);
  ++ends;
}

void Ota::stop(const OtaEnd why, const bool tell) {
  hal.abort();
  // `next` as it stood: the ack goes before the state is dropped.
  if (tell) sink.fwAck(FwStatus::Stopped, nextOff, nullptr, 0, 0);
  close(why, nullptr);
}

void Ota::failTransfer(const FwStatus s, const char* msg, const uint32_t re) {
  hal.abort();
  sink.fwAck(s, nextOff, msg, re, 0);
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
      sink.fwAck(FwStatus::Stopped, nextOff, nullptr, id, 0);
      close(OtaEnd::Stopped, nullptr);
    } else {
      if (st == OtaPhase::Idle) hal.abort();
      ack(FwStatus::Stopped, nullptr, id);
    }
    return;
  }
  if (b.shaLen != SHA256_LEN || (b.hasPatch && (b.patch.baseLen != SHA256_LEN || b.patch.psize == 0))) {
    ack(FwStatus::Bad, "Bad update request", id);
    return;
  }
  if (st == OtaPhase::Receiving && b.size == imgSize && memcmp(b.sha, sha, SHA256_LEN) == 0 && samePatch(b)) {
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
  if (b.hasPatch) {
    // Every refusal here is `bad`: the daemon then sends the whole image.
    outBuf = hal.alloc(OTA_OUT_BUF);
    decoder = outBuf ? hal.alloc(al_patch_state_size()) : nullptr;
    if (!decoder) {
      releaseBuffers();
      ack(FwStatus::Bad, "Out of memory", id);
      return;
    }
    if (!baseMatches(b.patch)) {
      releaseBuffers();
      ack(FwStatus::Bad, "Base mismatch", id);
      return;
    }
    patchBuf = b.patch.psize <= OTA_PATCH_MAX ? hal.alloc(b.patch.psize) : nullptr;
    if (!patchBuf) {
      releaseBuffers();
      ack(FwStatus::Bad, "Patch too big", id);
      return;
    }
  } else {
    cap = clampWin(hal.window());
    static_assert(OTA_CHUNK_MAX % alignof(Pending) == 0, "pend follows the chunk data");
    pendBuf = hal.alloc(cap * (OTA_CHUNK_MAX + sizeof(Pending)));
    if (!pendBuf && cap > OTA_PENDING_DEFAULT) {
      cap = OTA_PENDING_DEFAULT;
      pendBuf = hal.alloc(cap * (OTA_CHUNK_MAX + sizeof(Pending)));
    }
    pend = pendBuf ? reinterpret_cast<Pending*>(pendBuf + cap * OTA_CHUNK_MAX) : nullptr;
    if (!pendBuf) {
      ack(FwStatus::Fail, "Out of memory", id);
      return;
    }
  }
  const OtaResult r = hal.begin(b.size);
  if (r != OtaResult::Ok) {
    const char* e = hal.error();
    const char* msg = e && e[0]                     ? e
                      : r == OtaResult::Unsupported ? "This device can't update itself"
                      : r == OtaResult::Fail        ? "Flash error"
                                                    : "Update refused";
    hal.abort();
    releaseBuffers();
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
  psize = b.hasPatch ? b.patch.psize : 0;
  bsize = b.hasPatch ? b.patch.bsize : 0;
  memcpy(base, b.patch.base, SHA256_LEN);
  applied = out = outFill = 0;
  boff = 0;
  werr = OtaResult::Ok;
  overflow = false;
  keepMs = nowMs;
  if (psize) al_patch_init(decoder, baseReadCb, baseSeekCb, psize, imageWriteCb, this);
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
  if (off != want || pendCount == cap) {
    ack(FwStatus::Go, nullptr, id);
    return;
  }
  if (len == 0) {
    ack(FwStatus::Go, nullptr, id);
    return;
  }
  if (len > OTA_CHUNK_MAX || len > (psize ? psize : imgSize) - want) {
    failTransfer(FwStatus::Bad, "Too much data", id);
    return;
  }
  if (psize) {  // kept whole; tick() decodes it once it is all in
    memcpy(patchBuf + nextOff, data, len);
    nextOff += static_cast<uint32_t>(len);
    keepMs = nowMs;
    ack(FwStatus::Go, nullptr, id);
    return;
  }
  const size_t slot = (pendHead + pendCount) % cap;
  memcpy(pendBuf + slot * OTA_CHUNK_MAX, data, len);
  pend[slot].off = off;
  pend[slot].len = static_cast<uint32_t>(len);
  pend[slot].id = id;
  ++pendCount;
}

bool Ota::writeOne(const uint32_t nowMs) {
  const Pending p = pend[pendHead];
  const uint8_t* data = pendBuf + pendHead * OTA_CHUNK_MAX;
  pendHead = (pendHead + 1) % cap;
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
  releaseBuffers();
  endWhy = OtaEnd::Done;
  endMsg[0] = '\0';
  ++ends;
}

bool Ota::samePatch(const FwBegin& b) const {
  if (!b.hasPatch) return psize == 0;
  return psize == b.patch.psize && bsize == b.patch.bsize && memcmp(base, b.patch.base, SHA256_LEN) == 0;
}

// The first `bsize` bytes of the running slot hash to `base`. Blocks the main loop while it reads
// them (a few hundred ms for a 5 MB image).
bool Ota::baseMatches(const FwPatch& p) {
  if (p.bsize == 0 || p.bsize > hal.baseSize()) return false;
  Sha256 h;
  for (uint32_t off = 0; off < p.bsize;) {
    const size_t n = p.bsize - off < OTA_OUT_BUF ? p.bsize - off : OTA_OUT_BUF;
    if (hal.baseRead(off, outBuf, n) != OtaResult::Ok) return false;
    h.update(outBuf, n);
    off += static_cast<uint32_t>(n);
  }
  uint8_t got[SHA256_LEN];
  h.finish(got);
  return memcmp(got, p.base, SHA256_LEN) == 0;
}

// The decoder's callbacks: the base is read where it says, the image goes out in OTA_OUT_BUF pieces.
int Ota::baseReadCb(void* arg, uint8_t* buf, const size_t len) {
  Ota& o = *static_cast<Ota*>(arg);
  if (o.boff < 0 || static_cast<uint64_t>(o.boff) + len > o.bsize) return -1;
  if (o.hal.baseRead(static_cast<uint32_t>(o.boff), buf, len) != OtaResult::Ok) return -1;
  o.boff += static_cast<int64_t>(len);
  return 0;
}

int Ota::baseSeekCb(void* arg, const int offset) {
  static_cast<Ota*>(arg)->boff += offset;
  return 0;
}

int Ota::imageWriteCb(void* arg, const uint8_t* buf, size_t len) {
  Ota& o = *static_cast<Ota*>(arg);
  if (len > o.imgSize - o.out) {
    o.overflow = true;
    return -1;
  }
  o.out += static_cast<uint32_t>(len);
  while (len) {
    const size_t n = OTA_OUT_BUF - o.outFill < len ? OTA_OUT_BUF - o.outFill : len;
    memcpy(o.outBuf + o.outFill, buf, n);
    o.outFill += static_cast<uint32_t>(n);
    buf += n;
    len -= n;
    if (o.outFill == OTA_OUT_BUF && !o.flushOut()) return -1;
  }
  return 0;
}

bool Ota::flushOut() {
  if (outFill == 0) return true;
  const OtaResult r = hal.write(outBuf, outFill);
  if (r != OtaResult::Ok) {
    werr = r;
    return false;
  }
  hash.update(outBuf, outFill);
  outFill = 0;
  return true;
}

void Ota::patchFailed() {
  if (werr != OtaResult::Ok) {
    failFromHal(werr, "Update refused", 0);
  } else {
    failTransfer(FwStatus::Bad, overflow ? "Too much data" : "Bad patch", 0);
  }
}

// The last patch byte is decoded: the decoder's tail, the last flash write, then the image checks.
void Ota::finishPatch(const uint32_t nowMs) {
  const int res = al_patch_finalize(decoder);
  if (res < 0 || !flushOut()) {
    patchFailed();
    return;
  }
  if (static_cast<uint32_t>(res) != imgSize || out != imgSize) {
    failTransfer(FwStatus::Bad, "Bad patch", 0);
    return;
  }
  finish(nowMs, 0);
}

void Ota::applyStep(const uint32_t nowMs) {
  if (!decoding()) return;
  const uint32_t t0 = hal.clockMs();
  size_t feeds = 0;
  do {
    const size_t n = psize - applied < OTA_FEED ? psize - applied : OTA_FEED;
    if (al_patch_process(decoder, patchBuf + applied, n) < 0) {
      patchFailed();
      return;
    }
    applied += static_cast<uint32_t>(n);
    if (applied == psize) {
      finishPatch(nowMs);
      return;
    }
  } while (++feeds < OTA_FEEDS_MAX && hal.clockMs() - t0 < OTA_SLICE_MS);
  lastMs = nowMs;  // still working: not idle
  // Everything sent is acked, so this only tells the daemon the device is alive.
  if (nowMs - keepMs >= OTA_KEEPALIVE_MS) {
    keepMs = nowMs;
    ack(FwStatus::Go, nullptr, 0);
  }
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
  applyStep(nowMs);
  if (st == OtaPhase::Receiving && pendCount > 0) {
    const uint32_t t0 = hal.clockMs();
    uint32_t lastId = 0;
    bool wrote = false;
    do {
      const uint32_t id = pend[pendHead].id;
      if (!writeOne(nowMs)) break;  // a failure or the last chunk: already acked
      lastId = id;
      wrote = true;
    } while (pendCount > 0 && hal.clockMs() - t0 < OTA_WRITE_SLICE_MS);
    // One cumulative go for everything written this pass; `re` is the last chunk's id.
    if (wrote && st == OtaPhase::Receiving) ack(FwStatus::Go, nullptr, lastId);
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

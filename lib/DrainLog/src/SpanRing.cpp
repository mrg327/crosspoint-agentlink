#include "DrainLog/SpanRing.h"

#include <cstring>
#include <memory>
#include <new>

namespace drainlog {

namespace {
bool erasedBytes(const void* p, const size_t n) {
  const auto* b = static_cast<const uint8_t*>(p);
  for (size_t i = 0; i < n; ++i) {
    if (b[i] != 0xFF) return false;
  }
  return true;
}
}  // namespace

bool SpanRing::readSlot(const uint32_t slot, SpanRecord& r) {
  return flash.read(slotOffset(slot), &r, sizeof(r)) && valid(r);
}

bool SpanRing::slotErased(const uint32_t slot) {
  SpanRecord r;
  return flash.read(slotOffset(slot), &r, sizeof(r)) && erasedBytes(&r, sizeof(r));
}

bool SpanRing::scan() {
  nSlots = (flash.size() / SECTOR) * PER_SECTOR;
  nValid = 0;
  hasHead = false;
  bootMax = 0;
  hintValid = false;
  if (!usable()) return false;
  // A sector at a time when a buffer can be had (the whole region is read once, at boot).
  std::unique_ptr<uint8_t[]> buf(new (std::nothrow) uint8_t[SECTOR]);
  for (uint32_t slot = 0; slot < nSlots; ++slot) {
    SpanRecord r;
    if (buf) {
      if (slot % PER_SECTOR == 0 && !flash.read(slotOffset(slot), buf.get(), SECTOR)) return false;
      memcpy(&r, buf.get() + (slot % PER_SECTOR) * sizeof(SpanRecord), sizeof(r));
    } else if (!flash.read(slotOffset(slot), &r, sizeof(r))) {
      return false;
    }
    if (!valid(r)) continue;
    ++nValid;
    if (r.boot > bootMax) bootMax = r.boot;
    if (!hasHead || r.ix > headIx) {
      hasHead = true;
      head = slot;
      headIx = r.ix;
    }
  }
  if (hasHead && headIx > lastIx) lastIx = headIx;
  return true;
}

bool SpanRing::eraseSectorAt(const uint32_t slot) {
  for (uint32_t s = slot; s < slot + PER_SECTOR && s < nSlots; ++s) {
    SpanRecord r;
    if (readSlot(s, r) && nValid > 0) --nValid;
  }
  return flash.erase((slot / PER_SECTOR) * SECTOR);
}

bool SpanRing::append(SpanRecord& r, uint32_t* slotOut) {
  if (!usable()) return false;
  uint32_t slot = hasHead ? next(head) : 0;
  // At most one sector's worth of slots that are not erased (a write cut short) before a sector
  // boundary erases its way through.
  for (uint32_t tries = 0; tries <= PER_SECTOR; ++tries) {
    if (slot % PER_SECTOR == 0) {
      if (!eraseSectorAt(slot)) return false;
      break;
    }
    if (slotErased(slot)) break;
    slot = next(slot);
  }
  r.ix = lastIx + 1;
  r.crc = crc32(&r, CRC_BYTES);
  r.sent = UNSENT;
  // The sent byte and the pad stay erased: markSent programs the byte alone later.
  if (!flash.write(slotOffset(slot), &r, SENT_OFFSET)) return false;
  SpanRecord check;
  if (!readSlot(slot, check) || check.ix != r.ix) return false;
  hasHead = true;
  head = slot;
  headIx = r.ix;
  lastIx = r.ix;
  ++nValid;
  if (r.boot > bootMax) bootMax = r.boot;
  if (slotOut) *slotOut = slot;
  return true;
}

bool SpanRing::at(const uint32_t slot, const uint32_t ix, SpanRecord& out) {
  return slot < nSlots && readSlot(slot, out) && out.ix == ix;
}

bool SpanRing::newest(SpanRecord& out, uint32_t& slot) {
  if (!hasHead || !readSlot(head, out) || out.ix != headIx) return false;
  slot = head;
  return true;
}

bool SpanRing::markSent(const uint32_t slot, const uint32_t ix) {
  if (slot >= nSlots) return false;
  SpanRecord r;
  if (!readSlot(slot, r) || r.ix != ix) return false;
  if (r.sent == SENT) return true;
  const uint8_t sent = SENT;
  return flash.write(slotOffset(slot) + SENT_OFFSET, &sent, 1);
}

bool SpanRing::clear() {
  for (uint32_t off = 0; off + SECTOR <= flash.size(); off += SECTOR) {
    if (!flash.erase(off)) return false;
  }
  // lastIx is kept: the ring index goes on from where it was.
  return scan();
}

bool SpanRing::oldestUnsent(SpanRecord& out, uint32_t& slot) {
  if (!hasHead || nValid == 0) return false;
  const uint32_t oldest = next(head);
  uint32_t start = oldest;
  SpanRecord r;
  if (hintValid && readSlot(hintSlot, r) && r.ix == hintIx) start = hintSlot;
  const uint32_t steps = (head + nSlots - start) % nSlots + 1;
  uint32_t s = start;
  for (uint32_t i = 0; i < steps; ++i, s = next(s)) {
    if (!readSlot(s, r) || r.sent != UNSENT) continue;
    hintValid = true;
    hintSlot = s;
    hintIx = r.ix;
    out = r;
    slot = s;
    return true;
  }
  hintValid = true;
  hintSlot = head;
  hintIx = headIx;
  return false;
}

void SpanRing::forEach(const Visit fn, void* ctx) {
  if (!hasHead) return;
  uint32_t s = next(head);
  for (uint32_t i = 0; i < nSlots; ++i, s = next(s)) {
    SpanRecord r;
    if (readSlot(s, r) && !fn(r, ctx)) return;
  }
}

}  // namespace drainlog

#pragma once

#include <cstddef>
#include <cstdint>

#include "DrainLog/Span.h"

namespace drainlog {

// A NOR flash region: erase sets a sector to 0xFF, a write only clears bits. Offsets are from the
// region's start; the device maps them onto a partition, a host test onto an array.
class FlashRegion {
 public:
  virtual ~FlashRegion() = default;
  virtual uint32_t size() const = 0;  // whole sectors
  virtual bool read(uint32_t offset, void* buf, size_t len) = 0;
  virtual bool write(uint32_t offset, const void* buf, size_t len) = 0;
  virtual bool erase(uint32_t sectorOffset) = 0;  // one SECTOR at a sector boundary
};

constexpr uint32_t SECTOR = 4096;
constexpr uint32_t PER_SECTOR = SECTOR / sizeof(SpanRecord);  // 51; the last 16 bytes stay erased

// The closed spans, oldest overwritten first. Records go into the slots one after another; entering a
// sector erases it first, so the ring always keeps all sectors but one, at least
// (sectors - 1) x PER_SECTOR spans. A record whose write was cut short fails its CRC and is skipped,
// as is a slot that is not erased. Single-threaded.
class SpanRing {
 public:
  explicit SpanRing(FlashRegion& flash) : flash(flash) {}

  // Reads the region and finds the newest record. False when the region is unusable (too small, or
  // not readable).
  bool scan();
  // Writes `r` (its ix and CRC are set here) after the newest record; `slotOut` is where it went.
  bool append(SpanRecord& r, uint32_t* slotOut = nullptr);
  // Marks the record in `slot` sent, if it still holds record `ix`.
  bool markSent(uint32_t slot, uint32_t ix);
  // Erases the whole region.
  bool clear();

  // The oldest record not marked sent, from the ring's oldest on; false when none. `slot` names it for
  // markSent. Starts from where the last call ended when that slot still holds its record.
  bool oldestUnsent(SpanRecord& out, uint32_t& slot);

  // The record in `slot`, if it is still record `ix`.
  bool at(uint32_t slot, uint32_t ix, SpanRecord& out);
  // The newest record, and its slot; false when the ring is empty.
  bool newest(SpanRecord& out, uint32_t& slot);

  // Calls fn(record, ctx) for each valid record, oldest first; stops when it returns false.
  using Visit = bool (*)(const SpanRecord& r, void* ctx);
  void forEach(Visit fn, void* ctx);

  uint32_t slots() const { return nSlots; }
  uint32_t count() const { return nValid; }
  uint32_t maxBoot() const { return bootMax; }
  bool usable() const { return nSlots >= 2 * PER_SECTOR; }

 private:
  static uint32_t slotOffset(uint32_t slot) {
    return (slot / PER_SECTOR) * SECTOR + (slot % PER_SECTOR) * sizeof(SpanRecord);
  }
  bool readSlot(uint32_t slot, SpanRecord& r);
  bool slotErased(uint32_t slot);
  uint32_t next(uint32_t slot) const { return slot + 1 == nSlots ? 0 : slot + 1; }
  // Erases the sector that starts at `slot`, counting the records it held out.
  bool eraseSectorAt(uint32_t slot);

  FlashRegion& flash;
  uint32_t nSlots = 0;
  uint32_t nValid = 0;
  bool hasHead = false;
  uint32_t head = 0;    // slot of the newest record
  uint32_t headIx = 0;  // its ix
  uint32_t lastIx = 0;  // the highest ix written or seen since boot
  uint32_t bootMax = 0;
  bool hintValid = false;
  uint32_t hintSlot = 0;  // where oldestUnsent last looked
  uint32_t hintIx = 0;
};

}  // namespace drainlog

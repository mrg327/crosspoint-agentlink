#pragma once

#include <cstddef>
#include <cstdint>

#include "AgentLink/Frame.h"

// BLE fragmentation from core's protocol/transport/ble.md: one fragment per rx write or tx
// notification, header (1 byte) || data. header = FIRST (0x80) | LAST (0x40) | seq (6 bits).
namespace agentlink {

constexpr uint8_t FRAG_FIRST = 0x80;
constexpr uint8_t FRAG_LAST = 0x40;
constexpr uint8_t FRAG_SEQ = 0x3F;
// Before the MTU exchange (ATT MTU 23) a fragment is 20 bytes; MTU - 3 at most after it.
constexpr size_t FRAG_DEFAULT = 20;
constexpr size_t FRAG_MAX = 244;

// Joins fragments into messages of at most `cap` bytes (MAX_PAYLOAD on the device), following
// ble.md's four reassembly rules. The buffer belongs to the caller.
class FragAssembler {
 public:
  enum class Result : uint8_t { Partial, Complete, Ignored };

  FragAssembler(uint8_t* buf, size_t cap) : buf(buf), cap(cap) {}

  // Complete: message() and length() hold the message until the next feed().
  Result feed(const uint8_t* frag, size_t len);
  void reset();

  const uint8_t* message() const { return buf; }
  size_t length() const { return done; }
  // Messages lost so far: a partial dropped by a FIRST, a seq gap or an overflow, or a run of
  // fragments with no FIRST before them (counted once per run).
  uint32_t drops() const { return dropCount; }

 private:
  void drop();

  uint8_t* buf;
  size_t cap;
  size_t len = 0;
  size_t done = 0;
  bool active = false;
  bool skipping = false;
  uint8_t nextSeq = 0;
  uint32_t dropCount = 0;
};

// Cuts one message into fragments of at most `maxFrag` bytes, header included (at least 2).
class Fragmenter {
 public:
  Fragmenter(const uint8_t* msg, size_t len, size_t maxFrag)
      : msg(msg), len(len), step(maxFrag > 1 ? maxFrag - 1 : 1) {}

  // Writes the next fragment into `out`; returns its length, or 0 when the message is done (or
  // `cap` cannot hold the fragment).
  size_t next(uint8_t* out, size_t cap);
  bool finished() const { return off >= len; }

 private:
  const uint8_t* msg;
  size_t len;
  size_t step;
  size_t off = 0;
  uint8_t seq = 0;
};

// Whole messages queued between two tasks (the BLE host task fills it, the main loop drains it):
// records of a 2-byte length and the bytes, in a ring. Not locked: the caller holds a lock.
class MsgRing {
 public:
  MsgRing(uint8_t* buf, size_t cap) : buf(buf), cap(cap) {}

  // False when the message does not fit in the free space (or is empty or over MAX_PAYLOAD).
  bool push(const uint8_t* msg, size_t len);
  // Copies the oldest message into `out` and returns its length; 0 when empty. A message longer
  // than `cap` is dropped and 0 is returned.
  size_t pop(uint8_t* out, size_t outCap);
  bool empty() const { return used == 0; }
  size_t count() const { return records; }
  void clear() { head = tail = used = records = 0; }

 private:
  void put(const uint8_t* src, size_t n);
  void get(uint8_t* dst, size_t n);

  uint8_t* buf;
  size_t cap;
  size_t head = 0;  // next write
  size_t tail = 0;  // next read
  size_t used = 0;
  size_t records = 0;
};

}  // namespace agentlink

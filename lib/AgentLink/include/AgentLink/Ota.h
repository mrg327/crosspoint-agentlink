#pragma once

#include <cstddef>
#include <cstdint>

#include "AgentLink/Sha256.h"

// Firmware update, device side (core PROTOCOL.md §6c, protocol/ext/fw.cddl; the StopWatch's
// core/ota.c is the reference): the daemon pushes an app image into the spare slot in 2 KB chunks,
// the device checks it against the SHA-256 it announced and restarts into it. Also the rollback
// guard: an image an update put there keeps itself only once a daemon welcomes it.
//
// Portable: the flash, the power and the clock come through OtaHal; acks go out through FwAckSink
// (the link, while there is one). Single-threaded: everything from the main loop.
namespace agentlink {

enum class FwStatus : uint8_t { Go = 0, Done = 1, Busy = 2, Bad = 3, Fail = 4, Stopped = 5 };

constexpr uint32_t OTA_IDLE_TIMEOUT_MS = 30000;  // no chunk for this long: the transfer is dropped
constexpr uint32_t OTA_RESTART_DELAY_MS = 1000;  // from the `done` ack to the restart
// An image an update put in place and no daemon welcomed by then restarts into the old one.
constexpr uint32_t OTA_CONFIRM_MS = 300000;
// An image that booted unconfirmed but not from this link (upstream's Wi-Fi update) keeps itself
// after running this long: nothing will ever welcome it.
constexpr uint32_t OTA_HEALTHY_MS = 60000;
constexpr uint8_t OTA_MIN_BATTERY = 15;  // percent; below it, and not charging: busy
constexpr size_t OTA_CHUNK_MAX = 2048;   // fw_chunk.data (ext/fw.cddl)
constexpr size_t OTA_MSG_MAX = 48;       // fw_ack.msg
constexpr size_t OTA_VER_MAX = 32;       // fw_begin.ver
// Chunks taken off the link and not yet written: the daemon keeps at most 4 unanswered, so up to
// 4 wait here while the flash is busy. Taking them off the transport at once keeps the USB RX queue
// and the BLE ring from overflowing while a write blocks the main loop.
constexpr size_t OTA_PENDING = 4;
// Chunks written per tick: each one acked lets the daemon send another, so this bounds what arrives
// while the next writes block.
constexpr size_t OTA_WRITES_PER_TICK = 2;

// What the flash driver says.
enum class OtaResult : uint8_t { Ok, Bad, Fail, Unsupported };

struct OtaPower {
  bool hasBattery = true;
  uint8_t percent = 100;
  bool charging = false;  // or on external power
};

// fw_begin, decoded. `shaLen` and `patch.baseLen` say what came, so a wrong length is refused.
struct FwPatch {
  uint32_t psize = 0;
  uint8_t base[SHA256_LEN] = {};
  size_t baseLen = 0;
  uint32_t bsize = 0;
};

struct FwBegin {
  uint32_t size = 0;
  uint8_t sha[SHA256_LEN] = {};
  size_t shaLen = 0;
  char ver[OTA_VER_MAX + 1] = {};
  bool hasPatch = false;
  FwPatch patch;
};

// Where the link hands the fw_* messages (Link::setFwHandler). `id` is the envelope's, for the
// ack's `re`.
class FwHandler {
 public:
  virtual ~FwHandler() = default;
  virtual void fwBegin(const FwBegin& begin, uint32_t id, uint32_t nowMs) = 0;
  virtual void fwChunk(uint32_t off, const uint8_t* data, size_t len, uint32_t id, uint32_t nowMs) = 0;
  // A daemon welcomed the device (true), or the link was lost (false).
  virtual void fwLinked(bool welcomed, uint32_t nowMs) = 0;
};

class FwAckSink {
 public:
  virtual ~FwAckSink() = default;
  // `msg` may be nullptr; `re` 0 when the ack answers nothing (a timeout, a cancel, a keepalive).
  virtual void fwAck(FwStatus st, uint32_t next, const char* msg, uint32_t re) = 0;
};

class OtaHal {
 public:
  virtual ~OtaHal() = default;
  // Opens the spare app slot for an image of `size` bytes. error() says why not.
  virtual OtaResult begin(uint32_t size) = 0;
  // The next bytes of the image, in order.
  virtual OtaResult write(const uint8_t* data, size_t len) = 0;
  // All bytes are in: verifies the image and makes it the one that boots next.
  virtual OtaResult finish() = 0;
  virtual void abort() = 0;
  // The words for the last failure (≤ OTA_MSG_MAX), "" when it has none.
  virtual const char* error() const = 0;
  virtual OtaPower power() = 0;
  // Why an update cannot start now apart from the battery ("USB drive on"), or nullptr.
  virtual const char* blocker() = 0;
  // A buffer for the chunks between the link and the flash (OTA_PENDING × OTA_CHUNK_MAX), off the
  // internal RAM where there is PSRAM; nullptr when there is no room.
  virtual uint8_t* alloc(size_t len) = 0;
  virtual void release(uint8_t* p) = 0;
  // The transfer runs (true) or ended (false): BLE asks for its shortest connection interval.
  virtual void bulk(bool on) { (void)on; }
  // The rollback guard: the running image keeps itself (confirm) or gives way to the previous one
  // (rollback: restarts, does not return on the device).
  virtual void confirm() {}
  virtual void rollback() {}
};

enum class OtaPhase : uint8_t { Idle, Receiving, Restart };

// How the last transfer ended, for the screen.
enum class OtaEnd : uint8_t { None, Done, Cancelled, TimedOut, Stopped, Failed };

class Ota final : public FwHandler {
 public:
  Ota(OtaHal& hal, FwAckSink& sink);
  ~Ota() override;
  Ota(const Ota&) = delete;
  Ota& operator=(const Ota&) = delete;

  // At boot: whether the running image is still unconfirmed, and whether this link's update put it
  // there (then only a welcome keeps it; otherwise it keeps itself after OTA_HEALTHY_MS).
  void boot(uint32_t nowMs, bool unconfirmed, bool fromLink);

  void fwBegin(const FwBegin& begin, uint32_t id, uint32_t nowMs) override;
  void fwChunk(uint32_t off, const uint8_t* data, size_t len, uint32_t id, uint32_t nowMs) override;
  void fwLinked(bool welcomed, uint32_t nowMs) override;

  // Writes waiting chunks, runs the timeouts and the rollback guard. Every main loop pass.
  void tick(uint32_t nowMs);
  // The user cancelled on the device (Back): stopped, the daemon told.
  void cancel(uint32_t nowMs);

  OtaPhase phase() const { return st; }
  bool active() const { return st != OtaPhase::Idle; }
  // The main loop should come straight back: chunks wait to be written.
  bool working() const { return st == OtaPhase::Receiving && pendCount > 0; }
  // Image bytes written, percent.
  uint8_t percent() const;
  // The link went away mid-transfer: it resumes if the daemon comes back within 30 s.
  bool waiting() const { return st == OtaPhase::Receiving && linkDown; }
  const char* version() const { return ver; }
  uint32_t size() const { return imgSize; }
  uint32_t next() const { return nextOff; }
  // The `done` ack went out OTA_RESTART_DELAY_MS ago: restart into the new image.
  bool restartDue(uint32_t nowMs) const;
  // How the last transfer ended; `endCount` bumps with each end.
  OtaEnd lastEnd() const { return endWhy; }
  const char* lastMessage() const { return endMsg; }
  uint32_t endCount() const { return ends; }
  bool unconfirmed() const { return notConfirmed; }

 private:
  void ack(FwStatus s, const char* msg, uint32_t re);
  void close(OtaEnd why, const char* msg);
  void stop(OtaEnd why, bool tell);
  void failTransfer(FwStatus s, const char* msg, uint32_t re);
  void failFromHal(OtaResult r, const char* fallbackBad, uint32_t re);
  // Writes the oldest waiting chunk and acks it; false when the transfer ended.
  bool writeOne(uint32_t nowMs);
  void flushPending(uint32_t nowMs);
  void finish(uint32_t nowMs, uint32_t re);
  uint32_t received() const;  // the offset the next arriving chunk must have

  struct Pending {
    uint32_t off = 0;
    uint32_t len = 0;
    uint32_t id = 0;
  };

  OtaHal& hal;
  FwAckSink& sink;
  OtaPhase st = OtaPhase::Idle;
  uint32_t imgSize = 0;
  uint32_t nextOff = 0;  // image bytes written
  uint8_t sha[SHA256_LEN] = {};
  char ver[OTA_VER_MAX + 1] = {};
  Sha256 hash;
  uint32_t lastMs = 0;
  uint32_t beginMs = 0;
  uint32_t restartAt = 0;
  bool linkDown = false;

  uint8_t* pendBuf = nullptr;  // OTA_PENDING × OTA_CHUNK_MAX
  Pending pend[OTA_PENDING];
  size_t pendHead = 0;
  size_t pendCount = 0;

  OtaEnd endWhy = OtaEnd::None;
  char endMsg[OTA_MSG_MAX + 1] = {};
  uint32_t ends = 0;

  bool notConfirmed = false;
  bool confirmFromLink = false;
  uint32_t bootMs = 0;
};

}  // namespace agentlink

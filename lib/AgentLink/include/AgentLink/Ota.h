#pragma once

#include <cstddef>
#include <cstdint>

#include "AgentLink/Sha256.h"

// Firmware update, device side (core PROTOCOL.md §6c, protocol/ext/fw.cddl; the StopWatch's
// core/ota.c is the reference): the daemon pushes an app image into the spare slot in 2 KB chunks,
// the device checks it against the SHA-256 it announced and restarts into it. Or it pushes a
// detools patch against the running image (fw_begin.patch), which the device rebuilds the image
// from (lib/Detools). Also the rollback guard: an image an update put there keeps itself only once
// a daemon welcomes it.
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
// Chunks taken off the link and not yet written: the daemon keeps at most `win` unanswered (the go
// answering fw_begin announces it), so up to that many wait here while the flash is busy. Taking
// them off the transport at once keeps the USB RX queue and the BLE ring from overflowing while a
// write blocks the main loop. OTA_PENDING_DEFAULT is the window over USB or a small BLE ring, and
// what a daemon assumes without `win`; OTA_PENDING_MAX is the daemon's own clamp (BLE with its
// bigger ring).
constexpr size_t OTA_PENDING_DEFAULT = 4;
constexpr size_t OTA_PENDING_MAX = 32;
// A tick writes queued chunks for about this long before sending one cumulative ack, so a big
// window does not need a pass per chunk.
constexpr uint32_t OTA_WRITE_SLICE_MS = 40;

// Delta updates (fw_begin.patch, proto 0.21): one 2 KB patch chunk can rebuild hundreds of KB of
// image, many seconds of flash writes. So the patch is kept whole (PSRAM) and acked as it arrives,
// like an image; once all of it is in, the decoder gets it OTA_FEED bytes at a time for about
// OTA_SLICE_MS per main-loop pass, which keeps the screen and the buttons running between slices,
// and a `go` repeating `next` every OTA_KEEPALIVE_MS keeps the daemon's 10 s ack
// timeout from firing. Decoding starts once the patch is in, so nothing the daemon sends waits on
// a slice (the USB RX queue and the BLE ring stay below their size).
constexpr uint32_t OTA_PATCH_MAX = 1024u * 1024u;  // a bigger patch is refused: the image follows
constexpr uint32_t OTA_SLICE_MS = 100;
constexpr size_t OTA_FEED = 16;        // a heatshrink back-reference rebuilds at most 1 KB
constexpr size_t OTA_FEEDS_MAX = 256;  // per slice, when the clock does not move (host tests)
constexpr uint32_t OTA_KEEPALIVE_MS = 3000;
constexpr size_t OTA_OUT_BUF = 4096;  // the rebuilt image goes to the flash in pieces this big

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
  // `win` is the chunks the daemon may keep unanswered: set on every go while receiving, else 0.
  virtual void fwAck(FwStatus st, uint32_t next, const char* msg, uint32_t re, uint8_t win) = 0;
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
  // A buffer for the chunks between the link and the flash (window(), capped at OTA_PENDING_MAX,
  // × 2 KB and their offsets) or for a patch, off the internal RAM where there is PSRAM; nullptr
  // when there is no room.
  virtual uint8_t* alloc(size_t len) = 0;
  virtual void release(uint8_t* p) = 0;
  // The transfer runs (true) or ended (false): BLE asks for its shortest connection interval.
  virtual void bulk(bool on) { (void)on; }
  // How many framed chunks this transport's receive ring holds: announced to the daemon as `win`.
  // Clamped to [1, OTA_PENDING_MAX].
  virtual size_t window() { return OTA_PENDING_DEFAULT; }
  // The running app slot, the base a patch rebuilds from: its size (0: no patches) and its bytes.
  virtual uint32_t baseSize() { return 0; }
  virtual OtaResult baseRead(uint32_t off, uint8_t* buf, size_t len) {
    (void)off;
    (void)buf;
    (void)len;
    return OtaResult::Unsupported;
  }
  // A clock for the decoder's time slices (ms); the engine's `nowMs` stands still within a pass.
  virtual uint32_t clockMs() { return 0; }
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
  bool working() const { return st == OtaPhase::Receiving && (pendCount > 0 || decoding()); }
  // Image bytes written (rebuilt, for a patch), percent.
  uint8_t percent() const;
  // The link went away mid-transfer: it resumes if the daemon comes back within 30 s.
  bool waiting() const { return st == OtaPhase::Receiving && linkDown; }
  const char* version() const { return ver; }
  uint32_t size() const { return imgSize; }
  uint32_t next() const { return nextOff; }
  // A delta update: the patch's length, and whether it is being applied now.
  uint32_t patchSize() const { return psize; }
  bool decoding() const { return st == OtaPhase::Receiving && psize && nextOff == psize && applied < psize; }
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
  // The `win` to announce: the transport's window, capped by the pending ring for a full image (a
  // patch has no ring, so only the transport caps it).
  uint8_t ackWindow() const;
  // Writes the oldest waiting chunk; false when the transfer ended (failure or finish, already
  // acked). Does not ack by itself: the caller sends one cumulative ack for what it wrote.
  bool writeOne(uint32_t nowMs);
  void flushPending(uint32_t nowMs);
  void finish(uint32_t nowMs, uint32_t re);
  uint32_t received() const;  // the offset the next arriving chunk must have
  void releaseBuffers();
  bool samePatch(const FwBegin& b) const;
  bool baseMatches(const FwPatch& p);
  // Feeds the received patch to the decoder for about OTA_SLICE_MS.
  void applyStep(uint32_t nowMs);
  void finishPatch(uint32_t nowMs);
  void patchFailed();
  bool flushOut();
  static int baseReadCb(void* arg, uint8_t* buf, size_t len);
  static int baseSeekCb(void* arg, int offset);
  static int imageWriteCb(void* arg, const uint8_t* buf, size_t len);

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

  // cap × OTA_CHUNK_MAX of data, then `pend`: cap × Pending in the same allocation (PSRAM), so a
  // big window costs no static RAM.
  uint8_t* pendBuf = nullptr;
  Pending* pend = nullptr;
  size_t pendHead = 0;
  size_t pendCount = 0;
  size_t cap = OTA_PENDING_DEFAULT;  // pendBuf's capacity: hal.window() clamped, set at begin

  // A delta update: psize 0 = a whole image. `nextOff` then counts patch bytes received, `applied`
  // decoded, `out` image bytes rebuilt.
  uint32_t psize = 0;
  uint32_t bsize = 0;
  uint8_t base[SHA256_LEN] = {};
  uint32_t applied = 0;
  uint32_t out = 0;
  uint32_t outFill = 0;
  uint32_t keepMs = 0;
  int64_t boff = 0;                // the decoder's position in the base (it seeks relative to it)
  OtaResult werr = OtaResult::Ok;  // a flash write the decoder's output hit
  bool overflow = false;           // the patch rebuilt more than the image's size
  uint8_t* patchBuf = nullptr;     // psize, whole
  uint8_t* decoder = nullptr;      // al_patch_state_size()
  uint8_t* outBuf = nullptr;       // OTA_OUT_BUF

  OtaEnd endWhy = OtaEnd::None;
  char endMsg[OTA_MSG_MAX + 1] = {};
  uint32_t ends = 0;

  bool notConfirmed = false;
  bool confirmFromLink = false;
  uint32_t bootMs = 0;
};

}  // namespace agentlink

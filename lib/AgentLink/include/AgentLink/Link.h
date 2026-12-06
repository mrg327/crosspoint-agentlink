#pragma once

#include <cstddef>
#include <cstdint>

#include "AgentLink/Frame.h"
#include "AgentLink/Model.h"

// One AgentLink link over a byte stream (USB serial) or a message port (BLE): handshake, liveness,
// the session model and the device's commands. Single-threaded: call everything from one task.
namespace agentlink {

constexpr uint32_t PROTO_MAJOR = 0;
constexpr uint32_t PROTO_MINOR = 26;
constexpr uint32_t HELLO_RETRY_MS = 3000;
// A byte port (USB): the daemon pings every 5 s (protocol/transport/usb.md), so 12 s without a frame
// means it is gone and the device says hello again.
constexpr uint32_t SILENCE_REHELLO_MS = 12000;
// A message port (BLE): the daemon does not ping (ble.md, Liveness), so an idle link is quiet for as
// long as nothing changes on the PC. The device pings after this long without a frame, again after
// each unanswered one, and after IDLE_PINGS_LOST unanswered pings it says hello one interval later
// (core docs/design/PROTOCOL.md §3, Liveness: 60 s while one transport is up).
constexpr uint32_t IDLE_PING_MS = 60000;
constexpr uint8_t IDLE_PINGS_LOST = 2;
constexpr uint32_t MIN_RESYNC_GAP_MS = 3000;
// The daemon refuses shorter holds (agentlink-core device.rs MIN_APPROVE_HOLD_MS / MIN_GRANT_HOLD_MS).
constexpr uint32_t APPROVE_HOLD_MS = 1000;
constexpr uint32_t GRANT_HOLD_MS = 1500;

class LinkPort {
 public:
  virtual ~LinkPort() = default;
  // Non-blocking: up to `cap` bytes that are already there. A message port returns one whole
  // message per call.
  virtual size_t read(uint8_t* buf, size_t cap) = 0;
  // A byte port takes a COBS frame; a message port takes one whole envelope.
  virtual void write(const uint8_t* data, size_t len) = 0;
  // A message port (BLE, protocol/transport/ble.md) carries whole envelopes: no COBS, no CRC and
  // no text lines; the port does its own framing.
  virtual bool messageFramed() const { return false; }
  // A message port: whether a message was lost since the last call (a broken reassembly or a full
  // queue). The link then asks for a fresh welcome and snapshot, as for a damaged USB frame.
  virtual bool takeLoss() { return false; }
};

struct LinkConfig {
  const char* board = "crosspoint";
  const char* fw = "0.0.0";
  uint8_t uid[8] = {};
  uint16_t dispW = 0;
  uint16_t dispH = 0;
  uint8_t nbtn = 0;
  bool touch = false;
  bool battery = true;
};

enum class LinkState : uint8_t { Searching, Linked };

struct CmdOutcome {
  uint32_t id = 0;  // the cmd envelope id this answers; 0 = none yet
  bool ok = false;
  uint8_t err = 0;
  char msg[48] = {};
};

// The one request's full text, fetched with cmd detail.
struct Detail {
  uint32_t rid = 0;  // 0 = none
  uint32_t total = 0;
  uint32_t len = 0;
  bool done = false;
  bool failed = false;
  char text[DETAIL_MAX + 1] = {};
};

class Link {
 public:
  using LineFn = Demux::LineFn;

  Link(LinkPort& port, const LinkConfig& config);

  void setLineHandler(LineFn fn, void* ctx) {
    lineFn = fn;
    lineCtx = ctx;
  }

  // Reads what the port has and runs the timers.
  void tick(uint32_t nowMs);
  // For tests: bytes as if read from the port.
  void feed(const uint8_t* data, size_t len, uint32_t nowMs);
  // Drops the link state (the port went away); the next tick starts a new handshake.
  void reset();

  LinkState state() const { return linkState; }
  const Model& model() const { return mdl; }
  const Detail& detail() const { return det; }
  const CmdOutcome& lastOutcome() const { return outcome; }
  const char* hostName() const { return host; }
  uint32_t peerMinor() const { return minor; }
  uint8_t privacy() const { return privacyLevel; }
  uint32_t lastRxMs() const { return lastRx; }
  // The daemon's clock (unix seconds) from the welcome's time sync, run forward on the device
  // clock; 0 before a welcome.
  uint32_t unixNow() const { return syncUnix ? syncUnix + (now - syncMs) / 1000 : 0; }
  // Bumped when something the screens show may have changed; not by session tool, tst, sub or ctx
  // alone, nor by a request re-sent unchanged.
  uint32_t version() const { return ver; }
  uint32_t badFrames() const { return bad; }

  // Commands; each returns the envelope id, or 0 when it was not sent (unknown request, hold too
  // short, not linked).
  uint32_t approve(uint32_t rid, uint32_t holdMs);
  // Approve and save the request's standing rule.
  uint32_t approveRule(uint32_t rid, uint32_t holdMs);
  uint32_t deny(uint32_t rid);
  uint32_t reply(uint32_t rid, uint8_t option, uint32_t holdMs);
  uint32_t answer(uint32_t rid, const uint8_t* picks, size_t count, uint32_t holdMs);
  uint32_t focus(uint32_t sid, uint32_t rid);
  uint32_t ack(uint32_t sid);
  // Starts fetching the full text of `rid` into detail().
  uint32_t fetchDetail(uint32_t rid);

  static uint32_t ruleHash(const char* rule, uint8_t scope, bool wide);

 private:
  static void onFrame(const uint8_t* payload, size_t len, void* ctx);
  static void onLine(const char* line, size_t len, void* ctx);
  static void onBad(void* ctx);

  void handleFrame(const uint8_t* payload, size_t len);
  void sendHello();
  void sendPong(uint32_t re);
  void sendPing();
  uint32_t sendCmd(uint8_t op, uint32_t sid, uint32_t rid, int64_t arg, uint32_t holdMs, uint32_t rh,
                   const uint8_t* picks, size_t pickCount);
  bool sendEnvelope(uint8_t type, const uint8_t* body, size_t bodyLen, uint32_t re, uint32_t& idOut);
  void requestResync();
  void changed() { ++ver; }

  bool decodeWelcome(const uint8_t* body, size_t len);
  bool decodeSnapshot(const uint8_t* body, size_t len);
  bool decodeSession(const uint8_t* body, size_t len, bool full);
  bool decodeAttention(const uint8_t* body, size_t len);
  bool decodeDetail(const uint8_t* body, size_t len);
  bool decodeResult(const uint8_t* body, size_t len, uint32_t re);

  LinkPort& port;
  LinkConfig cfg;
  Model mdl;
  Detail det;
  CmdOutcome outcome;
  uint32_t detailCmdId = 0;

  uint8_t chunkBuf[MAX_CHUNK];
  char lineBuf[256];
  uint8_t txBuf[cobsMaxEncoded(512) + 2];
  Demux demux;
  LineFn lineFn = nullptr;
  void* lineCtx = nullptr;

  LinkState linkState = LinkState::Searching;
  uint32_t nextId = 1;
  uint32_t now = 0;
  uint32_t lastRx = 0;
  uint32_t lastHello = 0;
  bool helloSent = false;
  uint8_t idlePings = 0;  // unanswered pings on a message port since the last frame
  uint32_t lastResync = 0;
  bool resyncWanted = false;
  uint32_t minor = 0;
  uint8_t privacyLevel = AL_PRIVACY_PREVIEW;
  char host[33] = {};
  uint32_t syncUnix = 0;
  uint32_t syncMs = 0;
  uint32_t ver = 1;
  uint32_t bad = 0;
};

}  // namespace agentlink

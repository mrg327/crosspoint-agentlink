#pragma once

#include <cstddef>
#include <cstdint>

#include "AgentLink/Frame.h"
#include "AgentLink/Model.h"
#include "AgentLink/Ota.h"

// One AgentLink link over a byte stream (USB serial) or a message port (BLE): handshake, liveness,
// the session model and the device's commands. Single-threaded: call everything from one task.
namespace agentlink {

class CborReader;
class CborWriter;

// Writes hello caps.tc (proto 0.33): {0: cs, key: limit...} with only the limits that differ from the
// protocol default (TC_DEFAULT; field i is key i + 1).
void writeTextCaps(CborWriter& w, uint8_t cs, const uint16_t (&limits)[TC_FIELDS]);

constexpr uint32_t PROTO_MAJOR = 0;
constexpr uint32_t PROTO_MINOR = 36;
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
// kb_send presses Enter only after this hold (agentlink-core keys.rs MIN_SEND_HOLD_MS).
constexpr uint32_t KB_SEND_HOLD_MS = 1000;
// A last-message fetch asks again from where it stopped at most this many times when a chunk went
// missing before it gives up.
constexpr uint8_t DETAIL_RESUMES = 3;

// The KEYS keyboard (core PROTOCOL.md §6a, ext/keys.cddl). Code points the daemon gives a meaning.
constexpr uint16_t KB_CP_BACKSPACE = 0x08;
constexpr uint16_t KB_CP_LAYER = 0x0E;
constexpr uint16_t KB_CP_SPACE = 0x20;
constexpr size_t KB_MAX_KEYS = 40;  // 10 B each: kb_start stays inside one 512-byte envelope
// kb_stroke: 6 B each, one envelope (ext/keys.cddl pts .size 0..1200; BLE fragments it).
constexpr size_t KB_MAX_POINTS = 200;
// The largest envelope the device sends: a full kb_stroke and its header.
constexpr size_t TX_PAYLOAD_MAX = KB_MAX_POINTS * 6 + 64;
constexpr size_t KB_MAX_CANDS = 4;
constexpr size_t KB_CANDS_RING = 8;
constexpr uint8_t KB_ERR_NONE = 0xFF;
// Proto 0.27 (core PROTOCOL.md §6a, Editing): kb_cands.line, kb_del with arg 1 (one character), a
// kb_cands after each kb_pick / kb_del / kb_send that succeeded, and one kb_cands for strokes that
// queued up. The daemon gates them on the device's minor (KEYS_EDIT_MINOR) and the device sends
// arg 1 only to a daemon this new.
constexpr uint32_t KB_EDIT_MINOR = 27;
constexpr size_t KB_LINE_MAX = 120;  // kb_cands.line: the composition's last ≤ 120 bytes
// Backspace held this long erases the whole word; a shorter tap one character.
constexpr uint32_t KB_DEL_WORD_MS = 600;
// Proto 0.28 (core PROTOCOL.md §6a, Quick replies): kb_replies after the kb_start that opens a
// keyboard, and cmd kb_reply naming one of its tiles. The daemon sends the list only to a device
// this new, and the device sends kb_reply only once it has one.
constexpr uint32_t KB_REPLIES_MINOR = 28;
constexpr size_t KB_MAX_TILES = 8;
constexpr size_t KB_TILE_ID_MAX = 12;  // kb_tile.g: the glyph id, also the word under it
// The power report (core PROTOCOL.md §6f, ext/power.cddl, type 27): sent only to a daemon of proto
// >= 0.19; its span keys (15-29) only to one of >= 0.29, which answers each report it kept with a
// result (re = its id).
constexpr uint32_t POWER_MINOR = 19;
constexpr uint32_t POWER_SPAN_MINOR = 29;
// The agent graph (ext/graph.cddl, cmd graph): a daemon of proto >= 0.22.
constexpr uint32_t GRAPH_MINOR = 22;
// Review bodies (core REVIEW.md, cmd review, attention keys 17-21): a daemon of proto >= 0.30.
constexpr uint32_t REVIEW_MINOR = 30;
// Session follow (core PROTOCOL.md §6k): cmd view and sel, both ways only with a daemon >= 0.34.
constexpr uint32_t FOLLOW_MINOR = 34;
// Curating this device's session list (core PROTOCOL.md §6m, proto 0.36), each only on the user's
// word: cmd tidy {0: 25} drops every session at rest, cmd evict {0: 26, 1: sid} drops one in any
// state, cmd restore {0: 27} brings back all dropped ones. The daemon answers with gone and
// session_upd to this device only; a dropped session comes back by itself when it needs the user.
// Only to a daemon >= 0.36 (an older one answers unsupported).
constexpr uint32_t CURATE_MINOR = 36;
// The same command (and sid) within this long of the last one is not sent again: the daemon's
// answer is still arriving.
constexpr uint32_t CURATE_GAP_MS = 2000;
// Proto 0.32 (core PROTOCOL.md §6a, Editing any word): kb_cands tl and sel, cmd kb_sel and cmd
// kb_text (answered by one kb_text). Sent only to a daemon this new.
constexpr uint32_t KB_SEL_MINOR = 32;
constexpr size_t KB_TEXT_MAX = 1024;  // kb_text.text: one page of the composition
// Proto 0.32 questions: ask_q qk/df/dt/ot, caps.ql, kb_start rid/qi (an answer keyboard), cmd answer
// tx and result qi. Sent only to a daemon this new.
constexpr uint32_t QUESTIONS_MINOR = 32;
constexpr size_t DRAFT_PREVIEW_MAX = 48;  // the device's copy of a typed answer, for the form
// cmd type: an arg from this value up names the session's own suggested reply (session.rp); below
// it, the welcome's replies (core device.rs SESSION_REPLY_BASE).
constexpr uint32_t SESSION_REPLY_BASE = 100;
// The daemon refuses a stop (cmd cancel) or a rerun with a shorter hold (MIN_APPROVE_HOLD_MS).
constexpr uint32_t STOP_HOLD_MS = 1000;

// What kb_del erases.
enum class KbDel : uint8_t { Char, Word };
// What a tap on the backspace key does: below 0.27 a stroke on the 0x08 key (the daemon erases the
// last word); from 0.27 kb_del, one character, or the word when held KB_DEL_WORD_MS.
enum class KbBackspace : uint8_t { Stroke, Char, Word };
constexpr KbBackspace kbBackspace(const uint32_t heldMs, const uint32_t peerMinor) {
  return peerMinor < KB_EDIT_MINOR ? KbBackspace::Stroke
                                   : (heldMs >= KB_DEL_WORD_MS ? KbBackspace::Word : KbBackspace::Char);
}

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
  // Whether the last write went out whole (a BLE notify queue that stayed full drops it).
  virtual bool lastWriteOk() const { return true; }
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
  bool keys = false;  // the KEYS keyboard (feature_keys): a touch screen draws one
  // Firmware updates (feature_ota, ext/fw.cddl): claimed in feats_more, with the fw extension's
  // minor in caps.ext (15: whole images; 21: patches too).
  bool ota = false;
  uint8_t fwMinor = 15;
  // Power reports (feature_power, ext/power.cddl): claimed in feats_more.
  bool power = false;
  // The agent graph (feature_graph, ext/graph.cddl) and plan usage (feature_usage, ext/usage.cddl):
  // claimed in feats_more; each extension at the protocol minor.
  bool graph = false;
  bool usage = false;
};

// Plan usage (ext/usage.cddl, type 23): a full replacement; a window absent from the last message is
// unknown, never zero.
enum : uint8_t {
  USAGE_H5 = 1 << 0,
  USAGE_H5R = 1 << 1,
  USAGE_H5O = 1 << 2,
  USAGE_WK = 1 << 3,
  USAGE_WKR = 1 << 4,
  USAGE_WKO = 1 << 5
};
struct Usage {
  uint32_t rxMs = 0;                            // the device clock when it came; 0 with at = 0: none came
  uint32_t at = 0;                              // when the daemon read the figures (unix); 0 = no usage yet
  uint8_t has = 0;                              // USAGE_* bits
  uint8_t h5 = 0;                               // 5-hour window used, percent
  uint8_t wk = 0;                               // weekly window used, percent
  uint32_t h5r = 0, h5o = 0, wkr = 0, wko = 0;  // resets at / runs out at (unix)
};

// One session's agent graph (ext/graph.cddl, type 28): kept for the session last asked for.
struct Graph {
  uint32_t sid = 0;   // 0 = none yet
  uint32_t drop = 0;  // older calls of the turn not in nodes
  uint32_t gen = 0;
  uint8_t count = 0;  // nodes held
  uint8_t lanes = 0;  // la entries held
  bool hasGen = false;
  uint16_t nodes[GRAPH_MAX_NODES] = {};  // oldest first; bits 0-3 kind, 4-5 state, 6-8 lane, 9 fork, 10 merge
  uint8_t la[GRAPH_MAX_LANES] = {};      // per lane, the sub-agent's kind
};
inline uint8_t graphKind(const uint16_t node) { return node & 0x0F; }
inline uint8_t graphState(const uint16_t node) { return (node >> 4) & 0x03; }
inline uint8_t graphLane(const uint16_t node) { return (node >> 6) & 0x07; }
inline bool graphFork(const uint16_t node) { return (node >> 9) & 1; }
inline bool graphMerge(const uint16_t node) { return (node >> 10) & 1; }

// One power message (ext/power.cddl). Keys 0-14 go to a daemon of proto >= 0.19, the span keys from
// `hi` on only to one of >= 0.29.
struct PowerReport {
  uint32_t mv = 0, mvf = 0, vin = 0;
  bool chg = false, usb = false;
  uint32_t pct = 0, on = 0, dim = 0, off = 0, deep = 0, lk = 0, ble = 0, itvl = 0, seq = 0, nd = 0;
  uint32_t hi = 0, pnl = 0, lt = 0, ltp = 0, drf = 0, tch = 0, rd = 0, ag = 0, radio = 0, t = 0, boot = 0, rst = 0;
  bool bf = false;
  uint32_t mv0 = 0, pct0 = 0;
};

// What became of the last power report sent.
enum class PowerAck : uint8_t { Waiting, Ok, Refused };

enum class LinkState : uint8_t { Searching, Linked };

struct CmdOutcome {
  uint32_t id = 0;  // the cmd envelope id this answers; 0 = none yet
  bool ok = false;
  uint8_t err = 0;
  char msg[48] = {};
  uint8_t qi = KB_ERR_NONE;  // a refused answer: the question to turn to (proto 0.32); KB_ERR_NONE = none
};

// One full text fetched with cmd detail: an open request's (rid), or a session's last message
// (sid and lm, proto 0.18); or a request's review body fetched with cmd review (rid and rv, proto
// 0.30). One at a time: a new fetch replaces the old one.
struct Detail {
  uint32_t rid = 0;  // the request; 0 = none, or a last message
  uint8_t rv = 0;    // a review body: its kind (AL_REVIEW_KIND_*); 0 = the request's text or a message
  uint32_t sid = 0;  // a last message: its session; 0 = none
  uint32_t lm = 0;   // a last message: its id
  uint32_t total = 0;
  uint32_t len = 0;
  bool done = false;
  bool failed = false;
  // Why it failed when the daemon refused (a result err: stale, denied); KB_ERR_NONE otherwise.
  uint8_t err = KB_ERR_NONE;
  uint8_t resumes = 0;  // asks again after a missing chunk
  char text[DETAIL_MAX + 1] = {};

  bool isLastMessage(const uint32_t s, const uint32_t m) const { return rid == 0 && sid == s && lm == m && s != 0; }
  bool isReview(const uint32_t r) const { return rv != 0 && rid == r && r != 0; }
};

// A key of the keyboard as the device draws it: top-left rectangle in display px.
struct KeyRect {
  uint16_t cp = 0;
  int16_t x = 0;
  int16_t y = 0;
  uint16_t w = 0;
  uint16_t h = 0;
};

// A touch point of a stroke: display px and ms since touch-down.
struct StrokePoint {
  int16_t x = 0;
  int16_t y = 0;
  uint16_t ms = 0;
};

// The daemon's answer to one stroke.
struct KbCands {
  uint32_t kid = 0;
  uint32_t seq = 0;
  uint8_t count = 0;
  uint8_t typed = KB_ERR_NONE;        // index of the candidate now in the terminal; KB_ERR_NONE = none
  uint8_t err = KB_ERR_NONE;          // a result err (denied, unsupported, stale); KB_ERR_NONE = none
  char cands[KB_MAX_CANDS][25] = {};  // each ≤ 24 chars (ext/keys.cddl), cut on a UTF-8 boundary
  bool hasLine = false;               // carried `line` (proto 0.27): the latest one's is Link::kbLine()
  bool hasTl = false;                 // carried `tl` (proto 0.32)
  uint32_t tl = 0;                    // the whole composition's length in bytes
  uint32_t selOff = 0;                // the selected word (proto 0.32): byte offset and length;
  uint32_t selLen = 0;                // selLen 0 = no word selected
};

// One page of the composition (kb_text, proto 0.32), into a buffer the caller owns.
struct KbTextPage {
  enum class State : uint8_t { Idle, Waiting, Done, Failed };
  State state = State::Idle;
  uint32_t off = 0;  // where `text` starts in the composition
  uint32_t len = 0;  // bytes in the caller's buffer
  uint32_t tl = 0;
  uint32_t selOff = 0;
  uint32_t selLen = 0;
  uint8_t err = KB_ERR_NONE;
};

// A typed answer kept by the daemon (proto 0.32): the device keeps a preview for the form.
struct AnswerDraft {
  uint32_t rid = 0;
  uint8_t mask = 0;  // bit qi: question qi has a typed answer
  char preview[MAX_QUESTIONS][DRAFT_PREVIEW_MAX + 1] = {};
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
  // From the welcome: whether the daemon types into terminals (replies present: stop and typed
  // replies work), its time zone offset in minutes, and from its cfg (welcome and cfg messages):
  // the alert mode, quiet until (unix, 0 = none) and which finishes buzz (AL_DONE_BUZZ_*).
  bool repliesOffered() const { return welcomeReplies; }
  int16_t tzOffsetMin() const { return tzOff; }
  uint8_t alertMode() const { return alert; }
  uint32_t quietUntil() const { return quietUnix; }
  uint8_t doneBuzz() const { return doneBuzzMode; }
  // Plan usage and the graph: kept with their own counters, which move on each one that came (a
  // graph only when it changed); version() does not move for them.
  const Usage& usage() const { return use; }
  uint32_t usageVersion() const { return usageVer; }
  const Graph& graph() const { return grf; }
  uint32_t graphVersion() const { return graphVer; }
  uint32_t lastRxMs() const { return lastRx; }
  // The daemon's clock (unix seconds) from the welcome's time sync, run forward on the device
  // clock; 0 before a welcome.
  uint32_t unixNow() const { return syncUnix ? syncUnix + (now - syncMs) / 1000 : 0; }
  // The last time sync itself: the daemon's unix s and the device's ms clock when its welcome came.
  // False before a welcome.
  bool timeSync(uint32_t& unix, uint32_t& atMs) const {
    if (!syncUnix) return false;
    unix = syncUnix;
    atMs = syncMs;
    return true;
  }
  // Bumped when something the screens show may have changed; not by session tool, tst, sub, ctx, n,
  // ok or t0 alone, nor by a request re-sent unchanged, nor by usage or a graph (their own counters).
  uint32_t version() const { return ver; }
  uint32_t badFrames() const { return bad; }
  // Welcomes received: a screen that opened something on the daemon (the keyboard) re-opens it
  // after a re-handshake.
  uint32_t welcomeCount() const { return welcomes; }

  // Commands; each returns the envelope id, or 0 when it was not sent (unknown request, hold too
  // short, not linked).
  uint32_t approve(uint32_t rid, uint32_t holdMs);
  // Approve and save the request's standing rule.
  uint32_t approveRule(uint32_t rid, uint32_t holdMs);
  uint32_t deny(uint32_t rid);
  uint32_t reply(uint32_t rid, uint8_t option, uint32_t holdMs);
  // picks: an option bitmask per question; typed: bit qi answers question qi with its draft (only to
  // a daemon >= 0.32, and only where the device holds a draft).
  uint32_t answer(uint32_t rid, const uint8_t* picks, size_t count, uint32_t holdMs, uint8_t typed = 0);
  uint32_t focus(uint32_t sid, uint32_t rid);
  uint32_t ack(uint32_t sid);
  // Starts fetching the full text of `rid` into detail().
  uint32_t fetchDetail(uint32_t rid);
  // Starts fetching session `sid`'s last message (its current lm) into detail(): cmd detail
  // without a rid. Chunks of another session or message are dropped; a missing chunk is asked for
  // again; a new lm mid-fetch restarts it (lm 0: fails as stale). 0 when not sent.
  uint32_t fetchLastMessage(uint32_t sid);
  // Starts fetching request `rid`'s review body into detail() (cmd review from byte 0): only a
  // request with rv, to a daemon of proto >= 0.30. Chunks carry rv; a chunk without it is not
  // taken for a review, nor one with it for a text.
  uint32_t fetchReview(uint32_t rid);
  // Asks for session `sid`'s agent graph (cmd graph); the answer replaces graph(). Only to a daemon
  // of proto >= 0.22, and only when this device claims the graph.
  uint32_t fetchGraph(uint32_t sid);

  // Session follow (proto 0.34). The user opened or picked session `sid` on this device: cmd view,
  // so the other devices follow. Only to a daemon >= 0.34, and not for the session the daemon
  // already holds as the selection (a jump made for a sel is one; no echo). 0 when not sent.
  uint32_t view(uint32_t sid);
  // The session another device selected (the last sel) that this one has yet to jump to; 0 for
  // none. A sel for a session that is not here yet waits until it is. A screen jumps to it without
  // calling view(), then calls followDone(). The user's own view() drops a waiting one.
  uint32_t followPending() const { return follow; }
  void followDone() { follow = 0; }
  // Curating (proto 0.36): the user drops the sessions at rest from this device's list (tidy), drops
  // one session (evict) or brings all dropped ones back (restore). Only to a daemon >= 0.36, and not
  // the same command within CURATE_GAP_MS of the last one. 0 when not sent.
  bool curateOffered() const { return minor >= CURATE_MINOR; }
  uint32_t tidy();
  uint32_t evict(uint32_t sid);
  uint32_t restore();

  // Session commands (Folio). Stop the running turn and run a finished job again take a hold of at
  // least STOP_HOLD_MS.
  uint32_t cancel(uint32_t sid, uint32_t holdMs);
  uint32_t rerun(uint32_t sid, uint32_t holdMs);
  uint32_t snooze(uint32_t sid, uint32_t minutes);
  uint32_t notifyDone(uint32_t sid, bool on);
  // Drops the session's queued message; 0 when the model holds none for it.
  uint32_t unqueue(uint32_t sid);
  // Types the session's suggested reply `index` (session.rp) and Enter: cmd type with arg
  // SESSION_REPLY_BASE + index. 0 for an index past the replies held.
  uint32_t typeReply(uint32_t sid, uint8_t index);

  // The keyboard (proto 0.7, feature_keys). Offered when the welcome said keys.
  bool keysOffered() const { return welcomeKeys; }
  // kb_start: opens (or, with the same kid, re-lays out) the keyboard for session `sid`. Its
  // kb_cands are kept from then until kbEnd.
  uint32_t kbStart(uint32_t kid, uint32_t sid, const KeyRect* keys, size_t count);
  // An answer keyboard (proto 0.32): composes the draft for question `qi` of request `rid`. 0 (not
  // sent) to an older daemon or for a question that takes no typed answer.
  uint32_t kbStartAnswer(uint32_t kid, uint32_t rid, uint8_t qi, const KeyRect* keys, size_t count);
  // The open keyboard composes an answer (its send key is Done, without a hold).
  bool kbAnswering() const { return kbOpenKid != 0 && kbAnsRid != 0; }
  // Typed answers the daemon holds for `rid`; nullptr when none.
  const AnswerDraft* answerDraft(uint32_t rid) const { return rid != 0 && draft.rid == rid ? &draft : nullptr; }
  uint32_t kbStroke(uint32_t seq, const StrokePoint* pts, size_t count);
  uint32_t kbPick(uint8_t index);
  // One character needs a daemon with proto ≥ 0.27 (0, not sent, below: an older one would erase
  // the word); the word is arg 0 there and no arg below.
  uint32_t kbDel(KbDel what);
  // The daemon takes kb_del arg 1 and sends kb_cands.line (proto ≥ 0.27).
  bool kbEditing() const { return minor >= KB_EDIT_MINOR; }
  // 0 (not sent) under KB_SEND_HOLD_MS; an answer keyboard's Done needs no hold.
  uint32_t kbSend(uint32_t holdMs);
  // Proto 0.32: select the word at byte `off` of the composition (kb_sel), or clear the selection
  // (off < 0). 0 (not sent) to an older daemon.
  bool kbSelecting() const { return minor >= KB_SEL_MINOR; }
  uint32_t kbSel(int64_t off);
  // Proto 0.32: fetch the composition from byte `off` into `buf` (cmd kb_text); kbTextPage() follows
  // the answer. The buffer must stay valid until the page is Done or Failed, or kbTextRelease().
  uint32_t kbText(uint32_t off, char* buf, size_t cap);
  const KbTextPage& kbTextPage() const { return kbPage; }
  void kbTextRelease();
  // Closes the keyboard; `erase` asks the daemon to erase what it typed and did not send.
  uint32_t kbEnd(bool erase);
  uint32_t kbKid() const { return kbOpenKid; }
  // kb_cands received for the open keyboard, counted from kbStart; each kept until
  // KB_CANDS_RING newer ones arrive (kbCands returns nullptr then, or for one not yet here).
  uint32_t kbCandsReceived() const { return kbCandsN; }
  const KbCands* kbCands(uint32_t index) const;
  // The composed text from the latest kb_cands when it carried `line` (its last ≤ KB_LINE_MAX
  // bytes); nullptr when the latest had none (a daemon below 0.27) or none came yet.
  const char* kbLine() const;
  // Quick-reply tiles of the open keyboard (proto 0.28): their glyph ids, in drawing order. The
  // device keeps only the ids; the daemon keeps the text a tile puts into the line.
  uint8_t kbTileCount() const { return kbTilesN; }
  const char* kbTile(const uint8_t index) const { return index < kbTilesN ? kbTileIds[index] : ""; }
  // cmd kb_reply: tile `index` into the line (0, not sent, for a tile the daemon did not send).
  uint32_t kbReply(uint8_t index);

  static uint32_t ruleHash(const char* rule, uint8_t scope, bool wide);

  // Power report: the envelope id, or 0 when not sent (not linked, a daemon below 0.19, or the port
  // dropped it). A daemon of >= 0.29 answers it (powerAck); an older one answers nothing.
  uint32_t sendPower(const PowerReport& r);
  bool powerAnswered() const { return minor >= POWER_SPAN_MINOR; }
  // The answer to report `id` (the last one sent): Waiting until the daemon's result comes.
  PowerAck powerAck(uint32_t id) const { return id == powerId ? powerState : PowerAck::Waiting; }

  // Firmware update (ext/fw.cddl): fw_begin and fw_chunk go to `handler` (none: ignored), and so do
  // the welcome and the link's loss. Kept across reset().
  void setFwHandler(FwHandler* handler) { fwHandler = handler; }
  // fw_ack; false when not linked or not sent. `win` is the chunks the daemon may keep unanswered;
  // 0 omits key 3.
  bool sendFwAck(FwStatus st, uint32_t next, const char* msg, uint32_t re, uint8_t win = 0);

 private:
  static void onFrame(const uint8_t* payload, size_t len, void* ctx);
  static void onLine(const char* line, size_t len, void* ctx);
  static void onBad(void* ctx);

  void handleFrame(const uint8_t* payload, size_t len);
  void sendHello();
  void sendPong(uint32_t re);
  void sendPing();
  uint32_t curate(uint8_t op, uint32_t sid);
  uint32_t sendCmd(uint8_t op, uint32_t sid, uint32_t rid, int64_t arg, uint32_t holdMs, uint32_t rh,
                   const uint8_t* picks, size_t pickCount, uint8_t typed = 0);
  bool sendEnvelope(uint8_t type, const uint8_t* body, size_t bodyLen, uint32_t re, uint32_t& idOut);
  void requestResync();
  void changed() { ++ver; }

  bool decodeWelcome(const uint8_t* body, size_t len);
  // device_cfg (welcome key 3 and the cfg message): keys present replace, absent ones stay.
  bool decodeCfg(CborReader& r);
  bool decodeUsage(const uint8_t* body, size_t len);
  bool decodeGraph(const uint8_t* body, size_t len);
  void decodeSel(const uint8_t* body, size_t len);
  bool decodeSnapshot(const uint8_t* body, size_t len);
  bool decodeSession(const uint8_t* body, size_t len, bool full);
  bool decodeAttention(const uint8_t* body, size_t len);
  bool decodeDetail(const uint8_t* body, size_t len);
  bool decodeResult(const uint8_t* body, size_t len, uint32_t re);
  bool decodeKbCands(const uint8_t* body, size_t len);
  bool decodeKbReplies(const uint8_t* body, size_t len);
  void decodeFwBegin(const uint8_t* body, size_t len, uint32_t id);
  void decodeFwChunk(const uint8_t* body, size_t len, uint32_t id);
  // Asks for the last message from det.len (a first ask or a resume).
  void askLastMessage();
  uint32_t sendKbCmd(uint8_t op, int64_t arg, uint32_t holdMs);
  bool decodeKbText(const uint8_t* body, size_t len);
  uint32_t kbStartWith(uint32_t kid, uint32_t sid, uint32_t rid, uint8_t qi, const KeyRect* keys, size_t count);
  void closeKeyboard();
  void keepDraft();

  LinkPort& port;
  LinkConfig cfg;
  Model mdl;
  Detail det;
  CmdOutcome outcome;
  uint32_t detailCmdId = 0;
  bool welcomeKeys = false;
  bool welcomeReplies = false;
  uint8_t alert = AL_ALERT_MODE_FULL;
  uint8_t doneBuzzMode = AL_DONE_BUZZ_ARMED;
  int16_t tzOff = 0;
  uint32_t quietUnix = 0;
  Usage use;
  uint32_t usageVer = 0;
  Graph grf;
  uint32_t graphAsked = 0;  // the session whose graph was asked for last
  uint32_t graphVer = 0;
  uint32_t kbOpenKid = 0;
  uint32_t kbSid = 0;
  uint32_t kbCandsN = 0;
  KbCands kbRing[KB_CANDS_RING];
  char kbLineText[KB_LINE_MAX + 1] = {};  // only the latest kb_cands' line is kept
  uint8_t kbTilesN = 0;
  uint32_t kbAnsRid = 0;  // an answer keyboard: its request and question
  uint8_t kbAnsQi = 0;
  uint32_t kbDoneId = 0;  // an answer keyboard's kb_send, until its result
  AnswerDraft draft;      // one request's typed answers at a time
  KbTextPage kbPage;
  uint32_t kbTextId = 0;
  char* kbTextBuf = nullptr;
  size_t kbTextCap = 0;
  char kbTileIds[KB_MAX_TILES][KB_TILE_ID_MAX + 1] = {};  // 104 B: the open keyboard's tiles
  FwHandler* fwHandler = nullptr;
  uint32_t powerId = 0;  // the last power report sent
  PowerAck powerState = PowerAck::Waiting;

  uint8_t chunkBuf[MAX_CHUNK];
  char lineBuf[256];
  uint8_t txPayload[TX_PAYLOAD_MAX];  // one envelope being sent (a member: a stroke is 1.2 KB)
  uint8_t txBuf[cobsMaxEncoded(TX_PAYLOAD_MAX) + 2];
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
  uint32_t selected = 0;   // the daemon's selection as this device knows it (the last sel or view)
  uint32_t follow = 0;     // a sel still to jump to
  uint32_t curateAt = 0;   // the last curating command (ms)
  uint32_t curateSid = 0;  // its sid (evict)
  uint8_t curateOp = 0;    // its op; 0: none sent on this link
  uint8_t privacyLevel = AL_PRIVACY_PREVIEW;
  char host[33] = {};
  uint32_t syncUnix = 0;
  uint32_t syncMs = 0;
  uint32_t ver = 1;
  uint32_t bad = 0;
  uint32_t welcomes = 0;
  uint32_t finishes = 0;  // sessions seen entering done / error (Session::finished)
};

}  // namespace agentlink

#include "AgentLink/Link.h"

#include <cstring>

#include "AgentLink/Cbor.h"
#include "AgentLink/Repaint.h"

namespace agentlink {

namespace {
// Envelope keys.
constexpr uint64_t K_T = 0, K_ID = 1, K_RE = 2, K_BODY = 3;
// Extension keys (protocol/ext/keys.cddl): message types not in the base names.
constexpr uint8_t MT_KB_START = 20;
constexpr uint8_t MT_KB_STROKE = 21;
constexpr uint8_t MT_KB_CANDS = 22;
constexpr uint8_t MT_KB_REPLIES = 32;  // proto 0.28
constexpr uint8_t MT_KB_TEXT = 33;     // proto 0.32
// protocol/ext/fw.cddl.
constexpr uint8_t MT_FW_BEGIN = 24;
constexpr uint8_t MT_FW_CHUNK = 25;
constexpr uint8_t MT_FW_ACK = 26;
// protocol/ext/power.cddl.
constexpr uint8_t MT_POWER = 27;
// protocol/ext/usage.cddl and graph.cddl.
constexpr uint8_t MT_USAGE = 23;
constexpr uint8_t MT_GRAPH = 28;
// A full OTA window of chunks must drain in one pass, or acking them waits extra ticks for no
// reason; OTA_PENDING_MAX is the daemon's own cap on what it will send unanswered.
constexpr int FRAMES_PER_TICK = OTA_PENDING_MAX;

// Presence bits for a session delta.
enum : uint32_t {
  P_AGENT = 1 << 0,
  P_STATE = 1 << 1,
  P_SUB = 1 << 2,
  P_REPO = 1 << 3,
  P_TOOL = 1 << 4,
  P_TST = 1 << 5,
  P_SUM = 1 << 6,
  P_HN = 1 << 7,
  P_Q = 1 << 8,
  P_CTX = 1 << 9,
  P_N = 1 << 10,
  P_LM = 1 << 11,
  P_LL = 1 << 12,
  P_LP = 1 << 13,
  P_SEEN = 1 << 14,
  P_HUSH = 1 << 15,
  P_BR = 1 << 16,
  P_T0 = 1 << 17,
  P_SNZ = 1 << 18,
  P_NTF = 1 << 19,
  P_OK = 1 << 20,
  P_RP = 1 << 21,
  P_ETA = 1 << 22,
  P_EXIT = 1 << 23,
  P_MDL = 1 << 24,
  P_PM = 1 << 25,
  P_PR = 1 << 26,
  P_PRS = 1 << 27,
  P_QD = 1 << 28,
  P_TURN = 1u << 29,  // any of keys 30-34: the turn's figures, replaced whole
  P_ER = 1u << 30,
};

uint8_t small8(const uint64_t v) { return static_cast<uint8_t>(v > 255 ? 255 : v); }

void putLe16(uint8_t* p, const uint16_t v) {
  p[0] = static_cast<uint8_t>(v & 0xFF);
  p[1] = static_cast<uint8_t>(v >> 8);
}

bool readSmall(CborReader& r, uint32_t& out) {
  uint64_t v;
  if (!r.readUint(v)) return false;
  out = v > 0xFFFFFFFFull ? 0xFFFFFFFFu : static_cast<uint32_t>(v);
  return true;
}

bool readTextInto(CborReader& r, char* dst, const size_t cap) {
  const char* s;
  size_t n;
  if (!r.readText(s, n)) return false;
  copyText(dst, cap, s, n);
  return true;
}

// The end of a text, its last cap - 1 bytes at most, starting on a UTF-8 character boundary.
// kb_cands.sel / kb_text.sel: [off, len]; anything else is no selection.
bool readSel(CborReader& r, uint32_t& off, uint32_t& len) {
  size_t count;
  if (!r.readArray(count)) return false;
  uint64_t v[2] = {};
  for (size_t k = 0; k < count; ++k) {
    if (k < 2) {
      if (!r.readUint(v[k])) return false;
    } else if (!r.skip()) {
      return false;
    }
  }
  const bool sane = count == 2 && v[0] <= UINT32_MAX && v[1] <= UINT32_MAX;
  off = sane ? static_cast<uint32_t>(v[0]) : 0;
  len = sane ? static_cast<uint32_t>(v[1]) : 0;
  return true;
}

void copyTail(char* dst, const size_t cap, const char* src, const size_t len) {
  size_t start = len > cap - 1 ? len - (cap - 1) : 0;
  while (start < len && (static_cast<uint8_t>(src[start]) & 0xC0) == 0x80) ++start;
  copyText(dst, cap, src + start, len - start);
}

bool decodeQuestion(CborReader& r, Question& q) {
  size_t n;
  if (!r.readMap(n)) return false;
  for (size_t i = 0; i < n; ++i) {
    uint64_t key;
    if (!r.readUint(key)) return false;
    bool ok;
    switch (key) {
      case 0:
        ok = readTextInto(r, q.header, sizeof(q.header));
        break;
      case 1:
        ok = readTextInto(r, q.text, sizeof(q.text));
        break;
      case 2: {
        size_t count;
        ok = r.readArray(count);
        for (size_t k = 0; ok && k < count; ++k) {
          if (k >= MAX_QUESTION_OPTS) {
            ok = r.skip();
            continue;
          }
          size_t fields;
          ok = r.readMap(fields);
          for (size_t f = 0; ok && f < fields; ++f) {
            uint64_t fk;
            ok = r.readUint(fk);
            if (!ok) break;
            if (fk == 0) {
              ok = readTextInto(r, q.opts[k], sizeof(q.opts[k]));
            } else if (fk == 1) {
              ok = readTextInto(r, q.descs[k], sizeof(q.descs[k]));
            } else {
              ok = r.skip();
            }
          }
          if (ok) q.optCount = static_cast<uint8_t>(k + 1);
        }
        break;
      }
      case 3:
        ok = r.readBool(q.multi);
        break;
      case 4: {  // qk (proto 0.32); an unknown kind is a choice
        uint64_t v;
        ok = r.readUint(v);
        q.kind = v <= static_cast<uint64_t>(QuestionKind::Number) ? static_cast<QuestionKind>(v) : QuestionKind::Choice;
        break;
      }
      case 5: {  // df
        uint64_t v;
        ok = r.readUint(v);
        q.defPicks = static_cast<uint8_t>(v);
        break;
      }
      case 6:  // dt
        ok = readTextInto(r, q.defText, sizeof(q.defText));
        break;
      case 7:  // ot
        ok = r.readBool(q.other);
        break;
      default:
        ok = r.skip();
    }
    if (!ok) return false;
  }
  // Options the model dropped cannot be picked by default.
  q.defPicks &= static_cast<uint8_t>((1u << q.optCount) - 1);
  return true;
}
}  // namespace

Link::Link(LinkPort& port, const LinkConfig& config)
    : port(port), cfg(config), demux(chunkBuf, sizeof(chunkBuf), lineBuf, sizeof(lineBuf)) {
  demux.setHandlers(&Link::onFrame, &Link::onLine, &Link::onBad, this);
}

void Link::onFrame(const uint8_t* payload, const size_t len, void* ctx) {
  static_cast<Link*>(ctx)->handleFrame(payload, len);
}

void Link::onLine(const char* line, const size_t len, void* ctx) {
  auto* self = static_cast<Link*>(ctx);
  if (self->lineFn) self->lineFn(line, len, self->lineCtx);
}

void Link::onBad(void* ctx) {
  auto* self = static_cast<Link*>(ctx);
  ++self->bad;
  // Lost bytes may have taken a state change with them: ask for a fresh welcome and snapshot.
  if (self->linkState == LinkState::Linked) self->requestResync();
}

void Link::reset() {
  demux.reset();
  linkState = LinkState::Searching;
  helloSent = false;
  idlePings = 0;
  resyncWanted = false;
  mdl.clear();
  det = Detail{};
  outcome = CmdOutcome{};
  host[0] = '\0';
  minor = 0;
  selected = 0;
  follow = 0;
  curateOp = 0;
  welcomeKeys = false;
  welcomeReplies = false;
  kbOpenKid = 0;
  kbSid = 0;
  kbCandsN = 0;
  kbLineText[0] = '\0';
  kbTilesN = 0;
  kbAnsRid = 0;
  kbDoneId = 0;
  kbTextRelease();
  use = Usage{};
  ++usageVer;
  grf = Graph{};
  graphAsked = 0;
  ++graphVer;
  if (fwHandler) fwHandler->fwLinked(false, now);
  changed();
}

void Link::feed(const uint8_t* data, const size_t len, const uint32_t nowMs) {
  now = nowMs;
  demux.feed(data, len);
}

void Link::tick(const uint32_t nowMs) {
  now = nowMs;
  if (port.messageFramed()) {
    // Whole envelopes; chunkBuf (the COBS chunk, unused here) holds one. Bounded per pass.
    for (int i = 0; i < FRAMES_PER_TICK; ++i) {
      const size_t n = port.read(chunkBuf, MAX_PAYLOAD);
      if (n == 0) break;
      handleFrame(chunkBuf, n);
    }
    if (port.takeLoss()) onBad(this);
  } else {
    uint8_t buf[128];
    // Bounded per pass so a flood cannot starve the main loop; the port buffers the rest.
    for (int i = 0; i < 64; ++i) {
      const size_t n = port.read(buf, sizeof(buf));
      if (n == 0) break;
      demux.feed(buf, n);
    }
  }
  if (linkState == LinkState::Linked) {
    const uint32_t quiet = now - lastRx;
    bool lost;
    if (port.messageFramed()) {
      // No daemon pings here: ask, and count the link lost only when the pings go unanswered.
      lost = quiet >= IDLE_PING_MS * (IDLE_PINGS_LOST + 1u);
      if (!lost && idlePings < IDLE_PINGS_LOST && quiet >= IDLE_PING_MS * (idlePings + 1u)) {
        ++idlePings;
        sendPing();
      }
    } else {
      lost = quiet >= SILENCE_REHELLO_MS;
    }
    if (lost) {
      linkState = LinkState::Searching;
      helloSent = false;
      if (fwHandler) fwHandler->fwLinked(false, now);
      changed();
    }
  }
  if (linkState == LinkState::Searching) {
    if (!helloSent || now - lastHello >= HELLO_RETRY_MS) sendHello();
  } else if (resyncWanted && now - lastResync >= MIN_RESYNC_GAP_MS) {
    resyncWanted = false;
    lastResync = now;
    sendHello();
  }
}

void Link::requestResync() { resyncWanted = true; }

bool Link::sendEnvelope(const uint8_t type, const uint8_t* body, const size_t bodyLen, const uint32_t re,
                        uint32_t& idOut) {
  uint8_t* const payload = txPayload;
  CborWriter w(payload, sizeof(txPayload));
  const uint32_t id = nextId++;
  w.map(re ? 4 : 3);
  w.uint(K_T);
  w.uint(type);
  w.uint(K_ID);
  w.uint(id);
  if (re) {
    w.uint(K_RE);
    w.uint(re);
  }
  w.uint(K_BODY);
  if (!w.ok() || w.size() + bodyLen > sizeof(txPayload)) return false;
  memcpy(payload + w.size(), body, bodyLen);
  if (port.messageFramed()) {
    port.write(payload, w.size() + bodyLen);
    idOut = id;
    return true;
  }
  const size_t n = encodeFrame(payload, w.size() + bodyLen, txBuf, sizeof(txBuf));
  if (n == 0) return false;
  port.write(txBuf, n);
  idOut = id;
  return true;
}

void writeTextCaps(CborWriter& w, const uint8_t cs, const uint16_t (&limits)[TC_FIELDS]) {
  size_t n = 1;
  for (int i = 0; i < TC_FIELDS; ++i) n += limits[i] != TC_DEFAULT[i] ? 1 : 0;
  w.map(n);
  w.uint(0);
  w.uint(cs);
  for (int i = 0; i < TC_FIELDS; ++i) {
    if (limits[i] == TC_DEFAULT[i]) continue;
    w.uint(i + 1);
    w.uint(limits[i]);
  }
}

void Link::sendHello() {
  uint8_t body[256];
  CborWriter w(body, sizeof(body));
  w.map(3);
  w.uint(0);  // proto
  w.array(2);
  w.uint(PROTO_MAJOR);
  w.uint(PROTO_MINOR);
  w.uint(1);  // dev
  w.map(4);
  w.uint(0);
  w.uint(AL_DEVICE_CLASS_DESK);
  w.uint(1);
  w.text(cfg.board);
  w.uint(2);
  w.text(cfg.fw);
  w.uint(3);
  w.bytes(cfg.uid, sizeof(cfg.uid));
  w.uint(2);  // caps
  const size_t more = (cfg.ota ? 1 : 0) + (cfg.power ? 1 : 0) + (cfg.graph ? 1 : 0) + (cfg.usage ? 1 : 0);
  w.map((cfg.dispW ? 9 : 8) + (cfg.ota ? 1 : 0) + (more ? 1 : 0) + 2);
  if (cfg.dispW) {
    w.uint(0);
    w.map(4);
    w.uint(0);
    w.uint(AL_DISP_SHAPE_RECT);
    w.uint(1);
    w.uint(cfg.dispW);
    w.uint(2);
    w.uint(cfg.dispH);
    w.uint(3);
    w.boolean(false);
  }
  w.uint(1);  // input
  w.array(cfg.touch ? 2 : 1);
  if (cfg.touch) w.uint(AL_INPUT_KIND_TOUCH);
  w.uint(AL_INPUT_KIND_BTN);
  w.uint(2);
  w.uint(cfg.nbtn);
  w.uint(3);  // haptic
  w.boolean(false);
  w.uint(4);  // speaker
  w.boolean(false);
  w.uint(5);  // mic
  w.boolean(false);
  w.uint(6);
  w.boolean(cfg.battery);
  w.uint(7);  // max_msg
  w.uint(MAX_PAYLOAD);
  w.uint(8);  // feats: what the screens implement
  w.array(cfg.keys ? 5 : 4);
  w.uint(AL_FEATURE_FOCUS);
  w.uint(AL_FEATURE_ACK);
  w.uint(AL_FEATURE_APPROVE);
  w.uint(AL_FEATURE_REPLY);
  if (cfg.keys) w.uint(AL_FEATURE_KEYS);  // 8: inside feats' 0..8, gated by proto >= 0.7 (we say 0.27)
  if (cfg.ota) {
    // ext {fw: minor}: the fw extension this device speaks (15 whole images, 21 patches too); the
    // flag itself is 9, so it goes in feats_more (PROTO-13b), which a daemon from 0.26 gates on.
    w.uint(9);
    w.map(1);
    w.text("fw");
    w.uint(cfg.fwMinor);
  }
  if (more) {
    // feats_more, ascending: ota (9), power (10), graph (12), usage (13); power, graph and usage are
    // at the protocol minor.
    w.uint(10);
    w.array(more);
    if (cfg.ota) w.uint(AL_FEATURE_OTA);
    if (cfg.power) w.uint(AL_FEATURE_POWER);
    if (cfg.graph) w.uint(AL_FEATURE_GRAPH);
    if (cfg.usage) w.uint(AL_FEATURE_USAGE);
  }
  w.uint(11);  // ql (proto 0.32): the questions and options per question the model keeps
  w.array(2);
  w.uint(MAX_QUESTIONS);
  w.uint(MAX_QUESTION_OPTS);
  w.uint(12);  // tc (proto 0.33): the charset and the text limits the model keeps
  writeTextCaps(w, TC_CHARSET, TC_LIMIT);
  if (!w.ok()) return;
  uint32_t id;
  sendEnvelope(AL_MT_HELLO, body, w.size(), 0, id);
  helloSent = true;
  lastHello = now;
}

uint32_t Link::sendPower(const PowerReport& r) {
  if (linkState != LinkState::Linked || minor < POWER_MINOR) return 0;
  const bool span = minor >= POWER_SPAN_MINOR;
  uint8_t body[192];
  CborWriter w(body, sizeof(body));
  w.map(span ? 30 : 15);  // keys in ascending order (PROTO-15)
  const uint32_t base[] = {r.mv, r.mvf, r.vin};
  for (uint8_t k = 0; k < 3; ++k) {
    w.uint(k);
    w.uint(base[k]);
  }
  w.uint(3);
  w.boolean(r.chg);
  w.uint(4);
  w.boolean(r.usb);
  const uint32_t times[] = {r.pct, r.on, r.dim, r.off, r.deep, r.lk, r.ble, r.itvl, r.seq, r.nd};
  for (uint8_t k = 0; k < 10; ++k) {
    w.uint(5u + k);
    w.uint(times[k]);
  }
  if (span) {
    const uint32_t more[] = {r.hi, r.pnl, r.lt, r.ltp, r.drf, r.tch, r.rd, r.ag, r.radio, r.t, r.boot, r.rst};
    for (uint8_t k = 0; k < 12; ++k) {
      w.uint(15u + k);
      w.uint(more[k]);
    }
    w.uint(27);
    w.boolean(r.bf);
    w.uint(28);
    w.uint(r.mv0);
    w.uint(29);
    w.uint(r.pct0);
  }
  if (!w.ok()) return 0;
  uint32_t id = 0;
  if (!sendEnvelope(MT_POWER, body, w.size(), 0, id) || !port.lastWriteOk()) return 0;
  powerId = id;
  powerState = PowerAck::Waiting;
  return id;
}

void Link::sendPing() {
  const uint8_t empty = 0xA0;
  uint32_t id;
  sendEnvelope(AL_MT_PING, &empty, 1, 0, id);
}

void Link::sendPong(const uint32_t re) {
  const uint8_t empty = 0xA0;
  uint32_t id;
  sendEnvelope(AL_MT_PONG, &empty, 1, re, id);
}

uint32_t Link::sendCmd(const uint8_t op, const uint32_t sid, const uint32_t rid, const int64_t arg,
                       const uint32_t holdMs, const uint32_t rh, const uint8_t* picks, const size_t pickCount,
                       const uint8_t typed) {
  if (linkState != LinkState::Linked) return 0;
  uint8_t body[96];
  CborWriter w(body, sizeof(body));
  const size_t keys = 1 + (sid ? 1 : 0) + (rid ? 1 : 0) + (arg >= 0 ? 1 : 0) + (holdMs ? 1 : 0) + (rh ? 1 : 0) +
                      (pickCount ? (typed ? 1 : 2) : 0) + (typed ? 1 : 0);
  w.map(keys);
  w.uint(0);
  w.uint(op);
  if (sid) {
    w.uint(1);
    w.uint(sid);
  }
  if (rid) {
    w.uint(2);
    w.uint(rid);
  }
  if (arg >= 0) {
    w.uint(3);
    w.uint(static_cast<uint64_t>(arg));
  }
  if (holdMs) {
    w.uint(4);
    w.uint(holdMs);
  }
  if (rh) {
    w.uint(5);
    w.uint(rh);
  }
  if (pickCount) {
    w.uint(7);
    w.array(pickCount);
    for (size_t i = 0; i < pickCount; ++i) w.uint(picks[i]);
    // aids: no dictated answers (left out beside tx, as core's cmd_answer_typed has it)
    if (!typed) {
      w.uint(8);
      w.array(pickCount);
      for (size_t i = 0; i < pickCount; ++i) w.uint(0);
    }
  }
  if (typed) {
    w.uint(10);  // tx (proto 0.32): the questions answered by their typed drafts
    w.uint(typed);
  }
  if (!w.ok()) return 0;
  uint32_t id = 0;
  if (!sendEnvelope(AL_MT_CMD, body, w.size(), 0, id)) return 0;
  return id;
}

uint32_t Link::approve(const uint32_t rid, const uint32_t holdMs) {
  const Attention* a = mdl.attentionFor(rid);
  if (!a || holdMs < APPROVE_HOLD_MS) return 0;
  return sendCmd(AL_CMD_OP_APPROVE, a->sid, rid, -1, holdMs, 0, nullptr, 0);
}

uint32_t Link::approveRule(const uint32_t rid, const uint32_t holdMs) {
  const Attention* a = mdl.attentionFor(rid);
  if (!a || !a->hasRule || holdMs < GRANT_HOLD_MS) return 0;
  return sendCmd(AL_CMD_OP_APPROVE, a->sid, rid, -1, holdMs, ruleHash(a->rule, a->ruleScope, a->ruleWide), nullptr, 0);
}

uint32_t Link::deny(const uint32_t rid) {
  const Attention* a = mdl.attentionFor(rid);
  if (!a) return 0;
  return sendCmd(AL_CMD_OP_DENY, a->sid, rid, -1, 0, 0, nullptr, 0);
}

uint32_t Link::reply(const uint32_t rid, const uint8_t option, const uint32_t holdMs) {
  const Attention* a = mdl.attentionFor(rid);
  if (!a || option >= a->optCount) return 0;
  // A granting option is approve-class: the daemon wants a hold; the device asks the grant hold.
  if ((a->grantMask & (1u << option)) != 0 && holdMs < GRANT_HOLD_MS) return 0;
  return sendCmd(AL_CMD_OP_REPLY, a->sid, rid, option, holdMs, 0, nullptr, 0);
}

uint32_t Link::answer(const uint32_t rid, const uint8_t* picks, const size_t count, const uint32_t holdMs,
                      const uint8_t typed) {
  const Attention* a = mdl.attentionFor(rid);
  if (!a || count == 0 || count != a->questionCount || holdMs < APPROVE_HOLD_MS) return 0;
  if (typed) {
    // Only drafts the daemon holds, and never with a pick on the same question.
    const AnswerDraft* d = answerDraft(rid);
    if (minor < QUESTIONS_MINOR || !d || (typed & ~d->mask) != 0 || (typed >> count) != 0) return 0;
    for (size_t i = 0; i < count; ++i) {
      if ((typed & (1u << i)) && picks[i] != 0) return 0;
    }
  }
  return sendCmd(AL_CMD_OP_ANSWER, a->sid, rid, -1, holdMs, 0, picks, count, typed);
}

uint32_t Link::focus(const uint32_t sid, const uint32_t rid) {
  return sendCmd(AL_CMD_OP_FOCUS, sid, rid, -1, 0, 0, nullptr, 0);
}

uint32_t Link::ack(const uint32_t sid) { return sendCmd(AL_CMD_OP_ACK, sid, 0, -1, 0, 0, nullptr, 0); }

uint32_t Link::fetchDetail(const uint32_t rid) {
  const Attention* a = mdl.attentionFor(rid);
  if (!a) return 0;
  det = Detail{};
  det.rid = rid;
  detailCmdId = sendCmd(AL_CMD_OP_DETAIL, a->sid, rid, 0, 0, 0, nullptr, 0);
  if (!detailCmdId) det.failed = true;
  changed();
  return detailCmdId;
}

uint32_t Link::fetchLastMessage(const uint32_t sid) {
  const Session* s = mdl.sessionFor(sid, false, 0);
  if (!s || s->lm == 0) return 0;
  det = Detail{};
  det.sid = sid;
  det.lm = s->lm;
  askLastMessage();
  changed();
  return detailCmdId;
}

uint32_t Link::fetchReview(const uint32_t rid) {
  const Attention* a = mdl.attentionFor(rid);
  // An older daemon does not know the op; a request without rv has no body to send.
  if (!a || a->rv == 0 || minor < REVIEW_MINOR) return 0;
  det = Detail{};
  det.rid = rid;
  det.rv = a->rv;
  detailCmdId = sendCmd(AL_CMD_OP_REVIEW, a->sid, rid, 0, 0, 0, nullptr, 0);
  if (!detailCmdId) det.failed = true;
  changed();
  return detailCmdId;
}

uint32_t Link::fetchGraph(const uint32_t sid) {
  if (sid == 0 || !cfg.graph || minor < GRAPH_MINOR) return 0;
  const uint32_t id = sendCmd(AL_CMD_OP_GRAPH, sid, 0, -1, 0, 0, nullptr, 0);
  if (id) graphAsked = sid;
  return id;
}

uint32_t Link::view(const uint32_t sid) {
  if (sid == 0 || sid == selected || minor < FOLLOW_MINOR) return 0;
  const uint32_t id = sendCmd(AL_CMD_OP_VIEW, sid, 0, -1, 0, 0, nullptr, 0);
  if (id) {
    selected = sid;
    follow = 0;
  }
  return id;
}

uint32_t Link::curate(const uint8_t op, const uint32_t sid) {
  if (!curateOffered() || (op == curateOp && sid == curateSid && now - curateAt < CURATE_GAP_MS)) return 0;
  const uint32_t id = sendCmd(op, sid, 0, -1, 0, 0, nullptr, 0);
  if (id) {
    curateAt = now;
    curateOp = op;
    curateSid = sid;
  }
  return id;
}

uint32_t Link::tidy() { return curate(AL_CMD_OP_TIDY, 0); }

uint32_t Link::evict(const uint32_t sid) { return sid ? curate(AL_CMD_OP_EVICT, sid) : 0; }

uint32_t Link::restore() { return curate(AL_CMD_OP_RESTORE, 0); }

uint32_t Link::cancel(const uint32_t sid, const uint32_t holdMs) {
  if (sid == 0 || holdMs < STOP_HOLD_MS) return 0;
  return sendCmd(AL_CMD_OP_CANCEL, sid, 0, -1, holdMs, 0, nullptr, 0);
}

uint32_t Link::rerun(const uint32_t sid, const uint32_t holdMs) {
  if (sid == 0 || holdMs < STOP_HOLD_MS) return 0;
  return sendCmd(AL_CMD_OP_RERUN, sid, 0, -1, holdMs, 0, nullptr, 0);
}

uint32_t Link::snooze(const uint32_t sid, const uint32_t minutes) {
  if (sid == 0) return 0;
  return sendCmd(AL_CMD_OP_SNOOZE, sid, 0, minutes, 0, 0, nullptr, 0);
}

uint32_t Link::notifyDone(const uint32_t sid, const bool on) {
  if (sid == 0) return 0;
  return sendCmd(AL_CMD_OP_NOTIFY_DONE, sid, 0, on ? 1 : 0, 0, 0, nullptr, 0);
}

uint32_t Link::unqueue(const uint32_t sid) {
  const Session* s = mdl.sessionFor(sid, false, 0);
  if (!s || s->qd[0] == '\0') return 0;  // the daemon answers stale when nothing is queued
  return sendCmd(AL_CMD_OP_UNQUEUE, sid, 0, -1, 0, 0, nullptr, 0);
}

uint32_t Link::typeReply(const uint32_t sid, const uint8_t index) {
  const Session* s = mdl.sessionFor(sid, false, 0);
  if (!s || index >= s->rpCount) return 0;
  return sendCmd(AL_CMD_OP_TYPE, sid, 0, SESSION_REPLY_BASE + index, 0, 0, nullptr, 0);
}

void Link::askLastMessage() {
  detailCmdId = sendCmd(AL_CMD_OP_DETAIL, det.sid, 0, det.len, 0, 0, nullptr, 0);
  if (!detailCmdId) det.failed = true;
}

uint32_t Link::kbStart(const uint32_t kid, const uint32_t sid, const KeyRect* keys, const size_t count) {
  return kbStartWith(kid, sid, 0, 0, keys, count);
}

uint32_t Link::kbStartAnswer(const uint32_t kid, const uint32_t rid, const uint8_t qi, const KeyRect* keys,
                             const size_t count) {
  const Attention* a = mdl.attentionFor(rid);
  if (minor < QUESTIONS_MINOR || !a || qi >= a->questionCount || !a->questions[qi].typed()) return 0;
  return kbStartWith(kid, a->sid, rid, qi, keys, count);
}

uint32_t Link::kbStartWith(const uint32_t kid, const uint32_t sid, const uint32_t rid, const uint8_t qi,
                           const KeyRect* keys, const size_t count) {
  if (linkState != LinkState::Linked || !welcomeKeys || kid == 0 || sid == 0 || count == 0 || count > KB_MAX_KEYS) {
    return 0;
  }
  uint8_t packed[KB_MAX_KEYS * 10];
  for (size_t i = 0; i < count; ++i) {
    uint8_t* p = packed + i * 10;
    putLe16(p, keys[i].cp);
    putLe16(p + 2, static_cast<uint16_t>(keys[i].x));
    putLe16(p + 4, static_cast<uint16_t>(keys[i].y));
    putLe16(p + 6, keys[i].w);
    putLe16(p + 8, keys[i].h);
  }
  uint8_t body[KB_MAX_KEYS * 10 + 40];
  CborWriter w(body, sizeof(body));
  w.map(rid ? 5 : 3);
  w.uint(0);
  w.uint(kid);
  w.uint(1);
  w.uint(sid);
  w.uint(2);
  w.bytes(packed, count * 10);
  if (rid) {
    w.uint(3);
    w.uint(rid);
    w.uint(4);
    w.uint(qi);
  }
  if (!w.ok()) return 0;
  uint32_t id = 0;
  if (!sendEnvelope(MT_KB_START, body, w.size(), 0, id)) return 0;
  if (kbOpenKid != kid || kbSid != sid || kbAnsRid != rid || kbAnsQi != qi) {
    kbCandsN = 0;
    kbTilesN = 0;  // a new keyboard: its own list follows
    kbTextRelease();
  }
  kbOpenKid = kid;
  kbSid = sid;
  kbAnsRid = rid;
  kbAnsQi = qi;
  kbDoneId = 0;
  return id;
}

uint32_t Link::kbStroke(const uint32_t seq, const StrokePoint* pts, const size_t count) {
  if (linkState != LinkState::Linked || kbOpenKid == 0 || count == 0 || count > KB_MAX_POINTS) return 0;
  uint8_t body[KB_MAX_POINTS * 6 + 24];
  CborWriter w(body, sizeof(body));
  w.map(3);
  w.uint(0);
  w.uint(kbOpenKid);
  w.uint(1);
  w.uint(seq);
  w.uint(2);
  // pts: the bstr head, then the points packed straight after it.
  uint8_t* p = w.bytesHead(count * 6);
  if (!w.ok() || !p) return 0;
  for (size_t i = 0; i < count; ++i, p += 6) {
    putLe16(p, static_cast<uint16_t>(pts[i].x));
    putLe16(p + 2, static_cast<uint16_t>(pts[i].y));
    putLe16(p + 4, pts[i].ms);
  }
  uint32_t id = 0;
  if (!sendEnvelope(MT_KB_STROKE, body, w.size(), 0, id)) return 0;
  return id;
}

uint32_t Link::sendKbCmd(const uint8_t op, const int64_t arg, const uint32_t holdMs) {
  if (kbOpenKid == 0) return 0;
  return sendCmd(op, kbSid, 0, arg, holdMs, 0, nullptr, 0);
}

uint32_t Link::kbPick(const uint8_t index) {
  if (index >= KB_MAX_CANDS) return 0;
  return sendKbCmd(AL_CMD_OP_KB_PICK, index, 0);
}

uint32_t Link::kbDel(const KbDel what) {
  // An older daemon ignores arg and erases the word: never ask it for one character.
  if (!kbEditing()) return what == KbDel::Word ? sendKbCmd(AL_CMD_OP_KB_DEL, -1, 0) : 0;
  return sendKbCmd(AL_CMD_OP_KB_DEL, what == KbDel::Char ? 1 : 0, 0);
}

uint32_t Link::kbSend(const uint32_t holdMs) {
  if (kbAnswering()) {
    // Done: the daemon keeps the text as the draft and closes the keyboard (proto 0.32).
    kbDoneId = sendKbCmd(AL_CMD_OP_KB_SEND, -1, holdMs);
    return kbDoneId;
  }
  if (holdMs < KB_SEND_HOLD_MS) return 0;
  return sendKbCmd(AL_CMD_OP_KB_SEND, -1, holdMs);
}

uint32_t Link::kbEnd(const bool erase) {
  const uint32_t id = sendKbCmd(AL_CMD_OP_KB_END, erase ? 1 : 0, 0);
  if (id && kbAnswering() && !erase) keepDraft();  // arg 0 keeps the text as the draft
  closeKeyboard();
  return id;
}

void Link::closeKeyboard() {
  kbOpenKid = 0;
  kbSid = 0;
  kbTilesN = 0;
  kbAnsRid = 0;
  kbDoneId = 0;
  kbTextRelease();
}

void Link::keepDraft() {
  if (draft.rid != kbAnsRid) draft = AnswerDraft{};
  draft.rid = kbAnsRid;
  char* p = draft.preview[kbAnsQi];
  const KbCands* last = kbCandsN ? &kbRing[(kbCandsN - 1) % KB_CANDS_RING] : nullptr;
  const size_t len = strlen(kbLineText);
  if (!last || !last->hasLine || len == 0) {
    p[0] = '\0';
    draft.mask &= static_cast<uint8_t>(~(1u << kbAnsQi));
    return;
  }
  // The daemon holds the whole text; the form shows its end when it is longer than the preview.
  const bool cut = len > DRAFT_PREVIEW_MAX || (last->hasTl && last->tl > len);
  if (cut) {
    static const char ELLIPSIS[] = "\xE2\x80\xA6";
    memcpy(p, ELLIPSIS, 3);
    copyTail(p + 3, DRAFT_PREVIEW_MAX + 1 - 3, kbLineText, len);
  } else {
    memcpy(p, kbLineText, len + 1);
  }
  draft.mask |= static_cast<uint8_t>(1u << kbAnsQi);
}

uint32_t Link::kbSel(const int64_t off) {
  if (!kbSelecting()) return 0;
  return sendKbCmd(AL_CMD_OP_KB_SEL, off < 0 ? -1 : off, 0);
}

uint32_t Link::kbText(const uint32_t off, char* buf, const size_t cap) {
  if (!kbSelecting() || !buf || cap < 2) return 0;
  const uint32_t id = sendKbCmd(AL_CMD_OP_KB_TEXT, off, 0);
  if (!id) return 0;
  kbTextBuf = buf;
  kbTextCap = cap;
  kbTextBuf[0] = '\0';
  kbTextId = id;
  kbPage = KbTextPage{};
  kbPage.state = KbTextPage::State::Waiting;
  kbPage.off = off;
  return id;
}

void Link::kbTextRelease() {
  kbTextBuf = nullptr;
  kbTextCap = 0;
  kbTextId = 0;
  kbPage = KbTextPage{};
}

uint32_t Link::kbReply(const uint8_t index) {
  // Only a tile the daemon sent: an older daemon sends none and does not know the op.
  if (index >= kbTilesN) return 0;
  return sendKbCmd(AL_CMD_OP_KB_REPLY, index, 0);
}

const KbCands* Link::kbCands(const uint32_t index) const {
  if (index >= kbCandsN || kbCandsN - index > KB_CANDS_RING) return nullptr;
  return &kbRing[index % KB_CANDS_RING];
}

const char* Link::kbLine() const {
  if (kbCandsN == 0 || !kbRing[(kbCandsN - 1) % KB_CANDS_RING].hasLine) return nullptr;
  return kbLineText;
}

uint32_t Link::ruleHash(const char* rule, const uint8_t scope, const bool wide) {
  Fnv h;
  h.add(rule);
  h.byte(scope);
  h.byte(wide ? 1 : 0);
  return h.value();
}

void Link::handleFrame(const uint8_t* payload, const size_t len) {
  CborReader r(payload, len);
  size_t n;
  if (!r.readMap(n)) return;
  uint64_t type = 0, id = 0, re = 0;
  const uint8_t* body = nullptr;
  size_t bodyLen = 0;
  for (size_t i = 0; i < n; ++i) {
    uint64_t key;
    if (!r.readUint(key)) return;
    switch (key) {
      case K_T:
        if (!r.readUint(type)) return;
        break;
      case K_ID:
        if (!r.readUint(id)) return;
        break;
      case K_RE:
        if (!r.readUint(re)) return;
        break;
      case K_BODY: {
        const size_t start = r.offset(payload);
        if (!r.skip()) return;
        body = payload + start;
        bodyLen = r.offset(payload) - start;
        break;
      }
      default:
        if (!r.skip()) return;
    }
  }
  if (!body) return;
  lastRx = now;
  idlePings = 0;
  const auto small = [](const uint64_t v) { return v > 0xFFFFFFFFull ? 0u : static_cast<uint32_t>(v); };

  switch (type) {
    case AL_MT_WELCOME:
      if (decodeWelcome(body, bodyLen)) {
        linkState = LinkState::Linked;
        resyncWanted = false;
        // The welcome drops the device's requests; the daemon re-sends the open ones.
        mdl.clearAttentions();
        det = Detail{};
        detailCmdId = 0;
        // A daemon that restarted has forgotten the selection; one that kept it sends sel again.
        selected = 0;
        ++welcomes;
        if (fwHandler) fwHandler->fwLinked(true, now);
        changed();
      }
      break;
    // The daemon re-sends sessions on every tool call: bump only when something shown changed.
    case AL_MT_SNAPSHOT: {
      const uint32_t before = mdl.shownHash();
      decodeSnapshot(body, bodyLen);
      if (mdl.shownHash() != before) changed();
      break;
    }
    case AL_MT_SESSION_UPD: {
      const uint32_t before = mdl.shownHash();
      decodeSession(body, bodyLen, false);
      if (mdl.shownHash() != before) changed();
      break;
    }
    case AL_MT_GONE: {
      CborReader b(body, bodyLen);
      size_t fields;
      if (!b.readMap(fields)) break;
      for (size_t i = 0; i < fields; ++i) {
        uint64_t k;
        uint32_t sid;
        if (!b.readUint(k)) break;
        if (k == 0 && readSmall(b, sid)) {
          mdl.removeSession(sid);
          changed();
        } else if (!b.skip()) {
          break;
        }
      }
      break;
    }
    case AL_MT_ATTENTION: {
      const uint32_t before = mdl.shownHash();
      decodeAttention(body, bodyLen);
      if (mdl.shownHash() != before) changed();
      break;
    }
    case AL_MT_CLEAR: {
      CborReader b(body, bodyLen);
      size_t fields;
      uint32_t rid = 0;
      uint64_t why = AL_CLEAR_WHY_ANSWERED_PC;
      if (!b.readMap(fields)) break;
      for (size_t i = 0; i < fields; ++i) {
        uint64_t k;
        if (!b.readUint(k)) break;
        if (k == 0) {
          readSmall(b, rid);
        } else if (k == 1) {
          if (!b.readUint(why)) break;
        } else if (!b.skip()) {
          break;
        }
      }
      if (!rid) break;
      // Expired, or handed to the PC: the terminal asks now. The session remembers why while it waits.
      // Answered or withdrawn: nothing waits there, whatever its state says until the next delta.
      if (const Attention* a = mdl.attentionFor(rid)) {
        if (Session* s = mdl.sessionFor(a->sid, false, 0)) {
          s->pcWhy = why == AL_CLEAR_WHY_EXPIRED || why == AL_CLEAR_WHY_HANDED_BACK ? static_cast<uint8_t>(why) : 0;
          s->answered =
              why == AL_CLEAR_WHY_ANSWERED_PC || why == AL_CLEAR_WHY_ANSWERED_DEV || why == AL_CLEAR_WHY_CANCELLED;
        }
      }
      mdl.clearAttention(rid);
      if (det.rid == rid) det = Detail{};
      // A request that did not fit is still open on the PC: a re-handshake re-sends it.
      if (mdl.attentionOverflow()) requestResync();
      changed();
      break;
    }
    case AL_MT_RESULT:
      if (decodeResult(body, bodyLen, small(re))) changed();
      break;
    case AL_MT_DETAIL:
      if (decodeDetail(body, bodyLen)) changed();
      break;
    case MT_KB_CANDS:
      decodeKbCands(body, bodyLen);  // the keyboard screen polls kbCandsReceived(): no version bump
      break;
    case MT_KB_REPLIES:
      decodeKbReplies(body, bodyLen);  // the keyboard screen polls kbTileCount(): no version bump
      break;
    case MT_KB_TEXT:
      decodeKbText(body, bodyLen);  // polled with kbTextPage()
      break;
    case AL_MT_CFG: {
      CborReader b(body, bodyLen);
      decodeCfg(b);
      changed();
      break;
    }
    case MT_USAGE:
      decodeUsage(body, bodyLen);  // usageVersion(), not version()
      break;
    case MT_GRAPH:
      decodeGraph(body, bodyLen);  // graphVersion(), not version()
      break;
    case AL_MT_SEL:
      decodeSel(body, bodyLen);  // polled with followPending(): no version bump
      break;
    case AL_MT_PING:
      sendPong(small(id));
      break;
    case MT_FW_BEGIN:
      if (fwHandler && linkState == LinkState::Linked) decodeFwBegin(body, bodyLen, small(id));
      break;
    case MT_FW_CHUNK:
      if (fwHandler && linkState == LinkState::Linked) decodeFwChunk(body, bodyLen, small(id));
      break;
    default:
      break;  // types this device does not use (extensions, logs, batt)
  }
}

// sel {0: sid, ?1: by, ?2: uid}: sid 0 (none; by and uid absent) keeps the device where it is.
void Link::decodeSel(const uint8_t* body, const size_t len) {
  if (minor < FOLLOW_MINOR) return;
  CborReader b(body, len);
  size_t fields;
  if (!b.readMap(fields)) return;
  uint32_t sid = 0;
  bool hasSid = false;
  for (size_t i = 0; i < fields; ++i) {
    uint64_t k;
    if (!b.readUint(k)) return;
    if (k == 0) {
      if (!readSmall(b, sid)) return;
      hasSid = true;
    } else if (!b.skip()) {
      return;
    }
  }
  if (!hasSid) return;
  selected = sid;
  follow = sid;
}

bool Link::sendFwAck(const FwStatus st, const uint32_t next, const char* msg, const uint32_t re, const uint8_t win) {
  if (linkState != LinkState::Linked) return false;
  uint8_t body[OTA_MSG_MAX + 24];
  CborWriter w(body, sizeof(body));
  const bool hasMsg = msg && msg[0];
  w.map((hasMsg ? 1 : 0) + (win ? 1 : 0) + 2);
  w.uint(0);
  w.uint(static_cast<uint8_t>(st));
  w.uint(1);
  w.uint(next);
  if (hasMsg) {
    w.uint(2);
    w.text(msg, strnlen(msg, OTA_MSG_MAX));
  }
  if (win) {
    w.uint(3);
    w.uint(win);
  }
  if (!w.ok()) return false;
  uint32_t id = 0;
  return sendEnvelope(MT_FW_ACK, body, w.size(), re, id);
}

void Link::decodeFwBegin(const uint8_t* body, const size_t len, const uint32_t id) {
  CborReader r(body, len);
  size_t n;
  if (!r.readMap(n)) return;
  FwBegin b;
  bool sawSize = false;
  for (size_t i = 0; i < n; ++i) {
    uint64_t key;
    if (!r.readUint(key)) return;
    bool ok;
    switch (key) {
      case 0: {
        uint64_t v;
        ok = r.readUint(v) && v <= 0xFFFFFFFFull;
        b.size = static_cast<uint32_t>(v);
        sawSize = ok;
        break;
      }
      case 1: {
        const uint8_t* p;
        size_t plen;
        ok = r.readBytes(p, plen);
        if (ok) {
          b.shaLen = plen;
          memcpy(b.sha, p, plen < sizeof(b.sha) ? plen : sizeof(b.sha));
        }
        break;
      }
      case 2:
        ok = readTextInto(r, b.ver, sizeof(b.ver));
        break;
      case 3: {
        size_t fields;
        ok = r.readMap(fields);
        b.hasPatch = ok;
        for (size_t f = 0; ok && f < fields; ++f) {
          uint64_t fk, v;
          ok = r.readUint(fk);
          if (!ok) break;
          if (fk == 0 || fk == 2) {
            ok = r.readUint(v) && v <= 0xFFFFFFFFull;
            (fk == 0 ? b.patch.psize : b.patch.bsize) = static_cast<uint32_t>(v);
          } else if (fk == 1) {
            const uint8_t* p;
            size_t plen;
            ok = r.readBytes(p, plen);
            if (ok) {
              b.patch.baseLen = plen;
              memcpy(b.patch.base, p, plen < sizeof(b.patch.base) ? plen : sizeof(b.patch.base));
            }
          } else {
            ok = r.skip();
          }
        }
        break;
      }
      default:
        ok = r.skip();
    }
    if (!ok) return;
  }
  if (sawSize) fwHandler->fwBegin(b, id, now);
}

void Link::decodeFwChunk(const uint8_t* body, const size_t len, const uint32_t id) {
  CborReader r(body, len);
  size_t n;
  if (!r.readMap(n)) return;
  uint32_t off = 0;
  const uint8_t* data = nullptr;
  size_t dataLen = 0;
  bool sawOff = false;
  for (size_t i = 0; i < n; ++i) {
    uint64_t key;
    if (!r.readUint(key)) return;
    if (key == 0) {
      uint64_t v;
      if (!r.readUint(v) || v > 0xFFFFFFFFull) return;
      off = static_cast<uint32_t>(v);
      sawOff = true;
    } else if (key == 1) {
      if (!r.readBytes(data, dataLen)) return;
    } else if (!r.skip()) {
      return;
    }
  }
  // data is at most 2048 bytes (ext/fw.cddl); a longer one is not a chunk this device takes.
  if (!sawOff || !data || dataLen > OTA_CHUNK_MAX) return;
  fwHandler->fwChunk(off, data, dataLen, id, now);
}

bool Link::decodeCfg(CborReader& r) {
  size_t n;
  if (!r.readMap(n)) return false;
  for (size_t i = 0; i < n; ++i) {
    uint64_t k, v;
    if (!r.readUint(k)) return false;
    bool ok = true;
    switch (k) {
      case 0:
        ok = r.readUint(v);
        if (ok) privacyLevel = small8(v);
        break;
      case 1:
        ok = r.readUint(v);
        if (ok) alert = small8(v);
        break;
      case 2:
        ok = readSmall(r, quietUnix);
        break;
      case 5:
        ok = r.readUint(v);
        if (ok) doneBuzzMode = small8(v);
        break;
      default:
        ok = r.skip();
    }
    if (!ok) return false;
  }
  return true;
}

bool Link::decodeWelcome(const uint8_t* body, const size_t len) {
  CborReader r(body, len);
  size_t n;
  if (!r.readMap(n)) return false;
  bool sawProto = false;
  bool keys = false;
  bool replies = false;
  // A new welcome starts from the defaults; its cfg says what differs.
  alert = AL_ALERT_MODE_FULL;
  quietUnix = 0;
  doneBuzzMode = AL_DONE_BUZZ_ARMED;
  for (size_t i = 0; i < n; ++i) {
    uint64_t key;
    if (!r.readUint(key)) return false;
    if (key == 0) {
      size_t count;
      uint64_t major, minorV;
      if (!r.readArray(count) || count != 2 || !r.readUint(major) || !r.readUint(minorV)) return false;
      minor = static_cast<uint32_t>(minorV);
      sawProto = true;
    } else if (key == 2) {
      size_t fields;
      if (!r.readMap(fields)) return false;
      for (size_t f = 0; f < fields; ++f) {
        uint64_t fk, v;
        if (!r.readUint(fk)) return false;
        if (fk == 0) {
          if (!r.readUint(v)) return false;
          syncUnix = static_cast<uint32_t>(v);
          syncMs = now;
        } else if (fk == 1) {
          int64_t off;
          if (!r.readInt(off)) return false;
          tzOff = static_cast<int16_t>(off < -1440 ? -1440 : off > 1440 ? 1440 : off);
        } else if (!r.skip()) {
          return false;
        }
      }
    } else if (key == 1) {
      size_t fields;
      if (!r.readMap(fields)) return false;
      for (size_t f = 0; f < fields; ++f) {
        uint64_t fk;
        if (!r.readUint(fk)) return false;
        if (!(fk == 1 ? readTextInto(r, host, sizeof(host)) : r.skip())) return false;
      }
    } else if (key == 3) {
      if (!decodeCfg(r)) return false;
    } else if (key == 4) {
      // replies: present = the daemon types into terminals (stop, typed replies). The texts are
      // the daemon's; the device names a suggested reply by its session's rp instead.
      if (!r.skip()) return false;
      replies = true;
    } else if (key == 6) {
      if (!r.readBool(keys)) return false;
    } else if (!r.skip()) {
      return false;
    }
  }
  if (sawProto) {
    welcomeKeys = keys;
    welcomeReplies = replies;
  }
  return sawProto;
}

bool Link::decodeSnapshot(const uint8_t* body, const size_t len) {
  CborReader r(body, len);
  size_t n;
  if (!r.readMap(n)) return false;
  for (size_t i = 0; i < n; ++i) {
    uint64_t key;
    if (!r.readUint(key)) return false;
    if (key != 0) {
      if (!r.skip()) return false;
      continue;
    }
    size_t count;
    if (!r.readArray(count)) return false;
    mdl.beginSnapshot();
    for (size_t s = 0; s < count; ++s) {
      const size_t start = r.offset(body);
      if (!r.skip()) return false;
      decodeSession(body + start, r.offset(body) - start, true);
    }
    mdl.endSnapshot();
  }
  return true;
}

bool Link::decodeSession(const uint8_t* body, const size_t len, const bool full) {
  CborReader r(body, len);
  size_t n;
  if (!r.readMap(n)) return false;
  Session in;
  uint32_t present = 0;
  bool hasSid = false;
  for (size_t i = 0; i < n; ++i) {
    uint64_t key, v;
    if (!r.readUint(key)) return false;
    bool ok = true;
    switch (key) {
      case 0:
        ok = readSmall(r, in.sid);
        hasSid = ok;
        break;
      case 1:
        ok = r.readUint(v);
        in.agent = static_cast<uint8_t>(v);
        present |= P_AGENT;
        break;
      case 2:
        ok = r.readUint(v);
        in.state = static_cast<uint8_t>(v);
        present |= P_STATE;
        break;
      case 3:
        ok = r.readUint(v);
        in.sub = static_cast<uint8_t>(v);
        present |= P_SUB;
        break;
      case 4:
        ok = readTextInto(r, in.repo, sizeof(in.repo));
        present |= P_REPO;
        break;
      case 6:
        ok = readTextInto(r, in.tool, sizeof(in.tool));
        present |= P_TOOL;
        break;
      case 15:
        ok = r.readUint(v);
        in.n = static_cast<uint16_t>(v > 0xFFFF ? 0xFFFF : v);
        present |= P_N;
        break;
      case 8:
        ok = readSmall(r, in.tst);
        present |= P_TST;
        break;
      case 9:
        ok = readTextInto(r, in.sum, sizeof(in.sum));
        present |= P_SUM;
        break;
      case 12:
        ok = readTextInto(r, in.hostName, sizeof(in.hostName));
        present |= P_HN;
        break;
      case 17:
        ok = readTextInto(r, in.q, sizeof(in.q));
        present |= P_Q;
        break;
      case 21:
        ok = r.readUint(v);
        in.ctx = static_cast<uint8_t>(v > 255 ? 255 : v);
        present |= P_CTX;
        break;
      case 10:
        ok = r.readBool(in.seen);
        present |= P_SEEN;
        break;
      case 26:
        ok = r.readBool(in.hush);
        present |= P_HUSH;
        break;
      case 36:
        ok = readSmall(r, in.lm);
        present |= P_LM;
        break;
      case 37:
        ok = readSmall(r, in.ll);
        present |= P_LL;
        break;
      case 38:
        ok = readTextInto(r, in.lp, sizeof(in.lp));
        present |= P_LP;
        break;
      case 39:
        ok = readTextInto(r, in.er, sizeof(in.er));
        present |= P_ER;
        break;
      case 5:
        ok = readTextInto(r, in.br, sizeof(in.br));
        present |= P_BR;
        break;
      case 7:
        ok = readSmall(r, in.t0);
        present |= P_T0;
        break;
      case 13:
        ok = readSmall(r, in.snz);
        present |= P_SNZ;
        break;
      case 14:
        ok = r.readBool(in.ntf);
        present |= P_NTF;
        break;
      case 16: {
        bool stepOk = false;
        ok = r.readBool(stepOk);
        in.ok = stepOk ? StepOk::Ok : StepOk::Failed;
        present |= P_OK;
        break;
      }
      case 18: {
        size_t count;
        ok = r.readArray(count);
        for (size_t k = 0; ok && k < count; ++k) {
          if (k < MAX_REPLIES) {
            ok = readTextInto(r, in.rp[k], sizeof(in.rp[k]));
            if (ok) in.rpCount = static_cast<uint8_t>(k + 1);
          } else {
            ok = r.skip();
          }
        }
        present |= P_RP;
        break;
      }
      case 19:
        ok = readSmall(r, in.eta);
        present |= P_ETA;
        break;
      case 20:
        ok = r.readUint(v);
        in.exit = static_cast<int16_t>(v > 255 ? 255 : v);
        present |= P_EXIT;
        break;
      case 22:
        ok = readTextInto(r, in.mdl, sizeof(in.mdl));
        present |= P_MDL;
        break;
      case 23:
        ok = r.readUint(v);
        in.pm = small8(v);
        present |= P_PM;
        break;
      case 24:
        ok = readSmall(r, in.pr);
        present |= P_PR;
        break;
      case 25:
        ok = r.readUint(v);
        in.prs = small8(v);
        present |= P_PRS;
        break;
      case 30:
        ok = r.readUint(v);
        in.turn.fc = static_cast<uint16_t>(v > 0xFFFF ? 0xFFFF : v);
        in.turn.has |= TURN_FC;
        present |= P_TURN;
        break;
      case 31:
        ok = readSmall(r, in.turn.la);
        in.turn.has |= TURN_LA;
        present |= P_TURN;
        break;
      case 32:
        ok = readSmall(r, in.turn.lr);
        in.turn.has |= TURN_LR;
        present |= P_TURN;
        break;
      case 33:
        ok = r.readBool(in.turn.tp);
        in.turn.has |= TURN_TP;
        present |= P_TURN;
        break;
      case 34:
        ok = readSmall(r, in.turn.dur);
        in.turn.has |= TURN_DUR;
        present |= P_TURN;
        break;
      case 35:
        ok = readTextInto(r, in.qd, sizeof(in.qd));
        present |= P_QD;
        break;
      default:
        ok = r.skip();
    }
    if (!ok) return false;
  }
  if (!hasSid) return false;
  // The state before this message, for the done banner: a known session that a delta moves into
  // done / error finished in front of this link.
  const Session* before = mdl.sessionFor(in.sid, false, 0);
  const bool known = before != nullptr;
  const uint8_t wasState = known ? before->state : static_cast<uint8_t>(AL_SESS_STATE_IDLE);
  const uint32_t wasFinished = known ? before->finished : 0;
  const bool wasHush = known && before->hush;
  Session* slot = mdl.sessionFor(in.sid, true, sessionRank(in));
  if (!slot) return false;
  // A new tool call (the step count moved, or another tool) goes to the front of the history.
  const bool nMoved = (present & P_N) && in.n != slot->n;
  const bool newStep = (present & P_TOOL) && in.tool[0] && (nMoved || strcmp(in.tool, slot->tool) != 0);
  if (full) {
    Step steps[MAX_STEPS];
    uint32_t stepAt[MAX_STEPS];
    memcpy(steps, slot->steps, sizeof(steps));
    memcpy(stepAt, slot->stepAt, sizeof(stepAt));
    const bool same = slot->sid == in.sid;
    const bool failedTurn = same && slot->failedTurn;
    const uint8_t pcWhy = same ? slot->pcWhy : 0;
    const bool answered = same && slot->answered;
    *slot = in;
    if (same) {
      memcpy(slot->steps, steps, sizeof(steps));
      memcpy(slot->stepAt, stepAt, sizeof(stepAt));
      slot->failedTurn = failedTurn;
      slot->pcWhy = pcWhy;
      slot->answered = answered;
    }
  } else {
    if (present & P_AGENT) slot->agent = in.agent;
    if (present & P_STATE) slot->state = in.state;
    if (present & P_SUB) slot->sub = in.sub;
    if (present & P_REPO) memcpy(slot->repo, in.repo, sizeof(in.repo));
    if (present & P_TOOL) memcpy(slot->tool, in.tool, sizeof(in.tool));
    if (present & P_TST) slot->tst = in.tst;
    if (present & P_SUM) memcpy(slot->sum, in.sum, sizeof(in.sum));
    if (present & P_HN) memcpy(slot->hostName, in.hostName, sizeof(in.hostName));
    if (present & P_Q) memcpy(slot->q, in.q, sizeof(in.q));
    if (present & P_CTX) slot->ctx = in.ctx;
    if (present & P_N) slot->n = in.n;
    if (present & P_LM) slot->lm = in.lm;
    if (present & P_LL) slot->ll = in.ll;
    if (present & P_LP) memcpy(slot->lp, in.lp, sizeof(in.lp));
    if (present & P_SEEN) slot->seen = in.seen;
    if (present & P_BR) memcpy(slot->br, in.br, sizeof(in.br));
    if (present & P_T0) slot->t0 = in.t0;
    if (present & P_SNZ) slot->snz = in.snz;
    if (present & P_NTF) slot->ntf = in.ntf;
    if (present & P_RP) {
      memcpy(slot->rp, in.rp, sizeof(in.rp));
      slot->rpCount = in.rpCount;
    }
    if (present & P_ETA) slot->eta = in.eta;
    if (present & P_EXIT) slot->exit = in.exit;
    if (present & P_MDL) memcpy(slot->mdl, in.mdl, sizeof(in.mdl));
    if (present & P_PM) slot->pm = in.pm;
    if (present & P_PR) slot->pr = in.pr;
    if (present & P_PRS) slot->prs = in.prs;
    if (present & P_QD) memcpy(slot->qd, in.qd, sizeof(in.qd));
    if (present & P_ER) memcpy(slot->er, in.er, sizeof(in.er));
    // A step's outcome is absent while it runs: a new step without one is running.
    if (present & P_OK) {
      slot->ok = in.ok;
    } else if (newStep || nMoved) {
      slot->ok = StepOk::Running;
    }
    // The turn's figures: a state change clears them, a delta carrying any of them replaces all five.
    if ((present & P_STATE) && in.state != wasState) slot->turn = TurnFigures{};
    if (present & P_TURN) slot->turn = in.turn;
  }
  // The last turn failed: shown until a new one starts. A request handed to the PC or expired is
  // remembered while the session still waits on its terminal.
  if (slot->state == AL_SESS_STATE_ERROR || slot->er[0]) slot->failedTurn = true;
  if (slot->state == AL_SESS_STATE_WORK || slot->state == AL_SESS_STATE_START) slot->failedTurn = false;
  if (slot->state != AL_SESS_STATE_INPUT) {
    slot->pcWhy = 0;
    slot->answered = false;
  }
  // hush is never stored by the daemon: it holds here only for the finish it came with.
  slot->finished = 0;
  slot->hush = false;
  if (isFinished(slot->state)) {
    if (known && isFinished(wasState)) {
      slot->finished = wasFinished;
      slot->hush = wasHush;
    } else if (known && !full && (present & P_STATE)) {
      slot->finished = ++finishes;
      slot->hush = (present & P_HUSH) && in.hush;
    }
  }
  if (newStep) pushStep(*slot, stepOf(in.tool), unixNow());
  mdl.markSeen(slot);
  // A new message (or none) while this session's last message is being fetched: start over on the
  // new one, or stop as the daemon would answer (stale).
  if (det.rid == 0 && det.sid == slot->sid && det.lm != slot->lm && !det.done && !det.failed) {
    if (slot->lm != 0) {
      const uint32_t sid = slot->sid;
      det = Detail{};
      det.sid = sid;
      det.lm = slot->lm;
      askLastMessage();
    } else {
      det.failed = true;
      det.err = AL_RESULT_ERR_STALE;
      detailCmdId = 0;
    }
    changed();
  }
  return true;
}

bool Link::decodeAttention(const uint8_t* body, const size_t len) {
  // Find the rid first so the request lands in its slot.
  uint32_t rid = 0;
  {
    CborReader r(body, len);
    size_t n;
    if (!r.readMap(n)) return false;
    for (size_t i = 0; i < n && rid == 0; ++i) {
      uint64_t key;
      if (!r.readUint(key)) return false;
      if (key == 0) {
        if (!readSmall(r, rid)) return false;
      } else if (!r.skip()) {
        return false;
      }
    }
  }
  if (rid == 0) return false;
  Attention* a = mdl.addAttention(rid);
  if (!a) return false;  // the overflow flag is set
  a->arrivedMs = now;
  CborReader r(body, len);
  size_t n;
  r.readMap(n);
  bool ok = true;
  for (size_t i = 0; i < n && ok; ++i) {
    uint64_t key, v;
    if (!r.readUint(key)) {
      ok = false;
      break;
    }
    switch (key) {
      case 0:
        ok = r.skip();
        break;
      case 1:
        ok = readSmall(r, a->sid);
        break;
      case 2:
        ok = r.readUint(v);
        a->kind = static_cast<uint8_t>(v);
        break;
      case 3:
        ok = readTextInto(r, a->title, sizeof(a->title));
        break;
      case 4:
        ok = readTextInto(r, a->text, sizeof(a->text));
        break;
      case 5: {
        size_t count;
        ok = r.readArray(count);
        for (size_t k = 0; ok && k < count; ++k) {
          if (k < MAX_OPTS) {
            ok = readTextInto(r, a->opts[k], sizeof(a->opts[k]));
            if (ok) a->optCount = static_cast<uint8_t>(k + 1);
          } else {
            ok = r.skip();
          }
        }
        break;
      }
      case 6: {
        size_t count;
        ok = r.readArray(count);
        for (size_t k = 0; ok && k < count; ++k) {
          ok = r.readUint(v);
          if (ok && v < 8) a->acts |= static_cast<uint8_t>(1u << v);
        }
        break;
      }
      case 7:
        ok = readSmall(r, a->expUnix);
        break;
      case 8:
        ok = r.readUint(v);
        a->grantMask = static_cast<uint8_t>(v & 0x0F);
        break;
      case 9:
        ok = readSmall(r, a->leftMs);
        break;
      case 11:
        ok = readSmall(r, a->textLen);
        break;
      case 12:
        ok = r.readBool(a->hush);
        break;
      case 13:
        ok = readTextInto(r, a->rule, sizeof(a->rule));
        a->hasRule = ok && a->rule[0] != '\0';
        break;
      case 14:
        ok = r.readUint(v);
        a->ruleScope = static_cast<uint8_t>(v);
        break;
      case 15:
        ok = r.readBool(a->ruleWide);
        break;
      case 16: {
        size_t count;
        ok = r.readArray(count);
        for (size_t k = 0; ok && k < count; ++k) {
          if (k < MAX_QUESTIONS) {
            ok = decodeQuestion(r, a->questions[k]);
            if (ok) a->questionCount = static_cast<uint8_t>(k + 1);
          } else {
            ok = r.skip();
          }
        }
        break;
      }
      case 17:
        ok = r.readUint(v);
        a->rv = small8(v);
        break;
      case 18:
        ok = readSmall(r, a->rl);
        break;
      case 19:
        ok = readTextInto(r, a->note, sizeof(a->note));
        break;
      case 20:
        ok = readSmall(r, a->addN);
        break;
      case 21:
        ok = readSmall(r, a->delN);
        break;
      default:
        ok = r.skip();
    }
  }
  // A review kind this device does not know costs the review, not the request.
  if (a->rv != AL_REVIEW_KIND_DIFF && a->rv != AL_REVIEW_KIND_PLAN) a->rv = 0;
  if (a->rv != AL_REVIEW_KIND_DIFF) a->addN = a->delN = 0;
  if (a->rv == 0) a->rl = 0;
  // A rule this device could not keep whole would hash wrong: offer it only when intact.
  if (a->hasRule && (a->ruleScope > AL_RULE_SCOPE_PROJECT || strlen(a->rule) >= sizeof(a->rule) - 1)) {
    a->hasRule = false;
  }
  if (!ok || a->sid == 0) {
    mdl.clearAttention(rid);
    return false;
  }
  return true;
}

bool Link::decodeDetail(const uint8_t* body, const size_t len) {
  CborReader r(body, len);
  size_t n;
  if (!r.readMap(n)) return false;
  uint32_t rid = 0, sid = 0, lm = 0, off = 0, total = 0, rv = 0;
  const char* text = nullptr;
  size_t textLen = 0;
  for (size_t i = 0; i < n; ++i) {
    uint64_t key;
    if (!r.readUint(key)) return false;
    bool ok;
    switch (key) {
      case 0:
        ok = readSmall(r, rid);
        break;
      case 1:
        ok = readSmall(r, sid);
        break;
      case 2:
        ok = r.readText(text, textLen);
        break;
      case 3:
        ok = readSmall(r, off);
        break;
      case 4:
        ok = readSmall(r, total);
        break;
      case 5:
        ok = readSmall(r, lm);
        break;
      case 6:
        ok = readSmall(r, rv);
        break;
      default:
        ok = r.skip();
    }
    if (!ok) return false;
  }
  if (!text || det.done || det.failed) return false;
  // A review body's chunks carry rv, a text's do not: never mix the two in one buffer.
  if ((rv != 0) != (det.rv != 0)) return false;
  const bool lastMessage = rid == 0 && lm != 0 && det.isLastMessage(sid, lm);
  if (!lastMessage && (rid == 0 || rid != det.rid)) return false;
  if (lastMessage && total) det.total = total;
  if (off != det.len) {
    if (!lastMessage) {
      det.failed = true;  // a chunk went missing
      return true;
    }
    // A chunk went missing (or repeats one): the result then asks again from det.len.
    return false;
  }
  if (total) det.total = total;
  const size_t room = DETAIL_MAX - det.len;
  if (textLen > room) {
    copyText(det.text + det.len, room + 1, text, textLen);
    det.len = static_cast<uint32_t>(strlen(det.text));
    det.done = true;
    return true;
  }
  memcpy(det.text + det.len, text, textLen);
  det.len += static_cast<uint32_t>(textLen);
  det.text[det.len] = '\0';
  if (det.total && det.len >= det.total) det.done = true;
  return true;
}

bool Link::decodeUsage(const uint8_t* body, const size_t len) {
  CborReader r(body, len);
  size_t n;
  if (!r.readMap(n)) return false;
  Usage u;  // a full replacement: what is absent is unknown
  bool sawAt = false;
  for (size_t i = 0; i < n; ++i) {
    uint64_t k, v;
    if (!r.readUint(k)) return false;
    bool ok = true;
    switch (k) {
      case 0:
        ok = readSmall(r, u.at);
        sawAt = ok;
        break;
      case 1:
      case 4:
        ok = r.readUint(v);
        (k == 1 ? u.h5 : u.wk) = static_cast<uint8_t>(v > 100 ? 100 : v);
        u.has |= k == 1 ? USAGE_H5 : USAGE_WK;
        break;
      case 2:
        ok = readSmall(r, u.h5r);
        u.has |= USAGE_H5R;
        break;
      case 3:
        ok = readSmall(r, u.h5o);
        u.has |= USAGE_H5O;
        break;
      case 5:
        ok = readSmall(r, u.wkr);
        u.has |= USAGE_WKR;
        break;
      case 6:
        ok = readSmall(r, u.wko);
        u.has |= USAGE_WKO;
        break;
      default:
        ok = r.skip();
    }
    if (!ok) return false;
  }
  if (!sawAt) return false;
  u.rxMs = now;
  use = u;
  ++usageVer;
  return true;
}

bool Link::decodeGraph(const uint8_t* body, const size_t len) {
  CborReader r(body, len);
  size_t n;
  if (!r.readMap(n)) return false;
  Graph g;
  bool sawNodes = false;
  for (size_t i = 0; i < n; ++i) {
    uint64_t k, v;
    if (!r.readUint(k)) return false;
    bool ok = true;
    switch (k) {
      case 0:
        ok = readSmall(r, g.sid);
        break;
      case 1:
      case 2: {
        size_t count;
        ok = r.readArray(count);
        const size_t cap = k == 1 ? GRAPH_MAX_NODES : GRAPH_MAX_LANES;
        for (size_t e = 0; ok && e < count; ++e) {
          ok = r.readUint(v);
          if (!ok || e >= cap) continue;
          if (k == 1) {
            g.nodes[e] = static_cast<uint16_t>(v & 0x07FF);
            g.count = static_cast<uint8_t>(e + 1);
          } else {
            g.la[e] = small8(v);
            g.lanes = static_cast<uint8_t>(e + 1);
          }
        }
        if (k == 1) sawNodes = ok;
        break;
      }
      case 3:
        ok = readSmall(r, g.drop);
        break;
      case 4:
        ok = readSmall(r, g.gen);
        g.hasGen = ok;
        break;
      default:
        ok = r.skip();
    }
    if (!ok) return false;
  }
  // Only the session last asked for; the same generation again changes nothing.
  if (!sawNodes || g.sid == 0 || g.sid != graphAsked) return false;
  if (grf.sid == g.sid && g.hasGen && grf.hasGen && grf.gen == g.gen) return false;
  grf = g;
  ++graphVer;
  return true;
}

bool Link::decodeKbCands(const uint8_t* body, const size_t len) {
  if (kbOpenKid == 0) return false;
  CborReader r(body, len);
  size_t n;
  if (!r.readMap(n)) return false;
  KbCands c;
  char line[KB_LINE_MAX + 1] = {};
  for (size_t i = 0; i < n; ++i) {
    uint64_t key, v;
    if (!r.readUint(key)) return false;
    bool ok;
    switch (key) {
      case 0:
        ok = readSmall(r, c.kid);
        break;
      case 1:
        ok = readSmall(r, c.seq);
        break;
      case 2: {
        size_t count;
        ok = r.readArray(count);
        for (size_t k = 0; ok && k < count; ++k) {
          if (k < KB_MAX_CANDS) {
            ok = readTextInto(r, c.cands[k], sizeof(c.cands[k]));
            if (ok) c.count = static_cast<uint8_t>(k + 1);
          } else {
            ok = r.skip();
          }
        }
        break;
      }
      case 3:
        ok = r.readUint(v);
        c.typed = static_cast<uint8_t>(v < KB_MAX_CANDS ? v : KB_ERR_NONE);
        break;
      case 4:
        ok = r.readUint(v);
        c.err = static_cast<uint8_t>(v < KB_ERR_NONE ? v : KB_ERR_NONE - 1);
        break;
      case 5: {  // line (proto 0.27): the end of the composition is what the text box shows
        const char* t;
        size_t tl;
        ok = r.readText(t, tl);
        if (ok) copyTail(line, sizeof(line), t, tl);
        c.hasLine = ok;
        break;
      }
      case 6:  // tl (proto 0.32)
        ok = readSmall(r, c.tl);
        c.hasTl = ok;
        break;
      case 7:  // sel (proto 0.32)
        ok = readSel(r, c.selOff, c.selLen);
        break;
      default:
        ok = r.skip();
    }
    if (!ok) return false;
  }
  if (c.kid != kbOpenKid) return false;
  // A typed index past the candidates names nothing.
  if (c.typed != KB_ERR_NONE && c.typed >= c.count) c.typed = KB_ERR_NONE;
  kbRing[kbCandsN % KB_CANDS_RING] = c;
  ++kbCandsN;
  if (c.hasLine) memcpy(kbLineText, line, sizeof(kbLineText));
  return true;
}

bool Link::decodeKbText(const uint8_t* body, const size_t len) {
  if (kbOpenKid == 0 || !kbTextBuf || kbPage.state != KbTextPage::State::Waiting) return false;
  CborReader r(body, len);
  size_t n;
  if (!r.readMap(n)) return false;
  uint32_t kid = 0;
  KbTextPage p = kbPage;
  const char* t = nullptr;
  size_t tlen = 0;
  for (size_t i = 0; i < n; ++i) {
    uint64_t key;
    if (!r.readUint(key)) return false;
    bool ok;
    switch (key) {
      case 0:
        ok = readSmall(r, kid);
        break;
      case 1:
        ok = readSmall(r, p.off);
        break;
      case 2:
        ok = r.readText(t, tlen);
        break;
      case 3:
        ok = readSmall(r, p.tl);
        break;
      case 4:
        ok = readSel(r, p.selOff, p.selLen);
        break;
      default:
        ok = r.skip();
    }
    if (!ok) return false;
  }
  if (kid != kbOpenKid || !t) return false;
  copyText(kbTextBuf, kbTextCap, t, tlen);  // cut on a character boundary when the page is bigger
  p.len = static_cast<uint32_t>(strlen(kbTextBuf));
  p.state = KbTextPage::State::Done;  // until its result says otherwise
  kbPage = p;
  return true;
}

bool Link::decodeKbReplies(const uint8_t* body, const size_t len) {
  if (kbOpenKid == 0) return false;
  CborReader r(body, len);
  size_t n;
  if (!r.readMap(n)) return false;
  uint32_t kid = 0;
  uint8_t count = 0;
  char ids[KB_MAX_TILES][KB_TILE_ID_MAX + 1] = {};
  for (size_t i = 0; i < n; ++i) {
    uint64_t key;
    if (!r.readUint(key)) return false;
    bool ok;
    if (key == 0) {
      ok = readSmall(r, kid);
    } else if (key == 1) {
      size_t tiles;
      ok = r.readArray(tiles);
      for (size_t t = 0; ok && t < tiles; ++t) {
        size_t fields;
        ok = r.readMap(fields);
        char g[KB_TILE_ID_MAX + 1] = {};
        for (size_t f = 0; ok && f < fields; ++f) {
          uint64_t fk;
          ok = r.readUint(fk) && (fk == 0 ? readTextInto(r, g, sizeof(g)) : r.skip());
        }
        // A tile past the device's eight, or without an id, is not drawn, so never named.
        if (ok && g[0] != '\0' && count < KB_MAX_TILES) memcpy(ids[count++], g, sizeof(g));
      }
    } else {
      ok = r.skip();
    }
    if (!ok) return false;
  }
  if (kid != kbOpenKid) return false;
  memcpy(kbTileIds, ids, sizeof(kbTileIds));
  kbTilesN = count;
  return true;
}

bool Link::decodeResult(const uint8_t* body, const size_t len, const uint32_t re) {
  CborReader r(body, len);
  size_t n;
  if (!r.readMap(n)) return false;
  CmdOutcome out;
  out.id = re;
  for (size_t i = 0; i < n; ++i) {
    uint64_t key, v;
    if (!r.readUint(key)) return false;
    bool ok;
    switch (key) {
      case 0:
        ok = r.readBool(out.ok);
        break;
      case 1:
        ok = r.readUint(v);
        out.err = static_cast<uint8_t>(v);
        break;
      case 2:
        ok = readTextInto(r, out.msg, sizeof(out.msg));
        break;
      case 4:  // qi (proto 0.32): the refused question
        ok = r.readUint(v);
        out.qi = static_cast<uint8_t>(v < MAX_QUESTIONS ? v : KB_ERR_NONE);
        break;
      default:
        ok = r.skip();
    }
    if (!ok) return false;
  }
  if (re != 0 && re == kbTextId) {
    kbTextId = 0;
    if (out.ok && kbPage.state == KbTextPage::State::Waiting) {
      kbPage.state = KbTextPage::State::Failed;  // a result without its page
      kbPage.err = AL_RESULT_ERR_STALE;
    } else if (kbPage.state == KbTextPage::State::Waiting || !out.ok) {
      kbPage.state = KbTextPage::State::Failed;
      kbPage.err = out.err;
    } else {
      kbPage.state = KbTextPage::State::Done;
    }
  }
  if (re != 0 && re == kbDoneId) {
    kbDoneId = 0;
    if (out.ok && kbAnswering()) {
      keepDraft();
      closeKeyboard();  // the daemon closed it
    }
  }
  if (re != 0 && re == powerId) {
    powerState = out.ok ? PowerAck::Ok : PowerAck::Refused;
    return false;  // nothing a screen shows: no repaint
  }
  if (re != 0 && re == detailCmdId) {
    detailCmdId = 0;
    if (det.rid) {
      if (!out.ok) det.failed = true;
      if (out.ok) det.done = true;
    } else if (det.sid && !det.done && !det.failed) {
      if (!out.ok) {
        det.failed = true;
        det.err = out.err;
      } else if (det.len >= det.total) {
        det.done = true;
      } else if (det.resumes < DETAIL_RESUMES) {
        ++det.resumes;  // chunks went missing: ask from where the text stopped
        askLastMessage();
      } else {
        det.failed = true;
      }
    }
    return true;
  }
  outcome = out;
  return true;
}

}  // namespace agentlink

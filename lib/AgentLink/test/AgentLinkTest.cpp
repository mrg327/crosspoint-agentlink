#include <AgentLink/Cbor.h>
#include <AgentLink/Frame.h>
#include <AgentLink/Link.h>
#include <AgentLink/Model.h>
#include <AgentLink/Repaint.h>
#include <gtest/gtest.h>

#include <cstring>
#include <string>
#include <vector>

using namespace agentlink;

namespace {

struct Vector {
  const char* group;
  const char* path;
  const char* type;
  const char* hex;
};

const Vector VECTORS[] = {
#include "vectors.inc"
};

std::vector<uint8_t> unhex(const char* hex) {
  std::vector<uint8_t> out;
  for (size_t i = 0; hex[i] && hex[i + 1]; i += 2) {
    out.push_back(static_cast<uint8_t>(std::stoi(std::string(hex + i, 2), nullptr, 16)));
  }
  return out;
}

const Vector& vec(const char* path) {
  for (const auto& v : VECTORS) {
    if (strcmp(v.path, path) == 0) return v;
  }
  ADD_FAILURE() << "no vector " << path;
  return VECTORS[0];
}

std::vector<uint8_t> frameOf(const std::vector<uint8_t>& payload) {
  std::vector<uint8_t> out(MAX_CHUNK + 2);
  out.resize(encodeFrame(payload.data(), payload.size(), out.data(), out.size()));
  return out;
}

// The body bytes (key 3) of an envelope.
std::vector<uint8_t> bodyOf(const std::vector<uint8_t>& env, uint64_t* type = nullptr) {
  CborReader r(env.data(), env.size());
  size_t n = 0;
  EXPECT_TRUE(r.readMap(n));
  for (size_t i = 0; i < n; ++i) {
    uint64_t k = 0;
    EXPECT_TRUE(r.readUint(k));
    if (k == 0 && type) {
      EXPECT_TRUE(r.readUint(*type));
      continue;
    }
    const size_t start = r.offset(env.data());
    EXPECT_TRUE(r.skip());
    if (k == 3) return {env.begin() + start, env.begin() + r.offset(env.data())};
  }
  return {};
}

class FakePort : public LinkPort {
 public:
  std::vector<uint8_t> rx;
  std::vector<uint8_t> tx;
  size_t read(uint8_t* buf, size_t cap) override {
    const size_t n = std::min(cap, rx.size());
    memcpy(buf, rx.data(), n);
    rx.erase(rx.begin(), rx.begin() + n);
    return n;
  }
  void write(const uint8_t* data, size_t len) override { tx.insert(tx.end(), data, data + len); }

  // Frames the device sent since the last call, as payloads.
  std::vector<std::vector<uint8_t>> sent() {
    std::vector<std::vector<uint8_t>> out;
    uint8_t chunk[MAX_CHUNK];
    char line[64];
    Demux d(chunk, sizeof(chunk), line, sizeof(line));
    d.setHandlers([](const uint8_t* p, size_t n,
                     void* ctx) { static_cast<std::vector<std::vector<uint8_t>>*>(ctx)->emplace_back(p, p + n); },
                  nullptr, nullptr, &out);
    d.feed(tx.data(), tx.size());
    tx.clear();
    return out;
  }
};

LinkConfig testConfig() {
  LinkConfig c;
  c.board = "xteink-x4";
  c.fw = "1.0.0";
  const uint8_t uid[8] = {0xA1, 0xB2, 0xC3, 0xD4, 0xE5, 0xF6, 0, 0};
  memcpy(c.uid, uid, 8);
  c.dispW = 480;
  c.dispH = 800;
  c.nbtn = 7;
  return c;
}

struct Fixture {
  FakePort port;
  LinkConfig cfg = testConfig();
  std::unique_ptr<Link> link = std::make_unique<Link>(port, cfg);
  uint32_t now = 1000;

  void deliver(const char* path) {
    const auto f = frameOf(unhex(vec(path).hex));
    link->feed(f.data(), f.size(), now);
  }
  // A session_upd for `sid` carrying one field: `key` with a text or a uint value.
  void sessionUpd(const uint32_t sid, const uint64_t key, const char* text, const uint64_t v = 0) {
    uint8_t buf[512];
    CborWriter w(buf, sizeof(buf));
    w.map(2);
    w.uint(0);
    w.uint(AL_MT_SESSION_UPD);
    w.uint(3);
    w.map(2);
    w.uint(0);
    w.uint(sid);
    w.uint(key);
    if (text) {
      w.text(text);
    } else {
      w.uint(v);
    }
    ASSERT_TRUE(w.ok());
    const auto f = frameOf({buf, buf + w.size()});
    link->feed(f.data(), f.size(), now);
  }
  // A session_upd for `sid` with a state and, when given, seen (key 10) and hush (key 26).
  void finishUpd(const uint32_t sid, const uint8_t state, const int seen = -1, const bool hush = false) {
    uint8_t buf[64];
    CborWriter w(buf, sizeof(buf));
    w.map(2);
    w.uint(0);
    w.uint(AL_MT_SESSION_UPD);
    w.uint(3);
    w.map(2 + (seen >= 0 ? 1 : 0) + (hush ? 1 : 0));
    w.uint(0);
    w.uint(sid);
    w.uint(2);
    w.uint(state);
    if (seen >= 0) {
      w.uint(10);
      w.boolean(seen != 0);
    }
    if (hush) {
      w.uint(26);
      w.boolean(true);
    }
    ASSERT_TRUE(w.ok());
    const auto f = frameOf({buf, buf + w.size()});
    link->feed(f.data(), f.size(), now);
  }
  // A snapshot holding one session: `sid` in `state`, with seen.
  void snapshotOne(const uint32_t sid, const uint8_t state, const bool seen) {
    uint8_t buf[64];
    CborWriter w(buf, sizeof(buf));
    w.map(2);
    w.uint(0);
    w.uint(AL_MT_SNAPSHOT);
    w.uint(3);
    w.map(1);
    w.uint(0);
    w.array(1);
    w.map(3);
    w.uint(0);
    w.uint(sid);
    w.uint(2);
    w.uint(state);
    w.uint(10);
    w.boolean(seen);
    ASSERT_TRUE(w.ok());
    const auto f = frameOf({buf, buf + w.size()});
    link->feed(f.data(), f.size(), now);
  }
  // A detail chunk of session `sid`'s last message `lm`.
  void lastMessageChunk(const uint32_t sid, const uint32_t lm, const std::string& text, const uint32_t off,
                        const uint32_t total) {
    std::vector<uint8_t> buf(text.size() + 64);
    CborWriter w(buf.data(), buf.size());
    w.map(3);
    w.uint(0);
    w.uint(AL_MT_DETAIL);
    w.uint(1);
    w.uint(60);
    w.uint(3);
    w.map(5);
    w.uint(1);
    w.uint(sid);
    w.uint(2);
    w.text(text.c_str());
    w.uint(3);
    w.uint(off);
    w.uint(4);
    w.uint(total);
    w.uint(5);
    w.uint(lm);
    ASSERT_TRUE(w.ok());
    const auto f = frameOf({buf.data(), buf.data() + w.size()});
    link->feed(f.data(), f.size(), now);
  }
  // A result answering envelope `re`: ok, or refused with `err`.
  void result(const uint32_t re, const bool ok, const uint8_t err = 0) {
    uint8_t buf[32];
    CborWriter w(buf, sizeof(buf));
    w.map(4);
    w.uint(0);
    w.uint(AL_MT_RESULT);
    w.uint(1);
    w.uint(61);
    w.uint(2);
    w.uint(re);
    w.uint(3);
    w.map(ok ? 1 : 2);
    w.uint(0);
    w.boolean(ok);
    if (!ok) {
      w.uint(1);
      w.uint(err);
    }
    ASSERT_TRUE(w.ok());
    const auto f = frameOf({buf, buf + w.size()});
    link->feed(f.data(), f.size(), now);
  }
  // Any envelope: type `t` with the body `body` (CBOR bytes).
  void envelope(const uint8_t t, const std::vector<uint8_t>& body) {
    std::vector<uint8_t> buf(body.size() + 16);
    CborWriter w(buf.data(), buf.size());
    w.map(2);
    w.uint(0);
    w.uint(t);
    w.uint(3);
    ASSERT_TRUE(w.ok());
    std::vector<uint8_t> env(buf.begin(), buf.begin() + w.size());
    env.insert(env.end(), body.begin(), body.end());
    const auto f = frameOf(env);
    link->feed(f.data(), f.size(), now);
  }
  // A plain approval request `rid` of session `sid`.
  void approval(const uint32_t rid, const uint32_t sid) {
    uint8_t b[32];
    CborWriter w(b, sizeof(b));
    w.map(4);
    w.uint(0);
    w.uint(rid);
    w.uint(1);
    w.uint(sid);
    w.uint(2);
    w.uint(AL_ATT_KIND_APPROVAL);
    w.uint(6);
    w.array(1);
    w.uint(AL_ACTION_APPROVE);
    ASSERT_TRUE(w.ok());
    envelope(AL_MT_ATTENTION, {b, b + w.size()});
  }
  // Requests until the model holds `MAX_ATTENTIONS`, from rid `first` up.
  void fillAttentions(uint32_t first) {
    while (link->model().attentionCount() < MAX_ATTENTIONS) approval(first++, 2);
  }
  void linkUp() {
    link->tick(now);
    port.sent();
    deliver("base/welcome");
    ASSERT_EQ(link->state(), LinkState::Linked);
  }
};

}  // namespace

// ---- framing ------------------------------------------------------------------------------------

TEST(Frame, CrcCheckValue) {
  const char* s = "123456789";
  EXPECT_EQ(crc16(reinterpret_cast<const uint8_t*>(s), 9), 0x29B1);
}

TEST(Frame, PingFrameMatchesTransportDoc) {
  const auto payload = unhex(vec("base/ping").hex);
  EXPECT_EQ(crc16(payload.data(), payload.size()), 0xC5A5);
  EXPECT_EQ(frameOf(payload), unhex("0002a3080d010903a0c5a500"));
}

TEST(Frame, CobsRoundTripsEdgeLengths) {
  for (size_t len : {1u, 2u, 253u, 254u, 255u, 508u, 1000u, 4096u}) {
    for (int fill : {0, 1, 0x55}) {
      std::vector<uint8_t> data(len);
      for (size_t i = 0; i < len; ++i) data[i] = fill == 0x55 ? static_cast<uint8_t>(i % 7) : fill;
      std::vector<uint8_t> enc(cobsMaxEncoded(len) + 4);
      const size_t n = cobsEncode(data.data(), len, enc.data(), enc.size());
      ASSERT_GT(n, 0u);
      for (size_t i = 0; i < n; ++i) ASSERT_NE(enc[i], 0) << "len " << len;
      const int dec = cobsDecode(enc.data(), n);
      ASSERT_EQ(dec, static_cast<int>(len));
      EXPECT_EQ(std::vector<uint8_t>(enc.begin(), enc.begin() + dec), data);
    }
  }
}

TEST(Frame, CobsRejectsZeroAndOverrun) {
  uint8_t bad1[] = {0x03, 0x01, 0x00};
  EXPECT_EQ(cobsDecode(bad1, sizeof(bad1)), -1);
  uint8_t bad2[] = {0x05, 0x01};
  EXPECT_EQ(cobsDecode(bad2, sizeof(bad2)), -1);
}

TEST(Frame, LargestPayloadFits) {
  std::vector<uint8_t> payload(MAX_PAYLOAD, 0xAB);
  std::vector<uint8_t> out(MAX_CHUNK + 2);
  EXPECT_EQ(encodeFrame(payload.data(), payload.size(), out.data(), out.size()), out.size());
  payload.push_back(1);
  EXPECT_EQ(encodeFrame(payload.data(), payload.size(), out.data(), out.size()), 0u);
}

struct DemuxLog {
  std::vector<std::vector<uint8_t>> frames;
  std::vector<std::string> lines;
  int bad = 0;
};

static void demuxAll(const std::vector<uint8_t>& stream, DemuxLog& log, size_t chunkCap = MAX_CHUNK) {
  std::vector<uint8_t> chunk(chunkCap);
  char line[64];
  Demux d(chunk.data(), chunk.size(), line, sizeof(line));
  d.setHandlers([](const uint8_t* p, size_t n, void* c) { static_cast<DemuxLog*>(c)->frames.emplace_back(p, p + n); },
                [](const char* s, size_t n, void* c) { static_cast<DemuxLog*>(c)->lines.emplace_back(s, n); },
                [](void* c) { ++static_cast<DemuxLog*>(c)->bad; }, &log);
  // Byte by byte, as a slow serial port delivers it.
  for (uint8_t b : stream) d.feed(&b, 1);
}

TEST(Demux, SeparatesFramesFromTextAndCommands) {
  std::vector<uint8_t> s;
  const std::string cmd1 = "CMD:SCREENSHOT\n";
  s.insert(s.end(), cmd1.begin(), cmd1.end());
  const auto ping = frameOf(unhex(vec("base/ping").hex));
  s.insert(s.end(), ping.begin(), ping.end());
  const std::string cmd2 = "CMD:KEY CONFIRM\n";
  s.insert(s.end(), cmd2.begin(), cmd2.end());
  const auto snap = frameOf(unhex(vec("base/snapshot_two").hex));
  s.insert(s.end(), snap.begin(), snap.end());
  DemuxLog log;
  demuxAll(s, log);
  ASSERT_EQ(log.lines.size(), 2u);
  EXPECT_EQ(log.lines[0], "CMD:SCREENSHOT");
  EXPECT_EQ(log.lines[1], "CMD:KEY CONFIRM");
  ASSERT_EQ(log.frames.size(), 2u);
  EXPECT_EQ(log.frames[0], unhex(vec("base/ping").hex));
  EXPECT_EQ(log.frames[1], unhex(vec("base/snapshot_two").hex));
  EXPECT_EQ(log.bad, 0);
}

TEST(Demux, CorruptFrameIsReportedNotDelivered) {
  auto f = frameOf(unhex(vec("base/snapshot_two").hex));
  f[10] ^= 0x01;
  DemuxLog log;
  demuxAll(f, log);
  EXPECT_TRUE(log.frames.empty());
  EXPECT_EQ(log.bad, 1);
}

TEST(Demux, OverlongChunkIsDropped) {
  std::vector<uint8_t> s{0};
  s.insert(s.end(), 300, 0x81);
  s.push_back(0);
  const auto ping = frameOf(unhex(vec("base/ping").hex));
  s.insert(s.end(), ping.begin(), ping.end());
  DemuxLog log;
  demuxAll(s, log, 64);
  EXPECT_EQ(log.bad, 1);
  ASSERT_EQ(log.frames.size(), 1u);  // the next frame still decodes
}

// ---- CBOR ---------------------------------------------------------------------------------------

TEST(Cbor, EveryVectorParsesAndSkipsExactly) {
  for (const auto& v : VECTORS) {
    const auto bytes = unhex(v.hex);
    CborReader r(bytes.data(), bytes.size());
    EXPECT_TRUE(r.skip()) << v.path;
    EXPECT_TRUE(r.atEnd()) << v.path;
  }
}

TEST(Cbor, WriterEncodesShortestHeads) {
  uint8_t buf[64];
  CborWriter w(buf, sizeof(buf));
  w.uint(23);
  w.uint(24);
  w.uint(1250);
  w.uint(0x516A52ED);
  w.sint(-480);
  w.text("ab");
  w.boolean(true);
  ASSERT_TRUE(w.ok());
  EXPECT_EQ(std::vector<uint8_t>(buf, buf + w.size()), unhex("17181819"
                                                             "04e2"
                                                             "1a516a52ed"
                                                             "3901df"
                                                             "626162"
                                                             "f5"));
}

TEST(Cbor, WriterReportsOverflow) {
  uint8_t buf[2];
  CborWriter w(buf, sizeof(buf));
  w.text("abc");
  EXPECT_FALSE(w.ok());
}

TEST(Cbor, ReaderRejectsTruncationAndIndefinite) {
  const auto bytes = unhex("a3000d0109");  // map of 3, cut short
  CborReader r(bytes.data(), bytes.size());
  EXPECT_FALSE(r.skip());
  const auto indef = unhex("9f01ff");
  CborReader r2(indef.data(), indef.size());
  EXPECT_FALSE(r2.skip());
}

// ---- model --------------------------------------------------------------------------------------

TEST(Model, CopyTextCutsOnCharacterBoundary) {
  char dst[5];
  EXPECT_FALSE(copyText(dst, sizeof(dst), "ab\xE2\x80\xA6z", 6));  // "ab…z"
  EXPECT_STREQ(dst, "ab");
  EXPECT_TRUE(copyText(dst, sizeof(dst), "abcd", 4));
  EXPECT_STREQ(dst, "abcd");
}

TEST(Model, FullModelKeepsHigherRankedSessions) {
  Model m;
  for (uint32_t sid = 1; sid <= MAX_SESSIONS; ++sid) {
    Session* s = m.sessionFor(sid, true, 1);
    ASSERT_NE(s, nullptr);
    s->state = AL_SESS_STATE_IDLE;
    s->tst = sid;
  }
  EXPECT_EQ(m.sessionFor(100, true, sessionRank(Session{})), nullptr);  // another idle one: dropped
  Session waiting;
  waiting.state = AL_SESS_STATE_INPUT;
  Session* s = m.sessionFor(101, true, sessionRank(waiting));
  ASSERT_NE(s, nullptr);  // displaced the oldest idle one (sid 1)
  EXPECT_EQ(m.sessionCount(), MAX_SESSIONS);
  EXPECT_EQ(m.sessionFor(1, false, 0), nullptr);
}

TEST(Model, AttentionsAreBounded) {
  Model m;
  for (uint32_t rid = 1; rid <= MAX_ATTENTIONS; ++rid) ASSERT_NE(m.addAttention(rid), nullptr);
  EXPECT_EQ(m.addAttention(MAX_ATTENTIONS + 1), nullptr);
  EXPECT_TRUE(m.attentionOverflow());
  m.clearAttention(1);
  EXPECT_EQ(m.attentionCount(), MAX_ATTENTIONS - 1);
  EXPECT_EQ(m.attention(0).rid, 2u);
}

TEST(Model, SizeStaysWithinBudget) {
  // The whole link (buffers, model, detail) is allocated once while the link is up. These are the X4 Pro's
  // limits (6 x 6 questions with descriptions, caps.tc texts, 8 KB envelopes); the link lives in PSRAM there.
  EXPECT_LT(sizeof(Link), 68u * 1024u);
  printf("sizeof(Link) = %zu, Model = %zu, Attention = %zu, Session = %zu\n", sizeof(Link), sizeof(Model),
         sizeof(Attention), sizeof(Session));
}

// ---- link: decoding every vector ------------------------------------------------------------------

TEST(Link, HelloIsADeskWithTheImplementedFeatures) {
  Fixture fx;
  fx.link->tick(fx.now);
  auto sent = fx.port.sent();
  ASSERT_EQ(sent.size(), 1u);
  uint64_t type = 0;
  const auto body = bodyOf(sent[0], &type);
  EXPECT_EQ(type, static_cast<uint64_t>(AL_MT_HELLO));
  // proto [0, 36], dev {class desk, board, fw, uid as an 8-byte bstr}
  const std::string want =
      "a300820018"
      "24"
      "01a4000101"
      "69"
      "787465696e6b2d7834"
      "02"
      "65312e302e30"
      "0348a1b2c3d4e5f60000";
  EXPECT_EQ(std::vector<uint8_t>(body.begin(), body.begin() + want.size() / 2), unhex(want.c_str()));
  // caps feats [focus, ack, approve, reply], ql [6, 6] (proto 0.32) and tc (0.33) close the body
  const auto tail = unhex(
      "0884"
      "00010203"
      "0b820606"
      "0ca4000101187802190280031830");
  EXPECT_TRUE(std::equal(tail.rbegin(), tail.rend(), body.rbegin()));
}

TEST(Link, HelloAdvertisesTheKeyboardWhenTheScreenHasOne) {
  Fixture fx;
  fx.cfg.keys = true;
  fx.link = std::make_unique<Link>(fx.port, fx.cfg);
  fx.link->tick(fx.now);
  const auto body = bodyOf(fx.port.sent()[0]);
  // feats [focus, ack, approve, reply, keys]: keys is 8, inside feats' 0..8; no new minor
  const auto tail = unhex(
      "0885"
      "0001020308"
      "0b820606"
      "0ca4000101187802190280031830");
  EXPECT_TRUE(std::equal(tail.rbegin(), tail.rend(), body.rbegin()));
  EXPECT_EQ(std::vector<uint8_t>(body.begin(), body.begin() + 6), unhex("a30082001824"));  // [0, 36]
}

// caps.tc (proto 0.33): the vector's limits encode as core's do; the X4 Pro's below.
TEST(Link, TextCapsEncodeLikeTheVector) {
  const auto want = unhex(vec("base/hello_text_caps").hex);
  uint16_t limits[TC_FIELDS];
  for (int i = 0; i < TC_FIELDS; ++i) limits[i] = TC_DEFAULT[i];
  limits[TC_TITLE] = 120;
  limits[TC_TEXT] = 640;
  limits[TC_OPT] = 64;
  limits[TC_AQ] = 480;
  limits[TC_AD] = 240;
  limits[TC_REPO] = 64;
  limits[TC_BR] = 64;
  limits[TC_SUM] = 240;
  limits[TC_SQ] = 360;
  uint8_t b[64];
  CborWriter w(b, sizeof(b));
  w.uint(12);
  writeTextCaps(w, AL_CHARSET_UNICODE, limits);
  ASSERT_TRUE(w.ok());
  // tc is the vector's last caps key, so its encoding ends the envelope.
  ASSERT_GE(want.size(), w.size());
  EXPECT_TRUE(std::equal(b, b + w.size(), want.end() - w.size()));

  // All defaults: cs alone.
  for (int i = 0; i < TC_FIELDS; ++i) limits[i] = TC_DEFAULT[i];
  CborWriter d(b, sizeof(b));
  writeTextCaps(d, AL_CHARSET_LATIN1, limits);
  EXPECT_EQ(std::vector<uint8_t>(b, b + d.size()), unhex("a10000"));
}

// The X4 Pro's caps.tc limits hold their texts whole, multi-byte ones too.
TEST(Link, TextAtTheTextCapsLimitsIsKeptWhole) {
  Fixture fx;
  fx.linkUp();
  // n bytes of a repeated 2-byte character (Cyrillic "Ж", D0 96), ending on an ASCII byte when n is odd.
  const auto text = [](size_t n) {
    std::string t;
    while (t.size() + 2 <= n) t += "\xD0\x96";
    if (t.size() < n) t += "x";
    return t;
  };
  const std::string title = text(TC_LIMIT[TC_TITLE]), body = text(TC_LIMIT[TC_TEXT]), opt = text(TC_LIMIT[TC_OPT]);
  std::vector<uint8_t> b(2048);
  CborWriter w(b.data(), b.size());
  w.map(6);
  w.uint(0);
  w.uint(40);
  w.uint(1);
  w.uint(2);
  w.uint(2);
  w.uint(AL_ATT_KIND_APPROVAL);
  w.uint(3);
  w.text(title.c_str());
  w.uint(4);
  w.text(body.c_str());
  w.uint(5);
  w.array(1);
  w.text(opt.c_str());
  ASSERT_TRUE(w.ok());
  fx.envelope(AL_MT_ATTENTION, {b.begin(), b.begin() + w.size()});
  const Attention* a = fx.link->model().attentionFor(40);
  ASSERT_NE(a, nullptr);
  EXPECT_EQ(std::string(a->title), title);
  EXPECT_EQ(std::string(a->text), body);
  EXPECT_EQ(std::string(a->opts[0]), opt);

  const std::string q = text(TC_LIMIT[TC_SQ]);
  fx.sessionUpd(2, 17, q.c_str());
  bool found = false;
  for (size_t i = 0; i < fx.link->model().sessionCount(); ++i) {
    const Session& s = fx.link->model().session(i);
    if (s.sid != 2) continue;
    found = true;
    EXPECT_EQ(std::string(s.q), q);
  }
  EXPECT_TRUE(found);
}

TEST(Link, HelloRetriesUntilWelcomedThenRehellosAfterSilence) {
  Fixture fx;
  fx.link->tick(fx.now);
  EXPECT_EQ(fx.port.sent().size(), 1u);
  fx.now += HELLO_RETRY_MS - 1;
  fx.link->tick(fx.now);
  EXPECT_TRUE(fx.port.sent().empty());
  fx.now += 1;
  fx.link->tick(fx.now);
  EXPECT_EQ(fx.port.sent().size(), 1u);
  fx.deliver("base/welcome");
  EXPECT_EQ(fx.link->state(), LinkState::Linked);
  EXPECT_STREQ(fx.link->hostName(), "dev-mac");
  fx.now += SILENCE_REHELLO_MS - 1;
  fx.link->tick(fx.now);
  EXPECT_TRUE(fx.port.sent().empty());
  fx.now += 1;
  fx.link->tick(fx.now);
  EXPECT_EQ(fx.link->state(), LinkState::Searching);
  EXPECT_EQ(fx.port.sent().size(), 1u);
}

TEST(Link, PingIsAnsweredWithPong) {
  Fixture fx;
  fx.linkUp();
  fx.deliver("base/ping");
  auto sent = fx.port.sent();
  ASSERT_EQ(sent.size(), 1u);
  // pong {t 14, id, re 9, body {}}: the vector's shape with our own id
  const auto& p = sent[0];
  ASSERT_EQ(p.size(), 9u);
  EXPECT_EQ(p[0], 0xA4);
  EXPECT_EQ(p[2], 0x0E);
  EXPECT_EQ(std::vector<uint8_t>(p.end() - 4, p.end()), unhex("020903a0"));
}

TEST(Link, WelcomesWithExtensionKeysStillLink) {
  for (const char* path : {"base/welcome_replies", "base/welcome_done_buzz", "ext/keys/welcome_keys",
                           "ext/pointer/welcome_pointer", "ext/voice/welcome_voice"}) {
    Fixture fx;
    fx.link->tick(fx.now);
    fx.deliver(path);
    EXPECT_EQ(fx.link->state(), LinkState::Linked) << path;
  }
}

TEST(Link, SnapshotDeltasAndGone) {
  Fixture fx;
  fx.linkUp();
  fx.deliver("base/snapshot_two");
  const Model& m = fx.link->model();
  ASSERT_EQ(m.sessionCount(), 2u);
  EXPECT_EQ(m.session(0).sid, 1u);
  EXPECT_EQ(m.session(0).agent, AL_AGENT_COPILOT);
  EXPECT_EQ(m.session(0).state, AL_SESS_STATE_WORK);
  EXPECT_STREQ(m.session(0).repo, "m5-agent-link");
  EXPECT_STREQ(m.session(0).tool, "bash");
  EXPECT_STREQ(m.session(0).sum, "Running tests");
  EXPECT_EQ(m.session(1).state, AL_SESS_STATE_INPUT);
  EXPECT_EQ(m.session(1).sub, AL_INPUT_SUB_APPROVAL);
  EXPECT_STREQ(m.session(1).repo, "webapp");

  fx.deliver("base/session_delta_done");
  EXPECT_EQ(m.session(0).state, AL_SESS_STATE_DONE);
  EXPECT_EQ(m.session(0).tst, 1793995300u);
  EXPECT_STREQ(m.session(0).repo, "m5-agent-link");  // untouched by the delta

  fx.deliver("base/session_ask");
  EXPECT_STREQ(m.session(0).q, "Should I flash it now?");

  fx.deliver("base/gone");  // sid 2
  ASSERT_EQ(m.sessionCount(), 1u);
  EXPECT_EQ(m.session(0).sid, 1u);

  // A new snapshot replaces the set.
  fx.deliver("base/snapshot_two");
  EXPECT_EQ(m.sessionCount(), 2u);
}

TEST(Link, ApprovalAttentionAndClear) {
  Fixture fx;
  fx.linkUp();
  fx.deliver("base/attention_approval");
  const Model& m = fx.link->model();
  ASSERT_EQ(m.attentionCount(), 1u);
  const Attention& a = m.attention(0);
  EXPECT_EQ(a.rid, 7u);
  EXPECT_EQ(a.sid, 2u);
  EXPECT_EQ(a.kind, AL_ATT_KIND_APPROVAL);
  EXPECT_STREQ(a.title, "Run shell command");
  EXPECT_STREQ(a.text, "npm test -- --watch=false");
  EXPECT_TRUE(a.offers(AL_ACTION_APPROVE));
  EXPECT_TRUE(a.offers(AL_ACTION_DENY));
  EXPECT_TRUE(a.offers(AL_ACTION_FOCUS));
  EXPECT_FALSE(a.offers(AL_ACTION_REPLY));
  EXPECT_EQ(a.expUnix, 1793995450u);

  fx.deliver("base/clear_answered_pc");  // rid 7
  EXPECT_EQ(m.attentionCount(), 0u);
}

TEST(Link, GrantsRulesAndQuestions) {
  Fixture fx;
  fx.linkUp();
  fx.deliver("base/attention_permission_grants");
  const Attention* g = fx.link->model().attentionFor(9);
  ASSERT_NE(g, nullptr);
  EXPECT_EQ(g->optCount, 3);
  EXPECT_STREQ(g->opts[1], "Yes, don't ask again");
  EXPECT_EQ(g->grantMask, 3);

  fx.deliver("base/attention_standing_rule");
  const Attention* s = fx.link->model().attentionFor(12);
  ASSERT_NE(s, nullptr);
  EXPECT_TRUE(s->hasRule);
  EXPECT_STREQ(s->rule, "Bash(npm test:*)");
  EXPECT_EQ(s->ruleScope, AL_RULE_SCOPE_PROJECT);
  EXPECT_TRUE(s->ruleWide);
  EXPECT_EQ(s->leftMs, 60000u);
  EXPECT_EQ(Link::ruleHash(s->rule, s->ruleScope, s->ruleWide), 0x516A52EDu);
  EXPECT_EQ(Link::ruleHash("", AL_RULE_SCOPE_SESSION, false), 0x4AB0F7B7u);

  fx.deliver("base/clear_expired");  // rid 10: not held, no change
  EXPECT_EQ(fx.link->model().attentionCount(), 2u);
  fx.fillAttentions(100);
  fx.deliver("base/attention_ask_questions");  // one more: does not fit
  EXPECT_TRUE(fx.link->model().attentionOverflow());

  Fixture q;
  q.linkUp();
  q.deliver("base/attention_ask_questions");
  const Attention* a = q.link->model().attentionFor(21);
  ASSERT_NE(a, nullptr);
  ASSERT_EQ(a->questionCount, 2);
  EXPECT_STREQ(a->questions[0].header, "Framework");
  EXPECT_STREQ(a->questions[0].opts[0], "React");
  EXPECT_EQ(a->questions[0].optCount, 2);
  EXPECT_FALSE(a->questions[0].multi);
  EXPECT_TRUE(a->questions[1].multi);
  EXPECT_STREQ(a->questions[1].opts[1], "Tests");
}

TEST(Link, OverflowedRequestIsFetchedAgainAfterAClear) {
  Fixture fx;
  fx.linkUp();
  fx.deliver("base/attention_approval");           // rid 7
  fx.deliver("base/attention_permission_grants");  // rid 9
  fx.fillAttentions(100);
  fx.deliver("base/attention_standing_rule");  // rid 12: overflow
  fx.port.sent();
  fx.deliver("base/clear_answered_pc");  // rid 7
  fx.now += MIN_RESYNC_GAP_MS;
  fx.link->tick(fx.now);
  auto sent = fx.port.sent();
  ASSERT_EQ(sent.size(), 1u);
  uint64_t type = 0;
  bodyOf(sent[0], &type);
  EXPECT_EQ(type, static_cast<uint64_t>(AL_MT_HELLO));
}

TEST(Link, CorruptFrameWhileLinkedAsksForResync) {
  Fixture fx;
  fx.linkUp();
  auto f = frameOf(unhex(vec("base/snapshot_two").hex));
  f[12] ^= 0x40;
  fx.link->feed(f.data(), f.size(), fx.now);
  EXPECT_EQ(fx.link->badFrames(), 1u);
  fx.now += MIN_RESYNC_GAP_MS;
  fx.link->tick(fx.now);
  EXPECT_EQ(fx.port.sent().size(), 1u);  // a hello
}

TEST(Link, DetailChunksAndResults) {
  Fixture fx;
  fx.linkUp();
  fx.deliver("base/attention_approval");  // rid 7
  ASSERT_NE(fx.link->fetchDetail(7), 0u);
  auto sent = fx.port.sent();
  ASSERT_EQ(sent.size(), 1u);
  // {op detail, sid 2, rid 7, arg 0}
  EXPECT_EQ(bodyOf(sent[0]), unhex("a400070102020703"
                                   "00"));
  // The vector's chunk is for rid 10 at offset 512: not ours, ignored.
  fx.deliver("base/detail_chunk");
  EXPECT_EQ(fx.link->detail().len, 0u);
  fx.deliver("base/detail_last_message");  // no rid: a last-message chunk, ignored
  EXPECT_EQ(fx.link->detail().len, 0u);
  // Our own two chunks.
  const auto chunk = [&](const char* text, uint32_t off, uint32_t total) {
    uint8_t buf[256];
    CborWriter w(buf, sizeof(buf));
    w.map(3);
    w.uint(0);
    w.uint(AL_MT_DETAIL);
    w.uint(1);
    w.uint(50);
    w.uint(3);
    w.map(5);
    w.uint(0);
    w.uint(7);
    w.uint(1);
    w.uint(2);
    w.uint(2);
    w.text(text);
    w.uint(3);
    w.uint(off);
    w.uint(4);
    w.uint(total);
    const auto f = frameOf(std::vector<uint8_t>(buf, buf + w.size()));
    fx.link->feed(f.data(), f.size(), fx.now);
  };
  chunk("hello ", 0, 11);
  EXPECT_FALSE(fx.link->detail().done);
  chunk("world", 6, 11);
  EXPECT_TRUE(fx.link->detail().done);
  EXPECT_STREQ(fx.link->detail().text, "hello world");

  fx.deliver("base/result_stale");  // re 6: an outcome for some command
  EXPECT_EQ(fx.link->lastOutcome().id, 6u);
  EXPECT_FALSE(fx.link->lastOutcome().ok);
  EXPECT_EQ(fx.link->lastOutcome().err, AL_RESULT_ERR_STALE);
}

TEST(Link, EveryBaseVectorDecodesWithoutHarm) {
  for (const auto& v : VECTORS) {
    if (strcmp(v.group, "base") != 0) continue;
    Fixture fx;
    fx.linkUp();
    fx.deliver("base/snapshot_two");
    fx.deliver(v.path);
    // Device-to-daemon types (hello, cmd, pong, batt, log) are not for us: no model change.
    EXPECT_EQ(fx.link->state(), LinkState::Linked) << v.path;
    EXPECT_LE(fx.link->model().sessionCount(), MAX_SESSIONS) << v.path;
  }
}

TEST(Link, ExtensionMessagesAreIgnored) {
  for (const auto& v : VECTORS) {
    if (strcmp(v.group, "ext") != 0) continue;
    Fixture fx;
    fx.linkUp();
    fx.deliver("base/snapshot_two");
    const uint32_t before = fx.link->version();
    fx.port.sent();
    fx.deliver(v.path);
    EXPECT_EQ(fx.link->model().sessionCount(), 2u) << v.path;
    EXPECT_TRUE(fx.port.sent().empty()) << v.path;  // never answered
    if (strncmp(v.type, "welcome", 7) != 0) {
      EXPECT_EQ(fx.link->version(), before) << v.path;
    }
  }
}

// ---- link: encoding commands against the vectors --------------------------------------------------

TEST(Link, CommandsEncodeLikeTheVectors) {
  Fixture fx;
  fx.linkUp();
  // A request matching the cmd vectors: rid 7 / 9 / 10 / 12 / 21, sid 2 (21: sid 3).
  fx.deliver("base/attention_approval");  // rid 7, sid 2
  ASSERT_NE(fx.link->approve(7, 1250), 0u);
  EXPECT_EQ(bodyOf(fx.port.sent()[0]), bodyOf(unhex(vec("base/cmd_approve").hex)));

  EXPECT_EQ(fx.link->approve(7, 999), 0u);  // under the floor: never sent
  EXPECT_TRUE(fx.port.sent().empty());

  ASSERT_NE(fx.link->focus(2, 0), 0u);
  EXPECT_EQ(bodyOf(fx.port.sent()[0]), bodyOf(unhex(vec("base/cmd_focus").hex)));

  fx.deliver("base/clear_answered_pc");
  fx.deliver("base/attention_permission_grants");  // rid 9, sid 2
  ASSERT_NE(fx.link->reply(9, 2, 0), 0u);          // "No": not a grant, no hold needed
  auto r = bodyOf(fx.port.sent()[0]);
  EXPECT_EQ(r, unhex("a40005010202090302"));
  EXPECT_EQ(fx.link->reply(9, 1, 1000), 0u);  // a granting option needs the grant hold
  ASSERT_NE(fx.link->reply(9, 1, 1600), 0u);
  fx.port.sent();

  fx.deliver("base/attention_standing_rule");  // rid 12
  ASSERT_NE(fx.link->approveRule(12, 1600), 0u);
  EXPECT_EQ(bodyOf(fx.port.sent()[0]), bodyOf(unhex(vec("base/cmd_approve_rule").hex)));
  EXPECT_EQ(fx.link->approveRule(12, 1499), 0u);

  ASSERT_NE(fx.link->deny(12), 0u);
  EXPECT_EQ(bodyOf(fx.port.sent()[0]), unhex("a300040102020c"));

  Fixture q;
  q.linkUp();
  q.deliver("base/attention_ask_questions");  // rid 21, sid 3
  const uint8_t picks[2] = {1, 3};
  ASSERT_NE(q.link->answer(21, picks, 2, 1250), 0u);
  EXPECT_EQ(bodyOf(q.port.sent()[0]), bodyOf(unhex(vec("base/cmd_answer").hex)));
  EXPECT_EQ(q.link->answer(21, picks, 1, 1250), 0u);  // one pick per question

  // The vectors' own reply / detail / handback bodies, for a request of the same ids.
  EXPECT_EQ(bodyOf(unhex(vec("base/cmd_reply").hex)), unhex("a40005010202090301"));
  EXPECT_EQ(bodyOf(unhex(vec("base/cmd_focus_handback").hex)), unhex("a300000102020a"));
}

TEST(Link, CommandsNeedALink) {
  Fixture fx;
  EXPECT_EQ(fx.link->ack(1), 0u);
  fx.linkUp();
  EXPECT_NE(fx.link->ack(1), 0u);
  EXPECT_EQ(bodyOf(fx.port.sent()[0]), unhex("a200010101"));
}

TEST(Link, TextLinesReachTheHandler) {
  Fixture fx;
  std::string got;
  fx.link->setLineHandler([](const char* s, size_t n, void* ctx) { static_cast<std::string*>(ctx)->assign(s, n); },
                          &got);
  fx.linkUp();
  const std::string line = "CMD:KEY NEXT\n";
  fx.link->feed(reinterpret_cast<const uint8_t*>(line.data()), line.size(), fx.now);
  EXPECT_EQ(got, "CMD:KEY NEXT");
}

// ---- repaints -----------------------------------------------------------------------------------

TEST(Repaint, FnvMatchesTheReferenceValues) {
  Fnv empty;
  EXPECT_EQ(empty.value(), 0x811C9DC5u);
  Fnv a;
  a.add("a", 1);
  EXPECT_EQ(a.value(), 0xE40C292Cu);
  Fnv split1, split2;  // strings carry their terminator
  split1.add("ab");
  split1.add("c");
  split2.add("a");
  split2.add("bc");
  EXPECT_NE(split1.value(), split2.value());
}

TEST(Link, InvisibleSessionDeltasDoNotBumpTheVersion) {
  Fixture fx;
  fx.linkUp();
  fx.deliver("base/snapshot_two");  // sid 1 working, sid 2 waiting
  const Model& m = fx.link->model();
  const uint32_t v = fx.link->version();

  fx.sessionUpd(1, 6, "grep");  // tool: kept, not shown
  EXPECT_STREQ(m.session(0).tool, "grep");
  fx.sessionUpd(1, 8, nullptr, 1793999999);  // tst: no reorder across ranks
  EXPECT_EQ(m.session(0).tst, 1793999999u);
  fx.sessionUpd(1, 21, nullptr, 40);                 // ctx
  fx.sessionUpd(1, 3, nullptr, 1);                   // sub
  fx.sessionUpd(1, 2, nullptr, AL_SESS_STATE_WORK);  // the same state again
  fx.sessionUpd(1, 9, "Running tests");              // the same summary again
  fx.deliver("base/snapshot_two");                   // the same snapshot again
  EXPECT_EQ(fx.link->version(), v);

  fx.sessionUpd(1, 9, "Linting");
  EXPECT_NE(fx.link->version(), v);
  const uint32_t v2 = fx.link->version();
  fx.sessionUpd(1, 2, nullptr, AL_SESS_STATE_DONE);
  EXPECT_NE(fx.link->version(), v2);
  const uint32_t v3 = fx.link->version();
  fx.sessionUpd(5, 9, "new one");  // a new session shows
  EXPECT_NE(fx.link->version(), v3);
}

TEST(Link, ToolCallsBuildTheStepHistory) {
  Fixture fx;
  fx.linkUp();
  ASSERT_NE(fx.link->unixNow(), 0u);  // the welcome's time sync
  const uint32_t t0 = fx.link->unixNow();
  fx.deliver("base/snapshot_two");
  const Model& m = fx.link->model();
  const auto& s = m.session(0);
  ASSERT_EQ(s.sid, 1u);
  const Step before = s.steps[0];

  fx.now += 5000;
  fx.sessionUpd(1, 6, "Bash");
  EXPECT_EQ(s.steps[0], Step::Run);
  EXPECT_EQ(s.stepAt[0], t0 + 5);
  EXPECT_EQ(s.steps[1], before);
  fx.sessionUpd(1, 6, "Bash");  // the same tool again, no step count: no new step
  EXPECT_EQ(s.steps[1], before);
  fx.sessionUpd(1, 15, nullptr, 7);  // a step count alone is not a call
  fx.sessionUpd(1, 6, "Edit");
  fx.sessionUpd(1, 6, "Grep");
  EXPECT_EQ(s.steps[0], Step::Search);
  EXPECT_EQ(s.steps[1], Step::Edit);
  EXPECT_EQ(s.steps[2], Step::Run);
  fx.deliver("base/snapshot_two");  // its tool differs from Grep: one more step, history kept
  EXPECT_EQ(s.steps[1], Step::Search);
  EXPECT_EQ(s.steps[2], Step::Edit);
  fx.deliver("base/snapshot_two");  // the same snapshot again: nothing new
  EXPECT_EQ(s.steps[1], Step::Search);
  EXPECT_EQ(stepOf("WebFetch"), Step::Web);
  EXPECT_EQ(stepOf("Read"), Step::Read);
  EXPECT_EQ(stepOf("mcp__x__y"), Step::Other);
  EXPECT_EQ(stepOf(""), Step::None);
}

TEST(Link, RequestResentUnchangedDoesNotBumpTheVersion) {
  Fixture fx;
  fx.linkUp();
  uint32_t v = fx.link->version();
  fx.deliver("base/attention_approval");
  EXPECT_NE(fx.link->version(), v);
  v = fx.link->version();
  fx.now += 500;  // arrival time is not shown
  fx.deliver("base/attention_approval");
  EXPECT_EQ(fx.link->version(), v);

  fx.deliver("base/attention_permission_grants");
  v = fx.link->version();
  fx.deliver("base/attention_standing_rule");  // overflow: shows as a count
  EXPECT_NE(fx.link->version(), v);
  v = fx.link->version();
  fx.deliver("base/attention_standing_rule");
  EXPECT_EQ(fx.link->version(), v);
}

TEST(Repaint, OnlyUrgentContentRepaintsOnItsOwn) {
  RepaintGate g;
  EXPECT_TRUE(g.due(1, 10, 0));  // nothing shown yet
  g.show(1, 10, 0);
  EXPECT_FALSE(g.due(1, 10, 100000));  // the same content never repaints

  // Cosmetic only: never repaints on its own, however long it waits.
  EXPECT_FALSE(g.due(1, 11, 1000));
  EXPECT_FALSE(g.due(1, 11, 3600000));

  // Urgent: at once (cosmetic changes ride along), but not twice within the burst floor.
  const uint32_t t = 3600000;
  EXPECT_TRUE(g.due(2, 12, t));
  g.show(2, 12, t);
  EXPECT_FALSE(g.due(1, 13, t + URGENT_REPAINT_MS - 1));
  EXPECT_TRUE(g.due(1, 13, t + URGENT_REPAINT_MS));

  // millis() wraps.
  RepaintGate w;
  w.show(1, 1, 0xFFFFFF00u);
  EXPECT_TRUE(w.due(2, 2, 0xFFFFFF00u + URGENT_REPAINT_MS));
  EXPECT_FALSE(w.due(2, 2, 0x100u));
}

// Desk mode (PLAN 7.11): cosmetic changes repaint too, at most once a minute; urgent ones keep their
// 3 s floor.
TEST(Repaint, TouchGuardWaitsForThePaintAndHalfASecond) {
  TouchGuard g;
  EXPECT_TRUE(g.live(10000));   // nothing armed: live
  g.arm();                      // the last page's buttons are asked for
  EXPECT_FALSE(g.live(10000));  // not on the panel yet
  const uint32_t seq = g.drawing();
  g.shown(seq, 10500);  // on the panel at 10.5 s
  EXPECT_FALSE(g.live(10600));
  EXPECT_FALSE(g.live(10999));
  EXPECT_TRUE(g.live(11000));
}

TEST(Repaint, TouchGuardIgnoresAPaintThatBeganBeforeTheArm) {
  TouchGuard g;
  const uint32_t early = g.drawing();  // a paint already under way
  g.arm();
  g.shown(early, 1000);  // it lands, but it may not show what the arm was for
  EXPECT_FALSE(g.live(5000));
  const uint32_t late = g.drawing();
  g.shown(late, 6000);
  EXPECT_FALSE(g.live(6400));
  EXPECT_TRUE(g.live(6500));
  // Armed again before the second paint lands: still dead.
  g.arm();
  g.shown(late, 7000);
  EXPECT_FALSE(g.live(9000));
}

TEST(Repaint, AHoldKeepsItsButtonThroughItsOwnArmedPaint) {
  // A typed form's Send, held: the press starts on a settled board.
  TouchGuard g;
  const uint32_t board = 0xB0A2Du;
  g.shown(g.drawing(), 1000);
  EXPECT_TRUE(touchCounts(false, 0, board, board, g.live(2000)));
  const uint32_t pressBoard = board;  // Down at 2.0 s
  // Armed at 3.0 s with no motor: the button inverts (one paint, the board unchanged), on the
  // panel at 3.3 s. The finger lifts at 3.5 s, inside the settle wait that paint started.
  g.shown(g.drawing(), 3300);
  EXPECT_FALSE(g.live(3500));
  EXPECT_TRUE(touchCounts(true, pressBoard, board, board, g.live(3500)));  // the release sends
  // A new press there and then still waits for the settle.
  EXPECT_FALSE(touchCounts(false, 0, board, board, g.live(3500)));
  EXPECT_TRUE(touchCounts(false, 0, board, board, g.live(3800)));
  // The board changed under the hold (the request went, the answers moved): the button goes,
  // painted or not, settled or not.
  const uint32_t moved = 0x5EEDu;
  EXPECT_FALSE(touchCounts(true, pressBoard, moved, board, g.live(9000)));
  g.arm();
  g.shown(g.drawing(), 10000);
  EXPECT_FALSE(touchCounts(true, pressBoard, moved, moved, g.live(11000)));
  EXPECT_TRUE(touchCounts(false, 0, moved, moved, g.live(11000)));
}

TEST(Repaint, ALinkThatFlapsShowsLostRarely) {
  LinkShown l;
  EXPECT_FALSE(l.lost(true, 1000));
  // Down: not shown lost for the first 10 s.
  EXPECT_FALSE(l.lost(false, 2000));
  EXPECT_FALSE(l.lost(false, 2000 + LINK_LOST_AFTER_MS - 1));
  EXPECT_TRUE(l.lost(false, 2000 + LINK_LOST_AFTER_MS));
  // Back: shown at once.
  const uint32_t back = 20000;
  EXPECT_FALSE(l.lost(true, back));
  // Down again past 10 s, but within 30 s of coming back: still shown live.
  EXPECT_FALSE(l.lost(false, back + 1000));
  EXPECT_FALSE(l.lost(false, back + 1000 + LINK_LOST_AFTER_MS));
  EXPECT_FALSE(l.lost(false, back + LINK_PAINT_MS - 1));
  EXPECT_TRUE(l.lost(false, back + LINK_PAINT_MS));
  // A drop of a few seconds (a daemon restart) never shows.
  LinkShown r;
  for (uint32_t t = 0; t < 120000; t += 500) {
    const bool linked = (t / 4000) % 2 == 0;  // 4 s up, 4 s down
    EXPECT_FALSE(r.lost(linked, t + 1));
  }
}

TEST(Repaint, OneCleanCadenceForEveryScreen) {
  // Every 15th refresh is a half one, whoever made the 14 fast ones before it.
  EXPECT_FALSE(wantClean(0, 15, 0, false));
  EXPECT_FALSE(wantClean(13, 15, 1000, false));
  EXPECT_TRUE(wantClean(14, 15, 1000, false));
  // A frame held ten minutes is cleaned however few fast refreshes came before it.
  EXPECT_FALSE(wantClean(1, 15, HELD_CLEAN_MS - 1, false));
  EXPECT_TRUE(wantClean(1, 15, HELD_CLEAN_MS, false));
  // Asked for (Desk mode ended, the link came back).
  EXPECT_TRUE(wantClean(0, 15, 0, true));
  EXPECT_TRUE(wantClean(0, 1, 0, false));  // "every refresh"
}

TEST(Repaint, CosmeticFloorInDeskMode) {
  RepaintGate g;
  g.setCosmetic(true);
  g.show(1, 10, 0);
  EXPECT_FALSE(g.due(1, 10, 3600000));  // nothing changed: never
  EXPECT_FALSE(g.due(1, 11, COSMETIC_REPAINT_MS - 1));
  EXPECT_TRUE(g.due(1, 11, COSMETIC_REPAINT_MS));
  g.show(1, 11, COSMETIC_REPAINT_MS);
  // An urgent change does not wait for the minute.
  EXPECT_TRUE(g.due(2, 12, COSMETIC_REPAINT_MS + URGENT_REPAINT_MS));
  g.show(2, 12, COSMETIC_REPAINT_MS + URGENT_REPAINT_MS);
  // The floor counts from the last repaint of any kind.
  EXPECT_FALSE(g.due(2, 13, 2 * COSMETIC_REPAINT_MS));
  EXPECT_TRUE(g.due(2, 13, 2 * COSMETIC_REPAINT_MS + URGENT_REPAINT_MS));
  // Off again: cosmetic changes wait.
  g.setCosmetic(false);
  EXPECT_FALSE(g.cosmeticOn());
  EXPECT_FALSE(g.due(2, 13, 10 * COSMETIC_REPAINT_MS));
}

// ---- the last message (proto 0.18) -----------------------------------------------------------------

TEST(LastMessage, SessionKeysDecode) {
  Fixture fx;
  fx.linkUp();
  fx.deliver("base/snapshot_two");
  const uint32_t v = fx.link->version();
  fx.deliver("base/session_last_message");  // sid 3: done, lm 7, ll 1834
  const Model& m = fx.link->model();
  ASSERT_EQ(m.sessionCount(), 3u);
  const Session* s = nullptr;
  for (size_t i = 0; i < m.sessionCount(); ++i) {
    if (m.session(i).sid == 3) s = &m.session(i);
  }
  ASSERT_NE(s, nullptr);
  EXPECT_EQ(s->lm, 7u);
  EXPECT_EQ(s->ll, 1834u);
  EXPECT_STREQ(s->lp, "Built and flashed. The watch now shows the agent's last message.");
  EXPECT_NE(fx.link->version(), v);
  // Privacy meta: the preview goes, the id and length stay (and that shows: the card changes).
  const uint32_t v2 = fx.link->version();
  fx.sessionUpd(3, 38, "");
  EXPECT_STREQ(s->lp, "");
  EXPECT_EQ(s->lm, 7u);
  EXPECT_NE(fx.link->version(), v2);
  // A new prompt clears it.
  fx.sessionUpd(3, 36, nullptr, 0);
  EXPECT_EQ(s->lm, 0u);
}

// Proto 0.31: a failed turn's text, and the failure kept through the ack's idle until a new turn.
TEST(LastMessage, ErrorTextAndAFailedTurnLast) {
  Fixture fx;
  fx.linkUp();
  fx.deliver("base/snapshot_two");
  fx.deliver("base/session_error_text");  // sid 3: error, er
  const Model& m = fx.link->model();
  const Session* s = nullptr;
  for (size_t i = 0; i < m.sessionCount(); ++i) {
    if (m.session(i).sid == 3) s = &m.session(i);
  }
  ASSERT_NE(s, nullptr);
  EXPECT_EQ(s->state, AL_SESS_STATE_ERROR);
  EXPECT_STREQ(s->er, "API Error: 529 Overloaded");
  EXPECT_TRUE(s->failedTurn);
  const uint32_t v = fx.link->version();
  fx.sessionUpd(3, 2, nullptr, AL_SESS_STATE_IDLE);  // the ack
  EXPECT_TRUE(s->failedTurn);
  EXPECT_STREQ(s->er, "API Error: 529 Overloaded");
  EXPECT_NE(fx.link->version(), v);
  fx.sessionUpd(3, 2, nullptr, AL_SESS_STATE_WORK);  // a new prompt
  fx.sessionUpd(3, 39, "");
  EXPECT_FALSE(s->failedTurn);
  EXPECT_STREQ(s->er, "");
}

// A request that expired or was handed to the PC: the session remembers why while it waits there.
TEST(Link, ARequestLeftForThePcIsRemembered) {
  Fixture fx;
  fx.linkUp();
  fx.deliver("base/snapshot_two");
  fx.sessionUpd(2, 2, nullptr, AL_SESS_STATE_INPUT);
  fx.deliver("base/attention_window");  // rid 10, sid 2
  const Model& m = fx.link->model();
  ASSERT_NE(m.attentionFor(10), nullptr);
  const Session* s = nullptr;
  for (size_t i = 0; i < m.sessionCount(); ++i) {
    if (m.session(i).sid == 2) s = &m.session(i);
  }
  ASSERT_NE(s, nullptr);
  EXPECT_FALSE(agentlink::waitsOnPc(*s, true));
  fx.deliver("base/clear_expired");  // rid 10
  EXPECT_EQ(m.attentionFor(10), nullptr);
  EXPECT_EQ(s->pcWhy, AL_CLEAR_WHY_EXPIRED);
  EXPECT_TRUE(agentlink::waitsOnPc(*s, false));
  fx.sessionUpd(2, 2, nullptr, AL_SESS_STATE_WORK);  // answered on the PC
  EXPECT_EQ(s->pcWhy, 0);
  EXPECT_FALSE(agentlink::waitsOnPc(*s, false));
}

// The bench: Allow on the reader, and the daemon kept the session in input until its next hook event.
// A clear that says answered (here or on the PC) or withdrawn leaves nothing waiting on the PC.
TEST(Link, AnAnsweredRequestLeavesNothingWaitingOnThePc) {
  const auto clearWhy = [](Fixture& fx, const uint32_t rid, const uint8_t why) {
    uint8_t buf[32];
    CborWriter w(buf, sizeof(buf));
    w.map(2);
    w.uint(0);
    w.uint(AL_MT_CLEAR);
    w.uint(3);
    w.map(2);
    w.uint(0);
    w.uint(rid);
    w.uint(1);
    w.uint(why);
    const auto f = frameOf({buf, buf + w.size()});
    fx.link->feed(f.data(), f.size(), fx.now);
  };
  for (const uint8_t why : {AL_CLEAR_WHY_ANSWERED_DEV, AL_CLEAR_WHY_ANSWERED_PC, AL_CLEAR_WHY_CANCELLED,
                            AL_CLEAR_WHY_EXPIRED, AL_CLEAR_WHY_HANDED_BACK}) {
    Fixture fx;
    fx.linkUp();
    fx.deliver("base/snapshot_two");
    fx.sessionUpd(2, 2, nullptr, AL_SESS_STATE_INPUT);
    fx.deliver("base/attention_window");  // rid 10, sid 2
    const Model& m = fx.link->model();
    const Session* s = nullptr;
    for (size_t i = 0; i < m.sessionCount(); ++i) {
      if (m.session(i).sid == 2) s = &m.session(i);
    }
    ASSERT_NE(s, nullptr);
    const uint32_t before = m.shownHash();
    clearWhy(fx, 10, why);
    EXPECT_EQ(m.attentionFor(10), nullptr);
    EXPECT_EQ(s->state, AL_SESS_STATE_INPUT) << "the daemon's state is kept as sent";
    const bool left = why == AL_CLEAR_WHY_EXPIRED || why == AL_CLEAR_WHY_HANDED_BACK;
    EXPECT_EQ(agentlink::waitsOnPc(*s, false), left) << static_cast<int>(why);
    EXPECT_NE(m.shownHash(), before);
    // the daemon's delta out of input; a later input (a request never held here) waits on the PC
    fx.sessionUpd(2, 2, nullptr, AL_SESS_STATE_WORK);
    EXPECT_FALSE(s->answered);
    fx.sessionUpd(2, 2, nullptr, AL_SESS_STATE_INPUT);
    EXPECT_TRUE(agentlink::waitsOnPc(*s, false));
  }
}

TEST(LastMessage, FetchAssemblesFourChunks) {
  Fixture fx;
  fx.linkUp();
  fx.deliver("base/session_last_message");       // sid 3, lm 7
  EXPECT_EQ(fx.link->fetchLastMessage(99), 0u);  // no such session
  const uint32_t id = fx.link->fetchLastMessage(3);
  ASSERT_NE(id, 0u);
  auto sent = fx.port.sent();
  ASSERT_EQ(sent.size(), 1u);
  // {op detail, sid 3, arg 0}: no rid. The vector's is the same ask from byte 1024.
  EXPECT_EQ(bodyOf(sent[0]), unhex("a3000701030300"));
  EXPECT_EQ(bodyOf(unhex(vec("base/cmd_detail_last_message").hex)), unhex("a30007010303190400"));

  const std::string a(1024, 'a'), b(1024, 'b'), c(1024, 'c'), d = "the end";
  const uint32_t total = static_cast<uint32_t>(a.size() + b.size() + c.size() + d.size());
  fx.deliver("base/detail_last_message");  // sid 3, lm 7, but at byte 1024 while we are at 0: dropped
  EXPECT_EQ(fx.link->detail().len, 0u);
  fx.lastMessageChunk(3, 7, a, 0, total);
  fx.lastMessageChunk(3, 6, "an older message", 1024, total);  // another lm: dropped
  fx.lastMessageChunk(4, 7, "another session", 1024, total);   // another sid: dropped
  fx.deliver("base/detail_chunk");                             // a request's chunk: dropped
  EXPECT_EQ(fx.link->detail().len, 1024u);
  fx.lastMessageChunk(3, 7, b, 1024, total);
  fx.lastMessageChunk(3, 7, c, 2048, total);
  EXPECT_FALSE(fx.link->detail().done);
  fx.lastMessageChunk(3, 7, d, 3072, total);
  const Detail& det = fx.link->detail();
  EXPECT_TRUE(det.done);
  EXPECT_FALSE(det.failed);
  EXPECT_TRUE(det.isLastMessage(3, 7));
  EXPECT_EQ(det.len, total);
  EXPECT_EQ(std::string(det.text), a + b + c + d);
}

TEST(LastMessage, MissingChunkIsAskedForAgain) {
  Fixture fx;
  fx.linkUp();
  fx.deliver("base/session_last_message");
  const uint32_t id = fx.link->fetchLastMessage(3);
  fx.port.sent();
  const std::string a(1024, 'a'), b(1024, 'b'), c = "tail";
  const uint32_t total = 2048 + 4;
  fx.lastMessageChunk(3, 7, a, 0, total);
  fx.lastMessageChunk(3, 7, c, 2048, total);  // 1024 went missing: not kept
  fx.result(id, true);
  EXPECT_FALSE(fx.link->detail().done);
  auto sent = fx.port.sent();
  ASSERT_EQ(sent.size(), 1u);
  EXPECT_EQ(bodyOf(sent[0]), unhex("a30007010303190400"));  // from byte 1024
  fx.lastMessageChunk(3, 7, b, 1024, total);
  fx.lastMessageChunk(3, 7, c, 2048, total);
  EXPECT_TRUE(fx.link->detail().done);
  EXPECT_EQ(std::string(fx.link->detail().text), a + b + c);
}

TEST(LastMessage, StaleDeniedAndANewMessageMidFetch) {
  Fixture fx;
  fx.linkUp();
  fx.deliver("base/session_last_message");
  uint32_t id = fx.link->fetchLastMessage(3);
  fx.result(id, false, AL_RESULT_ERR_STALE);  // the daemon has no message any more
  EXPECT_TRUE(fx.link->detail().failed);
  EXPECT_EQ(fx.link->detail().err, AL_RESULT_ERR_STALE);

  id = fx.link->fetchLastMessage(3);
  fx.result(id, false, AL_RESULT_ERR_DENIED);  // privacy meta
  EXPECT_TRUE(fx.link->detail().failed);
  EXPECT_EQ(fx.link->detail().err, AL_RESULT_ERR_DENIED);

  // A new message arrives mid-fetch: the fetch starts over on it.
  id = fx.link->fetchLastMessage(3);
  fx.port.sent();
  fx.lastMessageChunk(3, 7, "old start ", 0, 30);
  fx.sessionUpd(3, 36, nullptr, 8);
  auto sent = fx.port.sent();
  ASSERT_EQ(sent.size(), 1u);
  EXPECT_EQ(bodyOf(sent[0]), unhex("a3000701030300"));
  EXPECT_TRUE(fx.link->detail().isLastMessage(3, 8));
  EXPECT_EQ(fx.link->detail().len, 0u);
  fx.result(id, true);                            // the old ask's result: not this fetch's
  fx.lastMessageChunk(3, 7, "old rest", 10, 30);  // the old message: dropped
  EXPECT_EQ(fx.link->detail().len, 0u);
  fx.lastMessageChunk(3, 8, "new", 0, 3);
  EXPECT_TRUE(fx.link->detail().done);
  EXPECT_STREQ(fx.link->detail().text, "new");

  // The message is cleared mid-fetch (a new prompt): it fails as stale.
  fx.link->fetchLastMessage(3);
  fx.sessionUpd(3, 36, nullptr, 0);
  EXPECT_TRUE(fx.link->detail().failed);
  EXPECT_EQ(fx.link->detail().err, AL_RESULT_ERR_STALE);
}

// ---- the keyboard (proto 0.7, ext keys) -------------------------------------------------------------

TEST(Keys, WelcomeOffersThem) {
  Fixture fx;
  fx.linkUp();
  EXPECT_FALSE(fx.link->keysOffered());
  fx.deliver("ext/keys/welcome_keys");
  EXPECT_TRUE(fx.link->keysOffered());
  fx.deliver("base/welcome");  // a welcome without keys takes them back
  EXPECT_FALSE(fx.link->keysOffered());
}

TEST(Keys, EncodeLikeTheVectorsAndDecodeCandidates) {
  Fixture fx;
  fx.linkUp();
  const KeyRect keys[3] = {{'q', 33, 166, 40, 48}, {'w', 73, 166, 40, 48}, {KB_CP_SPACE, 153, 310, 160, 48}};
  EXPECT_EQ(fx.link->kbStart(5, 3, keys, 3), 0u);  // not offered
  fx.deliver("ext/keys/welcome_keys");
  fx.port.sent();
  ASSERT_NE(fx.link->kbStart(5, 3, keys, 3), 0u);
  auto sent = fx.port.sent();
  ASSERT_EQ(sent.size(), 1u);
  uint64_t type = 0;
  EXPECT_EQ(bodyOf(sent[0], &type), bodyOf(unhex(vec("ext/keys/kb_start").hex)));
  EXPECT_EQ(type, 20u);

  const StrokePoint pts[4] = {{213, 190, 0}, {140, 240, 33}, {66, 238, 66}, {60, 236, 99}};
  ASSERT_NE(fx.link->kbStroke(1, pts, 4), 0u);
  sent = fx.port.sent();
  EXPECT_EQ(bodyOf(sent[0], &type), bodyOf(unhex(vec("ext/keys/kb_stroke").hex)));
  EXPECT_EQ(type, 21u);

  ASSERT_NE(fx.link->kbPick(2), 0u);
  EXPECT_EQ(bodyOf(fx.port.sent()[0]), bodyOf(unhex(vec("ext/keys/cmd_kb_pick").hex)));
  EXPECT_EQ(fx.link->kbSend(999), 0u);  // under the daemon's hold
  ASSERT_NE(fx.link->kbSend(1250), 0u);
  EXPECT_EQ(bodyOf(fx.port.sent()[0]), bodyOf(unhex(vec("ext/keys/cmd_kb_send").hex)));
  // proto 0.7: the word, without arg; one character is not sent (an older daemon would erase the word)
  ASSERT_NE(fx.link->kbDel(KbDel::Word), 0u);
  EXPECT_EQ(bodyOf(fx.port.sent()[0]), unhex("a2000e0103"));
  EXPECT_EQ(fx.link->kbDel(KbDel::Char), 0u);
  EXPECT_TRUE(fx.port.sent().empty());

  EXPECT_EQ(fx.link->kbCandsReceived(), 0u);
  fx.deliver("ext/keys/kb_cands");  // kid 5 seq 1: flash flask flashed slash, typed 0
  ASSERT_EQ(fx.link->kbCandsReceived(), 1u);
  const KbCands* c = fx.link->kbCands(0);
  ASSERT_NE(c, nullptr);
  EXPECT_EQ(c->kid, 5u);
  EXPECT_EQ(c->seq, 1u);
  ASSERT_EQ(c->count, 4);
  EXPECT_STREQ(c->cands[0], "flash");
  EXPECT_STREQ(c->cands[3], "slash");
  EXPECT_EQ(c->typed, 0);
  EXPECT_EQ(c->err, KB_ERR_NONE);
  fx.deliver("ext/keys/kb_cands_denied");  // seq 2: yes tea, nothing typed, denied
  ASSERT_EQ(fx.link->kbCandsReceived(), 2u);
  c = fx.link->kbCands(1);
  ASSERT_NE(c, nullptr);
  EXPECT_EQ(c->count, 2);
  EXPECT_EQ(c->typed, KB_ERR_NONE);
  EXPECT_EQ(c->err, AL_RESULT_ERR_DENIED);
  EXPECT_EQ(fx.link->kbCands(2), nullptr);
  for (int i = 0; i < static_cast<int>(KB_CANDS_RING); ++i) fx.deliver("ext/keys/kb_cands");
  EXPECT_EQ(fx.link->kbCands(1), nullptr);  // overwritten
  EXPECT_NE(fx.link->kbCands(2), nullptr);

  ASSERT_NE(fx.link->kbEnd(true), 0u);
  EXPECT_EQ(bodyOf(fx.port.sent()[0]), bodyOf(unhex(vec("ext/keys/cmd_kb_end").hex)));
  const uint32_t n = fx.link->kbCandsReceived();
  fx.deliver("ext/keys/kb_cands");  // the keyboard is closed: not kept
  EXPECT_EQ(fx.link->kbCandsReceived(), n);
  EXPECT_EQ(fx.link->kbDel(KbDel::Word), 0u);

  // Candidates for another keyboard are not this one's.
  ASSERT_NE(fx.link->kbStart(6, 3, keys, 3), 0u);
  EXPECT_EQ(fx.link->kbCandsReceived(), 0u);
  fx.deliver("ext/keys/kb_cands");  // kid 5
  EXPECT_EQ(fx.link->kbCandsReceived(), 0u);
}

// ---- the keyboard, proto 0.27: the line, kb_del by character -----------------------------------------

namespace {
// ext/keys/welcome_keys as a daemon with proto 0.27 sends it.
// welcome_keys from a daemon of proto 0.`minor` (24-255).
void welcomeKeysAt(Fixture& fx, const uint32_t minor) {
  std::string hex = vec("ext/keys/welcome_keys").hex;
  const size_t at = hex.find("a60082000701");
  ASSERT_NE(at, std::string::npos);
  char head[16];
  snprintf(head, sizeof(head), "a600820018%02x01", static_cast<unsigned>(minor));
  hex.replace(at, 12, head);
  const auto f = frameOf(unhex(hex.c_str()));
  fx.link->feed(f.data(), f.size(), fx.now);
  ASSERT_TRUE(fx.link->keysOffered());
  ASSERT_EQ(fx.link->peerMinor(), minor);
}

void welcomeKeys27(Fixture& fx) { welcomeKeysAt(fx, 27); }

// A kb_cands for keyboard `kid` with no candidates and `line`.
void kbCandsLine(Fixture& fx, const uint32_t kid, const uint32_t seq, const std::string& line) {
  std::vector<uint8_t> buf(line.size() + 32);
  CborWriter w(buf.data(), buf.size());
  w.map(2);
  w.uint(0);
  w.uint(22);  // kb_cands
  w.uint(3);
  w.map(4);
  w.uint(0);
  w.uint(kid);
  w.uint(1);
  w.uint(seq);
  w.uint(2);
  w.array(0);
  w.uint(5);
  w.text(line.c_str());
  ASSERT_TRUE(w.ok());
  const auto f = frameOf({buf.data(), buf.data() + w.size()});
  fx.link->feed(f.data(), f.size(), fx.now);
}

const KeyRect KEYS3[3] = {{'q', 33, 166, 40, 48}, {'w', 73, 166, 40, 48}, {KB_CP_SPACE, 153, 310, 160, 48}};
}  // namespace

TEST(Keys, AWholeSwipeGoesInOneEnvelope) {
  // 200 points (1200 B), the most ext/keys.cddl allows, in one kb_stroke; 201 is not sent.
  Fixture fx;
  fx.linkUp();
  fx.deliver("ext/keys/welcome_keys");
  ASSERT_NE(fx.link->kbStart(5, 3, KEYS3, 3), 0u);
  fx.port.sent();
  std::vector<StrokePoint> pts(KB_MAX_POINTS + 1);
  for (size_t i = 0; i < pts.size(); ++i) {
    pts[i] = StrokePoint{static_cast<int16_t>(10 + i), static_cast<int16_t>(500 - i), static_cast<uint16_t>(i * 10)};
  }
  EXPECT_EQ(fx.link->kbStroke(7, pts.data(), pts.size()), 0u);
  ASSERT_NE(fx.link->kbStroke(7, pts.data(), KB_MAX_POINTS), 0u);
  const auto sent = fx.port.sent();
  ASSERT_EQ(sent.size(), 1u);
  uint64_t type = 0;
  const auto body = bodyOf(sent[0], &type);
  EXPECT_EQ(type, 21u);
  CborReader r(body.data(), body.size());
  size_t n = 0;
  ASSERT_TRUE(r.readMap(n));
  ASSERT_EQ(n, 3u);
  uint64_t k = 0, v = 0;
  ASSERT_TRUE(r.readUint(k) && r.readUint(v));
  EXPECT_EQ(v, 5u);  // kid
  ASSERT_TRUE(r.readUint(k) && r.readUint(v));
  EXPECT_EQ(v, 7u);  // seq
  ASSERT_TRUE(r.readUint(k));
  EXPECT_EQ(k, 2u);
  const uint8_t* b = nullptr;
  size_t len = 0;
  ASSERT_TRUE(r.readBytes(b, len));
  ASSERT_EQ(len, KB_MAX_POINTS * 6);
  // The last point, LE: x 209, y 301, 1990 ms.
  const uint8_t* last = b + (KB_MAX_POINTS - 1) * 6;
  EXPECT_EQ(last[0] | (last[1] << 8), 209);
  EXPECT_EQ(last[2] | (last[3] << 8), 301);
  EXPECT_EQ(last[4] | (last[5] << 8), 1990);
}

TEST(Keys, LineIsTheLatestCandidatesText) {
  Fixture fx;
  fx.linkUp();
  welcomeKeys27(fx);
  ASSERT_NE(fx.link->kbStart(5, 3, KEYS3, 3), 0u);
  EXPECT_EQ(fx.link->kbLine(), nullptr);  // nothing yet
  fx.deliver("ext/keys/kb_cands_line");   // seq 5 answers taps 3-5: world would, typed 0
  ASSERT_EQ(fx.link->kbCandsReceived(), 1u);
  const KbCands* c = fx.link->kbCands(0);
  ASSERT_NE(c, nullptr);
  EXPECT_EQ(c->seq, 5u);
  EXPECT_TRUE(c->hasLine);
  ASSERT_EQ(c->count, 2);
  EXPECT_STREQ(c->cands[0], "world");
  EXPECT_EQ(c->typed, 0);
  ASSERT_NE(fx.link->kbLine(), nullptr);
  EXPECT_STREQ(fx.link->kbLine(), "hello world");

  // "" is a line too: nothing composed (after a send or the last delete).
  kbCandsLine(fx, 5, 5, "");
  ASSERT_NE(fx.link->kbLine(), nullptr);
  EXPECT_STREQ(fx.link->kbLine(), "");

  // Longer than 120 bytes: its end, from a character boundary (é's second byte is skipped).
  kbCandsLine(fx, 5, 6, std::string(5, 'x') + "\xC3\xA9" + std::string(119, 'b'));
  ASSERT_NE(fx.link->kbLine(), nullptr);
  EXPECT_EQ(std::string(fx.link->kbLine()), std::string(119, 'b'));
  kbCandsLine(fx, 5, 7, std::string(4, 'x') + "\xC3\xA9" + std::string(118, 'b'));
  EXPECT_EQ(std::string(fx.link->kbLine()), "\xC3\xA9" + std::string(118, 'b'));

  // Another keyboard's line is not kept.
  kbCandsLine(fx, 6, 1, "other");
  EXPECT_EQ(std::string(fx.link->kbLine()), "\xC3\xA9" + std::string(118, 'b'));

  // A kb_cands without a line (a daemon below 0.27): no line to show, the device rebuilds.
  fx.deliver("ext/keys/kb_cands");
  EXPECT_FALSE(fx.link->kbCands(fx.link->kbCandsReceived() - 1)->hasLine);
  EXPECT_EQ(fx.link->kbLine(), nullptr);

  // A new keyboard starts without one.
  kbCandsLine(fx, 5, 8, "go");
  ASSERT_NE(fx.link->kbStart(7, 3, KEYS3, 3), 0u);
  EXPECT_EQ(fx.link->kbLine(), nullptr);
}

TEST(Keys, DeleteArgFollowsTheDaemonsMinor) {
  // Below 0.27 (welcome_keys says 0.7): the word only, without arg, as before.
  {
    Fixture fx;
    fx.linkUp();
    fx.deliver("ext/keys/welcome_keys");
    ASSERT_NE(fx.link->kbStart(5, 3, KEYS3, 3), 0u);
    fx.port.sent();
    EXPECT_FALSE(fx.link->kbEditing());
    EXPECT_EQ(fx.link->kbDel(KbDel::Char), 0u);
    EXPECT_TRUE(fx.port.sent().empty());
    ASSERT_NE(fx.link->kbDel(KbDel::Word), 0u);
    EXPECT_EQ(bodyOf(fx.port.sent()[0]), unhex("a2000e0103"));
  }
  // 0.27: one character is arg 1 (cmd_kb_del_char), the word arg 0.
  Fixture fx;
  fx.linkUp();
  welcomeKeys27(fx);
  ASSERT_NE(fx.link->kbStart(5, 3, KEYS3, 3), 0u);
  fx.port.sent();
  EXPECT_TRUE(fx.link->kbEditing());
  ASSERT_NE(fx.link->kbDel(KbDel::Char), 0u);
  uint64_t type = 0;
  EXPECT_EQ(bodyOf(fx.port.sent()[0], &type), bodyOf(unhex(vec("ext/keys/cmd_kb_del_char").hex)));
  EXPECT_EQ(type, static_cast<uint64_t>(AL_MT_CMD));
  ASSERT_NE(fx.link->kbDel(KbDel::Word), 0u);
  EXPECT_EQ(bodyOf(fx.port.sent()[0]), unhex("a3000e01030300"));
  // A re-handshake with an older daemon takes arg 1 back.
  fx.deliver("ext/keys/welcome_keys");
  EXPECT_FALSE(fx.link->kbEditing());
}

TEST(Keys, QuickReplyTilesNameTheirIndex) {
  Fixture fx;
  fx.linkUp();
  welcomeKeysAt(fx, KB_REPLIES_MINOR);
  ASSERT_NE(fx.link->kbStart(5, 3, KEYS3, 3), 0u);
  fx.port.sent();
  EXPECT_EQ(fx.link->kbTileCount(), 0u);
  EXPECT_EQ(fx.link->kbReply(0), 0u);  // no list from the daemon: nothing to name
  EXPECT_TRUE(fx.port.sent().empty());

  fx.deliver("ext/keys/kb_replies");  // kid 5: yes, tests ("run the tests")
  ASSERT_EQ(fx.link->kbTileCount(), 2u);
  EXPECT_STREQ(fx.link->kbTile(0), "yes");
  EXPECT_STREQ(fx.link->kbTile(1), "tests");
  EXPECT_STREQ(fx.link->kbTile(2), "");
  EXPECT_TRUE(fx.port.sent().empty());  // never answered

  ASSERT_NE(fx.link->kbReply(1), 0u);
  uint64_t type = 0;
  EXPECT_EQ(bodyOf(fx.port.sent()[0], &type), bodyOf(unhex(vec("ext/keys/cmd_kb_reply").hex)));
  EXPECT_EQ(type, static_cast<uint64_t>(AL_MT_CMD));
  EXPECT_EQ(fx.link->kbReply(2), 0u);  // past the list

  // A layer swap (the same kid) keeps the list; a new keyboard waits for its own.
  ASSERT_NE(fx.link->kbStart(5, 3, KEYS3, 3), 0u);
  EXPECT_EQ(fx.link->kbTileCount(), 2u);
  ASSERT_NE(fx.link->kbStart(7, 3, KEYS3, 3), 0u);
  EXPECT_EQ(fx.link->kbTileCount(), 0u);
  fx.deliver("ext/keys/kb_replies");  // kid 5: not this keyboard's
  EXPECT_EQ(fx.link->kbTileCount(), 0u);

  // Closing the keyboard drops it.
  ASSERT_NE(fx.link->kbStart(5, 3, KEYS3, 3), 0u);
  fx.deliver("ext/keys/kb_replies");
  ASSERT_EQ(fx.link->kbTileCount(), 2u);
  fx.link->kbEnd(false);
  EXPECT_EQ(fx.link->kbTileCount(), 0u);
  fx.deliver("ext/keys/kb_replies");  // none open
  EXPECT_EQ(fx.link->kbTileCount(), 0u);
}

TEST(Keys, BackspaceTapIsACharacterAndAHoldTheWord) {
  // Below 0.27 the backspace key stays a stroke on 0x08, however long it is held.
  EXPECT_EQ(kbBackspace(0, 26), KbBackspace::Stroke);
  EXPECT_EQ(kbBackspace(2000, 26), KbBackspace::Stroke);
  EXPECT_EQ(kbBackspace(0, 0), KbBackspace::Stroke);
  // From 0.27: a tap erases one character, a press of 600 ms or more the word.
  EXPECT_EQ(kbBackspace(80, 27), KbBackspace::Char);
  EXPECT_EQ(kbBackspace(KB_DEL_WORD_MS - 1, 27), KbBackspace::Char);
  EXPECT_EQ(kbBackspace(KB_DEL_WORD_MS, 27), KbBackspace::Word);
  EXPECT_EQ(kbBackspace(1500, 28), KbBackspace::Word);
}

// ---- the done banner: seen, hush and the finishes this link watched ------------------------------

namespace {
const Session* sessionOf(const Model& m, const uint32_t sid) {
  for (size_t i = 0; i < m.sessionCount(); ++i) {
    if (m.session(i).sid == sid) return &m.session(i);
  }
  return nullptr;
}
}  // namespace

TEST(DoneBanner, SeenDecodesFromSnapshotsAndDeltas) {
  Fixture fx;
  fx.linkUp();
  fx.deliver("base/snapshot_two");  // both seen: false
  const Model& m = fx.link->model();
  EXPECT_FALSE(sessionOf(m, 1)->seen);
  EXPECT_FALSE(sessionOf(m, 2)->seen);
  fx.finishUpd(1, AL_SESS_STATE_WORK, 1);
  EXPECT_TRUE(sessionOf(m, 1)->seen);
  fx.sessionUpd(1, 9, "Linting");  // a delta without key 10 leaves it
  EXPECT_TRUE(sessionOf(m, 1)->seen);
  fx.deliver("base/session_job_exit");  // sid 4: error, seen false (new to the device)
  EXPECT_FALSE(sessionOf(m, 4)->seen);
}

TEST(DoneBanner, ADeltaIntoDoneOrErrorIsAFinish) {
  Fixture fx;
  fx.linkUp();
  fx.deliver("base/snapshot_two");  // sid 1 working, sid 2 waiting
  const Model& m = fx.link->model();
  EXPECT_EQ(sessionOf(m, 1)->finished, 0u);

  fx.deliver("base/session_delta_done");  // sid 1 enters done, no hush
  const uint32_t first = sessionOf(m, 1)->finished;
  EXPECT_NE(first, 0u);
  EXPECT_FALSE(sessionOf(m, 1)->hush);
  fx.finishUpd(2, AL_SESS_STATE_ERROR, 0);  // sid 2 fails later: the most recent
  EXPECT_GT(sessionOf(m, 2)->finished, first);
  EXPECT_FALSE(sessionOf(m, 2)->seen);

  // Kept while it stays finished, whatever else changes; seen comes back on an ack anywhere.
  fx.sessionUpd(1, 9, "Done");
  fx.finishUpd(1, AL_SESS_STATE_DONE, 1);
  EXPECT_EQ(sessionOf(m, 1)->finished, first);
  EXPECT_TRUE(sessionOf(m, 1)->seen);

  // A new turn ends it; the next finish gets a new number.
  fx.finishUpd(1, AL_SESS_STATE_WORK);
  EXPECT_EQ(sessionOf(m, 1)->finished, 0u);
  fx.finishUpd(1, AL_SESS_STATE_DONE, 0);
  EXPECT_GT(sessionOf(m, 1)->finished, sessionOf(m, 2)->finished);
}

TEST(DoneBanner, HushHoldsForItsFinishOnly) {
  Fixture fx;
  fx.linkUp();
  fx.finishUpd(3, AL_SESS_STATE_WORK);
  fx.deliver("base/session_hush");  // sid 3 enters done in front of its terminal
  const Model& m = fx.link->model();
  EXPECT_NE(sessionOf(m, 3)->finished, 0u);
  EXPECT_TRUE(sessionOf(m, 3)->hush);
  fx.sessionUpd(3, 9, "x");  // later deltas without it keep it for this finish
  EXPECT_TRUE(sessionOf(m, 3)->hush);
  fx.finishUpd(3, AL_SESS_STATE_WORK);
  EXPECT_FALSE(sessionOf(m, 3)->hush);
  fx.finishUpd(3, AL_SESS_STATE_DONE);  // the next finish, away from the terminal
  EXPECT_FALSE(sessionOf(m, 3)->hush);
  EXPECT_NE(sessionOf(m, 3)->finished, 0u);
}

TEST(Snapshot, MoreSessionsThanSlotsKeepsTheNewestAndUrgent) {
  Fixture fx;
  fx.linkUp();
  // The daemon sends up to 32 sessions, newest (highest tst) first; the oldest one waits on the user.
  constexpr uint32_t N = 32;
  uint8_t buf[2048];
  CborWriter w(buf, sizeof(buf));
  w.map(2);
  w.uint(0);
  w.uint(AL_MT_SNAPSHOT);
  w.uint(3);
  w.map(1);
  w.uint(0);
  w.array(N);
  for (uint32_t i = 0; i < N; ++i) {
    w.map(3);
    w.uint(0);
    w.uint(100 + i);
    w.uint(2);
    w.uint(i == N - 1 ? AL_SESS_STATE_INPUT : AL_SESS_STATE_IDLE);
    w.uint(8);
    w.uint(1000 - i);
  }
  ASSERT_TRUE(w.ok());
  const auto f = frameOf({buf, buf + w.size()});
  fx.link->feed(f.data(), f.size(), fx.now);

  const Model& m = fx.link->model();
  ASSERT_EQ(m.sessionCount(), MAX_SESSIONS);
  EXPECT_NE(sessionOf(m, 100 + N - 1), nullptr);  // the waiting one displaced an idle one
  for (uint32_t i = 0; i < MAX_SESSIONS - 1; ++i) EXPECT_NE(sessionOf(m, 100 + i), nullptr) << i;
  for (uint32_t i = MAX_SESSIONS; i < N - 1; ++i) EXPECT_EQ(sessionOf(m, 100 + i), nullptr) << i;
  // The link still decodes the next frame.
  fx.finishUpd(100, AL_SESS_STATE_WORK);
  EXPECT_EQ(sessionOf(m, 100)->state, AL_SESS_STATE_WORK);
}

TEST(DoneBanner, SessionsFirstSeenFinishedAreNotFinishes) {
  Fixture fx;
  fx.linkUp();
  const Model& m = fx.link->model();
  // Finished before the link: in the first snapshot, or a delta for a session the device lacks.
  fx.snapshotOne(5, AL_SESS_STATE_DONE, false);
  EXPECT_FALSE(sessionOf(m, 5)->seen);
  EXPECT_EQ(sessionOf(m, 5)->finished, 0u);
  fx.deliver("base/session_last_message");  // sid 3, done, new to the device
  EXPECT_EQ(sessionOf(m, 3)->finished, 0u);

  // A snapshot never starts one (it has no hush), but keeps one already counted.
  fx.snapshotOne(6, AL_SESS_STATE_WORK, true);
  fx.snapshotOne(6, AL_SESS_STATE_DONE, false);
  EXPECT_EQ(sessionOf(m, 6)->finished, 0u);
  fx.finishUpd(6, AL_SESS_STATE_WORK);
  fx.finishUpd(6, AL_SESS_STATE_DONE, 0);
  const uint32_t f = sessionOf(m, 6)->finished;
  ASSERT_NE(f, 0u);
  fx.snapshotOne(6, AL_SESS_STATE_DONE, false);
  EXPECT_EQ(sessionOf(m, 6)->finished, f);
  EXPECT_FALSE(sessionOf(m, 6)->seen);
  fx.snapshotOne(6, AL_SESS_STATE_DONE, true);
  EXPECT_TRUE(sessionOf(m, 6)->seen);
}

// ---- power reports (ext/power.cddl, proto 0.19; span keys 0.29) ------------------------------------------

namespace {
// base/welcome as a daemon of proto 0.`minor` (0-255) sends it.
void welcomeAt(Fixture& fx, const uint32_t minor) {
  fx.link->tick(fx.now);
  fx.port.sent();
  std::string hex = vec("base/welcome").hex;
  const size_t at = hex.find("a40082000101");
  ASSERT_NE(at, std::string::npos);
  char head[24];
  if (minor < 24) {
    snprintf(head, sizeof(head), "a4008200%02x01", static_cast<unsigned>(minor));
  } else {
    snprintf(head, sizeof(head), "a400820018%02x01", static_cast<unsigned>(minor));
  }
  hex.replace(at, 12, head);
  const auto f = frameOf(unhex(hex.c_str()));
  fx.link->feed(f.data(), f.size(), fx.now);
  ASSERT_EQ(fx.link->state(), LinkState::Linked);
  ASSERT_EQ(fx.link->peerMinor(), minor);
}

// The body of a vector's envelope.
std::vector<uint8_t> vectorBody(const char* path) { return bodyOf(unhex(vec(path).hex)); }

// ext/power/power_after_deep's report.
PowerReport afterDeep() {
  PowerReport r;
  r.mv = 4012;
  r.mvf = 4012;
  r.vin = 5080;
  r.chg = true;
  r.usb = true;
  r.pct = 78;
  r.on = 3500;
  r.off = 612000;
  r.deep = 7200000;
  r.lk = 1200;
  r.seq = 12;
  r.nd = 1;
  return r;
}

// A result for `re`, ok or not.
void resultFor(Fixture& fx, const uint32_t re, const bool ok) {
  uint8_t buf[32];
  CborWriter w(buf, sizeof(buf));
  w.map(4);
  w.uint(0);
  w.uint(AL_MT_RESULT);
  w.uint(1);
  w.uint(77);
  w.uint(2);
  w.uint(re);
  w.uint(3);
  w.map(1);
  w.uint(0);
  w.boolean(ok);
  const auto f = frameOf({buf, buf + w.size()});
  fx.link->feed(f.data(), f.size(), fx.now);
}
}  // namespace

TEST(Power, HelloClaimsFeaturePowerInFeatsMore) {
  Fixture fx;
  fx.cfg.power = true;
  fx.link = std::make_unique<Link>(fx.port, fx.cfg);
  fx.link->tick(fx.now);
  const auto body = bodyOf(fx.port.sent()[0]);
  // feats [focus, ack, approve, reply], feats_more [power]; no ext: power is at the protocol minor
  const auto tail = unhex(
      "088400010203"
      "0a810a"
      "0b820606"
      "0ca4000101187802190280031830");
  EXPECT_TRUE(std::equal(tail.rbegin(), tail.rend(), body.rbegin()));
  const auto caps = unhex("02ac");  // disp + 8 keys + feats_more + ql + tc
  EXPECT_NE(std::search(body.begin(), body.end(), caps.begin(), caps.end()), body.end());

  // With firmware updates too: ext {fw}, then feats_more [ota, power].
  fx.cfg.ota = true;
  fx.cfg.fwMinor = 21;
  fx.link = std::make_unique<Link>(fx.port, fx.cfg);
  fx.link->tick(fx.now);
  const auto both = bodyOf(fx.port.sent()[0]);
  const auto tail2 = unhex(
      "09a162667715"
      "0a82090a"
      "0b820606"
      "0ca4000101187802190280031830");
  EXPECT_TRUE(std::equal(tail2.rbegin(), tail2.rend(), both.rbegin()));
  const auto caps2 = unhex("02ad");
  EXPECT_NE(std::search(both.begin(), both.end(), caps2.begin(), caps2.end()), both.end());
}

TEST(Power, NothingGoesBeforeAWelcomeOrToADaemonBelow019) {
  Fixture fx;
  EXPECT_EQ(fx.link->sendPower(afterDeep()), 0u);
  welcomeAt(fx, 18);
  EXPECT_EQ(fx.link->sendPower(afterDeep()), 0u);
  EXPECT_TRUE(fx.port.sent().empty());
}

TEST(Power, ADaemonBelow029GetsTheBaseKeysOnlyAndAnswersNothing) {
  Fixture fx;
  welcomeAt(fx, 28);
  PowerReport r = afterDeep();
  r.hi = 5;  // a span key: not sent at 0.28
  r.boot = 9;
  const uint32_t id = fx.link->sendPower(r);
  ASSERT_NE(id, 0u);
  EXPECT_FALSE(fx.link->powerAnswered());
  const auto sent = fx.port.sent();
  ASSERT_EQ(sent.size(), 1u);
  uint64_t type = 0;
  EXPECT_EQ(bodyOf(sent[0], &type), vectorBody("ext/power/power_after_deep"));
  EXPECT_EQ(type, 27u);
}

TEST(Power, ADaemonOf029GetsTheSpanKeysAndItsResultIsTheAck) {
  Fixture fx;
  welcomeAt(fx, 29);
  // core protocol/vectors/ext/power/power_span.json (proto 0.29), as the device builds it.
  PowerReport r;
  r.mv = 3952;
  r.mvf = 3955;
  r.pct = 72;
  r.on = 300000;
  r.lk = 300000;
  r.ble = 300000;
  r.itvl = 30000;
  r.seq = 41;
  r.hi = 21500;
  r.pnl = 18400;
  r.lt = 300000;
  r.ltp = 40;
  r.drf = 12;
  r.tch = 14;
  r.rd = 300000;
  r.radio = 300000;
  r.t = 1796745600;
  r.boot = 318;
  r.rst = 1;
  r.bf = false;
  r.mv0 = 3961;
  r.pct0 = 73;
  const uint32_t id = fx.link->sendPower(r);
  ASSERT_NE(id, 0u);
  EXPECT_TRUE(fx.link->powerAnswered());
  const auto sent = fx.port.sent();
  ASSERT_EQ(sent.size(), 1u);
  const auto want = unhex(
      "b81e00190f7001190f73020003f404f4051848061a000493e00700080009000a1a000493e00b1a000493e00c1975300d18290e000f1953"
      "fc101947e0111a000493e0121828130c140e151a000493e01600171a000493e018181a6b182980181919013e181a01181bf4181c190f79"
      "181d1849");
  EXPECT_EQ(bodyOf(sent[0]), want);

  EXPECT_EQ(fx.link->powerAck(id), PowerAck::Waiting);
  resultFor(fx, id + 5, true);  // a command's result
  EXPECT_EQ(fx.link->powerAck(id), PowerAck::Waiting);
  const uint32_t ver = fx.link->version();
  resultFor(fx, id, true);
  EXPECT_EQ(fx.link->powerAck(id), PowerAck::Ok);
  EXPECT_EQ(fx.link->version(), ver);            // an ack repaints nothing
  EXPECT_EQ(fx.link->lastOutcome().id, id + 5);  // nor is it a command's outcome

  const uint32_t again = fx.link->sendPower(r);
  ASSERT_NE(again, 0u);
  EXPECT_EQ(fx.link->powerAck(again), PowerAck::Waiting);
  EXPECT_EQ(fx.link->powerAck(id), PowerAck::Waiting);  // only the last one is tracked
  resultFor(fx, again, false);
  EXPECT_EQ(fx.link->powerAck(again), PowerAck::Refused);
}

// ---- Folio's data plane (proto 0.30 reader) ---------------------------------------------------------

namespace {

// A session_upd for `sid` whose other `fields` keys `write` puts in.
template <typename Fn>
void upd(Fixture& fx, const uint32_t sid, const size_t fields, Fn write) {
  uint8_t b[256];
  CborWriter w(b, sizeof(b));
  w.map(1 + fields);
  w.uint(0);
  w.uint(sid);
  write(w);
  ASSERT_TRUE(w.ok());
  fx.envelope(AL_MT_SESSION_UPD, {b, b + w.size()});
}

const Session* sessionOf(const Fixture& fx, const uint32_t sid) {
  for (size_t i = 0; i < fx.link->model().sessionCount(); ++i) {
    if (fx.link->model().session(i).sid == sid) return &fx.link->model().session(i);
  }
  return nullptr;
}

Fixture folio(const uint32_t minor = 30) {
  Fixture fx;
  fx.cfg.graph = true;
  fx.cfg.usage = true;
  fx.link = std::make_unique<Link>(fx.port, fx.cfg);
  welcomeAt(fx, minor);
  return fx;
}

}  // namespace

TEST(Folio, ModelLimitsAreTheX4ProBuildFlags) {
  EXPECT_EQ(MAX_SESSIONS, 15u);
  EXPECT_EQ(MAX_ATTENTIONS, 4u);
  EXPECT_EQ(MAX_QUESTIONS, 6u);
  EXPECT_EQ(MAX_QUESTION_OPTS, 6u);
  EXPECT_EQ(PROTO_MINOR, 36u);
}

TEST(Folio, HelloClaimsGraphAndUsageByteForByte) {
  Fixture fx;
  fx.cfg.graph = true;
  fx.cfg.usage = true;
  fx.link = std::make_unique<Link>(fx.port, fx.cfg);
  fx.link->tick(fx.now);
  const auto body = bodyOf(fx.port.sent()[0]);
  // proto [0, 36]; dev; caps {disp 480 x 800, input [btn], nbtn 7, haptic, spk, mic, batt, max_msg 8192,
  // feats [focus, ack, approve, reply], feats_more [graph, usage], ql [6, 6], tc (the X4 Pro's limits)}
  const char* want =
      "a3"
      "0082001824"
      "01a4000101"
      "69787465696e6b2d7834"
      "0265312e302e30"
      "0348a1b2c3d4e5f60000"
      "02ac"
      "00a40001011901e00219032003f4"
      "018101"
      "0207"
      "03f4"
      "04f4"
      "05f4"
      "06f5"
      "07192000"
      "088400010203"
      "0a820c0d"
      "0b820606"
      "0ca4000101187802190280031830";
  EXPECT_EQ(body, unhex(want));
}

TEST(Folio, FeatsMoreIsAscendingWithEveryFlag) {
  Fixture fx;
  fx.cfg.ota = true;
  fx.cfg.fwMinor = 21;
  fx.cfg.power = true;
  fx.cfg.graph = true;
  fx.cfg.usage = true;
  fx.link = std::make_unique<Link>(fx.port, fx.cfg);
  fx.link->tick(fx.now);
  const auto body = bodyOf(fx.port.sent()[0]);
  const auto tail = unhex(
      "09a162667715"
      "0a84090a0c0d"
      "0b820606"
      "0ca4000101187802190280031830");
  EXPECT_TRUE(std::equal(tail.rbegin(), tail.rend(), body.rbegin()));
  const auto caps = unhex("02ad");  // disp + 8 keys + ext + feats_more + ql + tc
  EXPECT_NE(std::search(body.begin(), body.end(), caps.begin(), caps.end()), body.end());
}

TEST(Folio, SnapshotKeepsBranchAndStart) {
  Fixture fx = folio();
  fx.deliver("base/snapshot_two");
  const Session* s = sessionOf(fx, 2);
  ASSERT_NE(s, nullptr);
  EXPECT_STREQ(s->br, "feat/login");
  EXPECT_EQ(s->t0, 1793993000u);
  EXPECT_STREQ(sessionOf(fx, 1)->br, "main");
}

TEST(Folio, GaugesDecodeAndClear) {
  Fixture fx = folio();
  fx.deliver("base/snapshot_two");
  fx.deliver("base/session_gauges");
  const Session* s = sessionOf(fx, 2);
  EXPECT_EQ(s->ctx, 72);
  EXPECT_STREQ(s->mdl, "Opus 4.7");
  EXPECT_EQ(s->pm, AL_PERM_MODE_PLAN);
  EXPECT_EQ(s->pr, 128u);
  EXPECT_EQ(s->prs, AL_PR_STATE_APPROVED);
  fx.deliver("base/session_gauges_cleared");
  EXPECT_EQ(s->ctx, CTX_UNKNOWN);
  EXPECT_EQ(s->pr, 0u);
  EXPECT_EQ(s->prs, AL_PR_STATE_NONE);
  EXPECT_STREQ(s->mdl, "Opus 4.7");  // absent: unchanged
  EXPECT_STREQ(s->br, "feat/login");
}

TEST(Folio, JobEtaAndExit) {
  Fixture fx = folio();
  fx.deliver("base/session_job_eta");
  const Session* s = sessionOf(fx, 4);
  ASSERT_NE(s, nullptr);
  EXPECT_EQ(s->eta, 120u);
  EXPECT_EQ(s->t0, 1793995200u);
  EXPECT_EQ(s->exit, EXIT_NONE);
  fx.deliver("base/session_job_exit");
  EXPECT_EQ(s->exit, 101);
  EXPECT_EQ(s->eta, 120u);
}

TEST(Folio, DoneSummaryReplacesTheTurnFiguresWhole) {
  Fixture fx = folio();
  fx.deliver("base/snapshot_two");
  fx.deliver("base/session_done_summary");  // sid 3: done with all five
  const Session* s = sessionOf(fx, 3);
  ASSERT_NE(s, nullptr);
  EXPECT_EQ(s->turn.has, TURN_FC | TURN_LA | TURN_LR | TURN_TP | TURN_DUR);
  EXPECT_EQ(s->turn.fc, 3);
  EXPECT_EQ(s->turn.la, 120u);
  EXPECT_EQ(s->turn.lr, 14u);
  EXPECT_TRUE(s->turn.tp);
  EXPECT_EQ(s->turn.dur, 252u);
  fx.deliver("base/session_done_summary_partial");  // error: tp false, dur 37; fc, la, lr unknown
  EXPECT_EQ(s->turn.has, TURN_TP | TURN_DUR);
  EXPECT_FALSE(s->turn.tp);
  EXPECT_EQ(s->turn.dur, 37u);
  EXPECT_EQ(s->turn.fc, 0);
}

TEST(Folio, AStateChangeClearsTheTurnFiguresAndTheSameStateKeepsThem) {
  Fixture fx = folio();
  fx.deliver("base/session_done_summary");
  const Session* s = sessionOf(fx, 3);
  fx.finishUpd(3, AL_SESS_STATE_DONE);  // st again, unchanged
  EXPECT_EQ(s->turn.dur, 252u);
  fx.sessionUpd(3, 9, "another summary");  // no st, no figures
  EXPECT_EQ(s->turn.fc, 3);
  fx.finishUpd(3, AL_SESS_STATE_WORK);
  EXPECT_EQ(s->turn.has, 0);
  EXPECT_EQ(s->turn.la, 0u);
}

TEST(Folio, SuggestedRepliesDecodeAndAnEmptyListIsNone) {
  Fixture fx = folio();
  fx.deliver("base/session_ask");
  const Session* s = sessionOf(fx, 1);
  ASSERT_NE(s, nullptr);
  ASSERT_EQ(s->rpCount, 2);
  EXPECT_STREQ(s->rp[0], "Yes, go ahead");
  EXPECT_STREQ(s->rp[1], "No");
  upd(fx, 1, 1, [](CborWriter& w) {
    w.uint(18);
    w.array(0);
  });
  EXPECT_EQ(s->rpCount, 0);
}

TEST(Folio, AtMostThreeRepliesAreKept) {
  Fixture fx = folio();
  upd(fx, 5, 1, [](CborWriter& w) {
    w.uint(18);
    w.array(4);
    for (const char* t : {"a", "b", "c", "d"}) w.text(t);
  });
  const Session* s = sessionOf(fx, 5);
  ASSERT_NE(s, nullptr);
  EXPECT_EQ(s->rpCount, MAX_REPLIES);
  EXPECT_STREQ(s->rp[2], "c");
}

TEST(Folio, QueuedMessageAndItsEnd) {
  Fixture fx = folio();
  fx.deliver("base/session_queued");
  const Session* s = sessionOf(fx, 3);
  ASSERT_NE(s, nullptr);
  EXPECT_STREQ(s->qd, "run the tests again");
  fx.sessionUpd(3, 35, "");
  EXPECT_STREQ(s->qd, "");
}

TEST(Folio, SnoozeNotifyAndStepResult) {
  Fixture fx = folio();
  upd(fx, 6, 4, [](CborWriter& w) {
    w.uint(13);
    w.uint(1793999999);
    w.uint(14);
    w.boolean(true);
    w.uint(15);
    w.uint(4);
    w.uint(16);
    w.boolean(false);
  });
  const Session* s = sessionOf(fx, 6);
  ASSERT_NE(s, nullptr);
  EXPECT_EQ(s->snz, 1793999999u);
  EXPECT_TRUE(s->ntf);
  EXPECT_EQ(s->ok, StepOk::Failed);
  fx.sessionUpd(6, 15, nullptr, 5);  // the next step runs: no result yet
  EXPECT_EQ(s->ok, StepOk::Running);
  upd(fx, 6, 1, [](CborWriter& w) {
    w.uint(16);
    w.boolean(true);
  });
  EXPECT_EQ(s->ok, StepOk::Ok);
  fx.sessionUpd(6, 13, nullptr, 0);  // 0 = not snoozed
  EXPECT_EQ(s->snz, 0u);
}

TEST(Folio, LongTextsAreCutOnCharacterBoundaries) {
  Fixture fx = folio();
  // 15 ASCII bytes then a 3-byte character: 18 bytes, past mdl's 16.
  fx.sessionUpd(7, 22, "abcdefghijklmno\xE2\x80\xA6");
  EXPECT_STREQ(sessionOf(fx, 7)->mdl, "abcdefghijklmno");
  const std::string longQd = std::string(47, 'q') + "\xC3\xA9";  // 49 bytes, past 48
  fx.sessionUpd(7, 35, longQd.c_str());
  EXPECT_EQ(std::string(sessionOf(fx, 7)->qd), std::string(47, 'q'));
}

TEST(Folio, VersionMovesForWhatAScreenShows) {
  Fixture fx = folio();
  fx.deliver("base/snapshot_two");
  struct Shown {
    uint64_t key;
    const char* text;
    uint64_t v;
  };
  const Shown shown[] = {{5, "main2", 0},  {22, "M", 0},     {23, nullptr, 2},  {24, nullptr, 9},
                         {25, nullptr, 3}, {13, nullptr, 7}, {19, nullptr, 60}, {20, nullptr, 1},
                         {35, "later", 0}, {30, nullptr, 2}, {34, nullptr, 100}};
  for (const auto& s : shown) {
    const uint32_t before = fx.link->version();
    fx.sessionUpd(2, s.key, s.text, s.v);
    EXPECT_NE(fx.link->version(), before) << "key " << s.key;
  }
  const uint32_t before = fx.link->version();
  upd(fx, 2, 1, [](CborWriter& w) {
    w.uint(14);
    w.boolean(true);
  });
  EXPECT_NE(fx.link->version(), before);
  const uint32_t rpBefore = fx.link->version();
  upd(fx, 2, 1, [](CborWriter& w) {
    w.uint(18);
    w.array(1);
    w.text("ok");
  });
  EXPECT_NE(fx.link->version(), rpBefore);
}

TEST(Folio, VersionStaysForContextStepsResultAndStart) {
  Fixture fx = folio();
  fx.deliver("base/snapshot_two");
  const uint32_t before = fx.link->version();
  fx.sessionUpd(2, 21, nullptr, 40);  // ctx
  fx.sessionUpd(2, 15, nullptr, 9);   // n
  fx.sessionUpd(2, 7, nullptr, 1);    // t0
  upd(fx, 2, 1, [](CborWriter& w) {
    w.uint(16);
    w.boolean(true);
  });
  EXPECT_EQ(fx.link->version(), before);
  EXPECT_EQ(sessionOf(fx, 2)->ctx, 40);
  EXPECT_EQ(sessionOf(fx, 2)->t0, 1u);
}

TEST(Folio, ReviewKeysOfADiffRequest) {
  Fixture fx = folio();
  fx.deliver("base/attention_review_diff");
  const Attention* a = fx.link->model().attentionFor(21);
  ASSERT_NE(a, nullptr);
  EXPECT_EQ(a->rv, AL_REVIEW_KIND_DIFF);
  EXPECT_EQ(a->rl, 161u);
  EXPECT_STREQ(a->note, "Back off exponentially between retries");
  EXPECT_EQ(a->addN, 2u);
  EXPECT_EQ(a->delN, 1u);
  EXPECT_STREQ(a->text, "src/net/retry.rs");
}

TEST(Folio, ReviewKeysOfAPlanRequest) {
  Fixture fx = folio();
  fx.deliver("base/attention_review_plan");
  const Attention* a = fx.link->model().attentionFor(22);
  ASSERT_NE(a, nullptr);
  EXPECT_EQ(a->rv, AL_REVIEW_KIND_PLAN);
  EXPECT_EQ(a->rl, 2310u);
  EXPECT_EQ(a->textLen, 2310u);
  EXPECT_EQ(a->addN, 0u);
  EXPECT_STREQ(a->note, "");
}

TEST(Folio, AnUnknownReviewKindCostsTheReviewNotTheRequest) {
  Fixture fx = folio();
  uint8_t b[48];
  CborWriter w(b, sizeof(b));
  w.map(6);
  w.uint(0);
  w.uint(30);
  w.uint(1);
  w.uint(2);
  w.uint(2);
  w.uint(AL_ATT_KIND_APPROVAL);
  w.uint(6);
  w.array(1);
  w.uint(AL_ACTION_APPROVE);
  w.uint(17);
  w.uint(9);  // a kind this reader does not know
  w.uint(18);
  w.uint(100);
  ASSERT_TRUE(w.ok());
  fx.envelope(AL_MT_ATTENTION, {b, b + w.size()});
  const Attention* a = fx.link->model().attentionFor(30);
  ASSERT_NE(a, nullptr);
  EXPECT_EQ(a->rv, 0);
  EXPECT_EQ(a->rl, 0u);
  EXPECT_EQ(fx.link->fetchReview(30), 0u);
}

TEST(Folio, WelcomeKeepsRepliesZoneAndCfg) {
  Fixture fx;
  fx.linkUp();  // base/welcome: no replies
  EXPECT_FALSE(fx.link->repliesOffered());
  EXPECT_EQ(fx.link->tzOffsetMin(), -480);
  EXPECT_EQ(fx.link->alertMode(), AL_ALERT_MODE_FULL);
  fx.deliver("base/welcome_replies");
  EXPECT_TRUE(fx.link->repliesOffered());
  fx.deliver("base/welcome_done_buzz");
  EXPECT_FALSE(fx.link->repliesOffered());
  EXPECT_EQ(fx.link->doneBuzz(), AL_DONE_BUZZ_ARMED);
  EXPECT_EQ(fx.link->peerMinor(), 31u);
}

TEST(Folio, CfgMessagesChangeOnlyWhatTheyCarry) {
  Fixture fx;
  fx.linkUp();
  fx.deliver("base/cfg_quiet");
  EXPECT_EQ(fx.link->alertMode(), AL_ALERT_MODE_QUIET);
  EXPECT_EQ(fx.link->quietUntil(), 1763900000u);
  EXPECT_EQ(fx.link->privacy(), AL_PRIVACY_PREVIEW);
  fx.deliver("base/cfg_done_buzz");
  EXPECT_EQ(fx.link->doneBuzz(), AL_DONE_BUZZ_ALL);
  EXPECT_EQ(fx.link->alertMode(), AL_ALERT_MODE_QUIET);  // absent: unchanged
  fx.deliver("base/welcome");                            // a new welcome starts from the defaults
  EXPECT_EQ(fx.link->alertMode(), AL_ALERT_MODE_FULL);
  EXPECT_EQ(fx.link->quietUntil(), 0u);
}

TEST(Folio, UsageIsAFullReplacementWithItsOwnCounter) {
  Fixture fx = folio();
  const uint32_t ver = fx.link->version();
  const uint32_t uv = fx.link->usageVersion();
  fx.now = 5000;
  fx.deliver("ext/usage/usage_both");
  const Usage& u = fx.link->usage();
  EXPECT_EQ(u.at, 1793995200u);
  EXPECT_EQ(u.rxMs, 5000u);
  EXPECT_EQ(u.has, USAGE_H5 | USAGE_H5R | USAGE_H5O | USAGE_WK | USAGE_WKR);
  EXPECT_EQ(u.h5, 82);
  EXPECT_EQ(u.h5r, 1794004200u);
  EXPECT_EQ(u.h5o, 1793998800u);
  EXPECT_EQ(u.wk, 41);
  EXPECT_EQ(u.wkr, 1794340800u);
  EXPECT_NE(fx.link->usageVersion(), uv);
  EXPECT_EQ(fx.link->version(), ver);
  fx.deliver("ext/usage/usage_none");
  EXPECT_EQ(u.has, 0);
  EXPECT_EQ(u.at, 1793995200u);
  EXPECT_EQ(u.h5, 0);
}

TEST(Folio, GraphIsKeptOnlyForTheSessionAskedFor) {
  Fixture fx = folio();
  fx.deliver("ext/graph/graph");  // sid 3, never asked: dropped
  EXPECT_EQ(fx.link->graph().sid, 0u);
  ASSERT_NE(fx.link->fetchGraph(3), 0u);
  EXPECT_EQ(bodyOf(fx.port.sent()[0]), vectorBody("ext/graph/cmd_graph"));
  const uint32_t gv = fx.link->graphVersion();
  const uint32_t ver = fx.link->version();
  fx.deliver("ext/graph/graph");
  const Graph& g = fx.link->graph();
  EXPECT_EQ(g.sid, 3u);
  ASSERT_EQ(g.count, 6);
  EXPECT_EQ(g.nodes[2], 595);
  EXPECT_EQ(graphKind(595), 3);  // shell
  EXPECT_EQ(graphState(595), 1);
  EXPECT_EQ(graphLane(595), 1);
  EXPECT_TRUE(graphFork(595));
  EXPECT_TRUE(graphMerge(1108));
  EXPECT_EQ(g.lanes, 2);
  EXPECT_EQ(g.la[1], 1);
  EXPECT_EQ(g.drop, 3u);
  EXPECT_EQ(g.gen, 42u);
  EXPECT_NE(fx.link->graphVersion(), gv);
  EXPECT_EQ(fx.link->version(), ver);
  const uint32_t again = fx.link->graphVersion();
  fx.deliver("ext/graph/graph");  // the same generation: nothing new
  EXPECT_EQ(fx.link->graphVersion(), again);
}

TEST(Folio, GraphNeedsTheClaimAndADaemonOf022) {
  Fixture old = folio(21);
  EXPECT_EQ(old.link->fetchGraph(3), 0u);
  EXPECT_TRUE(old.port.sent().empty());
  Fixture unclaimed;
  welcomeAt(unclaimed, 30);
  EXPECT_EQ(unclaimed.link->fetchGraph(3), 0u);
  Fixture ok = folio(22);
  EXPECT_NE(ok.link->fetchGraph(3), 0u);
}

TEST(Folio, StopAndRerunEncodeLikeTheVectorsAndNeedAHold) {
  Fixture fx = folio();
  EXPECT_EQ(fx.link->cancel(3, 999), 0u);
  EXPECT_EQ(fx.link->rerun(4, 999), 0u);
  EXPECT_TRUE(fx.port.sent().empty());
  ASSERT_NE(fx.link->cancel(3, 1250), 0u);
  EXPECT_EQ(bodyOf(fx.port.sent()[0]), vectorBody("base/cmd_cancel"));
  ASSERT_NE(fx.link->rerun(4, 1250), 0u);
  EXPECT_EQ(bodyOf(fx.port.sent()[0]), vectorBody("base/cmd_rerun"));
}

TEST(Folio, TypeReplyNamesTheSessionsOwnReply) {
  Fixture fx = folio();
  fx.deliver("base/session_ask");  // sid 1: two replies
  fx.port.sent();
  EXPECT_EQ(fx.link->typeReply(1, 2), 0u);  // past rp
  EXPECT_EQ(fx.link->typeReply(9, 0), 0u);  // unknown session
  ASSERT_NE(fx.link->typeReply(1, 1), 0u);
  // cmd type as in base/cmd_type, with arg 100 + index (core SESSION_REPLY_BASE).
  EXPECT_EQ(bodyOf(fx.port.sent()[0]), unhex("a3000b0101031865"));
  const auto shape = vectorBody("base/cmd_type");
  EXPECT_EQ(std::vector<uint8_t>(shape.begin(), shape.begin() + 3), unhex("a3000b"));
}

TEST(Folio, UnqueueEncodesLikeTheVectorOnlyWithAQueuedMessage) {
  Fixture fx = folio();
  fx.deliver("base/snapshot_two");
  fx.sessionUpd(3, 4, "infra");
  EXPECT_EQ(fx.link->unqueue(3), 0u);  // nothing queued
  fx.deliver("base/session_queued");
  ASSERT_NE(fx.link->unqueue(3), 0u);
  EXPECT_EQ(bodyOf(fx.port.sent()[0]), vectorBody("base/cmd_unqueue"));
}

TEST(Folio, SnoozeAndNotifyBodies) {
  Fixture fx = folio();
  ASSERT_NE(fx.link->snooze(3, 30), 0u);
  EXPECT_EQ(bodyOf(fx.port.sent()[0]), unhex("a30002010303181e"));
  ASSERT_NE(fx.link->notifyDone(3, true), 0u);
  EXPECT_EQ(bodyOf(fx.port.sent()[0]), unhex("a3000801030301"));
  ASSERT_NE(fx.link->notifyDone(3, false), 0u);
  EXPECT_EQ(bodyOf(fx.port.sent()[0]), unhex("a3000801030300"));
  EXPECT_EQ(fx.link->snooze(0, 30), 0u);
}

TEST(Folio, ADaemonOf029GetsNoReviewFetch) {
  Fixture fx = folio(29);
  EXPECT_EQ(fx.link->peerMinor(), 29u);
  fx.deliver("base/attention_review_diff");  // as if the keys came anyway
  ASSERT_NE(fx.link->model().attentionFor(21), nullptr);
  fx.port.sent();
  EXPECT_EQ(fx.link->fetchReview(21), 0u);
  EXPECT_TRUE(fx.port.sent().empty());
  EXPECT_EQ(fx.link->detail().rid, 0u);
}

TEST(Folio, ReviewFetchEncodesLikeTheVectorAndAssembles) {
  Fixture fx = folio();
  fx.deliver("base/attention_approval");  // rid 7: no rv
  EXPECT_EQ(fx.link->fetchReview(7), 0u);
  fx.deliver("base/attention_review_diff");  // rid 21, sid 2
  fx.port.sent();
  const uint32_t id = fx.link->fetchReview(21);
  ASSERT_NE(id, 0u);
  EXPECT_EQ(bodyOf(fx.port.sent()[0]), vectorBody("base/cmd_review"));
  EXPECT_TRUE(fx.link->detail().isReview(21));
  fx.deliver("base/detail_review");
  const Detail& d = fx.link->detail();
  EXPECT_EQ(d.len, 161u);
  EXPECT_EQ(d.total, 161u);
  EXPECT_TRUE(d.done);
  EXPECT_EQ(d.rv, AL_REVIEW_KIND_DIFF);
  EXPECT_EQ(std::string(d.text).rfind("src/net/retry.rs\n@\n", 0), 0u);
  fx.result(id, true);
  EXPECT_TRUE(fx.link->detail().done);
  EXPECT_FALSE(fx.link->detail().failed);
}

TEST(Folio, AReviewAndATextNeverShareChunks) {
  Fixture fx = folio();
  fx.deliver("base/attention_review_diff");
  // A text fetch of rid 21 does not take the review's chunks (they carry rv).
  ASSERT_NE(fx.link->fetchDetail(21), 0u);
  fx.deliver("base/detail_review");
  EXPECT_EQ(fx.link->detail().len, 0u);
  EXPECT_FALSE(fx.link->detail().failed);
  // A review fetch does not take a chunk of the request's text (no rv).
  ASSERT_NE(fx.link->fetchReview(21), 0u);
  uint8_t b[48];
  CborWriter w(b, sizeof(b));
  w.map(5);
  w.uint(0);
  w.uint(21);
  w.uint(1);
  w.uint(2);
  w.uint(2);
  w.text("the request's own text");
  w.uint(3);
  w.uint(0);
  w.uint(4);
  w.uint(22);
  ASSERT_TRUE(w.ok());
  fx.envelope(AL_MT_DETAIL, {b, b + w.size()});
  EXPECT_EQ(fx.link->detail().len, 0u);
  fx.deliver("base/detail_review");
  EXPECT_EQ(fx.link->detail().len, 161u);
}

TEST(Folio, AClearEndsTheReviewFetch) {
  Fixture fx = folio();
  fx.deliver("base/attention_review_diff");
  ASSERT_NE(fx.link->fetchReview(21), 0u);
  uint8_t b[8];
  CborWriter w(b, sizeof(b));
  w.map(1);
  w.uint(0);
  w.uint(21);
  fx.envelope(AL_MT_CLEAR, {b, b + w.size()});
  EXPECT_EQ(fx.link->detail().rid, 0u);
  EXPECT_EQ(fx.link->detail().rv, 0);
}

TEST(Folio, AResetForgetsUsageAndGraph) {
  Fixture fx = folio();
  fx.deliver("ext/usage/usage_both");
  ASSERT_NE(fx.link->fetchGraph(3), 0u);
  fx.deliver("ext/graph/graph");
  fx.link->reset();
  EXPECT_EQ(fx.link->usage().at, 0u);
  EXPECT_EQ(fx.link->graph().sid, 0u);
  EXPECT_FALSE(fx.link->repliesOffered());
}

// Presence (proto 0.12): a request sent with hush (key 12) keeps it, for the banner and the glow.
TEST(Folio, AttentionKeepsHush) {
  Fixture fx;
  fx.linkUp();
  uint8_t b[48];
  CborWriter w(b, sizeof(b));
  w.map(5);
  w.uint(0);
  w.uint(31);
  w.uint(1);
  w.uint(2);
  w.uint(2);
  w.uint(AL_ATT_KIND_APPROVAL);
  w.uint(6);
  w.array(1);
  w.uint(AL_ACTION_APPROVE);
  w.uint(12);
  w.boolean(true);
  ASSERT_TRUE(w.ok());
  fx.envelope(AL_MT_ATTENTION, {b, b + w.size()});
  const Attention* a = fx.link->model().attentionFor(31);
  ASSERT_NE(a, nullptr);
  EXPECT_TRUE(a->hush);
  fx.approval(32, 2);  // without the key
  ASSERT_NE(fx.link->model().attentionFor(32), nullptr);
  EXPECT_FALSE(fx.link->model().attentionFor(32)->hush);
}

// ---- proto 0.32: editing any word, typed answers ----------------------------------------------------

namespace {
void feedBody(Fixture& fx, const uint8_t* buf, const size_t n) {
  const auto f = frameOf({buf, buf + n});
  fx.link->feed(f.data(), f.size(), fx.now);
}

// A kb_cands for keyboard `kid` with `line`, tl and, when selLen > 0, sel [selOff, selLen].
void kbCandsSel(Fixture& fx, const uint32_t kid, const uint32_t seq, const std::string& line, const uint32_t tl,
                const uint32_t selOff = 0, const uint32_t selLen = 0) {
  std::vector<uint8_t> buf(line.size() + 48);
  CborWriter w(buf.data(), buf.size());
  w.map(2);
  w.uint(0);
  w.uint(22);
  w.uint(3);
  w.map(selLen ? 6 : 5);
  w.uint(0);
  w.uint(kid);
  w.uint(1);
  w.uint(seq);
  w.uint(2);
  w.array(1);
  w.text("flash");
  w.uint(5);
  w.text(line.c_str());
  w.uint(6);
  w.uint(tl);
  if (selLen) {
    w.uint(7);
    w.array(2);
    w.uint(selOff);
    w.uint(selLen);
  }
  ASSERT_TRUE(w.ok());
  feedBody(fx, buf.data(), w.size());
}

// Request 30 of session 3: q0 text (dt "fast"), q1 choice with Other (df bit 1, a description, df bit 3 beyond
// its options), q2 bool, q3 an unknown kind.
void typedQuestions(Fixture& fx) {
  uint8_t buf[256];
  CborWriter w(buf, sizeof(buf));
  w.map(2);
  w.uint(0);
  w.uint(AL_MT_ATTENTION);
  w.uint(3);
  w.map(5);
  w.uint(0);
  w.uint(30);
  w.uint(1);
  w.uint(3);
  w.uint(2);
  w.uint(AL_ATT_KIND_QUESTION);
  w.uint(3);
  w.text("4 questions");
  w.uint(16);
  w.array(4);
  w.map(5);  // q0
  w.uint(0);
  w.text("Name");
  w.uint(1);
  w.text("Project name?");
  w.uint(2);
  w.array(0);
  w.uint(4);
  w.uint(2);
  w.uint(6);
  w.text("fast");
  w.map(5);  // q1
  w.uint(0);
  w.text("Lang");
  w.uint(1);
  w.text("Language?");
  w.uint(2);
  w.array(2);
  w.map(2);
  w.uint(0);
  w.text("Rust");
  w.uint(1);
  w.text("Safe and fast");
  w.map(1);
  w.uint(0);
  w.text("Go");
  w.uint(5);
  w.uint(0x0A);
  w.uint(7);
  w.boolean(true);
  w.map(4);  // q2
  w.uint(0);
  w.text("Tests");
  w.uint(1);
  w.text("Add tests?");
  w.uint(2);
  w.array(2);
  w.map(1);
  w.uint(0);
  w.text("Yes");
  w.map(1);
  w.uint(0);
  w.text("No");
  w.uint(4);
  w.uint(1);
  w.map(4);  // q3
  w.uint(0);
  w.text("New");
  w.uint(1);
  w.text("Later kind?");
  w.uint(2);
  w.array(1);
  w.map(1);
  w.uint(0);
  w.text("A");
  w.uint(4);
  w.uint(9);
  ASSERT_TRUE(w.ok());
  feedBody(fx, buf, w.size());
}

// A result for `re` with err and qi.
void resultQi(Fixture& fx, const uint32_t re, const uint8_t err, const uint8_t qi) {
  uint8_t buf[32];
  CborWriter w(buf, sizeof(buf));
  w.map(4);
  w.uint(0);
  w.uint(AL_MT_RESULT);
  w.uint(1);
  w.uint(78);
  w.uint(2);
  w.uint(re);
  w.uint(3);
  w.map(3);
  w.uint(0);
  w.boolean(false);
  w.uint(1);
  w.uint(err);
  w.uint(4);
  w.uint(qi);
  feedBody(fx, buf, w.size());
}

Fixture keys32(const uint32_t minor = 32) {
  Fixture fx;
  fx.linkUp();
  welcomeKeysAt(fx, minor);
  fx.port.sent();
  return fx;
}
}  // namespace

TEST(Keys32, QuestionsCarryKindDefaultsOtherAndDescriptions) {
  Fixture fx;
  fx.linkUp();
  typedQuestions(fx);
  const Attention* a = fx.link->model().attentionFor(30);
  ASSERT_NE(a, nullptr);
  ASSERT_EQ(a->questionCount, 4);
  const Question* q = a->questions;
  EXPECT_EQ(q[0].kind, QuestionKind::Text);
  EXPECT_STREQ(q[0].defText, "fast");
  EXPECT_TRUE(q[0].typedOnly());
  EXPECT_EQ(q[1].kind, QuestionKind::Choice);
  EXPECT_TRUE(q[1].other);
  EXPECT_TRUE(q[1].typed());
  EXPECT_FALSE(q[1].typedOnly());
  EXPECT_EQ(q[1].defPicks, 0x02);  // bit 3 names no option
  EXPECT_STREQ(q[1].descs[0], "Safe and fast");
  EXPECT_STREQ(q[1].descs[1], "");
  EXPECT_EQ(q[2].kind, QuestionKind::Bool);
  EXPECT_FALSE(q[2].typed());
  EXPECT_EQ(q[3].kind, QuestionKind::Choice);  // an unknown kind
}

// Issue #9: the daemon cuts a text to its limit and ends it in "…" (3 bytes). Every limit
// is kept whole with that ellipsis (caps.tc ah, aq, al, sq, sum, repo and br).
TEST(Link, TextAtItsLimitKeepsItsEllipsis) {
  const auto cut = [](const size_t limit) {
    std::string t(limit - 3, 'a');
    return t + "\xE2\x80\xA6";
  };
  Fixture fx;
  fx.linkUp();
  fx.snapshotOne(3, AL_SESS_STATE_INPUT, false);
  const std::string q = cut(TC_LIMIT[TC_SQ]), sum = cut(TC_LIMIT[TC_SUM]), repo = cut(TC_LIMIT[TC_REPO]),
                    br = cut(TC_LIMIT[TC_BR]);
  fx.sessionUpd(3, 17, q.c_str());
  fx.sessionUpd(3, 9, sum.c_str());
  fx.sessionUpd(3, 4, repo.c_str());
  fx.sessionUpd(3, 5, br.c_str());
  const Session* s = sessionOf(fx, 3);
  ASSERT_NE(s, nullptr);
  EXPECT_EQ(std::string(s->q), q);
  EXPECT_EQ(std::string(s->sum), sum);
  EXPECT_EQ(std::string(s->repo), repo);
  EXPECT_EQ(std::string(s->br), br);

  const char* head = "Q1 \xD0\x9E\xD1\x87\xD0\xB5\xD0\xBD\xD1\x8C\xE2\x80\xA6";  // "Q1 Очень…", 16 B
  ASSERT_EQ(strlen(head), TC_LIMIT[TC_AH] + 0u);
  const std::string text = cut(TC_LIMIT[TC_AQ]), opt = cut(TC_LIMIT[TC_AL]);
  uint8_t buf[2048];
  CborWriter w(buf, sizeof(buf));
  w.map(2);
  w.uint(0);
  w.uint(AL_MT_ATTENTION);
  w.uint(3);
  w.map(5);
  w.uint(0);
  w.uint(30);
  w.uint(1);
  w.uint(3);
  w.uint(2);
  w.uint(AL_ATT_KIND_QUESTION);
  w.uint(3);
  w.text("1 question");
  w.uint(16);
  w.array(1);
  w.map(3);
  w.uint(0);
  w.text(head);
  w.uint(1);
  w.text(text.c_str());
  w.uint(2);
  w.array(2);
  w.map(1);
  w.uint(0);
  w.text(opt.c_str());
  w.map(1);
  w.uint(0);
  w.text("No");
  ASSERT_TRUE(w.ok());
  feedBody(fx, buf, w.size());
  const Attention* a = fx.link->model().attentionFor(30);
  ASSERT_NE(a, nullptr);
  ASSERT_EQ(a->questionCount, 1);
  EXPECT_STREQ(a->questions[0].header, head);
  EXPECT_EQ(std::string(a->questions[0].text), text);
  EXPECT_EQ(std::string(a->questions[0].opts[0]), opt);
}

TEST(Keys32, KbSelAndKbTextGoOnlyToA032Daemon) {
  {
    Fixture old = keys32(31);
    ASSERT_NE(old.link->kbStart(5, 3, KEYS3, 3), 0u);
    old.port.sent();
    char page[64];
    EXPECT_EQ(old.link->kbSel(6), 0u);
    EXPECT_EQ(old.link->kbText(0, page, sizeof(page)), 0u);
    EXPECT_TRUE(old.port.sent().empty());
  }
  Fixture fx = keys32();
  char page[64];
  EXPECT_EQ(fx.link->kbSel(6), 0u);  // no keyboard open
  ASSERT_NE(fx.link->kbStart(5, 3, KEYS3, 3), 0u);
  fx.port.sent();
  ASSERT_NE(fx.link->kbSel(6), 0u);
  EXPECT_EQ(bodyOf(fx.port.sent()[0]), unhex("a3001821010303"
                                             "06"));  // cmd_kb_sel: sid 3, arg 6
  ASSERT_NE(fx.link->kbSel(-1), 0u);
  EXPECT_EQ(bodyOf(fx.port.sent()[0]), unhex("a20018210103"));  // cmd_kb_sel_clear
  const uint32_t id = fx.link->kbText(0, page, sizeof(page));
  ASSERT_NE(id, 0u);
  EXPECT_EQ(bodyOf(fx.port.sent()[0]), unhex("a3001822010303"
                                             "00"));  // cmd_kb_text: sid 3, arg 0
  EXPECT_EQ(fx.link->kbTextPage().state, KbTextPage::State::Waiting);

  kbCandsSel(fx, 5, 1, "hello flash world", 17, 6, 5);
  const KbCands* c = fx.link->kbCands(0);
  ASSERT_NE(c, nullptr);
  EXPECT_TRUE(c->hasTl);
  EXPECT_EQ(c->tl, 17u);
  EXPECT_EQ(c->selOff, 6u);
  EXPECT_EQ(c->selLen, 5u);

  // kb_text: kid 5, off 0, "hello flash world", tl 17, sel [6, 5]; then its result.
  uint8_t buf[64];
  CborWriter w(buf, sizeof(buf));
  w.map(2);
  w.uint(0);
  w.uint(33);
  w.uint(3);
  w.map(5);
  w.uint(0);
  w.uint(5);
  w.uint(1);
  w.uint(0);
  w.uint(2);
  w.text("hello flash world");
  w.uint(3);
  w.uint(17);
  w.uint(4);
  w.array(2);
  w.uint(6);
  w.uint(5);
  feedBody(fx, buf, w.size());
  resultFor(fx, id, true);
  const KbTextPage& p = fx.link->kbTextPage();
  EXPECT_EQ(p.state, KbTextPage::State::Done);
  EXPECT_EQ(p.len, 17u);
  EXPECT_EQ(p.tl, 17u);
  EXPECT_EQ(p.selOff, 6u);
  EXPECT_EQ(p.selLen, 5u);
  EXPECT_STREQ(page, "hello flash world");

  // A result without its page is a failed fetch.
  const uint32_t id2 = fx.link->kbText(40, page, sizeof(page));
  ASSERT_NE(id2, 0u);
  resultFor(fx, id2, true);
  EXPECT_EQ(fx.link->kbTextPage().state, KbTextPage::State::Failed);
  EXPECT_EQ(fx.link->kbTextPage().err, AL_RESULT_ERR_STALE);
}

TEST(Keys32, AnAnswerKeyboardKeepsADraftThatAnswerSends) {
  {
    Fixture old = keys32(31);
    typedQuestions(old);
    EXPECT_EQ(old.link->kbStartAnswer(9, 30, 0, KEYS3, 3), 0u);  // an older daemon
  }
  Fixture fx = keys32();
  typedQuestions(fx);
  EXPECT_EQ(fx.link->kbStartAnswer(9, 30, 2, KEYS3, 3), 0u);  // bool: no typed answer
  EXPECT_EQ(fx.link->kbStartAnswer(9, 30, 4, KEYS3, 3), 0u);  // no such question
  EXPECT_EQ(fx.link->kbStartAnswer(9, 31, 0, KEYS3, 3), 0u);  // no such request
  ASSERT_NE(fx.link->kbStartAnswer(9, 30, 0, KEYS3, 3), 0u);
  const auto start = bodyOf(fx.port.sent()[0]);
  const auto tail = unhex("03181e0400");  // rid 30, qi 0
  EXPECT_TRUE(std::equal(tail.rbegin(), tail.rend(), start.rbegin()));
  EXPECT_EQ(start[0], 0xa5);
  EXPECT_TRUE(fx.link->kbAnswering());

  kbCandsSel(fx, 9, 1, "crosspoint", 10);
  const uint32_t done = fx.link->kbSend(0);  // Done: no hold
  ASSERT_NE(done, 0u);
  EXPECT_EQ(fx.link->answerDraft(30), nullptr);  // not before the daemon keeps it
  resultFor(fx, done, true);
  EXPECT_EQ(fx.link->kbKid(), 0u);
  const AnswerDraft* d = fx.link->answerDraft(30);
  ASSERT_NE(d, nullptr);
  EXPECT_EQ(d->mask, 0x01);
  EXPECT_STREQ(d->preview[0], "crosspoint");

  // q1's Other: a long text keeps its end behind an ellipsis; Back (kb_end arg 0) keeps it too.
  fx.port.sent();
  ASSERT_NE(fx.link->kbStartAnswer(9, 30, 1, KEYS3, 3), 0u);
  const std::string line = std::string(60, 'a') + "END";
  kbCandsSel(fx, 9, 1, line, 200);
  ASSERT_NE(fx.link->kbEnd(false), 0u);
  ASSERT_EQ(d->mask, 0x03);
  EXPECT_EQ(strncmp(d->preview[1], "\xE2\x80\xA6", 3), 0);
  EXPECT_LE(strlen(d->preview[1]), DRAFT_PREVIEW_MAX);
  EXPECT_STREQ(d->preview[1] + strlen(d->preview[1]) - 3, "END");
  fx.port.sent();

  uint8_t picks[4] = {0, 0, 1, 1};
  EXPECT_EQ(fx.link->answer(30, picks, 4, 1250, 0x04), 0u);  // no draft for q2
  picks[1] = 1;
  EXPECT_EQ(fx.link->answer(30, picks, 4, 1250, 0x03), 0u);  // a pick and a draft on q1
  picks[1] = 0;
  EXPECT_EQ(fx.link->answer(30, picks, 4, 999, 0x03), 0u);  // the hold still applies
  const uint32_t ans = fx.link->answer(30, picks, 4, 1250, 0x03);
  ASSERT_NE(ans, 0u);
  const auto body = bodyOf(fx.port.sent()[0]);
  const auto tx = unhex("0a03");
  EXPECT_TRUE(std::equal(tx.rbegin(), tx.rend(), body.rbegin()));

  // A refused question names its index.
  resultQi(fx, ans, AL_RESULT_ERR_DENIED, 1);
  EXPECT_EQ(fx.link->lastOutcome().qi, 1);
  resultQi(fx, ans, AL_RESULT_ERR_DENIED, 9);
  EXPECT_EQ(fx.link->lastOutcome().qi, KB_ERR_NONE);  // beyond the model's questions

  // kb_end arg 1 discards only the new composition: the stored draft stays.
  ASSERT_NE(fx.link->kbStartAnswer(9, 30, 0, KEYS3, 3), 0u);
  ASSERT_NE(fx.link->kbEnd(true), 0u);
  EXPECT_EQ(fx.link->answerDraft(30)->mask, 0x03);
}

// Core's 0.32 vectors (agentlink 18ac37d), as the device reads and builds them.
TEST(Keys32, MatchesCoreVectors) {
  Fixture fx = keys32();
  fx.deliver("base/attention_ask_kinds");  // rid 23, sid 3
  const Attention* a = fx.link->model().attentionFor(23);
  ASSERT_NE(a, nullptr);
  ASSERT_EQ(a->questionCount, 4);
  EXPECT_EQ(a->questions[0].kind, QuestionKind::Choice);
  EXPECT_EQ(a->questions[0].defPicks, 2);
  EXPECT_TRUE(a->questions[0].other);
  EXPECT_EQ(a->questions[1].kind, QuestionKind::Bool);
  EXPECT_EQ(a->questions[1].defPicks, 1);
  EXPECT_EQ(a->questions[2].kind, QuestionKind::Text);
  EXPECT_STREQ(a->questions[2].defText, "ship it");
  EXPECT_EQ(a->questions[3].kind, QuestionKind::Number);
  EXPECT_STREQ(a->questions[3].defText, "3");

  // Drafts for q2 and q3 through answer keyboards (kb_start_answer: rid 23, qi 2), then the answer.
  for (uint8_t qi = 2; qi <= 3; ++qi) {
    ASSERT_NE(fx.link->kbStartAnswer(6, 23, qi, KEYS3, 3), 0u);
    const auto start = bodyOf(fx.port.sent()[0]);
    const auto want = bodyOf(unhex(vec("ext/keys/kb_start_answer").hex));
    if (qi == 2) EXPECT_TRUE(std::equal(want.end() - 4, want.end(), start.end() - 4));  // 03 17 04 02
    kbCandsSel(fx, 6, 1, qi == 2 ? "ship it" : "3", qi == 2 ? 7 : 1);
    const uint32_t done = fx.link->kbSend(0);
    ASSERT_NE(done, 0u);
    resultFor(fx, done, true);
  }
  fx.port.sent();
  const uint8_t picks[4] = {2, 1, 0, 0};
  ASSERT_NE(fx.link->answer(23, picks, 4, 1250, 0x0c), 0u);
  EXPECT_EQ(bodyOf(fx.port.sent()[0]), bodyOf(unhex(vec("base/cmd_answer_typed").hex)));

  // Keyboard 5 on session 3: the selection, kb_sel, kb_text and its page.
  Fixture k = keys32();
  ASSERT_NE(k.link->kbStart(5, 3, KEYS3, 3), 0u);
  k.port.sent();
  k.deliver("ext/keys/kb_cands_sel");
  const KbCands* c = k.link->kbCands(0);
  ASSERT_NE(c, nullptr);
  EXPECT_EQ(c->tl, 17u);
  EXPECT_EQ(c->selOff, 6u);
  EXPECT_EQ(c->selLen, 5u);
  ASSERT_NE(k.link->kbSel(8), 0u);
  EXPECT_EQ(bodyOf(k.port.sent()[0]), bodyOf(unhex(vec("ext/keys/cmd_kb_sel").hex)));
  ASSERT_NE(k.link->kbSel(-1), 0u);
  EXPECT_EQ(bodyOf(k.port.sent()[0]), bodyOf(unhex(vec("ext/keys/cmd_kb_sel_clear").hex)));
  char page[64];
  const uint32_t id = k.link->kbText(0, page, sizeof(page));
  ASSERT_NE(id, 0u);
  EXPECT_EQ(bodyOf(k.port.sent()[0]), bodyOf(unhex(vec("ext/keys/cmd_kb_text").hex)));
  k.deliver("ext/keys/kb_text");
  resultFor(k, id, true);
  EXPECT_EQ(k.link->kbTextPage().state, KbTextPage::State::Done);
  EXPECT_EQ(k.link->kbTextPage().selOff, 6u);
  EXPECT_STREQ(page, "hello there world");
}

// ---- vectors: the codec round trip (R5.1) --------------------------------------------------------

namespace {
// Reads one item and writes it again with the same writer calls the link uses.
bool copyItem(CborReader& r, CborWriter& w, const int depth = 0) {
  if (depth > CborReader::MAX_DEPTH) return false;
  switch (r.peek()) {
    case CborType::Uint: {
      uint64_t v;
      if (!r.readUint(v)) return false;
      w.uint(v);
      return true;
    }
    case CborType::Nint: {
      int64_t v;
      if (!r.readInt(v)) return false;
      w.sint(v);
      return true;
    }
    case CborType::Bytes: {
      const uint8_t* s;
      size_t n;
      if (!r.readBytes(s, n)) return false;
      w.bytes(s, n);
      return true;
    }
    case CborType::Text: {
      const char* s;
      size_t n;
      if (!r.readText(s, n)) return false;
      w.text(s, n);
      return true;
    }
    case CborType::Array: {
      size_t n;
      if (!r.readArray(n)) return false;
      w.array(n);
      for (size_t i = 0; i < n; ++i) {
        if (!copyItem(r, w, depth + 1)) return false;
      }
      return true;
    }
    case CborType::Map: {
      size_t n;
      if (!r.readMap(n)) return false;
      w.map(n);
      for (size_t i = 0; i < 2 * n; ++i) {
        if (!copyItem(r, w, depth + 1)) return false;
      }
      return true;
    }
    case CborType::Simple: {
      bool v;
      if (!r.readBool(v)) return false;
      w.boolean(v);
      return true;
    }
    case CborType::Invalid:
      break;
  }
  return false;
}
}  // namespace

// Proto 0.35 rich last messages (caps.rich, opt-in). The reader (minor 36) never claims
// caps.rich, so no daemon sends these to it: the link does not handle them (R5.2). They still pass
// the codec round trip below.
constexpr const char* SKIPPED_VECTORS[] = {"base/hello_rich", "base/session_last_message_rich", "base/cmd_blob",
                                           "base/blob"};

// Every vector of the pinned core (CORE_REV), base and extensions, decodes and re-encodes byte for
// byte. The link's own encoders are held to the device-to-daemon vectors by the tests that name them
// (cmd_*, hello_*, kb_*, fw_ack_*).
TEST(Vectors, EveryVectorReencodesByteForByte) {
  size_t n = 0;
  for (const auto& v : VECTORS) {
    const auto bytes = unhex(v.hex);
    std::vector<uint8_t> out(bytes.size() + 16);
    CborReader r(bytes.data(), bytes.size());
    CborWriter w(out.data(), out.size());
    ASSERT_TRUE(copyItem(r, w)) << v.path;
    EXPECT_TRUE(r.atEnd()) << v.path;
    ASSERT_TRUE(w.ok()) << v.path;
    out.resize(w.size());
    EXPECT_EQ(out, bytes) << v.path;
    ++n;
  }
  EXPECT_EQ(n, sizeof(VECTORS) / sizeof(VECTORS[0]));
  // The 0.34 vectors are in the corpus.
  for (const char* p : {"base/cmd_view", "base/sel", "base/sel_none", "base/hello_text_caps"}) vec(p);
  for (const char* p : SKIPPED_VECTORS) vec(p);
}

// A blob is not for a minor-34 reader: it changes nothing even after a welcome.
TEST(Vectors, ASkippedRichBlobLeavesTheModelAlone) {
  Fixture fx;
  welcomeAt(fx, FOLLOW_MINOR);
  fx.deliver("base/snapshot_two");
  const uint32_t v = fx.link->version();
  fx.deliver("base/blob");
  EXPECT_EQ(fx.link->state(), LinkState::Linked);
  EXPECT_EQ(fx.link->version(), v);
  EXPECT_TRUE(fx.port.sent().empty());
}

// ---- session follow (proto 0.34, core PROTOCOL.md §6k) -------------------------------------------

namespace {
// A sel for `sid` alone, as a daemon of 0.34 sends it.
void deliverSel(Fixture& fx, const uint32_t sid) {
  uint8_t buf[32];
  CborWriter w(buf, sizeof(buf));
  w.map(2);
  w.uint(0);
  w.uint(AL_MT_SEL);
  w.uint(3);
  w.map(1);
  w.uint(0);
  w.uint(sid);
  ASSERT_TRUE(w.ok());
  const auto f = frameOf({buf, buf + w.size()});
  fx.link->feed(f.data(), f.size(), fx.now);
}
}  // namespace

TEST(Follow, ViewEncodesLikeTheVector) {
  Fixture fx;
  welcomeAt(fx, FOLLOW_MINOR);
  fx.deliver("base/snapshot_two");
  ASSERT_NE(fx.link->view(2), 0u);
  const auto sent = fx.port.sent();
  ASSERT_EQ(sent.size(), 1u);
  uint64_t type = 0;
  EXPECT_EQ(bodyOf(sent[0], &type), bodyOf(unhex(vec("base/cmd_view").hex)));
  EXPECT_EQ(type, AL_MT_CMD);
  // The session the daemon already holds: nothing more to tell it.
  EXPECT_EQ(fx.link->view(2), 0u);
  EXPECT_EQ(fx.link->view(0), 0u);
  EXPECT_TRUE(fx.port.sent().empty());
  ASSERT_NE(fx.link->view(1), 0u);
}

TEST(Follow, NoViewToADaemonBelow034) {
  Fixture fx;
  welcomeAt(fx, FOLLOW_MINOR - 1);
  fx.deliver("base/snapshot_two");
  EXPECT_EQ(fx.link->view(2), 0u);
  EXPECT_TRUE(fx.port.sent().empty());
  // A sel from it (it never sends one) is ignored too.
  fx.deliver("base/sel");
  EXPECT_EQ(fx.link->followPending(), 0u);
}

TEST(Follow, SelMovesTheDeviceWithoutAnEcho) {
  Fixture fx;
  welcomeAt(fx, FOLLOW_MINOR);
  fx.deliver("base/snapshot_two");
  const uint32_t v = fx.link->version();
  fx.deliver("base/sel");  // sid 2, chosen on a desk
  EXPECT_EQ(fx.link->followPending(), 2u);
  EXPECT_EQ(fx.link->version(), v);  // polled, not a repaint
  EXPECT_TRUE(fx.port.sent().empty());
  fx.link->followDone();
  EXPECT_EQ(fx.link->followPending(), 0u);
  // The screen that jumped for it opens session 2: no view goes back.
  EXPECT_EQ(fx.link->view(2), 0u);
  EXPECT_TRUE(fx.port.sent().empty());
}

TEST(Follow, SelNoneHasNoUidAndKeepsTheDeviceWhereItIs) {
  Fixture fx;
  welcomeAt(fx, FOLLOW_MINOR);
  fx.deliver("base/snapshot_two");
  fx.deliver("base/sel");
  fx.deliver("base/sel_none");  // {0: 0}: no by, no uid
  EXPECT_EQ(fx.link->followPending(), 0u);
  EXPECT_EQ(fx.link->state(), LinkState::Linked);
  // Nothing is selected now: the user's pick of session 2 goes out again.
  EXPECT_NE(fx.link->view(2), 0u);
}

TEST(Follow, TheUsersOwnPickWinsOverAWaitingSel) {
  Fixture fx;
  welcomeAt(fx, FOLLOW_MINOR);
  fx.deliver("base/snapshot_two");
  deliverSel(fx, 9);  // not here yet: it waits
  EXPECT_EQ(fx.link->followPending(), 9u);
  EXPECT_EQ(fx.link->model().find(9), nullptr);
  ASSERT_NE(fx.link->view(1), 0u);
  EXPECT_EQ(fx.link->followPending(), 0u);
}

TEST(Follow, AWelcomeForgetsTheSelection) {
  Fixture fx;
  welcomeAt(fx, FOLLOW_MINOR);
  fx.deliver("base/snapshot_two");
  ASSERT_NE(fx.link->view(2), 0u);
  welcomeAt(fx, FOLLOW_MINOR);  // a daemon restart forgets it
  EXPECT_NE(fx.link->view(2), 0u);
  fx.link->reset();
  EXPECT_EQ(fx.link->followPending(), 0u);
}

// ---- curating: tidy, evict, restore (proto 0.36, core PROTOCOL.md §6m)
// -------------------------------------------------------

namespace {
// A gone for `sid`, as one frame.
std::vector<uint8_t> goneFrame(const uint32_t sid) {
  uint8_t buf[16];
  CborWriter w(buf, sizeof(buf));
  w.map(2);
  w.uint(0);
  w.uint(AL_MT_GONE);
  w.uint(3);
  w.map(1);
  w.uint(0);
  w.uint(sid);
  return frameOf({buf, buf + w.size()});
}
// What was sent, one cmd, matches vector `name` (the cmd's body: no id, no envelope).
void expectCmdLike(Fixture& fx, const char* name) {
  const auto sent = fx.port.sent();
  ASSERT_EQ(sent.size(), 1u);
  uint64_t type = 0;
  EXPECT_EQ(bodyOf(sent[0], &type), bodyOf(unhex(vec(name).hex)));
  EXPECT_EQ(type, AL_MT_CMD);
}
void deliverGone(Fixture& fx, const uint32_t sid) {
  const auto f = goneFrame(sid);
  fx.link->feed(f.data(), f.size(), fx.now);
}
}  // namespace

TEST(Curate, EncodesLikeTheVectors) {
  Fixture fx;
  welcomeAt(fx, CURATE_MINOR);
  EXPECT_TRUE(fx.link->curateOffered());
  ASSERT_NE(fx.link->tidy(), 0u);
  expectCmdLike(fx, "base/cmd_tidy");  // {0: 25}, no sid
  ASSERT_NE(fx.link->evict(2), 0u);
  expectCmdLike(fx, "base/cmd_evict");  // {0: 26, 1: 2}
  ASSERT_NE(fx.link->restore(), 0u);
  expectCmdLike(fx, "base/cmd_restore");  // {0: 27}
}

TEST(Curate, NotOfferedBelow036) {
  Fixture fx;
  welcomeAt(fx, CURATE_MINOR - 1);
  EXPECT_FALSE(fx.link->curateOffered());
  EXPECT_EQ(fx.link->tidy(), 0u);
  EXPECT_EQ(fx.link->evict(2), 0u);
  EXPECT_EQ(fx.link->restore(), 0u);
  EXPECT_TRUE(fx.port.sent().empty());
}

// The daemon's answer to tidy: a burst of gones for the resting sessions. The working and selected
// ones it keeps stay, and the selection with them; a session that wakes comes back as an upd.
TEST(Curate, AGoneBurstClearsTheRestingAndAnUpdBringsOneBack) {
  Fixture fx;
  welcomeAt(fx, CURATE_MINOR);
  fx.deliver("base/snapshot_two");  // sids 1 and 2
  for (uint32_t sid = 3; sid <= 6; ++sid) fx.sessionUpd(sid, 1, nullptr, 0);
  ASSERT_NE(fx.link->view(2), 0u);
  ASSERT_NE(fx.link->tidy(), 0u);
  fx.port.sent();
  std::vector<uint8_t> burst;
  for (uint32_t sid = 3; sid <= 6; ++sid) {
    const auto f = goneFrame(sid);
    burst.insert(burst.end(), f.begin(), f.end());
  }
  const uint32_t v = fx.link->version();
  fx.link->feed(burst.data(), burst.size(), fx.now);
  EXPECT_NE(fx.link->version(), v);
  EXPECT_NE(fx.link->model().find(1), nullptr);
  EXPECT_NE(fx.link->model().find(2), nullptr);
  for (uint32_t sid = 3; sid <= 6; ++sid) EXPECT_EQ(fx.link->model().find(sid), nullptr) << sid;
  EXPECT_EQ(fx.link->view(2), 0u);  // still the selection: no echo
  EXPECT_EQ(fx.link->followPending(), 0u);
  fx.sessionUpd(4, 2, nullptr, AL_SESS_STATE_WORK);  // session 4 starts working again
  EXPECT_NE(fx.link->model().find(4), nullptr);
  EXPECT_TRUE(fx.port.sent().empty());
}

// An evicted session that goes on working stays off the list (the daemon sends it nothing); it comes
// back as a full upd once it needs the user.
TEST(Curate, AnEvictedSessionComesBackOnInput) {
  Fixture fx;
  welcomeAt(fx, CURATE_MINOR);
  fx.deliver("base/snapshot_two");
  fx.sessionUpd(1, 2, nullptr, AL_SESS_STATE_WORK);  // session 1 works
  ASSERT_NE(fx.link->evict(1), 0u);
  fx.port.sent();
  deliverGone(fx, 1);
  EXPECT_EQ(fx.link->model().find(1), nullptr);
  EXPECT_NE(fx.link->model().find(2), nullptr);
  fx.sessionUpd(1, 2, nullptr, AL_SESS_STATE_INPUT);  // input: the daemon sends it again
  ASSERT_NE(fx.link->model().find(1), nullptr);
  EXPECT_EQ(fx.link->model().find(1)->state, AL_SESS_STATE_INPUT);
  EXPECT_TRUE(fx.port.sent().empty());
}

// Evicting the selection: the daemon follows the gone with sel {0: 0}. The device stays where it
// is, nothing waits to open, and a later pick goes out as a view again.
TEST(Curate, EvictingTheSelectionGetsSelNone) {
  Fixture fx;
  welcomeAt(fx, CURATE_MINOR);
  fx.deliver("base/snapshot_two");
  ASSERT_NE(fx.link->view(2), 0u);
  ASSERT_NE(fx.link->evict(2), 0u);
  fx.port.sent();
  deliverGone(fx, 2);
  fx.deliver("base/sel_none");
  EXPECT_EQ(fx.link->model().find(2), nullptr);
  EXPECT_EQ(fx.link->followPending(), 0u);
  EXPECT_EQ(fx.link->state(), LinkState::Linked);
  EXPECT_TRUE(fx.port.sent().empty());
  EXPECT_NE(fx.link->view(1), 0u);
}

// Presses at machine speed send each command once per CURATE_GAP_MS; another command, or evict of
// another session, goes at once; a new link starts afresh.
TEST(Curate, RepeatedPressesSendOnePerGap) {
  Fixture fx;
  welcomeAt(fx, CURATE_MINOR);
  ASSERT_NE(fx.link->tidy(), 0u);
  for (int i = 0; i < 50; ++i) EXPECT_EQ(fx.link->tidy(), 0u);
  fx.link->tick(fx.now + CURATE_GAP_MS - 1);
  EXPECT_EQ(fx.link->tidy(), 0u);
  EXPECT_EQ(fx.port.sent().size(), 1u);
  fx.link->tick(fx.now + CURATE_GAP_MS);
  EXPECT_NE(fx.link->tidy(), 0u);
  ASSERT_NE(fx.link->evict(1), 0u);
  for (int i = 0; i < 50; ++i) EXPECT_EQ(fx.link->evict(1), 0u);
  EXPECT_NE(fx.link->evict(2), 0u);
  ASSERT_NE(fx.link->restore(), 0u);
  for (int i = 0; i < 50; ++i) EXPECT_EQ(fx.link->restore(), 0u);
  EXPECT_EQ(fx.link->evict(0), 0u);
  EXPECT_EQ(fx.port.sent().size(), 4u);
  welcomeAt(fx, CURATE_MINOR);
  EXPECT_NE(fx.link->restore(), 0u);
}

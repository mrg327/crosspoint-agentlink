// Firmware update (core PROTOCOL.md §6c, protocol/ext/fw.cddl): the device side against a fake
// flash, and the link's fw_* messages against core's vectors.
#include <AgentLink/Cbor.h>
#include <AgentLink/Frame.h>
#include <AgentLink/Link.h>
#include <AgentLink/Needle.h>
#include <AgentLink/Ota.h>
#include <AgentLink/Sha256.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <cstring>
#include <deque>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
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

std::string hexOf(const uint8_t* p, const size_t n) {
  static const char* d = "0123456789abcdef";
  std::string s;
  for (size_t i = 0; i < n; ++i) {
    s += d[p[i] >> 4];
    s += d[p[i] & 15];
  }
  return s;
}

const Vector& vec(const char* path) {
  for (const auto& v : VECTORS) {
    if (strcmp(v.path, path) == 0) return v;
  }
  ADD_FAILURE() << "no vector " << path;
  return VECTORS[0];
}

std::vector<uint8_t> bodyOf(const std::vector<uint8_t>& env, uint64_t* type = nullptr, uint64_t* re = nullptr) {
  CborReader r(env.data(), env.size());
  size_t n = 0;
  EXPECT_TRUE(r.readMap(n));
  std::vector<uint8_t> body;
  for (size_t i = 0; i < n; ++i) {
    uint64_t k = 0;
    EXPECT_TRUE(r.readUint(k));
    if (k == 0 && type) {
      EXPECT_TRUE(r.readUint(*type));
      continue;
    }
    if (k == 2 && re) {
      EXPECT_TRUE(r.readUint(*re));
      continue;
    }
    const size_t start = r.offset(env.data());
    EXPECT_TRUE(r.skip());
    if (k == 3) body.assign(env.begin() + start, env.begin() + r.offset(env.data()));
  }
  return body;
}

// The spare slot: what was written, and the failures a test asks for.
class FakeHal : public OtaHal {
 public:
  std::vector<uint8_t> slot;
  uint32_t slotSize = 6553600;
  bool open = false;
  bool finished = false;
  int aborts = 0;
  int writes = 0;
  int failWriteAt = -1;  // this write fails with "Flash error"
  OtaResult beginResult = OtaResult::Ok;
  OtaResult finishResult = OtaResult::Ok;
  std::string err;
  OtaPower pw;
  const char* block = nullptr;
  bool bulkOn = false;
  int bulkCalls = 0;
  int confirms = 0;
  int rollbacks = 0;
  int liveAllocs = 0;
  std::vector<uint8_t> running;  // the running slot: a patch's base
  uint32_t clock = 0;
  uint32_t clockStep = 1;  // per clockMs() call: 1 makes a slice about 100 feeds

  OtaResult begin(const uint32_t size) override {
    err.clear();
    if (beginResult != OtaResult::Ok) return beginResult;
    if (size > slotSize) {
      err = "Image too big";
      return OtaResult::Bad;
    }
    slot.clear();
    open = true;
    finished = false;
    return OtaResult::Ok;
  }
  OtaResult write(const uint8_t* data, const size_t len) override {
    if (!open) {
      err = "No update open";
      return OtaResult::Fail;
    }
    if (writes++ == failWriteAt) {
      err = "Flash error";
      return OtaResult::Fail;
    }
    slot.insert(slot.end(), data, data + len);
    return OtaResult::Ok;
  }
  OtaResult finish() override {
    if (finishResult != OtaResult::Ok) {
      err = "Not an app image";
      return finishResult;
    }
    finished = true;
    open = false;
    return OtaResult::Ok;
  }
  void abort() override {
    ++aborts;
    open = false;
  }
  const char* error() const override { return err.c_str(); }
  OtaPower power() override { return pw; }
  const char* blocker() override { return block; }
  uint8_t* alloc(const size_t len) override {
    if (len > allocMax) return nullptr;
    ++liveAllocs;
    return new uint8_t[len];
  }
  size_t allocMax = SIZE_MAX;  // a bigger request fails, as with no PSRAM
  void release(uint8_t* p) override {
    --liveAllocs;
    delete[] p;
  }
  void bulk(const bool on) override {
    bulkOn = on;
    ++bulkCalls;
  }
  uint32_t baseSize() override { return static_cast<uint32_t>(running.size()); }
  OtaResult baseRead(const uint32_t off, uint8_t* buf, const size_t len) override {
    if (off > running.size() || len > running.size() - off) return OtaResult::Fail;
    memcpy(buf, running.data() + off, len);
    return OtaResult::Ok;
  }
  uint32_t clockMs() override { return clock += clockStep; }
  void confirm() override { ++confirms; }
  void rollback() override { ++rollbacks; }
  size_t win = OTA_PENDING_DEFAULT;  // the transport's window, as a real HAL would report it
  size_t window() override { return win; }
};

struct Ack {
  FwStatus st;
  uint32_t next;
  std::string msg;
  uint32_t re;
  uint8_t win;
};

class FakeSink : public FwAckSink {
 public:
  std::vector<Ack> acks;
  void fwAck(const FwStatus st, const uint32_t next, const char* msg, const uint32_t re, const uint8_t win) override {
    acks.push_back({st, next, msg ? msg : "", re, win});
  }
  std::vector<Ack> take() {
    auto out = acks;
    acks.clear();
    return out;
  }
};

std::vector<uint8_t> image(const size_t n, const uint32_t seed = 7) {
  std::vector<uint8_t> img(n);
  uint32_t x = seed;
  for (auto& b : img) {
    x = x * 1103515245u + 12345u;
    b = static_cast<uint8_t>(x >> 16);
  }
  return img;
}

struct Rig {
  FakeHal hal;
  FakeSink sink;
  Ota ota{hal, sink};
  uint32_t now = 5000;
  uint32_t id = 100;
  std::vector<uint8_t> img = image(10000);

  FwBegin beginFor(const std::vector<uint8_t>& data) const {
    FwBegin b;
    b.size = static_cast<uint32_t>(data.size());
    Sha256::digest(data.data(), data.size(), b.sha);
    b.shaLen = SHA256_LEN;
    snprintf(b.ver, sizeof(b.ver), "1.2.3");
    return b;
  }
  void begin() { ota.fwBegin(beginFor(img), ++id, now); }
  int64_t dropOnce = -1;  // this chunk is lost on the way, once
  void chunk(const uint32_t off) {
    if (static_cast<int64_t>(off) == dropOnce) {
      dropOnce = -1;
      ++id;
      return;
    }
    const size_t n = std::min<size_t>(OTA_CHUNK_MAX, img.size() - off);
    ota.fwChunk(off, img.data() + off, n, ++id, now);
  }
  // Runs the transfer as the daemon does (the StopWatch daemon's ota.rs Window): at most 4
  // unanswered; an ack whose `next` is not the one expected rewinds to it. Starts after the begin's
  // `go`, which the caller has taken from the sink.
  void transfer(const uint32_t from = 0) {
    std::deque<uint32_t> queue;  // the `next` each unanswered chunk will be acked with
    uint32_t sent = from, acked = from;
    size_t stale = 0;
    const auto fill = [&] {
      while (queue.size() < 4 && sent < img.size()) {
        const uint32_t n = static_cast<uint32_t>(std::min<size_t>(OTA_CHUNK_MAX, img.size() - sent));
        chunk(sent);
        sent += n;
        queue.push_back(sent);
      }
    };
    fill();
    for (int guard = 0; guard < 10000 && ota.phase() == OtaPhase::Receiving; ++guard) {
      now += 10;
      ota.tick(now);
      for (const Ack& a : sink.take()) {
        last.push_back(a);
        if (a.st != FwStatus::Go) return;
        if (stale > 0) {
          if (a.next == acked) {
            --stale;
            continue;
          }
          stale = 0;
        }
        const auto it = std::find(queue.begin(), queue.end(), a.next);
        if (it != queue.end()) {
          queue.erase(queue.begin(), it + 1);
          acked = a.next;
        } else if (!(a.next == acked && queue.empty())) {
          stale = queue.empty() ? 0 : queue.size() - 1;
          queue.clear();
          sent = acked = a.next;
        }
        fill();
      }
    }
  }
  std::vector<Ack> last;
};

std::vector<uint8_t> fixture(const char* name) {
  std::ifstream f(std::string(AGENTLINK_OTA_FIXTURES) + "/" + name, std::ios::binary);
  EXPECT_TRUE(f.good()) << name;
  return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

// A delta update: the rig sends the patch (its `img`), the begin describes the rebuilt image.
struct DeltaRig : Rig {
  std::vector<uint8_t> base = fixture("base.bin");
  std::vector<uint8_t> want = fixture("new.bin");
  explicit DeltaRig(const char* patch = "python.patch") {
    img = fixture(patch);
    hal.running = base;
    hal.running.resize(base.size() + 4096, 0xff);  // the slot is bigger than the image in it
  }
  FwBegin deltaBegin() const {
    FwBegin b = beginFor(want);
    b.hasPatch = true;
    b.patch.psize = static_cast<uint32_t>(img.size());
    Sha256::digest(base.data(), base.size(), b.patch.base);
    b.patch.baseLen = SHA256_LEN;
    b.patch.bsize = static_cast<uint32_t>(base.size());
    return b;
  }
  void beginDelta() { ota.fwBegin(deltaBegin(), ++id, now); }
};

}  // namespace

// ---- SHA-256 --------------------------------------------------------------------------------------

TEST(Sha256, KnownAnswers) {
  uint8_t d[SHA256_LEN];
  Sha256::digest(reinterpret_cast<const uint8_t*>(""), 0, d);
  EXPECT_EQ(hexOf(d, 32), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
  Sha256::digest(reinterpret_cast<const uint8_t*>("abc"), 3, d);
  EXPECT_EQ(hexOf(d, 32), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  // The sha in core's fw_begin vector is the SHA-256 of "test".
  Sha256::digest(reinterpret_cast<const uint8_t*>("test"), 4, d);
  EXPECT_EQ(hexOf(d, 32), "9f86d081884c7d659a2feaa0c55ad015a3bf4f1b2b0b822cd15d6c15b0f00a08");
  // Two blocks, fed in odd pieces.
  const char* s = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
  Sha256 h;
  for (size_t i = 0; i < strlen(s); i += 5)
    h.update(reinterpret_cast<const uint8_t*>(s + i), std::min<size_t>(5, strlen(s) - i));
  h.finish(d);
  EXPECT_EQ(hexOf(d, 32), "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
}

TEST(Needle, FindsTheMarkerAcrossChunkBoundaries) {
  const char* marker = "AGENTLINK-OTA;";
  const auto m = reinterpret_cast<const uint8_t*>(marker);
  std::vector<uint8_t> img = image(5000);
  const std::string tail = "xxAGENTLINK-OAGENTLINK-OTA;yy";  // a false start right before it
  img.insert(img.begin() + 3000, tail.begin(), tail.end());
  for (const size_t piece : {1u, 2u, 7u, 13u, 2048u, 6000u}) {
    Needle n(m, strlen(marker));
    for (size_t off = 0; off < img.size(); off += piece) n.feed(img.data() + off, std::min(piece, img.size() - off));
    EXPECT_TRUE(n.found()) << piece;
  }
  Needle none(m, strlen(marker));
  const auto plain = image(5000);
  none.feed(plain.data(), plain.size());
  EXPECT_FALSE(none.found());
  // Self-overlapping needles need the failure table.
  const char* aab = "aab";
  Needle k(reinterpret_cast<const uint8_t*>(aab), 3);
  k.feed(reinterpret_cast<const uint8_t*>("aa"), 2);
  k.feed(reinterpret_cast<const uint8_t*>("ab"), 2);
  EXPECT_TRUE(k.found());
}

// ---- the transfer -----------------------------------------------------------------------------------

TEST(Ota, WholeImageArrivesIsCheckedAndRestarts) {
  Rig r;
  r.begin();
  auto acks = r.sink.take();
  ASSERT_EQ(acks.size(), 1u);
  EXPECT_EQ(acks[0].st, FwStatus::Go);
  EXPECT_EQ(acks[0].next, 0u);
  EXPECT_EQ(acks[0].re, r.id);
  EXPECT_TRUE(r.hal.bulkOn);
  EXPECT_STREQ(r.ota.version(), "1.2.3");

  // Four chunks in flight: none is written or acked until the main loop's tick.
  for (uint32_t off = 0; off < 4 * OTA_CHUNK_MAX; off += OTA_CHUNK_MAX) r.chunk(off);
  EXPECT_TRUE(r.sink.acks.empty());
  EXPECT_TRUE(r.ota.working());
  r.ota.tick(r.now);
  acks = r.sink.take();
  // One cumulative ack for everything the slice wrote (the default window is 4, so all of it).
  ASSERT_EQ(acks.size(), 1u);
  EXPECT_EQ(acks[0].next, 8192u);
  EXPECT_EQ(acks[0].re, r.id);  // re is the last written chunk's id
  EXPECT_EQ(r.ota.percent(), 81);
  EXPECT_FALSE(r.ota.working());

  r.chunk(8192);  // the last 1808 bytes
  r.ota.tick(r.now);
  acks = r.sink.take();
  ASSERT_EQ(acks.size(), 1u);
  EXPECT_EQ(acks[0].st, FwStatus::Done);
  EXPECT_EQ(acks[0].next, 10000u);
  EXPECT_TRUE(r.hal.finished);
  EXPECT_EQ(r.hal.slot, r.img);
  EXPECT_FALSE(r.hal.bulkOn);
  EXPECT_EQ(r.ota.phase(), OtaPhase::Restart);
  EXPECT_EQ(r.ota.lastEnd(), OtaEnd::Done);
  EXPECT_EQ(r.hal.liveAllocs, 0);
  EXPECT_FALSE(r.ota.restartDue(r.now + OTA_RESTART_DELAY_MS - 1));
  EXPECT_TRUE(r.ota.restartDue(r.now + OTA_RESTART_DELAY_MS));
}

TEST(Ota, DaemonWindowRunsToTheEnd) {
  Rig r;
  r.img = image(100 * 1024 + 17);
  r.begin();
  auto begun = r.sink.take();
  ASSERT_EQ(begun.size(), 1u);
  EXPECT_EQ(begun[0].win, OTA_PENDING_DEFAULT);  // no hal.win override: the old-daemon default
  r.transfer();
  EXPECT_EQ(r.ota.phase(), OtaPhase::Restart);
  EXPECT_EQ(r.hal.slot, r.img);
  ASSERT_FALSE(r.last.empty());
  EXPECT_EQ(r.last.back().st, FwStatus::Done);
}

TEST(Ota, BeginAckAnnouncesTheHalWindowClampedByCapacity) {
  Rig r;
  r.hal.win = 16;
  r.begin();
  auto acks = r.sink.take();
  ASSERT_EQ(acks.size(), 1u);
  EXPECT_EQ(acks[0].st, FwStatus::Go);
  EXPECT_EQ(acks[0].win, 16u);  // the pending ring was sized to match
  // Every go while receiving repeats it: after a resync hello the daemon may take any of them for
  // the begin's answer.
  r.chunk(0);
  r.ota.tick(r.now);
  acks = r.sink.take();
  ASSERT_EQ(acks.size(), 1u);
  EXPECT_EQ(acks[0].win, 16u);
}

TEST(Ota, NoRoomForTheBigQueueFallsBackToTheDefaultWindow) {
  Rig r;
  r.hal.win = OTA_PENDING_MAX;
  r.hal.allocMax = OTA_PENDING_DEFAULT * (OTA_CHUNK_MAX + 16);
  r.begin();
  auto acks = r.sink.take();
  ASSERT_EQ(acks.size(), 1u);
  EXPECT_EQ(acks[0].st, FwStatus::Go);
  EXPECT_EQ(acks[0].win, OTA_PENDING_DEFAULT);
  r.transfer();
  EXPECT_EQ(r.ota.phase(), OtaPhase::Restart);
  EXPECT_EQ(r.hal.slot, r.img);
}

TEST(Ota, OneTickWritesSeveralQueuedChunksAndSendsOneCumulativeAck) {
  Rig r;
  r.hal.win = 8;
  r.img = image(8 * OTA_CHUNK_MAX);
  r.begin();
  r.sink.take();
  for (uint32_t off = 0; off < 6 * OTA_CHUNK_MAX; off += OTA_CHUNK_MAX) r.chunk(off);
  const uint32_t lastChunkId = r.id;
  EXPECT_TRUE(r.sink.acks.empty());  // nothing written yet
  r.ota.tick(r.now);
  auto acks = r.sink.take();
  ASSERT_EQ(acks.size(), 1u);  // one go for all six chunks this pass wrote
  EXPECT_EQ(acks[0].st, FwStatus::Go);
  EXPECT_EQ(acks[0].next, 6 * OTA_CHUNK_MAX);
  EXPECT_EQ(acks[0].re, lastChunkId);
  EXPECT_EQ(acks[0].win, 8u);
}

TEST(Ota, AChunkBeyondTheWindowIsNotQueuedAndGetsTheCurrentNext) {
  Rig r;
  r.hal.win = 2;
  r.img = image(8 * OTA_CHUNK_MAX);
  r.begin();
  r.sink.take();
  r.chunk(0);
  r.chunk(OTA_CHUNK_MAX);  // the ring (cap 2) is now full; neither has been written
  EXPECT_TRUE(r.sink.acks.empty());
  r.chunk(2 * OTA_CHUNK_MAX);  // the daemon sent a third chunk past its own window: rewind it
  auto acks = r.sink.take();
  ASSERT_EQ(acks.size(), 1u);
  EXPECT_EQ(acks[0].st, FwStatus::Go);
  EXPECT_EQ(acks[0].next, 0u);  // nothing written yet
  r.ota.tick(r.now);
  acks = r.sink.take();
  ASSERT_EQ(acks.size(), 1u);  // the two queued chunks are written and acked together
  EXPECT_EQ(acks[0].next, 2 * OTA_CHUNK_MAX);
}

TEST(Ota, ALostChunkIsSentAgainAndTheImageCompletes) {
  // (Not the last: with nothing after it, only the daemon's ack timeout notices.)
  for (const int64_t lost : {0, 2048, 6144, 20480, 98304}) {
    Rig r;
    r.img = image(100 * 1024 + 17);
    r.dropOnce = lost;
    r.begin();
    r.sink.take();
    r.transfer();
    EXPECT_EQ(r.ota.phase(), OtaPhase::Restart) << lost;
    EXPECT_EQ(r.hal.slot, r.img) << lost;
  }
}

TEST(Ota, AChunkAtAnotherOffsetIsNotWrittenAndAckedWithNext) {
  Rig r;
  r.begin();
  r.sink.take();
  r.chunk(0);
  r.ota.tick(r.now);
  r.sink.take();
  r.chunk(4096);  // 2048 went missing
  auto acks = r.sink.take();
  ASSERT_EQ(acks.size(), 1u);
  EXPECT_EQ(acks[0].st, FwStatus::Go);
  EXPECT_EQ(acks[0].next, 2048u);
  r.chunk(0);  // a duplicate
  acks = r.sink.take();
  ASSERT_EQ(acks.size(), 1u);
  EXPECT_EQ(acks[0].next, 2048u);
  r.ota.tick(r.now);
  EXPECT_TRUE(r.sink.acks.empty());
  EXPECT_EQ(r.hal.slot.size(), 2048u);
}

TEST(Ota, ResumesAfterTheLinkDropsWithin30s) {
  Rig r;
  r.begin();
  r.sink.take();
  r.chunk(0);
  r.chunk(2048);
  r.chunk(4096);  // still waiting to be written when the link goes
  r.ota.fwLinked(false, r.now);
  EXPECT_TRUE(r.ota.waiting());
  r.now += OTA_IDLE_TIMEOUT_MS - 1;
  r.ota.tick(r.now);  // writes all three queued chunks; acks go nowhere useful
  r.sink.take();
  r.ota.fwLinked(true, r.now);
  r.begin();  // the same image: carry on
  auto acks = r.sink.take();
  ASSERT_FALSE(acks.empty());
  EXPECT_EQ(acks.back().st, FwStatus::Go);
  EXPECT_EQ(acks.back().next, 6144u);               // the waiting chunk was written first
  EXPECT_EQ(acks.back().win, OTA_PENDING_DEFAULT);  // the resume go carries win too
  EXPECT_FALSE(r.ota.waiting());
  EXPECT_EQ(r.hal.aborts, 0);
  r.last.clear();
  r.transfer(6144);
  EXPECT_EQ(r.ota.phase(), OtaPhase::Restart);
  EXPECT_EQ(r.hal.slot, r.img);
}

TEST(Ota, ResumeGoCoversWhatWasFlushedAndAnnouncesTheCurrentTransportWindow) {
  Rig r;
  r.hal.win = 16;  // e.g. BLE: a bigger window than the USB fallback it began on
  r.begin();
  r.sink.take();
  r.chunk(0);
  r.chunk(OTA_CHUNK_MAX);
  r.chunk(2 * OTA_CHUNK_MAX);  // all three still waiting
  r.ota.fwLinked(false, r.now);
  r.ota.fwLinked(true, r.now);
  r.begin();  // resume: flushPending writes the three queued chunks, then one go covers them
  auto acks = r.sink.take();
  ASSERT_FALSE(acks.empty());
  EXPECT_EQ(acks.back().st, FwStatus::Go);
  EXPECT_EQ(acks.back().next, 3 * OTA_CHUNK_MAX);
  EXPECT_EQ(acks.back().win, 16u);
}

TEST(Ota, ThirtySecondsWithoutAChunkStops) {
  Rig r;
  r.begin();
  r.chunk(0);
  r.ota.tick(r.now);
  r.sink.take();
  r.now += OTA_IDLE_TIMEOUT_MS;
  r.ota.tick(r.now);
  auto acks = r.sink.take();
  ASSERT_EQ(acks.size(), 1u);
  EXPECT_EQ(acks[0].st, FwStatus::Stopped);  // unasked
  EXPECT_EQ(acks[0].next, 2048u);
  EXPECT_EQ(acks[0].re, 0u);
  EXPECT_EQ(r.ota.phase(), OtaPhase::Idle);
  EXPECT_EQ(r.ota.lastEnd(), OtaEnd::TimedOut);
  EXPECT_EQ(r.hal.aborts, 1);
  EXPECT_FALSE(r.hal.bulkOn);
  EXPECT_EQ(r.hal.liveAllocs, 0);
  // Too late to resume: the same begin starts over from 0.
  r.begin();
  acks = r.sink.take();
  ASSERT_EQ(acks.size(), 1u);
  EXPECT_EQ(acks[0].st, FwStatus::Go);
  EXPECT_EQ(acks[0].next, 0u);
  // A chunk while idle: stopped.
  Rig idle;
  idle.chunk(0);
  ASSERT_EQ(idle.sink.acks.size(), 1u);
  EXPECT_EQ(idle.sink.acks[0].st, FwStatus::Stopped);
}

TEST(Ota, ChecksumMismatchIsBadAndKeepsTheOldImage) {
  Rig r;
  FwBegin b = r.beginFor(r.img);
  b.sha[0] ^= 1;
  r.ota.fwBegin(b, 1, r.now);
  r.sink.take();
  r.transfer();
  ASSERT_FALSE(r.last.empty());
  EXPECT_EQ(r.last.back().st, FwStatus::Bad);
  EXPECT_EQ(r.last.back().msg, "Checksum mismatch");
  EXPECT_EQ(r.last.back().next, 10000u);
  EXPECT_FALSE(r.hal.finished);
  EXPECT_EQ(r.hal.aborts, 1);
  EXPECT_EQ(r.ota.phase(), OtaPhase::Idle);
  EXPECT_EQ(r.ota.lastEnd(), OtaEnd::Failed);
  EXPECT_STREQ(r.ota.lastMessage(), "Checksum mismatch");
}

TEST(Ota, FlashAndImageFailures) {
  {
    Rig r;
    r.hal.failWriteAt = 1;
    r.begin();
    r.sink.take();
    r.transfer();
    EXPECT_EQ(r.last.back().st, FwStatus::Fail);
    EXPECT_EQ(r.last.back().msg, "Flash error");
    EXPECT_EQ(r.last.back().next, 2048u);
  }
  {
    Rig r;
    r.hal.finishResult = OtaResult::Bad;  // e.g. not an app image for this chip
    r.begin();
    r.sink.take();
    r.transfer();
    EXPECT_EQ(r.last.back().st, FwStatus::Bad);
    EXPECT_EQ(r.last.back().msg, "Not an app image");
  }
  {
    Rig r;
    r.begin();
    r.sink.take();
    std::vector<uint8_t> big(OTA_CHUNK_MAX, 1);
    r.ota.fwChunk(0, big.data(), big.size(), 1, r.now);
    r.ota.fwChunk(2048, big.data(), big.size(), 2, r.now);
    r.ota.fwChunk(4096, big.data(), big.size(), 3, r.now);
    r.ota.fwChunk(6144, big.data(), big.size(), 4, r.now);
    r.ota.tick(r.now);
    r.ota.tick(r.now);
    r.sink.take();
    r.ota.fwChunk(8192, big.data(), big.size(), 5, r.now);  // past 10000
    auto acks = r.sink.take();
    ASSERT_EQ(acks.size(), 1u);
    EXPECT_EQ(acks[0].st, FwStatus::Bad);
    EXPECT_EQ(acks[0].msg, "Too much data");
  }
}

TEST(Ota, RefusalsAndTheirWords) {
  {
    Rig r;  // low battery, not charging
    r.hal.pw.percent = 14;
    r.begin();
    auto a = r.sink.take();
    ASSERT_EQ(a.size(), 1u);
    EXPECT_EQ(a[0].st, FwStatus::Busy);
    EXPECT_EQ(a[0].msg, "Battery too low");
    EXPECT_EQ(a[0].next, 0u);
    EXPECT_EQ(r.ota.phase(), OtaPhase::Idle);
    EXPECT_FALSE(r.hal.open);
    r.hal.pw.charging = true;  // charging: fine
    r.begin();
    EXPECT_EQ(r.sink.take()[0].st, FwStatus::Go);
  }
  {
    Rig r;  // 15% is enough
    r.hal.pw.percent = 15;
    r.begin();
    EXPECT_EQ(r.sink.take()[0].st, FwStatus::Go);
  }
  {
    Rig r;
    r.hal.block = "USB drive on";
    r.begin();
    auto a = r.sink.take();
    EXPECT_EQ(a[0].st, FwStatus::Busy);
    EXPECT_EQ(a[0].msg, "USB drive on");
  }
  {
    Rig r;  // another image while one is open
    r.begin();
    r.sink.take();
    const auto other = image(5000, 99);
    r.ota.fwBegin(r.beginFor(other), 9, r.now);
    auto a = r.sink.take();
    EXPECT_EQ(a[0].st, FwStatus::Busy);
    EXPECT_EQ(a[0].msg, "Already updating");
    EXPECT_EQ(r.ota.phase(), OtaPhase::Receiving);
  }
  {
    Rig r;
    FwBegin b = r.beginFor(r.img);
    b.shaLen = 31;
    r.ota.fwBegin(b, 1, r.now);
    auto a = r.sink.take();
    EXPECT_EQ(a[0].st, FwStatus::Bad);
    EXPECT_EQ(a[0].msg, "Bad update request");
  }
  {
    Rig r;
    r.img = image(r.hal.slotSize + 1);
    r.begin();
    auto a = r.sink.take();
    EXPECT_EQ(a[0].st, FwStatus::Bad);
    EXPECT_EQ(a[0].msg, "Image too big");
    EXPECT_EQ(r.hal.liveAllocs, 0);
  }
  {
    Rig r;
    r.hal.beginResult = OtaResult::Unsupported;
    r.begin();
    auto a = r.sink.take();
    EXPECT_EQ(a[0].st, FwStatus::Bad);
    EXPECT_EQ(a[0].msg, "This device can't update itself");
  }
}

TEST(Ota, StopAndCancel) {
  {
    Rig r;  // begin size 0 stops
    r.begin();
    r.chunk(0);
    r.ota.tick(r.now);
    r.sink.take();
    FwBegin stop;
    r.ota.fwBegin(stop, 77, r.now);
    auto a = r.sink.take();
    ASSERT_EQ(a.size(), 1u);
    EXPECT_EQ(a[0].st, FwStatus::Stopped);
    EXPECT_EQ(a[0].re, 77u);
    EXPECT_EQ(r.ota.lastEnd(), OtaEnd::Stopped);
    EXPECT_EQ(r.hal.aborts, 1);
    r.ota.fwBegin(stop, 78, r.now);  // nothing open: still stopped
    EXPECT_EQ(r.sink.take()[0].st, FwStatus::Stopped);
  }
  {
    Rig r;  // Back on the device
    r.begin();
    r.chunk(0);
    r.ota.tick(r.now);
    r.sink.take();
    r.ota.cancel(r.now);
    auto a = r.sink.take();
    ASSERT_EQ(a.size(), 1u);
    EXPECT_EQ(a[0].st, FwStatus::Stopped);
    EXPECT_EQ(a[0].next, 2048u);
    EXPECT_EQ(a[0].re, 0u);
    EXPECT_EQ(r.ota.lastEnd(), OtaEnd::Cancelled);
    EXPECT_FALSE(r.hal.bulkOn);
    EXPECT_EQ(r.hal.liveAllocs, 0);
  }
}

TEST(Ota, RollbackGuard) {
  {
    Rig r;  // an update from this link: a welcome keeps it
    r.ota.boot(0, true, true);
    r.ota.tick(OTA_HEALTHY_MS * 2);
    EXPECT_EQ(r.hal.confirms, 0);
    r.ota.fwLinked(true, 1000);
    EXPECT_EQ(r.hal.confirms, 1);
    EXPECT_FALSE(r.ota.unconfirmed());
    r.ota.fwLinked(true, 2000);  // a re-welcome changes nothing
    r.ota.tick(OTA_CONFIRM_MS + 1);
    EXPECT_EQ(r.hal.confirms, 1);
    EXPECT_EQ(r.hal.rollbacks, 0);
  }
  {
    Rig r;  // never welcomed: the old image after 5 min
    r.ota.boot(100, true, true);
    r.ota.tick(100 + OTA_CONFIRM_MS - 1);
    EXPECT_EQ(r.hal.rollbacks, 0);
    r.ota.tick(100 + OTA_CONFIRM_MS);
    EXPECT_EQ(r.hal.rollbacks, 1);
    EXPECT_EQ(r.hal.confirms, 0);
  }
  {
    Rig r;  // unconfirmed but not from the link (the Wi-Fi updater): keeps itself after a minute
    r.ota.boot(0, true, false);
    r.ota.tick(OTA_HEALTHY_MS - 1);
    EXPECT_EQ(r.hal.confirms, 0);
    r.ota.tick(OTA_HEALTHY_MS);
    EXPECT_EQ(r.hal.confirms, 1);
    EXPECT_EQ(r.hal.rollbacks, 0);
  }
  {
    Rig r;  // a confirmed image does nothing
    r.ota.boot(0, false, false);
    r.ota.fwLinked(true, 10);
    r.ota.tick(OTA_CONFIRM_MS * 2);
    EXPECT_EQ(r.hal.confirms + r.hal.rollbacks, 0);
  }
}

// ---- the link ------------------------------------------------------------------------------------

namespace {

class FakePort : public LinkPort {
 public:
  std::vector<uint8_t> rx;
  std::vector<std::vector<uint8_t>> out;
  size_t read(uint8_t* buf, const size_t cap) override {
    if (rx.empty()) return 0;
    const size_t n = std::min(cap, rx.size());
    memcpy(buf, rx.data(), n);
    rx.erase(rx.begin(), rx.begin() + n);
    return n;
  }
  void write(const uint8_t* data, const size_t len) override { out.emplace_back(data, data + len); }
  bool messageFramed() const override { return true; }  // whole envelopes: easy to look at
};

class Recorder : public FwHandler {
 public:
  std::vector<FwBegin> begins;
  std::vector<std::vector<uint8_t>> chunks;
  std::vector<uint32_t> offs;
  std::vector<uint32_t> ids;
  std::vector<bool> linked;
  void fwBegin(const FwBegin& b, const uint32_t id, uint32_t) override {
    begins.push_back(b);
    ids.push_back(id);
  }
  void fwChunk(const uint32_t off, const uint8_t* d, const size_t n, const uint32_t id, uint32_t) override {
    offs.push_back(off);
    chunks.emplace_back(d, d + n);
    ids.push_back(id);
  }
  void fwLinked(const bool w, uint32_t) override { linked.push_back(w); }
};

struct LinkRig {
  FakePort port;
  LinkConfig cfg;
  std::unique_ptr<Link> link;
  Recorder rec;
  uint32_t now = 1000;
  explicit LinkRig(const bool ota = true) {
    cfg.ota = ota;
    link = std::make_unique<Link>(port, cfg);
    link->setFwHandler(&rec);
  }
  void deliver(const char* path) {
    const auto env = unhex(vec(path).hex);
    port.rx = env;
    link->tick(now);
  }
  void up() {
    link->tick(now);
    deliver("base/welcome");
    ASSERT_EQ(link->state(), LinkState::Linked);
    port.out.clear();
  }
};

}  // namespace

TEST(OtaLink, HelloClaimsTheFeatureAndTheExtensionMinor) {
  LinkRig r;
  r.cfg.fwMinor = 15;
  r.link = std::make_unique<Link>(r.port, r.cfg);
  r.link->tick(r.now);
  ASSERT_EQ(r.port.out.size(), 1u);
  const auto body = bodyOf(r.port.out[0]);
  // ... feats [focus, ack, approve, reply], ext {"fw": 15}, feats_more [ota]
  const auto tail = unhex(
      "088400010203"
      "09a16266770f"
      "0a8109"
      "0b820606"
      "0ca4000101187802190280031830");
  ASSERT_GE(body.size(), tail.size());
  EXPECT_TRUE(std::equal(tail.rbegin(), tail.rend(), body.rbegin()));
  // caps: 9 keys (disp absent here) + ext + feats_more + ql + tc = map(12)
  const auto caps = unhex("02ac");
  EXPECT_NE(std::search(body.begin(), body.end(), caps.begin(), caps.end()), body.end());

  LinkRig off(false);
  off.link->tick(off.now);
  const auto plain = bodyOf(off.port.out[0]);
  // ends with feats, ql and tc: no ext, no feats_more
  const auto plainTail = unhex(
      "088400010203"
      "0b820606"
      "0ca4000101187802190280031830");
  EXPECT_TRUE(std::equal(plainTail.rbegin(), plainTail.rend(), plain.rbegin()));
}

TEST(OtaLink, BeginAndChunkVectorsReachTheHandler) {
  LinkRig r;
  r.up();
  ASSERT_EQ(r.rec.linked.size(), 1u);
  EXPECT_TRUE(r.rec.linked[0]);
  r.deliver("ext/fw/fw_begin");
  ASSERT_EQ(r.rec.begins.size(), 1u);
  const FwBegin& b = r.rec.begins[0];
  EXPECT_EQ(b.size, 1388032u);
  EXPECT_EQ(b.shaLen, 32u);
  EXPECT_EQ(hexOf(b.sha, 32), "9f86d081884c7d659a2feaa0c55ad015a3bf4f1b2b0b822cd15d6c15b0f00a08");
  EXPECT_STREQ(b.ver, "819843e");
  EXPECT_FALSE(b.hasPatch);
  EXPECT_EQ(r.rec.ids[0], 30u);

  r.deliver("ext/fw/fw_begin_patch");
  ASSERT_EQ(r.rec.begins.size(), 2u);
  const FwBegin& p = r.rec.begins[1];
  EXPECT_TRUE(p.hasPatch);
  EXPECT_EQ(p.size, 1314816u);
  EXPECT_EQ(p.patch.psize, 35411u);
  EXPECT_EQ(p.patch.bsize, 1314816u);
  EXPECT_EQ(p.patch.baseLen, 32u);
  EXPECT_EQ(hexOf(p.patch.base, 32), "2c26b46b68ffc68ff99b453c1d30413413422d706483bfa0f98a5e886266e7ae");

  r.deliver("ext/fw/fw_chunk");
  ASSERT_EQ(r.rec.chunks.size(), 1u);
  EXPECT_EQ(r.rec.offs[0], 4096u);
  EXPECT_EQ(r.rec.chunks[0], unhex("e903021000000000"));
  EXPECT_EQ(r.rec.ids.back(), 31u);
  EXPECT_TRUE(r.port.out.empty());  // the link itself answers nothing
}

TEST(OtaLink, NothingReachesTheHandlerBeforeAWelcome) {
  LinkRig r;
  r.link->tick(r.now);
  r.deliver("ext/fw/fw_begin");
  EXPECT_TRUE(r.rec.begins.empty());
}

TEST(OtaLink, AcksEncodeLikeTheVectors) {
  LinkRig r;
  r.up();
  ASSERT_TRUE(r.link->sendFwAck(FwStatus::Go, 6144, nullptr, 31));
  uint64_t type = 0, re = 0;
  EXPECT_EQ(bodyOf(r.port.out[0], &type, &re), bodyOf(unhex(vec("ext/fw/fw_ack_go").hex)));
  EXPECT_EQ(type, 26u);
  EXPECT_EQ(re, 31u);
  ASSERT_TRUE(r.link->sendFwAck(FwStatus::Bad, 1388032, "Signature not trusted", 35));
  EXPECT_EQ(bodyOf(r.port.out[1]), bodyOf(unhex(vec("ext/fw/fw_ack_bad").hex)));
  // Not linked: not sent.
  LinkRig down;
  EXPECT_FALSE(down.link->sendFwAck(FwStatus::Go, 0, nullptr, 0));
}

TEST(OtaLink, BeginGoWithWinEncodesLikeTheVector) {
  LinkRig r;
  r.up();
  ASSERT_TRUE(r.link->sendFwAck(FwStatus::Go, 0, nullptr, 30, 16));
  uint64_t type = 0, re = 0;
  EXPECT_EQ(bodyOf(r.port.out[0], &type, &re), bodyOf(unhex(vec("ext/fw/fw_ack_go_win").hex)));
  EXPECT_EQ(type, 26u);
  EXPECT_EQ(re, 30u);
}

TEST(OtaLink, LosingTheLinkTellsTheHandler) {
  LinkRig r;
  r.up();
  r.link->reset();
  ASSERT_EQ(r.rec.linked.size(), 2u);
  EXPECT_FALSE(r.rec.linked[1]);
}

TEST(OtaLink, TheEngineBehindALinkUpdatesEndToEnd) {
  // The engine as the handler, acks back through the link.
  struct LinkSink : FwAckSink {
    Link* link = nullptr;
    void fwAck(const FwStatus st, const uint32_t next, const char* msg, const uint32_t re, const uint8_t win) override {
      link->sendFwAck(st, next, msg, re, win);
    }
  } sink;
  FakeHal hal;
  Ota ota(hal, sink);
  FakePort port;
  LinkConfig cfg;
  cfg.ota = true;
  Link link(port, cfg);
  sink.link = &link;
  link.setFwHandler(&ota);
  uint32_t now = 1000;
  link.tick(now);
  port.rx = unhex(vec("base/welcome").hex);
  link.tick(now);
  ASSERT_EQ(link.state(), LinkState::Linked);
  port.out.clear();

  const auto img = image(5000);
  uint8_t sha[32];
  Sha256::digest(img.data(), img.size(), sha);
  const auto send = [&](const uint8_t type, const uint32_t id, const std::function<void(CborWriter&)>& body) {
    std::vector<uint8_t> buf(4200);
    CborWriter w(buf.data(), buf.size());
    w.map(3);
    w.uint(0);
    w.uint(type);
    w.uint(1);
    w.uint(id);
    w.uint(3);
    body(w);
    ASSERT_TRUE(w.ok());
    buf.resize(w.size());
    port.rx = buf;
    link.tick(now);
    ota.tick(now);
  };
  send(24, 50, [&](CborWriter& w) {
    w.map(3);
    w.uint(0);
    w.uint(img.size());
    w.uint(1);
    w.bytes(sha, 32);
    w.uint(2);
    w.text("9.9.9");
  });
  for (uint32_t off = 0; off < img.size(); off += 2048) {
    send(25, 51 + off / 2048, [&](CborWriter& w) {
      w.map(2);
      w.uint(0);
      w.uint(off);
      w.uint(1);
      w.bytes(img.data() + off, std::min<size_t>(2048, img.size() - off));
    });
  }
  ASSERT_EQ(port.out.size(), 4u);  // go 0, go 2048, go 4096, done 5000
  uint64_t type = 0, re = 0;
  const auto last = bodyOf(port.out[3], &type, &re);
  EXPECT_EQ(type, 26u);
  EXPECT_EQ(re, 53u);
  EXPECT_EQ(last, unhex("a2000101191388"));  // {st done, next 5000}
  EXPECT_EQ(hal.slot, img);
  EXPECT_EQ(ota.phase(), OtaPhase::Restart);
}

// ---- delta updates (proto 0.21) ----------------------------------------------------------------------

TEST(OtaDelta, BothFixturePatchesRebuildTheImage) {
  for (const char* patch : {"python.patch", "rust.patch"}) {
    DeltaRig r(patch);
    ASSERT_EQ(r.base.size(), 49152u);
    ASSERT_EQ(r.want.size(), 49452u);
    r.beginDelta();
    auto acks = r.sink.take();
    ASSERT_EQ(acks.size(), 1u) << patch;
    EXPECT_EQ(acks[0].st, FwStatus::Go);
    EXPECT_EQ(acks[0].next, 0u);
    EXPECT_EQ(r.ota.patchSize(), r.img.size());
    r.transfer();
    EXPECT_EQ(r.ota.phase(), OtaPhase::Restart) << patch;
    ASSERT_FALSE(r.last.empty());
    EXPECT_EQ(r.last.back().st, FwStatus::Done);
    EXPECT_EQ(r.last.back().next, r.img.size());  // `next` counts patch bytes
    EXPECT_EQ(r.hal.slot, r.want) << patch;
    EXPECT_TRUE(r.hal.finished);
    EXPECT_EQ(r.hal.liveAllocs, 0);
  }
}

TEST(OtaDelta, PatchChunksAreAckedAtOnceThenRebuiltInSlicesWithKeepalives) {
  DeltaRig r;
  // The fixture patch is tiny; advance the fake clock faster so OTA_SLICE_MS still spans
  // several ticks here, the way a real multi-megabyte patch would.
  r.hal.clockStep = 5;
  r.beginDelta();
  r.sink.take();
  const auto psize = static_cast<uint32_t>(r.img.size());
  for (uint32_t off = 0; off < psize; off += OTA_CHUNK_MAX) {
    r.chunk(off);
    auto acks = r.sink.take();
    ASSERT_EQ(acks.size(), 1u);
    EXPECT_EQ(acks[0].st, FwStatus::Go);
    EXPECT_EQ(acks[0].re, r.id);
    EXPECT_EQ(acks[0].next, std::min<uint32_t>(off + OTA_CHUNK_MAX, psize));
  }
  EXPECT_EQ(r.ota.percent(), 0);  // nothing rebuilt yet
  EXPECT_TRUE(r.ota.decoding());
  EXPECT_TRUE(r.ota.working());
  // A slice a second: the first passes rebuild part of the image, a keepalive every 3 s.
  std::vector<Ack> all;
  uint8_t lastPct = 0;
  bool grew = false;
  for (int i = 0; i < 100 && r.ota.phase() == OtaPhase::Receiving; ++i) {
    r.now += 1000;
    r.ota.tick(r.now);
    if (r.ota.phase() == OtaPhase::Receiving) {
      grew = grew || (r.ota.percent() > lastPct && lastPct > 0);
      lastPct = r.ota.percent();
    }
    for (const Ack& a : r.sink.take()) all.push_back(a);
  }
  EXPECT_TRUE(grew);
  ASSERT_GE(all.size(), 2u);
  EXPECT_EQ(all.back().st, FwStatus::Done);
  EXPECT_EQ(r.hal.slot, r.want);
  int keepalives = 0;
  for (size_t i = 0; i + 1 < all.size(); ++i) {
    EXPECT_EQ(all[i].st, FwStatus::Go);
    EXPECT_EQ(all[i].next, psize);
    EXPECT_EQ(all[i].re, 0u);  // unasked
    ++keepalives;
  }
  EXPECT_GE(keepalives, 1);
}

TEST(OtaDelta, ResumesAPatchAndRefusesAnother) {
  DeltaRig r;
  r.beginDelta();
  r.sink.take();
  r.chunk(0);
  r.sink.take();
  r.ota.fwLinked(false, r.now);
  r.now += OTA_IDLE_TIMEOUT_MS - 1;
  r.ota.tick(r.now);
  r.ota.fwLinked(true, r.now);
  FwBegin other = r.deltaBegin();
  other.patch.bsize -= 1;  // another patch for the same image: not this transfer
  r.ota.fwBegin(other, 50, r.now);
  auto a = r.sink.take();
  ASSERT_EQ(a.size(), 1u);
  EXPECT_EQ(a[0].st, FwStatus::Busy);
  EXPECT_EQ(a[0].msg, "Already updating");
  FwBegin whole = r.beginFor(r.want);  // the image itself: not this transfer either
  r.ota.fwBegin(whole, 51, r.now);
  EXPECT_EQ(r.sink.take()[0].msg, "Already updating");
  r.beginDelta();  // the same patch: carry on
  a = r.sink.take();
  ASSERT_EQ(a.size(), 1u);
  EXPECT_EQ(a[0].st, FwStatus::Go);
  EXPECT_EQ(a[0].next, 2048u);
  r.transfer(2048);
  EXPECT_EQ(r.ota.phase(), OtaPhase::Restart);
  EXPECT_EQ(r.hal.slot, r.want);
}

TEST(OtaDelta, PatchesThatCannotApplyAreBadSoTheImageFollows) {
  {
    DeltaRig r;  // the running image is not the base
    r.hal.running[100] ^= 1;
    r.beginDelta();
    auto a = r.sink.take();
    ASSERT_EQ(a.size(), 1u);
    EXPECT_EQ(a[0].st, FwStatus::Bad);
    EXPECT_EQ(a[0].msg, "Base mismatch");
    EXPECT_EQ(r.ota.phase(), OtaPhase::Idle);
    EXPECT_FALSE(r.hal.open);
    EXPECT_EQ(r.hal.liveAllocs, 0);
    // The whole image then goes through.
    r.img = r.want;
    r.begin();
    EXPECT_EQ(r.sink.take()[0].st, FwStatus::Go);
    r.transfer();
    EXPECT_EQ(r.hal.slot, r.want);
  }
  {
    DeltaRig r;  // a base longer than the slot
    FwBegin b = r.deltaBegin();
    b.patch.bsize = static_cast<uint32_t>(r.hal.running.size() + 1);
    r.ota.fwBegin(b, 1, r.now);
    EXPECT_EQ(r.sink.take()[0].msg, "Base mismatch");
  }
  {
    DeltaRig r;  // a device that cannot read its slot takes no patches
    r.hal.running.clear();
    r.beginDelta();
    EXPECT_EQ(r.sink.take()[0].msg, "Base mismatch");
  }
  {
    DeltaRig r;
    FwBegin b = r.deltaBegin();
    b.patch.psize = OTA_PATCH_MAX + 1;
    r.ota.fwBegin(b, 1, r.now);
    auto a = r.sink.take();
    EXPECT_EQ(a[0].st, FwStatus::Bad);
    EXPECT_EQ(a[0].msg, "Patch too big");
    EXPECT_EQ(r.hal.liveAllocs, 0);
  }
  {
    DeltaRig r;
    FwBegin b = r.deltaBegin();
    b.patch.baseLen = 31;
    r.ota.fwBegin(b, 1, r.now);
    EXPECT_EQ(r.sink.take()[0].msg, "Bad update request");
    b = r.deltaBegin();
    b.patch.psize = 0;
    r.ota.fwBegin(b, 2, r.now);
    EXPECT_EQ(r.sink.take()[0].msg, "Bad update request");
  }
}

TEST(OtaDelta, ABrokenPatchEndsBad) {
  {
    DeltaRig r;  // not a patch at all
    std::fill(r.img.begin(), r.img.end(), 0xff);
    r.beginDelta();
    r.sink.take();
    r.transfer();
    ASSERT_FALSE(r.last.empty());
    EXPECT_EQ(r.last.back().st, FwStatus::Bad);
    EXPECT_EQ(r.last.back().msg, "Bad patch");
    EXPECT_EQ(r.ota.lastEnd(), OtaEnd::Failed);
    EXPECT_EQ(r.hal.liveAllocs, 0);
    EXPECT_GE(r.hal.aborts, 1);
  }
  {
    DeltaRig r;  // the right patch for an image the begin does not describe
    FwBegin b = r.deltaBegin();
    b.sha[0] ^= 1;
    r.ota.fwBegin(b, 1, r.now);
    r.sink.take();
    r.transfer();
    EXPECT_EQ(r.last.back().st, FwStatus::Bad);
    EXPECT_EQ(r.last.back().msg, "Checksum mismatch");
  }
  {
    DeltaRig r;  // it rebuilds more than the begin's size
    FwBegin b = r.deltaBegin();
    b.size -= 100;
    r.ota.fwBegin(b, 1, r.now);
    r.sink.take();
    r.transfer();
    EXPECT_EQ(r.last.back().st, FwStatus::Bad);
    EXPECT_EQ(r.last.back().msg, "Too much data");
  }
  {
    DeltaRig r;  // the flash fails under the decoder
    r.hal.failWriteAt = 3;
    r.beginDelta();
    r.sink.take();
    r.transfer();
    EXPECT_EQ(r.last.back().st, FwStatus::Fail);
    EXPECT_EQ(r.last.back().msg, "Flash error");
  }
  {
    DeltaRig r;  // Back while it rebuilds
    r.beginDelta();
    r.sink.take();
    for (uint32_t off = 0; off < r.img.size(); off += OTA_CHUNK_MAX) r.chunk(off);
    r.ota.tick(r.now);
    r.sink.take();
    r.ota.cancel(r.now);
    auto a = r.sink.take();
    ASSERT_EQ(a.size(), 1u);
    EXPECT_EQ(a[0].st, FwStatus::Stopped);
    EXPECT_EQ(r.ota.lastEnd(), OtaEnd::Cancelled);
    EXPECT_EQ(r.hal.liveAllocs, 0);
  }
}

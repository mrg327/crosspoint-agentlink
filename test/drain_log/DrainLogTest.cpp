#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <tuple>
#include <vector>

#include "DrainLog/Clock.h"
#include "DrainLog/Report.h"
#include "DrainLog/Sender.h"
#include "DrainLog/Span.h"
#include "DrainLog/SpanRing.h"
#include "DrainLog/SpanStore.h"

using namespace drainlog;

namespace {

// NOR flash in RAM: erase sets a sector to 0xFF, a write only clears bits. `failAfter` makes the
// n-th next write stop halfway, as a power loss would.
class FakeFlash final : public FlashRegion {
 public:
  explicit FakeFlash(uint32_t sectors) : bytes(sectors * SECTOR, 0xFF) {}
  uint32_t size() const override { return static_cast<uint32_t>(bytes.size()); }
  bool read(uint32_t offset, void* buf, size_t len) override {
    if (offset + len > bytes.size()) return false;
    memcpy(buf, bytes.data() + offset, len);
    return true;
  }
  bool write(uint32_t offset, const void* buf, size_t len) override {
    if (offset + len > bytes.size() || refusing) return false;
    ++writes;
    size_t n = len;
    if (failAfter > 0 && --failAfter == 0) n = len / 2;
    const auto* src = static_cast<const uint8_t*>(buf);
    for (size_t i = 0; i < n; ++i) bytes[offset + i] &= src[i];
    return n == len;
  }
  bool erase(uint32_t sectorOffset) override {
    EXPECT_EQ(sectorOffset % SECTOR, 0u);
    if (sectorOffset + SECTOR > bytes.size()) return false;
    std::fill(bytes.begin() + sectorOffset, bytes.begin() + sectorOffset + SECTOR, 0xFF);
    ++erases;
    return true;
  }

  std::vector<uint8_t> bytes;
  int writes = 0;
  int erases = 0;
  int failAfter = 0;
  bool refusing = false;  // every write fails, nothing written
};

// The link as the sender sees it. Each sendPower gets the next id; the test answers it.
class FakeLink final : public PowerLink {
 public:
  bool up = true;
  uint32_t minor = 29;
  bool answering = true;
  bool sendOk = true;
  std::vector<agentlink::PowerReport> sent;
  std::vector<uint32_t> ids;
  uint32_t ackId = 0;
  agentlink::PowerAck ack = agentlink::PowerAck::Waiting;

  bool linked() const override { return up; }
  uint32_t peerMinor() const override { return minor; }
  bool answers() const override { return answering; }
  uint32_t sendPower(const agentlink::PowerReport& r) override {
    if (!sendOk) return 0;
    sent.push_back(r);
    ids.push_back(static_cast<uint32_t>(sent.size()) + 100);
    return ids.back();
  }
  agentlink::PowerAck powerAck(uint32_t id) const override { return id == ackId ? ack : agentlink::PowerAck::Waiting; }
  // The daemon's result for the last span sent.
  void answer(agentlink::PowerAck a) {
    ackId = ids.back();
    ack = a;
  }
};

// Ticks the sender until nothing more goes out, answering each span Ok; the (boot, seq, bf) sent.
std::vector<std::tuple<uint32_t, uint32_t, bool>> drain(SpanSender& s, FakeLink& link, uint32_t& now) {
  std::vector<std::tuple<uint32_t, uint32_t, bool>> out;
  for (int i = 0; i < 200; ++i) {
    const size_t before = link.sent.size();
    s.tick(&link, false, 250, now);
    if (link.sent.size() > before) {
      const agentlink::PowerReport& r = link.sent.back();
      out.emplace_back(r.boot, r.seq, r.bf);
      link.answer(agentlink::PowerAck::Ok);
    }
    now += 250;
  }
  return out;
}

SpanRecord span(uint32_t boot, uint16_t seq) {
  SpanHead h;
  h.boot = boot;
  h.seq = seq;
  h.rst = 1;
  h.mv0 = 4000;
  h.pct0 = 80;
  Counters c{};
  c.ms[T_AWAKE] = 300000;
  SpanEnd e;
  e.mv = 3990;
  e.pct = 79;
  return makeRecord(h, c, e);
}

std::vector<std::pair<uint32_t, uint16_t>> contents(SpanRing& ring) {
  std::vector<std::pair<uint32_t, uint16_t>> out;
  ring.forEach(
      [](const SpanRecord& r, void* ctx) {
        static_cast<std::vector<std::pair<uint32_t, uint16_t>>*>(ctx)->emplace_back(r.boot, r.seq);
        return true;
      },
      &out);
  return out;
}

}  // namespace

// ---- the meter ---------------------------------------------------------------------------------------

TEST(DrainMeter, TimesEachStateFromItsChanges) {
  Meter m;
  m.start(1000);
  m.set(T_HI, true, 1000);
  m.set(T_HI, false, 1250);
  m.set(T_HI, true, 2000);
  m.set(T_PANEL, true, 1500);
  m.set(T_PANEL, true, 1700);  // no change: still from 1500
  m.set(T_PANEL, false, 2500);
  m.addRefresh();
  m.addRefresh();
  m.addTouch();
  const Counters c = m.take(3000);
  EXPECT_EQ(c.ms[T_AWAKE], 2000u);
  EXPECT_EQ(c.ms[T_HI], 250u + 1000u);
  EXPECT_EQ(c.ms[T_PANEL], 1000u);
  EXPECT_EQ(c.ms[T_READER], 0u);
  EXPECT_EQ(c.refreshes, 2u);
  EXPECT_EQ(c.touches, 1u);
  // take() starts the counters again; the states run on.
  const Counters next = m.take(4000);
  EXPECT_EQ(next.ms[T_AWAKE], 1000u);
  EXPECT_EQ(next.ms[T_HI], 1000u);
  EXPECT_EQ(next.ms[T_PANEL], 0u);
  EXPECT_EQ(next.refreshes, 0u);
}

TEST(DrainMeter, LightMeanIsWeightedByTime) {
  Meter m;
  m.start(0);
  m.setLight(true, 20, 0);
  m.setLight(true, 80, 1000);   // 1 s at 20 %
  m.setLight(false, 80, 4000);  // 3 s at 80 %
  const Counters c = m.take(10000);
  EXPECT_EQ(c.ms[T_LIGHT], 4000u);
  const SpanRecord r = makeRecord(SpanHead{}, c, SpanEnd{});
  EXPECT_EQ(r.ltp, 65u);  // (20 x 1 + 80 x 3) / 4
}

TEST(DrainMeter, RestoredCountersGoOn) {
  Meter a;
  a.start(0);
  a.set(T_READER, true, 0);
  a.fold(5000);
  const Counters kept = a.counters();  // what RTC memory holds at the reset
  Meter b;
  b.start(100);  // the new boot's clock
  b.restore(kept);
  const Counters c = b.take(1100);
  EXPECT_EQ(c.ms[T_AWAKE], 6000u);
  EXPECT_EQ(c.ms[T_READER], 5000u);  // the reader is not on in the new boot until it says so
}

// ---- the record ----------------------------------------------------------------------------------------

TEST(DrainRecord, CrcCoversTheDataButNotTheSentMark) {
  SpanRecord r = span(7, 3);
  EXPECT_TRUE(valid(r));
  r.sent = SENT;
  EXPECT_TRUE(valid(r));
  r.mv ^= 1;
  EXPECT_FALSE(valid(r));
  EXPECT_EQ(SENT_OFFSET, 76u);
  EXPECT_EQ(PER_SECTOR, 51u);
}

// ---- the ring ------------------------------------------------------------------------------------------

TEST(DrainRing, AppendsAndFindsTheHeadAgainAfterAReboot) {
  FakeFlash flash(4);
  {
    SpanRing ring(flash);
    ASSERT_TRUE(ring.scan());
    EXPECT_EQ(ring.slots(), 4 * PER_SECTOR);
    EXPECT_EQ(ring.count(), 0u);
    for (uint16_t i = 0; i < 5; ++i) {
      SpanRecord r = span(1, i);
      ASSERT_TRUE(ring.append(r));
      EXPECT_EQ(r.ix, i + 1u);
    }
  }
  SpanRing again(flash);  // the next boot
  ASSERT_TRUE(again.scan());
  EXPECT_EQ(again.count(), 5u);
  EXPECT_EQ(again.maxBoot(), 1u);
  SpanRecord r = span(2, 0);
  ASSERT_TRUE(again.append(r));
  EXPECT_EQ(r.ix, 6u);
  const auto all = contents(again);
  ASSERT_EQ(all.size(), 6u);
  EXPECT_EQ(all.back(), std::make_pair(2u, uint16_t{0}));
  EXPECT_EQ(flash.erases, 1);  // only the first sector, on its first record
}

TEST(DrainRing, WrapsOverTheOldestSectorAndStaysBounded) {
  FakeFlash flash(3);
  SpanRing ring(flash);
  ASSERT_TRUE(ring.scan());
  const uint32_t total = 3 * PER_SECTOR * 3 + 7;  // three times round and some
  for (uint32_t i = 0; i < total; ++i) {
    SpanRecord r = span(1, static_cast<uint16_t>(i));
    ASSERT_TRUE(ring.append(r)) << i;
  }
  // Always at least (sectors - 1) whole sectors, and never more than the ring holds.
  EXPECT_GE(ring.count(), 2 * PER_SECTOR);
  EXPECT_LE(ring.count(), 3 * PER_SECTOR);
  const auto all = contents(ring);
  EXPECT_EQ(all.size(), ring.count());
  // Oldest first, consecutive, ending with the newest.
  for (size_t i = 1; i < all.size(); ++i) EXPECT_EQ(all[i].second, static_cast<uint16_t>(all[i - 1].second + 1));
  EXPECT_EQ(all.back().second, static_cast<uint16_t>(total - 1));
  // The count and the order survive a reboot.
  SpanRing again(flash);
  ASSERT_TRUE(again.scan());
  EXPECT_EQ(again.count(), ring.count());
  EXPECT_EQ(contents(again), all);
}

TEST(DrainRing, SentMarksPersistAndUnsentComeOldestFirst) {
  FakeFlash flash(4);
  SpanRing ring(flash);
  ASSERT_TRUE(ring.scan());
  for (uint16_t i = 0; i < 4; ++i) {
    SpanRecord r = span(3, i);
    ASSERT_TRUE(ring.append(r));
  }
  SpanRecord r;
  uint32_t slot = 0;
  ASSERT_TRUE(ring.oldestUnsent(r, slot));
  EXPECT_EQ(r.seq, 0u);
  // Not marked: still the oldest unsent.
  ASSERT_TRUE(ring.oldestUnsent(r, slot));
  EXPECT_EQ(r.seq, 0u);
  ASSERT_TRUE(ring.markSent(slot, r.ix));
  ASSERT_TRUE(ring.oldestUnsent(r, slot));
  EXPECT_EQ(r.seq, 1u);
  ASSERT_TRUE(ring.markSent(slot, r.ix));
  // A wrong ix (the slot was reused) marks nothing.
  EXPECT_FALSE(ring.markSent(slot, r.ix + 100));

  SpanRing again(flash);
  ASSERT_TRUE(again.scan());
  ASSERT_TRUE(again.oldestUnsent(r, slot));
  EXPECT_EQ(r.seq, 2u);
  ASSERT_TRUE(again.markSent(slot, r.ix));
  ASSERT_TRUE(again.oldestUnsent(r, slot));
  EXPECT_EQ(r.seq, 3u);
  ASSERT_TRUE(again.markSent(slot, r.ix));
  EXPECT_FALSE(again.oldestUnsent(r, slot));
  // A new span after all were sent is found.
  SpanRecord n = span(4, 0);
  ASSERT_TRUE(again.append(n));
  ASSERT_TRUE(again.oldestUnsent(r, slot));
  EXPECT_EQ(r.boot, 4u);
  EXPECT_TRUE(valid(r));
}

TEST(DrainRing, UnsentSpansOverwrittenByTheWrapAreSkipped) {
  FakeFlash flash(2);
  SpanRing ring(flash);
  ASSERT_TRUE(ring.scan());
  SpanRecord r;
  uint32_t slot = 0;
  SpanRecord first = span(1, 0);
  ASSERT_TRUE(ring.append(first));
  ASSERT_TRUE(ring.oldestUnsent(r, slot));  // the hint points at the first sector
  for (uint32_t i = 1; i < 2 * PER_SECTOR + 3; ++i) {
    SpanRecord s = span(1, static_cast<uint16_t>(i));
    ASSERT_TRUE(ring.append(s));
  }
  ASSERT_TRUE(ring.oldestUnsent(r, slot));
  EXPECT_GT(r.seq, 0u);  // seq 0 is gone with its sector
  EXPECT_EQ(contents(ring).front().second, r.seq);
}

TEST(DrainRing, AWriteCutShortIsSkippedAndTheRingGoesOn) {
  FakeFlash flash(3);
  SpanRing ring(flash);
  ASSERT_TRUE(ring.scan());
  for (uint16_t i = 0; i < 3; ++i) {
    SpanRecord r = span(1, i);
    ASSERT_TRUE(ring.append(r));
  }
  flash.failAfter = 1;
  SpanRecord cut = span(1, 3);
  EXPECT_FALSE(ring.append(cut));  // power lost mid-write

  SpanRing again(flash);  // the boot after
  ASSERT_TRUE(again.scan());
  EXPECT_EQ(again.count(), 3u);
  SpanRecord r = span(2, 0);
  ASSERT_TRUE(again.append(r));
  const auto all = contents(again);
  ASSERT_EQ(all.size(), 4u);
  EXPECT_EQ(all[2], std::make_pair(1u, uint16_t{2}));
  EXPECT_EQ(all[3], std::make_pair(2u, uint16_t{0}));
}

TEST(DrainRing, GarbageInTheRegionIsIgnoredAndErasedBeforeUse) {
  FakeFlash flash(3);
  std::fill(flash.bytes.begin(), flash.bytes.end(), 0x5A);  // whatever the partition held before
  SpanRing ring(flash);
  ASSERT_TRUE(ring.scan());
  EXPECT_EQ(ring.count(), 0u);
  SpanRecord r = span(9, 0);
  ASSERT_TRUE(ring.append(r));
  SpanRing again(flash);
  ASSERT_TRUE(again.scan());
  EXPECT_EQ(again.count(), 1u);
  EXPECT_EQ(again.maxBoot(), 9u);
}

TEST(DrainRing, ClearEmptiesTheRegionAndTheIndexGoesOn) {
  FakeFlash flash(2);
  SpanRing ring(flash);
  ASSERT_TRUE(ring.scan());
  SpanRecord r = span(1, 0);
  ASSERT_TRUE(ring.append(r));
  ASSERT_TRUE(ring.clear());
  EXPECT_EQ(ring.count(), 0u);
  SpanRecord n = span(1, 1);
  ASSERT_TRUE(ring.append(n));
  EXPECT_EQ(n.ix, 2u);
}

TEST(DrainRing, TooSmallARegionIsRefused) {
  FakeFlash flash(1);
  SpanRing ring(flash);
  EXPECT_FALSE(ring.scan());
  SpanRecord r = span(1, 0);
  EXPECT_FALSE(ring.append(r));
}

// ---- the power report --------------------------------------------------------------------------------

TEST(DrainReport, MapsASpanOntoThePowerKeys) {
  SpanHead h;
  h.boot = 318;
  h.seq = 41;
  h.rst = 1;
  h.flags = F_DEEP;
  h.mv0 = 3961;
  h.pct0 = 73;
  h.deep = 7200000;
  Counters c{};
  c.ms[T_AWAKE] = 300000;
  c.ms[T_HI] = 21500;
  c.ms[T_PANEL] = 18400;
  c.ms[T_LIGHT] = 300000;
  c.lightPctMs = 40ull * 300000;
  c.ms[T_READER] = 300000;
  c.ms[T_RADIO] = 300000;
  c.ms[T_BLE] = 300000;
  c.ms[T_LINKED] = 300000;
  c.refreshes = 12;
  c.touches = 14;
  SpanEnd e;
  e.mv = 3952;
  e.pct = 72;
  e.t = 1796745600;
  e.itvl = 24;  // 30 ms
  const SpanRecord r = makeRecord(h, c, e);
  const agentlink::PowerReport p = toReport(r, false);
  EXPECT_EQ(p.mv, 3952u);
  EXPECT_EQ(p.mvf, 3952u);
  EXPECT_EQ(p.vin, 0u);
  EXPECT_FALSE(p.chg);
  EXPECT_FALSE(p.usb);
  EXPECT_EQ(p.pct, 72u);
  EXPECT_EQ(p.on, 300000u);  // awake: an e-ink screen is "in use" the whole time the reader runs
  EXPECT_EQ(p.dim, 0u);
  EXPECT_EQ(p.off, 0u);
  EXPECT_EQ(p.deep, 7200000u);
  EXPECT_EQ(p.lk, 300000u);
  EXPECT_EQ(p.ble, 300000u);
  EXPECT_EQ(p.itvl, 30000u);
  EXPECT_EQ(p.seq, 41u);
  EXPECT_EQ(p.nd, 1u);
  EXPECT_EQ(p.hi, 21500u);
  EXPECT_EQ(p.pnl, 18400u);
  EXPECT_EQ(p.lt, 300000u);
  EXPECT_EQ(p.ltp, 40u);
  EXPECT_EQ(p.drf, 12u);
  EXPECT_EQ(p.tch, 14u);
  EXPECT_EQ(p.rd, 300000u);
  EXPECT_EQ(p.ag, 0u);
  EXPECT_EQ(p.radio, 300000u);
  EXPECT_EQ(p.t, 1796745600u);
  EXPECT_EQ(p.boot, 318u);
  EXPECT_EQ(p.rst, 1u);
  EXPECT_FALSE(p.bf);
  EXPECT_EQ(p.mv0, 3961u);
  EXPECT_EQ(p.pct0, 73u);

  SpanHead unknown;
  unknown.flags = F_CHG | F_USB;
  const agentlink::PowerReport q = toReport(makeRecord(unknown, Counters{}, SpanEnd{}), true);
  EXPECT_TRUE(q.chg);
  EXPECT_TRUE(q.usb);
  EXPECT_TRUE(q.bf);
  EXPECT_EQ(q.pct, 0u);  // unknown percent: 0, with mv 0 saying there was no reading
  EXPECT_EQ(q.pct0, 0u);
  EXPECT_EQ(q.nd, 0u);
}

// ---- run A', boot 1: spans the ring refused ---------------------------------------------------------

// What the device did before the store: a span whose append failed was logged and forgotten. The
// sender reads only the ring, so seq 5-9 were never sent live and never backfilled, while seq went on;
// the next welcome sent 10 and nothing else.
TEST(DrainStore, ARefusedAppendLostTheSpanForGoodBeforeTheStore) {
  FakeFlash flash(4);
  SpanRing ring(flash);
  ASSERT_TRUE(ring.scan());
  SpanSender sender(ring);
  FakeLink link;
  uint32_t now = 1000;
  for (uint16_t seq = 0; seq <= 10; ++seq) {
    flash.refusing = seq >= 5 && seq <= 9;
    SpanRecord r = span(1, seq);
    const bool stored = ring.append(r);  // the old store(): on false, a LOG_ERR and nothing more
    EXPECT_EQ(stored, !flash.refusing);
    if (stored) sender.stored();
    sender.closed(1, seq, now);
  }
  flash.refusing = false;
  const auto out = drain(sender, link, now);
  std::vector<uint32_t> seqs(out.size());
  std::transform(out.begin(), out.end(), seqs.begin(), [](const auto& t) { return std::get<1>(t); });
  EXPECT_EQ(seqs, (std::vector<uint32_t>{0, 1, 2, 3, 4, 10}));
  SpanRecord left;
  uint32_t slot = 0;
  EXPECT_FALSE(ring.oldestUnsent(left, slot));  // nothing left to backfill: 5-9 are gone
}

// The store keeps what the ring refuses and puts it in, in order, once the ring takes writes again;
// the sender then backfills it.
TEST(DrainStore, KeepsRefusedSpansAndStoresThemInOrder) {
  FakeFlash flash(4);
  SpanRing ring(flash);
  ASSERT_TRUE(ring.scan());
  SpanStore store(ring);
  for (uint16_t seq = 0; seq <= 9; ++seq) {
    flash.refusing = seq >= 5;
    EXPECT_EQ(store.put(span(1, seq)), flash.refusing ? 0 : 1);
  }
  EXPECT_EQ(store.waiting(), 5);
  EXPECT_EQ(store.failures(), 5u);
  flash.refusing = false;
  EXPECT_EQ(store.put(span(1, 10)), 6);  // 5-9 first, then 10
  EXPECT_EQ(store.waiting(), 0);
  EXPECT_EQ(store.dropped(), 0u);
  const auto got = contents(ring);
  ASSERT_EQ(got.size(), 11u);
  for (uint16_t seq = 0; seq <= 10; ++seq) EXPECT_EQ(got[seq], std::make_pair(1u, seq));

  SpanSender sender(ring);
  sender.closed(1, 10, 0);
  FakeLink link;
  uint32_t now = 0;
  const auto out = drain(sender, link, now);
  ASSERT_EQ(out.size(), 11u);
  for (uint32_t seq = 0; seq <= 10; ++seq) EXPECT_EQ(std::get<1>(out[seq]), seq);
}

TEST(DrainStore, FlushRetriesAndAFullQueueDropsItsOldest) {
  FakeFlash flash(4);
  SpanRing ring(flash);
  ASSERT_TRUE(ring.scan());
  SpanStore store(ring);
  flash.refusing = true;
  for (uint16_t seq = 0; seq < SpanStore::MAX + 2; ++seq) store.put(span(2, seq));
  EXPECT_EQ(store.waiting(), SpanStore::MAX);
  EXPECT_EQ(store.dropped(), 2u);
  EXPECT_EQ(store.queue()[0].seq, 2);
  EXPECT_EQ(store.flush(), 0);
  flash.refusing = false;
  EXPECT_EQ(store.flush(), SpanStore::MAX);
  EXPECT_EQ(contents(ring).front(), std::make_pair(2u, uint16_t{2}));
}

TEST(DrainStore, RestoreKeepsOnlyValidRecords) {
  FakeFlash flash(4);
  SpanRing ring(flash);
  ASSERT_TRUE(ring.scan());
  SpanStore store(ring);
  SpanRecord recs[3] = {span(3, 0), span(3, 1), span(3, 2)};
  recs[1].crc ^= 1;  // RTC memory went bad
  store.restore(recs, 3);
  EXPECT_EQ(store.waiting(), 2);
  EXPECT_EQ(store.flush(), 2);
  EXPECT_EQ(contents(ring), (std::vector<std::pair<uint32_t, uint16_t>>{{3, 0}, {3, 2}}));
}

// ---- the sender --------------------------------------------------------------------------------------

TEST(DrainSender, BackfillsOldestFirstAndSendsTheLiveSpanLive) {
  FakeFlash flash(4);
  SpanRing ring(flash);
  ASSERT_TRUE(ring.scan());
  for (uint16_t seq = 0; seq < 3; ++seq) {
    SpanRecord r = span(4, seq);
    ASSERT_TRUE(ring.append(r));
  }
  SpanSender sender(ring);
  uint32_t now = 5000;
  sender.closed(4, 2, now);
  FakeLink link;
  const auto out = drain(sender, link, now);
  ASSERT_EQ(out.size(), 3u);
  EXPECT_EQ(out[0], std::make_tuple(4u, 0u, true));
  EXPECT_EQ(out[1], std::make_tuple(4u, 1u, true));
  EXPECT_EQ(out[2], std::make_tuple(4u, 2u, false));
}

TEST(DrainSender, ALateLiveSpanGoesAsBackfill) {
  FakeFlash flash(4);
  SpanRing ring(flash);
  ASSERT_TRUE(ring.scan());
  SpanRecord r = span(4, 0);
  ASSERT_TRUE(ring.append(r));
  SpanSender sender(ring);
  sender.closed(4, 0, 0);
  FakeLink link;
  uint32_t now = SpanSender::LIVE_MS;
  const auto out = drain(sender, link, now);
  ASSERT_EQ(out.size(), 1u);
  EXPECT_TRUE(std::get<2>(out[0]));
}

TEST(DrainSender, NoAnswerOrRefusalLeavesTheSpanUnsentAndTriesAgain) {
  FakeFlash flash(4);
  SpanRing ring(flash);
  ASSERT_TRUE(ring.scan());
  SpanRecord r = span(5, 0);
  ASSERT_TRUE(ring.append(r));
  SpanSender sender(ring);
  FakeLink link;
  uint32_t now = 0;
  sender.tick(&link, false, 250, now);
  ASSERT_EQ(link.sent.size(), 1u);
  sender.tick(&link, false, 250, now += SpanSender::ACK_TIMEOUT_MS);  // no answer: given up
  EXPECT_FALSE(sender.inFlight());
  sender.tick(&link, false, 250, now += 1000);
  EXPECT_EQ(link.sent.size(), 1u);  // waits RETRY_MS
  sender.tick(&link, false, 250, now += SpanSender::RETRY_MS);
  ASSERT_EQ(link.sent.size(), 2u);
  link.answer(agentlink::PowerAck::Refused);
  sender.tick(&link, false, 250, now += 10);
  SpanRecord left;
  uint32_t slot = 0;
  EXPECT_TRUE(ring.oldestUnsent(left, slot));
  sender.tick(&link, false, 250, now += SpanSender::RETRY_MS);
  ASSERT_EQ(link.sent.size(), 3u);
  link.answer(agentlink::PowerAck::Ok);
  sender.tick(&link, false, 250, now += 10);
  EXPECT_FALSE(ring.oldestUnsent(left, slot));
}

TEST(DrainSender, ALinkLostMidSendBackfillsAtTheNextWelcome) {
  FakeFlash flash(4);
  SpanRing ring(flash);
  ASSERT_TRUE(ring.scan());
  SpanRecord r = span(6, 0);
  ASSERT_TRUE(ring.append(r));
  SpanSender sender(ring);
  sender.closed(6, 0, 0);
  FakeLink link;
  uint32_t now = 0;
  sender.tick(&link, false, 250, now);
  ASSERT_EQ(link.sent.size(), 1u);
  link.up = false;
  sender.tick(&link, false, 250, now += 100);
  link.up = true;
  now += SpanSender::LIVE_MS;
  const auto out = drain(sender, link, now);
  ASSERT_EQ(out.size(), 1u);
  EXPECT_EQ(out[0], std::make_tuple(6u, 0u, true));
}

TEST(DrainSender, AnOldDaemonGetsTheLiveSpanOnceItIsStored) {
  FakeFlash flash(4);
  SpanRing ring(flash);
  ASSERT_TRUE(ring.scan());
  SpanSender sender(ring);
  FakeLink link;
  link.minor = agentlink::POWER_MINOR;
  link.answering = false;
  uint32_t now = 0;
  SpanRecord old = span(7, 0);
  ASSERT_TRUE(ring.append(old));
  sender.closed(7, 1, now);  // closed, but the ring refused it so far
  sender.tick(&link, false, 250, now += 10);
  EXPECT_TRUE(link.sent.empty());  // the newest stored span is 7.0, not the live one
  SpanRecord live = span(7, 1);
  ASSERT_TRUE(ring.append(live));
  sender.stored();
  sender.tick(&link, false, 250, now += 10);
  ASSERT_EQ(link.sent.size(), 1u);
  EXPECT_EQ(link.sent[0].seq, 1u);
  EXPECT_FALSE(link.sent[0].bf);
  sender.tick(&link, false, 250, now += 10);
  EXPECT_EQ(link.sent.size(), 1u);
}

// ---- the span clock ----------------------------------------------------------------------------------

TEST(DrainClock, RunsOnTheMsClockAndEachWelcomeSetsItAgain) {
  SpanClock c;
  EXPECT_FALSE(c.valid());
  EXPECT_EQ(c.unixAt(5000), 0u);
  c.sync(0, 5000);  // no time in the welcome
  EXPECT_FALSE(c.valid());
  c.sync(1796745600, 5000);
  EXPECT_EQ(c.unixAt(5000), 1796745600u);
  EXPECT_EQ(c.unixAt(65000), 1796745660u);
  c.sync(1796745700, 70000);  // the next welcome: 40 s on, not 5
  EXPECT_EQ(c.unixAt(70000), 1796745700u);
}

TEST(DrainClock, ResumesAcrossAGapFromWhereItWas) {
  SpanClock before;
  before.sync(1796745600, 10000);
  const uint64_t kept = before.at(70000);  // at the sleep
  SpanClock after;
  after.resume(kept, 3600000, 300);  // an hour asleep by the RTC timer, 300 ms into the boot
  EXPECT_EQ(after.unixAt(300), 1796745600u + 60 + 3600);
  EXPECT_EQ(after.unixAt(10300), 1796745600u + 60 + 3600 + 10);
  SpanClock none;
  none.resume(0, 1000, 0);
  EXPECT_FALSE(none.valid());
}

// ---- the span over a deep sleep ----------------------------------------------------------------------

TEST(DrainSpan, AWakeOnExternalPowerLeavesTheEndUnknown) {
  const SpanEnd own = wakeEnd(3900, 70, false);
  EXPECT_EQ(own.mv, 3900);
  EXPECT_EQ(own.pct, 70);
  const SpanEnd ext = wakeEnd(4100, 75, true);  // the charger already lifts the reading
  EXPECT_EQ(ext.mv, 0);
  EXPECT_EQ(ext.pct, PCT_UNKNOWN);
}

TEST(DrainRing, NewestIsTheLastAppend) {
  FakeFlash flash(4);
  SpanRing ring(flash);
  ASSERT_TRUE(ring.scan());
  SpanRecord r;
  uint32_t slot = 0;
  EXPECT_FALSE(ring.newest(r, slot));
  SpanRecord a = span(8, 0), b = span(8, 1);
  ASSERT_TRUE(ring.append(a));
  ASSERT_TRUE(ring.append(b));
  ASSERT_TRUE(ring.newest(r, slot));
  EXPECT_EQ(r.seq, 1);
}

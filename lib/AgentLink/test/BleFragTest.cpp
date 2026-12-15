// BLE fragmentation (protocol/transport/ble.md), the message ring, the transport choice and the link
// over a message port.
#include <AgentLink/BleFrag.h>
#include <AgentLink/Cbor.h>
#include <AgentLink/Link.h>
#include <AgentLink/Transport.h>
#include <gtest/gtest.h>

#include <cstring>
#include <deque>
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

using Bytes = std::vector<uint8_t>;

Bytes unhex(const char* hex) {
  Bytes out;
  for (size_t i = 0; hex[i] && hex[i + 1]; i += 2) {
    out.push_back(static_cast<uint8_t>(std::stoi(std::string(hex + i, 2), nullptr, 16)));
  }
  return out;
}

Bytes vecBytes(const char* path) {
  for (const auto& v : VECTORS) {
    if (strcmp(v.path, path) == 0) return unhex(v.hex);
  }
  ADD_FAILURE() << "no vector " << path;
  return {};
}

std::vector<Bytes> fragment(const Bytes& msg, const size_t maxFrag) {
  std::vector<Bytes> out;
  Fragmenter f(msg.data(), msg.size(), maxFrag);
  uint8_t buf[FRAG_MAX + 1];
  for (size_t n; (n = f.next(buf, sizeof(buf))) != 0;) out.emplace_back(buf, buf + n);
  EXPECT_TRUE(f.finished());
  return out;
}

struct Assembler {
  uint8_t buf[MAX_PAYLOAD];
  FragAssembler a{buf, sizeof(buf)};
  std::vector<Bytes> got;
  void feed(const Bytes& frag) {
    if (a.feed(frag.data(), frag.size()) == FragAssembler::Result::Complete) {
      got.emplace_back(a.message(), a.message() + a.length());
    }
  }
};

Bytes bytesOf(size_t n) {
  Bytes b(n);
  for (size_t i = 0; i < n; ++i) b[i] = static_cast<uint8_t>(i * 7 + 3);
  return b;
}

}  // namespace

// ---- fragments ----------------------------------------------------------------------------------

// ble.md's worked example: hello_sim (79 bytes) in 20-byte fragments.
TEST(BleFrag, HelloSimMatchesTheTransportDoc) {
  const Bytes hello = vecBytes("base/hello_sim");
  ASSERT_EQ(hello.size(), 79u);
  const auto frags = fragment(hello, FRAG_DEFAULT);
  ASSERT_EQ(frags.size(), 5u);
  const uint8_t headers[] = {0x80, 0x01, 0x02, 0x03, 0x44};
  for (size_t i = 0; i < frags.size(); ++i) {
    EXPECT_EQ(frags[i][0], headers[i]) << "fragment " << i;
    EXPECT_EQ(frags[i].size(), i < 4 ? 20u : 4u);
  }
  EXPECT_EQ(Bytes(frags[0].begin() + 1, frags[0].end()), unhex("a30001010103a30082000101a40003016373"
                                                               "69"));
  EXPECT_EQ(Bytes(frags[4].begin() + 1, frags[4].end()), unhex("020506"));
  Assembler a;
  for (const auto& f : frags) a.feed(f);
  ASSERT_EQ(a.got.size(), 1u);
  EXPECT_EQ(a.got[0], hello);
}

TEST(BleFrag, OneFragmentMessageHasBothFlags) {
  const auto frags = fragment(unhex("a0"), FRAG_DEFAULT);
  ASSERT_EQ(frags.size(), 1u);
  EXPECT_EQ(frags[0], unhex("c0a0"));
}

TEST(BleFrag, RoundTripsEverySizeAndFragmentLength) {
  for (const size_t maxFrag : {size_t{2}, size_t{3}, FRAG_DEFAULT, size_t{185}, FRAG_MAX}) {
    for (const size_t len : {size_t{1}, size_t{2}, maxFrag - 1, maxFrag, maxFrag + 1, size_t{1000}, MAX_PAYLOAD}) {
      const Bytes msg = bytesOf(len);
      Assembler a;
      for (const auto& f : fragment(msg, maxFrag)) {
        ASSERT_LE(f.size(), maxFrag);
        a.feed(f);
      }
      ASSERT_EQ(a.got.size(), 1u) << "len " << len << " frag " << maxFrag;
      EXPECT_EQ(a.got[0], msg);
      EXPECT_EQ(a.a.drops(), 0u);
    }
  }
}

TEST(BleFrag, SeqWrapsAfterSixtyFour) {
  // 4096 bytes in 2-byte fragments: 4096 fragments, seq wrapping 64 times.
  const Bytes msg = bytesOf(MAX_PAYLOAD);
  const auto frags = fragment(msg, 2);
  ASSERT_EQ(frags.size(), MAX_PAYLOAD);
  EXPECT_EQ(frags[64][0], 0x00);
  EXPECT_EQ(frags[65][0], 0x01);
  EXPECT_EQ(frags.back()[0], FRAG_LAST | ((MAX_PAYLOAD - 1) & FRAG_SEQ));
  Assembler a;
  for (const auto& f : frags) a.feed(f);
  ASSERT_EQ(a.got.size(), 1u);
  EXPECT_EQ(a.got[0], msg);
}

// Rule 1: a FIRST drops the partial message and starts a new one.
TEST(BleFrag, FirstDropsThePartialMessage) {
  const auto one = fragment(bytesOf(50), FRAG_DEFAULT);
  const Bytes two = unhex("a10102");
  Assembler a;
  a.feed(one[0]);
  a.feed(one[1]);
  for (const auto& f : fragment(two, FRAG_DEFAULT)) a.feed(f);
  ASSERT_EQ(a.got.size(), 1u);
  EXPECT_EQ(a.got[0], two);
  EXPECT_EQ(a.a.drops(), 1u);
}

// Rule 2: no FIRST before it, or a seq gap: the fragment and the partial message go.
TEST(BleFrag, ContinuationsWithoutAFirstAreIgnoredAndCountedOnce) {
  const auto frags = fragment(bytesOf(70), FRAG_DEFAULT);
  ASSERT_EQ(frags.size(), 4u);
  Assembler a;
  for (size_t i = 1; i < frags.size(); ++i) a.feed(frags[i]);
  EXPECT_TRUE(a.got.empty());
  EXPECT_EQ(a.a.drops(), 1u);
  // The next whole message goes through.
  for (const auto& f : frags) a.feed(f);
  ASSERT_EQ(a.got.size(), 1u);
  EXPECT_EQ(a.a.drops(), 1u);
}

TEST(BleFrag, SeqGapDropsTheMessage) {
  const Bytes msg = bytesOf(70);
  const auto frags = fragment(msg, FRAG_DEFAULT);
  Assembler a;
  a.feed(frags[0]);
  a.feed(frags[2]);  // frags[1] lost
  a.feed(frags[3]);
  EXPECT_TRUE(a.got.empty());
  EXPECT_EQ(a.a.drops(), 1u);
  for (const auto& f : frags) a.feed(f);
  ASSERT_EQ(a.got.size(), 1u);
  EXPECT_EQ(a.got[0], msg);
}

// Rule 3: a message past 4096 bytes is dropped.
TEST(BleFrag, OverlongMessageIsDropped) {
  const Bytes big = bytesOf(MAX_PAYLOAD + 1);
  Assembler a;
  for (const auto& f : fragment(big, FRAG_MAX)) a.feed(f);
  EXPECT_TRUE(a.got.empty());
  EXPECT_EQ(a.a.drops(), 1u);
  const Bytes ok = bytesOf(10);
  for (const auto& f : fragment(ok, FRAG_MAX)) a.feed(f);
  ASSERT_EQ(a.got.size(), 1u);
  EXPECT_EQ(a.got[0], ok);
}

TEST(BleFrag, EmptyWritesAndEmptyMessagesAreIgnored) {
  Assembler a;
  EXPECT_EQ(a.a.feed(nullptr, 0), FragAssembler::Result::Ignored);
  const Bytes headerOnly = unhex("c0");
  a.feed(headerOnly);
  EXPECT_TRUE(a.got.empty());
}

// ---- message ring -------------------------------------------------------------------------------

TEST(MsgRing, KeepsOrderAcrossTheWrap) {
  uint8_t storage[64];
  MsgRing r(storage, sizeof(storage));
  uint8_t out[64];
  std::deque<Bytes> want;
  for (int round = 0; round < 50; ++round) {
    const Bytes m = bytesOf(static_cast<size_t>(1 + round % 23));
    while (!r.push(m.data(), m.size())) {
      const size_t n = r.pop(out, sizeof(out));
      ASSERT_EQ(Bytes(out, out + n), want.front());
      want.pop_front();
    }
    want.push_back(m);
  }
  while (!want.empty()) {
    const size_t n = r.pop(out, sizeof(out));
    ASSERT_EQ(Bytes(out, out + n), want.front());
    want.pop_front();
  }
  EXPECT_TRUE(r.empty());
  EXPECT_EQ(r.pop(out, sizeof(out)), 0u);
}

TEST(MsgRing, RefusesWhatDoesNotFit) {
  uint8_t storage[16];
  MsgRing r(storage, sizeof(storage));
  const Bytes m = bytesOf(14);
  EXPECT_TRUE(r.push(m.data(), m.size()));
  EXPECT_FALSE(r.push(m.data(), 1));  // full
  EXPECT_FALSE(r.push(m.data(), 0));
  uint8_t small[4];
  EXPECT_EQ(r.pop(small, sizeof(small)), 0u);  // too long for the caller: dropped
  EXPECT_TRUE(r.empty());
}

// ---- transport choice ---------------------------------------------------------------------------

TEST(Transport, UsbWinsThenBleWhenAllowed) {
  TransportInputs in;
  in.bleCompiled = true;
  in.heapFits = true;
  EXPECT_EQ(pickTransport(in), Transport::Ble);
  in.usbHost = true;
  EXPECT_EQ(pickTransport(in), Transport::Usb);
  in.mode = TransportMode::Ble;
  EXPECT_EQ(pickTransport(in), Transport::Ble);  // forced with the cable in
  in.mode = TransportMode::Usb;
  in.usbHost = false;
  EXPECT_EQ(pickTransport(in), Transport::None);
  in.mode = TransportMode::Auto;
  in.stopped = true;  // USB Drive
  EXPECT_EQ(pickTransport(in), Transport::None);
}

TEST(Transport, BleYieldsToTheRadioOwnersAndTheHeap) {
  TransportInputs in;
  in.bleCompiled = true;
  in.heapFits = true;
  for (bool TransportInputs::* flag :
       {&TransportInputs::wifiOn, &TransportInputs::pageTurner, &TransportInputs::sleeping}) {
    TransportInputs t = in;
    t.*flag = true;
    EXPECT_EQ(pickTransport(t), Transport::None);
    t.mode = TransportMode::Ble;
    EXPECT_EQ(pickTransport(t), Transport::None);
  }
  in.heapFits = false;
  EXPECT_EQ(pickTransport(in), Transport::None);
  in.bleUp = true;  // already up: the heap it took is not asked again
  EXPECT_EQ(pickTransport(in), Transport::Ble);
  in.bleCompiled = false;
  EXPECT_EQ(pickTransport(in), Transport::None);
}

TEST(Transport, BluetoothOffMeansNoBleEvenForced) {
  TransportInputs in;
  in.bleCompiled = true;
  in.heapFits = true;
  in.bluetoothOff = true;
  EXPECT_FALSE(bleAllowed(in));
  EXPECT_EQ(pickTransport(in), Transport::None);
  in.bleUp = true;  // a stack still up from before the switch goes down too
  EXPECT_FALSE(bleAllowed(in));
  EXPECT_EQ(pickTransport(in), Transport::None);
  in.mode = TransportMode::Ble;  // forced BLE does not override the switch
  EXPECT_EQ(pickTransport(in), Transport::None);
  in.mode = TransportMode::Auto;
  in.usbHost = true;  // USB still works
  EXPECT_EQ(pickTransport(in), Transport::Usb);
  in.usbSilent = true;  // and a silent host keeps it: BLE cannot take over
  EXPECT_EQ(pickTransport(in), Transport::Usb);
  in.bluetoothOff = false;
  EXPECT_EQ(pickTransport(in), Transport::Ble);
}

TEST(Transport, SilentUsbGivesWayToBleOnlyWhenBleCanRun) {
  TransportInputs in;
  in.bleCompiled = true;
  in.heapFits = true;
  in.usbHost = true;
  in.usbSilent = true;
  EXPECT_EQ(pickTransport(in), Transport::Ble);
  in.wifiOn = true;  // no BLE: the silent USB host is still better than nothing
  EXPECT_EQ(pickTransport(in), Transport::Usb);
  in.wifiOn = false;
  in.mode = TransportMode::Usb;  // forced: no fallback
  EXPECT_EQ(pickTransport(in), Transport::Usb);
}

TEST(Transport, UsbFallbackAfterNoWelcomeThenRetries) {
  UsbFallback f;
  uint32_t t = 1000;
  // The USB link is made one pass after the host shows up.
  EXPECT_FALSE(f.update(t, true, true, false, false, false));
  EXPECT_FALSE(f.update(t, true, true, true, false, false));
  EXPECT_FALSE(f.update(t + USB_WELCOME_MS - 1, true, true, true, false, false));
  EXPECT_TRUE(f.update(t + USB_WELCOME_MS, true, true, true, false, false));
  t += USB_WELCOME_MS;
  // On BLE: a connected central keeps it there however long.
  EXPECT_TRUE(f.update(t + 1, true, true, false, false, true));
  EXPECT_TRUE(f.update(t + 10 * USB_RETRY_MS, true, true, false, false, true));
  t += 10 * USB_RETRY_MS;
  EXPECT_TRUE(f.update(t + USB_RETRY_MS - 1, true, true, false, false, false));
  // No central for USB_RETRY_MS: USB gets another try, and keeps it once welcomed.
  EXPECT_FALSE(f.update(t + USB_RETRY_MS, true, true, false, false, false));
  t += USB_RETRY_MS;
  EXPECT_FALSE(f.update(t + 1, true, true, true, false, false));
  EXPECT_FALSE(f.update(t + 2, true, true, true, true, false));
  EXPECT_FALSE(f.update(t + 10 * USB_WELCOME_MS, true, true, true, true, false));
  // The daemon goes away on USB: the 15 s start over from there.
  t += 10 * USB_WELCOME_MS;
  EXPECT_FALSE(f.update(t + 1, true, true, true, false, false));
  EXPECT_TRUE(f.update(t + 1 + USB_WELCOME_MS, true, true, true, false, false));
  // Unplugged, or a forced mode: no fallback.
  EXPECT_FALSE(f.update(t + 2 + USB_WELCOME_MS, true, false, false, false, false));
  EXPECT_FALSE(f.silentNow());
  EXPECT_FALSE(f.update(t, false, true, true, false, false));
  EXPECT_FALSE(f.update(t + 5 * USB_WELCOME_MS, false, true, true, false, false));
}

TEST(Transport, UsbFallbackEndsWhenUsbAnswersAnyway) {
  UsbFallback f;
  f.update(0, true, true, true, false, false);
  ASSERT_TRUE(f.update(USB_WELCOME_MS, true, true, true, false, false));
  // BLE could not run, so the link stayed on USB, and a daemon answered there.
  EXPECT_FALSE(f.update(USB_WELCOME_MS + 1, true, true, true, true, false));
}

TEST(Transport, UnansweredCentralDroppedWithBackoff) {
  UnansweredCentral u;
  uint32_t t = 1000;
  EXPECT_FALSE(u.update(t, true, false));
  EXPECT_FALSE(u.update(t + BLE_UNANSWERED_MS - 1, true, false));
  EXPECT_TRUE(u.update(t + BLE_UNANSWERED_MS, true, false));
  t += BLE_UNANSWERED_MS;
  // Disconnected, then the same silent central again: twice as long each time, up to the cap.
  EXPECT_FALSE(u.update(t + 1, false, false));
  t += 2;
  uint32_t want = 2 * BLE_UNANSWERED_MS;
  for (int i = 0; i<6; ++i, want = want * 2> BLE_UNANSWERED_MAX_MS ? BLE_UNANSWERED_MAX_MS : want * 2) {
    EXPECT_FALSE(u.update(t, true, false));
    EXPECT_FALSE(u.update(t + want - 1, true, false));
    EXPECT_TRUE(u.update(t + want, true, false));
    t += want + 1;
  }
  // A welcome resets the wait to the first timeout.
  EXPECT_FALSE(u.update(t, true, true));
  EXPECT_FALSE(u.update(t + 1, true, false));
  EXPECT_TRUE(u.update(t + 1 + BLE_UNANSWERED_MS, true, false));
}

TEST(Transport, UnansweredCentralKeptWhileWelcomed) {
  UnansweredCentral u;
  EXPECT_FALSE(u.update(0, true, false));
  // A welcome, or no central (or a pairing), starts over.
  EXPECT_FALSE(u.update(BLE_UNANSWERED_MS - 1, true, true));
  EXPECT_FALSE(u.update(BLE_UNANSWERED_MS, true, false));
  EXPECT_FALSE(u.update(2 * BLE_UNANSWERED_MS - 1, true, false));
  EXPECT_FALSE(u.update(2 * BLE_UNANSWERED_MS, false, false));
  EXPECT_FALSE(u.update(3 * BLE_UNANSWERED_MS, true, false));
  EXPECT_FALSE(u.update(10 * BLE_UNANSWERED_MS, true, true));
}

// ---- the link over a message port ---------------------------------------------------------------

namespace {
class MsgPort : public LinkPort {
 public:
  std::deque<Bytes> rx;
  std::vector<Bytes> tx;
  bool lost = false;
  size_t read(uint8_t* buf, size_t cap) override {
    if (rx.empty()) return 0;
    const Bytes m = rx.front();
    rx.pop_front();
    if (m.size() > cap) return 0;
    memcpy(buf, m.data(), m.size());
    return m.size();
  }
  void write(const uint8_t* data, size_t len) override { tx.emplace_back(data, data + len); }
  bool messageFramed() const override { return true; }
  bool takeLoss() override {
    const bool l = lost;
    lost = false;
    return l;
  }
};

uint64_t typeOf(const Bytes& env) {
  CborReader r(env.data(), env.size());
  size_t n = 0;
  EXPECT_TRUE(r.readMap(n));
  uint64_t k = 1, t = 0;
  EXPECT_TRUE(r.readUint(k));
  EXPECT_EQ(k, 0u);
  EXPECT_TRUE(r.readUint(t));
  return t;
}
}  // namespace

TEST(Link, MessagePortCarriesBareEnvelopes) {
  MsgPort port;
  LinkConfig cfg;
  Link link(port, cfg);
  uint32_t now = 1000;
  link.tick(now);
  ASSERT_EQ(port.tx.size(), 1u);
  // No COBS delimiters: the envelope itself, a CBOR map.
  EXPECT_EQ(port.tx[0][0] & 0xE0, 0xA0);
  EXPECT_EQ(typeOf(port.tx[0]), static_cast<uint64_t>(AL_MT_HELLO));
  port.tx.clear();

  port.rx.push_back(vecBytes("base/welcome"));
  link.tick(now);
  EXPECT_EQ(link.state(), LinkState::Linked);
  port.rx.push_back(vecBytes("base/ping"));
  link.tick(now);
  ASSERT_EQ(port.tx.size(), 1u);
  EXPECT_EQ(typeOf(port.tx[0]), static_cast<uint64_t>(AL_MT_PONG));
  port.tx.clear();

  // A lost message asks for a fresh welcome and snapshot, as a damaged USB frame does.
  port.lost = true;
  now += MIN_RESYNC_GAP_MS;
  link.tick(now);
  EXPECT_EQ(link.badFrames(), 1u);
  now += MIN_RESYNC_GAP_MS;
  port.rx.push_back(vecBytes("base/ping"));
  link.tick(now);
  bool hello = false;
  for (const auto& m : port.tx) hello |= typeOf(m) == static_cast<uint64_t>(AL_MT_HELLO);
  EXPECT_TRUE(hello);
}

// The daemon does not ping a BLE link (ble.md, Liveness), so an idle one is quiet: the reader must not
// say hello again after the USB link's 12 s (the "re-handshake 12 s after a bonded reconnect" seen on
// hardware). It pings instead, and only unanswered pings end the link.
TEST(Link, MessagePortPingsWhenIdleInsteadOfRehelloing) {
  MsgPort port;
  LinkConfig cfg;
  Link link(port, cfg);
  uint32_t now = 1000;
  link.tick(now);
  port.rx.push_back(vecBytes("base/welcome"));
  link.tick(now);
  ASSERT_EQ(link.state(), LinkState::Linked);
  port.tx.clear();

  now += SILENCE_REHELLO_MS;
  link.tick(now);
  EXPECT_EQ(link.state(), LinkState::Linked);
  EXPECT_TRUE(port.tx.empty());

  now = 1000 + IDLE_PING_MS - 1;
  link.tick(now);
  EXPECT_TRUE(port.tx.empty());
  now += 1;
  link.tick(now);
  ASSERT_EQ(port.tx.size(), 1u);
  EXPECT_EQ(typeOf(port.tx[0]), static_cast<uint64_t>(AL_MT_PING));
  link.tick(now + 1);
  EXPECT_EQ(port.tx.size(), 1u);  // one ping per interval
  port.tx.clear();

  // Any frame answers it: the quiet interval starts again.
  port.rx.push_back(vecBytes("base/pong"));
  link.tick(now);
  const uint32_t answered = now;
  now = answered + IDLE_PING_MS - 1;
  link.tick(now);
  EXPECT_TRUE(port.tx.empty());

  // Unanswered: a second ping, then hello one interval later.
  now = answered + IDLE_PING_MS;
  link.tick(now);
  now = answered + 2 * IDLE_PING_MS;
  link.tick(now);
  ASSERT_EQ(port.tx.size(), 2u);
  EXPECT_EQ(typeOf(port.tx[1]), static_cast<uint64_t>(AL_MT_PING));
  now = answered + 3 * IDLE_PING_MS - 1;
  link.tick(now);
  EXPECT_EQ(link.state(), LinkState::Linked);
  EXPECT_EQ(port.tx.size(), 2u);
  now += 1;
  link.tick(now);
  EXPECT_EQ(link.state(), LinkState::Searching);
  ASSERT_EQ(port.tx.size(), 3u);
  EXPECT_EQ(typeOf(port.tx[2]), static_cast<uint64_t>(AL_MT_HELLO));
}

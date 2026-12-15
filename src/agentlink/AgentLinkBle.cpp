#if defined(CROSSPOINT_AGENTLINK) && defined(CROSSPOINT_AGENTLINK_BLE)
#include "AgentLinkBle.h"

#include <AgentLink/BleFrag.h>
#include <AgentLink/LinkPower.h>
#include <AgentLink/Ota.h>
#include <Arduino.h>
#include <Logging.h>
#include <NimBLEDevice.h>
#include <esp_heap_caps.h>
#include <esp_mac.h>
#include <esp_random.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>

namespace agentlinkble {

namespace {
// Core's agentlink service (protocol/transport/ble.md), the same as the StopWatch's, so the
// daemon's generic BLE transport finds the reader by UUID or by the "AgentLink-" name prefix.
constexpr const char* SVC_UUID = "a9e1f000-7c3b-4d52-9e18-b06a35c4d2f1";
constexpr const char* RX_UUID = "a9e1f001-7c3b-4d52-9e18-b06a35c4d2f1";
constexpr const char* TX_UUID = "a9e1f002-7c3b-4d52-9e18-b06a35c4d2f1";
// 247 + 4 (L2CAP) = 251: one ATT packet per long link-layer packet (the StopWatch's choice).
constexpr uint16_t PREFERRED_MTU = 247;
constexpr uint16_t DATA_LEN_OCTETS = 251;
// Received whole messages wait here for the main loop. With PSRAM the ring holds a firmware
// update's whole window (otaWindow) while a flash erase blocks the loop: BLE_OTA_WINDOW fw_chunk
// envelopes of at most CHUNK_MSG_BYTES each. Without PSRAM it stays at two snapshots' worth, the
// default window.
// 8, not OTA_PENDING_MAX: at 32 (64 KB in flight) a full image over BLE stopped the reader's BLE
// traffic for good after 678 KB, with the link still up (device test, 2026-12-11; cause unknown).
constexpr size_t BLE_OTA_WINDOW = 8;
static_assert(BLE_OTA_WINDOW <= agentlink::OTA_PENDING_MAX, "the daemon clamps win to OTA_PENDING_MAX");
constexpr size_t CHUNK_MSG_BYTES = 2304;  // 2 KB data + CBOR, envelope and the ring's length prefix
constexpr size_t RING_BYTES_BIG = BLE_OTA_WINDOW * CHUNK_MSG_BYTES;
constexpr size_t RING_BYTES = 12288;
// Advertising: every 100-150 ms for 30 s after a start or a disconnect, so a daemon finds the
// reader at once; then every 1-1.5 s (0.625 ms units).
constexpr uint32_t FAST_ADV_MS = 30000;
constexpr uint16_t FAST_ADV_MIN = 160, FAST_ADV_MAX = 240;
constexpr uint16_t SLOW_ADV_MIN = 1600, SLOW_ADV_MAX = 2400;
constexpr uint32_t CANCEL_PAUSE_MS = 30000;
constexpr uint32_t NOTIFY_RETRY_MS = 10;
constexpr uint32_t NOTIFY_TIMEOUT_MS = 1000;
constexpr uint16_t NO_CONN = BLE_HS_CONN_HANDLE_NONE;
// Connection parameters asked of the central (LinkPower.h): interactive 15-30 ms, no latency, a 4 s
// supervision timeout (BlueZ's default is 420 ms, which a busy 2.4 GHz desk drops as 0x208); or, while
// the reader is idle, standby 60-75 ms, latency 4, 5 s. Asked only once the link is encrypted,
// PARAMS_DELAY_MS later: asked at connect, the update ran into a bonded central's encryption start (an
// LL procedure collision) and the link dropped with a MIC failure (0x23d). Not asked when the live
// parameters already meet them (BlueZ remembers them for a bonded peer). Asked once per change of
// profile: a central that refuses standby is not asked again.
using agentlink::ACTIVE;
using agentlink::STANDBY;
constexpr uint32_t PARAMS_DELAY_MS = 1000;
// A firmware update (setBulk): 7.5 ms, the shortest interval, as the StopWatch asks (its FIRMWARE.md
// §9: a central without data length extension moves a few packets per event, so the interval sets
// the rate). The same encryption rule applies: never asked before PARAMS_DELAY_MS after the link is
// encrypted. A central that has not moved to it BULK_GRACE_MS after the ask keeps the 15-30 ms one.
constexpr uint16_t BULK_ITVL = 6;  // 1.25 ms units
constexpr uint32_t BULK_GRACE_MS = 3000;
// A pairing that fails this soon after the passkey was shown had nobody typing it (a central with no
// pairing agent fails in ~100 ms): further pairings are refused for a while, doubling, so one cannot
// pop the passkey screen over a book every few seconds. A person cancelling on the PC takes longer,
// so a cancel and an immediate retry are not refused.
constexpr uint32_t FAST_FAIL_MS = 1000;
constexpr uint32_t QUIET_FIRST_MS = 60000;
constexpr uint32_t QUIET_MAX_MS = 15 * 60000;
// A pairing from a PC the reader holds a bond for is a stray (a connect racing the stale link after a
// reset, an OS pairing on its own): refused at once, the bond kept, so the PC reconnects encrypted. Only
// inside a pair window (openPairWindow, CMD:ALINK PAIR) may it replace the bond with a new passkey.
constexpr uint32_t PAIR_WINDOW_MS = 120000;
// end(): how long to wait for the host task to report the disconnect before tearing NimBLE down.
constexpr uint32_t END_WAIT_MS = 1000;

enum class PairEnd : uint8_t { None, Ok, Failed };
// Why a pairing was refused: NimBLE found the PC's bond (a repeat pairing), or only our key for it.
enum class Refused : uint8_t { Repeat, OurKey };

char devName[16] = {};
bool up = false;
NimBLEServer* server = nullptr;
NimBLECharacteristic* txChr = nullptr;

// Written by the host task, read by the main loop.
std::atomic<uint16_t> conn{NO_CONN};
std::atomic<bool> subscribed{false};
std::atomic<bool> secure{false};
// The connection's ATT MTU from NimBLE's MTU event; 23 until an exchange has happened.
std::atomic<uint16_t> mtuNow{BLE_ATT_MTU_DFLT};
std::atomic<bool> pairActive{false};
std::atomic<uint32_t> passkey{0};
std::atomic<uint32_t> pairSeq{0};
std::atomic<uint32_t> pairStartMs{0};
// Host task: the pairing backoff (see FAST_FAIL_MS). quietFor is read by tick() for the log.
uint32_t quietUntil = 0;
uint32_t quietNext = QUIET_FIRST_MS;
std::atomic<uint32_t> quietFor{0};
std::atomic<uint8_t> pairEnd{static_cast<uint8_t>(PairEnd::None)};
std::atomic<uint32_t> connects{0};
// The connection's parameters as last reported (interval 1.25 ms, timeout 10 ms units); tick() logs
// each change.
std::atomic<uint16_t> paramItvl{0};
std::atomic<uint16_t> paramLatency{0};
std::atomic<uint16_t> paramTimeout{0};
std::atomic<uint32_t> paramSeq{0};
// Set by the host task when the link becomes encrypted; tick() asks for the parameters after it.
std::atomic<bool> paramsDue{false};
std::atomic<uint32_t> secureAtMs{0};
std::atomic<uint32_t> disconnects{0};
std::atomic<int> lastReason{0};
std::atomic<bool> lost{false};
std::atomic<bool> refuse{false};  // pairing cancelled: drop the central that asks again
ble_addr_t lastPeer{};            // the last paired PC (host task writes, test hook reads)
std::atomic<bool> lastPeerValid{false};
// The pair window's end (millis), 0 when closed. Main loop writes, host task reads.
std::atomic<uint32_t> windowUntil{0};
// Pairings refused from a bonded PC (host task counts, tick() logs).
std::atomic<uint32_t> refusals{0};
std::atomic<uint8_t> refusedWhy{0};
// The pairing peer's over-the-air address type and whether it is resolvable private, for the log:
// a bonded PC the reader did not know is how the next spurious pairing would show (MVP.md).
std::atomic<uint8_t> pairAddrType{0};
std::atomic<bool> pairAddrRpa{false};

// Host task only: the message being reassembled.
uint8_t* rasmBuf = nullptr;
agentlink::FragAssembler rasmObj{nullptr, 0};
agentlink::FragAssembler* rasm = nullptr;
uint32_t rasmDrops = 0;

// Shared: whole messages for the main loop.
SemaphoreHandle_t ringLock = nullptr;
uint8_t* ringBuf = nullptr;
size_t ringBytes = 0;
agentlink::MsgRing ringObj{nullptr, 0};
agentlink::MsgRing* ring = nullptr;

// Main loop only.
bool advertising = false;
bool advFast = false;
uint32_t fastUntil = 0;
uint32_t pausedUntil = 0;
uint32_t seenConnects = 0;
uint32_t seenDisconnects = 0;
uint32_t seenParamSeq = 0;
uint32_t seenRefusals = 0;
bool seenReady = false;
bool seenPairActive = false;
uint32_t reconnectCount = 0;
bool everReady = false;
uint16_t seenMtu = BLE_ATT_MTU_DFLT;
// The bulk interval: wanted by the update, and what was last asked of this connection.
enum class Bulk : uint8_t { None, Asked, Refused };
bool bulkWanted = false;
bool standbyWanted = false;  // main loop only, like bulkWanted
bool standbyAsked = false;   // the profile last asked on this connection
Bulk bulkState = Bulk::None;
uint32_t bulkAskedMs = 0;
uint32_t bulkConnects = 0;  // the connection the state is for

void* bigAlloc(const size_t n) {
  // PSRAM where there is some: internal RAM is what the controller needs.
  void* p = heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  return p ? p : heap_caps_malloc(n, MALLOC_CAP_8BIT);
}

bool quiet() { return quietUntil != 0 && static_cast<int32_t>(millis() - quietUntil) < 0; }

bool windowOpen() {
  const uint32_t until = windowUntil.load();
  return until != 0 && static_cast<int32_t>(millis() - until) < 0;
}

// Whether the store holds a key for the peer on h (ours or its own): a bonded PC. NimBLE's repeat
// pairing check reads only the peer's entry; the LTK it encrypts with is ours.
bool bonded(const uint16_t h) {
  ble_gap_conn_desc desc{};
  if (ble_gap_conn_find(h, &desc) != 0) return false;
  ble_store_key_sec key{};
  key.peer_addr = desc.peer_id_addr;
  ble_store_value_sec value{};
  return ble_store_read_our_sec(&key, &value) == 0 || ble_store_read_peer_sec(&key, &value) == 0;
}

// Host task: drop the link so the PC's next connect encrypts with the bond it has. No screen, and
// no pairing backoff (nobody was asked for the passkey).
void refusePairing(const uint16_t h, const Refused why) {
  refusedWhy.store(static_cast<uint8_t>(why));
  refusals.fetch_add(1);
  if (server && h == conn.load()) server->disconnect(h);
}

void endPairing(const bool ok) {
  if (!pairActive.exchange(false)) return;
  pairEnd.store(static_cast<uint8_t>(ok ? PairEnd::Ok : PairEnd::Failed));
  if (ok) {
    quietUntil = 0;
    quietNext = QUIET_FIRST_MS;
  } else if (millis() - pairStartMs.load() < FAST_FAIL_MS) {
    quietUntil = millis() + quietNext;
    if (quietUntil == 0) quietUntil = 1;
    quietFor.store(quietNext);
    quietNext = std::min(quietNext * 2, QUIET_MAX_MS);
  }
}

class ServerCallbacks final : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer* s, NimBLEConnInfo& info) override {
    const uint16_t h = info.getConnHandle();
    if (refuse.load()) {
      s->disconnect(h);
      return;
    }
    conn.store(h);
    subscribed.store(false);
    secure.store(false);
    mtuNow.store(BLE_ATT_MTU_DFLT);
    paramsDue.store(false);
    connects.fetch_add(1);
    // The link setup the StopWatch does: 2M PHY, long link-layer packets.
    s->updatePhy(h, BLE_GAP_LE_PHY_2M_MASK, BLE_GAP_LE_PHY_2M_MASK, 0);
    s->setDataLen(h, DATA_LEN_OCTETS);
    // NimBLE's ATT MTU stays 23 until an MTU exchange; a central may run it late (after encryption)
    // or not at all, so the reader asks for PREFERRED_MTU itself. BLE_HS_EALREADY when the central
    // asked first; either way onMTUChange reports the result.
    ble_gattc_exchange_mtu(h, nullptr, nullptr);
    noteParams(info);
    // Ask the central to encrypt: pairing with the reader's passkey the first time, the bond after
    // that (a Security Request; a write without response cannot ask for it).
    NimBLEDevice::startSecurity(h);
  }

  void onDisconnect(NimBLEServer*, NimBLEConnInfo& info, const int reason) override {
    if (info.getConnHandle() != conn.load()) return;
    conn.store(NO_CONN);
    subscribed.store(false);
    secure.store(false);
    mtuNow.store(BLE_ATT_MTU_DFLT);
    paramsDue.store(false);
    lastReason.store(reason);
    endPairing(false);
    if (rasm) rasm->reset();
    disconnects.fetch_add(1);
  }

  void onConnParamsUpdate(NimBLEConnInfo& info) override {
    if (info.getConnHandle() == conn.load()) noteParams(info);
  }

  static void noteParams(const NimBLEConnInfo& info) {
    paramItvl.store(info.getConnInterval());
    paramLatency.store(info.getConnLatency());
    paramTimeout.store(info.getConnTimeout());
    paramSeq.fetch_add(1);
  }

  void onMTUChange(const uint16_t mtu, NimBLEConnInfo& info) override {
    if (info.getConnHandle() == conn.load()) mtuNow.store(mtu);
  }

  uint32_t onPassKeyDisplay() override {
    const uint32_t key = esp_random() % 1000000u;
    const uint16_t h = conn.load();
    if (refuse.load() || quiet()) {
      if (h != NO_CONN && server) server->disconnect(h);
      return key;
    }
    // NimBLE found no bond of the PC's own (else crosspoint_nimble_repeat_pairing ran), but a key of
    // ours for it is a bond all the same.
    if (h != NO_CONN && !windowOpen() && bonded(h)) {
      refusePairing(h, Refused::OurKey);
      return key;
    }
    ble_gap_conn_desc desc{};
    if (h != NO_CONN && ble_gap_conn_find(h, &desc) == 0) {
      pairAddrType.store(desc.peer_ota_addr.type);
      pairAddrRpa.store(BLE_ADDR_IS_RPA(&desc.peer_ota_addr));
    }
    passkey.store(key);
    pairStartMs.store(millis());
    pairSeq.fetch_add(1);
    pairActive.store(true);
    return key;
  }

  void onAuthenticationComplete(NimBLEConnInfo& info) override {
    const bool ok = info.isEncrypted() && info.isAuthenticated();
    if (info.getConnHandle() != conn.load()) return;
    secure.store(ok);
    if (ok && pairActive.load()) windowUntil.store(0);  // paired: the window has done its job
    endPairing(ok);
    if (ok) {
      lastPeer = *info.getIdAddress().getBase();
      lastPeerValid.store(true);
      secureAtMs.store(millis());
      paramsDue.store(true);
    } else if (server) {
      // Just Works or a failed pairing: the reader serves only an authenticated link
      // (protocol/transport/ble.md, Security); free the one connection for a central that can.
      server->disconnect(info.getConnHandle());
    }
  }
};

class TxCallbacks final : public NimBLECharacteristicCallbacks {
  void onSubscribe(NimBLECharacteristic*, NimBLEConnInfo& info, const uint16_t subValue) override {
    if (info.getConnHandle() == conn.load()) subscribed.store((subValue & 1) != 0);
  }
};

class RxCallbacks final : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* c, NimBLEConnInfo& info) override {
    // The stack refuses a write before encryption (WRITE_ENC, WRITE_AUTHEN); this also drops one
    // from a link whose key is not authenticated.
    if (info.getConnHandle() != conn.load() || !secure.load() || !rasm) return;
    const NimBLEAttValue v = c->getValue();
    if (rasm->feed(v.data(), v.size()) == agentlink::FragAssembler::Result::Complete) {
      xSemaphoreTake(ringLock, portMAX_DELAY);
      const bool queued = ring->push(rasm->message(), rasm->length());
      xSemaphoreGive(ringLock);
      if (!queued) lost.store(true);
    }
    if (rasm->drops() != rasmDrops) {
      rasmDrops = rasm->drops();
      lost.store(true);
    }
  }
};

ServerCallbacks serverCallbacks;
TxCallbacks txCallbacks;
RxCallbacks rxCallbacks;

void startAdvertising(const bool fast) {
  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  if (advertising) adv->stop();
  adv->setMinInterval(fast ? FAST_ADV_MIN : SLOW_ADV_MIN);
  adv->setMaxInterval(fast ? FAST_ADV_MAX : SLOW_ADV_MAX);
  advertising = adv->start();
  advFast = fast;
  if (!advertising) LOG_ERR("ALINK", "ble advertising failed");
}

void stopAdvertising() {
  if (!advertising) return;
  NimBLEDevice::getAdvertising()->stop();
  advertising = false;
}

void freeBuffers() {
  rasm = nullptr;
  ring = nullptr;
  heap_caps_free(rasmBuf);
  rasmBuf = nullptr;
  heap_caps_free(ringBuf);
  ringBuf = nullptr;
}

void resetState() {
  conn.store(NO_CONN);
  subscribed.store(false);
  secure.store(false);
  mtuNow.store(BLE_ATT_MTU_DFLT);
  seenMtu = BLE_ATT_MTU_DFLT;
  pairActive.store(false);
  paramsDue.store(false);
  pairEnd.store(static_cast<uint8_t>(PairEnd::None));
  lost.store(false);
  refuse.store(false);
  advertising = false;
  pausedUntil = 0;
  seenReady = false;
  seenPairActive = false;
  seenConnects = connects.load();
  seenDisconnects = disconnects.load();
  seenRefusals = refusals.load();
  rasmDrops = 0;
}
}  // namespace

bool begin() {
  if (up) return true;
  if (!ringLock) ringLock = xSemaphoreCreateMutex();
  rasmBuf = static_cast<uint8_t*>(bigAlloc(agentlink::MAX_PAYLOAD));
  ringBytes = RING_BYTES_BIG;
  ringBuf = static_cast<uint8_t*>(heap_caps_malloc(ringBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (!ringBuf) {
    ringBytes = RING_BYTES;
    ringBuf = static_cast<uint8_t*>(bigAlloc(ringBytes));
  }
  if (!ringLock || !rasmBuf || !ringBuf) {
    LOG_ERR("ALINK", "OOM: ble buffers (%u bytes)", static_cast<unsigned>(agentlink::MAX_PAYLOAD + ringBytes));
    freeBuffers();
    return false;
  }
  rasmObj = agentlink::FragAssembler(rasmBuf, agentlink::MAX_PAYLOAD);
  rasm = &rasmObj;
  ringObj = agentlink::MsgRing(ringBuf, ringBytes);
  ring = &ringObj;
  resetState();

  // "AgentLink-XXXX": the last two bytes of the Bluetooth address (ble.md, Device-specific choices).
  uint8_t mac[6] = {};
  esp_read_mac(mac, ESP_MAC_BT);
  snprintf(devName, sizeof(devName), "AgentLink-%02X%02X", mac[4], mac[5]);

  if (!NimBLEDevice::init(devName)) {
    LOG_ERR("ALINK", "ble init failed");
    NimBLEDevice::deinit(true);
    freeBuffers();
    return false;
  }
  NimBLEDevice::setMTU(PREFERRED_MTU);
  // LE Secure Connections, MITM (a passkey shown on the reader), bonded so a known PC reconnects
  // encrypted with no prompt.
  NimBLEDevice::setSecurityAuth(true, true, true);
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_DISPLAY_ONLY);
  NimBLEDevice::setSecurityPasskey(123456);  // the library's "ask onPassKeyDisplay" value
  NimBLEDevice::setSecurityInitKey(BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID);
  NimBLEDevice::setSecurityRespKey(BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID);

  server = NimBLEDevice::createServer();
  server->setCallbacks(&serverCallbacks, false);
  server->advertiseOnDisconnect(false);  // tick() picks the interval
  NimBLEService* svc = server->createService(SVC_UUID);
  NimBLECharacteristic* rx = svc->createCharacteristic(
      RX_UUID, NIMBLE_PROPERTY::WRITE_NR | NIMBLE_PROPERTY::WRITE_ENC | NIMBLE_PROPERTY::WRITE_AUTHEN);
  txChr = svc->createCharacteristic(TX_UUID, NIMBLE_PROPERTY::NOTIFY);
  rx->setCallbacks(&rxCallbacks);
  txChr->setCallbacks(&txCallbacks);
  if (!server->start()) {
    LOG_ERR("ALINK", "ble gatt start failed");
    NimBLEDevice::deinit(true);
    server = nullptr;
    txChr = nullptr;
    freeBuffers();
    return false;
  }

  NimBLEAdvertisementData advData;
  advData.setFlags(BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP);
  advData.setCompleteServices(NimBLEUUID(SVC_UUID));
  NimBLEAdvertisementData rsp;
  rsp.setName(devName);
  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  adv->setAdvertisementData(advData);
  adv->setScanResponseData(rsp);
  adv->enableScanResponse(true);

  up = true;
  fastUntil = millis() + FAST_ADV_MS;
  startAdvertising(true);
  return true;
}

void end() {
  if (!up) return;
  refuse.store(true);  // a central connecting now is dropped at once
  stopAdvertising();
  const uint16_t h = conn.load();
  if (h != NO_CONN && server) {
    // Wait for the host task to handle the disconnect: deinit with its GAP event still queued
    // leaves the host task running a cleared callback (InstrFetchProhibited at PC 0).
    server->disconnect(h);
    const uint32_t start = millis();
    while (conn.load() != NO_CONN && millis() - start < END_WAIT_MS) delay(10);
    if (conn.load() != NO_CONN) LOG_ERR("ALINK", "ble end: no disconnect after %u ms", END_WAIT_MS);
  }
  delay(20);  // let the host task finish the events that follow the disconnect
  NimBLEDevice::deinit(true);
  server = nullptr;
  txChr = nullptr;
  up = false;
  resetState();
  if (ring) {
    xSemaphoreTake(ringLock, portMAX_DELAY);
    ring->clear();
    xSemaphoreGive(ringLock);
  }
  freeBuffers();
}

bool running() { return up; }

bool connected() { return up && conn.load() != NO_CONN; }

bool ready() { return up && conn.load() != NO_CONN && subscribed.load() && secure.load(); }

uint16_t interval() { return connected() ? paramItvl.load() : 0; }

void tick(const uint32_t nowMs) {
  if (!up) return;

  // The event log, from the host task's counters.
  const uint32_t c = connects.load();
  if (c != seenConnects) {
    seenConnects = c;
    advertising = false;  // a connection ends connectable advertising
    if (everReady) ++reconnectCount;
    LOG_INF("ALINK", "ble connect (handle %u, reconnects %u)", static_cast<unsigned>(conn.load()),
            static_cast<unsigned>(reconnectCount));
  }
  const uint32_t ps = paramSeq.load();
  if (ps != seenParamSeq) {
    seenParamSeq = ps;
    const unsigned itvl = paramItvl.load();
    LOG_INF("ALINK", "ble params: interval %u.%02u ms, latency %u, timeout %u ms", itvl * 125 / 100, itvl * 125 % 100,
            static_cast<unsigned>(paramLatency.load()), static_cast<unsigned>(paramTimeout.load()) * 10);
  }
  const uint32_t d = disconnects.load();
  if (d != seenDisconnects) {
    seenDisconnects = d;
    LOG_INF("ALINK", "ble disconnect (reason 0x%x)", static_cast<unsigned>(lastReason.load()));
    fastUntil = nowMs + FAST_ADV_MS;
  }
  const bool pa = pairActive.load();
  if (pa && !seenPairActive) {
#ifdef CROSSPOINT_SERIAL_TEST_HOOKS
    LOG_INF("ALINK", "pair start: passkey %06u on the screen (peer addr type %u%s, window %s)",
            static_cast<unsigned>(passkey.load()), static_cast<unsigned>(pairAddrType.load()),
            pairAddrRpa.load() ? " rpa" : "", windowOpen() ? "open" : "closed");
#else
    LOG_INF("ALINK", "pair start: passkey on the screen");
#endif
  }
  const uint32_t rf = refusals.load();
  if (rf != seenRefusals) {
    seenRefusals = rf;
    LOG_INF("ALINK", "pair refused: a bonded PC asked to pair (%s), dropped to encrypt",
            static_cast<Refused>(refusedWhy.load()) == Refused::Repeat ? "its bond" : "our key");
  }
  seenPairActive = pa;
  if (const uint32_t q = quietFor.exchange(0)) {
    LOG_INF("ALINK", "pair failed at once (no one typing): pairing refused for %u s", static_cast<unsigned>(q / 1000));
  }
  const auto outcome = static_cast<PairEnd>(pairEnd.exchange(static_cast<uint8_t>(PairEnd::None)));
  if (outcome != PairEnd::None) LOG_INF("ALINK", "pair %s", outcome == PairEnd::Ok ? "ok" : "failed");
  const bool r = ready();
  if (r != seenReady) {
    seenReady = r;
    if (r) {
      everReady = true;
      LOG_INF("ALINK", "ble ready: subscribed, encrypted (mtu %u)",
              static_cast<unsigned>(server ? server->getPeerMTU(conn.load()) : 0));
    }
  }
  // The connection parameters, once the link has been encrypted for PARAMS_DELAY_MS: the bulk
  // interval while an update runs, else the interactive one.
  if (bulkConnects != c) {
    bulkConnects = c;
    bulkState = Bulk::None;  // a new connection starts at the central's own interval
    standbyAsked = false;
  }
  const bool settled = secure.load() && nowMs - secureAtMs.load() >= PARAMS_DELAY_MS;
  const uint16_t live = paramItvl.load();
  const uint16_t h0 = conn.load();
  if (settled && h0 != NO_CONN && server) {
    if (bulkWanted && bulkState == Bulk::None) {
      paramsDue.store(false);
      bulkState = Bulk::Asked;
      bulkAskedMs = nowMs;
      if (live > BULK_ITVL) {
        server->updateConnParams(h0, BULK_ITVL, BULK_ITVL, ACTIVE.latency, ACTIVE.timeout);
        LOG_INF("ALINK", "ble params asked: interval 7.5 ms (update), timeout %u ms", ACTIVE.timeout * 10u);
      }
    } else if (bulkWanted && bulkState == Bulk::Asked && live > BULK_ITVL && nowMs - bulkAskedMs >= BULK_GRACE_MS) {
      bulkState = Bulk::Refused;  // not granted: the interactive interval is the best it takes
      if (live > ACTIVE.itvlMax || paramLatency.load() != ACTIVE.latency) paramsDue.store(true);
      LOG_INF("ALINK", "ble params: 7.5 ms not granted (interval %u units)", static_cast<unsigned>(live));
    } else if (!bulkWanted && bulkState != Bulk::None) {
      bulkState = Bulk::None;
      paramsDue.store(true);  // back to 15-30 ms with the 4 s timeout, below
    }
  }
  const bool standbyNow = standbyWanted && !bulkWanted;
  if (standbyNow != standbyAsked) {
    standbyAsked = standbyNow;
    paramsDue.store(true);
  }
  if (paramsDue.load() && settled && !(bulkWanted && bulkState == Bulk::Asked)) {
    paramsDue.store(false);
    const agentlink::ConnParams& want = standbyNow ? STANDBY : ACTIVE;
    const bool good = agentlink::paramsMeet(want, paramItvl.load(), paramLatency.load(), paramTimeout.load());
    const uint16_t h = conn.load();
    if (!good && h != NO_CONN && server) {
      server->updateConnParams(h, want.itvlMin, want.itvlMax, want.latency, want.timeout);
      LOG_INF("ALINK", "ble params asked: interval %u-%u ms, latency %u, timeout %u ms (%s)",
              static_cast<unsigned>(want.itvlMin * 5u / 4u), static_cast<unsigned>(want.itvlMax * 5u / 4u),
              static_cast<unsigned>(want.latency), want.timeout * 10u, standbyNow ? "standby" : "active");
    }
  }
  // The exchange can end before or after ready; send() reads the live value either way.
  const uint16_t m = mtuNow.load();
  if (m != seenMtu) {
    seenMtu = m;
    if (conn.load() != NO_CONN) LOG_INF("ALINK", "ble mtu %u", static_cast<unsigned>(m));
  }

  // Advertising while no central holds the one connection.
  if (pausedUntil && static_cast<int32_t>(nowMs - pausedUntil) >= 0) {
    pausedUntil = 0;
    refuse.store(false);
  }
  if (conn.load() != NO_CONN || pausedUntil) {
    if (advertising && pausedUntil) stopAdvertising();
    return;
  }
  const bool fast = static_cast<int32_t>(fastUntil - nowMs) > 0;
  if (!advertising || (advFast && !fast)) startAdvertising(fast);
}

bool send(const uint8_t* msg, const size_t len) {
  const uint16_t h = conn.load();
  if (!ready() || !txChr || len == 0 || len > agentlink::MAX_PAYLOAD) return false;
  // NimBLE's live value (min of both sides once exchanged, 23 before): fragments grow as soon as the
  // exchange is done, whichever side ran it.
  const uint16_t mtu = server->getPeerMTU(h);
  size_t maxFrag = mtu > 3 ? mtu - 3u : agentlink::FRAG_DEFAULT;
  if (maxFrag > agentlink::FRAG_MAX) maxFrag = agentlink::FRAG_MAX;
  if (maxFrag < 2) maxFrag = agentlink::FRAG_DEFAULT;
  agentlink::Fragmenter f(msg, len, maxFrag);
  uint8_t frag[agentlink::FRAG_MAX];
  for (size_t n; (n = f.next(frag, sizeof(frag))) != 0;) {
    const uint32_t start = millis();
    // The notify queue is NimBLE's mbuf pool: wait for room rather than drop a fragment.
    while (!txChr->notify(frag, n, h)) {
      if (conn.load() != h || !subscribed.load() || millis() - start >= NOTIFY_TIMEOUT_MS) {
        LOG_ERR("ALINK", "ble send failed (%u bytes)", static_cast<unsigned>(len));
        return false;
      }
      delay(NOTIFY_RETRY_MS);
    }
  }
  return true;
}

size_t readMessage(uint8_t* buf, const size_t cap) {
  if (!ring) return 0;
  xSemaphoreTake(ringLock, portMAX_DELAY);
  const size_t n = ring->empty() ? 0 : ring->pop(buf, cap);
  xSemaphoreGive(ringLock);
  return n;
}

bool takeLoss() { return lost.exchange(false); }

size_t otaWindow() {
  return ringBytes >= RING_BYTES_BIG ? ringBytes / CHUNK_MSG_BYTES : agentlink::OTA_PENDING_DEFAULT;
}

void setStandby(const bool on) { standbyWanted = on; }

void dropCentral() {
  const uint16_t h = conn.load();
  if (up && h != NO_CONN && server) server->disconnect(h);
}

void setBulk(const bool on) {
  if (on == bulkWanted) return;
  bulkWanted = on;
  LOG_INF("ALINK", "ble bulk %s", on ? "on" : "off");
}

Pairing pairing() {
  Pairing p;
  p.active = up && pairActive.load();
  p.passkey = passkey.load();
  p.ageMs = p.active ? millis() - pairStartMs.load() : 0;
  p.seq = pairSeq.load();
  return p;
}

namespace {
void stretchWindow() {
  uint32_t until = millis() + PAIR_WINDOW_MS;
  if (until == 0) until = 1;
  windowUntil.store(until);
}
}  // namespace

void openPairWindow(const char* why) {
  stretchWindow();
  LOG_INF("ALINK", "pair window open %u s (%s): a bonded PC may pair again", PAIR_WINDOW_MS / 1000, why);
}

void holdPairWindow(const char* why) {
  const bool wasOpen = windowOpen();
  stretchWindow();
  if (!wasOpen) LOG_INF("ALINK", "pair window open (%s): a bonded PC may pair again", why);
}

bool pairWindowOpen() { return windowOpen(); }

void cancelPairing() {
  windowUntil.store(0);
  if (!up) return;
  refuse.store(true);
  pausedUntil = millis() + CANCEL_PAUSE_MS;
  if (pausedUntil == 0) pausedUntil = 1;
  stopAdvertising();
  const uint16_t h = conn.load();
  if (h != NO_CONN && server) server->disconnect(h);
  if (pairActive.exchange(false)) LOG_INF("ALINK", "pair cancelled: advertising paused %u s", CANCEL_PAUSE_MS / 1000);
}

bool forgetPeer() {
  if (!up || !lastPeerValid.load()) return false;
  const bool ok = NimBLEDevice::deleteBond(NimBLEAddress(lastPeer));
  if (ok) lastPeerValid.store(false);
  return ok;
}

bool hasBond() {
  static bool known = false;
  if (up) known = NimBLEDevice::getNumBonds() > 0;
  return known;
}

const char* name() { return devName; }

uint32_t reconnects() { return reconnectCount; }

}  // namespace agentlinkble

// NimBLE asks (scripts/patch_nimble_repeat_pairing.py) before it deletes the bond of a peer that asks
// to pair again. Host task. Outside a pair window the bond stays and the link is dropped at once, so
// the PC encrypts with it on its next connect instead of holding a passkey screen for the 30 s SMP
// timeout; inside one NimBLE replaces the bond (deletes it, pairs anew with the passkey).
extern "C" int crosspoint_nimble_repeat_pairing(const struct ble_gap_repeat_pairing* rp) {
  using namespace agentlinkble;
  if (windowOpen()) return BLE_GAP_REPEAT_PAIRING_RETRY;
  refusePairing(rp->conn_handle, Refused::Repeat);
  return BLE_GAP_REPEAT_PAIRING_IGNORE;
}
#endif

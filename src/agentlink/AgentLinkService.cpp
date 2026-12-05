#if defined(CROSSPOINT_AGENTLINK)
#include "AgentLinkService.h"

#include <AgentLink/UsbPort.h>
#include <Arduino.h>
#include <BoardConfig.h>
#include <HalMemory.h>
#include <Logging.h>
#include <Memory.h>
#include <esp_mac.h>

#include <atomic>
#include <cstring>
#include <memory>

namespace agentlinksvc {

namespace {
// The USB RX queue must hold the largest frame (4115 bytes encoded) plus what follows it while the
// main loop is busy; bytes past it are lost and the link resyncs.
constexpr size_t RX_QUEUE_BYTES = 6144;
constexpr unsigned long ALLOC_RETRY_MS = 10000;

struct Bundle {
  agentlink::UsbPort port;
  agentlink::Link link;
  Bundle(HWCDC& serial, const agentlink::LinkConfig& cfg) : port(serial), link(port, cfg) {}
};

std::unique_ptr<Bundle> bundle;
std::atomic<uint8_t> waiting{0};
unsigned long lastAllocFail = 0;
bool allocFailed = false;

agentlink::LinkConfig makeConfig() {
  agentlink::LinkConfig cfg;
  cfg.board = BoardConfig::ACTIVE.name;
  cfg.fw = CROSSPOINT_VERSION;
  // uid: the factory MAC (6 bytes) then two zero bytes; status shows it as hex.
  uint8_t mac[6] = {};
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  memcpy(cfg.uid, mac, sizeof(mac));
  cfg.dispW = BoardConfig::ACTIVE.displayWidth;
  cfg.dispH = BoardConfig::ACTIVE.displayHeight;
  cfg.nbtn = 7;
  cfg.touch = BoardConfig::hasTouch();
  cfg.battery = true;
  return cfg;
}
}  // namespace

void setupSerial() { logSerial.setRxBufferSize(RX_QUEUE_BYTES); }

bool tick(const bool usbConnected, const agentlink::Link::LineFn lineFn, void* lineCtx) {
  if (!usbConnected) {
    if (bundle) {
      bundle.reset();
      waiting.store(0);
      LOG_INF("ALINK", "USB gone: link freed");
    }
    allocFailed = false;
    return false;
  }
  if (!bundle) {
    if (allocFailed && millis() - lastAllocFail < ALLOC_RETRY_MS) return false;
    bundle = makeUniqueNoThrow<Bundle>(logSerial, makeConfig());
    if (!bundle) {
      LOG_ERR("ALINK", "OOM: link (%u bytes)", static_cast<unsigned>(sizeof(Bundle)));
      allocFailed = true;
      lastAllocFail = millis();
      return false;
    }
    allocFailed = false;
    const auto heap = HalMemory::getInternalHeap();
    LOG_INF("ALINK", "USB up: link %u bytes, heap free %zu, largest %zu", static_cast<unsigned>(sizeof(Bundle)),
            heap.freeBytes, heap.largestBlockBytes);
  }
  bundle->link.setLineHandler(lineFn, lineCtx);
  bundle->link.tick(millis());
  const size_t n = bundle->link.model().waitingCount();
  waiting.store(static_cast<uint8_t>(n > 255 ? 255 : n));
  return true;
}

agentlink::Link* link() { return bundle ? &bundle->link : nullptr; }

uint8_t waitingCount() { return waiting.load(); }

}  // namespace agentlinksvc
#endif

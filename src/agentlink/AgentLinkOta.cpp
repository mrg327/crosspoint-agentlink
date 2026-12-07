#if defined(CROSSPOINT_AGENTLINK) && defined(CROSSPOINT_AGENTLINK_OTA)
#include "AgentLinkOta.h"

#include <AgentLink/Needle.h>
#include <Arduino.h>
#include <Logging.h>
#include <esp_app_desc.h>
#include <esp_app_format.h>
#include <esp_heap_caps.h>
#include <esp_ota_ops.h>
#include <esp_system.h>
#include <sdkconfig.h>

#include <cstdio>
#include <cstring>

#include "AgentLinkService.h"
#include "network/FirmwareBoardTag.h"

// In every image that can take an update over the link. An image without it would leave the reader
// unable to update itself again over the link, so it is refused ("Not agentlink firmware"); the
// scanner's needle is this array, so the image holds it exactly once.
extern "C" __attribute__((used)) const char AGENTLINK_OTA_MARKER[] = "AGENTLINK-OTA-DESK-V1;";

#ifndef AGENTLINK_FW_VERSION  // scripts/agentlink_fw_version.py sets it
#define AGENTLINK_FW_VERSION CROSSPOINT_VERSION
#endif

// The image's app description, in place of the Arduino libraries' (theirs is weak and names the
// library builder's commit, the same in every build). Its version is what hello sends as `fw`, and
// what core reads from an image it sends to tell an update from a rollback, so every build has its
// own (scripts/agentlink_fw_version.py). The fields are ESP-IDF's own defaults (esp_app_desc.c);
// esptool fills app_elf_sha256.
extern "C" const __attribute__((section(".rodata_desc"))) __attribute__((used)) esp_app_desc_t esp_app_desc = {
    .magic_word = ESP_APP_DESC_MAGIC_WORD,
    .secure_version = 0,
    .reserv1 = {0, 0},
    .version = AGENTLINK_FW_VERSION,
    .project_name = "crosspoint-agentlink",
    .time = __TIME__,
    .date = __DATE__,
    .idf_ver = IDF_VER,
    .app_elf_sha256 = {0},
    .min_efuse_blk_rev_full = CONFIG_ESP_EFUSE_BLOCK_REV_MIN_FULL,
    .max_efuse_blk_rev_full = CONFIG_ESP_EFUSE_BLOCK_REV_MAX_FULL,
    .mmu_page_size = 31 - __builtin_clz(CONFIG_MMU_PAGE_SIZE),
    .reserv3 = {0, 0, 0},
    .reserv2 = {0},
};

namespace agentlinkota {

namespace {
// The restart waits for the Updating screen's last paint, but not longer than this.
constexpr uint32_t RESTART_WAIT_MS = 4000;
constexpr size_t HEAD_LEN = sizeof(esp_image_header_t) + sizeof(esp_image_segment_header_t) + sizeof(esp_app_desc_t);

// The spare app slot through esp_ota_*, erased sector by sector as the image arrives.
class EspOtaHal final : public agentlink::OtaHal {
 public:
  agentlink::OtaResult begin(const uint32_t size) override {
    abort();
    err[0] = '\0';
    part = esp_ota_get_next_update_partition(nullptr);
    if (!part) return fail(agentlink::OtaResult::Unsupported, "No spare app slot", ESP_ERR_NOT_FOUND);
    if (size < HEAD_LEN || size > part->size) {
      part = nullptr;
      return fail(agentlink::OtaResult::Bad, size < HEAD_LEN ? "Image too small" : "Image too big",
                  ESP_ERR_INVALID_SIZE);
    }
    const esp_err_t e = esp_ota_begin(part, OTA_WITH_SEQUENTIAL_WRITES, &handle);
    if (e != ESP_OK) {
      part = nullptr;
      handle = 0;
      // A running image that is still unconfirmed cannot start another update.
      return e == ESP_ERR_OTA_ROLLBACK_INVALID_STATE ? fail(agentlink::OtaResult::Bad, "Not confirmed yet", e)
                                                     : fail(agentlink::OtaResult::Fail, "Flash error", e);
    }
    total = size;
    written = 0;
    tag = board_tag::Scanner();
    marker.reset();
    LOG_INF("OTA", "begin %u B into %s", static_cast<unsigned>(size), part->label);
    return agentlink::OtaResult::Ok;
  }

  agentlink::OtaResult write(const uint8_t* data, const size_t len) override {
    if (!handle) return fail(agentlink::OtaResult::Fail, "No update open", ESP_ERR_INVALID_STATE);
    if (len > total - written) return fail(agentlink::OtaResult::Bad, "Image longer than announced", ESP_ERR_INVALID_SIZE);
    if (written < HEAD_LEN) {
      const size_t n = len < HEAD_LEN - written ? len : HEAD_LEN - written;
      memcpy(head + written, data, n);
      if (written + n == HEAD_LEN) {
        const agentlink::OtaResult r = checkHead();
        if (r != agentlink::OtaResult::Ok) return r;
      }
    }
    tag.feed(data, len);
    if (tag.mismatch()) {
      LOG_ERR("OTA", "image for board %s", tag.foundName());
      return fail(agentlink::OtaResult::Bad, "Built for another board", ESP_ERR_INVALID_ARG);
    }
    marker.feed(data, len);
    const esp_err_t e = esp_ota_write(handle, data, len);
    if (e != ESP_OK) {
      return e == ESP_ERR_OTA_VALIDATE_FAILED ? fail(agentlink::OtaResult::Bad, "Not an app image", e)
                                              : fail(agentlink::OtaResult::Fail, "Flash error", e);
    }
    written += len;
    return agentlink::OtaResult::Ok;
  }

  agentlink::OtaResult finish() override {
    if (!handle) return fail(agentlink::OtaResult::Fail, "No update open", ESP_ERR_INVALID_STATE);
    if (written != total) return fail(agentlink::OtaResult::Bad, "Image incomplete", ESP_ERR_INVALID_SIZE);
    if (!marker.found()) return fail(agentlink::OtaResult::Bad, "Not agentlink firmware", ESP_ERR_INVALID_ARG);
    // Verifies the image (segments, checksum, the appended SHA-256); frees the handle either way.
    esp_err_t e = esp_ota_end(handle);
    handle = 0;
    if (e != ESP_OK) {
      part = nullptr;
      return fail(e == ESP_ERR_OTA_VALIDATE_FAILED ? agentlink::OtaResult::Bad : agentlink::OtaResult::Fail,
                  e == ESP_ERR_OTA_VALIDATE_FAILED ? "Image check failed" : "Flash error", e);
    }
    e = esp_ota_set_boot_partition(part);
    if (e != ESP_OK) {
      part = nullptr;
      return fail(e == ESP_ERR_OTA_VALIDATE_FAILED ? agentlink::OtaResult::Bad : agentlink::OtaResult::Fail,
                  e == ESP_ERR_OTA_VALIDATE_FAILED ? "Image check failed" : "Flash error", e);
    }
    LOG_INF("OTA", "image verified, boots next from %s", part->label);
    part = nullptr;
    return agentlink::OtaResult::Ok;
  }

  void abort() override {
    if (handle) esp_ota_abort(handle);
    handle = 0;
    part = nullptr;
    total = written = 0;
  }

  const char* error() const override { return err; }

  uint8_t* alloc(const size_t len) override {
    void* p = heap_caps_malloc(len, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return static_cast<uint8_t*>(p ? p : heap_caps_malloc(len, MALLOC_CAP_8BIT));
  }

  void release(uint8_t* p) override { heap_caps_free(p); }

 private:
  agentlink::OtaResult fail(const agentlink::OtaResult r, const char* msg, const esp_err_t e) {
    snprintf(err, sizeof(err), "%s", msg);
    LOG_ERR("OTA", "%s (%s)", msg, esp_err_to_name(e));
    abort();
    return r;
  }

  // The image header and app description, before anything past them is written: a stray file is
  // refused at once rather than after a 5 MB transfer.
  agentlink::OtaResult checkHead() {
    esp_image_header_t h;
    esp_app_desc_t d;
    memcpy(&h, head, sizeof(h));
    memcpy(&d, head + sizeof(esp_image_header_t) + sizeof(esp_image_segment_header_t), sizeof(d));
    if (h.magic != ESP_IMAGE_HEADER_MAGIC || d.magic_word != ESP_APP_DESC_MAGIC_WORD) {
      return fail(agentlink::OtaResult::Bad, "Not an app image", ESP_ERR_INVALID_ARG);
    }
    if (h.chip_id != CONFIG_IDF_FIRMWARE_CHIP_ID) {
      return fail(agentlink::OtaResult::Bad, "Built for another chip", ESP_ERR_INVALID_ARG);
    }
    return agentlink::OtaResult::Ok;
  }

  const esp_partition_t* part = nullptr;
  esp_ota_handle_t handle = 0;
  uint32_t total = 0;
  uint32_t written = 0;
  uint8_t head[HEAD_LEN] = {};
  board_tag::Scanner tag;
  agentlink::Needle marker{reinterpret_cast<const uint8_t*>(AGENTLINK_OTA_MARKER), sizeof(AGENTLINK_OTA_MARKER) - 1};
  char err[agentlink::OTA_MSG_MAX + 1] = {};
};

// Acks go to whichever link is up; with none they are lost, and the daemon's begin on the next link
// resumes the transfer.
class LinkSink final : public agentlink::FwAckSink {
 public:
  void fwAck(const agentlink::FwStatus st, const uint32_t next, const char* msg, const uint32_t re) override {
    agentlink::Link* l = agentlinksvc::link();
    if (st != agentlink::FwStatus::Go) {
      LOG_INF("OTA", "ack st %u next %u%s%s", static_cast<unsigned>(st), static_cast<unsigned>(next), msg ? ": " : "",
              msg ? msg : "");
    }
    if (l) l->sendFwAck(st, next, msg, re);
  }
};

EspOtaHal hal;
LinkSink sink;
agentlink::Ota ota(hal, sink);
bool shown = false;
uint32_t doneAtMs = 0;
uint32_t seenEnds = 0;
}  // namespace

agentlink::Ota& engine() { return ota; }

void tick() {
  const uint32_t now = millis();
  ota.tick(now);
  if (ota.endCount() != seenEnds) {
    seenEnds = ota.endCount();
    shown = false;
    doneAtMs = now;
  }
  if (ota.restartDue(now) && (shown || now - doneAtMs >= RESTART_WAIT_MS)) {
    LOG_INF("OTA", "restarting into %s", ota.version());
    delay(50);  // the log line and the last ack out
    esp_restart();
  }
}

void finalShown() { shown = true; }

}  // namespace agentlinkota
#endif

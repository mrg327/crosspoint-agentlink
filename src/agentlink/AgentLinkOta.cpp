#if defined(CROSSPOINT_AGENTLINK) && defined(CROSSPOINT_AGENTLINK_OTA)
#include "AgentLinkOta.h"

#include <AgentLink/Needle.h>
#include <Arduino.h>
#include <HalGPIO.h>
#include <HalPowerManager.h>
#include <Logging.h>
#include <Preferences.h>
#include <WiFi.h>
#include <esp_app_desc.h>
#include <esp_app_format.h>
#include <esp_heap_caps.h>
#include <esp_ota_ops.h>
#include <esp_system.h>
#include <sdkconfig.h>

#include <atomic>
#include <cstdio>
#include <cstring>

#include "AgentLinkService.h"
#include "StallGuard.h"
#if defined(CROSSPOINT_AGENTLINK_DRAINLOG)
#include "DrainLog.h"
#endif
#include "network/FirmwareBoardTag.h"
#if defined(CROSSPOINT_AGENTLINK_BLE)
#include "AgentLinkBle.h"
#endif

// The running image confirms itself (agentlinkota::begin, the engine's rollback guard), not
// initArduino(): Arduino marks a pending image valid before setup() unless this says to wait.
extern "C" bool verifyRollbackLater() { return true; }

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
constexpr const char* PREFS_NAMESPACE = "alink";
// Set when an update over the link made the spare slot the boot slot: the next boot's image then
// keeps itself only once a daemon welcomes it. Cleared once that boot is settled.
constexpr const char* PREFS_FROM_LINK = "otanew";
// The restart waits for the Updating screen's last paint, but not longer than this.
constexpr uint32_t RESTART_WAIT_MS = 4000;
constexpr size_t HEAD_LEN = sizeof(esp_image_header_t) + sizeof(esp_image_segment_header_t) + sizeof(esp_app_desc_t);

void setFromLink(const bool on) {
  Preferences prefs;
  if (!prefs.begin(PREFS_NAMESPACE, /*readOnly=*/false)) return;
  if (on) {
    prefs.putUChar(PREFS_FROM_LINK, 1);
  } else if (prefs.isKey(PREFS_FROM_LINK)) {
    prefs.remove(PREFS_FROM_LINK);
  }
  prefs.end();
}

bool fromLinkSaved() {
  Preferences prefs;
  if (!prefs.begin(PREFS_NAMESPACE, /*readOnly=*/true)) return false;
  const bool v = prefs.getUChar(PREFS_FROM_LINK, 0) != 0;
  prefs.end();
  return v;
}

bool runningUnconfirmed() {
  esp_ota_img_states_t st;
  const esp_partition_t* run = esp_ota_get_running_partition();
  return run && esp_ota_get_state_partition(run, &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY;
}

// Transfer pace, one INFO line per RATE_EVERY image writes: whether the reader or the link sets the
// rate. `flash` is esp_ota_write's own time; `backlog` the share of loop passes that found chunks
// waiting. Low backlog with a long gap: the chunks arrive slowly (PC or link), not the reader.
constexpr uint32_t RATE_EVERY = 64;
struct Rate {
  uint32_t startMs = 0;
  uint32_t writes = 0;
  uint32_t flashUs = 0;
  uint32_t flashMaxUs = 0;
  uint32_t passes = 0;
  uint32_t backlog = 0;
  void wrote(const uint32_t us) {
    if (writes == 0) startMs = millis();
    ++writes;
    flashUs += us;
    if (us > flashMaxUs) flashMaxUs = us;
  }
  void pass(const bool waiting) {
    if (writes == 0) return;
    ++passes;
    backlog += waiting ? 1 : 0;
  }
  void report() {
    if (writes < RATE_EVERY) return;
    const uint32_t ms = millis() - startMs;
    LOG_INF("OTA", "rate: %u writes in %u ms (gap %u ms), flash avg %u max %u ms, backlog %u%%",
            static_cast<unsigned>(writes), static_cast<unsigned>(ms), static_cast<unsigned>(ms / writes),
            static_cast<unsigned>(flashUs / writes / 1000), static_cast<unsigned>(flashMaxUs / 1000),
            static_cast<unsigned>(passes ? backlog * 100 / passes : 0));
    *this = Rate{};
  }
};
Rate rate;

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
    if (len > total - written)
      return fail(agentlink::OtaResult::Bad, "Image longer than announced", ESP_ERR_INVALID_SIZE);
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
    const uint32_t t0 = micros();
    const esp_err_t e = esp_ota_write(handle, data, len);
    rate.wrote(micros() - t0);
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
    // It reads the whole slot back (about a second for 5 MB): the stall guard hears a beat on each
    // side, though it would take two minutes to trip.
    stallguard::beat();
    esp_err_t e = esp_ota_end(handle);
    stallguard::beat();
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
    setFromLink(true);
    return agentlink::OtaResult::Ok;
  }

  void abort() override {
    if (handle) esp_ota_abort(handle);
    handle = 0;
    part = nullptr;
    total = written = 0;
  }

  const char* error() const override { return err; }

  agentlink::OtaPower power() override {
    agentlink::OtaPower p;
    p.hasBattery = true;
    const uint16_t pct = powerManager.getBatteryPercentage();
    p.percent = static_cast<uint8_t>(pct > 100 ? 100 : pct);
    p.charging = gpio.isUsbConnected();
    return p;
  }

  const char* blocker() override {
    // USB Drive hands the card and the USB PHY to the host (the link is off meanwhile anyway); the
    // Wi-Fi updater writes the same spare slot.
    if (agentlinksvc::usbDriveActive()) return "USB drive on";
    if (WiFi.getMode() != WIFI_MODE_NULL) return "Wi-Fi on";
    return nullptr;
  }

  uint8_t* alloc(const size_t len) override {
    void* p = heap_caps_malloc(len, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return static_cast<uint8_t*>(p ? p : heap_caps_malloc(len, MALLOC_CAP_8BIT));
  }

  void release(uint8_t* p) override { heap_caps_free(p); }

  // A patch's base: the running slot, read as it is in flash.
  uint32_t baseSize() override {
    const esp_partition_t* run = esp_ota_get_running_partition();
    return run ? run->size : 0;
  }

  agentlink::OtaResult baseRead(const uint32_t off, uint8_t* buf, const size_t len) override {
    const esp_partition_t* run = esp_ota_get_running_partition();
    if (!run || esp_partition_read(run, off, buf, len) != ESP_OK) return agentlink::OtaResult::Fail;
    return agentlink::OtaResult::Ok;
  }

  uint32_t clockMs() override { return millis(); }

  void bulk(const bool on) override {
#if defined(CROSSPOINT_AGENTLINK_BLE)
    agentlinkble::setBulk(on);
#else
    (void)on;
#endif
  }

  void confirm() override {
    const esp_err_t e = esp_ota_mark_app_valid_cancel_rollback();
    setFromLink(false);
    LOG_INF("OTA", "image confirmed (%s)", esp_err_to_name(e));
  }

  void rollback() override {
    LOG_ERR("OTA", "image not welcomed in %u s: rolling back", static_cast<unsigned>(agentlink::OTA_CONFIRM_MS / 1000));
    setFromLink(false);
#if defined(CROSSPOINT_AGENTLINK_DRAINLOG)
    drainlog::beforeRestart();
#endif
    esp_ota_mark_app_invalid_rollback_and_reboot();  // returns only when there is nothing to go back to
    esp_restart();
  }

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
// The update screen has painted the ending (finalShown, from the render task).
std::atomic<bool> shown{false};
uint32_t doneAtMs = 0;
uint32_t seenEnds = 0;
bool linkUpdateBoot = false;  // this boot runs an image the link put there, not yet welcomed
}  // namespace

void begin() {
  const bool unconfirmed = runningUnconfirmed();
  const bool fromLink = fromLinkSaved();
  // A boot that is not pending (a USB flash, or the bootloader rolled back): the flag is stale.
  if (!unconfirmed && fromLink) setFromLink(false);
  linkUpdateBoot = unconfirmed && fromLink;
  ota.boot(millis(), unconfirmed, linkUpdateBoot);
  if (unconfirmed) {
    LOG_INF("OTA", "running %s unconfirmed (%s)", esp_app_get_description()->version,
            fromLink ? "kept once a daemon welcomes it" : "kept after a minute");
  }
}

agentlink::Ota& engine() { return ota; }

void tick() {
  const uint32_t now = millis();
  // Only a whole image: a delta's writes are the rebuild, paced by the decoder.
  if (!ota.patchSize()) rate.pass(ota.working());
  ota.tick(now);
  if (ota.patchSize() || !ota.active()) {
    rate = Rate{};
  } else {
    rate.report();
  }
  if (ota.endCount() != seenEnds) {
    seenEnds = ota.endCount();
    shown = false;
    doneAtMs = now;
  }
  if (ota.restartDue(now) && (shown || now - doneAtMs >= RESTART_WAIT_MS)) {
    LOG_INF("OTA", "restarting into %s", ota.version());
#if defined(CROSSPOINT_AGENTLINK_DRAINLOG)
    drainlog::beforeRestart();
#endif
    delay(50);  // the log line and the last ack out
    esp_restart();
  }
}

void finalShown() { shown = true; }

bool holdsAwake() { return ota.active() || (linkUpdateBoot && ota.unconfirmed()); }

void beforeSleep() {
  if (ota.active()) ota.cancel(millis());
  // The wake is a reset: an image the link did not put there would roll back for nothing.
  if (ota.unconfirmed() && !linkUpdateBoot) hal.confirm();
}

}  // namespace agentlinkota
#endif

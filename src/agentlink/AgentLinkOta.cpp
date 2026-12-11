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
#include <esp_idf_version.h>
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

// Flash geometry for the staged write (EspOtaHal::flush): every app partition erases in 4 KB
// sectors, and on these boards the slot itself is 64 KB aligned, so a 64 KB stage lines up with one
// erase block.
constexpr uint32_t SECTOR_SIZE = 4096;
constexpr uint32_t STAGE_BLOCK = 0x10000;
constexpr uint32_t SECTORS_PER_BLOCK = STAGE_BLOCK / SECTOR_SIZE;
// One 64 KB block erase costs about as much as 4 sector erases on this class of SPI NOR flash, so
// erasing the whole block is cheaper once at least this many of its sectors need an erase.
constexpr uint32_t BLOCK_ERASE_MIN = 4;
// EspOtaHal::begin relies on IDF 5.x esp_ota_begin with a small size erasing only sector 0 and
// clearing need_erase, which esp_ota_write_with_offset asserts on: check esp_ota_ops.c on a bump.
static_assert(ESP_IDF_VERSION_MAJOR == 5, "re-check esp_ota_begin/esp_ota_write_with_offset use");

size_t alignUp16(const size_t n) { return (n + 15) & ~static_cast<size_t>(15); }

bool allFF(const uint8_t* buf, const size_t n) {
  for (size_t i = 0; i < n; ++i) {
    if (buf[i] != 0xFF) return false;
  }
  return true;
}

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

// The spare app slot through esp_ota_*. The image is staged (PSRAM, a 64 KB erase block at a time)
// and read back sector by sector before it is written: a sector identical to what is already there
// is skipped outright, one that is already blank (0xFF) is written with no erase, and only a sector
// whose flash bits must actually change is erased first. Four or more dirty sectors in one aligned
// 64 KB block erase the whole block instead (one block erase costs about as much as ~4 sector
// erases), which also makes the unwritten "same" sectors of that block blank again. A fresh image
// over a fresh image, or one unlike the one it replaces, still erases every sector once; an image
// that differs only in a few places (most delta rebuilds, and reflashing the same build) erases far
// fewer.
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
    // A size other than OTA_WITH_SEQUENTIAL_WRITES erases only ALIGN_UP(size, erase_size) at offset
    // 0 (esp_ota_ops.c) -- sector 0, not the whole slot -- and clears need_erase, which
    // esp_ota_write_with_offset (flush() below) asserts on. Sector 0 therefore always comes back
    // from begin() erased, and an image's first byte (0xE9, the esp_image_header_t magic) is never
    // 0xFF, so flush() always writes it: esp_ota_end never sees a zero wrote_size.
    const esp_err_t e = esp_ota_begin(part, 1, &handle);
    if (e != ESP_OK) {
      part = nullptr;
      handle = 0;
      // A running image that is still unconfirmed cannot start another update.
      return e == ESP_ERR_OTA_ROLLBACK_INVALID_STATE ? fail(agentlink::OtaResult::Bad, "Not confirmed yet", e)
                                                     : fail(agentlink::OtaResult::Fail, "Flash error", e);
    }
    // Stage a whole 64 KB erase block in PSRAM so a mostly-unchanged block can be judged as one
    // (dirtyCount against BLOCK_ERASE_MIN). A slot that is not 64 KB aligned, or no PSRAM room for
    // 64 KB, stages one 4 KB sector (PSRAM first, then internal RAM): unchanged and blank sectors
    // are still skipped, but there is no block erase.
    blockMode = part->address % STAGE_BLOCK == 0;
    stageCap = blockMode ? STAGE_BLOCK : SECTOR_SIZE;
    stage = static_cast<uint8_t*>(heap_caps_malloc(stageCap, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!stage && blockMode) {
      blockMode = false;
      stageCap = SECTOR_SIZE;
    }
    if (!stage) stage = static_cast<uint8_t*>(heap_caps_malloc(stageCap, MALLOC_CAP_8BIT));
    // The read-back and program buffer: one sector of internal RAM. esp_flash_write copies a
    // PSRAM source through a 32-byte bounce buffer, one flash op each; from internal RAM a sector
    // is one op of 16 page programs.
    cmp = static_cast<uint8_t*>(heap_caps_malloc(SECTOR_SIZE, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    if (!stage || !cmp) return fail(agentlink::OtaResult::Fail, "Out of memory", ESP_ERR_NO_MEM);
    stageLen = 0;
    stageBase = 0;
    total = size;
    written = 0;
    sectorsSame = sectorsBlank = sectorsDirty = blockErases = 0;
    eraseUs = writeUs = readUs = 0;
    beginAtMs = millis();
    tag = board_tag::Scanner();
    marker.reset();
    LOG_INF("OTA", "begin %u B into %s (%s)", static_cast<unsigned>(size), part->label,
            blockMode ? "64 KB blocks" : "4 KB sectors");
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
    // Buffers into the stage and flushes a full block as it fills: `rate`'s flash time is mostly
    // memcpy, plus a whole flush on the call that fills the stage.
    const uint32_t t0 = micros();
    const uint8_t* p = data;
    size_t left = len;
    while (left > 0) {
      const uint32_t room = stageCap - stageLen;
      const size_t n = left < room ? left : room;
      memcpy(stage + stageLen, p, n);
      stageLen += static_cast<uint32_t>(n);
      p += n;
      left -= n;
      if (stageLen == stageCap) {
        const agentlink::OtaResult r = flush(stageLen);
        if (r != agentlink::OtaResult::Ok) {
          rate.wrote(micros() - t0);
          return r;
        }
        stageBase += stageCap;
        stageLen = 0;
      }
    }
    rate.wrote(micros() - t0);
    written += len;
    return agentlink::OtaResult::Ok;
  }

  agentlink::OtaResult finish() override {
    if (!handle) return fail(agentlink::OtaResult::Fail, "No update open", ESP_ERR_INVALID_STATE);
    if (written != total) return fail(agentlink::OtaResult::Bad, "Image incomplete", ESP_ERR_INVALID_SIZE);
    if (!marker.found()) return fail(agentlink::OtaResult::Bad, "Not agentlink firmware", ESP_ERR_INVALID_ARG);
    if (stageLen > 0) {
      const agentlink::OtaResult r = flush(stageLen);
      if (r != agentlink::OtaResult::Ok) return r;
      stageBase += stageLen;
      stageLen = 0;
    }
    const uint32_t flashMs = millis() - beginAtMs;
    // Verifies the image (segments, checksum, the appended SHA-256); frees the handle either way.
    // It reads the whole slot back (about a second for 5 MB): the stall guard hears a beat on each
    // side, though it would take two minutes to trip.
    const uint32_t verifyT0 = millis();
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
    const uint32_t verifyMs = millis() - verifyT0;
    LOG_INF("OTA",
            "flash: %u KB, sectors same %u blank %u dirty %u, block erases %u, erase %u ms write %u ms "
            "read %u ms, begin->end %u ms, verify %u ms",
            static_cast<unsigned>(total / 1024), static_cast<unsigned>(sectorsSame),
            static_cast<unsigned>(sectorsBlank), static_cast<unsigned>(sectorsDirty),
            static_cast<unsigned>(blockErases), static_cast<unsigned>(eraseUs / 1000),
            static_cast<unsigned>(writeUs / 1000), static_cast<unsigned>(readUs / 1000), static_cast<unsigned>(flashMs),
            static_cast<unsigned>(verifyMs));
    LOG_INF("OTA", "image verified, boots next from %s", part->label);
    freeBuffers();
    part = nullptr;
    setFromLink(true);
    return agentlink::OtaResult::Ok;
  }

  void abort() override {
    if (handle) esp_ota_abort(handle);
    handle = 0;
    part = nullptr;
    total = written = 0;
    freeBuffers();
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

  // Internal RAM only as a fallback for buffers up to a default chunk queue: a 32-chunk queue
  // (66 KB) there would starve NimBLE, so the engine retries with the default window instead.
  uint8_t* alloc(const size_t len) override {
    void* p = heap_caps_malloc(len, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!p && len <= agentlink::OTA_PENDING_DEFAULT * (agentlink::OTA_CHUNK_MAX + 16)) {
      p = heap_caps_malloc(len, MALLOC_CAP_8BIT);
    }
    return static_cast<uint8_t*>(p);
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

  // How many chunks the engine may keep unacked: as many as the transport's own receive ring, so a
  // flush that blocks the main loop for a block erase does not starve it.
  size_t window() override {
#if defined(CROSSPOINT_AGENTLINK_BLE)
    if (agentlinksvc::transport() == agentlink::Transport::Ble) return agentlinkble::otaWindow();
#endif
    return agentlink::OTA_PENDING_DEFAULT;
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

  enum class SectorKind : uint8_t { Same, Blank, Dirty };

  // The last sector's valid bytes, rounded up to 16 (esp_ota_write_with_offset's flash-encryption
  // alignment rule, harmless here since it is off, but cheap to honor). The stage's own unused tail
  // past `clen` is filled with 0xFF, which flash accepts as a no-op write regardless of what is
  // already there.
  uint32_t padTail(uint8_t* const sector, const uint32_t clen) {
    if (clen == SECTOR_SIZE) return SECTOR_SIZE;
    const uint32_t padded = static_cast<uint32_t>(alignUp16(clen));
    memset(sector + clen, 0xFF, padded - clen);
    return padded;
  }

  // One staged block of `n` valid image bytes at partition offset `stageBase`: read every sector it
  // covers back from flash, classify it Same/Blank/Dirty against the incoming data, then erase only
  // what must be erased and write only what is not already there.
  agentlink::OtaResult flush(const uint32_t n) {
    if (n == 0) return agentlink::OtaResult::Ok;
    stallguard::beat();
    const uint32_t sectors = (n + SECTOR_SIZE - 1) / SECTOR_SIZE;
    SectorKind kind[SECTORS_PER_BLOCK];
    uint32_t clen[SECTORS_PER_BLOCK];
    uint32_t dirtyCount = 0;
    for (uint32_t s = 0; s < sectors; ++s) {
      const uint32_t off = s * SECTOR_SIZE;
      clen[s] = (n - off) < SECTOR_SIZE ? (n - off) : SECTOR_SIZE;
      const uint32_t t0 = micros();
      const esp_err_t e = esp_partition_read(part, stageBase + off, cmp, clen[s]);
      readUs += micros() - t0;
      if (e != ESP_OK) return fail(agentlink::OtaResult::Fail, "Flash error", e);
      if (memcmp(cmp, stage + off, clen[s]) == 0) {
        kind[s] = SectorKind::Same;
        ++sectorsSame;
      } else if (allFF(cmp, clen[s])) {
        kind[s] = SectorKind::Blank;
        ++sectorsBlank;
      } else {
        kind[s] = SectorKind::Dirty;
        ++sectorsDirty;
        ++dirtyCount;
      }
    }

    if (blockMode && n == stageCap && dirtyCount >= BLOCK_ERASE_MIN) {
      const uint32_t t0 = micros();
      const esp_err_t e = esp_partition_erase_range(part, stageBase, stageCap);
      eraseUs += micros() - t0;
      if (e != ESP_OK) return fail(agentlink::OtaResult::Fail, "Flash error", e);
      ++blockErases;
      // Same sectors are erased too now: rewrite every sector whose image bytes are not all 0xFF
      // (one that is already all 0xFF needs no write after an erase).
      for (uint32_t s = 0; s < sectors; ++s) {
        const uint32_t off = s * SECTOR_SIZE;
        if (allFF(stage + off, clen[s])) continue;
        const agentlink::OtaResult r = writeSector(off, padTail(stage + off, clen[s]));
        if (r != agentlink::OtaResult::Ok) return r;
      }
    } else {
      for (uint32_t s = 0; s < sectors; ++s) {
        if (kind[s] == SectorKind::Same) continue;
        const uint32_t off = s * SECTOR_SIZE;
        if (kind[s] == SectorKind::Dirty) {
          const uint32_t t0 = micros();
          const esp_err_t e = esp_partition_erase_range(part, stageBase + off, SECTOR_SIZE);
          eraseUs += micros() - t0;
          if (e != ESP_OK) return fail(agentlink::OtaResult::Fail, "Flash error", e);
        }
        const agentlink::OtaResult r = writeSector(off, padTail(stage + off, clen[s]));
        if (r != agentlink::OtaResult::Ok) return r;
      }
    }
    stallguard::beat();
    return agentlink::OtaResult::Ok;
  }

  // Programs from `cmp` (internal RAM, see begin()); its read-back contents are no longer needed.
  agentlink::OtaResult writeSector(const uint32_t off, const uint32_t wlen) {
    memcpy(cmp, stage + off, wlen);
    const uint32_t t0 = micros();
    const esp_err_t e = esp_ota_write_with_offset(handle, cmp, wlen, stageBase + off);
    writeUs += micros() - t0;
    if (e != ESP_OK) {
      return e == ESP_ERR_OTA_VALIDATE_FAILED ? fail(agentlink::OtaResult::Bad, "Not an app image", e)
                                              : fail(agentlink::OtaResult::Fail, "Flash error", e);
    }
    return agentlink::OtaResult::Ok;
  }

  void freeBuffers() {
    if (stage) heap_caps_free(stage);
    if (cmp) heap_caps_free(cmp);
    stage = nullptr;
    cmp = nullptr;
    stageCap = stageLen = stageBase = 0;
    blockMode = false;
  }

  const esp_partition_t* part = nullptr;
  esp_ota_handle_t handle = 0;
  uint32_t total = 0;
  uint32_t written = 0;
  uint8_t head[HEAD_LEN] = {};
  board_tag::Scanner tag;
  agentlink::Needle marker{reinterpret_cast<const uint8_t*>(AGENTLINK_OTA_MARKER), sizeof(AGENTLINK_OTA_MARKER) - 1};
  char err[agentlink::OTA_MSG_MAX + 1] = {};

  // The staged flush buffer and its read-back scratch (EspOtaHal::flush), the only allocations
  // beyond the fixed members above: one lives for a whole transfer, sized at begin() from the
  // partition's alignment and PSRAM's availability, freed in freeBuffers() (abort(), finish() on success).
  uint8_t* stage = nullptr;
  uint32_t stageCap = 0;   // STAGE_BLOCK (PSRAM, 64 KB aligned slot) or SECTOR_SIZE otherwise
  uint32_t stageLen = 0;   // valid image bytes buffered so far
  uint32_t stageBase = 0;  // partition offset of the buffered block's first byte
  bool blockMode = false;  // stageCap == STAGE_BLOCK and whole-block erase is possible
  uint8_t* cmp = nullptr;  // one sector of internal RAM: read-back compare, then program source
  uint32_t sectorsSame = 0;
  uint32_t sectorsBlank = 0;
  uint32_t sectorsDirty = 0;
  uint32_t blockErases = 0;
  uint32_t eraseUs = 0;
  uint32_t writeUs = 0;
  uint32_t readUs = 0;
  uint32_t beginAtMs = 0;
};

// Acks go to whichever link is up; with none they are lost, and the daemon's begin on the next link
// resumes the transfer.
class LinkSink final : public agentlink::FwAckSink {
 public:
  void fwAck(const agentlink::FwStatus st, const uint32_t next, const char* msg, const uint32_t re,
             const uint8_t win) override {
    agentlink::Link* l = agentlinksvc::link();
    if (st != agentlink::FwStatus::Go) {
      LOG_INF("OTA", "ack st %u next %u%s%s", static_cast<unsigned>(st), static_cast<unsigned>(next), msg ? ": " : "",
              msg ? msg : "");
    }
    if (l) l->sendFwAck(st, next, msg, re, win);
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

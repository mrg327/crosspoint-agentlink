#if defined(CROSSPOINT_AGENTLINK)
#include "StallGuard.h"

#include <Arduino.h>
#include <Logging.h>
#include <esp_debug_helpers.h>
#include <esp_system.h>
#include <esp_timer.h>

#include <atomic>

#include "activities/RenderLock.h"

namespace stallguard {

namespace {
constexpr uint64_t CHECK_US = 1000000;

std::atomic<uint32_t> beatMs{0};
std::atomic<bool> armed{false};
// millis() when the render in progress started; 0 while the render task waits.
std::atomic<uint32_t> renderSinceMs{0};
esp_timer_handle_t timer = nullptr;
bool tripped = false;

uint32_t nowMs() {
  const uint32_t ms = millis();
  return ms ? ms : 1;  // 0 means "not rendering"
}

void check(void*) {
  if (tripped || !armed.load()) return;
  const uint32_t now = millis();
  const uint32_t silent = now - beatMs.load();
  const uint32_t since = renderSinceMs.load();
  const uint32_t rendering = since ? now - since : 0;
  if (silent < STALL_MS && rendering < STALL_MS) return;
  tripped = true;
  LOG_ERR("STALL", "main loop silent %u ms, render %s %u ms, render lock: %s", static_cast<unsigned>(silent),
          since ? "running" : "idle", static_cast<unsigned>(rendering), RenderLock::holderName());
#if CONFIG_IDF_TARGET_ARCH_XTENSA     // the C3 (RISC-V) build has no all-task backtrace
  esp_backtrace_print_all_tasks(16);  // to the ROM console: the stuck task's frames for addr2line
#endif
  esp_system_abort(silent >= STALL_MS ? "stall: main loop blocked" : "stall: render never finished");
}
}  // namespace

void begin() {
  if (timer) return;
  beatMs.store(millis());
  const esp_timer_create_args_t args = {
      .callback = &check,
      .arg = nullptr,
      .dispatch_method = ESP_TIMER_TASK,
      .name = "stallguard",
      .skip_unhandled_events = true,
  };
  if (esp_timer_create(&args, &timer) != ESP_OK || esp_timer_start_periodic(timer, CHECK_US) != ESP_OK) {
    LOG_ERR("STALL", "guard not started");
    timer = nullptr;
  }
}

void loopBeat(const bool isArmed) {
  beatMs.store(millis());
  armed.store(isArmed);
}

void beat() { beatMs.store(millis()); }

void renderBegin() { renderSinceMs.store(nowMs()); }

void renderEnd() { renderSinceMs.store(0); }

}  // namespace stallguard
#endif

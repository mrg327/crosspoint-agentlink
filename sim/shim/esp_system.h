#pragma once
// ESP-IDF system calls: a restart ends the sim process (the run fails, as it should).
#include <cstdint>
#include <cstdio>
#include <cstdlib>

#include "esp_err.h"
#include "esp_heap_caps.h"
#include "esp_sleep.h"

[[noreturn]] inline void esp_restart() {
  fprintf(stderr, "sim: esp_restart()\n");
  std::exit(3);
}
inline uint32_t esp_get_free_heap_size() { return heap_caps_get_free_size(MALLOC_CAP_DEFAULT); }
inline uint32_t esp_get_minimum_free_heap_size() { return heap_caps_get_free_size(MALLOC_CAP_DEFAULT); }

#include "Logging.h"

#include <BoardConfig.h>
#include <esp_rom_sys.h>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <string>

#define MAX_ENTRY_LEN 256
#define MAX_LOG_LINES 16

// Simple ring buffer log, useful for error reporting when we encounter a crash
RTC_NOINIT_ATTR char logMessages[MAX_LOG_LINES][MAX_ENTRY_LEN];
RTC_NOINIT_ATTR size_t logHead = 0;
// Magic word written alongside logHead to detect uninitialized RTC memory.
// RTC_NOINIT_ATTR is not zeroed on cold boot, so logHead may appear in-range
// (0..MAX_LOG_LINES-1) by chance even though logMessages is garbage. The magic
// value is only set by clearLastLogs(), so its absence means the buffer was
// never properly initialized.
RTC_NOINIT_ATTR uint32_t rtcLogMagic;
static constexpr uint32_t LOG_RTC_MAGIC = 0xDEADBEEF;

void addToLogRingBuffer(const char* message) {
  // Add the message to the ring buffer, overwriting old messages if necessary.
  // If the magic is wrong or logHead is out of range (RTC_NOINIT_ATTR garbage
  // on cold boot), clear the entire buffer so subsequent reads are safe.
  if (rtcLogMagic != LOG_RTC_MAGIC || logHead >= MAX_LOG_LINES) {
    memset(logMessages, 0, sizeof(logMessages));
    logHead = 0;
    rtcLogMagic = LOG_RTC_MAGIC;
  }
  strncpy(logMessages[logHead], message, MAX_ENTRY_LEN - 1);
  logMessages[logHead][MAX_ENTRY_LEN - 1] = '\0';
  logHead = (logHead + 1) % MAX_LOG_LINES;
}

#if LOG_SERIAL_HAS_TX_TIMEOUT && FREEINK_LOG_TRANSPORT != FREEINK_LOG_TRANSPORT_ROM_PRINTF
// A host that keeps the port open (SOF on the bus) but stops reading, e.g. a closed monitor, leaves
// HWCDC's 256-byte TX ring full: each write() then retries 20 times at the 1-tick TX timeout and
// gives up after ~20 ms with a short count. It never blocks for good, but at LOG_LEVEL 2 those 20 ms
// add up on every task that logs. After one short write the console counts as stalled: a line is
// written only once the ring has room again (availableForWrite() waits at most one tick), and the
// lines dropped meanwhile are counted and reported when output resumes. A write while HWCDC reports
// disconnected is never short (it queues without waiting), so the re-arm described in logPrintf
// still happens; the main loop's `Serial` check re-arms the TX interrupt on every pass as well.
static std::atomic<bool> consoleStalled{false};
static std::atomic<uint32_t> consoleDropped{0};
static constexpr int RESUME_FREE_BYTES = 128;

static void writeConsole(const char* line) {
  const size_t len = strlen(line);
  if (consoleStalled.load(std::memory_order_relaxed)) {
    const int need = std::min(static_cast<int>(len), RESUME_FREE_BYTES);
    if (logSerial.availableForWrite() < need) {
      consoleDropped.fetch_add(1, std::memory_order_relaxed);
      return;
    }
    consoleStalled.store(false, std::memory_order_relaxed);
    if (const uint32_t n = consoleDropped.exchange(0, std::memory_order_relaxed)) {
      char note[64];
      snprintf(note, sizeof(note), "[%lu] [ERR] [LOG] %lu lines dropped: host not reading\n", millis(),
               static_cast<unsigned long>(n));
      logSerial.print(note);
    }
  }
  if (logSerial.write(reinterpret_cast<const uint8_t*>(line), len) < len) {
    consoleStalled.store(true, std::memory_order_relaxed);
  }
}
#endif

// Since logging can take a large amount of flash, we want to make the format string as short as possible.
// This logPrintf prepend the timestamp, level and origin to the user-provided message, so that the user only needs to
// provide the format string for the message itself.
void logPrintf(const char* level, const char* origin, const char* format, ...) {
  va_list args;
  va_start(args, format);
  char buf[MAX_ENTRY_LEN];
  char* c = buf;
  // add timestamp, level and origin
  {
    unsigned long ms = millis();
    int len = snprintf(c, sizeof(buf), "[%lu] [%s] [%s] ", ms, level, origin);
    // error while writing => return
    if (len < 0) {
      va_end(args);
      return;
    }
    // clamp c to be in buffer range
    c += std::min(len, MAX_ENTRY_LEN);
  }
  // add the user message
  {
    int len = vsnprintf(c, sizeof(buf) - (c - buf), format, args);
    if (len < 0) {
      va_end(args);
      return;
    }
  }
  va_end(args);
#if FREEINK_LOG_TRANSPORT == FREEINK_LOG_TRANSPORT_ROM_PRINTF
  // Sticky's USB serial bridge uses UART0; ROM output also works before Serial0.begin().
  esp_rom_printf("%s", buf);
#else
  // Write even when `logSerial` reports disconnected: after a brief SOF-watchdog flap
  // (common at the 10 MHz low-power clock) HWCDC keeps `connected` false until its next
  // TX interrupt. write() queues without blocking in that state and re-arms that interrupt.
#if LOG_SERIAL_HAS_TX_TIMEOUT
  writeConsole(buf);
#else
  logSerial.print(buf);
#endif
#endif
  addToLogRingBuffer(buf);
}

std::string getLastLogs() {
  if (rtcLogMagic != LOG_RTC_MAGIC) {
    return {};
  }
  std::string output;
  for (size_t i = 0; i < MAX_LOG_LINES; i++) {
    size_t idx = (logHead + i) % MAX_LOG_LINES;
    if (logMessages[idx][0] != '\0') {
      const size_t len = strnlen(logMessages[idx], MAX_ENTRY_LEN);
      output.append(logMessages[idx], len);
    }
  }
  return output;
}

// Checks whether the RTC log state is consistent: rtcLogMagic must equal
// LOG_RTC_MAGIC and logHead must be in 0..MAX_LOG_LINES-1. Returns true if
// corruption is detected, in which case rtcLogMagic is still invalid and
// logMessages may contain garbage. Callers (e.g. HalSystem::begin on the
// panic-reboot path) must call clearLastLogs() after a true result to fully
// reinitialize the ring buffer and stamp the magic before getLastLogs() is used.
bool sanitizeLogHead() {
  if (rtcLogMagic != LOG_RTC_MAGIC || logHead >= MAX_LOG_LINES) {
    logHead = 0;
    return true;
  }
  return false;
}

void clearLastLogs() {
  for (size_t i = 0; i < MAX_LOG_LINES; i++) {
    logMessages[i][0] = '\0';
  }
  logHead = 0;
  rtcLogMagic = LOG_RTC_MAGIC;
}

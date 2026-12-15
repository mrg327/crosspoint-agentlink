// Small hardware pieces with no behaviour worth simulating: clock, memory stats, panic info,
// power and battery. The clock is fixed (plus sim time) so screenshots are deterministic.
#include <HalClock.h>
#include <HalMemory.h>
#include <HalPowerManager.h>
#include <HalSystem.h>

#include <cstdio>
#include <cstdlib>
#include <ctime>

#include "SimHost.h"

// 2026-01-15 09:00:00 UTC; the sim's timezone is UTC.
static constexpr time_t kSimEpoch = 1768467600;

HalClock halClock;
void HalClock::begin() { _available = true; }
void HalClock::setTimezone(const char*) {}
bool HalClock::localTime(struct tm& out) const {
  const time_t t = kSimEpoch + sim::nowMs() / 1000;
  gmtime_r(&t, &out);
  return true;
}
bool HalClock::formatTime(char* buf, size_t n, bool use12Hour) const {
  struct tm t {};
  localTime(t);
  if (use12Hour) {
    const int h = t.tm_hour % 12 == 0 ? 12 : t.tm_hour % 12;
    std::snprintf(buf, n, "%d:%02d", h, t.tm_min);
  } else {
    std::snprintf(buf, n, "%02d:%02d", t.tm_hour, t.tm_min);
  }
  return true;
}
bool HalClock::syncFromNTP() { return false; }

void HalMemory::PsramDeleter::operator()(uint8_t* b) const { std::free(b); }
HalMemory::PsramBuffer HalMemory::allocatePsram(size_t bytes) {
  return PsramBuffer(static_cast<uint8_t*>(std::malloc(bytes)));
}
static HalMemory::HeapStats simHeap(size_t total) { return {total / 2, total, total / 2, total / 4}; }
HalMemory::HeapStats HalMemory::getDefaultHeap() { return simHeap(320 * 1024); }
HalMemory::HeapStats HalMemory::getInternalHeap() { return simHeap(320 * 1024); }
HalMemory::HeapStats HalMemory::getPsramHeap() { return simHeap(8 * 1024 * 1024); }
void HalMemory::restartMinFreeTracking() {}

namespace HalSystem {
void begin() {}
bool getEegoUid(uint32_t& uid) {
  uid = 0x51A51A;
  return true;
}
void checkPanic() {}
void clearPanic() {}
std::string getPanicInfo(bool) { return {}; }
bool isRebootFromPanic() { return false; }
}  // namespace HalSystem

HalPowerManager powerManager;
void HalPowerManager::begin() {}
void HalPowerManager::setPowerSaving(bool enabled) { isLowPower = enabled; }
void HalPowerManager::startDeepSleep(HalGPIO&, bool) const { sim::logLine("[sim] deep sleep requested"); }
uint16_t HalPowerManager::getBatteryPercentage() const { return 87; }
bool HalPowerManager::readBatteryPercentage(uint16_t& p) const {
  p = 87;
  return true;
}
HalPowerManager::Lock::Lock() { valid = true; }
HalPowerManager::Lock::~Lock() {}

// Link-time stand-ins for firmware the agent screens reference but the sim never reaches: the book
// stack (an empty SD card has no books), ESP-only services (SNTP, OTA flash, the battery ADC) and
// the settings' password obfuscation (mbedTLS). Each returns "nothing there" or "failed".
#include <AgentLink/Ota.h>
#include <BatteryMonitor.h>
#include <Epub.h>
#include <HalPowerHooks.h>
#include <KOReaderCredentialStore.h>
#include <ObfuscationUtils.h>
#include <TrustedTime.h>
#include <Xtc.h>
#include <Xtc/XtcParser.h>

#include <ctime>

#include "SimHost.h"
#include "agentlink/AgentLinkOta.h"

HalPowerHooks halPowerHooks;

// ---- Books ----------------------------------------------------------------------------------------
Epub::Epub(std::string filepath, const std::string& cacheDir) : filepath(std::move(filepath)) { (void)cacheDir; }
bool Epub::load(bool, bool) { return false; }
bool Epub::generateThumbBmp(int) const { return false; }
bool Epub::generateThumbBmpFromSource(int) { return false; }
bool Xtc::load() { return false; }
bool Xtc::generateThumbBmp(int) const { return false; }
xtc::XtcParser::XtcParser() = default;
xtc::XtcParser::~XtcParser() = default;

// ---- Battery: the sim's fixed 87 %, charging while USB power is on --------------------------------
BatteryMonitor::BatteryMonitor() {}
BatteryMonitor::BatteryMonitor(int8_t, float, int8_t) {}
uint16_t BatteryMonitor::readPercentage() const { return 87; }
bool BatteryMonitor::readPercentageChecked(uint16_t& out) const {
  out = 87;
  return true;
}
uint16_t BatteryMonitor::readMillivolts() const { return 4000; }
bool BatteryMonitor::isCharging() const { return sim::usbPower(); }
bool BatteryMonitor::isExternalPowerPresent(bool* known) const {
  if (known) *known = true;
  return sim::usbPower();
}

// ---- Time: no network, so the sim's clock is the trusted time ------------------------------------
namespace trustedtime {
void init() {}
void adopt(int64_t) {}
void note() {}
void startSync() {}
bool syncNow(uint32_t) { return false; }
int64_t trustedNow() { return static_cast<int64_t>(time(nullptr)); }
}  // namespace trustedtime

// ---- Settings secrets: stored as given ------------------------------------------------------------
namespace obfuscation {
String obfuscateToBase64(const std::string& plaintext) { return String(plaintext.c_str()); }
std::string deobfuscateFromBase64(const char* encoded, size_t, bool* ok, bool* tooLong) {
  if (ok) *ok = true;
  if (tooLong) *tooLong = false;
  return encoded ? encoded : "";
}
}  // namespace obfuscation

// ---- Firmware update: no second app slot, every write fails ---------------------------------------
namespace agentlinkota {
namespace {
class NoFlash final : public agentlink::OtaHal {
 public:
  agentlink::OtaResult begin(uint32_t) override { return agentlink::OtaResult::Unsupported; }
  agentlink::OtaResult write(const uint8_t*, size_t) override { return agentlink::OtaResult::Fail; }
  agentlink::OtaResult finish() override { return agentlink::OtaResult::Fail; }
  void abort() override {}
  const char* error() const override { return "sim: no app slot"; }
  agentlink::OtaPower power() override { return {}; }
  const char* blocker() override { return nullptr; }
  uint8_t* alloc(size_t len) override { return new uint8_t[len]; }
  void release(uint8_t* p) override { delete[] p; }
};
class NoAck final : public agentlink::FwAckSink {
 public:
  void fwAck(agentlink::FwStatus, uint32_t, const char*, uint32_t, uint8_t) override {}
};
}  // namespace
void begin() {}
agentlink::Ota& engine() {
  static NoFlash hal;
  static NoAck ack;
  static agentlink::Ota ota(hal, ack);
  return ota;
}
void tick() {}
void finalShown() {}
bool holdsAwake() { return false; }
void beforeSleep() {}
}  // namespace agentlinkota

// ---- Book progress (books are never open in the sim) -----------------------------------------------
const std::string& Epub::getCachePath() const { return cachePath; }
size_t Epub::getBookSize() const { return 0; }
int Epub::getSpineItemsCount() const { return 0; }
float Epub::calculateProgress(int, float) const { return 0; }
uint32_t Xtc::getPageCount() const { return 0; }
uint8_t Xtc::calculateProgress(uint32_t) const { return 0; }

// ---- KOReader sync (settings migration only; no network in the sim) ----------------------------------
void KOReaderCredentialStore::toJson(JsonDocument&) const {}
void KOReaderCredentialStore::setCredentials(const std::string&, const std::string&) {}
void KOReaderCredentialStore::setServerUrl(const std::string&) {}
void KOReaderCredentialStore::setServerType(KOReaderServerType) {}
void KOReaderCredentialStore::setMatchMethod(DocumentMatchMethod) {}
void KOReaderCredentialStore::setSendMetadata(bool) {}
void KOReaderCredentialStore::setSyncBehavior(KOReaderSyncBehavior) {}
void KOReaderCredentialStore::setCustomHeader(size_t, const std::string&, const std::string&) {}

// ---- uzlib's checksums: the device build drops them as unused (the firmware inflates raw deflate
// only); the host linker keeps tinflate.c's references, so they are here for real.
extern "C" uint32_t uzlib_adler32(const void* data, unsigned int length, uint32_t prev) {
  const auto* p = static_cast<const uint8_t*>(data);
  uint32_t a = prev & 0xffff, b = prev >> 16;
  for (unsigned int i = 0; i < length; ++i) {
    a = (a + p[i]) % 65521;
    b = (b + a) % 65521;
  }
  return (b << 16) | a;
}
extern "C" uint32_t uzlib_crc32(const void* data, unsigned int length, uint32_t crc) {
  const auto* p = static_cast<const uint8_t*>(data);
  for (unsigned int i = 0; i < length; ++i) {
    crc ^= p[i];
    for (int k = 0; k < 8; ++k) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1)));
  }
  return crc;
}

// ---- The BLE page turner: no radio in the sim; the light panel's remote tile reads it as absent.
#include <BlePageTurner.h>
namespace bleturner {
Status status() { return Status{}; }
bool switchOff() { return true; }
bool beforeScreenChange(uint32_t, bool) { return true; }
}  // namespace bleturner

// ---- SD card fonts: the agent screens use only the built-ins, so the UI font never fails over.
#include <TtfEpdFont.h>

#include "SdCardFontSystem.h"
SdCardFontSystem::SdCardFontSystem() = default;
SdCardFontSystem::~SdCardFontSystem() = default;
void SdCardFontSystem::recoverUiFont(GfxRenderer&) {}
SdCardFontSystem sdFontSystem;

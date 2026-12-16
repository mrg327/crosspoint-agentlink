#pragma once

#if defined(CROSSPOINT_AGENTLINK)
#include <AgentLink/Link.h>
#include <AgentLink/Transport.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>

#include "AgentLinkTransport.h"

namespace agentlinksvc {

// The AgentLink service without its hardware: which transport the link runs on, the link's life,
// Folio's settings and CMD:ALINK. The device (AgentLinkService.cpp) and the host simulator each
// give it their transports and settings store; agentlinksvc's functions run on the core that
// core() returns.
class AgentLinkCore {
 public:
  using ConfigFn = agentlink::LinkConfig (*)();
  static constexpr size_t MAX_TRANSPORTS = 2;

  // `transports`: USB first. The list, store and config function outlive the core.
  AgentLinkCore(ITransport* const* transports, size_t count, ISettingsStore& store, ConfigFn config);

  // The saved mode and settings, then the day's state (agentday).
  void begin();
  bool tick(bool usbPower, agentlink::Link::LineFn lineFn, void* lineCtx);
  void stop();
  void beforeSleep();
  // Frees the link if it runs on `kind`.
  void dropLink(agentlink::Transport kind, const char* why);

  agentlink::Link* link() { return link_.get(); }
  agentlink::Transport transport() const;
  bool stopped() const { return stopped_; }
  bool usbHost() const { return usbHost_; }
  uint8_t waitingCount() const { return waiting_.load(); }
  const char* lastHost() const { return lastHost_; }

  void setMode(agentlink::TransportMode m);
  agentlink::TransportMode mode() const { return mode_; }
  void describe(char* out, size_t cap) const;
  bool command(const char* verbAndArgs);

  bool pipsOn() const { return pips_; }
  void setPips(bool on);
  uint8_t glowMode() const { return glow_; }
  void setGlow(uint8_t mode);
  bool deskOn() const { return desk_; }
  void setDesk(bool on);
  uint8_t funMode() const { return fun_; }
  void setFun(uint8_t mode);
  bool homeOn() const { return home_; }
  void setHome(bool on);

  bool knowsPc() const;
  bool busy() const;
  bool holdsCpu() const;
  void setTyping(bool on) { typing_ = on; }
  void noteInput(uint32_t nowMs) { lastInput_ = nowMs; }

 private:
  LinkView view() const;
  void freeLink(const char* why);
  void allocLink(ITransport& t);
  void saveSetting(const char* key, uint8_t v);

  ITransport* const* transports_;
  size_t count_;
  ISettingsStore& store_;
  ConfigFn config_;
  bool hasBle_ = false;

  std::unique_ptr<agentlink::Link> link_;
  ITransport* via_ = nullptr;  // the transport link_ runs on
  std::atomic<uint8_t> waiting_{0};
  unsigned long lastAllocFail_ = 0;
  bool allocFailed_ = false;
  bool stopped_ = false;
  bool sleeping_ = false;
  bool usbHost_ = false;    // the USB transport's host at the last tick
  bool typing_ = false;     // setTyping()
  bool otaBooted_ = false;  // agentlinkota::begin() ran
  uint32_t lastInput_ = 0;  // noteInput(); reset when a link comes up
  agentlink::TransportMode mode_;
  agentlink::Transport chosen_ = agentlink::Transport::None;
  bool pips_ = true;
  uint8_t glow_ = 1;  // agentui::GLOW_REQUESTS
  uint8_t fun_ = 2;   // Blot and the Colophon
  bool home_ = true;
  bool desk_ = false;
  char lastHost_[33] = {};
};

// The platform's core: defined by AgentLinkService.cpp on the device, by the sim's own file there.
AgentLinkCore& core();

// The link's config fields shared by every platform; the caller sets fw and uid.
agentlink::LinkConfig baseConfig();

// Settings in Preferences under one NVS namespace.
class PrefsSettingsStore final : public ISettingsStore {
 public:
  explicit PrefsSettingsStore(const char* ns) : ns_(ns) {}
  uint8_t getU8(const char* key, uint8_t def) override;
  void putU8(const char* key, uint8_t v) override;
  void remove(const char* key) override;

 private:
  const char* ns_;
};

}  // namespace agentlinksvc
#endif

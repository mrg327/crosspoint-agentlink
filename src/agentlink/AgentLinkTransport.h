#pragma once

#if defined(CROSSPOINT_AGENTLINK)
#include <AgentLink/Link.h>
#include <AgentLink/LinkPower.h>
#include <AgentLink/Transport.h>

#include <cstddef>
#include <cstdint>

// The parts of the AgentLink service that differ between the device and the host simulator: the
// transports a link may run on, and where its settings are kept. AgentLinkCore holds everything
// else, so the sim runs the device's own link policy.
namespace agentlinksvc {

// The link as the core holds it, for a transport deciding what it may do.
struct LinkView {
  agentlink::Transport via = agentlink::Transport::None;  // None: no link
  bool linked = false;                                    // the host welcomed it
};

// What the core should do with the link on this transport, once the transports are steered.
enum class LinkStep : uint8_t { Keep, Free, Alloc };

// One transport. AgentLinkCore calls these in its tick, in the order of its transport list; USB
// comes before BLE, whose sense() reads the USB fields already set.
class ITransport {
 public:
  virtual agentlink::Transport kind() const = 0;
  // Fills this transport's fields of the pick inputs.
  virtual void sense(unsigned long now, bool usbPower, LinkView link, agentlink::TransportInputs& in) = 0;
  // Starts, stops or steps the transport for the chosen one (`want`).
  virtual void steer(unsigned long /*now*/, agentlink::Transport /*want*/, const agentlink::TransportInputs& /*in*/) {}
  // After every steer(): whether the link on this transport goes or comes.
  virtual LinkStep linkStep(agentlink::Transport want, bool hasLink) const = 0;
  // The log reason when linkStep() frees the link.
  virtual const char* goneReason() const { return "transport gone"; }
  // The port for a new link; valid until the next call.
  virtual agentlink::LinkPort& openPort() = 0;
  // After the link read its input (or each tick without a link).
  virtual void afterLinkRead(unsigned long /*now*/, LinkView /*link*/) {}
  // The link on this transport, after its tick: whether the radio may idle.
  virtual void settle(const agentlink::StandbyInputs& /*in*/) {}
  // A link (on any transport) was freed.
  virtual void linkFreed() {}
  // USB Drive or sleep: the transport stops until the reboot.
  virtual void shutdown(const char* /*why*/) {}
  virtual bool pairingActive() const { return false; }
  // A peer this transport can reach without a new pairing.
  virtual bool knowsPeer() const { return false; }
  // CMD:ALINK status fragments: after the mode name, and after "ble " (only a BLE transport).
  virtual const char* modeNote() const { return ""; }
  virtual void describeRadio(char* /*out*/, size_t /*cap*/) const {}

 protected:
  ~ITransport() = default;
};

// Small settings, by key. The device and the sim keep them in Preferences (NVS).
class ISettingsStore {
 public:
  // `def` when the key, or the whole store, was never written.
  virtual uint8_t getU8(const char* key, uint8_t def) = 0;
  virtual void putU8(const char* key, uint8_t v) = 0;
  virtual void remove(const char* key) = 0;

 protected:
  ~ISettingsStore() = default;
};

}  // namespace agentlinksvc
#endif

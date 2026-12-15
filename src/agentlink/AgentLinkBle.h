#pragma once

#if defined(CROSSPOINT_AGENTLINK) && defined(CROSSPOINT_AGENTLINK_BLE)
#include <AgentLink/Link.h>

#include <cstddef>
#include <cstdint>

// The AgentLink GATT peripheral (core protocol/transport/ble.md) over NimBLE-Arduino: service
// a9e1f000-…, rx a9e1f001 (write without response), tx a9e1f002 (notify), advertised as
// "AgentLink-XXXX" with the service UUID. LE Secure Connections with the passkey on the reader,
// bonded; nothing goes either way until the link is encrypted and authenticated.
//
// Everything here runs on the main loop task. NimBLE's callbacks run on its host task and only
// touch atomics and the message ring (under a mutex).
namespace agentlinkble {

// Starts the stack, the GATT server and advertising. Blocks until the controller syncs (a few
// hundred ms). False when the stack or the buffers could not be had.
bool begin();
// Stops the stack and frees its memory; the bonds stay in NVS.
void end();
bool running();
// Advertising (fast for 30 s after a start or a disconnect, then slow) and the event log.
void tick(uint32_t nowMs);

// A central holds the one connection (linked, pairing or about to subscribe).
bool connected();
// A central is connected, subscribed to tx, and the link is encrypted with an authenticated key.
bool ready();
// The connection interval in force (1.25 ms units); 0 without a connection.
uint16_t interval();
// One whole message, cut into fragments of the connection's MTU. Waits up to 1 s for room.
bool send(const uint8_t* msg, size_t len);
// The oldest whole message received, or 0.
size_t readMessage(uint8_t* buf, size_t cap);
// Whether a message was lost (broken reassembly, full queue) since the last call.
bool takeLoss();
// How many firmware chunks the receive ring holds: the update window this link announces.
size_t otaWindow();
// A firmware update runs (true): ask the central for the 7.5 ms interval, then 15-30 ms again with
// the 4 s supervision timeout (false). Never asked while the link's encryption is starting.
void setBulk(bool on);
// The reader is idle (true): ask for the slow standby parameters (60-75 ms, latency 4, 5 s timeout);
// false asks for the interactive ones. An update (setBulk) overrides standby. Main loop only.
void setStandby(bool on);
// Drop the connected central, if any; advertising restarts (fast) on the next tick.
void dropCentral();

struct Pairing {
  bool active = false;
  uint32_t passkey = 0;
  uint32_t seq = 0;    // bumped by each new passkey
  uint32_t ageMs = 0;  // since this passkey was made
};
Pairing pairing();
// Back on the pairing screen: drop the central and pause advertising for 30 s. Closes the window.
void cancelPairing();
// For 2 min a PC the reader holds a bond for may pair again (a new passkey replaces the bond).
// Outside it such a pairing is refused at once and the bond kept: only a PC with no bond here gets
// the passkey screen without it. Opened by CMD:ALINK PAIR and the Bluetooth tile; `why` is logged.
void openPairWindow(const char* why);
// The same, quietly, called on every pass while the Agents screen waits for the PC: the window lasts
// as long as the screen plus 2 min. Logs only when the window was closed.
void holdPairWindow(const char* why);
bool pairWindowOpen();
// Forgets the bond of the last paired PC (test hook).
bool forgetPeer();
// The store holds a bond. Read while the stack is up; with it down, what was read last.
bool hasBond();

const char* name();
uint32_t reconnects();

// The link's port over this peripheral: whole envelopes, no COBS.
class BlePort final : public agentlink::LinkPort {
 public:
  size_t read(uint8_t* buf, size_t cap) override { return readMessage(buf, cap); }
  void write(const uint8_t* data, size_t len) override { sent = send(data, len); }
  bool messageFramed() const override { return true; }
  bool takeLoss() override { return agentlinkble::takeLoss(); }
  bool lastWriteOk() const override { return sent; }

 private:
  bool sent = true;
};

}  // namespace agentlinkble
#endif

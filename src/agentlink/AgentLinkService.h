#pragma once

#if defined(CROSSPOINT_AGENTLINK)
#include <AgentLink/Link.h>
#include <AgentLink/Transport.h>

#include <cstddef>
#include <cstdint>

// The AgentLink desk link over USB Serial/JTAG or, on builds with CROSSPOINT_AGENTLINK_BLE, over
// BLE. USB while a USB host is there, BLE otherwise (agentlink::pickTransport). The link exists
// only while its transport is up: a USB host, or a paired BLE central subscribed to tx. Taking it
// allocates the link (~16 KB), losing it frees it. One link at a time; the screens see nullptr
// between two. Everything here runs on the main loop task except waitingCount(), which the render
// task reads, and releaseRadio(), which the page turner's start task calls.
namespace agentlinksvc {

// Before Serial.begin(): room in the USB RX queue for a whole snapshot frame.
void setupSerial();

// Once per main loop pass. While the USB link exists it owns serial input and hands text lines (the
// CMD: test hooks) to `lineFn`; returns whether it did, so the caller skips its own serial read.
// `usbPower` is the board's USB detect; S3 boards ignore it and watch the USB host instead.
bool tick(bool usbPower, agentlink::Link::LineFn lineFn, void* lineCtx);

// USB Drive took the USB PHY: free the link (and the radio) until the reboot that ends USB Drive.
void stop();
// On the way to deep sleep: no radio while the reader sleeps.
void beforeSleep();
// USB Drive has the USB PHY (stop() was called): no firmware update now.
bool usbDriveActive();

// nullptr while no transport is up (or after an allocation failure).
agentlink::Link* link();
agentlink::Transport transport();

// Requests waiting on the PC; safe from any task.
uint8_t waitingCount();

// The transport rule: auto (the build default, CROSSPOINT_AGENTLINK_TRANSPORT) or forced by the
// CMD:ALINK test hook.
void setMode(agentlink::TransportMode mode);
agentlink::TransportMode mode();
// One status line for CMD:ALINK STATUS.
void describe(char* out, size_t cap);
// A CMD:ALINK verb that main.cpp does not handle itself, upper-cased and trimmed. DUMP prints the
// link's model on the serial console: a line for the link, one per session and request, one for
// usage and one for the graph. DAY prints the day's ledger. AGE <n> sets Blot's age in days. False
// for a verb it does not know (main.cpp then answers ALINK_ERR).
bool command(const char* verbAndArgs);

// Folio's settings (docs/agentlink/overhaul/PLAN.md 7.1, 7.11), kept in NVS namespace "alink":
// the pips over a book page (on by default), the frontlight's glow (agentui::GLOW_OFF, _REQUESTS,
// _ALL; requests by default) and Desk mode (off by default). Set by CMD:ALINK PIPS 0|1, GLOW 0|1|2,
// DESK 0|1, the Legend's last page and the Deck's pin.
bool pipsOn();
void setPips(bool on);
uint8_t glowMode();
void setGlow(uint8_t mode);
bool deskOn();
void setDesk(bool on);
// The fun (docs/agentlink/overhaul/FUN.md), key "fun": 0 off, 1 Blot on the quiet Deck, 2 (the
// default) Blot and the Colophon as the sleep screen. Set by CMD:ALINK FUN 0|1|2 and the Legend's
// last page.
uint8_t funMode();
void setFun(uint8_t mode);
// Home (docs/agentlink/overhaul/HOME.md), key "home": 1 (the default) Folio's Home, shared by the
// agents and the book; 0 the classic one with its Agents row. Set by CMD:ALINK HOME 0|1 and the
// Legend's last page; the Home in front follows on its next loop pass.
bool homeOn();
void setHome(bool on);
// Bluetooth is switched off (the radio's master switch) and no USB host is on the cable: no link can
// come up until one of the two changes. Always false in a build without BLE.
bool radioOff();
// A PC is known: one linked since boot, or a bond in the BLE store. Home tells "never paired" from
// "the PC is not there" by it.
bool knowsPc();

// The agentlink radio is up.
bool radioUp();
// A BLE central holds the connection, and its interval in force (1.25 ms units; 0 without one).
bool bleConnected();
uint16_t bleInterval();
// A USB host was on the port at the last tick (the S3's SOF watchdog; the C3's USB detect).
bool usbHostPresent();
// The link has something more urgent than a late power span: the keyboard is open or an update runs.
bool busy();
// Keep 240 MHz: the keyboard is open, a USB host is there, or a pairing runs. An idle link, radio
// up or not, lets the loop drop to 80 MHz: the radio runs on the 80 MHz APB, which the switch
// keeps. An update holds the CPU through agentlinkota::holdsAwake(), a paint through the render
// task's HalPowerManager::Lock.
bool holdsCpu();
// The keyboard screen is open: strokes and repaints at full speed, the loop at 10 ms.
void setTyping(bool on);
// A user input happened (a button or touch): an idle BLE link goes back to the interactive parameters.
void noteInput(uint32_t nowMs);
// The page turner's start task, right before its stack comes up: asks agentlink BLE to give the
// radio back. True once it has (or never had it).
bool releaseRadio();
// Main loop, right before a page turner start on the main loop itself (its settings screen): stops
// agentlink BLE now, since releaseRadio() would wait for a main loop pass that cannot come.
void yieldRadio();

struct Pairing {
  bool active = false;
  uint32_t passkey = 0;
  uint32_t seq = 0;
  uint32_t ageMs = 0;     // since this passkey was made
  const char* host = "";  // the last PC linked since boot, if any
};
Pairing pairing();
void cancelPairing();
// Forgets the last paired PC's bond (CMD:ALINK UNPAIR).
bool forgetPeer();
// Lets a PC the reader holds a bond for pair again for 2 min (CMD:ALINK PAIR); false without BLE.
bool openPairWindow(const char* why);
// Called on every pass while the Agents screen shows no link: the window stays open as long as the
// screen does, plus 2 min.
void holdPairWindow();

// The Bluetooth switch (SETTINGS.ble.enabled, the panel's tile) was flipped. In a BLE build it is the
// radio's master switch: off, no agentlink BLE (tick reads it) and no page turner; on opens the pair
// window. Nothing without BLE.
void bluetoothSwitched(bool on);
// Once, after the settings are loaded: an existing reader whose switch was off (the page turner's
// default) comes up with it on, so its BLE link does not drop with the update. An NVS flag in the
// "alink" namespace keeps a later choice of off.
void migrateBluetooth();

}  // namespace agentlinksvc
#endif

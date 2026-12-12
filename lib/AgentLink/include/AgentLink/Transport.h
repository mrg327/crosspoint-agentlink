#pragma once

#include <cstdint>

// Which transport carries the link (docs/agentlink/MVP.md, "BLE"). Pure, so the host tests run it.
namespace agentlink {

enum class Transport : uint8_t { None, Usb, Ble };
// Auto: USB while a USB host is there, else BLE. Usb / Ble: forced (the CMD:ALINK test hooks or
// the CROSSPOINT_AGENTLINK_TRANSPORT build default).
enum class TransportMode : uint8_t { Auto = 0, Usb = 1, Ble = 2 };

struct TransportInputs {
  TransportMode mode = TransportMode::Auto;
  bool stopped = false;    // USB Drive took the USB PHY: nothing until the reboot
  bool usbHost = false;    // a USB host sends SOF (debounced)
  bool usbSilent = false;  // auto: that host has not welcomed the link for a while (UsbFallback)
  bool bleCompiled = false;
  bool sleeping = false;      // on the way to deep sleep
  bool wifiOn = false;        // Wi-Fi and BLE never run together
  bool pageTurner = false;    // the page turner holds the radio, starts it, stops it or asked for it
  bool bleUp = false;         // the agentlink BLE stack is already running
  bool heapFits = false;      // the internal heap has room for the stack (RadioPolicy's profile)
  bool bluetoothOff = false;  // the user's Bluetooth switch (the panel's tile) is off: no radio at all
};

constexpr bool bleAllowed(const TransportInputs& in) {
  return in.bleCompiled && !in.bluetoothOff && !in.stopped && !in.sleeping && !in.wifiOn && !in.pageTurner &&
         (in.bleUp || in.heapFits);
}

constexpr Transport pickTransport(const TransportInputs& in) {
  if (in.stopped) return Transport::None;
  switch (in.mode) {
    case TransportMode::Usb:
      return in.usbHost ? Transport::Usb : Transport::None;
    case TransportMode::Ble:
      return bleAllowed(in) ? Transport::Ble : Transport::None;
    case TransportMode::Auto:
      break;
  }
  // A host that never welcomes (the daemon's USB off, a charger that enumerates) gives way to BLE,
  // but only when BLE can run: a USB link that might still answer beats none.
  if (in.usbHost && !(in.usbSilent && bleAllowed(in))) return Transport::Usb;
  return bleAllowed(in) ? Transport::Ble : Transport::None;
}

// Auto mode's fallback from a USB host nobody answers on. The reader runs one transport at a time
// and the daemon sends nothing on USB until the device says hello, so USB cannot be watched from
// BLE: it is tried again instead. A USB link with no welcome for USB_WELCOME_MS falls back to BLE;
// after USB_RETRY_MS on BLE with no central connected, USB gets another USB_WELCOME_MS. A connected
// central (linked or pairing) keeps BLE until it goes. Unplugging, or leaving auto, starts over.
constexpr uint32_t USB_WELCOME_MS = 15000;
constexpr uint32_t USB_RETRY_MS = 60000;

class UsbFallback {
 public:
  // Once per pass, before pickTransport. `onUsb`: the link exists on USB; `usbLinked`: it is
  // welcomed; `bleBusy`: a central holds the BLE connection. Returns TransportInputs::usbSilent.
  bool update(const uint32_t nowMs, const bool autoMode, const bool usbHost, const bool onUsb, const bool usbLinked,
              const bool bleBusy) {
    if (!autoMode || !usbHost) {
      silent = false;
      timing = false;
      return false;
    }
    if (silent) {
      // USB kept anyway (BLE could not run) and a daemon answered there after all.
      if (onUsb && usbLinked) {
        silent = false;
      } else if (bleBusy) {
        since = nowMs;
      } else if (nowMs - since >= USB_RETRY_MS) {
        silent = false;
      }
      return silent;
    }
    if (!onUsb || usbLinked) {
      timing = false;
      return false;
    }
    if (!timing) {
      timing = true;
      since = nowMs;
    } else if (nowMs - since >= USB_WELCOME_MS) {
      silent = true;
      timing = false;
      since = nowMs;
    }
    return silent;
  }
  bool silentNow() const { return silent; }

 private:
  bool silent = false;
  bool timing = false;
  uint32_t since = 0;
};

constexpr const char* transportName(const Transport t) {
  return t == Transport::Usb ? "usb" : t == Transport::Ble ? "ble" : "none";
}

}  // namespace agentlink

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
  bool stopped = false;  // USB Drive took the USB PHY: nothing until the reboot
  bool usbHost = false;  // a USB host sends SOF (debounced)
  bool bleCompiled = false;
  bool sleeping = false;    // on the way to deep sleep
  bool wifiOn = false;      // Wi-Fi and BLE never run together
  bool pageTurner = false;  // the page turner holds the radio, starts it, stops it or asked for it
  bool bleUp = false;       // the agentlink BLE stack is already running
  bool heapFits = false;    // the internal heap has room for the stack (RadioPolicy's profile)
};

constexpr bool bleAllowed(const TransportInputs& in) {
  return in.bleCompiled && !in.stopped && !in.sleeping && !in.wifiOn && !in.pageTurner && (in.bleUp || in.heapFits);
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
  if (in.usbHost) return Transport::Usb;
  return bleAllowed(in) ? Transport::Ble : Transport::None;
}

constexpr const char* transportName(const Transport t) {
  return t == Transport::Usb ? "usb" : t == Transport::Ble ? "ble" : "none";
}

}  // namespace agentlink

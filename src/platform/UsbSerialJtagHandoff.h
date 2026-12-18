#pragma once

// Releases the ESP32-S3 USB-OTG PHY and reconnects the hardware USB
// Serial/JTAG peripheral before a normal application restart. No-op on targets
// that do not enable the USB Drive capability (FREEINK_CAP_USB_MSC).
void handoffUsbOtgToSerialJtag();

// Runs the same handoff at boot if the PHY is still on USB-OTG. That select
// lives in RTC registers, which survive a reset or deep sleep that skipped the
// handoff (for example a panic or USB reset during USB Drive); otherwise the
// reader may show no USB device until the cable is replugged.
void reclaimUsbPhyAfterReset();

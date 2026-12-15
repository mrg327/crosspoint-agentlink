# arduino_tinyusb (vendored)

Arduino's TinyUSB component, for cores rebuilt with `custom_sdkconfig`. ESP-IDF has no
`arduino_tinyusb`: Espressif's lib builder adds it to the prebuilt core, so a rebuilt core has no
TinyUSB and no USB Drive (`USBMSC`). ESP-IDF picks up this project's `components/` on a rebuild.

- `CMakeLists.txt`, `Kconfig.projbuild`, `include/`: esp32-arduino-lib-builder `ee57070`, the commit
  in the prebuilt core's `versions.txt` (`framework-arduinoespressif32-libs/esp32s3`).
- `tinyusb/`: hathach/tinyusb `53f8c53c2`, the same file's TinyUSB commit; `src/` and `LICENSE` only,
  with `src/portable/` cut to `synopsys/dwc2` (the ESP32-S2/S3/P4 port, the only one built).

Licenses: TinyUSB is MIT (`tinyusb/LICENSE`); `include/tusb_config.h` is MIT (its header). The lib
builder's `CMakeLists.txt` and `Kconfig.projbuild` carry no header and the lib builder repository
states no license; treat them as Espressif's, under the same terms as Arduino-ESP32 they ship with.

Local changes:

- `Kconfig.projbuild`: `TINYUSB_ENABLED` defaults to `n`. An env turns it on with
  `CONFIG_TINYUSB_ENABLED=y` (`env:agentlink-x4pro`); other rebuilt cores stay as they were.
- `CMakeLists.txt`: no `tinyusb/hw/bsp/` include (not vendored; nothing built includes a board header).
- `.clang-format`: formatting off, so `bin/clang-format-fix` leaves the copy byte-for-byte.

`env:agentlink-x4pro` turns on MSC only (the prebuilt core's full class set cost 33 KB of internal
RAM). `scripts/patch_pioarduino_cache.py` hashes this directory into the rebuilt core's cache key,
so an edit here rebuilds the core.

To update: take the two commits from a newer prebuilt core's `versions.txt` and repeat the above.

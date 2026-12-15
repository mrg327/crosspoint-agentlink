# Power on the X4 Pro: where the battery goes

Research for the AgentLink build (`agentlink-x4pro`), December 2026. The question: the battery went
from 100 % to 90 % in a day of what felt like light use. Nothing here was measured on the reader:
the currents are datasheet figures and the firmware facts are read from the code. The
[measurement plan](#measurement-plan) is how to replace the estimates with numbers.

**The short answer.** The reader never sleeps in any sense while the BLE link is up: the CPU stays
at 240 MHz, the radio's clocks stay on, the main loop runs 100 times a second, and with Time to
Sleep at Never nothing ends it. That floor is about 50 mA (40-65 mA), or 4-6 % of the 1100 mAh cell
per hour. Ten percent is about two hours of it. The keyboard session, the refreshes and the logs
are small beside it. The day did not cost more only because the cable was in for much of it.

## Budget

The cell is 1100 mAh ([CNX Software][cnx], [Liliputing][lili]), so 1 % is 11 mAh. All currents are
at 3.3 V and typical unless said; the regulator's loss between the cell and 3.3 V is not counted.

| Part | State | Current | Source |
| --- | --- | --- | --- |
| ESP32-S3 | 240 MHz, both cores idle (WAITI), radio off | 32.9 mA (peripheral clocks off) to 47.6 mA (all on) | [datasheet][s3ds] table 5-9 |
| | 80 MHz, both cores idle | 22.0 to 36.1 mA | same |
| | 240 MHz, one core busy | 51.2 to 65.9 mA | same |
| | BLE receive / transmit at +9 dBm (peak) | 93 mA / 193 mA | [datasheet][s3ds] table 5-8 |
| | light sleep, chip only | 0.24 mA | [datasheet][s3ds] table 5-10 |
| | light sleep with a BLE link, main crystal kept on | 3.3 mA | [Espressif NimBLE power_save][psave] |
| | light sleep with a BLE link, 32 kHz crystal | 0.23 mA | same |
| | BLE modem sleep only (CPU awake) | 17.9 mA | same |
| | deep sleep | 7-8 µA | [datasheet][s3ds] table 5-10 |
| PSRAM (8 MB) | in light sleep | +0.14 mA | [datasheet][s3ds] table 5-10, note 1 |
| GT911 touch | normal mode (scanning, touched) | 8 mA (14.5 max) | [GT911 datasheet][gt911] |
| | green mode (40 ms scan, after 0-15 s untouched, by its config) | 3.3 mA | same |
| | doze / sleep (by command; a pulse on INT wakes it) | 0.78 mA / 70-120 µA | same |
| Panel (SSD1677, 800 x 480) | during a refresh | about 10-15 mA for the refresh time | 13 mA typical on a 4.26" panel of the same class ([Waveshare][ws426]); not this panel's own figure |
| | refresh time: full / fast | about 1.8 s / 0.5 s here | the driver's own notes (`Ssd1677Driver.cpp`); a bare 800 x 480 SSD1677 panel is sold as 3.5 s / 1.5 s / 0.42 s full / fast / partial ([vendor listing][gd426]) |
| | analog supply left on between refreshes | not found; expect about 1 mA or more | to measure |
| Frontlight | on | not found; tens of mA at mid brightness is usual | to measure |

**One refresh.** A fast refresh is about (13 mA panel + 25 mA of CPU above idle) x 0.5 s = 19 mAs,
or 0.005 mAh; a full one about 0.02 mAh. A hundred fast refreshes are 0.5 mAh, under 0.05 % of the
cell.

**The radio's duty.** A connected peripheral must listen at every connection event unless it has
peripheral latency: with latency L it may skip L events in a row while it has nothing to send, so
its radio wakes every interval x (L + 1) ([TI][tilat]). Silicon Labs' worked example: at 75 ms,
latency 5 takes the link's own average from 230 µA to 140 µA ([Silicon Labs][slabs]). Each event
here costs about a millisecond of receive at 93 mA, so:

| Parameters | Radio wakes | Extra current for the events |
| --- | --- | --- |
| 15 ms, latency 0 | 67 /s | about 6 mA |
| 30 ms, latency 0 (the slowest the reader asks for today) | 33 /s | about 3 mA |
| 60-75 ms, latency 12 (the StopWatch at rest) | about 1 /s | about 0.1 mA |

The events themselves are a small part of today's floor. The interval matters far more once the
chip can sleep between events: at 30 ms with latency 0 it would wake 33 times a second and never
reach the 3.3 mA figure.

## Today's firmware

Read from `feat/agentlink-mvp` at 1b7b7f02.

| Question | Today | Where |
| --- | --- | --- |
| Automatic light sleep, DFS (`esp_pm`) | Off, and cannot be turned on from the sketch: `CONFIG_PM_ENABLE` is not set in the prebuilt Arduino core the X4 Pro uses, and there is no `CONFIG_FREERTOS_USE_TICKLESS_IDLE` (tick 1000 Hz) | `env:x4pro` extends `base` with no `custom_sdkconfig` (it needs the prebuilt TinyUSB for USB Drive); the core's `sdkconfig` |
| BLE modem sleep | Off: `# CONFIG_BT_CTRL_MODEM_SLEEP is not set`. The controller's clocks stay on between events | the core's `sdkconfig` |
| CPU frequency | 240 MHz. The firmware's own power saving drops to 80 MHz on PSRAM boards after 3 s idle, but never while the BLE radio runs | `HalPowerManager::LOW_POWER_FREQ`, `IDLE_POWER_SAVING_MS`; `agentlinksvc::holdsCpu()` returns `agentlinkble::running()`, and `loop()` skips `setPowerSaving(true)` while it holds |
| Main-loop delay | 10 ms while BLE runs (100 passes a second); 50 ms in 10 ms slices only in the power-saving branch, which BLE excludes | end of `loop()` in `src/main.cpp` |
| Touch polling | Every pass: one I2C read of the GT911 status register (0x814E), so 100 Hz. Not gated on the INT pin (`FREEINK_GT911_INT_WAKE` is 0). The controller is never told to sleep while the reader is awake | `InputManager::pollGt911`, `BoardConfig.h` |
| BLE parameters | The reader asks for 15-30 ms, latency 0, 4 s timeout once the link is encrypted; 7.5 ms during an update. Advertising 100-150 ms for 30 s, then 1-1.5 s | `AgentLinkBle.cpp` (`CONN_ITVL_*`, `BULK_ITVL`, `*_ADV_*`) |
| TX power | The core's default, +9 dBm; never lowered | the core's `sdkconfig` (`BT_CTRL_DFT_TX_POWER_LEVEL_P9`) |
| Sleep | Deep sleep after Time to Sleep; Never means never. The Agents screens block it only while a request waits | `loop()`, `CrossPointSettings::getSleepTimeoutMs`, MVP.md "Panel updates" |
| Panel between paints | Left with its clock and analog supply on after a paint. It is powered down after 30 s without input only on screens that block auto-sleep, so not on the Agents screens unless a request waits | `idleDisplayWhileAwake()`, `Ssd1677Driver::refresh` (`_isScreenOn`) |
| Logs | `LOG_LEVEL=2`; MEM lines every 10 s only while a USB host has the port open; `[SSD1677] ... refresh` through the ROM printf on every paint | `platformio.ini` (`env:x4pro`), `loop()`, `Ssd1677Driver.cpp` |
| Battery | CW2017 gauge (percent and millivolts); charging is the charger's STAT pin, GPIO21, high while charging. No VBUS sense: "USB connected" is inferred from charging, and reads false once the cell is full | `BoardConfig.h` (`XTEINK_X4_PRO`), `HalGPIO::isUsbConnected` |

The StopWatch had the same floor on the same chip (105 mA linked with its display, about 25 %/h) and
fixed it in commit 2401679 (issue 20261123-d569, its `FIRMWARE.md` §4): `CONFIG_PM_ENABLE`,
tickless idle, BLE modem sleep mode 1 on the main crystal kept powered in light sleep, a PM lock
held while the display is on, no light sleep while USB Serial/JTAG is attached
(`CONFIG_USJ_NO_AUTO_LS_ON_CONNECTION`), and at rest a request for 60-75 ms with peripheral latency
12 and a 5 s timeout, back to the central's own interval on wake. It was not yet measured there. Its
`POWER.md` (core, `docs/design/POWER.md`) is the model for the report and the fit below.

## Today's 10 %

10 % is 110 mAh. The estimate of the floor, linked and idle on battery:

| Cause | Current | Share of the drain |
| --- | --- | --- |
| CPU and radio clocks awake at 240 MHz, never sleeping | about 40 mA (33-48) | about 75-80 % |
| BLE connection events at 15-30 ms, latency 0 | 3-6 mA | about 8 % |
| GT911 scanning (green or normal mode), polled at 100 Hz | 3-8 mA | about 10 % |
| Panel supply left on, PSRAM, gauge, regulator | 1-3 mA | about 4 % |
| Keyboard session: about 150 refreshes and 300 strokes | about 1-2 mAh in all | about 1 % |
| Logs, the 60 s ping, screenshots | under 0.1 mA on battery | about 0 % |
| **Floor** | **about 50 mA (40-65)** | 4.5 %/h (3.6-6) |

So 110 mAh is 1.7 to 2.8 hours on battery. Three things follow:

- **It was not the use.** Typing, screenshots and logs together are about a percent of the drain.
  Serial logging costs nothing on battery: with no host the writes are dropped, and with a host the
  cable is charging. The time awake is what costs.
- **The cable hid the rest.** A whole day at this floor would be 40 % or more. The cable was in for
  most of the day, the charger held the cell up, and the 10 % is the part of the day spent away
  from it. Once full, the charger's STAT pin reads "not charging" with the cable still in, so the
  reader cannot tell this state from battery.
- **Two unknowns could add to it.** The frontlight, if it was on, and the panel's supply left on
  between paints. Neither is in a datasheet found here.

The gauge is also a caveat: the CW2017 reports a modelled percent in whole points, and the first
points below a full charge often go faster than the rest. Only a slope over hours says what the
current is.

## Changes

Ranked by gain. None is made here.

| # | Change | Gain (linked, idle) | Effort and risk |
| --- | --- | --- | --- |
| 1 | **Light sleep with the link up**, as the StopWatch did: PM, tickless idle, BLE modem sleep on the main crystal, a PM lock while painting (the SDK already takes one: `DisplayPmLock`), no light sleep with USB attached | Floor from about 50 mA to about 5-10 mA: 4-6 times the battery life linked. 3.3 mA is the chip's share ([Espressif][psave]) | High. The X4 Pro uses the prebuilt core for TinyUSB, and these are core build options: the env needs a rebuilt core that keeps TinyUSB, or USB Drive moves (done: `components/arduino_tinyusb`). Risks: USB Serial/JTAG drops in light sleep ([Espressif][usj]), flash and PSRAM leakage settings, the I2C and SDMMC drivers across a sleep. Useless without #2 and #3 |
| 2 | **Standby link parameters**: after N seconds with no request waiting and no touch, ask for 60-75 ms with peripheral latency 12 and a 5 s timeout; back to 15-30 ms, latency 0 on a touch, an open keyboard or a request. The StopWatch's figures, inside Apple's limits (the strictest common ones): max x (latency + 1) <= 2 s, timeout > 3 x that | 3-6 mA today (about 8 %); required for #1 | Low. `AgentLinkBle.cpp` already asks for parameters and handles refusal for the update interval. A request then arrives up to 1 s late; the reader can still send at any event. A long reply takes longer to arrive: switch back first |
| 3 | **An idle loop that waits**: with nothing to do, block on the link's queue, the touch INT pin and the buttons instead of polling every 10 ms. Touch read only when INT is low (`FREEINK_GT911_INT_WAKE` is the SDK's opt-in for this), and the GT911 put to doze or sleep while the panel shows a screen with nothing to tap | 2-5 mA of touch today; required for #1 (100 wakes a second would undo it) | Medium. Input paths are shared with the reader; the SDK has host tests for INT wake |
| 4 | **A sleep policy for the link**: keep Time to Sleep finite outside test runs, and add a build or setting for "stay linked" that means #1-#3 rather than Never. With no daemon for 10 minutes, stop the radio (today advertising alone holds 240 MHz for ever) and let the normal deep sleep apply | The whole floor in those hours: deep sleep is under 0.1 mA | Low. The reader then needs the power key to come back, and reconnects in a few seconds |
| 5 | **80 MHz while idle with BLE up**: let `setPowerSaving(true)` run on PSRAM boards while the radio is up. 240 to 80 MHz keeps the 80 MHz bus clock the radio uses | About 11 mA (22 % of the floor) | Low to medium, a few lines. To check: the link survives the switches, and USB CDC, which the screenshot hook already says flaps at the low clock |
| 6 | **Power the panel down when idle** on the Agents screens too: `display.controllerIdle()` 30 s after the last paint, whatever the screen | Unknown, about 1 mA or more | Low: the call exists and the next paint wakes the panel |
| 7 | Lower TX power (+9 to 0 dBm), fewer logs, a longer ping | Under 1 % each | Low, but little to gain. Keep the logs while developing |

In order of doing: 5 and 6 first (small, safe, measurable in a day), then 2 and 4, then 3 and 1
together as the real fix. Check before anything: was the frontlight on.

**When to drop BLE.** Keep the link while a daemon answers and the reader is in standby (#1-#3): at
5-10 mA it lasts four to nine days. Drop it when no daemon has connected for 10 minutes, on the
reader's own sleep, and below about 10 % battery.

## The idle-power change

Measured before it (boot 32, fw b83fa0b, 2.7 h on battery linked over BLE, no input for the last
hour): 4190 to 4007 mV, 99.8 to 78.4 %, about 8 %/h (75-90 mA). The clock was already at 80 MHz for
95 % of the time (#5 done), the panel was powered down (#6 done) and the frontlight was off. What
remained was #1-#3: no light sleep, no modem sleep, and a 30 ms interval with no latency.

What the change does, in `env:agentlink-x4pro` only:

- **#1, light sleep.** A rebuilt core with `CONFIG_PM_ENABLE`, tickless idle, BLE modem sleep mode 1
  on the main crystal kept up in light sleep, and no light sleep while a USB host is attached
  (`platformio.agentlink.ini`). `HalPowerManager` gives the clock to `esp_pm` (240 MHz max, 80 MHz
  min): normal speed is a `CPU_FREQ_MAX` lock held, power saving releases it. A lit frontlight
  holds a no-light-sleep lock, because its 25 kHz, 10-bit LEDC PWM cannot run on RC_FAST. An OTA,
  and an updated image the daemon has not yet confirmed (at most 300 s), hold it too. The
  rebuilt core gets TinyUSB (MSC only) from `components/arduino_tinyusb`, so USB Drive stays; it
  holds off light sleep for its whole session.
- **#2, standby parameters.** After 10 s without input, with no request waiting, no keyboard, no
  update and no pairing, the reader asks for 60-75 ms, latency 4 and a 5 s timeout. This gives
  375 ms between radio events at most (Apple's limit is 2 s). Any input asks for 15-30 ms again, and
  an update's 7.5 ms overrides both. Each change of profile is asked once (`LinkPower.h`,
  `AgentLinkBle.cpp`).
- **#3, the idle wait.** The idle loop sleeps in 25 ms slices instead of 10 ms, so the tickless
  idle reaches its 8-tick minimum. Touch is still polled every 50 ms: the GT911 INT gating was not
  needed once each poll is a wake from light sleep.

Expected, linked and idle: about 1.5-5 %/h, against about 8 %/h. The spread is the part of today's
current that the datasheets do not explain (about 30-40 mA). A run with the radio off
(`CMD:ALINK USB`) separates it.

## Measurement plan

No lab gear: the gauge's percent and millivolts against time, fitted to a slope.

**The catch.** The X4 Pro has no USB-C socket: serial and charging share the pogo-pin adapter
([CNX Software][cnx]), so any cable that carries serial also charges the cell, and the reader cannot see the
cable once the cell is full. So a run happens
off the adapter, and its spans are read afterwards.

**Firmware hook: the drain log.** The reader keeps every span it is awake (5 minutes at most, cut
at deep sleep, an update's restart and a charger change) in a ring in flash, with the battery at
both ends and the time in each state: high clock, panel powered, light, book, agent screens, radio,
BLE, linked, deep sleep before the boot. The open span's counters sit in RTC memory, so a reset or
a sleep loses nothing and a power loss at most the open span. About 3200 spans fit, 11 days awake.
What it logs, where and why (flash, not SD: power, wear, a torn write), and its hardware test are
in [MVP.md, Drain log](../MVP.md#drain-log-x4-pro). It replaces the first hook here, which kept a
sample a minute in PSRAM, lost at a reset or a sleep.

| Line | Answer |
| --- | --- |
| `CMD:BATT` | `BATT_OK up S pct P mv M chg C ble B linked L lowclk K`: one reading now (`BATT_ERR busy` during a paint: ask again) |
| `CMD:BATT LOG` | `BATT_LOG n`, then n lines `S boot B seq N … mv0 MV mv MV pct0 P pct P chg C usb U … rec R sent S`, one per stored span, oldest first (the fields are in MVP.md), then `BATT_OPEN …` for the open span, then `BATT_END` |
| `CMD:BATT CLEAR` | `BATT_OK cleared`: the ring is erased |

In `CMD:BATT`, `up` is seconds since boot; `pct` is the gauge's (-1 unread); `mv` the cell (0
unread); `chg` the charger's STAT pin; `ble` the radio is up; `linked` a daemon has welcomed the
reader; `lowclk` the CPU is at 80 MHz.

**Read it from the PC, not the port.** A daemon of proto 0.29 or later gets each span as a `power`
report when it closes, and every unsent one at its next welcome. `agentlink power` then reads the
drain per state from the daemon's log, with no cable on the reader. The serial path is a fallback.
Opening the port with DTR or RTS toggled resets the ESP32-S3, and the cable charges the cell. The
spans survive the reset (the open one is closed at the next boot, `rec 1`), but the run's last span
ends there.

**Is the cable charging?** `chg 1` in `CMD:BATT`, and `mv` rising from one reading to the next.
`chg 0` with the cable in and `mv` near 4.2 V means full. Spans with `chg 1`, and the ten minutes
after the last one, are left out of every fit: the cell relaxes after a charge.

**A run.**

1. Charge until `chg 0`. Frontlight off, Time to Sleep at Never (a sleep cuts the run into more
   spans and makes the fit harder), the screen and the link as the run needs. Note the time; the
   spans carry it (`t`) once a daemon has welcomed the reader.
2. Unplug. Leave the reader at least 2 hours within reach of the PC (today's floor moves the gauge
   about 9 points in that time; after the fixes a run needs 6 hours or a night).
3. Read the run with `agentlink power --hours H`, or plug in and read `CMD:BATT LOG`. The spans
   stay in flash: flashing or a reset does not lose them.

| Run | Set up before unplugging | It measures |
| --- | --- | --- |
| A | daemon running, linked over BLE (`CMD:ALINK BLE`), Agents open, untouched | the floor: expect 4-6 %/h |
| B | `CMD:ALINK USB` (the radio stops), Agents open, untouched | the same without BLE: the CPU drops to 80 MHz and the loop to 50 ms. A minus B is what the link costs |
| C | daemon stopped, `CMD:ALINK BLE`: advertising only | whether an absent PC costs the same as a present one (expected: yes) |
| D | as A, with 15 minutes of typing in the middle, timed | the slope inside the session against the slope around it |
| E | as A, frontlight at the usual level | the frontlight |
| A' | A again after each firmware change | the change |

**Script (`battrun.py`, PC side, pyserial), only where no daemon is at hand.** `agentlink power`
does this fit from the daemon's log. Without a daemon:

- `battrun.py now --port P`: send `CMD:BATT`, print the answer.
- `battrun.py dump --port P --label A --out runs.csv`: send `CMD:BATT LOG`, read to `BATT_END`
  (10 s timeout), and append one row per `S` line to the CSV.
- `battrun.py fit runs.csv [--capacity-mah 1100]`: for each label, take the spans with `chg` 0 and
  `usb` 0, and drop the first 10 minutes after the last span with `chg` 1. Fit `mv0`/`mv` and
  `pct0`/`pct` against the awake hours, and print %/h, mV/h, mA (= %/h x capacity / 100) and the
  hours from full to empty. Refuse a fit under 60 minutes or under 3 points of movement, as the
  StopWatch's `agentlink power` does.
- Open the port without toggling DTR or RTS, which resets the reader. The daemon holds the port on
  USB: stop it, or run it with `AGENTLINK_USB=0`, for the dump.

**Limits.** Whole percent points from a modelled gauge; the millivolt slope is finer but flat in
the middle of the curve. Trust differences between runs of the same length from the same starting
charge more than any one figure. The mA figure assumes 1100 mAh and a new cell.

**No cable.** Done: the reader sends each span as the protocol's `power` report (type 27, the
0.29 keys for its per-state times), and the core daemon logs every day's drain without a run. See
MVP.md, Drain log.

## Sources

Fetched for this document:

- [ESP32-S3 Series Datasheet v2.2][s3ds], Espressif: tables 5-8, 5-9 and 5-10.
- [NimBLE power_save example][psave], Espressif: typical currents with power management, per chip.
- [ESP low-power configuration][lpcfg], Espressif: the options, and the main crystal against a 32 kHz one.
- [USB Serial/JTAG console][usj], Espressif: light sleep gates the USB clock; `CONFIG_USJ_NO_AUTO_LS_ON_CONNECTION`.
- [GT911 datasheet][gt911], Goodix: operating currents and modes.
- [4.26inch e-Paper (G) manual][ws426], Waveshare: operating current of a panel of this size (not this panel).
- [GDEQ0426T82 listing][gd426] (Good Display's panel, through a reseller): refresh times of an 800 x 480 SSD1677 panel; its
  [datasheet](https://www.laskakit.cz/user/related_files/gdeq0426t82.pdf) was not readable here.
- [Effective connection interval][tilat], TI SWRU271: interval x (1 + latency).
- [Optimizing current consumption in Bluetooth LE devices][slabs], Silicon Labs: the latency example.
- [CNX Software][cnx] and [Liliputing][lili]: the X4 Pro's 1100 mAh cell.

In the repositories: `src/main.cpp`, `lib/hal/HalPowerManager.*`, `src/agentlink/AgentLinkBle.cpp`,
`src/agentlink/AgentLinkService.cpp`, `platformio.ini`, `platformio.agentlink.ini`,
`freeink-sdk/libs/hardware/{BoardConfig,InputManager,BatteryMonitor}`,
`freeink-sdk/libs/display/FreeInkDisplay/src/driver/Ssd1677Driver.cpp`; the StopWatch's commit
2401679, its `docs/design/FIRMWARE.md` §4 and core's `docs/design/POWER.md`.

[s3ds]: https://documentation.espressif.com/esp32-s3_datasheet_en.html
[psave]: https://github.com/espressif/esp-idf/blob/master/examples/bluetooth/nimble/power_save/README.md
[lpcfg]: https://docs.espressif.com/projects/esp-techpedia/en/latest/esp-friends/advanced-development/performance/lowpower/lowpower-demo.html
[usj]: https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-guides/usb-serial-jtag-console.html
[gt911]: https://files.waveshare.com/wiki/common/GT911_Datasheet.pdf
[ws426]: https://files.waveshare.com/wiki/4.26inch_e-Paper_G/4.26inch_e-Paper_(G).pdf
[gd426]: https://buyepaper.com/products/gdeq0426t82-t01c
[tilat]: https://www.ti.com/document-viewer/lit/html/SWRU271I/effective-connection-interval-swru2714184
[slabs]: https://docs.silabs.com/bluetooth/9.1.0/bluetooth-fundamentals-system-performance/current-consumption
[cnx]: https://www.cnx-software.com/2026/07/23/99-xteink-x4-pro-4-3-inch-touchscreen-ereader-to-support-crosspoint-reader-open-source-firmware/
[lili]: https://liliputing.com/xteink-x4-pro-now-available-for-99-pocket-sized-ereader-with-a-4-3-inch-touchscreen-frontlit-display/

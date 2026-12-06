# AgentLink on CrossPoint: the USB MVP

The first working build of the plan in [PLAN.md](PLAN.md): an Xteink X4 or X3 on a USB cable shows
the agent sessions running on the PC and answers their permission requests and questions. Reading is
unchanged; the Agents screens sit next to it.

## Flash

```sh
pio run -e agentlink -t upload     # the default X4/X3 build plus -DCROSSPOINT_AGENTLINK=1
```

`platformio.agentlink.ini` defines the env; `platformio.ini` only gains it in `extra_configs`.
Without the flag (`pio run -e default` and every upstream env) no AgentLink code is compiled in.

## Xteink X4 Pro

```sh
pio run -e agentlink-x4pro -t upload   # env:x4pro (ESP32-S3, 16 MB flash, 8 MB PSRAM) plus AgentLink
```

It keeps every `x4pro` flag (serial log, `CROSSPOINT_WAIT_FOR_USB_SERIAL`, the `CMD:` test hooks)
and adds `-DCROSSPOINT_AGENTLINK=1` and the `-agentlink` version suffix. To flash with esptool
directly (download mode, chip `esp32s3`, DIO, 16 MB), from `.pio/build/agentlink-x4pro/`:

| Offset    | File                                                   |
| --------- | ------------------------------------------------------ |
| `0x0`     | `bootloader.bin`                                       |
| `0x8000`  | `partitions.bin`                                       |
| `0xe000`  | `boot_app0.bin` (resets otadata so app0 boots)         |
| `0x10000` | `firmware.bin`                                         |

or `firmware.factory.bin` alone at `0x0`; that one also fills `0x9000`-`0xdfff` with `0xFF`, which
erases NVS. `boot_app0.bin` is copied from the Arduino framework
(`tools/partitions/boot_app0.bin`); the build does not put it there.

What worked on the owner's X4 Pro, with no buttons (`--before usb-reset` enters the ROM loader from
the running app):

```sh
esptool --chip esp32s3 -p /dev/ttyACM0 --before usb-reset --after no-reset write-flash \
  0x0 bootloader.bin 0x8000 partitions.bin 0xe000 boot_app0.bin 0x10000 firmware.bin
esptool --chip esp32s3 -p /dev/ttyACM0 --before usb-reset --after hard-reset chip-id   # boots the app
```

`--after watchdog-reset` wedged that PC's USB hub (the reader and another device on it dropped
until replugged), and a power cycle does not leave the ROM loader once it is entered.

What differs from the X4/X3:

- **Same serial class.** `Serial` is the USB Serial/JTAG (`HWCDC`, `303A:1001`) on both chips
  (`ARDUINO_USB_MODE=1`, `ARDUINO_USB_CDC_ON_BOOT=1` in `[base]`); the 6 KB RX queue is set before
  `Serial.begin` the same way. TinyUSB is only started by USB Drive.
- **USB detection.** The X4 Pro has no USB detect line: `isUsbConnected()` falls back to the
  charger, which reads "unplugged" once the battery is full. On S3 the link follows the USB host
  instead (`HWCDC::isPlugged()`, the SOF watchdog), and treats it as gone only after 2 s without
  SOF, so the watchdog's short flaps do not drop the link.
- **USB Drive.** USB Drive hands the USB PHY to TinyUSB MSC. The main loop's exclusive-storage branch
  calls `agentlinksvc::stop()`: the link is freed and stays off until the reboot that always ends
  USB Drive; nothing writes or reads serial meanwhile.
- **Home.** The cover-grid home (PSRAM boards) gains an Agents tab, last after Settings, with the
  USB icon; waiting requests show as a black disc with the count (`9+` past nine) on its top
  right corner. Left/Right and touch reach it like the other tabs.
- **Memory.** The 15.6 KB link is one `new` of more than 4 KB, so it lands in PSRAM on its own
  (`CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL=4096`); the RX queue stays in internal RAM.

## Run the daemon

Core agentlink with the generic USB transport (core commit `ec2e50f` or later; until it reaches
core's main it is on branch `claude/current-overview-status-3her9f`), on the PC the reader is
plugged into:

```sh
git -C <agentlink> fetch origin claude/current-overview-status-3her9f && git -C <agentlink> checkout FETCH_HEAD
cd <agentlink>/daemon && cargo build --release -p agentlinkd -p agentlink-hook -p agentlink
AGENTLINK_USB_PORT=/dev/ttyACM0 target/release/agentlinkd    # or let it find 303A:1001 itself
```

The reader enumerates as the ESP USB Serial/JTAG (`303A:1001`); core serves it as a desk device
("served by core" in the log). Install the Claude Code hooks as core's README says. To run a StopWatch from the same daemon, build
the StopWatch repo's `agentlinkd` from its branch `feat/core-usb` instead: it claims the watch and
leaves the reader to core. While the
daemon holds the port, a serial monitor cannot; close one to use the other.

## What works

- **Link.** While USB is connected the main loop runs the link: hello every 3 s until welcomed,
  pong to the daemon's 5 s pings, a new hello after 12 s of silence (on BLE, where the daemon does
  not ping: its own ping after 60 s quiet, a hello after two unanswered), and a fresh hello (so a fresh
  welcome and snapshot) when a frame arrives damaged. Unplugged, the link is freed: the only cost is
  a connection check per loop pass. hello: proto `[0, 26]`, class desk, feats focus, ack, approve,
  reply; `uid` is the chip MAC (6 bytes) then two zero bytes.
- **Serial console still works.** Frames and text share the port: `CMD:` lines (screenshots, test
  hooks) are split out of the stream and handled as before; logs go out between frames.
- **Reader UI** (design canvas "Reader agent flow", frames 1-8). Glyphs over words, black and
  white only, touch for small gestures; the side keys mean previous / next on every Agents screen.
  - **Banner.** A request still waiting 2 s after it arrived (a request answered at the terminal
    inside the daemon's window never shows) puts a black 56 px banner over the page's top lines,
    with no reflow: the needs-you disc, the project and a chevron. One fast refresh; it goes by
    itself when the request is answered anywhere. A tap opens the request; a swipe left or right
    that starts on it hides it and leaves a 14 px dot in the top right corner. Swipes elsewhere still
    turn pages. EPUB only for now; TXT and XTC keep the dot.
  - **Request.** Header (back, project, the Claude spark), the kind glyph and the title, the text in
    a box (swipe up/down pages it), then the answers: Allow (black) and Deny as big buttons, Always
    and Open on PC below. Allow and Always need a 1 s / 1.5 s hold (the daemon refuses shorter
    holds); held long enough, it buzzes (no refresh; with vibration off the button inverts
    instead), and a short tap sends nothing and says "Hold". Option and question requests list their choices as rows. Answered here or on the PC, the
    next waiting request opens, otherwise the screen closes: back to the page from the banner. With
    two waiting, a "1 / 2" chip and side tabs show, and the side keys switch.
  - **Agents.** Tiles, two across, three down: state glyph, project, time since the last state
    change (from the welcome's clock). Sorted needs you, error, working, done, idle; ended sessions
    drop off. The needs-you tile is black and opens its request; any other opens the session screen.
    More than six: the side keys or a swipe up/down page. Link lost: the tiles stay, hatched and
    inert, under a crossed-out PC. No sessions: one PC-with-check glyph; never linked: the PC crossed
    out and "Waiting for the PC". One or two sessions get full-width tiles (names fit whole). The
    header carries a battery glyph, filled in quarters. Reached by a swipe up from
    the bottom edge (book or home; in the reader only while that swipe is not set to open the reader
    menu), the home menu row and the reader menu.
  - **Session.** The state glyph and its age, the last three steps as glyph tiles (edit, run, read,
    search, web, other; newest black) with their ages, and Open on PC. No command text or summary.
    The steps are recorded on the device from the session's tool as calls arrive (`Model`
    `Session::steps`), so a session seen only after a reboot starts with none.
- **Memory.** The 15.6 KB link is one `new` of more than 4 KB, so it lands in PSRAM on its own
  (`CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL=4096`); the RX queue stays in internal RAM.

## Run the daemon

Core agentlink with the generic USB transport (core commit `ec2e50f` or later; until it reaches
core's main it is on branch `claude/current-overview-status-3her9f`), on the PC the reader is
plugged into:

```sh
git -C <agentlink> fetch origin claude/current-overview-status-3her9f && git -C <agentlink> checkout FETCH_HEAD
cd <agentlink>/daemon && cargo build --release -p agentlinkd -p agentlink-hook -p agentlink
AGENTLINK_USB_PORT=/dev/ttyACM0 target/release/agentlinkd    # or let it find 303A:1001 itself
```

The reader enumerates as the ESP USB Serial/JTAG (`303A:1001`); core serves it as a desk device
("served by core" in the log). Install the Claude Code hooks as core's README says. To run a StopWatch from the same daemon, build
the StopWatch repo's `agentlinkd` from its branch `feat/core-usb` instead: it claims the watch and
leaves the reader to core. While the
daemon holds the port, a serial monitor cannot; close one to use the other.

## What works

- **Link.** While USB is connected the main loop runs the link: hello every 3 s until welcomed,
  pong to the daemon's 5 s pings, a new hello after 12 s of silence (on BLE, where the daemon does
  not ping: its own ping after 60 s quiet, a hello after two unanswered), and a fresh hello (so a fresh
  welcome and snapshot) when a frame arrives damaged. Unplugged, the link is freed: the only cost is
  a connection check per loop pass. hello: proto `[0, 26]`, class desk, feats focus, ack, approve,
  reply; `uid` is the chip MAC (6 bytes) then two zero bytes.
- **Serial console still works.** Frames and text share the port: `CMD:` lines (screenshots, test
  hooks) are split out of the stream and handled as before; logs go out between frames.
- **Agents** (home menu, last row, and the reader menu): one row per session, waiting ones first,
  with a state glyph (filled disc with `!` waiting, filled disc with `×` error, half-filled ring
  working, ring with a check done, ring idle, dot ended). The header shows `• <host>  ! <n>` when
  linked, "Waiting for agentlinkd" before the welcome, "Connect USB" unplugged. The row subtitle is
  the agent, then the question or the summary (no tool name: the glyph shows activity), then the PC.
  How often it repaints: see [Panel updates](#panel-updates).
- **A session / request.** Title, the request text paged with the side buttons (the full text
  through `cmd detail` when the request carries a preview), and the answers as rows picked with the
  front buttons:
  - Approve: hold Confirm 1 s; Always allow (standing rule, sent with its `rh` hash): hold 1.5 s.
    A row needing a hold shows an empty bar, which fills once held long enough ("Release" in the
    hints); letting go earlier sends nothing. The measured hold goes in `hold_ms`.
  - Reply options as rows; an option that grants permission (`grant_mask`) needs the 1.5 s hold.
  - AskUserQuestion requests (`qs`): toggle rows per option, then Send answers (1 s hold).
  - Deny, Dismiss (ack), Open on PC (focus with the rid) are single presses.
  - The screen closes when the request is answered or cleared; a refused command shows "Not
    accepted: <daemon message>" in the header.
- **Reading is not disturbed.** No popups, no refresh of its own while a book is open: when a request
  waits, a small dot is drawn in the top right corner of the next page the reader paints anyway
  (EPUB, TXT and XTC).
  The home menu row reads `Agents  ! <n>`. Agents from the reader menu is pushed over the book;
  Back returns to the same page.
- **Memory.** The link is one allocation of `sizeof(Link)` = 15.6 KB (4.1 KB frame buffer, 4.1 KB
  request text, 6.4 KB model: 8 sessions, 2 requests), made when USB comes up and freed when it goes.
  The USB RX queue is 6 KB from boot (it must exist before `Serial.begin`). Total ~22 KB, under the
  40 KB budget.

## BLE (X4 Pro)

`agentlink-x4pro` also links over Bluetooth LE, as core's
[`protocol/transport/ble.md`](https://github.com/mrg327/agentlink/blob/main/protocol/transport/ble.md)
says, with the StopWatch's service, so the daemon's generic BLE transport serves it:

| Item | Value |
| --- | --- |
| Advertised name | `AgentLink-XXXX`, the last two bytes of the Bluetooth address, in the scan response |
| Service (advertised) | `a9e1f000-7c3b-4d52-9e18-b06a35c4d2f1` |
| `rx` (PC writes, write without response, encrypted and authenticated) | `a9e1f001-7c3b-4d52-9e18-b06a35c4d2f1` |
| `tx` (reader notifies) | `a9e1f002-7c3b-4d52-9e18-b06a35c4d2f1` |
| Fragments | `FIRST`/`LAST`/seq header, MTU 247 asked for (the reader also starts the exchange on connect), fragments up to MTU − 3 of the live MTU |
| Security | LE Secure Connections, MITM, bonded; passkey shown on the reader (display only) |
| Connection parameters | 15–30 ms interval, latency 0, 4 s supervision timeout; asked 1 s after the link is encrypted, and not at all when the live ones already meet them (asked at connect, the update collided with a bonded PC's encryption start: MIC failure, `0x23d`) |
| hello | the USB one, same `uid` (Wi-Fi MAC + two zero bytes): one device whichever transport |

Nothing goes either way until the link is encrypted with an authenticated key: the stack refuses
`rx` writes before that, and the link (hello, the session model) is allocated only once the PC has
subscribed to `tx` on such a link. A pairing that ends unauthenticated (Just Works) drops the PC.

**No BLE on the X4/X3.** The C3's stack takes ~49 KB of internal RAM and the link 16 KB; with the
reader's 32 KB block that is past the heap floor the page turner keeps
(`lib/BlePageTurner/src/RadioPolicy.h`), and the C3 env would need its rebuilt core changed for the
peripheral role. `agentlink` stays USB only.

### Which transport

`agentlink::pickTransport` (`lib/AgentLink/include/AgentLink/Transport.h`, host-tested):

- **Auto** (the default): USB while a USB host sends SOF (the same 2 s debounce as before), BLE
  otherwise. Plugging in moves the link to USB and turns the radio off; unplugging frees the USB link
  and starts the radio.
- **A USB host that never welcomes** (the daemon's USB off, a port that only charges but enumerates):
  after 15 s on USB without a welcome, auto falls back to BLE (`transport usb -> ble (mode auto, usb
  host 1, no welcome on usb)`). The daemon sends nothing on USB until the device says hello, so USB
  cannot be watched from BLE; it is tried again instead: after 60 s on BLE with no PC connected, USB
  gets another 15 s. A connected PC (linked or pairing) keeps BLE until it goes; unplugging starts
  over. USB still wins whenever a daemon answers there. `agentlink::UsbFallback`, host-tested.
- One link at a time: the link on the old transport is freed before the new one is made, so the
  screens see "link lost" (hatched tiles) for a moment, then a fresh welcome and snapshot.
- BLE runs only when nothing else wants the radio: never with Wi-Fi on, never while the page turner
  runs, starts or stops, and it gives the radio back when the page turner asks (the page turner's
  start task waits in `releaseCaches()` until the main loop has stopped it). It starts only with the
  page turner's S3 heap room (`RadioPolicy.h`, `kS3Profile`); a refused or failed start waits 10 s.
- USB Drive and sleep turn it off. While the reader sleeps there is no radio, as there is no USB link.
- While the radio is up the CPU stays at full speed (the page turner does the same); auto-sleep is
  unchanged, so an idle reader still sleeps and the radio goes with it.
- Advertising: every 100-150 ms for 30 s after the radio starts or a PC disconnects, then every
  1-1.5 s. None while a PC is connected (one connection).

Log lines (`ALINK`): `transport usb -> ble (mode auto, usb host 0)`, `link up transport usb|ble`,
`link down transport usb|ble (why)` (plus the old `USB up: …` and `…: link freed`), `ble on as
AgentLink-XXXX: heap free a -> b`, `ble off (why)`, `ble deferred: heap …`, `ble connect (handle h,
reconnects n)`, `ble disconnect (reason 0x..)`, `ble ready: subscribed, encrypted (mtu m)`, `ble mtu m` (each MTU
exchange; `ready` can come before it),
`ble params: interval i ms, latency l, timeout t ms` (at connect and each update), `ble params asked: …`,
`pair start: passkey 123456 on the screen` (the passkey only in builds with the serial test hooks),
`pair ok|failed`, `pair cancelled: advertising paused 30 s`.

### Pairing

1. Unplug the reader, or force BLE with the cable in (below). It advertises as `AgentLink-XXXX`.
2. On the PC, run agentlinkd built with core's BLE transport (cargo feature `ble`) and pair with
   `agentlink pair`: on Linux it asks for the digits in the terminal (a BlueZ agent); macOS and
   Windows show their own prompt, as the reader sends a Security Request on connect. Pairing also
   puts the reader's `uid` in the daemon's trusted list, which BLE needs.
3. The reader opens the pairing screen over whatever is shown: the Bluetooth rune and the six-digit
   passkey in large glyphs (`123 456`), the PC's name in the header when a link has told it since
   boot. Type the passkey on the PC.
4. Paired: the screen closes by itself and the link comes up (`ALINK pair ok`, `link up transport
   ble`). The bond is kept: next time the PC reconnects encrypted, with no screen.
5. Back (key, header chevron or edge swipe) cancels: the PC is dropped and the reader stops
   advertising for 30 s. A failed or abandoned pairing also closes the screen.

NimBLE's bond store is shared with the page turner's remote; the agentlink build makes room for six
bonds (`scripts/agentlink_nimble.h`) so a PC does not push the remote out.

### Test hooks (no unplugging)

Unplugging has wedged the owner's USB hub, so the transport can be forced with the cable in. Run the
daemon with `AGENTLINK_USB=0` so the serial port stays free, then on the serial console:

| Command | Effect |
| --- | --- |
| `CMD:ALINK BLE` | BLE only, even with a USB host: the USB link is freed, the radio starts |
| `CMD:ALINK USB` | USB only: the radio stops |
| `CMD:ALINK AUTO` | back to the rule above |
| `CMD:ALINK STATUS` | one line: mode, transport, linked, BLE name/ready, reconnects, last PC |
| `CMD:ALINK UNPAIR` | forget the last paired PC's bond (to pair again) |

Each answers `ALINK_OK <status>` or `ALINK_ERR <status>`. A mode other than the build default,
`-DCROSSPOINT_AGENTLINK_TRANSPORT=0|1|2` (auto, USB, BLE) in `platformio.agentlink.ini`, is kept in
NVS (namespace `alink`) across reboots (`transport mode ble (saved)` at boot); choosing the build
default again removes it. A full-flash `firmware.factory.bin` erases it. While the link is on BLE the main loop reads `CMD:` lines itself.

### Memory and flash

`pio run` at `caa3a3d` (before) and with BLE:

| Build | Static RAM | Flash |
| --- | --- | --- |
| `agentlink-x4pro`, before | 113 220 B | 5 403 498 B (82.5%) |
| `agentlink-x4pro`, BLE | 114 084 B (+864) | 5 424 882 B (82.8%, +21 384) |
| `agentlink`, before | 68 000 B | 5 500 709 B (83.9%) |
| `agentlink` (no BLE, the shared code) | 68 032 B (+32) | 5 502 371 B (84.0%, +1 662) |

At run time, only while the radio is up: the NimBLE stack and controller, about 46.5 KB of internal
RAM with the host in PSRAM (the page turner's measurement on this board, `RadioPolicy.h`); the
reassembly buffer (4 KB) and the received-message ring (8 KB), in PSRAM. The link is the same 15.6 KB
allocation as on USB, in PSRAM, made when a paired PC subscribes. Each start logs the internal heap
before and after (`ble on as …: heap free a -> b`).

### Untested

There is no radio where this was written: nothing here has run on hardware. Not yet seen: the
daemon finding and pairing the reader, the passkey screen on the panel (layout checked only as
ASCII renders of the glyphs), notify back-pressure on a 4 KB snapshot, the hand-over between the
page turner and agentlink BLE, the internal-heap figures (the stack's cost is the page turner's
measurement of NimBLE on this board, not this build's), and the six-bond store with existing bonds.

## Panel updates

Panel health comes first: the Agents screens update the panel as rarely as they can, and the reader
still sleeps:

- **Model.** `Link::version()` bumps only when something a screen can show changed
  (`Model::shownHash()`: sessions in display order with agent, state, repo, summary, question and
  PC; the requests without their arrival and expiry times). A session update that only moves the
  tool, `tst`, `sub` or `ctx`, or a request re-sent unchanged, costs nothing.
- **Screens.** Each screen hashes what it would draw (FNV-1a, `agentlink::Fnv`) in two parts and
  `agentlink::RepaintGate` decides:
  - on their own, at once (at most one repaint every 3 s in a burst): a request appearing or clearing, the link
    state (unplugged, waiting for agentlinkd, linked: the header), a row's `!` glyph appearing or
    going (a session asking for input, or ending while it showed `!`), and on a session screen its
    request, its full text arriving and the reply to a command;
  - never on their own: everything else (state glyphs, summaries, questions, row order). It shows
    with the next repaint from the line above or a button press.
  - any button press repaints at once (selection, paging, the hold bar), as before.
  - a command waits up to 300 ms for its result, so a quick answer costs one repaint ("Done"
    or "Not accepted") instead of two.
- **Tiles.** Until the next repaint, the tiles on the panel stay what taps act on. Urgent there:
  the link, which sessions exist, which wait. Ages and states ride along.
- **Answering.** An accepted answer paints nothing more: the request's clear closes the screen (or
  opens the next), so banner, request, back on the page is three refreshes.
- **Ghosting.** Fast refreshes, with a half refresh every N paints, N being the reader's "Refresh
  frequency" setting (default 15), as page turns do. Both screens open with a half refresh.
- **Sleep.** The screens keep the reader awake only while a request waits. Otherwise the normal
  auto-sleep applies, even on USB; a button press restarts its timer.

Measured before this, with Agents open during agent work: about two fast refreshes per tool call
(PreToolUse and PostToolUse), and no sleep while linked.

## Sizes

`pio run`, pioarduino, against the `default` build before this work:

| Build                | Static RAM | Flash               |
| -------------------- | ---------- | ------------------- |
| `default`, before    | 67 920 B   | 5 456 319 B (83.3%) |
| `default`, after     | 67 920 B   | 5 457 487 B (+1 168, the new strings) |
| `agentlink`          | 67 936 B   | 5 480 599 B (83.6%, +24 280) |
| `agentlink`, with the X4 Pro work | 67 936 B | 5 481 581 B (83.6%) |
| `x4pro`              | 113 140 B  | 5 363 866 B (81.8%) |
| `agentlink-x4pro`    | 113 164 B  | 5 385 034 B (82.2%, +21 168) |

The link itself is heap (above), so static RAM barely moves. Heap free with the link allocated has
not yet been measured on a device; the service logs it (`ALINK`) each time it allocates.

## Deferred

- BLE on the X4/X3 (see [BLE](#ble-x4-pro)), the text capability (core issue `20261205-7dce`), C61 boards and touch-first
  layouts. S3 builds only as `agentlink-x4pro`; other S3 boards need their own env.
- Session `q`/`rp` replies, quick replies (`welcome.replies`), dictation, answer-window countdown.
- More than 2 waiting requests: the third is not held; when one clears the device re-handshakes and
  the daemon re-sends what is still open.
- Hardware runs on X4, X3 and X4 Pro (all four orientations, button remapping) and heap numbers on the
  device: owner's step, not done here.

## Tests

```sh
cmake -S lib/AgentLink/test -B build/al && cmake --build build/al && ctest --test-dir build/al
```

36 host tests: CRC check value, the transport doc's ping frame, COBS edge lengths, the frame/text
demux (CMD lines between frames, damaged and over-long chunks), the CBOR reader on every vector,
the link against every vector in core's `protocol/vectors/base` and `ext` (decoding the daemon's
messages, ignoring extension messages, encoding cmd bodies byte-for-byte like `cmd_approve`,
`cmd_approve_rule`, `cmd_focus`, `cmd_answer`), the hold floors, timers and resync, the version not
bumping on updates nothing shows, and the repaint gate. 18 more for BLE (`BleFragTest.cpp`): ble.md's
`hello_sim` worked example fragment by fragment, round trips at every fragment size up to 4096
bytes, seq wrapping, each of the four reassembly rules, the message ring, the transport choice
(with the fallback from a silent USB host), and the link speaking bare envelopes over a message
port (a lost message asks for a resync; idle pings instead of the USB link's 12 s re-hello). The vectors and
`agentlink_names.h` come from core through `lib/AgentLink/tools/sync_core.py <core>` (pinned in
`lib/AgentLink/CORE_REV`).

End to end, the library on a pseudo-terminal against the real daemon and Claude Code hooks:

```sh
uv run lib/AgentLink/tools/usb_e2e.py --core <agentlink> --device build/al/agentlink_pty_device \
    --bin <agentlink>/daemon/target/debug
```

It checks: link up, the session list, a request with its full text, a 400 ms hold refused on the
device, a 1.2 s approve reaching the hook as allow, a deny reaching it as deny, and the link staying
up past 12 s on pings.

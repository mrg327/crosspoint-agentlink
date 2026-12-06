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
  pong to the daemon's 5 s pings, a new hello after 12 s of silence, and a fresh hello (so a fresh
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
  pong to the daemon's 5 s pings, a new hello after 12 s of silence, and a fresh hello (so a fresh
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

- BLE (phase 3), the text capability (core issue `20261205-7dce`), C61 boards and touch-first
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

35 host tests: CRC check value, the transport doc's ping frame, COBS edge lengths, the frame/text
demux (CMD lines between frames, damaged and over-long chunks), the CBOR reader on every vector,
the link against every vector in core's `protocol/vectors/base` and `ext` (decoding the daemon's
messages, ignoring extension messages, encoding cmd bodies byte-for-byte like `cmd_approve`,
`cmd_approve_rule`, `cmd_focus`, `cmd_answer`), the hold floors, timers and resync, the version not
bumping on updates nothing shows, and the repaint gate. The vectors and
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

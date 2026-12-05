# AgentLink on CrossPoint readers: plan

Status: accepted by the owner (2026-12-05): X4/X3 first, USB then BLE,
generic transports in core. Fork-only: this feature lives in
`mrg327/crosspoint-agentlink` and is not meant for upstream CrossPoint, whose
[SCOPE.md](../../SCOPE.md) closes new network connectors and interactive apps
(§3 "Temporarily Closed Areas", §5). Core agentlink is
[mrg327/agentlink](https://github.com/mrg327/agentlink); the first device is
[m5-stopwatch-agentlink](https://github.com/mrg327/m5-stopwatch-agentlink).

## 1. Goal

An e-ink reader becomes a desk display for AI coding agents: it lists the
sessions running on the PC (Claude Code, Copilot CLI and desktop), shows a
waiting request in full, and lets the user approve, deny or pick a reply.
A big, calm, always-legible screen next to the keyboard: the reader's strength
over the watch is room for text.

Not goals (first version): alerts while reading a book; radio links while the
reader sleeps; voice, keyboard, pointer, graphs, OTA from the daemon.

## 2. What the surveys found

CrossPoint (`develop` @68d2bc0):

- **Home for the client.** SD plugins run over HTTP with a fixed manifest and
  events queued until Wi-Fi is up (docs/sd-plugins.md:151-160,
  docs/plugin-events.md:18-53), so the client must be firmware: a library plus
  activities. The BLE page turner is the pattern (lib/BlePageTurner: host
  callbacks, a `RadioPort` with a real and a `NoRadio` build, pure host-tested
  policy). Background tasks need a lifecycle-aware worker proposal first
  (docs/activity-manager.md:269); the main loop's `tick()` is the accepted way.
- **Radios.** NimBLE is built central-only for every target
  (platformio.ini:276-299); the BLE stack costs ~49 KB on the C3 and needs
  ≥64 KB free (lib/BlePageTurner/src/RadioPolicy.h:17-24); BLE and Wi-Fi are
  not run together. Wi-Fi costs ~45 KB of heap, is owned by the activity that
  needs it and is torn down after use. USB-Serial-JTAG (`HWCDC`) is already a
  runtime host channel, shared with logs and `CMD:` lines (src/main.cpp:1062).
- **Budget.** C3: ~380 KB usable, no PSRAM, one framebuffer (48-52 KB), keep
  >50 KB free; never a second full-screen buffer. No CBOR library is linked.
  S3 boards have 8 MB PSRAM; the C61 has 2 MB.
- **Power.** Deep sleep only, GPIO wake is a reset, no radio survives sleep;
  activities may veto auto-sleep (`preventAutoSleep`); the CPU drops to 10 MHz
  after 3 s idle unless an activity holds it.
- **Display and input.** Full refresh 1-2 s, half ~1.7 s, fast LUT for partial
  updates, ghosting cleared every N pages. FreeInkUI lists, popups and
  `ConfirmationActivity`; four orientations; every string through `tr()`;
  logical buttons on X3/X4/X4C, touch on most S3 boards.

Core agentlink (main @2c59952 and after):

- **Transports.** USB (COBS + CRC-16) and BLE (fragmentation) live in the
  StopWatch's daemon crate, about 1,000 lines that are generic apart from a
  VID/PID, BLE UUIDs, a name prefix and the pairing hooks. The WebSocket is
  meant for the PC only (PROTOCOL §8.4) but the bind is not enforced:
  agentlink issue `20261205-d251`.
- **USB collision.** Both the StopWatch (S3) and an X3/X4 (C3) enumerate as the
  ESP USB-JTAG `303A:1001`; the StopWatch module would open the reader's port.
- **One filter for all.** `DeviceModule::outbound` has no link argument, so the
  StopWatch's text filter would squeeze a reader's text too.
- **Text is watch-sized.** Core cuts titles, questions and options to watch
  limits and the watch's Latin-1 font set (`agentlink-core/src/text.rs`,
  `agentlink-proto/src/limits.rs`); `cmd detail` returns full text (up to
  4 KB, in 1 KB chunks).
- **Base protocol suffices.** hello/welcome/snapshot/deltas, attention, clear,
  result, ping; `cmd` approve/deny/reply/ack/focus/detail; feats focus, ack,
  approve, reply. Approve needs a reported `hold_ms` ≥ 1000 (≥ 1500 for an
  always-allow grant), enforced in `agentlink-core/src/device.rs:24-27`.
- **Device client.** The StopWatch's C client (link, model, zcbor codec) is
  coupled to its UI; it is a reference, not a library. A third-party codec is
  generated with zcbor from the core CDDL plus `gen_names.py` (core
  `protocol/README.md`); `protocol/conformance/` checks a device over WebSocket.

## 3. Decisions

- **C1. Fork-only firmware module.** `lib/AgentLink` (codec, link, session
  model, framing; pure parts host-tested) plus activities under
  `src/activities/agentlink/`, compiled only with `-DCROSSPOINT_AGENTLINK=1`
  from a tracked fork file `platformio.agentlink.ini` (one `extra_configs`
  line in `platformio.ini`, which also keeps `platformio.local.ini`). Hooks
  into shared files stay to a few lines: the home menu entry, the main loop
  `tick()`, settings. Rebasing on upstream `develop` stays cheap.
- **C0. Boards: X4 and X3 first** (ESP32-C3, buttons, no PSRAM). S3 and C61
  boards come later; the C3's budget sets every limit below.
- **C2. Transport order: USB, then BLE; Wi-Fi waits.** USB first: the reader
  sits on the desk, powered, on the same cable as flashing; `HWCDC` already
  works at run time, frames are COBS-delimited so `#`-prefixed log lines can
  share the channel (the daemon's decoder already skips them). BLE second, as a
  GATT peripheral in the fork env only (NimBLE peripheral role and a larger
  MTU, exclusive with the page turner). Wi-Fi only after core has per-link
  encryption (PROTOCOL §8 items 1-2): an `approve` must not cross a LAN in
  clear text.
- **C3. No CrossPoint code in the daemon.** Core gains generic transports and
  admission so any device that speaks the protocol works with any agentlinkd
  build, the StopWatch's included: a USB transport that opens candidate ports
  and hands the link to whoever claims the hello's `device_class`, a standard
  agentlink BLE service UUID, and the trust list plus `agentlink pair` for
  every device. The reader then needs no Rust and no daemon of its own.
  (Chosen over an `agentlink-crosspoint` module and a combined daemon build.)
- **C4. A mode, not a background service.** "Agents" opens from the home
  screen and owns the link while open; leaving it closes the link and frees
  its memory. It holds auto-sleep off only while a request waits. Later: a
  pending count on wake when USB is connected (phase 4).
- **C5. Base protocol only.** Declares feats focus, ack, approve, reply; no
  extensions. Approve is a press-and-hold on the confirm button (or a touch
  hold) with a progress bar, reporting the real hold time, so the 1 s and 1.5 s
  floors are met honestly. Full request text through `cmd detail`, paged.
- **C6. Room for text through a capability.** Core learns a text capability
  (charset and field limits the device declares) so a reader gets longer
  titles, questions and options and Unicode its fonts can draw; until then the
  base limits plus `detail`.
- **C7. The reader's own look** (core D8: style is per device). FreeInkUI
  lists and dialogs, e-ink-friendly glyphs for agent, state and request kind,
  glyphs over words, `tr()` strings, all four orientations.

## 4. Design

### 4.1 Screens

| Screen | Content | Input |
|---|---|---|
| Agents (list) | One row per session: state glyph, agent glyph, repo, short status; waiting rows first with a request mark; link glyph and count in the header | up/down select, confirm opens, back leaves |
| Request | Title, the request text (wrapped, paged), offered acts or reply options; a hold bar on approve | hold confirm = approve, deny button, options as a list |
| Detail | Full text from `cmd detail`, paged | page turn, back |
| Pairing (BLE) | Passkey large, the PC's name | confirm, back |
| Link status | Transport, daemon name, protocol version, last error | back |

### 4.2 Refresh policy

Session deltas arrive in bursts; e-ink cannot follow them. Coalesce updates and
redraw at most once per second with fast partial refresh; do a half or full
refresh when a request arrives, when the screen changes and every N partial
updates (N from the existing ghosting setting). No animation.

### 4.3 Firmware structure

- `lib/AgentLink/`: generated codec (zcbor C from core's base CDDL, plus
  `agentlink_names.h` from `gen_names.py`, both committed and checked), COBS +
  CRC-16 and BLE fragmentation (~60 lines each), the link state machine
  (hello, welcome, snapshot, deltas, ping/pong, resync, ids), a bounded session
  model, and a `LinkPort` with `UsbPort`, `BlePort` and `NoPort` like the page
  turner's `RadioPort`. Pure logic is host-tested under `test/agentlink_*`.
- `src/activities/agentlink/`: the screens above, on FreeInkUI.
- Core as a pinned source: `agentlink/core` submodule (fork-only) for the CDDL,
  vectors and generator; nothing at build time reads it except regeneration.

### 4.4 Memory (C3 sets the ceiling)

Target while the Agents mode is open: at most 40 KB of internal heap for the
link, codec and model, allocated in `onEnter` and freed in `onExit`, with
>50 KB still free. Two 4 KB frame buffers, a session model capped at 8 sessions
and 2 waiting requests on the C3 (the protocol allows 32; keep waiting and
working sessions first), larger on PSRAM boards. Risk: zcbor's generated
`snapshot [0*32 session]` struct may alone exceed the budget; the phase 1
spike measures it and falls back to a hand-written streaming decoder for
`snapshot` if needed. Never concurrent with Wi-Fi or the BLE page turner.

### 4.5 Safety

- The reader never approves without a deliberate hold; deny and back are
  single presses. A request cleared on the PC disappears at once.
- USB and BLE admission go through core's trust list; BLE uses LE Secure
  Connections with the passkey on the reader. No Wi-Fi link until core
  encrypts links.
- Privacy follows the daemon: under `meta` privacy, `detail` is refused and
  text is withheld.

## 5. Phases

| Phase | Where | Work | Done when |
|---|---|---|---|
| 0. Core prerequisites | agentlink | `20261205-d251` WebSocket bind; `20261205-9e39` generic USB/BLE transports claimed by `device_class`, standard BLE UUID; `20261205-24f5` `outbound` per link; `20261205-7dce` text capability (`20261205-0dd9`, the LAN link, waits for phase 5) | issues closed; StopWatch unchanged; a WebSocket test device can claim a text capability |
| 1. Spike | fork | `lib/AgentLink` codec + link over USB on X4 and X3; a bare list screen; heap measured | hello/welcome/snapshot on hardware; heap numbers recorded here |
| 2. USB desk mode | fork | Screens 4.1 (list, request, detail, status), refresh policy, hold-to-approve, host tests, conformance via a USB↔WS bridge | approve and reply from the reader end to end on X4 and X3; conformance passes |
| 3. BLE | fork + agentlink | peripheral role in the fork env, pairing screen, radio ownership with the page turner | paired session approves over BLE on X4 and X3 |
| 4. Glance and more boards | fork | pending count on wake (USB connected), larger text via the capability, S3 and C61 boards (touch, PSRAM) | owner's call |
| 5. Wi-Fi LAN | agentlink + fork | only after per-link AEAD and a LAN listener in core | owner's call |

## 6. Checks

Fork: `bin/clang-format-fix`, cppcheck, host tests (`cmake -S test`, `ctest`),
the CI build matrix with the agentlink env added for X4/X3,
per-target size stats; hardware runs on the owner's devices (the fork's rules:
hardware before a PR). Core: `scripts/check`, a conformance run for the reader
through a bridge, and the StopWatch's checks after each core change.

## 7. Open questions

Answered on 2026-12-05: X4/X3 first; USB first, then BLE; generic transports in
core. Still open: alerts while reading a book (never, or a later opt-in), and
when S3 and C61 boards join.

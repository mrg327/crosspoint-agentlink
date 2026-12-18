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

Both envs rebuild the Arduino core (`custom_sdkconfig`) in a nested build. Pin its PlatformIO core
once first, as CI does ([First-time toolchain setup](../contributing/getting-started.md#first-time-toolchain-setup));
`scripts/check_pio_scons.py` stops a build early when the pins disagree.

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
  (`ARDUINO_USB_MODE=1`, `ARDUINO_USB_CDC_ON_BOOT=1` in `[base]`); the RX queue (6 KB; 10 KB with the X4 Pro's 8 KB
  `max_msg`) is set before `Serial.begin` the same way. TinyUSB is only started by USB Drive.
- **USB detection.** The X4 Pro has no USB detect line: `isUsbConnected()` falls back to the
  charger, which reads "unplugged" once the battery is full. On S3 the link follows the USB host
  instead (`HWCDC::isPlugged()`, the SOF watchdog), and treats it as gone only after 2 s without
  SOF, so the watchdog's short flaps do not drop the link.
- **USB Drive.** USB Drive hands the USB PHY to TinyUSB MSC. In `agentlink-x4pro` the rebuilt core
  (light sleep, research/power.md) gets TinyUSB from `components/arduino_tinyusb` (MSC only; its
  README). The first device test of the start-order fix failed; its follow-up is not yet tested on
  hardware. The drive enumerates as `303A:0002`, so only the Serial/JTAG port is `303A:1001`. If a
  reset or deep sleep skips the PHY handoff, boot hands the PHY back to Serial/JTAG. The main
  loop's exclusive-storage branch calls `agentlinksvc::stop()` and holds off light sleep (it stops
  the OTG controller's clock): the link is freed and stays off until the reboot that always ends
  USB Drive; nothing writes or reads serial meanwhile. The activity starts TinyUSB from its first `loop()`, which that branch runs
  after the stop and the hold, so the host never enumerates during BLE teardown.
- **Home.** The cover-grid home (PSRAM boards) gains an Agents tab, last after Settings, with the
  USB icon; waiting requests show as a black disc with the count (`9+` past nine) on its top
  right corner. Left/Right and touch reach it like the other tabs.
- **Memory.** The 18 KB link is one `new` of more than 4 KB, so it lands in PSRAM on its own
  (`CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL=4096`); the RX queue stays in internal RAM.
- **Sessions and questions.** `platformio.agentlink.ini` sets `AGENTLINK_MAX_SESSIONS=15` (8 without
  it), `AGENTLINK_MAX_ATTENTIONS=4`, and 6 questions of 6 options each (`AGENTLINK_MAX_QUESTIONS`,
  `AGENTLINK_MAX_QUESTION_OPTS`; 4 × 4 without them). After a restart the daemon may bring back up
  to 16 open app sessions; the model keeps 15, and a 16th takes the place of the lowest-ranked one.
  16 would need a new NVS format for the stored day ledger: its ring (`LEDGER_RING` in
  `lib/AgentUi/include/AgentUi/Colophon.h`) is 16, and it must stay larger than `MAX_SESSIONS`.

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
daemon holds the port, a serial monitor cannot; close one to use the other. The keyboard's line,
character delete and batched taps need core at `e9b4fe9` (proto 0.27) or later; an older daemon
gets the pre-0.27 keyboard. The quick-reply tiles need core with proto 0.28 (issue
20261207-82c5); an older one draws no tiles key. Word selection, paged review and typed answers
to questions need a daemon with proto 0.32 ([Proto 0.32](#proto-032-editing-any-word-and-typed-answers));
an older one gets the 0.28 keyboard and pick-only forms.

## What works

- **Link.** While USB is connected the main loop runs the link: hello every 3 s until welcomed,
  pong to the daemon's 5 s pings, a new hello after 12 s of silence (on BLE, where the daemon does
  not ping: its own ping after 60 s quiet, a hello after two unanswered), and a fresh hello (so a fresh
  welcome and snapshot) when a frame arrives damaged. Unplugged, the link is freed: the only cost is
  a connection check per loop pass. hello: proto `[0, 36]` (with `caps.ql`, see [Proto 0.32](#proto-032-editing-any-word-and-typed-answers), and `caps.tc`, see [Proto 0.33](#proto-033-text-limits); session follow: [Proto 0.34](#proto-034-session-follow); list curation: [Proto 0.36](#proto-036-this-readers-list)), class desk, feats focus, ack, approve,
  reply, and keys (8, inside `feats`' 0..8; the daemon gates it on proto ≥ 0.7) on a touch screen
  (the X4 Pro); `uid` is the chip MAC (6 bytes) then two zero bytes. 0.27 is KEYS editing (core
  e9b4fe9): the daemon sends `kb_cands.line`, a `kb_cands` before each `kb_pick` / `kb_del` /
  `kb_send` result and one `kb_cands` for queued strokes only to a device whose minor is ≥ 27
  (`KEYS_EDIT_MINOR`); nothing else in 0.27 asks anything of the device. 0.28 is quick replies
  (core 20261207-82c5): `kb_replies` reaches only a device whose minor is ≥ 28
  (`KEYS_REPLIES_MINOR`), and the device sends `kb_reply` only for a tile it was sent.
- **Serial console still works.** Frames and text share the port: `CMD:` lines (screenshots, test
  hooks) are split out of the stream and handled as before; logs go out between frames.
- **Reader UI** (design canvas "Reader agent flow", frames 1-8). Glyphs over words, black and
  white only, touch for small gestures; the side keys mean previous / next on every Agents screen.
  *Folio replaces the screens below* ([overhaul/PLAN.md](overhaul/PLAN.md) §7, the owner's sheet
  [overhaul/MORNING.md](overhaul/MORNING.md)): the tiles are the Deck (§7.2), the request and
  session screens are Focus (§7.5 to §7.8), the message reader is Review (§7.9), and the banners
  keep the rules written here in a new look, with pips in the corner instead of the dot and a
  frontlight pulse (Pulse, §7.1). The keyboard, its tiles and pairing are as written here.
  - **Banner.** A request still waiting 2 s after it arrived (a request answered at the terminal
    inside the daemon's window never shows) puts a black 56 px banner over the page's top lines,
    with no reflow: the needs-you disc, the project and a chevron. One fast refresh; it goes by
    itself when the request is answered anywhere. A tap opens the request; a swipe left or right
    that starts on it hides it and leaves a 14 px dot in the top right corner. Swipes elsewhere still
    turn pages. EPUB only for now; TXT and XTC keep the dot.
  - **Done banner.** When an agent's turn ends, the same 56 px slot shows a white banner with a 3 px
    black rounded border: the done glyph (a ring with a check; the error glyph, a disc with ×, for
    `error`), the project and the chevron. It shows for a session in `done` or `error` whose
    `seen` (key 10) is false, when a session delta moved it there while this link was up and that
    delta did not carry `hush` (key 26: the user was looking at that terminal). A waiting request
    takes the slot first; the done banner comes back once the request is answered if the session
    is still unseen. With several, the most recent finish shows; hide it and the next one shows. A
    tap opens the agent's last message (Back returns to the page) and sends `ack`, so the session is
    seen on every device; a sideways swipe hides it and sends `ack`, leaving no dot. It goes by itself
    when `seen` turns true (acked anywhere), when the session leaves `done` / `error` (a new turn),
    or when it ends. One fast refresh to show it, one to clear it. While it shows, a swiped-away
    request's dot is under it and comes back with the page after.
    - *No delay.* The request banner waits 2 s because the request may still be answered at the
      terminal. A finish has nothing to wait for: a turn that ends in front of its terminal says so
      on the same delta (`hush`), so the banner can show at once.
    - *Snapshots never start one.* A snapshot carries no `hush`, and `seen` stays false for every
      turn that ended at the PC with no device to ack it, so the snapshot after linking would pop
      banners for turns already read on the PC. Only a delta into `done` / `error` for a session
      the device already held counts (`Session::finished`, numbered by arrival, in `Link.cpp`); a
      session first seen finished stays quiet, as core's done-buzz table has it. A snapshot keeps
      a banner already counted while the session stays finished and unseen, and clears it once
      `seen` is true. So a turn that ends while the link is down shows no banner after it; the
      Agents tiles show it done.
  - **Request.** Header (back, project, the Claude spark), the kind glyph and the title, the text in
    a box (swipe up/down pages it), then the answers: Allow (black) and Deny as big buttons, Always
    and Open on PC below. Allow and Always need a 1 s / 1.5 s hold (the daemon refuses shorter
    holds); held long enough, it buzzes (no refresh; with vibration off the button inverts
    instead), and a short tap sends nothing; its hold mark inverts and "Hold to confirm" shows under the answers. Option and question requests list their choices as rows ([questions](#questions-on-the-reader)). Answered here or on the PC, the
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
    `Session::steps`), so a session seen only after a reboot starts with none. When the daemon
    offers keys (`welcome.keys`) and the session can take input (no open request, not `input`), a
    black keyboard button sits beside Open on PC, both glyph only.
  - **Last message** (frames 9-11; core PROTOCOL.md §6e, proto 0.18). The session keys 36-38 (`lm`,
    `ll`, `lp`) are kept per session. With a message (`lm` ≠ 0) the session screen puts the steps
    on one row of 72 px tiles beside the state and age, and below them a 300 px card: the bubble
    and a chevron (no page count: the reader's pages are known only once the text is fetched; an
    estimate said "1 / 10" for 11 pages on hardware), then the 160-byte preview
    in the body font (NotoSans 14, the reader's default book size), cut with an ellipsis. Under
    privacy meta (`lp` empty, `ll` > 0) the card shows the bubble alone and does nothing. Below:
    keyboard (black) and PC (outlined), glyph only.
  - **Message reader** (frames 10, 10b). A tap on the card fetches the whole text (`cmd detail
    {sid, arg: off}` without a rid; `detail` chunks are kept only for that sid and `lm`; a missing
    chunk is asked for again from where the text stopped, up to three times; a new `lm` mid-fetch
    restarts it, `lm` 0 ends it as stale; `denied` under privacy meta) and lays it out as pages in
    NotoSans 14, wrapped as the request box is (`agentscreens::wrapLines`). Header: back, project,
    battery, bubble. The side keys and a swipe left or right turn pages; page dots at the bottom
    ("3 / 9" past seven pages) and the side tabs. The last page holds the black keyboard button
    above the dots (a page of its own when the text fills it). The text is never logged (sizes
    only: `message sid 3: in, 1834 bytes, 4 pages`).
  - **Keyboard** (frame 11; core PROTOCOL.md §6a, KEYS). Tap or swipe: no trail, no per-key
    flash, no repaint per tap or swipe. Header: back, project, battery, keyboard. A 150 px text box, the candidate
    strip (four cells, the typed one bold and underlined; a tap is `kb_pick`), and QWERTY keys of
    44 × 62 px with 3 px gaps: `qwertyuiop`, `asdfghjkl`, `?12 zxcvbnm ⌫`, then space and Send
    (black, the return glyph). `?12` swaps in the symbols layer (`1234567890`, `-_./:~=+@`,
    `#%&*?!'`, `abc` back) on the device, which sends `kb_start` again with the same kid. On entry
    the geometry goes out in display px (`kb_start`, 29 keys with `⌫` as 0x08: the spec still
    lists it and a daemon below 0.27 needs it; Send is not a key the daemon reads). While a finger
    is down its path is sampled every loop pass (`agentlink::StrokePath`: points 3 px apart or
    more, ms since touch-down, 200 points in the activity, no heap; a longer path is thinned
    evenly, keeping its first and last points, never cut). On lift (`classifyStroke`):
    - *Tap:* the path's extent (larger of width and height) under 18 px and the finger still on
      its key: a `kb_stroke` of two points (touch-down and lift), or the key's own action (`?12`,
      `⌫`). Off its key: nothing.
    - *Swipe:* 18 px or more, started on a letter key of the letters layer: one `kb_stroke` with
      the whole path, one envelope of up to 1.2 KB (the spec has no chunking; BLE fragments it at
      the MTU). It may leave its start key. The daemon decodes the word (SHARK2), types it after a
      space (a swipe after a word or a tap run always starts a new word; after a symbol it glues
      on) and answers `kb_cands`, as for taps.
    - *Space:* a touch that starts on space is a space however the finger moved or where it
      lifted, sent as a tap at its touch-down point: a space always ends the word (core issue
      20261207-45b6).
    - *Nothing:* 18 px or more from `⌫`, `?12`, Send, the strip or the symbols layer (tap
      only), as before; so the `⌫` and Send holds keep working.
    - *Back edge.* The SDK's edge swipe (`wasBackGesture`: starts in the left 25 %, 120 px, and
      moves right in under 700 ms) covers `q w e a s z`. A swipe from a letter key 24 px or more
      from the left edge is a word, and its lift is not offered to Back; one that starts closer
      (the left half of `q`) is never a word: Back if the SDK says so, else nothing. Space, `?12`,
      the box and the strip keep the SDK's band.
    - *Touch rate.* The first swipe of 200 ms or more after boot logs `keys: touch rate H Hz (N
      samples in T ms, M Hz moving), K points kept`.
    - Either way the daemon types into the terminal (Kitty) and answers `kb_cands`.
    - *Text box.* From a daemon with proto 0.27 it shows `kb_cands.line`, the composition's last
      ≤ 120 bytes (the latest `kb_cands` only: the daemon answers taps that queued up once, for the
      latest `seq`, and the device never waits for one per tap). The current word, the text after
      the line's last space, is bold and underlined while a tap run or its candidates are open.
      After a space tap the line ends in a space (the daemon types it with the next word): the
      words are plain and a short bar marks where the next word goes; a `⌫` then takes back only
      that space (core issue 20261207-0ffb).
      Below 0.27 the box is the device's mirror of the daemon's words (keys.rs), rebuilt from each
      `kb_cands` in order: a letter tap's typed candidate replaces the current word while the tap
      run is open, a new run or a swipe appends (a swipe ends the run), space ends the word, `⌫`
      drops the last word, a symbol glues to the word before and after, a pick swaps the last word.
    - *Backspace.* From 0.27 a tap is `cmd kb_del {sid, arg: 1}`, one character (in a tap run the
      daemon drops the last tap and decodes again); a press of 600 ms or more is `arg: 0`, the
      whole word. Decided on release (no feedback while held). Below 0.27 it stays a stroke on the
      0x08 key (the word), and `arg: 1` is never sent: an older daemon ignores `arg` and would
      erase the word.
    - *Send.* Held 1 s (the daemon's guard; let go sooner and nothing is sent, the strip says
      "Hold" at the next repaint); on `result ok` the keyboard closes with `kb_end` 0 (keep) and the
      screen goes back to the session (from the message reader too).
    - *A request waits.* While the model holds a request (permission or question) for the
      session, the daemon refuses typing (`denied`). The strip then shows the needs-you disc
      instead of the candidates (one fast refresh when the request arrives or a refused tap
      pauses); a tap on the strip opens the request screen over the keyboard (request only: it
      never shows the session). Answered there or on the PC, it closes and the keyboard comes back
      with its text; taps type again. A `denied` with no request in the model (a question or a
      selection list the device does not hold) shows a cross. `unsupported` (not Kitty): the
      crossed-out PC, and the keys are hatched and off. Back sends `kb_end` 0 and leaves.
    - *Quick replies* (core PROTOCOL.md §6a, proto 0.28). With a 0.28 daemon a bolt key sits left
      of space. The daemon sends the keyboard's tiles when it opens (`kb_replies`: up to 8 glyph
      ids, from its `~/.agentlink/tiles.txt` or its defaults yes, no, continue, stop, tests,
      commit, explain, undo); the device keeps only the ids (104 B). The bolt swaps the strip and
      the letter rows for a 2 × 4 grid of tiles, each a 48 px glyph with its word under it (an id
      with no glyph here: the word alone, bold); the keyboard key in its place swaps back. A tap on
      a tile sends `cmd kb_reply` with its index (`keys: tile i -> id`): the daemon puts the tile's
      text into the line (after a space unless it is empty) and answers the new `line` before the
      result. The keys come back, and the swap and the new line show in one fast refresh at the
      pause, once the daemon answered (at most 1.5 s). Send is then held as for typed words: a
      tile never sends. The swap itself is a repaint at the pause, like a layer switch, and sends
      nothing. A request arriving, or Send let go early, brings the strip back to show it.
    - *Editing any word* (proto 0.32, `kb_sel`). A tap on a word in the text box selects it: the
      word is drawn inverted, and the strip shows that word's own candidates and a Delete cell.
      A tap on the same word, or on empty space in the box, clears the selection. While a word is
      selected: letter taps and a swipe spell it again in its place; a candidate replaces it and
      it stays selected; `⌫` (tap or hold) and Delete erase it and clear the selection; space only
      clears the selection; a symbol, a tile or Send clears the selection and then acts at the end
      of the text, as before. The daemon types every change again from that word to the end; the
      terminal never gets cursor keys. A tap selects only after the daemon has answered every
      earlier touch, so the byte offsets match its text. Only words in the box's line (the last
      120 bytes) can be tapped here; the review reaches the rest.
    - *Review* (`AgentReviewActivity`, header "Read it all"). Hold the text box 600 ms or more
      (`TEXT_HOLD_MS`) and let go: a full screen shows the whole text, fetched in pages of up to
      1024 bytes (`kb_text`). The side keys or a swipe turn the page; Back returns to the keyboard
      with no change. A tap on a word selects it and goes back to the keyboard with that word
      selected. Send at the bottom is held 1 s, as on the keyboard (Done in an answer keyboard: a
      tap). A page that fails shows a cross and "Retry"; tap it to fetch again. Below 0.32 the
      review shows only the keyboard's own line: no paging and no word taps.
    - *Answer keyboard* (proto 0.32). A question's Text or Number box, or its Other row, opens
      the keyboard for that question (`kb_start` with `rid` and `qi`). It types nothing into the
      terminal and works while the question is open. Send reads Done and needs no hold: the
      daemon keeps the text as the question's draft and closes the keyboard, and the form comes
      back. Nothing goes to the agent until Send answers is held on the form. Back keeps the text
      typed so far as the draft. Word editing, review and tiles work as above.
- **Memory.** The 18 KB link is one `new` of more than 4 KB, so it lands in PSRAM on its own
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
daemon holds the port, a serial monitor cannot; close one to use the other. The keyboard's line,
character delete and batched taps need core at `e9b4fe9` (proto 0.27) or later; an older daemon
gets the pre-0.27 keyboard. The quick-reply tiles need core with proto 0.28 (issue
20261207-82c5); an older one draws no tiles key. Word selection, paged review and typed answers
to questions need a daemon with proto 0.32 ([Proto 0.32](#proto-032-editing-any-word-and-typed-answers));
an older one gets the 0.28 keyboard and pick-only forms.

## What works

- **Link.** While USB is connected the main loop runs the link: hello every 3 s until welcomed,
  pong to the daemon's 5 s pings, a new hello after 12 s of silence (on BLE, where the daemon does
  not ping: its own ping after 60 s quiet, a hello after two unanswered), and a fresh hello (so a fresh
  welcome and snapshot) when a frame arrives damaged. Unplugged, the link is freed: the only cost is
  a connection check per loop pass. hello: proto `[0, 36]` (with `caps.ql`, see [Proto 0.32](#proto-032-editing-any-word-and-typed-answers), and `caps.tc`, see [Proto 0.33](#proto-033-text-limits); session follow: [Proto 0.34](#proto-034-session-follow); list curation: [Proto 0.36](#proto-036-this-readers-list)), class desk, feats focus, ack, approve,
  reply, and keys (8, inside `feats`' 0..8; the daemon gates it on proto ≥ 0.7) on a touch screen
  (the X4 Pro); `uid` is the chip MAC (6 bytes) then two zero bytes. 0.27 is KEYS editing (core
  e9b4fe9): the daemon sends `kb_cands.line`, a `kb_cands` before each `kb_pick` / `kb_del` /
  `kb_send` result and one `kb_cands` for queued strokes only to a device whose minor is ≥ 27
  (`KEYS_EDIT_MINOR`); nothing else in 0.27 asks anything of the device. 0.28 is quick replies
  (core 20261207-82c5): `kb_replies` reaches only a device whose minor is ≥ 28
  (`KEYS_REPLIES_MINOR`), and the device sends `kb_reply` only for a tile it was sent.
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
  - AskUserQuestion requests (`qs`): toggle rows per option, then Send answers (1 s hold). Typed
    answers and the other question kinds: [Questions on the reader](#questions-on-the-reader).
  - Deny, Dismiss (ack), Open on PC (focus with the rid) are single presses.
  - The screen closes when the request is answered or cleared; a refused command shows "Not
    accepted: <daemon message>" in the header.
- **Reading is not disturbed.** No popups, no refresh of its own while a book is open: when a request
  waits, a small dot is drawn in the top right corner of the next page the reader paints anyway
  (EPUB, TXT and XTC).
  The home menu row reads `Agents  ! <n>`. Agents from the reader menu is pushed over the book;
  Back returns to the same page.
- **Memory.** The link is one allocation of `sizeof(Link)` = 18.2 KB (4.1 KB frame buffer, 4.1 KB
  detail text, shared by a request's full text and a last message, one at a time; 7.9 KB model: 8
  sessions with their 160-byte previews, 2 requests; 0.9 KB for the keyboard's last 8 `kb_cands` and 121 B for the latest `line`, 105 B for the quick-reply tile ids), made when USB comes up and freed when it goes.
  The USB RX queue is 6 KB from boot (it must exist before `Serial.begin`). Total ~22 KB, under the
  40 KB budget.

## Proto 0.36: this reader's list

Core PROTOCOL.md §6m. `PROTO_MINOR` is 36. The user chooses which sessions this reader lists. The
sessions keep running on the PC, and other devices' lists do not change. Nothing is removed
automatically.

- **Remove resting sessions** (`cmd tidy`): the Deck's list cell (between the legend and the pin),
  or Confirm held 1 s on button boards, opens a menu. Cancel is first and chosen. The daemon sends
  `gone` for each resting session (not working, not waiting for the user, not selected).
- **Bring all back** (`cmd restore`): the same menu. The daemon sends the removed sessions again.
- **Remove from this reader** (`cmd evict`): the last row of an agent's sheet (More), held 1 s like
  Stop. It works on a working session too. The reader goes back to the Deck. If it was the
  selected session, the daemon also sends `sel` with nothing selected, and the reader stays on the Deck.
- A removed session comes back as an ordinary `session_upd` when it needs the user (input, a
  request or attention) or is picked on another device.
- The same command is sent at most once in 2 s (`CURATE_GAP_MS`), so a double tap sends one.
- The reader handles no new message. A daemon below 0.36 gets none of these commands: the list cell
  and the sheet row do not show.

The proto 0.35 rich last messages (`caps.rich`, `blob`) are still not claimed.

## Proto 0.34: session follow

Core PROTOCOL.md §6k. Several devices can show the same session:

- When the user opens a session on the reader (a Deck row, Home's lead, or a swipe on an agent's
  head), the reader sends `cmd view` with its sid, and the other devices follow.
- When the user picks a session on another device, the daemon sends `sel`. On the Deck or an
  agent's Focus screen, the reader opens that session and sends nothing back. It waits while the
  user is on a request or in the middle of an act, and waits for a session it does not have yet.
- `sel` with sid 0 (nothing selected, no uid) keeps the reader where it is.
- A book, Home and the other screens do not follow: reading is not disturbed.
- A daemon below 0.34 gets no `cmd view`, and the reader ignores a `sel` from it.

## Proto 0.33: text limits

Core PROTOCOL.md hello `caps.tc` (agentlink #28), from proto 0.33. The hello says, in
`caps.tc`, the charset the reader draws and how many UTF-8 bytes of each agent text it keeps
(`AGENTLINK_TC_*` in `lib/AgentLink/include/AgentLink/Model.h`; a missing key is the protocol
default). The daemon cuts a longer text on a character boundary and ends it with "…".

| Board | cs | Limits (bytes) | `max_msg` |
| ----- | -- | -------------- | --------- |
| C3 (`agentlink`) | 0, Latin-1 | the defaults | 4096 |
| X4 Pro (`agentlink-x4pro`) | 1, Unicode | title 120, text 640, opt 48; the rest the defaults | 8192 |

- **Unicode.** With cs 1 the daemon sends a request's title, text and options, and a question's
  header, text, labels and descriptions as the agent wrote them (no Latin-1 fold). The UI fonts
  draw Latin, Cyrillic, Hebrew and Vietnamese; a missing glyph (CJK, emoji) draws as U+FFFD.
  Right-to-left text is not reordered.
- **Where the longer texts show.** A title on the Deck and Home leads (2 lines); a command in
  Focus (up to 640 bytes without fetching the rest); a whole option row. Focus's one-line title
  stays 40 bytes. A question (aq) and the closing question (sq) keep their defaults: Focus shows
  about that much, and a larger view would pass its 6 KB.
- **Memory (X4 Pro).** The link grows by 6.7 KB (58.2 to 65.0 KB on the host build), in PSRAM: a
  4 KB larger frame buffer and the longer request texts. The BLE reassembly buffer grows by 4 KB
  (PSRAM) and the USB RX queue by 4 KB (internal RAM), for the 8 KB `max_msg`.
- **Older daemon.** A daemon below 0.33 ignores `caps.tc`: texts arrive folded to Latin-1 at the
  default lengths, as before.

## Proto 0.32: editing any word and typed answers

Core PROTOCOL.md §6a (KEYS) and the questions part of 0.32. On the device: `PROTO_MINOR`,
`KB_SEL_MINOR` and `QUESTIONS_MINOR` are 32 (`lib/AgentLink/include/AgentLink/Link.h`). The device
uses the new messages only when the daemon's minor is 32 or more (`Link::kbSelecting()`,
`Link::peerMinor()`); the daemon sends the new keys only to a device at 0.32 or later.

### Questions on the reader

A form shows one question at a time, as before. By kind (`ask_q.qk`):

- **Choice.** One row per option, with its description on a second line when all rows fit. A
  circle marks a single-choice question, a square a multi-choice one; filled when picked.
- **Yes / No** (bool). Two rows, Yes and No, picked as for a choice.
- **Text, Number.** One box. It shows the draft, else the daemon's default text (`dt`) as a hint,
  else "Type". A tap opens the answer keyboard (above). The daemon checks that a Number draft is a
  number.
- **Other.** When the question allows a typed answer (`ot`), a last row "Other" opens the answer
  keyboard. With a draft it reads "Other: <text>" and is the answer while no option is picked;
  picking an option wins and the draft is not sent.

Defaults: `df` picks options when a form opens with no picks kept for it. `dt` is only a hint, not
a draft: to accept it, open the keyboard (it opens with that text) and tap Done.

Send answers shows once every question has a pick or a draft, and is held 1 s. A refusal (for
example "not a number") shows in the header, and the form turns to the question the daemon names
(`result.qi`). The device keeps only a 48-byte preview of each draft, for one request at a time
(`AnswerDraft`); the full text stays in the daemon with the request and goes when the request goes.
Drafts are never logged.

What the agent gets: for Copilot, typed values (a bool is `true` / `false`, a multi-choice is a
JSON array of labels, a number is a JSON number, Other is the draft); for Claude, the labels
("Yes" / "No"). The daemon holds a form only when this reader can show it (`caps.ql`, 6 questions
of 6 options on the X4 Pro); a larger form is answered on the PC.

With a daemon below 0.32: Text and Number boxes read "Answer on PC" and do nothing, there is no
Other row, and a form with such a question has no Send answers. The keyboard has no word selection,
and the review shows only the last line, with no paging.

### Wire changes

| Message | 0.32 change |
| --- | --- |
| `hello.caps` key 11, `ql` | `[qn, qo]`: questions per request, options per question the device keeps (`MAX_QUESTIONS`, `MAX_QUESTION_OPTS`). Absent means `[4, 4]` |
| `ask_q` | 4 `qk` (0 choice, 1 bool, 2 text, 3 number); 5 `df`, default picks as a bitmask; 6 `dt`, default text, at most 48 B; 7 `ot`, a typed Other is allowed; `o` up to 8 |
| `kb_cands` | 6 `tl`, the whole text's length in bytes, including a pending space; 7 `sel`, the selected word as `[off, len]` (absent: none) |
| `cmd kb_sel` (op 33) | `arg`: a byte offset; no `arg` clears the selection |
| `cmd kb_text` (op 34) | `arg`: the start offset. Answer: one `kb_text` (mt 33: 0 kid, 1 off, 2 text at most 1024 B, 3 tl, 4 sel), then the result |
| `kb_start` | 3 `rid`, 4 `qi`: an answer keyboard for that question |
| `cmd answer` (op 19) | 10 `tx`: bit i means question i is answered by its draft. `aids` (key 8) is left out when `tx` is present |
| `result` | 4 `qi`: the question a refused answer names (key 3, `pos`, is a map) |

Rules:

- **kb_sel.** An offset inside a word selects it; on a space, the word after it; at or past `tl`,
  or no `arg`, clears. The daemon answers one `kb_cands`, then `ok`. No keyboard open: `stale`.
  It is allowed while typing is refused. The device sends it only when nothing of its own is
  unanswered.
- **Edits on a selected word.** Letters or a swipe spell it again; a pick replaces it and keeps it
  selected; `kb_del` erases it and clears the selection; space only clears; a symbol, `kb_reply`
  or `kb_send` clears the selection and then acts at the end.
- **kb_text.** An offset inside a character moves back to its start; at `tl` the page is empty;
  past `tl`, an empty page at `tl` and `stale`. No keyboard open: `stale` and no page. The text is
  `<private>` in the daemon's logs and traces.
- **Answer keyboard.** Its text starts from the draft, else `dt`, else empty. An unknown `rid` is
  `stale`; a bad `qi` or a question with no typed answer is `denied` (the device then closes the
  keyboard as Back does). `kb_send` is Done: no hold, nothing typed, the draft kept, the keyboard
  closed, and no answer sent (no automatic `tx`); empty text clears the draft. `kb_end` with arg 0
  keeps the text as the draft; arg 1 leaves the draft as it was.
- **Answer.** Each question has a pick or a `tx` bit, not both. A `tx` bit needs a draft that is
  not blank and a Text, Number or Other question; a Number draft must be a number. A refusal leaves
  the request open.
- **Fallback.** A device below 0.32 gets none of the above and today's 4 × 4 forms. A 0.32 device
  on an older daemon sends no `kb_sel`, `kb_text`, answer `kb_start` or `tx`.

### Hardware test: word editing, review and questions

On the X4 Pro with a 0.32 daemon, in Kitty, watching the `ALINK` log:

1. Type "the quick brown fox". Tap "quick": it is inverted, the strip shows its candidates and
   Delete. Swipe "slow": the terminal and the box read "the slow brown fox", "slow" still selected.
2. Tap a candidate: it replaces the word and stays selected. Tap the word again: the selection goes.
3. Select "brown", tap `⌫`: "the slow fox", nothing selected. Select "slow", tap space: only the
   selection goes. Select "the", then tap the bolt and the "yes" tile: "yes" goes at the end.
4. Type over 120 bytes. Hold the text box 0.6 s: "Read it all" shows the start; the side keys turn
   pages. Tap a word on page 2: the keyboard comes back with it selected. Back from the review
   changes nothing. Hold Send there 1 s: the text is sent and the keyboard closes.
5. A Copilot form with a choice, a yes / no, a text and a number question: default picks are set;
   the text box shows the default as a hint and Send answers is not shown. Open the text box's
   keyboard, tap Done (no hold): the form comes back with the default as the answer.
6. Type "abc" as the number and Done, then hold Send answers: the header shows the refusal and the
   form turns to the number question. Fix it and send: the agent gets typed values.
7. Choose Other on the choice question, type a word, Done: the row reads "Other: …". Pick an
   option: it wins.
8. With a daemon below 0.32: the text box reads "Answer on PC", no Other row, and holding the text
   box shows the last line only.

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
| Connection parameters | 15–30 ms interval, latency 0, 4 s supervision timeout; after 10 s without input, with no request waiting, no keyboard, update or pairing, standby: 60–75 ms, latency 4, 5 s (`LinkPower.h`). Asked 1 s after the link is encrypted, once per change, and not at all when the live ones already meet them (asked at connect, the update collided with a bonded PC's encryption start: MIC failure, `0x23d`) |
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
- The **Bluetooth tile** (swipe-down panel) is the radio's master switch in this build (below). Off:
  no BLE at all, USB only.
- BLE runs only when nothing else wants the radio: never with Wi-Fi on, never while the page turner
  runs, starts or stops, and it gives the radio back when the page turner asks (the page turner's
  start task waits in `releaseCaches()` until the main loop has stopped it). It starts only with the
  page turner's S3 heap room (`RadioPolicy.h`, `kS3Profile`); a refused or failed start waits 10 s.
- USB Drive and sleep turn it off. While the reader sleeps there is no radio, as there is no USB link.
- While the radio is up the CPU stays at full speed (the page turner does the same); auto-sleep is
  unchanged, so an idle reader still sleeps and the radio goes with it.
- Advertising: every 100-150 ms for 30 s after the radio starts or a PC disconnects, then every
  1-1.5 s. None while a PC is connected (one connection). A connected PC that does not welcome the
  link within 60 s (pairing aside) is dropped so the reader advertises again; each further drop with
  no welcome in between waits twice as long, up to 8 min.

### The Bluetooth tile

The panel's Bluetooth tile, Settings > Bluetooth's first row (labelled "Bluetooth" in this build) and
the reader menu's page turner row all flip one setting, `SETTINGS.ble.enabled`
(`blePageTurnerEnabled` in `settings.json`). Upstream it is the page turner's switch only; in
`agentlink-x4pro` it is Bluetooth as a whole:

- **Off:** no radio. `TransportInputs::bluetoothOff` makes `bleAllowed()` false (host-tested), so
  agentlink BLE stops and stays off, even when forced with `CMD:ALINK BLE`; USB still works. The page
  turner stays off as upstream. Log: `bluetooth off: no radio, USB only`, then `ble off (bluetooth
  off): heap free …` if the radio was up.
- **On:** agentlink BLE as above, and the pair window opens for 2 min (`pair window open 120 s
  (bluetooth on)`). The page turner runs too, but only for a chosen remote (`blePeerAddr`): with none
  it never scans or takes the radio by itself (`radioVerdict` answers `NoBond` in a book and
  `NotReading` at Home, as upstream), and Settings > Bluetooth starts it only for a chosen remote,
  or when the user picks Scan for Remotes or Paired Remotes there (it then stops agentlink BLE first,
  `ble off (page turner)`, since the screen starts the stack on the main loop). Non-AgentLink builds
  are unchanged.
- **Default and migration.** The switch defaults to on here (a settings file without the key reads
  as on). A reader updated from a build where the switch was the page turner's alone, saved off,
  comes up with it on once (`bluetooth switch on (once, for the agentlink BLE link)`), so the BLE link
  does not drop with the update; the NVS key `btmaster` in namespace `alink` marks that done, so a
  later choice of off sticks. A full-flash `firmware.factory.bin` erases it (the next boot turns the
  switch on once more).

Log lines (`ALINK`): `transport usb -> ble (mode auto, usb host 0)`, `link up transport usb|ble`,
`link down transport usb|ble (why)` (plus the old `USB up: …` and `…: link freed`), `ble on as
AgentLink-XXXX: heap free a -> b`, `ble off (why)`, `ble deferred: heap …`, `ble connect (handle h,
reconnects n)`, `ble disconnect (reason 0x..)`, `ble ready: subscribed, encrypted (mtu m)`, `ble mtu m` (each MTU
exchange; `ready` can come before it),
`ble params: interval i ms, latency l, timeout t ms` (at connect and each update), `ble params asked: …`,
`ble central sent no welcome: dropped` (see Advertising above),
`pair start: passkey 123456 on the screen` (the passkey only in builds with the serial test hooks),
`pair ok|failed`, `pair cancelled: advertising paused 30 s`, `pair refused: a bonded PC asked to
pair (…)`, `pair window open 120 s (why): …`, `pair window open (Agents screen waits for the PC): …`,
`bluetooth off: no radio, USB only` / `bluetooth on`.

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

**A PC with a bond here pairs again only in a pair window.** A Pairing Request from a PC the reader
already holds a bond for (NimBLE's repeat pairing, or a PC it holds an LTK for) is refused at once:
the bond is kept, the link is dropped, no passkey screen, and the PC's next connect encrypts with the
bond (`pair refused: a bonded PC asked to pair (its bond|our key), dropped to encrypt`). A PC that
really lost its side of the bond (Bluetooth reset, `bluetoothctl remove`) pairs again inside a pair
window, which opens:

- for 2 min when the Bluetooth tile is turned on;
- while the Agents screen shows no link ("Waiting for the PC", or the crossed-out PC over hatched
  tiles), and for 2 min after it leaves that state or closes (`pair window open (Agents screen waits
  for the PC)`, logged once each time it opens);
- for 2 min on `CMD:ALINK PAIR` (test hook).

A pairing closes it, as does Back on the pairing screen; `CMD:ALINK UNPAIR` also lets the PC pair
again. A PC the reader has no bond for pairs at any time, with no window. Before this, NimBLE-Arduino deleted the bond on any such
request and showed a passkey; a reader reset while linked showed one for 30 s (the SMP timeout) with
nobody typing (firmware a56e7095). `scripts/patch_nimble_repeat_pairing.py` gives the reader that say
(NimBLE-Arduino 2.5.1 has no callback for it); `test/test_patch_nimble_repeat_pairing.py`.

Hardware test (not run yet), reset while linked, on Linux with BlueZ and the reader paired:

1. Daemon linked over BLE (`link up transport ble`), the serial console open (any build with the
   test hooks; the cable in, `CMD:ALINK BLE`, `AGENTLINK_USB=0`).
2. Reset the reader by RTS (e.g. `python -m serial.tools.miniterm` with `--rts 1` then `0`, or
   `esptool.py --after hard_reset read_mac`). `CMD:ALINK BLE` is kept across the reset (NVS), so
   the radio comes up at boot with no USB fallback wait.
3. Repeat 10 times, waiting for the relink each time.
4. Pass: no passkey screen and no `pair start` line in any run; the daemon relinks within about 10 s
   of each reset (`ble ready: subscribed, encrypted`, daemon `link up`). A `pair refused` line is a
   pass (the stray request was dropped); note how many runs show one.
5. A run that still shows the passkey: keep its `pair start: … (peer addr type t[ rpa], window
   closed)` line, the daemon log and a `btmon` capture of that connect. Type 1 with `rpa` means the
   PC connected from a private address the reader did not resolve to its bond.

NimBLE's bond store is shared with the page turner's remote; the agentlink build makes room for six
bonds (`scripts/agentlink_nimble.h`) so a PC does not push the remote out.

A pairing with a PC the reader already has a bond for replaces it. NimBLE-Arduino 2.5.1's store
replaced it in RAM only (its NVS mirror compares entry counts, and a replacement keeps the count),
so after a reboot the reader had the old key and the PC's reconnect failed (MIC failure, `0x23d`).
`scripts/patch_nimble_bond_store.py` patches the libdep at build time: the old entry is deleted
first, then the new one added, both saved to NVS ("nimble_bond" layout unchanged).
`test/test_patch_nimble_bond_store.py` builds NimBLE's store on the host and shows both. A PC with
a public address takes NimBLE's repeat-pairing path, which deletes the bond first, so it was not
hit. A PC the reader does not know at connect, but whose identity address matches a bond, was: a
private address under a new IRK (the PC's Bluetooth state reset, with `Privacy = device` in BlueZ).

Hardware test (not run yet), on Linux with BlueZ:

1. Pair as above (`ALINK pair ok`). Note the PC's adapter address (`bluetoothctl show`).
2. On the PC only, forget the reader: `bluetoothctl remove <reader address>`. The reader keeps its
   bond (no `CMD:ALINK UNPAIR`).
3. `CMD:ALINK PAIR` (the reader keeps its bond, so the request needs the window), then pair again
   with `agentlink pair` and type the new passkey (`ALINK pair ok`). Without the window: `pair
   refused`, and the old bond stays.
4. Reboot the reader (reset button, or unplug and replug).
5. Pass: the PC reconnects encrypted with no pairing screen (`ble ready: subscribed, encrypted`), and
   no `ble disconnect (reason 0x23d)`. Without the patch, step 5 is a `0x23d` disconnect.
6. The path the patch changes: set `Privacy = device` under `[General]` in
   `/etc/bluetooth/main.conf`, restart `bluetooth`, pair, reboot the reader once (a normal
   reconnect). Then stop `bluetooth`, delete `/var/lib/bluetooth/<adapter>/identity` (BlueZ makes a
   new IRK), start it, `bluetoothctl remove` the reader, and repeat 3–5.

Hardware test (not run yet): the Bluetooth tile and the pair window, on Linux with BlueZ, the
reader paired and linked over BLE, the serial console open:

1. Tile off (swipe down, Bluetooth). Pass: `bluetooth off: no radio, USB only` and `ble off
   (bluetooth off)`; the daemon's link drops, or moves to USB with the cable in and the daemon's USB
   on (`link up transport usb`); `CMD:BATT` shows `ble 0`. `CMD:ALINK BLE` gives no radio either.
2. Reboot with the tile off. Pass: it stays off (`bluetooth off (saved)`), no `ble on` line.
3. Tile on. Pass: `bluetooth on`, `pair window open 120 s (bluetooth on)`, `ble on as AgentLink-XXXX`,
   and the PC relinks encrypted with no passkey screen (`ble ready: subscribed, encrypted`).
4. No remote chosen (Settings > Bluetooth > Paired Remotes empty), tile on, open a book for a minute.
   Pass: no `Reader BLE start requested` and agentlink BLE stays up.
5. Re-pair: on the PC `bluetoothctl remove <reader address>`; on the reader open the Agents screen
   (it shows the crossed-out PC). Pass: `pair window open (Agents screen waits for the PC)`;
   `agentlink pair` gets the passkey screen, `ALINK pair ok`, the link comes up. Repeat with the
   Agents screen closed and the window expired (more than 2 min since the tile or the screen): `pair
   refused`, no passkey.
6. Migration (once per device): flash a build from before this change, turn the page turner off in
   Settings > Bluetooth, flash this one. Pass: `bluetooth switch on (once, …)`, BLE links; turn the
   tile off and reboot: it stays off.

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
| `CMD:ALINK PAIR` | for 2 min a PC with a bond here may pair again (a new passkey replaces the bond); the Bluetooth tile and the Agents screen open the same window |
| `CMD:TAP fx fy [ms]` | a touch at a fraction of the screen as shown, held ms (any build with the test hooks) |
| `CMD:SWIPE ms fx1 fy1 fx2 fy2 …` | a finger down at the first point, through up to 16, lifted at the last after ms: `SWIPE_OK` / `SWIPE_ERR` |
| `CMD:BATT` / `CMD:BATT LOG` / `CMD:BATT CLEAR` | the battery now (`BATT_OK up … pct … mv … chg …`); the drain log's stored spans and the open one ([Drain log](#drain-log-x4-pro)); erase them |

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
reassembly buffer (`MAX_PAYLOAD`, 8 KB) and the received-message ring (8 KB), in PSRAM. The link is the same 18 KB
allocation as on USB, in PSRAM, made when a paired PC subscribes. Each start logs the internal heap
before and after (`ble on as …: heap free a -> b`).

### Untested

There is no radio where this was written: nothing here has run on hardware. Not yet seen: the
daemon finding and pairing the reader, the passkey screen on the panel (layout checked only as
ASCII renders of the glyphs), notify back-pressure on a 4 KB snapshot, the hand-over between the
page turner and agentlink BLE, the internal-heap figures (the stack's cost is the page turner's
measurement of NimBLE on this board, not this build's), and the six-bond store with existing bonds.

## Panel updates

Folio's screens follow the same rules, with one shared refresh cadence, fast opens and the Desk
mode floor; see [overhaul/PLAN.md](overhaul/PLAN.md) §6.5 and §11.1. What follows is the MVP's.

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

The last message and the keyboard (frames 9-11):

- **Session screen.** A message arriving or going (`lm`) changes the layout, so it repaints on its
  own once (the 3 s floor still applies); the preview rides along.
- **Message reader.** One half refresh on entry, after waiting up to 700 ms for the text, so a quick
  link costs one paint; a slower one paints the preview with "…" first and repaints once when the
  text is in. Never per chunk. Then one fast refresh per page turn, a half refresh every N.
- **Keyboard.** One half refresh on entry draws everything. After that taps and swipes change
  nothing on the panel (no trail while a finger moves): the text box and the strip repaint only
  once 500 ms have passed since the last touch and
  what they show changed (one fast refresh for a burst of taps, a layer switch, a pick, a delete
  or an error). From 0.27 the daemon answers a burst once; the repaint shows the latest line and
  never waits for an answer per tap. A request arriving for the session changes the strip to the
  needs-you disc: one fast refresh, at the pause; coming back from the request screen is the
  activity manager's one repaint. The renderer has no region update (the SDK's `FreeInkDisplay::displayWindow` is marked
  experimental and not exposed through `HalDisplay` or `GfxRenderer`), so it is a full-screen fast
  refresh; the fast waveform is differential, so only the changed pixels of the box and strip are
  driven. Send held long enough costs no refresh of its own: `result ok` closes the screen.
- Typing a sentence, about one fast refresh per word (each pause), plus one when leaving; a swiped
  word is one touch, so one fast refresh at most.

Measured before this, with Agents open during agent work: about two fast refreshes per tool call
(PreToolUse and PostToolUse), and no sleep while linked.

## Power (X4 Pro)

The first two changes from [research/power.md](research/power.md) (#5 and #6):

- **Clock.** The BLE radio no longer holds 240 MHz. Idle 3 s, the loop drops to 80 MHz and 50 ms
  slices as it does without the radio (240 to 80 MHz keeps the radio's 80 MHz APB). It stays at
  240 MHz and 10 ms while the keyboard is open, a pairing runs, a USB host is on the port (HWCDC
  flaps at 80 MHz; the cable pays), a request waits or an update runs or is on trial; each paint
  raises it for itself. The radio starts and stops at 240 MHz. `[PWR] cpu 80 MHz (idle)` and
  `cpu 240 MHz (busy)` log each change once; `CMD:BATT` reports `lowclk`.
- **Panel.** On every screen, 30 s after the last input and the last frame, the panel's clock and
  analog supply go off (`display.controllerIdle()`); the next paint's own sequence powers it up.
  On the SSD1677 this needs the freeink-sdk change that makes `controllerIdle()` power down
  (`feat: power the SSD1677 down on controllerIdle`); without it the call does nothing there, as
  before. X4 Pros that probe as `promoted SSD1677 -> UC8279` need the second one
  (`feat: power the UC8279 X4 down on controllerIdle`, POF). UC8179 batches are unchanged.

Hardware tests, on battery unless noted:

1. **Link across the switch.** Linked over BLE, Agents open, untouched: `cpu 80 MHz (idle)` after
   3 s. Make agents change state for 10 minutes: the screen follows, `CMD:ALINK STATUS` shows
   `linked 1` and `reconnects` unchanged. Answer a request from the reader after a minute idle.
2. **Taps after idle.** At 80 MHz, tap a tile: it opens at once (one 50 ms slice at most). Ten
   taps in a row after 5 s idle each: none lost.
3. **Typing.** Open the keyboard, wait 10 s, type a sentence and swipe two words: the clock stays
   at 240 MHz (no `idle` line) and the text box keeps up as before.
4. **Panel after idle.** Leave Agents 60 s, then make an agent change state, and press a button:
   both paint cleanly, no blank or faded frame, no extra flash. The same on a book page after 60 s.
   Repeat with a half refresh due (the Nth paint).
5. **Panel power log.** On the Agents screens, untouched: about 30 s after the last frame the log
   shows one POF (`8279x4_idle_POF` on a UC8279 unit), then nothing; the next frame logs one PON
   (`8279x4_PON`) and paints as a fast refresh, no flash.
6. **USB CDC.** With the cable and a host: no `idle` line, `CMD:SCREENSHOT` and `CMD:BATT LOG`
   come back whole, the USB link stays up. Unplug: `cpu 80 MHz (idle)` within 5 s.
7. **Pairing and update.** Pair a new PC from idle: the passkey screen, pairing completes. Send a
   firmware update from idle: no `idle` line until it is welcomed.
8. **Run A'** ([research/power.md](research/power.md), Measurement plan): as run A, 2 hours or
   more, with `CMD:BATT LOG` ([Drain log](#drain-log-x4-pro)). Spans untouched should read `hi`
   near 0. Compare %/h and mV/h
   with run A; about 11 mA (#5) and 1 mA or more (#6) less is the estimate.

## Drain log (X4 Pro)

The reader keeps its own battery log, so a day's drain can be read without a timed run: what it did
while awake, cut into **spans**, each with the battery at both ends. Built into `agentlink-x4pro`
(`CROSSPOINT_AGENTLINK_DRAINLOG`). The code is `lib/DrainLog` (the span, the meter, the ring; host
tests in `test/drain_log`) and `src/agentlink/DrainLog.cpp` (the device side).

**Spans.** A span closes every 5 minutes awake, at deep sleep entry, before an update's restart and
when the charger is plugged in or pulled (not before the span is 30 s old: a flickering STAT pin
would write a record a second). The span a wake opens covers the sleep: it goes from the reading at
sleep entry (`mv0`) to the wake's first reading (`mv`) and closes there (`wake`). Where external
power came with the wake (the charger woke it, or was seen before that reading), the charger already
lifts the reading, so the end is written unknown (`mv 0`, `pct -1`) and `agentlink power` leaves the
span out of the drain figures. The X4 Pro has no reading of the cell from before the charger starts.
Each closed span holds:

| Field | What |
| --- | --- |
| `mv0` `pct0`, `mv` `pct` | battery at the start and the end (a sleep span: the reading at sleep entry and the wake's first; `mv 0` = unknown) |
| `on` | ms awake (the span's length) |
| `hi` | ms with the CPU above the low-power clock (80 MHz) |
| `pnl` `drf` | ms with the panel powered (PON to POF, including the idle POF), and the refreshes |
| `lt` `ltp` | ms with the frontlight on, and its mean brightness (%) |
| `tch` | touch presses |
| `rd` `ag` | ms in a book, ms on the AgentLink screens |
| `radio` `ble` `lk` | ms the BLE radio up, with a central connected, welcomed by a daemon |
| `deep` `nd` | ms in deep sleep before this boot (from the RTC timer), on the span that covers it |
| `chg` `usb` | the charger said charging at a reading in the span; external power or a USB host seen (a sleep span: it went to sleep plugged in) |
| `boot` `rst` `seq` | a persistent boot counter (NVS), `esp_reset_reason()`, the span's number in its boot |
| `t` | unix s at the span's end: the last welcome's `time.unix`, carried on `millis()` while awake and on the RTC timer only across a sleep or a reset; every welcome sets it again; 0 before any |
| `itvl` | the BLE connection interval at the end (µs; 0 off BLE) |
| `sent` | the daemon has it |

Every timer is added up when its state changes, from the hooks that make the change (the clock
switch in `HalPowerManager`, the panel's power in `HalDisplay`, which asks the driver through the
SDK's `panelPowered()`, patch `0003`) or from `loop()`'s pass. Nothing polls for it. The cost is
one spinlock and a few additions per change.

**Where.** The open span's counters live in RTC slow memory (about 1.1 KB with the store's queue,
`RTC_NOINIT`, with a CRC),
copied every 10 s and at each close. A crash, a watchdog, a soft reset or a USB-serial reset keeps
them, and the next boot closes that span (`rec 1`, ended at that boot's first reading). A power-on
reset or a brownout clears RTC memory, so at most the open span is lost.

Closed spans go to **flash**: a ring in the last 256 KB of the `spiffs` partition, which this build
does not mount (`FlashBlobCache` uses its start on boards without PSRAM; the ring refuses a
partition too small for both). Flash over SD:

- **Power.** A record is 80 B, written once by one page program (~1 ms at a few mA). The SD card
  needs its rail up, a mount and a FAT update for each write, and it sleeps between books.
- **Wear.** The ring is 64 sectors of 4 KB, 51 records each, written in order. A sector is erased
  once per 51 spans (about 4 hours awake), so each sector sees an erase every 11 days or so: about
  33 a year, against NOR's 100 000 cycles. The `sent` mark is one byte programmed from 0xFF to
  0x00 in place, without an erase.
- **Reliability.** Each record has a magic, a version and a CRC-32. A write cut by a power loss
  fails its CRC and is skipped; the ring's head is the highest index found when it is scanned at
  boot. Nothing depends on a card being in, on a file system, or on the card's own wear levelling.
  A FAT file torn at a power loss can lose more than the open span.

**The store.** A span the ring refuses (its write or the read-back failed) is not dropped: it waits
in a queue (`SpanStore`, 12 spans, an hour; kept in RTC memory with the open span) and is tried again
every 5 s, at the next close and at the next boot, and the spans after it queue behind it, so the ring
keeps them in order. Only the sender reads the ring, so before the store a refused span was never
sent live or backfilled while `seq` went on (run A' in core, boot 1 seq 5-9). A full queue drops its
oldest span, counted in `BATT_STORE … dropped`.

**Size.** 64 × 51 = 3264 slots. Entering a sector erases it first, so at least 63 × 51 = 3213 spans
are kept: 11 days awake around the clock (288 spans a day), and more than 7 days with a few hundred
sleeps, wakes and charger changes a day, each of which adds a short span. The oldest spans are
overwritten, sent or not.

**To the daemon.** The reader claims `feature_power` in its hello. While a daemon of proto 0.19 or
later has welcomed it, each span goes out as a `power` message (type 27, `protocol/ext/power.cddl`
in core). It sends keys 0-14 to every daemon: `on` is the awake ms, `mvf` = `mv`, and `vin`, `dim`
and `off` are 0. A daemon of 0.29 or later also gets keys 15-29, and answers each span with a
`result`. Only then is the span marked sent. On each welcome every unsent span goes, oldest first,
one at a time, 250 ms apart on BLE (50 ms on USB), with `bf` set. A span with no answer in 10 s is
tried again 30 s later, and nothing goes while an update runs or the keyboard is open. The daemon
dedupes on (`boot`, `seq`). A 0.19-0.28 daemon gets only the span that just closed, once the ring has it, without the
new keys, marked sent when the write succeeded. A span sent every 5 minutes is one write of under
200 B on a link that is already up. It does not start the radio, change the connection interval or
hold the clock high: its `result` is not input and asks for no paint.
The `power` encoder in `Link.cpp` is hand-written, as the reader's other messages are.

**Reading it.**

- `agentlink power` on the PC (core daemon): the daemon's log of every span it was sent, per state,
  with nothing plugged into the reader. This is the preferred way.
- `CMD:BATT LOG` (test-hook builds): `BATT_LOG n`, then a line `S boot B seq N rst R t T on MS hi MS
  pnl MS lt MS ltp P drf N tch N rd MS ag MS radio MS ble MS lk MS deep MS nd D mv0 MV mv MV pct0 P
  pct P chg C usb U itvl US rec R sent S` per stored span, oldest first. Then one `BATT_OPEN …` line
  for the open span, whose end reading is the last one taken, a `W …` line (same fields) per span
  waiting for the ring, `BATT_STORE waiting N failures F dropped D`, and `BATT_END`. `CMD:BATT CLEAR`
  erases the ring. `CMD:BATT` is still one reading now.
- A USB-serial port opened with DTR or RTS toggled resets the ESP32-S3. The spans survive this (the
  open one is closed at the next boot, `rec 1`), but the reset starts a new boot, and the cable
  charges the cell. Read it from the PC through the daemon where you can.

The log lines are `DRAIN boot B rst R: N spans in 3264 slots, W waiting, deep MS ms` at boot, `DRAIN
span B.S (5 min|sleep|wake|wake, power in|restart|charger in|charger out): …` at each close, `DRAIN
span B.S not stored yet: …` (an error) when the ring refuses a span, and `DRAIN store retry: …` at
each retry.

Hardware test, on battery unless noted:

1. **Boot.** Flash, then read the log: `DRAIN boot B rst R: N spans in 3264 slots`. Wait 30 s and
   reset it with the port's RTS (or a crash): `B` is one more, and the open span is written as
   `kept across the reset` (`rec 1` in `CMD:BATT LOG`).
2. **Five minutes.** Leave Agents open, linked over BLE, for 11 minutes, then plug in. Expect two
   `DRAIN span B.0 (5 min)` and `B.1 (5 min)` lines, and a `charger in` close. `CMD:BATT LOG`: `on`
   near 300000 each; `radio`, `lk` and `ag` near `on`; `hi` small; `pnl` about 30 s per paint;
   `mv` at or below `mv0`; the third span with `chg 1` or `usb 1`.
3. **Light, book, touch.** Open a book, light at 50 %, turn 10 pages by touch, then wait 5 minutes:
   that span has `rd` near `on`, `lt` > 0 and `ltp 50`, `drf` 10 or more, `tch` 10 or more.
4. **Deep sleep.** Let the reader sleep for 10 minutes, then wake it with the power key. `CMD:BATT
   LOG`: a `sleep` span, then a `wake` span with `nd 1`, `deep` near 600000, `on` under a few
   seconds, `mv0` equal to the sleep span's `mv` and `mv` set. Sleep again and wake it by plugging
   in: that `wake, power in` span has `mv 0 pct -1`. Its `t` and the next spans' are within a few
   seconds of the PC's clock (the daemon's `rx`).
5. **Power loss.** Let the cell run flat, or cut its power: on the next boot (`rst 1`, or 9 for a
   brownout) the stored spans are all there, at most the open span is missing, and the boot counter
   still goes up.
6. **Daemon.** With a 0.29 daemon on BLE, link after 30 minutes unlinked: the backfill sends the
   spans one by one (`bf` true), then `agentlink power` lists them all once. `CMD:BATT LOG` shows
   `sent 1` on each. Unlink, then link again: nothing is sent twice.
7. **Update.** Send a firmware update: a `restart` span before the restart, and the new boot's
   first span starts from its `mv`.
8. **Store.** Unplugged, linked over BLE, at the low clock, for 30 minutes (run A'). `CMD:BATT LOG`
   ends with `BATT_STORE waiting 0 failures F dropped 0`; `F` above 0 means the ring refused writes
   and the store saved them: `agentlink power` lists every `seq`, none missing.

## Firmware update (X4 Pro)

The PC pushes a new app image over the link, USB or BLE (core PROTOCOL.md §6c, `ext/fw.cddl`; the
StopWatch's `core/ota.c` is the reference). `agentlink-x4pro` builds it in
(`-DCROSSPOINT_AGENTLINK_OTA=1`). The engine is portable and host-tested
(`lib/AgentLink/src/Ota.cpp`). The flash, power and rollback go through `src/agentlink/AgentLinkOta.cpp`.

**What hello claims.** `caps.ext {"fw": 21}` and feature 9 in `caps.feats_more`. `dev.fw` is the
image's own app description version (`esp_app_get_description()->version`). Each build gets its own
version, `<CROSSPOINT_VERSION>+<sha7>`, plus `.dHHMMSS` for a dirty tree (`scripts/agentlink_fw_version.py`;
`esp_app_desc` is overridden in `AgentLinkOta.cpp`, project `crosspoint-agentlink`). This is
because Arduino's default names the library builder's commit, the same in every build. Core reads the
same field from the image it sends to tell an update from a rollback.

**What the PC must provide** (core's daemon at proto 0.27 does):

- `fw_begin`: the size, the image's SHA-256 and its version. For a delta, `patch {psize, base,
  bsize}`, where `base` is the SHA-256 of the first `bsize` bytes of the image now running, as the
  device reports it in `dev.fw`.
- `fw_chunk`: at most 2048 bytes each, resent from each ack's `next`. At most `win` unanswered:
  every `go` while a transfer is receiving carries `win` (fw_ack key 3). The daemon reads it from
  the `go` that answers its `fw_begin` and uses it clamped to 1-32, or 4 when it is absent (core
  09778ba, `ota.rs`). Every `go` carries it because, after a resync hello, the daemon's new
  `fw_begin` may be answered first by a cumulative `go` already on its way. The reader sends 8
  over BLE when its 18 KB PSRAM ring exists, else 4. (At 32, a full image over BLE stopped all BLE
  traffic from the reader after 678 KB with the link still up; cause unknown.) Acks are
  cumulative: one `go` per main-loop pass covers every chunk written in it, `re` naming the last
  one. An older daemon ignores key 3
  and keeps 4, which still works.
- A `fw_begin` naming the same image (and the same patch) within 30 s of a drop resumes.
- `bad` on a patch ("Base mismatch", "Patch too big", "Bad patch", "Out of memory") means the PC
  sends the whole image.
- The image must be an ESP32-S3 app for this board (the board tag) that carries the AgentLink marker
  (`AGENTLINK-OTA-DESK-V1;`, so an update cannot remove the update path).
- Nothing is signed. The x4pro's Arduino libraries (prebuilt, or rebuilt for light sleep) have no signed-app
  verification. Trust is the bonded LESC BLE link or the cable, plus the checks below.
- No slot size, battery level or running hash goes over the wire.

**Checks and refusals** (the exact `msg` strings):

- `busy`: "Already updating", "USB drive on", "Wi-Fi on", "Battery too low" (below 15% and not on
  USB power).
- `bad`:
  - Request and image: "Bad update request", "No spare app slot", "Image too small", "Image too
    big", "Not an app image", "Built for another chip", "Built for another board", "Image longer
    than announced", "Image incomplete", "Not agentlink firmware", "Checksum mismatch", "Image check
    failed" (`esp_ota_end`'s verify), "Not confirmed yet" (the running image is itself still on
    trial), "Too much data".
  - Delta only: "Base mismatch", "Patch too big", "Bad patch".
- `fail`: "Flash error", "Out of memory".
- `stopped`: a begin with size 0, Back on the device, or no chunk for 30 s (sent unasked).

**Flow.**

- Chunks are taken off the link at once into a `win` × 2 KB PSRAM queue (up to 32 BLE messages per
  pass; a 4-chunk queue, in internal RAM if need be, when the big one does not fit). Each main-loop
  pass writes queued chunks, starting new ones until 40 ms have passed, then sends one `go` for all
  of them, so the USB RX queue (10 KB) and the BLE ring (18 KB in PSRAM, 8 framed chunks; 12 KB in
  internal RAM if that allocation fails, with `win` 4) never fill while the flash blocks.
- **Flash writes skip what is already there.** The slot is opened with only its first sector
  erased. Writes collect in a 64 KB PSRAM stage (a 4 KB stage when PSRAM has no room for 64 KB or
  the slot is not 64 KB aligned; internal RAM only when PSRAM fails). Each full stage is compared,
  4 KB at a time, with what the spare slot already holds (usually the image before the running one, so a patch rebuild repeats much of it).
  Unchanged sectors are skipped and blank ones only written. When 4 or more sectors of a block
  need an erase (neither unchanged nor blank), the block gets one 64 KB erase, else each such
  sector gets a 4 KB erase. Sectors are programmed from a 4 KB internal-RAM buffer, because IDF
  copies a PSRAM source to flash 32 bytes at a time. A flush may block the loop for about 0.5 s
  (an estimate); the ring holds the whole window meanwhile. One line per successful transfer logs
  it: `flash: N KB, sectors same S blank B dirty D, block erases E, erase N ms write N ms read N ms,
  begin->end N ms, verify N ms`. The old path, `OTA_WITH_SEQUENTIAL_WRITES`, erased each of the
  ~1,360 sectors on its own (30-50 ms each).
- `done` goes out after the SHA-256, `esp_ota_end` and `esp_ota_set_boot_partition`. The reader
  restarts once the screen has shown the check, or after 4 s at most.
- The stall guard is fed around `esp_ota_end`.
- The reader does not auto-sleep while an update runs. Deep sleep cancels a transfer (`stopped`).

**Delta updates** (`lib/Detools`: detools 0.53.1's sequential bsdiff decoder with heatshrink, window
11, lookahead 10, vendored as the StopWatch did).

- The first `bsize` bytes of the running slot are hashed against `base` before anything is opened.
  This reads about 5 MB and blocks the loop for well under a second.
- The patch, at most 1 MB, is kept whole in PSRAM and acked as it arrives.
- Once all of it is in, it is decoded 16 bytes at a time for about 100 ms per main-loop pass. The
  rebuilt image goes to flash in 4 KB pieces through the same checks as a whole image.
- Decoding waits for the whole patch, so nothing the PC sends waits on a slice.
- While it rebuilds, a `go` repeating `next` every 3 s keeps the daemon's 10 s ack timeout from
  firing.
- The screen's bar counts rebuilt bytes.

**BLE speed.** While a transfer runs, the reader asks the central for a 7.5 ms interval. It asks
only once the link has been encrypted for `PARAMS_DELAY_MS`, never while encryption is starting. A
central that has not granted 7.5 ms after 3 s keeps 15-30 ms. When the transfer ends, the reader
asks for 15-30 ms with the 4 s supervision timeout again. Each connection starts afresh.

**The screen** (`AgentOtaActivity`).

- It opens by itself over any screen when a transfer starts.
- Glyphs: the arrow into a tray, a progress bar, the version in small type, and the crossed-out PC
  while the link is away.
- It repaints at most once per 10%, with a fast refresh. Entry and the ending get a half refresh.
- The ending shows a check (then the restart), a cross (cancelled or stopped), an hourglass (timed
  out) or the error disc with the reason. After 2.5 s, or on Back, it returns to the page.
- Back cancels.

**Rollback** (`CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE` is on in the Arduino libraries, and the build's
`bootloader.bin` must be flashed, see [Flash](#flash)).

- `verifyRollbackLater()` returns true, so Arduino no longer confirms a new image before `setup()`.
- An image this link put there (NVS `alink/otanew`) boots on trial. It is kept (`esp_ota_mark_app_valid_cancel_rollback`)
  when a daemon welcomes it.
- If no welcome comes within 5 minutes, it is marked invalid and the reader restarts into the
  previous image. The PC sees the old `dev.fw` and reports a rollback.
- A reset or crash before the welcome also rolls back, because the bootloader only gives a pending
  image one boot.
- An unconfirmed image from elsewhere (upstream's Wi-Fi or SD update) keeps itself after 60 s of
  running, or before deep sleep, since nothing will welcome it.
- The reader stays awake while a link-updated image is on trial.
- Caveats:
  - Entering USB Drive (which stops the link) or a power-button sleep before the welcome rolls
    back.
  - A USB flash with esptool boots a confirmed image.

**Sizes** (`pio run -e agentlink-x4pro`, slot 6 553 600 B):

| Step | Static RAM | Flash |
| --- | --- | --- |
| before (`af77d6d`) | 114 172 B | 5 449 602 B (83.2%) |
| whole-image update (`3ecfeb9`) | 114 876 B (+704) | 5 454 970 B (+5 368) |
| rollback, battery, busy, app description (`b58a559`) | 114 884 B | 5 456 706 B |
| 7.5 ms BLE interval (`dfc297b`) | 114 892 B | 5 457 214 B |
| updating screen and glyphs (`e2277dc`) | 114 892 B | 5 461 146 B |
| delta updates (`3441166`) | 114 980 B | 5 464 758 B (83.4%, +15 156 in all) |
| `win` window, skip-unchanged flash (from `8c139722`: 118 036 B, 5 578 102 B) | 118 052 B (+16) | 5 580 242 B (85.1%, +2 140) |

Heap while a transfer runs: the chunk queue (`win` × 2 KB plus 12 B each; 16 KB at `win` 8, in
PSRAM, or window 4 when that fails), the 64 KB flash stage (PSRAM) and a 4 KB compare and program
buffer (internal RAM). A delta adds the patch (at most
1 MB), the 2.3 KB decoder state and a 4 KB output buffer, and has no chunk queue. All of it is
freed when the transfer ends. The 18 KB BLE ring is taken once at BLE start, in PSRAM.

**Untested on hardware.** Nothing here has run on a device yet. Test plan, driven from core's daemon
(its update command, or `daemon/tools/ota_e2e.py` against the reader):

1. **Whole image over USB, then BLE.** Expect `done`, a restart, the new `dev.fw` in hello and
   "kept" in the log on the welcome. Time both transports, and check `ble params asked: interval
   7.5 ms` in the log. Record the `rate:` lines (tag `OTA`) and the `flash:` line (sectors same/blank/dirty,
   erase/write ms, verify ms). With core 09778ba or later, the daemon log shows window 8 over BLE.
2. **Link drop mid-transfer.** Unplug USB, or turn the PC's Bluetooth off, at about 40%. The screen
   shows the crossed-out PC. Reconnect within 20 s: it resumes at the same `next`. Wait over 30 s
   instead: an hourglass, `stopped`, the old image still runs, and a new transfer starts at 0.
3. **Cancel.** Press Back mid-transfer. Expect a cross, `stopped` to the PC, and the old image.
4. **Bad image.** Send an image of another board or chip, a non-app file, a build without the
   marker, and one with a wrong SHA-256. Each ends `bad` with its reason on the screen, and the old
   image still boots.
5. **Low battery.** Below 15% on battery (or a stubbed `getBatteryPercentage`), expect `busy`
   "Battery too low". On USB power it is accepted.
6. **Busy.** Try with USB Drive on, then Wi-Fi on. Expect `busy` with the reason.
7. **Rollback after a broken image.** Flash an image with the marker that crashes in `setup()`, or
   never starts the link. The bootloader returns to the previous image on the next reset, or after
   5 minutes, and the PC sees the old `dev.fw`. Also power-cycle a good image before its welcome:
   it rolls back too.
8. **Delta.** With core's default policy, patches go to proto 0.27. Expect "Base mismatch" and then
   the whole image when the running image differs from the PC's base. A matching base gives a
   rebuild with a `go` every 3 s and `done`. Log the hashing time of the base, the total time and
   the `flash:` line.
9. **Sleep.** The reader stays awake during a transfer and while an updated image is on trial.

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
| `agentlink-x4pro` at `6cc32a4` (BLE) | 114 148 B | 5 427 390 B (82.8%) |
| `agentlink-x4pro`, last message and keyboard | 114 148 B (+0) | 5 446 414 B (83.1%, +19 024) |
| `agentlink-x4pro`, KEYS 0.27 (from `ca36bc7`, 5 446 430 B) | 114 148 B (+0) | 5 447 814 B (83.1%, +1 384) |
| `agentlink-x4pro`, swipe typing (from `2ab08d2`: 114 980 B, 5 464 758 B) | 115 116 B (+136) | 5 466 842 B (83.4%, +2 084) |
| `agentlink-x4pro`, drain log (from 115 236 B, 5 478 770 B) | 115 692 B (+456) | 5 486 534 B (83.7%, +7 764) |
| `agentlink-x4pro`, Folio ([overhaul/](overhaul/NOTES.md#4-sizes); from 117 692 B, 5 488 258 B measured on its build machine) | 117 796 B (+104) | 5 556 234 B (84.8%, +67 976) |

The link itself is heap (above), so static RAM barely moves. The last message and the keyboard add
no static RAM: the link grows by 2.6 KB of heap (PSRAM on the X4 Pro; 120 B of it the 0.27
`line`), and the screens allocate
when opened (the message's lines, at most 4 KB of text). Heap free with the link allocated has
not yet been measured on a device; the service logs it (`ALINK`) each time it allocates. Swipe
typing adds 2 KB of heap to the link (a 1.26 KB envelope buffer, moved off the stack, and a larger
COBS buffer: a full `kb_stroke` is 1.2 KB) and 1.2 KB to the keyboard screen (its 200 points).
The drain log adds 112 B of RTC slow memory (`RTC_NOINIT`) for the open span; its ring is in
flash, and the scan at boot borrows a 4 KB buffer from the heap.

## Deferred

- BLE on the X4/X3 (see [BLE](#ble-x4-pro)), the text capability (core issue `20261205-7dce`), C61 boards and touch-first
  layouts. S3 builds only as `agentlink-x4pro`; other S3 boards need their own env.
- Session `q`/`rp` replies, quick replies (`welcome.replies`), dictation, answer-window countdown.
- The keyboard: capitals, a shift; a trail or any feedback while swiping (panel health first).
  A screen-region refresh.
- More than 2 waiting requests: the third is not held; when one clears the device re-handshakes and
  the daemon re-sends what is still open.
- Hardware runs on X4, X3 and X4 Pro (all four orientations, button remapping) and heap numbers on the
  device: owner's step, not done here.

## Tests

```sh
cmake -S lib/AgentLink/test -B build/al && cmake --build build/al && ctest --test-dir build/al
```

46 host tests: CRC check value, the transport doc's ping frame, COBS edge lengths, the frame/text
demux (CMD lines between frames, damaged and over-long chunks), the CBOR reader on every vector,
the link against every vector in core's `protocol/vectors/base` and `ext` (decoding the daemon's
messages, ignoring extension messages, encoding cmd bodies byte-for-byte like `cmd_approve`,
`cmd_approve_rule`, `cmd_focus`, `cmd_answer`), the hold floors, timers and resync, the version not
bumping on updates nothing shows, and the repaint gate; the last message (keys 36-38 from
`session_last_message`, privacy meta and a clear; a fetch assembled from four chunks while other
sessions', messages' and requests' chunks are dropped; a missing chunk asked for again from 1024;
`stale`, `denied`, a new `lm` mid-fetch restarting it and `lm` 0 ending it), the done banner's
inputs (`seen` from snapshots and deltas, a delta into done / error numbered as a finish and kept
until the session leaves it, `hush` from `session_hush` held for its finish only, and no finish for
a session first seen finished or one a snapshot moves) and the keyboard
(`welcome.keys`, `feature_keys` in hello, `kb_start` / `kb_stroke` / `kb_pick` / `kb_send` /
`kb_end` byte for byte against core's `ext/keys` vectors, the send hold floor, `kb_cands` and
`kb_cands_denied` decoded, the candidate ring, candidates dropped once closed or for another kid;
proto 0.27: `kb_cands_line` decoded, `""` kept as a line, a line over 120 bytes cut to its end on a
character boundary, another kid's line dropped, no line from a pre-0.27 `kb_cands` or a new
keyboard; `kb_del` by the daemon's minor (`cmd_kb_del_char` byte for byte and `arg: 0` at 0.27; no
arg and no one-character delete below, and a re-handshake with an older daemon taking it back); the
backspace tap / 600 ms hold / pre-0.27 stroke decision, `kbBackspace`; a 200-point `kb_stroke` in
one envelope and 201 refused; proto 0.28: `kb_replies` decoded into tile ids, kept across a layer
swap and dropped for a new keyboard, another kid or a closed one, and `cmd_kb_reply` byte for byte, never
sent past the list). Swipes (`StrokeTest.cpp`): the 3 px step, the last sample always
ending the path, nothing dropped up to 200 points, even thinning past them (one halving at 201,
1000 samples spaced evenly with both ends kept), time saturation, and `classifyStroke`: tap, swipe
or nothing by start key and extent. 18 more for BLE (`BleFragTest.cpp`): ble.md's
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

## Hardware test: the done banner

In Folio's look (PLAN 7.1; the pictures `overhaul/preview/pulse-done.png`, `pulse-error.png`,
`pulse-request.png`; the rest of Pulse is H8 in [overhaul/NOTES.md](overhaul/NOTES.md)). On
the X4 Pro, linked, a book open (EPUB), Claude Code on the PC; watch `ALINK banner:` lines:

1. **Away from the terminal.** Prompt the agent, switch to another window, read. When the turn ends:
   one fast refresh, the done card over the top lines: a 2 px frame, the done glyph, the project,
   the turn's figures (files, lines added and removed, tests) and the open mark (`banner: kind 2`).
2. **At the terminal.** Prompt again and keep its terminal focused until the turn ends: no banner
   (`hush`), no refresh.
3. **Tap.** On the banner from step 1: the last message opens (Review), the watch (or `agentlink`
   status) shows the session seen; Back returns to the page without the banner.
4. **Swipe.** End another turn away from the terminal, swipe the banner sideways: it goes (one fast
   refresh), the session is seen on the watch, and its finished pip is gone from the corner by the
   next page turn; the page did not turn.
5. **Acked elsewhere.** End a turn, then ack it on the watch: the banner goes by itself, one fast
   refresh.
6. **New turn.** End a turn, then prompt the agent again from the PC: the banner goes when it works.
7. **Error.** A turn that fails (or a job exiting non-zero): the card with a 4 px frame and the
   error glyph (`banner: kind 3`); a tap acks it and the session rests idle.
8. **Request first.** With a done banner up, start a turn in another session that asks for
   permission: after 2 s the request card replaces it (`banner: kind 1`: a 4 px frame, a black tab
   with a white "!", the project, the glyph of the tool, the open mark); answer it on the PC and the
   done banner comes back.
9. **Two finishes.** End turns in two sessions: the later one shows; swipe it and the earlier one
   shows.
10. **Relink.** End a turn while the reader is unplugged (or BLE off), then link: no banner.

## PC test session: the last message and the keyboard

The first hardware run found the card's page count off by one ("1 / 10", 11 pages: removed) and a
bare cross in the strip while a request was open (now the needs-you disc, which opens it). On the
X4 Pro with the daemon (core with proto 0.27, e9b4fe9 or later, for steps 5-11; an older one for
step 13) and Claude Code in **Kitty**, watch the serial log (`ALINK`) and count panel refreshes:

1. **Long reply.** Ask the agent for a reply over 2 KB (e.g. "explain the pairing flow in detail").
   When it finishes, open Agents and the session: the steps sit as three 72 px tiles beside the
   done glyph, the card shows the bubble and a chevron (no "1 / N") and the start of the reply
   ending in "…", and the keyboard and PC buttons sit at the bottom. One refresh to open the
   session.
2. **Reading.** Tap the card: `message sid S: in, B bytes, P pages` in the log with B equal to the
   reply's `ll`, and one half refresh showing page 1 (no preview flash on USB). The text matches
   the reply as the daemon cleans it (markdown gone), with line breaks kept.
3. **Paging.** Side keys Down/Right and a swipe left go forward, Up/Left and a swipe right back;
   one fast refresh per turn, none at either end; a half refresh every N turns (the reader's
   "Refresh frequency"). Dots follow the page; past seven pages they read "3 / 9". The last page
   shows the black keyboard button above the dots. Back (key, header chevron or edge swipe)
   returns to the session with one refresh.
4. **Privacy meta.** Set the daemon's privacy to meta and let the agent finish another turn: the
   card shows the bubble only, no chevron, and a tap does nothing. The keyboard and PC buttons
   still work.
5. **Typing a sentence.** From the session (or the last page), tap the keyboard: one half refresh
   draws it (`keys open: kid K sid S, 29 keys -> id` in the log). Tap "sounds good thanks" a letter
   at a time without pausing: nothing changes on the panel while tapping; the words appear in the
   Kitty terminal as they are spelled; about 0.5 s after each pause one fast refresh shows the text
   box (the daemon's line, the current word bold and underlined) and the four candidates (the typed
   one bold and underlined). Tap space between words. The box matches the terminal exactly.
6. **Fast taps.** Tap a long word (e.g. "configuration") as fast as you can: the terminal catches
   up in one go rather than letter by letter (the daemon batches queued taps), and at the pause one
   fast refresh shows the whole word. Nothing waits for a per-tap answer: no stall, no extra
   refresh.
7. **Candidate swap.** After a word, tap another candidate: the terminal's last word changes to it,
   and at the next pause the box shows it and the strip underlines it.
8. **Backspace, one character.** Type "thanks", pause, tap `⌫` (short): the terminal shows
   "thank", and at the pause the box shows "thank" with candidates for the shorter tap run. Tap
   `⌫` three more times quickly: "th" in the terminal and, at the pause, in the box. Tap past the
   word's start: the emptied word goes with its space and the previous word stays. Tap space after
   a word: at the pause the box shows the bar after it; tap `⌫`: the bar goes and the word stays
   whole, in the box and in the terminal (nothing is erased there).
9. **Backspace, the word.** Type two words, then press `⌫` for about 1 s and let go: the whole last
   word goes from the terminal and, at the pause, from the box; the strip empties. A press just
   under 0.6 s still erases one character.
10. **Symbols.** Tap `?12`: at the pause the keys show the symbols layer (a fast refresh; the log
    shows `keys open: ... (symbols)` with the same kid). Type `check_dram.py` as `check` `_`
    `dram` `.` `py`: the terminal shows it as one word, and so does the box. `abc` goes back.
11. **Send with hold.** Tap Send and let go at once: nothing is sent; at the pause the strip says
    "Hold". Hold Send over 1 s and let go: Enter reaches the terminal, the prompt goes to the
    agent, the keyboard closes (`keys closed: kid K, sent, n words`) and the session screen comes
    back (one refresh); from the message reader it goes back to the session too.
12. **A request while typing.** Open the keyboard, then make the agent ask for a permission (or an
    AskUserQuestion). At the next pause the strip shows the needs-you disc (one fast refresh), not
    a cross; taps meanwhile answer `denied` and the terminal is untouched. Tap the strip: the
    request opens over the keyboard (`keys: request of sid S opened`), with Allow / Deny (or the
    question's choices). Answer it (Allow held 1 s): the request closes and the keyboard comes
    back with its text, the disc gone; a tap types again. Again with the request answered on the
    PC instead: the disc goes at the next repaint without leaving the keyboard. Back from the
    request screen without answering also returns to the keyboard, disc still shown.
13. **An older daemon (below 0.27).** With core before e9b4fe9: the box is rebuilt on the device
    as before; a tap on `⌫` erases the whole last word (a stroke on the 0x08 key, never `kb_del`
    with `arg: 1`), held or not.
14. **Not Kitty.** In a session in another terminal, the first tap answers `unsupported`: the strip
    shows the crossed-out PC and the keys are hatched and do nothing; Back still works.
15. **Back.** With words typed and not sent, Back: `kb_end` with arg 0 (`keys closed: ..., back`),
    the words stay in the terminal, and the session screen comes back with one refresh.

### Swipe typing

Portrait. Swipe with a finger, or inject strokes with `CMD:SWIPE` (above): the daemon holds the
serial port on USB, so for injection run it with `AGENTLINK_USB=0` and `CMD:ALINK BLE`, and send
the lines from a serial console. A path goes through the key centres; on the X4 Pro's 480 × 800 the
rows are at fy 0.679 (`qwertyuiop`), 0.766 (`asdfghjkl`), 0.854 (`?12 zxcvbnm ⌫`) and 0.941
(space, Send), and a key's fx is its centre x / 480: q .058 w .156 e .254 r .352 t .450 y .548
u .646 i .744 o .842 p .940; a .108 s .206 d .304 f .402 g .500 h .598 j .696 k .794 l .892;
z .206 x .304 c .402 v .500 b .598 n .696 m .794. Every step: nothing changes on the panel while
the finger moves, and at the pause one fast refresh shows the box and the strip.

16. **The touch rate.** Open the keyboard and swipe any word slowly (over 200 ms): the log shows
    `keys: touch rate H Hz (N samples in T ms, M Hz moving), K points kept` once. Note H and M for
    the decoder tuning (below). Under 30 Hz moving, report it: the path is coarser than the
    watch's.
17. **A word.** `CMD:SWIPE 500 0.450 0.679 0.598 0.766 0.254 0.679` ("the"): `SWIPE_OK`, "the" in
    the terminal, and at the pause the box shows it with the candidates, the typed one underlined.
    By finger: swipe "hello" (h e l o) without lifting.
18. **A sentence.** Swipe "good" then "morning" (`CMD:SWIPE 600 0.500 0.766 0.842 0.679 0.304 0.766`
    and `CMD:SWIPE 900 0.794 0.854 0.842 0.679 0.352 0.679 0.696 0.854 0.744 0.679 0.696 0.854 0.500
    0.766`): the terminal shows "good morning", one space between, added by the daemon. One fast
    refresh per pause, none during the swipe.
19. **Taps and swipes together.** Tap "ok", then swipe "thanks": "ok thanks" (the swipe starts a new
    word). Swipe "the", then tap "re": "the re" (a tap after a swipe starts a new run). A candidate
    tap after a swipe replaces the swiped word.
20. **Long and slow.** Swipe one word slowly over 3 s with loops: still one word, no stall; the log
    line for the swipe (debug level) shows at most 200 points.
21. **Start keys.** A drag from space (`CMD:SWIPE 400 0.3 0.941 0.6 0.941`) is a space: after a
    word, the box ends in the next-word bar and the next tap starts a new word. A drag from `?12`,
    from `⌫` and from the strip does nothing and types nothing. A tap there still works; `⌫` held 1 s still
    erases the word; Send held 1 s still sends. On the symbols layer a drag does nothing; taps type.
22. **The back edge.** `CMD:SWIPE 300 0.108 0.766 0.206 0.766` ("as", from `a` rightwards, quick:
    the SDK calls it its edge swipe) types "as" and the keyboard stays. A swipe from the bezel over
    `q` to the right (`CMD:SWIPE 300 0.02 0.679 0.4 0.679`) is Back: the keyboard closes with
    `kb_end` 0 and nothing is typed. From the same place downwards (`CMD:SWIPE 400 0.03 0.68 0.03
    0.85`): nothing. A swipe right from the text box is Back, as before.
23. **A request open.** With a permission waiting, a swipe answers `denied` (the disc shows at the
    pause) and the terminal is untouched, as for taps.
24. **An older daemon (below 0.27).** A swipe still types a word and the device's box shows it as a
    new word (no line from the daemon).

Decoder fit, measured with core's `agentlink-keys` synthetic strokes (its `eval` noise models, seed
1) on this layout (the 29 `kb_start` keys above) against the watch's:

| Strokes | Watch top-1 / top-4 | Reader top-1 / top-4 |
| --- | --- | --- |
| 2000 common words | 82.4 / 98.3 % | 87.5 / 99.2 % |
| developer words | 95.3 / 99.6 % | 97.0 / 100 % |
| 2000 common, rough (σ 0.35 key, ±5 px) | 68.5 / 90.1 % | 77.4 / 95.0 % |
| common, sampled every 10 ms, 3 px step | 84.2 / 98.2 % | 88.2 / 99.2 % |
| rough, sampled every 10 ms, 3 px step | 59.6 / 72.5 % | 67.3 / 78.2 % |
| rough, sampled every 10 ms, 6 px step | 69.7 / 89.2 % | 77.2 / 93.7 % |

The reader's taller rows (70 px pitch against 54) make it the easier layout. The one weak case is
a fast touch rate with a noisy finger: ±5 px of independent jitter per sample at 100 Hz makes the
path zigzag, and the 3 px step lets it through. If step 16 logs well over 30 Hz moving and swipes
miss, raise `StrokePath::MIN_STEP_PX` to 6 (no daemon change).

### Quick replies

The daemon at core with proto 0.28 (issue 20261207-82c5). Kitty as above; watch the log and count
refreshes. Optionally write `~/.agentlink/tiles.txt` on the PC for steps 31-32 (core
`daemon/README.md`, "Quick replies on the keyboard").

25. **The key.** Open the keyboard: a bolt key sits left of space and space is shorter; the letter
    rows are where they were. One half refresh, as before.
26. **The tiles.** Tap the bolt: at the pause one fast refresh shows eight tiles in two columns
    (check yes, cross no, double arrow continue, square stop, flask tests, commit dot, bubble with a
    question mark explain, curved arrow undo), each with its word under it, and the keyboard key
    in the bolt's place. No refresh while tapping. Tap the keyboard key: the keys come back at the
    pause. Nothing is sent to the daemon either way (no `keys open` line in the log).
27. **A tile into an empty line.** Show the tiles and tap "tests": `keys: tile 4 -> id` in the log,
    "run the tests" in the Kitty prompt (no Enter), and one fast refresh at the pause shows the keys
    and "run the tests" in the box. Not two refreshes.
28. **A tile after words.** Type "please", show the tiles, tap "yes": the terminal shows "please
    yes", one space between; so does the box. A long `⌫` press erases "yes" in one go.
29. **Send.** Hold Send 1 s: Enter, the prompt goes to the agent, the keyboard closes as for typed
    words. A short Send tap after a tile sends nothing and shows "Hold".
30. **Refused.** With a permission waiting, a tile tap types nothing: the keys come back with the
    needs-you disc in the strip. A request arriving while the tiles are shown brings the strip back
    with the disc at the next repaint.
31. **The user's list.** With `tiles.txt` holding `yes` and `deploy run make deploy`, open the
    keyboard again: two tiles, the second drawn as the word "deploy" alone (no glyph); a tap puts
    "run make deploy" into the line. An `[claude]` section replaces the list for Claude sessions.
32. **No tiles.** A `tiles.txt` with `[claude]` and nothing under it: the bolt key is there but a tap
    does nothing for a Claude session.
33. **An older daemon (below 0.28).** No bolt key; space is as wide as before; the keyboard works as
    in steps 5-24.
34. **Landscape.** In a landscape orientation the tiles fit the shorter area: glyphs without words
    when the rows get short, the word alone when shorter still; taps still land on the tile drawn.

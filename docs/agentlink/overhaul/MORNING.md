# Folio: morning sheet

The overnight overhaul of the AgentLink screens ([PLAN.md](PLAN.md)). Built and host-tested only:
**nothing has run on a panel yet**. Full notes and the long hardware tests H1 to H8:
[NOTES.md](NOTES.md). Pictures: [preview/](preview/).

## 0. The second pass (exp/folio-2)

The short sheet for the second pass is [MORNING-2.md](MORNING-2.md).

The owner found the first pass busy. The second pass ([REFINE.md](REFINE.md)) rebuilt every Folio
screen on one system: the 8 px grid, three type sizes (Read, Label, Fine), a 2 px line and its 4 px
double, one 6 px radius, frames only on what you press, the house-line glyphs at 24, 32 and 48 px,
Blot II, and a calm budget a test checks on every scene. Built and host-tested only: **nothing has
run on a panel**. The hardware tests are NOTES.md H13 to H21; H21 is the whole walk in twenty minutes.

**Flash.** Branch `exp/folio-2` of the fork (the same commands as §6, with `git switch exp/folio-2`).
No daemon change: the 0.31 daemon of the user-test fixes is the one to run. Flash 5 563 142 B (84.9%),
28 756 B under the build before the second pass; static RAM 118 028 B.

**Look first.**

1. Home ([home-request](preview/home-request.png), [pair](preview/pair-home-request.png)): Blot,
   the lead agent's name and line, one pip an agent, the book, the dock. Wake on Home: he wakes.
2. A request while reading ([pulse-request](preview/pulse-request.png)): a running head of 32 px with a
   hairline, not a card. Tap it: Focus's Request page ([focus-request-command](preview/focus-request-command.png)):
   the content unframed, Deny left, More, Allow right (hold 1 s). Always allow, Answer on PC and Read
   it all are behind More, on the sheet ([focus-sheet](preview/focus-sheet.png)).
3. The Deck ([deck-12](preview/deck-12.png)): a lead and rows, no cards; the dock's usage cell opens
   Gauges ([gauges](preview/gauges.png)).
4. Focus's Now page ([focus-now-working](preview/focus-now-working.png)) and Details; Review's last page
   ([review-diff-last](preview/review-diff-last.png)); the Legend ([legend-1](preview/legend-1.png)); the
   Colophon on sleep.
5. The keyboard, pairing and the update screen: the same head (back, glyph, name, battery), keys in
   the 2 px line, no black Send key, tiles with 32 px glyphs, the passkey in 48 px digits.

**Not built, or not met** (REFINE.md §10 has every stream's line):

- Pulse's head adds 0.73% to 0.87% ink to a book page, against the 0.5% the plan asked (R8): the
  hairline alone is 0.23%. A 1 px rule or no bold name would meet it; that is the owner's choice.
- Details does not draw "+12 earlier" when the map drops calls, and tells sub-agents' lanes apart
  only by their stems (R6): the map has no room for a lane label.
- The older screens (keyboard, tiles, pairing, update) draw through the renderer, not the library:
  they have no host pictures and CalmTest does not see them; H21 step 6 checks them by eye.
- `BannerKind`, `bannerHash` and `AgentBanner` keep the first pass's names (R8).
- Draw times, refresh counts, power and touch are host numbers until H13 to H21 run.

## 1. What is new

| Screen | What |
| --- | --- |
| **Deck** (Home > Agents) | Replaces the tiles. A hero card for the agent that matters most (request, question, work, done, failed, job), spines for the rest (5 a page, 12 agents), a dock with the 5 h and weekly usage. Repaints only on urgent change, at most every 3 s. [deck-request](preview/deck-request.png) |
| **Gauges** (tap the dock) | Usage windows, pace tick, reset or run-out time. [gauges](preview/gauges.png) |
| **Focus** (tap hero or spine) | Replaces the session and request screens. Tabs: **Request** (approval, options, question, form one question at a time, notice; the diff's first lines and the agent's note), **Now** (ribbon of calls, turn figures, job bar, queued message, suggested replies; bar: stop, run again, bell, snooze, on PC, keys), **Trail** (map of up to 64 calls with sub-agents). Pill: next waiting request. Swipe up/down from the rail or tabs: next agent; from a request's text: Review. [focus-request-diff](preview/focus-request-diff.png), [focus-now-working](preview/focus-now-working.png), [focus-trail-full](preview/focus-trail-full.png) |
| **Review** (eye, or the content box) | Full-screen pager for a diff (hollow / solid bars, bold added lines, hunks), a plan, a long command, the last message. Deny (left) and Allow (hold 1 s, right) on the last page, live 0.5 s after the page shows. [review-diff-1](preview/review-diff-1.png) |
| **Pulse** (over a book) | New banner looks, pips in the page corner (tap: open that request), frontlight glow on a request (and on a finish with the bell or glow 2). [pulse-pips](preview/pulse-pips.png), [pulse-request](preview/pulse-request.png) |
| **Desk mode** (pin on the Deck rail, USB host only) | Stays awake on the cable, rebuilds every 30 s, cosmetic repaints at most every 5 minutes (ages and figures move in 5-minute steps). [deck-desk](preview/deck-desk.png) |
| **Legend** (mark on the Deck rail) | Every glyph on 3 pages; the last holds the pips and glow switches. [legend-1](preview/legend-1.png) |
| **The fun** ([FUN.md](FUN.md)) | **Blot**, a drop of ink with five faces, sleeps on the quiet Deck. **The Colophon**: sleep the reader outside a book and the sleep screen is the day in agents (a 24-hour dial of finished turns, the day's figures, the week and the run). No refresh of their own, no protocol change. [colophon-day](preview/colophon-day.png), [deck-blot](preview/deck-blot.png) |
| **Home** ([HOME.md](HOME.md)) | Agents and book share the first screen: an agents card (Blot, tallies by state, usage, the hero agent) above the book (cover, title, progress), a dock of marks (library, files, transfer, settings). Hero tap: Focus; card: Deck; book: the reader. Repaints only for a request, the first or last agent, or a lost link; idle 0 per hour. `CMD:ALINK HOME 0` or the Legend's fourth row brings the classic Home back. [home-request](preview/home-request.png), [home-quiet](preview/home-quiet.png) |
| **Daemon, proto 0.30** | Review bodies for Edit / MultiEdit / Write (line diff) and plans, with the agent's note; `cmd review`. Older readers and the watch get exactly what they got before. Core `docs/design/REVIEW.md`. |
| Untouched | Books, BLE and USB link code, OTA, drain log, pairing, keyboard. |

## 2. Try it

Serial console: `CMD:TAP fx fy`, `CMD:SWIPE ms x1 y1 x2 y2`, `CMD:SCREENSHOT`, `CMD:ALINK DUMP`.
Watch `ALINK ui <screen> draw=<ms> mode=fast|half`: one line per paint.

- [ ] Book still opens, turns pages, sleeps and wakes as before.
- [ ] `CMD:ALINK STATUS`: `linked 1`, ends `pips 1 glow 1 desk 0 fun 2 home 1`. `agentlink trace` shows `proto [0,31]`.
- [ ] Home: agents card, book, dock; book tap `0.5 0.714` opens the book; 10 min idle with agents working: no `ALINK ui home` line; a request: one paint within 3 s. `CMD:ALINK HOME 0` gives the classic Home. (H11)
- [ ] Deck: Home's agents card `0.5 0.169` (classic Home: Agents), **one fast refresh**. 5 min of agent work, nothing urgent: no repaint. (H4)
- [ ] A request: hero frames it within 3 s, one paint. Answer on PC: one more paint. (H4)
- [ ] Hero tap opens Focus on Request: diff lines and note show; Deny `0.266 0.746` (now on the left) works; Allow hold. (H6, H10)
- [ ] Eye opens Review: pages turn `0.8 0.5` / `0.15 0.5`, one refresh each; lines match the terminal diff. (H5)
- [ ] A form (AskUserQuestion, several questions): every question reachable, Send appears. (H6)
- [ ] Now tab `0.743 0.116`: bell, snooze, stop (hold), queued-message cross each act in one paint. (H7)
- [ ] Trail tab: calls map matches the session. (H7)
- [ ] Dock `0.5 0.956` opens Gauges; numbers match Claude Code's usage. With no usage yet the dock shows empty tracks and a plug, and a tap does nothing (set-up step below). (H4, H10)
- [ ] Legend mark `0.835 0.046`; last page toggles pips `0.5 0.121` and glow `0.5 0.201`. (H1, H8)
- [ ] In a book: request banner after 2 s, light pulses and goes back to your brightness; swipe it away, pip stays; corner `0.92 0.05` opens it. (H8)
- [ ] Light off mid-pulse, then sleep: light comes back at your level, not the pulse's. (H8 step 4)
- [ ] Desk pin `0.72 0.046` on USB: fills, stays awake; off the cable it sleeps as before. (H8)
- [ ] After a few finished turns, sleep from Home or the Deck: the Colophon, with no more flashes than the usual sleep screen; wake: no ghost. From a book: the book's own sleep screen. Legend row `0.5 0.281` or `CMD:ALINK FUN 0|1|2` switches it. (H9)
- [ ] Unplug USB with BLE paired: link moves to BLE. `agentlink power` still lists spans.
- [ ] No ghosting after an hour of use; count full refreshes in the log.
- [ ] The audit fixes: NOTES.md H10. Home in full: H11.
- [ ] User-test fixes (NOTES H12, 0.31 daemon): hold words on the first early release; countdown `1m` then 15 s steps; Open on PC shows the PC 2 s; expired and failed cards; form summary and back; book text below the pips' band. (H12)

## 3. Not done, or risky

- Nothing measured on the panel: draw times, refresh counts, power and touch hit sizes are host numbers.
- The `agentlink` env (boards without PSRAM, X4/X3) was not built tonight.
- Refusal marks (a dashed frame and a warning, not a cross) stay until the next press, to save a refresh.
- Snooze shows no snoozed state (audit P1-11, not fixed). Gauges shows no weekday for a reset more than a day away.
- Copilot `apply_patch` has no review body.
- The long press on the pips' corner (open Deck) was not built: it would fight the page's word lookup.
- The pips' white patch can cover a few pixels of text on a page that starts very high.
- Core `scripts/check commits` fails on one old commit from main (`12f4a36`), not from tonight.
- The Colophon counts what the reader saw finish, not the daemon's books: a turn that came and went while it slept can be missing (FUN.md 3).
- Static RAM +104 B; the link is one 30 KB allocation (was 21 KB); Review takes 8.3 KB while open.
- Home: a wake with agents live paints twice (a half, then a fast when the link's state arrives); recent books have no covers; the cover is not restyled (HOME.md 9).
- If a screen flashes too much: `agentscreens::OPEN_CLEAN`; `CMD:ALINK GLOW 0`, `PIPS 0`, `DESK 0`, `FUN 0`, `HOME 0` turn the new extras off.

## 4. Checks and size

Final, clean build of `exp/overhaul`:

| Check | Result |
| --- | --- |
| `pio run -e agentlink-x4pro` | SUCCESS. RAM 117 796 B (35.9%). Flash 5 556 234 B (84.8%), +67 976 B since `4fa968bc` |
| OTA slot (`app0`/`app1`, 0x640000 = 6 553 600 B) | `firmware.bin` 5 561 616 B: fits, 991 984 B (15.1%) free |
| `pio check -e agentlink-x4pro` (low, medium, high) | PASSED, no defects |
| Host tests: `build/al`, `build/aui` | 144 / 144, 109 / 109 |
| Firmware host suite `test/` (books, drain log, NimBLE bond store …) | 1460 / 1460 |
| clang-format 21 on every changed C++ file | clean (one test file reformatted) |
| `usb_e2e.py`: reader link on a pty against the 0.30 daemon | 19 / 19 PASS (approve, deny, detail, review, pings) |
| With the fun (FUN.md), on top of the rows above | `pio run`: RAM 117 940 B (+144), flash 5 567 738 B (85.0%, +11 504); `firmware.bin` 5 573 120 B, 980 480 B free. `pio check`: no defects. `build/aui` 127 / 127, `build/al` 144 / 144, `test/` 1478 / 1478. clang-format 21 clean |
| With the audit fixes (AUDIT.md, NOTES H10) | `pio run`: RAM 117 964 B (36.0%), flash 5 573 094 B (85.0%); `firmware.bin` 5 578 464 B, 975 136 B free. `pio check`: no defects. `build/aui` 135 / 135, `build/al` 148 / 148, `test/` 1490 / 1490. clang-format 21 clean |
| With Home (HOME.md, NOTES H11) | `pio run`: RAM 117 964 B (36.0%, +0), flash 5 585 354 B (85.2%, +12 260); `firmware.bin` 5 590 736 B, 962 864 B (14.7%) free. `pio check`: no defects. `build/aui` 150 / 150, `build/al` 148 / 148, `test/` 1505 / 1505. clang-format 21 clean |
| With the user-test fixes (NOTES H12, bench fixes merged) | `pio run`: RAM 118 044 B (36.0%, +80), flash 5 591 898 B (85.3%, +6 544); `firmware.bin` 5 597 280 B, 956 320 B (14.6%) free. `pio check`: no defects. `build/aui` 162 / 162, `build/al` 150 / 150; `test/` not run (disk). clang-format 21 clean |
| Core `scripts/check --changed` | every area passes but `commits` (old `12f4a36`) |
| Core `scripts/check daemon protocol` | PASS (cargo tests, device / USB / OTA e2e) |
| Core `lint_rust.py` | 574 findings, baseline 574 |

## 5. Install the daemon (PC)

```sh
cd <core checkout>                           # github.com/mrg327/agentlink
git fetch origin && git switch claude/exp-overhaul && git pull --ff-only
cd daemon && cargo build --release --workspace

# back up what runs now
B=~/.agentlink/bak-$(date +%Y%m%d) && mkdir -p "$B"
for b in agentlinkd agentlink agentlink-hook; do cp "$(command -v $b)" "$B/"; done
cp -r ~/.agentlink/fw "$B/" 2>/dev/null; ls "$B"

# stop the old daemon by its PID (or `tools/launchd.sh uninstall` on macOS), then install
cargo install --locked --path crates/agentlinkd
cargo install --locked --path crates/agentlink
cargo install --locked --path crates/agentlink-hook
tools/launchd.sh install                     # macOS; elsewhere start agentlinkd as you do now
agentlink status                             # daemon up, devices listed
```

**Usage on the dock.** The daemon learns the 5 h and weekly figures only from Claude Code's status
line. Run `agentlink hooks statusline` and put the block it prints in `~/.claude/settings.json` as
`statusLine` (the command is `agentlink-hook statusline`; `--chain '<your command>'` keeps a status line you already have; core `daemon/README.md`). The figures live in the daemon's memory,
so after a restart the dock stays empty (tracks and a plug) until the next status-line run; a
subscription account only, local sessions only. If `CMD:ALINK DUMP` shows no model and no context
for any session, the status line is not installed.

**Tap to turn pages (reader).** The reader turns pages by swipe only by default. For taps: Settings,
Controls, page-turn gestures "Tap and swipe". Side effect: while a needs-you pip shows, a tap in the
page's top-right corner (72 x 64 px) opens the request instead of turning the page.

## 6. Flash the reader

```sh
cd <fork checkout>                           # github.com/mrg327/crosspoint-agentlink
git fetch origin && git switch exp/overhaul && git pull --ff-only
pio run -e agentlink-x4pro

# by USB (cable in, serial console closed)
pio run -e agentlink-x4pro -t upload
# or over the link, USB or BLE (a patch when the daemon has the running image)
agentlink ota .pio/build/agentlink-x4pro/firmware.bin   # --device <uid prefix> if several
```

`agentlink ota` ends with `ok` once the reader says hello with the new `fw`. An image that never
links rolls back by itself.

## 7. Go back

```sh
# reader: the build before Folio
git switch --detach 4fa968bc && pio run -e agentlink-x4pro -t upload
#   (or: pio run -e agentlink-x4pro && agentlink ota .pio/build/agentlink-x4pro/firmware.bin)
# daemon: core e3eb39e, or the backup
git -C <core checkout> switch --detach e3eb39e && cd <core checkout>/daemon && cargo install --locked --path crates/agentlinkd   # and agentlink, agentlink-hook
#   or: stop agentlinkd, copy "$B"/* back over the installed binaries, start it again
```

A 0.29 reader works with the 0.30 daemon, and a 0.30 reader with the 0.29 daemon (no review
bodies). The NVS keys `pips`, `glow`, `desk`, `fun`, `day`, `home` stay in namespace `alink`; the old build ignores them.

## 8. Commits

Fork `exp/overhaul`, on `4fa968bc`:
plan `afaeee4c` `12589d27`;
S1 design system `c636b210` `f9deb7c2` `653360be` `6cb7ca34` `ddb241a8` `0addeb6a` `65995d56` `b157a991`;
S2 notes `e3c0ec74`;
S3 reader data `b5f68957` `17ea3940` `8ddf8895` `4912cf2e` `a26b7306` `b41092b9`;
S4 Deck `7a827a71` `69e101ea` `79c32221` `62435c75` `bebcb507`;
S5 Review `5820041a` `f0bb7d61` `c8a0e898` `e8ee32df` `bbb224ab` `a4614763`;
S6 Focus Request `1a19ef19` `b63ddad9` `96ac688a` `3532c09a` `d7d2b641`;
S7 Focus Now, Trail `2523b59f` `fd7d9b02` `d6642a9c` `8f08d35d` `5d05d1c5` `eabc16c6`;
S8 Pulse, Desk `48009aa3` `4cb94d04` `970c344b` `7c4f07e3` `38db5e95` `436ed6d9` `d5386aee`;
wrap-up: the commit that adds this sheet;
the fun `7838f515` `d6f37fcb` and its docs commit;
Home `b075bc1f` `cb8e90a7` `537c5d6c` and its docs commit (`git log -1 origin/exp/overhaul`).

Core `claude/exp-overhaul`, on `e3eb39e`: `3cd221e` `1fecc09` `8bfc4c7` `252f7a2` (protocol 0.30,
issue 20261209-d672), `6940b44` `20243d9` (drawable review text, issue 20261209-bac0).

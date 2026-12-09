# Folio: the morning review

The owner's sheet for the overnight build of [PLAN.md](PLAN.md). Every stream fills in its part.
Nothing here has run on a panel: each stream says "builds and passes its host tests", and the
hardware tests below are what to check on the X4 Pro.

## 1. Flash

Branches: `exp/overhaul` in this fork, `claude/exp-overhaul` in core.

```sh
# Reader
git fetch origin && git checkout exp/overhaul
pio run -e agentlink-x4pro -t upload

# Core (S2 moved it to protocol 0.30)
git fetch origin && git checkout claude/exp-overhaul
cd daemon && cargo build --workspace
# stop the running agentlinkd by its PID (never `pkill -x agentlinkd` on a machine that runs it as
# a service), then start the new one as usual: `cargo run -p agentlinkd`, or on macOS
# `cargo install --locked --path crates/agentlinkd && tools/launchd.sh install`
cargo run -p agentlink -- status        # the daemon is up, the reader is listed under devices
```

A 0.30 daemon serves today's 0.29 reader and the watch exactly as before (the new keys and
`cmd review` are gated on the device's minor). A 0.30 reader against an older daemon gets no
review bodies and shows a request's full text as before.

## 2. What was built

| Stream | State | Commits |
| --- | --- | --- |
| S1 design system | done (builds and passes its host tests) | see PLAN §17 |
| S2 protocol 0.30 | done in core (builds and passes its host tests and e2e) | core `1fecc09`, `8bfc4c7` (issue 20261209-d672) |
| S3 reader data | done (builds, passes its host tests and the USB end-to-end run) | `b5f68957`, `17ea3940`, `8ddf8895`, `4912cf2e` and the docs commit |
| S4 Deck | | |
| S5 Review | | |
| S6 Focus: Request | | |
| S7 Focus: Now, Trail | | |
| S8 Pulse, Desk, wrap-up | | |

**S1.** `lib/AgentUi`: `Box`, `Canvas`, `Tokens`, `Text` (`fitText`, `wrapText`), `Format`,
`Kinds`, `Kit` (rail, battery, card, four buttons with their armed state, bar, chip, pill, page
dots, hatch, and from the stretch list tabs, pips and the ribbon), `Legend`. The glyph set moved to
`lib/AgentUi/include/AgentUi/Glyphs.h` with the 23 new shapes and Folio's sizes; the masks are now
`inline constexpr`, so a mask used in several files is kept once (this alone saved 2.4 KB of
flash). On the reader: `GfxCanvas` (`src/activities/agentlink/AgentCanvas.*`), the shared refresh
cadence `agentscreens::nextRefresh()`, `agentscreens::OPEN_CLEAN` and `agentscreens::present()`,
and the Legend screen (`AgentLegendActivity`), opened from the PC glyph at the right of the Agents
header. On the PC: `RecordCanvas`, `agentui_preview` and `lib/AgentUi/tools/preview.py`, which
painted the pictures in `preview/`. The old screens are unchanged and still use their own counters.

**S2.** Core only (no firmware change). Protocol 0.30: for an `Edit`, `MultiEdit` or `Write`
the daemon builds a line diff of the text the tool call carries, for an `ExitPlanMode` with a
string `plan` the plan's cleaned text, and titles that card "Review plan". The attention carries
`rv` (1 diff, 2 plan), `rl` (bytes), `la` / `lr` (whole-diff line counts) and the agent's own
`note` (the call's `description`, 120 bytes); `cmd review` (op 22) serves the body as `detail`
chunks marked `rv`. Gate `REVIEW_MINOR = 30`. From the stretch list: Copilot CLI's `edit` /
`create` calls with their text are reviewed, and a web fetch's `prompt` is its note. Design:
core's `docs/design/REVIEW.md`; code `daemon/crates/agentlink-core/src/review.rs`.

**S3.** No screen changes: the old screens look and act as before. `lib/AgentLink` speaks proto
0.30 and claims `feature_graph` (12) and `feature_usage` (13) in `feats_more`. The model holds 12
sessions and 4 requests on the X4 Pro (`AGENTLINK_MAX_SESSIONS` / `AGENTLINK_MAX_ATTENTIONS`, 8 and
2 by default). A session now also keeps its branch, start, snooze, notify, step result, suggested
replies (3), job estimate and exit, model, permission mode, pull request and its state, the turn's
figures and the queued message; a request its review kind and length, note and line counts. The
link keeps the welcome's `replies` presence, time zone and cfg (alert, quiet until, done buzz),
the last `usage` and the graph of the session last asked for. New commands: `cancel`, `rerun`,
`snooze`, `notifyDone`, `unqueue`, `typeReply`, `fetchGraph`, `fetchReview` (the one `Detail`
buffer also holds a review body; chunks are told apart by `rv`). `CMD:ALINK DUMP` prints all of
it. The link grew from 21 KB to 29 736 B (`sizeof(Link)` in the host build with 12 and 4).

## 3. Not built, and known gaps

- S1: the Legend's last page does not hold the two Pulse settings rows (PLAN 7.4); they belong
  with Pulse (S8), which adds the settings.
- S1: the firmware host suite (`test/CMakeLists.txt`) includes `lib/AgentUi/test`. The S1 review
  configured and ran it once in a scratch directory, deleted after: 1352 of 1352 passed.
- `pio check` with no `-e` checks the `default` env, which does not define
  `CROSSPOINT_AGENTLINK`, so it skips every AgentLink screen. Run it with `-e agentlink-x4pro`
  (PLAN 16) as well; at S1 both find no defects.
- S1: the `agentlink` env (boards without PSRAM) was not built (PLAN 13).
- S2: Copilot's `apply_patch` has no review body (its patch format is not parsed).
- S2: `agentlink status` does not print the protocol version; the daemon's 0.30 shows in the
  `welcome` of `agentlink trace` (`"proto":[0,30]`), see H2.
- S3: the `agentlink` env (boards without PSRAM) was not built; its model stays at 8 and 2.
- S3: `cmd type` with the welcome's own replies (arg below 100) has no command on the reader; only
  the session's suggested replies (`typeReply`, arg 100 + index) do. The welcome's reply texts are
  not kept, only whether they came.
- S3: a job's `exit` stays on the session after it runs again (the daemon sends it with the delta
  that finishes; the reader keeps it until the next one). Screens show it only when finished.
- S2: on core's branch, `scripts/check --changed` reports one commit-message finding on an older
  commit from main (`12f4a36`, subject 79 characters); every S2 commit passes.

## 4. Sizes

`pio run -e agentlink-x4pro`:

| | Static RAM (B) | Flash (B) |
| --- | --- | --- |
| before S1 (`12589d27`, this machine) | 117 692 | 5 488 258 |
| after S1 | 117 692 (+0) | 5 502 510 (+14 252) |
| after S3 | 117 716 (+24) | 5 506 614 (+4 104) |

The plan's baseline (115 692 / 5 486 534 at `4fa968bc`) came from another build machine; the
deltas above are measured on one.

## 5. Look first

The pictures in [`preview/`](preview/), in the order of a first walk (later streams add theirs):

| Picture | What |
| --- | --- |
| [legend-1](preview/legend-1.png), [legend-2](preview/legend-2.png), [legend-3](preview/legend-3.png) | The Legend's three pages |
| [kit](preview/kit.png) | Every Kit component in every state |

Render them again with:

```sh
cmake -S lib/AgentUi/test -B build/aui -G Ninja && cmake --build build/aui
build/aui/agentui_preview build/aui/preview && python3 lib/AgentUi/tools/preview.py
```

## 6. Hardware tests

The serial console takes `CMD:TAP fx fy [ms]` and `CMD:SWIPE ms fx1 fy1 fx2 fy2 …` (fractions of
the screen as shown, portrait), and `CMD:SCREENSHOT` ([../MVP.md](../MVP.md), Test hooks). Watch the
log for `ALINK` lines.

### H1. The Legend (S1)

1. Home > Agents. The Agents screen looks and behaves as before (tiles, header, refreshes).
2. Tap the PC glyph at the right of the Agents header (`CMD:TAP 0.923 0.051`). The Legend opens
   with **one fast refresh**: the log shows `ALINK ui legend draw=<ms> mode=fast`. Note the
   `draw=` time (the plan's budget is 30 ms at 240 MHz).
3. Page 1 holds the six states, the eleven call kinds and the first actions (allow, deny,
   always), with a hairline between the groups and three dots at the foot, the first filled.
4. Press the lower side key (or `CMD:SWIPE 300 0.7 0.5 0.3 0.5`): page 2, one more
   `ALINK ui legend … mode=fast` line. Again: page 3. A further press does nothing (no paint, no
   log line). The upper side key goes back a page.
5. Every glyph can be told from the others and reads at 36 px; each word fits its cell. Compare
   with `preview/legend-*.png`; a word may break a pixel or two differently on the panel.
6. Back (the Back key, the back mark at the top left `CMD:TAP 0.081 0.046`, or a swipe from the
   left edge `CMD:SWIPE 300 0.02 0.5 0.4 0.5`): the Agents screen returns, as before.
7. Refreshes: the Legend shares one counter with every Folio screen: every Nth paint (N = Settings
   > Refresh frequency, default 15) is a half refresh (`mode=half`). Paging through 15 times shows
   one `mode=half` line.
8. Ghosting: after Back, and after a few page turns, nothing of the previous page should remain.
   **If fast opens ghost,** set `constexpr bool OPEN_CLEAN = true;` in
   `src/activities/agentlink/AgentScreens.h` and flash again: each Folio screen's first paint is
   then a half refresh (`mode=half` on open), page turns stay fast.
9. Sleep: with no request waiting, the Legend left alone sleeps after the normal auto-sleep time.
   With a request waiting on the PC (one tile in "needs you" on the Agents screen), open the
   Legend and leave it: the reader stays awake, as on the Agents screen.

### H2. The daemon at protocol 0.30 (S2)

No screen of its own: the review bodies are seen on the reader through H5 (Review) and H6 (the
Request leaf). On the PC, after building and restarting the daemon from `claude/exp-overhaul`
(§1):

1. `cargo run -p agentlink -- status` (in core's `daemon/`): the daemon is up and the linked reader
   (and the watch, if linked) is listed under `devices` as before.
2. `cargo run -p agentlink -- trace --follow`, then unplug and plug the reader (or wait for a
   re-handshake): the `welcome` line carries `"proto":[0,30]`; the reader's `hello` still says
   its own minor (0.29 before S3, 0.30 after).
3. With today's reader (0.29): ask an agent for an edit. The request card looks and acts as before
   (title "Edit file", the path); the trace's `attention` has none of `rv`, `rl`, `note`, `la`,
   `lr`. Approve with the usual hold: the edit goes through.
4. The watch, if linked, behaves as before (it is at or below 0.29 and gets nothing new).
5. Without a device: from core's root, `uv run --with cbor2 --with websockets python
   daemon/tools/review_e2e.py "$PWD"` prints 22 PASS lines (an edit, a 300-line write, a plan and
   a shell command, against fake devices at 0.30 and 0.29).

### H3. The reader's data at 0.30 (S3)

No screen of its own. With the daemon from `claude/exp-overhaul` running (§1), the reader flashed
from `exp/overhaul`, two or three agents at work (one Claude Code session in plan mode on a branch
with an open pull request is ideal), and the reader on the USB cable with a serial console open:

1. `CMD:ALINK STATUS` answers `ALINK_OK mode auto transport usb linked 1 ble … host <pc>`. The
   boot log has `ALINK link up transport usb: link <n> bytes` with n about 30 000 (it was about
   21 000): the link is still one allocation.
2. `cargo run -p agentlink -- trace --follow` on the PC, then unplug and plug the reader: the
   reader's `hello` says `"proto":[0,30]` and its `feats_more` lists `graph` and `usage`.
3. `CMD:ALINK DUMP` answers with, in this order:
   - `ALINK dump link linked=1 proto=0.30 replies=1 tz=<your offset in minutes> alert=0 quiet=0
     buzz=<0|1> privacy=<n> sessions=<n> requests=<n> v=… uv=… gv=…`
   - one `ALINK dump s sid=… st=… ag=… repo=… br=<branch> mdl=<model> pm=<0-5> ctx=<0-100, 255
     unknown> pr=<number> prs=<0-4> …` line per session: check `br`, `mdl`, `pm` (1 for plan mode)
     and `ctx` against the agent's own status line;
   - one `ALINK dump r rid=… rv=… rl=… la=… lr=… note=<bytes>` line per waiting request
     (`qd` and `note` are lengths only: they are the user's and the agent's own words);
   - `ALINK dump usage at=<unix> age=<s> has=<bits> h5=… h5r=… h5o=… wk=… wkr=… wko=…`: `h5` and
     `wk` are the 5-hour and weekly percentages the PC's status line shows (`has=00` and zeros
     until the daemon has read them once, after a Claude Code status line ran);
   - `ALINK dump graph sid=0 … nodes=-`, as no session was opened yet;
   - `ALINK_OK …`.
4. Nothing on the reader asks for a graph yet (S7's Trail leaf will). Until then the graph line
   stays at `sid=0`; the end-to-end run and the host tests cover the fetch.
5. Ask an agent for an edit: `CMD:ALINK DUMP` shows the request with `rv=1`, `rl=<bytes>`, `la` and
   `lr` its line counts and `note=` 0 or the length of the call's description. The request card is the old
   one and acts as before; approve or deny it as usual.
6. The old screens: Home > Agents shows the tiles as before (now up to 12 sessions over pages),
   a request opens the old request screen, the banner over a book comes and goes as before,
   the keyboard and its quick-reply tiles work. No screen repaints more often than before: a
   change of model, mode or branch alone moves the link's version, but the old screens repaint
   only when their own hash changes (`ALINK tiles v<n>` lines may appear without a
   `tiles repaint` line).
7. `CMD:ALINK FOO` answers `ALINK_ERR …` as before.

Without a device: in the fork, `cmake -S lib/AgentLink/test -B build/al -G Ninja && cmake --build
build/al && ctest --test-dir build/al` (142 tests, 32 of them S3's), and `uv run
lib/AgentLink/tools/usb_e2e.py --core <core> --device build/al/agentlink_pty_device` (19 PASS
lines, among them a review body fetched from the real daemon and compared with the edit the hook
sent).

## 7. If something looks wrong

- `agentscreens::OPEN_CLEAN` (above): a half refresh on every Folio screen's first paint.
- `CMD:ALINK GLOW 0`, `CMD:ALINK PIPS 0`, `CMD:ALINK DESK 0`: added by later streams (S8).
- Back to the build before Folio: `git checkout 4fa968bc && pio run -e agentlink-x4pro -t upload`.

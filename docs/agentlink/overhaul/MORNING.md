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
| S4 Deck | done (builds and passes its host tests) | see PLAN §17 |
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

**S4.** The Deck replaces the tile screen (Home > Agents; the class and its name `Agents` are
unchanged). `lib/AgentUi` gained `Deck.h` (view, build, layout from Tokens only, draw, hit test,
urgent and all hashes, and `usageRow()`, the dock's trust rule as one function) and `Gauges.h`.
The hero is the first session of `Model::ordered()`, 424 px with four sessions or fewer, else
280 px with five spines per page; its body follows the state (approval: tool, title, the agent's
note, the command in `Code`, the diff's line counts and the seconds left; question: the text and
its options as pills; working: the ribbon, the summary, the tool; done: the turn's chips, the last
message and, in the tall hero, the closing question and its replies; failed; idle; a job with its
estimate bar or its exit). The meta row carries the model, the mode's mark, the branch, the pull
request and a context bar. The rail shows the link (plug, bt, or the struck PC), the PC's name, an
empty slot for S8's pin, the legend mark (which replaces S1's tap on the header's PC glyph) and the
battery. The dock shows the 5-hour and weekly windows with the pace tick and the reset or run-out
time; a tap opens Gauges (`AgentGaugesActivity`, name `AgentGauges`). From the stretch list: the
hero's ribbon comes from the daemon's graph, asked for once each time a working session becomes the
hero (never on a timer); without it the reader's own last three steps. Every spine state has its
second line. Focus is still the old session screen (`AgentDetailActivity`); the old request and
message screens open from it and from the banners as before.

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
- S4: the pin (Desk mode) has an empty slot on the Deck's rail; S8 fills it.
- S4: the Gauges page shows a clock time only for a reset or run-out less than a day away (no
  weekday words); PLAN 7.3's mockup shows "Thu 09:30" for the week.
- S4: the Gauges view and layout take 1.5 KB with twelve agents (PLAN 11.1 says 1 KB);
  `static_assert` in `Gauges.h`.
- S4: the hero's corner tab carries the "!" as two small white bars (no font has a glyph that
  fits a 20 px tab).
- S4: the old `ALINK tiles …` log lines are gone; the Deck logs `ALINK deck repaint: urgent <hash>
  sessions <n> waiting <n> hero <sid>` for each paint it asks for, then `ALINK ui deck draw=<ms>
  mode=fast|half`.

## 4. Sizes

`pio run -e agentlink-x4pro`:

| | Static RAM (B) | Flash (B) |
| --- | --- | --- |
| before S1 (`12589d27`, this machine) | 117 692 | 5 488 258 |
| after S1 | 117 692 (+0) | 5 502 510 (+14 252) |
| after S3 | 117 716 (+24) | 5 506 614 (+4 104) |
| after S4 | 117 716 (+0) | 5 528 914 (+22 300) |

The plan's baseline (115 692 / 5 486 534 at `4fa968bc`) came from another build machine; the
deltas above are measured on one.

## 5. Look first

The pictures in [`preview/`](preview/), in the order of a first walk (later streams add theirs):

| Picture | What |
| --- | --- |
| [legend-1](preview/legend-1.png), [legend-2](preview/legend-2.png), [legend-3](preview/legend-3.png) | The Legend's three pages |
| [deck-request](preview/deck-request.png) | The Deck: a request in the hero (heavy frame, tab), five spines, the dock |
| [deck-question](preview/deck-question.png), [deck-working](preview/deck-working.png), [deck-done-tall](preview/deck-done-tall.png), [deck-error](preview/deck-error.png), [deck-job](preview/deck-job.png) | The tall hero by state; done-tall's week runs out early (hatched tail, warning) |
| [deck-12](preview/deck-12.png), [deck-12-p2](preview/deck-12-p2.png), [deck-12-p3](preview/deck-12-p3.png) | Twelve sessions over three pages of spines, the hero stays |
| [deck-lost](preview/deck-lost.png), [deck-empty](preview/deck-empty.png), [deck-never](preview/deck-never.png), [deck-meta](preview/deck-meta.png) | Link lost (hatched, dashes), no sessions, never linked, privacy meta (glyphs only) |
| [gauges](preview/gauges.png), [gauges-unknown](preview/gauges-unknown.png) | Gauges, and with a stale reading |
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

1. Home > Agents. Since S4 this is the Deck (H4).
2. Tap the legend mark on the Deck's rail (`CMD:TAP 0.835 0.046`; before S4 the PC glyph at the
   right of the Agents header). The Legend opens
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

### H4. The Deck and Gauges (S4)

Daemon from `claude/exp-overhaul`, reader from `exp/overhaul`, the serial console open. Taps for
the X4 Pro's portrait screen: back `CMD:TAP 0.081 0.046`, legend mark `CMD:TAP 0.835 0.046`, the
hero `CMD:TAP 0.5 0.25`, the first spine under a short hero `CMD:TAP 0.5 0.496` (under a tall hero
`CMD:TAP 0.5 0.676`), the dock `CMD:TAP 0.5 0.956`. Every Deck paint logs `ALINK deck repaint: …`
when the Deck asked for it, then `ALINK ui deck draw=<ms> mode=fast|half`.

1. Home > Agents: the Deck opens with **one fast refresh** (`ALINK ui deck draw=<ms> mode=fast`).
   Note `draw=` (the plan's budget is 40 ms at 240 MHz). Compare with `preview/deck-*.png`.
2. One agent working, one idle: the **tall hero** (424 px) shows the working one with its ribbon
   and summary; one spine shows the other. The first time a working session becomes the hero,
   `CMD:ALINK DUMP`'s graph line shows its `sid` (one `cmd graph`, no more while it stays the
   hero). Tap the spine: that agent's screen (the old session screen) opens; Back returns to the
   Deck (one paint).
3. Make an agent ask for permission: **within 3 s** the hero becomes that agent with the 6 px frame
   and the black corner tab; **one** `ALINK ui deck` line. The hero shows the tool's glyph, the
   title, the agent's note when it sent one, the command and the seconds left. Answer at the PC:
   one more paint (after the 3 s floor), the hero changes back. The banner over a book and the old
   request screen (from Focus) still work as before.
4. Let agents work for five minutes without touching the reader: **no** `ALINK ui deck` line
   unless a request came or a session started or ended (the ages, states, summaries, context bars
   and usage ride along). Then tap an empty spot (the strip just above the dock, `CMD:TAP 0.5
   0.909`): one paint, the ages and bars are current.
5. Six or more sessions: the side keys (or `CMD:SWIPE 300 0.5 0.7 0.5 0.3`) page the spines, one
   paint per page; the dots above the dock follow, the black side tabs show, the hero stays. A
   press past the last page paints nothing.
6. The dock against the PC's status line: the two percentages match; the time after the reset
   mark is the time until `resets_at` to the minute; the tick sits at the elapsed share of the
   window (2 h of 5 h passed: 40% along). `CMD:ALINK DUMP`'s usage line has the same figures. Tap
   the dock: **Gauges** opens with one fast refresh (`ALINK ui gauges …`): the two windows with
   their clock times (a week's only within a day), the agents with a context figure, fullest
   first. A tap anywhere or Back returns.
7. Stop the daemon: the Deck turns hatched (on USB within about 15 s), the rail shows the struck
   PC, the dock's bars show dashes; one paint. Taps on the hero, spines and dock do nothing; back
   and the legend still work. Start the daemon: one paint, the Deck is live again.
8. Leave the Deck for a minute with no request waiting: the reader sleeps as it would elsewhere.
   With a request waiting it stays awake.
9. Never linked (reader booted with no PC): the struck thin PC and "Waiting for the PC"; `CMD:ALINK
   STATUS` shows the pair window held open while the Deck shows.

Without a device: `cmake -S lib/AgentUi/test -B build/aui -G Ninja && cmake --build build/aui &&
ctest --test-dir build/aui` (55 tests, 20 of them S4's: boxes for 0, 1, 4, 5, 6 and 12 sessions,
tappable boxes, the urgent hash, the dock's trust rule, Gauges).

## 7. If something looks wrong

- `agentscreens::OPEN_CLEAN` (above): a half refresh on every Folio screen's first paint.
- `CMD:ALINK GLOW 0`, `CMD:ALINK PIPS 0`, `CMD:ALINK DESK 0`: added by later streams (S8).
- Back to the build before Folio: `git checkout 4fa968bc && pio run -e agentlink-x4pro -t upload`.

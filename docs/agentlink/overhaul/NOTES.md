# Folio: build notes and hardware tests

Each stream's notes for the overnight build of [PLAN.md](PLAN.md), with the full hardware tests
H1 to H8. The short sheet is [MORNING.md](MORNING.md). Nothing here has run on a panel: each stream
says "builds and passes its host tests".

## 1. Flash

The install, flash and rollback steps are in [MORNING.md](MORNING.md) §5 and §6.

## 2. What was built

| Stream | State | Commits |
| --- | --- | --- |
| S1 design system | done (builds and passes its host tests) | `c636b210`, `f9deb7c2`, `653360be`, `6cb7ca34`, `ddb241a8`, `0addeb6a`, `65995d56`, `b157a991` (plan: `afaeee4c`, `12589d27`) |
| S2 protocol 0.30 | done in core (builds and passes its host tests and e2e) | core `1fecc09`, `8bfc4c7` (issue 20261209-d672); fork `e3c0ec74` |
| S3 reader data | done (builds, passes its host tests and the USB end-to-end run) | `b5f68957`, `17ea3940`, `8ddf8895`, `4912cf2e`, `a26b7306`, `b41092b9` |
| S4 Deck | done (builds and passes its host tests) | `7a827a71`, `69e101ea`, `79c32221`, `62435c75`, `bebcb507` |
| S5 Review | done (builds and passes its host tests) | `5820041a`, `f0bb7d61`, `c8a0e898`, `e8ee32df`, `bbb224ab`, `a4614763` |
| S6 Focus: Request | done (builds and passes its host tests) | `1a19ef19`, `b63ddad9`, `96ac688a`, `3532c09a`, `d7d2b641` |
| S7 Focus: Now, Trail | done (builds and passes its host tests) | `2523b59f`, `fd7d9b02`, `d6642a9c`, `8f08d35d`, `5d05d1c5`, `eabc16c6` |
| S8 Pulse, Desk, wrap-up | done (builds and passes its host tests) | `48009aa3`, `4cb94d04`, `970c344b`, `7c4f07e3`, `38db5e95` and the docs commit |
| The fun: Blot, the Colophon | done (builds and passes its host tests) | `7838f515`, `d6f37fcb` and the docs commit; design [FUN.md](FUN.md) |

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

**S5.** Review replaces the last-message reader: `AgentMessageActivity` (name `AgentMessage`, its
`(renderer, input, sid)` constructor kept for the done banner and the message card) gained a
constructor for a request `(renderer, input, sid, rid)`. `lib/AgentUi` gained `Review.h`: the text
indexed once into line spans by kind (path, hunk, context, added, removed, left out, prose, code),
wrapped, indented (5 px a leading space, at most 80, a wrapped line 10 px further in with its bar),
paged (27 lines of `Code`, 22 on a request's last page; 16 of `Body`, 14 with buttons), drawn, hit
tested and hashed. A request fetches its review body (`cmd review`) when it has `rv`, else its full
text (`cmd detail`) when its text was cut, else shows the text it holds; against a daemon below 0.30,
or when the review fetch fails, the full text. A shell request's text is drawn in `Code`. The text and
its 700 spans live in one 8.3 KB block (`ReviewText`, allocated on open so it lands in PSRAM, freed
on exit). The last page of a request holds Allow (hold 1 s) and Deny; of a message the keyboard
(when it can type) and on PC. The hold is one helper, `src/activities/agentlink/AgentHold.h`
(touch and Confirm, armed cue: a buzz where there is a motor, else one inverted repaint), which the
old request screen now uses too. Until S6, a tap in the old request screen's text box opens Review
when the request has a review body or its text was cut. From the stretch list: a tap on the rail's
kind glyph goes to the last page. A new glyph size, `diff28`, for the rail.

**S6.** Focus replaces the request and session screen (the class and its name `AgentDetail` are
unchanged, and so are its three callers: the banner over a book, the Deck, the keyboard's strip).
`lib/AgentUi` gained `Focus.h`: the shell (rail with the agent's mark, the seconds left and a "1/3"
pill; leaf tabs), the Request leaf in five variants (approval, options, question, form, notice) and a
basic Now leaf, as a view, a layout from Tokens only, a draw, a hit test and two hashes. The content
box draws the review body's first lines exactly as Review does (`indexReviewText` and
`drawReviewLine`, which Review now exposes), from a 1 KB excerpt with 18 line spans kept in the view;
the box holds 15 lines of `Code` without a note and a rule, 10 with both, never fewer than 6 (the
note, then the context row, give way first). The activity keeps its button board as it was
(`rebuild()` builds the same buttons with the same holds in the same order; `activate()` sends the
same commands): what changed is the layout, the drawing and the navigation. New on the board: a
Review button (eye) on the Request leaf when the request has a review body or a cut text; it sends
nothing, it opens Review. A form shows one question at a time with a "1/3" pill (a tap: the next
question; a single pick moves on by itself). From the stretch list: the count pill in the rail (a
tap opens the next waiting request, of any agent) and a swipe up or down to the next or previous
agent in the Deck's order. The old helpers only the old screen drew with (`formatAge`,
`stateGlyph`, `stepGlyph`, `isClaude`, `drawPageDots` in `AgentScreens`) are gone.

**S7.** Focus is complete: the Now leaf of PLAN 7.7 and the Trail leaf of 7.8. `Focus.h` gained
the Now leaf's data (context, model, mode, branch, pull request, the ribbon from the graph or the
device's last steps, the turn's figures, a job's bar and exit, the queued message, the agent's
question and its suggested replies), `focusNowActs()` (the leaf's acts: the message card, the
queued message's cross, the replies, then the bar's five quiet buttons, each on or off) and
`focusCommand()` (what an act sends and the hold it needs, a pure function the tests walk), the
card layout (each card only when it applies, left out whole when there is no room, in the order
queued, figures, question, job, message: the message card goes last because it is the way into
Review), and the Trail (`trailMark()` from the node bits, `trailCell()`, header with the calls in
the turn and "+N earlier", the map of up to 64 calls eight to a row, the footer's counts by kind).
`Kit.h` now holds what the Deck and Focus share: the ribbon in the plan's look (a ring round the
running call, a small cross on a failed one, a sub-agent's call 8 px higher), `ribbonFrom()`, the
turn's chips, the context bar and the meta line, the small cross and the dotted ring; the Deck
uses them. `AgentDetailActivity`: the Now leaf's board is one button per act, sent through one
switch (`activate()`, `Kind::Now`): stop (`Link::cancel`, hold 1 s), Run again (`Link::rerun`, hold
1 s), a reply (`Link::typeReply`, hold 1 s), the bell (`Link::notifyDone`), snooze
(`Link::snooze`, 30 minutes), the queued message's cross (`Link::unqueue`), on PC, the keyboard,
the message. A button that does not apply is hatched and takes no touch. The Trail tab shows when
the daemon is at 0.22 or later and the session is not a job; the side keys and sideways swipes
turn through the tabs shown. The graph is asked for when Trail opens, when Now opens on an agent at
work, and then only when a tap on the leaf (off its buttons) finds the call count moved, at most
every 2 s; that paint waits up to 0.5 s for the graph. A refused command shows a cross on its
button and the daemon's reason for 1.5 s, then goes in one repaint (on the Request leaf too, which
replaces S6's "until the next press"). From the stretch list: the lane kind's mark at a fork
(explore, task, general, code review, research, plan) and the Trail's footer.

**S8.** Pulse, Desk mode and the wrap-up. `lib/AgentUi/include/AgentUi/Pulse.h`: the banner's
rules as pure functions (`requestDue`: 2 s after arrival, not hushed, not snoozed; `finishWanted`;
`pipOf`: the mark of a session; `PulseMemory`: what was swiped away), `buildPulseView`, the three
banner looks and the pips (`drawPulse`), and the glow (`GlowPulse`, a non-blocking state machine
over a `GlowLight`; `GlowWatch`, which pattern the model asks for). The Kit's pips gained the ring
with a dot (finished) and the plus. On the reader: `agentbanner` is drawn by Pulse (its three
functions and their meaning for the EPUB reader unchanged); with no banner the pips show in the top
right corner, never repaint by themselves, and a tap on the corner while a needs-you pip shows opens
that request. `src/agentlink/AgentGlow.*` runs from `agentlinksvc::tick()` on every screen and through
`AgentHold::armedCue()` for a hold; it drives `HalFrontlight` only (never the settings, never the
clock). The link now keeps a request's `hush` (key 12, PRESENCE.md), so a request at its terminal
gets no banner and no pulse. Settings in NVS `alink`: `pips` (1), `glow` (1), `desk` (0), with
`CMD:ALINK PIPS 0|1`, `GLOW 0|1|2`, `DESK 0|1` (the status line after `ALINK_OK` ends with `pips
<n> glow <n> desk <n>`), and two rows on the Legend's last page (marks: off, on; glow: off, requests,
requests and finishes), each a tap to its next value. Desk mode: the Deck's rail shows the pin while
a USB host is on the cable; a tap fills it and stores `desk`. On, on a USB host, with the Deck in
front: the reader stays awake, the view is built again every 30 s and cosmetic changes repaint at
most once a minute (`RepaintGate::setCosmetic`, `COSMETIC_REPAINT_MS`), and the hero's graph is
asked for again when its call count moved, at most every 30 s. Wrap-up: 17 glyph sizes nobody draws
left the generator's list (no flash change: unused inline masks were never linked); `glow28` is new.
MVP.md points at Folio and its done-banner test is in the new look.

**The fun** ([FUN.md](FUN.md)). Two features outside the plan, neither of which paints by itself.
Blot, a drop of ink with five faces (`agentui::Mood`, `moodOf`), sleeps on the quiet Deck where the
PC's mark was. The Colophon is the sleep screen when the reader is put down outside a book: a
24-hour dial with a spoke for each hour a turn finished in, the day's counts and figures, the last
seven days and the run, with Blot in the hub in the mood of that moment. `lib/AgentUi` gained
`Colophon.h` (Blot, the day's ledger as pure functions, the page's view, layout and draw); the
reader `src/agentlink/AgentDay.*` (the ledger counted in `agentlinksvc::tick()` at most every 2 s,
stored in NVS `alink` / `day` on the way to sleep when it changed, drawn by `SleepActivity` in
place of the sleep screen with the same two refreshes). One setting, `fun` (0 off, 1 Blot, 2 Blot
and the Colophon, the default): `CMD:ALINK FUN 0|1|2`, a third row on the Legend's last page;
`CMD:ALINK DAY` prints the ledger. No protocol change.

## 3. Not built, and known gaps

- S1 (done in S8): the Legend's last page holds the two Pulse settings rows.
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
- S4 (done in S8): the pin (Desk mode) on the Deck's rail.
- S4: the Gauges page shows a clock time only for a reset or run-out less than a day away (no
  weekday words); PLAN 7.3's mockup shows "Thu 09:30" for the week.
- S4: the Gauges view and layout take 1.5 KB with twelve agents (PLAN 11.1 says 1 KB);
  `static_assert` in `Gauges.h`.
- S4: the hero's corner tab carries the "!" as two small white bars (no font has a glyph that
  fits a 20 px tab).
- S4: the old `ALINK tiles …` log lines are gone; the Deck logs `ALINK deck repaint: urgent <hash>
  sessions <n> waiting <n> hero <sid>` for each paint it asks for, then `ALINK ui deck draw=<ms>
  mode=fast|half`.

- S5 (done in S6): Review opens from the Request leaf's content box and from its Review button.
- S5: a refused answer keeps its cross and the daemon's reason until the next page turn (PLAN 5 says
  1.5 s; clearing it would cost a second repaint).
- S5: an Allow let go before 1 s sends nothing and paints nothing (no "hold" hint on the panel).
- S5: link lost closes Review as it closed the old message reader (the agent screens' USB-gone
  rule); the hatched lost state in `Review.h` (`lost`) is drawn only while the link object exists
  but is not linked.
- S5: there is no side-tab component in the Kit, so Review draws no side tabs (the old reader did).
- S6: a refused answer keeps its cross and the daemon's reason (in the context row) until the next
  press, as in Review (PLAN 5 says 1.5 s; clearing it would cost a second repaint).
- S6: the words "Sent", "Done" and "Hold" are no longer painted: an accepted answer paints nothing,
  a hold let go early paints nothing (no refresh), a refusal is a cross on its button.
- Since then: the first early release inverts the hold mark and, on a request, says "Hold to
  confirm" (one repaint). A tap that does nothing read as broken in a user test.
- S6: on the Now leaf, a request answered on the PC takes the Request tab away and the screen
  stays; on the Request leaf the next waiting request opens, or the screen closes (as before).
- S6: a review body and a request's full text share the link's one detail buffer: Focus fetches
  the review first and the full text only when there is no review (an older daemon, or the fetch
  failed). Back from Review or the keyboard, it fetches again only what the buffer no longer holds.
- S6: an option row of a permission that grants (a hold of 1.5 s) looks like any other row.
- S6 (done in S7): the Now leaf is complete and Trail is built.
- S7: the snooze button does not show whether the agent is snoozed (no mark for `snz`); a second
  tap snoozes again for 30 minutes from then.
- S7: a reply row, Run again and stop arm by inverting (no motor on the X4 Pro), as every hold does.
- S7: the meta row is drawn for a job too (empty: a job has no model or branch), so the geometry
  stays the same for every agent.
- S7: the message card is a fixed 144 px (three lines of Body) even for a one-line message.
- S7: a refused command takes a 30 px row over the bar for its reason; that can leave a card out
  for those 1.5 s (the question before the message card).
- S7 review: an accepted bell, cross or Run again repaints once its effect is in the model (up to
  0.6 s after `ok`), not with the result alone (which showed the old bell or card until the next
  touch). A held button whose board moved under it (a card came or went) sends nothing on release.
  The front keys skip buttons that are off.
- S7: "+N earlier" is the one word on the Trail (`STR_AGENTS_EARLIER`, added to english.yaml).
- S7: what is pure is tested (which acts, on or off, what each sends and with which hold); the
  switch in `AgentDetailActivity::activate()` from a `FocusCmd` to the `Link` call, the graph's
  fetch timing and the 1.5 s refusal are read, not tested.
- S8: the stretch item (a long press on the pips' corner opens the Deck) is not built: the reader's
  own long press on a page (word lookup and selection) would compete for it, and that cannot be
  judged without the panel. The swipe up from the bottom edge still opens the Deck from a book.
- S8: a finish pulses with glow 1 too when the session was armed to notify when done (the bell),
  as PLAN 8 row 11 promises; with glow 2 every finish the banner shows pulses.
- S8: the snooze button still shows no snoozed state (S7's gap); a snoozed agent shows no pip, no
  banner and no pulse until `snz` passes. Without the daemon's clock (no welcome yet) a snooze holds.
- S8: a pulse that the user interrupts by switching the light off puts the stored brightness back
  (lighting nothing); one interrupted by a brightness change keeps the user's brightness.
- S8: the Frontlight panel opened during a pulse (0.15 to 0.3 s) would read the pulse's brightness
  as its start value.
- S8: the old `nextRefresh(int&)` stays: the keyboard (`AgentKeysActivity`) and the pairing screen
  still use it.
- S8: the pips sit 11 px from the area's top and 10 px from its right, on a white patch 4 px larger
  than the row; on a page whose text starts higher than that, the patch covers a few pixels of it.

## 4. Sizes

`pio run -e agentlink-x4pro`:

| | Static RAM (B) | Flash (B) |
| --- | --- | --- |
| before S1 (`12589d27`, this machine) | 117 692 | 5 488 258 |
| after S1 | 117 692 (+0) | 5 502 510 (+14 252) |
| after S3 | 117 716 (+24) | 5 506 614 (+4 104) |
| after S4 | 117 716 (+0) | 5 528 914 (+22 300) |
| after S5 | 117 716 (+0) | 5 536 466 (+7 552) |
| after S6 | 117 716 (+0) | 5 541 058 (+4 592) |
| after S7 | 117 716 (+0) | 5 549 150 (+8 092) |
| after S8 (`38db5e95`) | 117 796 (+80) | 5 556 226 (+7 076) |
| final, clean build (`d5386aee`) | 117 796 (+0) | 5 556 234 (+8) |

| the fun (FUN.md) | 117 940 (+144) | 5 567 738 (+11 504) |
| the audit fixes (AUDIT.md) | 117 964 (+24) | 5 573 094 (+5 356) |
| Home (HOME.md) | 117 964 (+0) | 5 585 354 (+12 260) |

The second pass ([REFINE.md](REFINE.md)), one row a stream:

| | Static RAM (B) | Flash (B) |
| --- | --- | --- |
| before R1 (`024c0d6d`, after the bench merge) | 118 044 | 5 591 898 |
| R1 Foundation and sheets: Kit II and the v2 tokens, linked into no screen | 118 044 (+0) | 5 591 898 (+0) |
| R2 The glyph set and Blot II: the house line from Lucide, the five states in ink, Blot's layers, age and touches | 118 052 (+8) | 5 593 326 (+1 428) |
| R3 Home at a glance: the first screen on Kit II (head, pips, gauge, dock, pet), the house-line glyphs at Home's sizes | 118 052 (+0) | 5 599 286 (+5 960) |
| R4 Deck, Desk mode and Gauges on Kit II: the lead and rows, the usage cell, one gauge part; the first pass's hero, spines and dock gone | 118 052 (+0) | 5 591 922 (-7 364) |
| R5 Focus's shell, Request page and sheet: one head with page dots, the zones of §6.5, a bar of three cells, the sheet, 32 px kind glyphs | 118 052 (+0) | 5 594 854 (+2 932) |
| R6 Focus's Now page and Details: the zones of §6.6, one content block, Type, More and Stop, the sheet's toggles; Details' tag lines and map of 24 px glyphs; the ribbon, cards and five buttons gone | 118 052 (+0) | 5 589 170 (-5 684) |
| R7 Review, the Legend and the Colophon: Review's head, path line and Focus bar; the Legend as one column of 24 px glyphs and phrases; the Colophon in Read, Label and Fine with Blot asleep; the 28 px masks gone | 118 052 (+0) | 5 580 366 (-8 804) |
| R8 Pulse as a running head: the slim head of Kit II (32 px, the state glyph, name, title, pips, hairline) in a band of 32; the banner's card, tab, pill, chevron, figures and error text gone | 118 028 (-24) | 5 575 526 (-4 840) |
| R9 Polish and wrap-up: the keyboard, tiles, pairing and update screens on the head part, the tokens and the 24, 32 and 48 px glyphs; the first Kit, the old tokens, Title and Tiny, the first pass's glyph sizes and `Look` gone; `agentui::v2` lifted | 118 028 (+0) | 5 563 142 (-12 384) |

The second pass ends at 5 563 142 B, 28 756 B under its baseline (5 591 898 B) and 88 756 B under its
hard limit (5 651 898 B); static RAM is 16 B under the baseline (118 044 B).

Folio before the fun: +104 B of static RAM and +67 976 B of flash on this machine (84.8% of the app
slot), under the plan's limit of 5 636 534 B. With the fun: +248 B and +79 480 B (85.0%), still under it.

The plan's baseline (115 692 / 5 486 534 at `4fa968bc`) came from another build machine; the
deltas above are measured on one.

## 5. Look first

The pictures in [`preview/`](preview/), in the order of a first walk:

| Picture | What |
| --- | --- |
| [pulse-pips](preview/pulse-pips.png) | A book page with the pips: from the right, needs you (its banner swiped away), failed, two at work, finished (the idle agent has none) |
| [pulse-request](preview/pulse-request.png), [pulse-request-more](preview/pulse-request-more.png) | The request banner: black tab with "!", the project, the tool's glyph, the open mark; with "+2" when two more wait |
| [pulse-done](preview/pulse-done.png), [pulse-error](preview/pulse-error.png) | A finished turn (2 px frame, files, lines, tests) and a failed one (4 px frame) |
| [deck-request](preview/deck-request.png) | The Deck: a request in the hero (heavy frame, tab), five spines, the dock |
| [deck-desk](preview/deck-desk.png) | The Deck on a USB host in Desk mode: the filled pin on the rail |
| [deck-question](preview/deck-question.png), [deck-working](preview/deck-working.png), [deck-done-tall](preview/deck-done-tall.png), [deck-error](preview/deck-error.png), [deck-job](preview/deck-job.png) | The tall hero by state; done-tall's week runs out early (hatched tail, warning) |
| [deck-12](preview/deck-12.png), [deck-12-p2](preview/deck-12-p2.png), [deck-12-p3](preview/deck-12-p3.png) | Twelve sessions over three pages of spines, the hero stays |
| [focus-request-diff](preview/focus-request-diff.png) | Focus, the Request leaf: an edit with its note, the diff's first lines with "+19 -2", allow, deny, always with its rule, on PC, review; the "1/3" pill |
| [focus-request-command](preview/focus-request-command.png), [focus-request-norule](preview/focus-request-norule.png), [focus-request-plan](preview/focus-request-plan.png), [focus-request-loading](preview/focus-request-loading.png) | A cut command (the eye at the foot), a whole one in 15 lines, a plan in the book font, a diff still on its way (path and counts) |
| [focus-options](preview/focus-options.png), [focus-question](preview/focus-question.png), [focus-form](preview/focus-form.png), [focus-notice](preview/focus-notice.png) | Options as rows; a question with a pick and Send; question 2 of 3 of a form (Send hatched until every question is picked); a notice to dismiss |
| [focus-now-working](preview/focus-now-working.png), [focus-now-queued](preview/focus-now-queued.png) | The Now leaf at work: state, age and context; model, accept-edits mark, branch, pull request; the ribbon with a sub-agent's calls raised, a failed test crossed, the running call ringed; the summary; the message card; the bar. Queued: the queued message with its cross, the bell filled (notify on) |
| [focus-now-done-ask](preview/focus-now-done-ask.png) | A finished turn: the figures (files, +40 -12, tests passed, 12m), the message card, the agent's question and two suggested replies; stop and the bell off |
| [focus-now-job](preview/focus-now-job.png), [focus-now-job-ended](preview/focus-now-job-ended.png) | A job: its command, its time against its estimate; ended: exit 101 and its length, Run again in the keyboard's place |
| [focus-now-error](preview/focus-now-error.png), [focus-now-meta](preview/focus-now-meta.png), [focus-now-refused](preview/focus-now-refused.png) | A failed turn (tests crossed); bypass mode's warning, a long branch cut in the middle, a pull request with changes asked; a refused stop (cross and reason over the bar) |
| [focus-trail-small](preview/focus-trail-small.png), [focus-trail-full](preview/focus-trail-full.png), [focus-trail-empty](preview/focus-trail-empty.png) | Trail: seven calls; 64 of 76 calls with three sub-agents (ringed, numbered, their kind at the fork, brackets at fork and merge), a failed call crossed, the running one dotted, the counts by kind at the foot; a new turn with no calls |
| [focus-refused](preview/focus-refused.png), [focus-lost](preview/focus-lost.png) | A refused allow (cross and reason); link lost (the struck PC, every button hatched) |
| [deck-lost](preview/deck-lost.png), [deck-empty](preview/deck-empty.png), [deck-never](preview/deck-never.png), [deck-meta](preview/deck-meta.png) | Link lost (hatched, dashes), no sessions, never linked, privacy meta (glyphs only) |
| [gauges](preview/gauges.png), [gauges-unknown](preview/gauges-unknown.png) | Gauges, and with a stale reading |
| [legend-1](preview/legend-1.png), [legend-2](preview/legend-2.png), [legend-3](preview/legend-3.png) | The Legend's three pages; the last holds the two Pulse settings (marks on, glow for requests) |
| [review-diff-1](preview/review-diff-1.png), [review-diff-last](preview/review-diff-last.png) | Review: a diff's first page (path, hunks with line numbers, removed lines struck with a hollow bar, added bold with a solid bar, nine lines left out) and its last page with Allow and Deny |
| [review-plan](preview/review-plan.png), [review-text](preview/review-text.png), [review-message-last](preview/review-message-last.png) | A plan as prose, a long shell command in `Code`, a last message's last page with the keyboard and on PC |
| [review-cleared](preview/review-cleared.png), [review-refused](preview/review-refused.png), [review-loading](preview/review-loading.png) | The request cleared while read (buttons hatched, the PC mark), an answer the daemon refused, a slow link's hourglass |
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

### H5. Review (S5)

Daemon from `claude/exp-overhaul` (0.30), reader from `exp/overhaul`, the serial console open.
Review is reached from Focus's Request leaf (the banner over a book, or the Deck's hero): **tap
its content box** (`CMD:TAP 0.5 0.44`) or its Review button (`CMD:TAP 0.734 0.956`). Every Review paint logs `ALINK ui review draw=<ms>
mode=fast|half` (half once every N paints, N the "Refresh frequency" setting, as on every agent
screen); the fetch logs `ALINK review rid <rid>: in, <bytes> bytes, <lines> lines, <pages> pages`
(sizes only). Taps: next page `CMD:TAP 0.8 0.5`, previous `CMD:TAP 0.15 0.5`, back `CMD:TAP 0.081
0.046`, Deny `CMD:TAP 0.74 0.896`; Allow needs a finger (a 1 s hold). The rail's kind glyph jumps to
the last page: `CMD:TAP 0.42 0.046` for a diff, `0.635 0.046` for other requests, `0.82 0.046` for
a message.

1. **A 30-line edit.** Ask an agent for an edit of about 30 lines and let it ask for permission.
   Open the request, tap its text: Review opens within about a second, **one fast refresh** on USB
   (on BLE, if the body takes over 700 ms: the rail and an hourglass first, then **one more**
   refresh when the text is in). The rail: the project, the diff mark, `+N -M` (the terminal's
   counts), the hourglass and the seconds left. The page: the path (cut at its start), dashed hunk
   rules with the line number at the right when the daemon sends one, removed lines struck through
   with a hollow bar, added lines bold with a solid bar, `~ n` as a dotted rule with n. Compare with
   the diff in the terminal line by line. Compare with `preview/review-diff-1.png`. Note `draw=`
   (budget 30 ms at 240 MHz).
2. **Page to the end and allow.** The side keys (or `CMD:TAP 0.8 0.5`): **one refresh a page**,
   the dots follow; the last page holds 22 lines, Allow (black) and Deny. A press past the last page
   paints nothing. Hold Allow: at 1 s the button inverts (**one refresh**, the X4 Pro has no motor),
   lift: `ALINK cmd <id> sent: allow rid <rid>`, `ALINK cmd <id> ok`, Review closes with no paint
   of its own, and the request screen behind it closes or shows the next request (**one refresh**).
   The edit happens on the PC. Lift before 1 s, or slide off: nothing is sent, nothing is painted.
3. **The window runs out.** Repeat 1 and stay on a page past the answer window (60 s, or what
   `~/.agentlink/answer_window` says): `ALINK review rid <rid>: request cleared`, **one refresh**:
   the hourglass becomes the PC mark, Allow and Deny are hatched and do nothing, the text stays and
   still pages. The terminal asks. Back returns to the request screen, which closes (no request).
4. **A plan.** An agent in plan mode presenting its plan: the request screen titled "Review plan";
   tap its text: Review shows the plan as prose in the book font, 16 lines a page, 14 above Allow
   and Deny on the last. Compare with `preview/review-plan.png`.
5. **A long shell command.** A Bash call longer than the request screen's box: tap the text:
   Review shows all of it in `Code` with the run mark in the rail (a cut text is fetched with
   `cmd detail`; one that fits whole is shown as it is). Compare with `preview/review-text.png`.
6. **A finished turn's message.** End a turn away from the terminal while reading a book; tap the
   done banner: the message opens as before (MVP.md, "Hardware test: the done banner", step 3), now
   as Review: one fast refresh, the bubble in the rail, pages as before; its last page holds the
   keyboard (black, when the session takes typing) and on PC. Tap the keyboard: the keyboard opens;
   send a reply and you are back on the book. Back from Review returns to the page without the
   banner.
7. **Back from a diff.** Repeat 1, then Back from Review without answering: the Request leaf's
   content box shows the diff's first lines again (the review Review fetched is still in the link's
   one detail buffer, so Focus fetches nothing).
8. **A cut text read twice.** On a request whose text was cut (step 5), wait until its text box
   shows the whole start without the `…`, then tap it: Review opens with **one** fast refresh and
   no `ALINK review rid` fetch line (it takes the text the request screen already fetched).
9. **A slow answer.** On BLE, hold Allow and lift; if `ALINK cmd <id> ok` comes after 1.5 s the
   screen repaints once (the inverted button goes), then closes on the `ok` or the request's
   clear; it does not show the hatched "cleared" buttons. Pressing Allow with Confirm while the
   request clears sends nothing.

Without a device: `cmake -S lib/AgentUi/test -B build/aui -G Ninja && cmake --build build/aui &&
ctest --test-dir build/aui` (67 tests, 12 of them S5's: every mark, malformed bodies, CRLF, a
4096-byte diff within 700 spans with the rest counted, indentation and wrapping, page counts with
and without buttons, boxes and taps of every scene, the hashes).

### H6. Focus: the shell and the Request leaf (S6)

Daemon from `claude/exp-overhaul` (0.30), reader from `exp/overhaul`, the serial console open. Every
Focus paint it asks for logs `ALINK focus repaint: leaf request|now rid <rid> acts <n>`, then
`ALINK ui focus draw=<ms> mode=fast|half` (half once every N paints, N the "Refresh frequency"
setting, as on every agent screen; budget 35 ms at 240 MHz). An answer logs `ALINK cmd <id> sent:
kind <k> sid <sid> rid <rid>` with k: 0 allow, 1 always, 2 deny, 3 option, 5 send, 6 dismiss, 7 on
PC; then `ALINK cmd <id> ok: …` or `ALINK cmd <id> refused: <reason>`. Taps (the X4 Pro's bezel
taken into account; from `preview/focus-request-diff.png`): back `CMD:TAP 0.081 0.046`, the pill
`CMD:TAP 0.510 0.046`, the Request tab `CMD:TAP 0.257 0.116`, the Now tab `CMD:TAP 0.743 0.116`, the
content box `CMD:TAP 0.5 0.44`. With a rule: Deny `CMD:TAP 0.734 0.746`, on PC `CMD:TAP 0.266
0.956`, Review `CMD:TAP 0.734 0.956`. Without a rule: Deny `CMD:TAP 0.734 0.846`, on PC `CMD:TAP
0.266 0.956` (or `0.5 0.956` alone). Allow and Always need a finger (holds).

1. **Banner to a held Allow.** Reading a book, let an agent ask to run a short command. The banner
   comes (the book's own refresh). Tap it: Focus opens on the Request leaf with **one fast
   refresh**: the rail (back, the project, the agent's mark, the hourglass and the seconds), the
   tabs (the needs-you mark underlined, the working mark beside it), the run mark and the title, the
   command in `Code`, the folder and branch, Allow (black) and Deny, on PC. Hold Allow: at 1 s the
   button turns white with a heavy frame (**one refresh**; the X4 Pro has no motor, so this is the
   cue). Lift: `ALINK cmd <id> sent: kind 0`, `ALINK cmd <id> ok`, Focus closes with no paint of its
   own and the page comes back (the book's refresh). Count: banner, leaf, armed, page.
2. **Let go early.** The same, lift before 1 s (or slide off): no `cmd` line; the ring inverts and
   "Hold to confirm" shows under the answers (**one refresh**); the terminal still asks. Hold again to answer.
3. **Deny and on PC.** Tap Deny: `kind 2`, the request clears and Focus closes (or opens the next
   request) with no repaint of its own. On another request tap on PC: `kind 7`, the terminal shows
   the prompt and comes to the front; Focus stays (the request still waits).
4. **Always.** A request that offers a standing rule shows Always under Allow and Deny: the double
   check, the rule's exact text (e.g. `Bash(npm run build:*)`) and the folder mark. Hold it 1.5 s
   (inverts at 1.5 s, one refresh), lift: `kind 1`, `ok`; the rule is now in the settings file the
   daemon names (`.claude/settings.local.json` of the project for Claude Code); a second identical
   call no longer asks. A hold of 1 s to 1.5 s sends nothing.
5. **An edit with its diff and note.** Let an agent edit about 30 lines with a description: the
   leaf shows the edit mark and title, the spark and the agent's note, and the box the diff's first
   lines with the path and `+N -M` on the first (compare with `preview/focus-request-diff.png`). The
   first paint waits up to 0.7 s for the body: on USB **one refresh**; on BLE, if the body is
   slower, the path and counts first and **one more refresh** when the body is in (at least 3 s
   after the first, the urgent floor). The eye and the open mark at the box's foot say there is
   more. Tap the box (or Review): Review opens (H5). Back: the box shows the diff again, no fetch.
6. **A question, a form, a notice.** An AskUserQuestion with one question: its text in the book
   font, the options as 72 px rows, Send (hatched until a pick) beside on PC. Tap an option: it
   inverts (**one refresh**); hold Send 1 s: `kind 5`, `ok`, the agent gets the answer. A form of
   several questions: the "1/3" pill beside the header; a single pick moves on to the next question
   (**one refresh** each); the pill (`CMD:TAP 0.894 0.186`) moves on too, wrapping; Send stays
   hatched until every question has a pick. A notice (a failure the daemon asks you to acknowledge):
   the failed mark, its text in the box, a wide Dismiss: `kind 6`. Compare with
   `preview/focus-question.png`, `focus-form.png`, `focus-notice.png`.
7. **Two agents ask at once.** The pill shows `1/2`. Answer the first: the second opens at once,
   from the other agent (**one refresh**). A tap on the pill instead goes to the second without
   answering. A swipe up or down moves to the next or previous agent in the Deck's order.
8. **Leaves and requestOnly.** With a request open, the side keys or a sideways swipe turn to the
   Now leaf and back (**one refresh** each; the black side tabs show they turn): Now shows the
   state, its age, the last calls, the summary, the message card (tap: Review of the message), the
   keyboard (only while nothing waits) and on PC. Answer the request on the PC while on Now: the
   Request tab goes (one refresh within 3 s) and the screen stays. From the keyboard's strip
   (a request blocks typing): Focus opens with **no tabs** and closes when the request goes.
9. **Link lost.** With the leaf open, stop the daemon (or unplug USB with BLE off): within the
   link's silence timeout the rail shows the struck PC and every button is hatched (one refresh);
   taps do nothing but back. Restart the daemon: its welcome drops the reader's requests, so Focus
   opens the request the daemon sends again, or closes when none comes.
   (With the USB link object gone altogether, Focus closes, as the old screen did.)
10. **The front and side keys.** The same flows by the keys alone (Confirm, Left and Right, the
    side keys): Left and Right move the frame between the answers (**one refresh** each); in a form
    they run on into the next question's picks and turn the form to that question (the pill
    follows). Confirm on a single pick moves on to the next question, as a tap does, with the frame
    on its first pick. Holding Confirm on Allow arms it at 1 s as a finger does. On the X4 Pro the
    side keys turn the leaves; on a board without touch (env `agentlink`) with two requests waiting
    they go to the next or previous request instead (the pill cannot be tapped there), and with one
    they turn the leaves.
11. **No repaint for the other leaf.** On the Now leaf with an edit waiting, its review body
    arriving paints nothing; on the Request leaf a new last message paints nothing. Turning the leaf
    shows the current content (**one refresh**).

Without a device: `cmake -S lib/AgentUi/test -B build/aui -G Ninja && cmake --build build/aui &&
ctest --test-dir build/aui` (81 tests, 14 of them S6's: every scene and every approval, options,
question and form board laid out inside the area with buttons of at least 56 px that do not overlap
and a content box of at least 6 lines; 10 lines with a note and a rule, 15 without; the view from
the model; the review's fallback; hits; the urgent hash moving for what is urgent and for each
countdown step, not for the age).

### H7. Focus: the Now and Trail leaves (S7)

Daemon from `claude/exp-overhaul` (0.30), reader from `exp/overhaul`, the serial console open.
Every paint Focus asks for logs `ALINK focus repaint: leaf now|request|trail rid <rid> acts <n>`, then
`ALINK ui focus draw=<ms> mode=fast|half` (budget 35 ms for Now, 45 ms for Trail, at 240 MHz). A
graph asked for logs `ALINK focus graph: sid <sid> n <calls>`. A Now command logs `ALINK cmd <id>
sent: kind 9 sid <sid> rid 0` (kind 9 is every Now act), then `ALINK cmd <id> ok: …` or `ALINK cmd
<id> refused: <reason>`. `CMD:ALINK DUMP` prints the session's figures and the graph (`ALINK dump
graph sid=… n=… nodes=…`). Taps on the X4 Pro (from the pictures): the bar's buttons at y 0.946,
from the left x 0.125 (keyboard or Run again), 0.313 (on PC), 0.5 (stop), 0.688 (bell), 0.875
(snooze); two tabs: Now `CMD:TAP 0.257 0.116`, Trail `CMD:TAP 0.743 0.116`; three tabs (a request
waits): Request 0.176, Now 0.5, Trail 0.823, at y 0.116; a look again on the leaf (the state row)
`CMD:TAP 0.5 0.206`. Holds (stop, a reply, Run again) need a finger.

1. **Model, branch and context; the ribbon grows only on touch.** Open an agent at work from the
   Deck. Now shows its state glyph and age, the context bar and its figure at the right, the
   model, the mode mark (none in the default mode; the double chevron in accept-edits, the bolt in
   auto, the warning in bypass), the branch and the pull request number with a check when approved.
   The first paint waits for the graph (`ALINK focus graph`, at most 0.5 s): **one fast refresh**.
   The ribbon shows the newest calls, the running one ringed. Leave it a minute while the agent
   calls tools: **no refresh**. Tap the state row: the graph is asked for again (when the call
   count moved and 2 s passed) and the ribbon has grown (**one refresh**). Tap again at once:
   nothing new, no refresh.
2. **A held stop.** Hold stop 1 s: it inverts at 1 s (**one refresh**); lift: `kind 9`, `ok`; the
   agent's turn is interrupted in its terminal (Escape). Lift before 1 s: nothing sent, no refresh.
   Against a daemon that does not type into terminals stop is hatched and does nothing. Hold stop
   while the turn ends (or a new message card comes): the bar's buttons move or stop goes off under
   the finger, and the release sends **nothing** (no `kind 9`): a board that moved never sends the
   act now under the finger.
3. **The bell and a finish banner.** Tap the bell: `kind 9`, `ok`, the bell fills in **one refresh**:
   the repaint waits for the session's next delta carrying `ntf` (at most 0.6 s after `ok`), so
   the result and the filled bell show together. Tap it again: it empties the same way. Put another window in front of
   the agent's terminal and let the turn finish: the done banner shows over a book or the Deck
   (the pulse comes with S8). The bell is hatched once the agent no longer works.
4. **A suggested reply.** A turn that ends with a question and suggested replies (the daemon's
   `rp`): Now shows the figures, the message card, the question in the book font and one 56 px row
   per reply (compare `preview/focus-now-done-ask.png`). Hold a row 1 s (inverts), lift: `kind 9`,
   `ok`; the reply is typed into the terminal with Enter and the agent goes on (state to working:
   the bar's stop and bell come on with the next repaint).
5. **A queued message.** While the agent works, open the keyboard (the first button), type a
   message and send it: the daemon queues it. Back on Now the queued card shows its start and a
   cross (`preview/focus-now-queued.png`). Tap the cross (`CMD:TAP 0.902 0.521` with a ribbon and
   a two-line summary): `kind 9`, `ok`; the card goes in **one refresh** (held up to 0.6 s for the delta that clears `qd`), `CMD:ALINK DUMP` shows the
   session's `qd` as 0 bytes, and the daemon does not type the message when the turn ends.
6. **A job.** In a shell set up with `eval "$(agentlink shell-init bash)"` (or zsh) run a command
   of 20 s or more twice, e.g. `sleep 25; false`. On its second run open it from the Deck: no
   Trail tab, the command under the meta row, a bar of its time against the estimate from the
   first run and the seconds so far (they move only with a repaint: tap the state row). When it
   ends: the exit status with a cross (1) and its length, and Run again in the keyboard's place
   (`preview/focus-now-job-ended.png`). Hold Run again 1 s, lift: `kind 9`, `ok`; the command runs
   again in its shell and Now shows it at work (bar, stop) in **one refresh**, held up to 0.6 s for
   the job's state.
7. **The Trail of a turn with sub-agents.** Ask Claude Code for something that starts two or three
   sub-agents (e.g. "use two explore agents to find X and Y"). Turn to Trail (side key, swipe
   left, or its tab): `ALINK focus graph`, **one fast refresh** after at most 0.5 s. The header
   shows the state and the number of calls in the turn (`n`, as `agentlink status` counts it), and
   "+N earlier" past 64 calls. Each sub-agent's calls are ringed with its lane's number under them;
   the call that started it has an opening bracket and its kind's mark at the left of its number,
   its last call a closing bracket; a failed call has a small cross; the running one a dotted ring.
   The footer counts the calls by kind. Leave it: **no refresh** by itself, whatever the agent
   does (not even when it finishes). Tap the grid: the graph again if the count moved and 2 s
   passed (**one refresh**). Compare with `preview/focus-trail-full.png`.
8. **A refusal.** Stop the agent from its terminal, then quickly hold stop on the reader (before
   the next delta): the daemon refuses; a cross on stop and the reason over the bar
   (`preview/focus-now-refused.png`, **one refresh**), and 1.5 s later they go (**one refresh**).

Without a device: `cmake -S lib/AgentUi/test -B build/aui -G Ninja && cmake --build build/aui &&
ctest --test-dir build/aui` (92 tests, 10 of them S7's in `FocusNowTest.cpp`: 2 048 card
combinations that never overlap the bar and leave cards out whole in order; the bar's buttons on,
off and armed in six states, drawn and hit; each act's one command and hold; the node bits to the
mark for every kind, state and lane; 64 nodes inside the grid; the Trail tab; urgent only for what
PLAN 7.7 lists and nothing on the Trail).

### H8. Pulse, the glow and Desk mode (S8)

Daemon from `claude/exp-overhaul` (0.30), reader from `exp/overhaul`, a book open (EPUB), the serial
console open. The banner logs `ALINK banner: kind <0 none|1 request|2 done|3 error> rid <rid> sid
<sid> more <n>` each time it changes (one fast refresh each); the pips log `ALINK pips: <n> marks,
needs you rid <rid>` when they change (no refresh: the next page turn draws them). A pulse logs
`ALINK glow request|finish|tick (light on|off <n>%)`, and `ALINK glow stopped: the light was
changed (now …)` when you interrupt one. `CMD:ALINK STATUS` ends with `pips <n> glow <n> desk <n>`.
Taps (fractions of the screen): the banner `CMD:TAP 0.5 0.056`; the pips' corner `CMD:TAP 0.92
0.05`; a banner swipe `CMD:SWIPE 250 0.25 0.06 0.75 0.06`; the Legend's last page, marks row `CMD:TAP
0.5 0.121`, glow row `CMD:TAP 0.5 0.201`; the Deck's pin `CMD:TAP 0.72 0.046`.

1. **The done banner in the new look.** [MVP.md, "Hardware test: the done banner"](../MVP.md#hardware-test-the-done-banner),
   all ten steps, rewritten there for Folio: a 2 px card with the done glyph, the project and the
   turn's figures (`kind 2`), a 4 px card with the error glyph (`kind 3`), the request card (`kind
   1`). Compare `preview/pulse-done.png`, `pulse-error.png`, `pulse-request.png`.
2. **Pips change only with page turns.** Two agents at work, reading: after the next page turn two
   half-filled rings in the top right corner (`pips: 2 marks`). Leave the page for a few minutes:
   **no refresh** you did not cause, whatever the agents do. One finishes away from its terminal:
   the done banner shows (one fast refresh); swipe it (one fast refresh): at the next page turn its
   mark is gone (it is seen) and one ring is left. A failed and unseen agent shows a cross; with
   seven agents showing marks the sixth is a plus. `CMD:ALINK PIPS 0`: no marks after the next turn
   (`ALINK pips 0`); `PIPS 1` brings them back. Compare `preview/pulse-pips.png`.
3. **A request: two pulses and the banner.** Light on at a middle brightness. An agent asks for
   permission while its terminal is behind another window: after 2 s `glow request`, the light
   rises by 35 points (falls, above 60) twice for 0.15 s, 0.15 s apart, and the request card shows
   (`banner: kind 1`, **one fast refresh**). With the terminal in front (the daemon sends `hush`):
   neither, and no refresh; a filled pip after the next page turn. `CMD:ALINK GLOW 0`: the banner
   only, no `glow` line. `GLOW 2` and a turn that ends away from its terminal: one 0.3 s pulse
   (`glow finish`) with the done banner. `GLOW 1` and the bell armed on that agent (Focus, Now):
   the same pulse. The pulse also comes with the Deck or Focus in front (no banner there).
4. **The light off; a pulse you interrupt.** Light off: a request lights it at 25% twice for 0.15 s
   and puts it out (`glow request (light off <n>%)`); the frontlight's own setting is unchanged
   (open its panel: the same brightness as before). Light on, `GLOW 2`, and move the brightness
   (the frontlight panel) the moment the pulse starts: `glow stopped: the light was changed`, and
   the light stays where you put it. Light on at 50%, `GLOW 2`: switch the light off (reader
   menu) during a finish pulse, then on again: it comes back at 50%, not the pulse's 85%. Press
   power during a pulse: after the wake the light (if restored) is at its own brightness.
5. **The swiped banner's mark.** Swipe the request card sideways (`CMD:SWIPE 250 0.25 0.06 0.75
   0.06`): it goes (**one fast refresh**, `banner: kind 0`); the filled pip is drawn with that
   repaint, at the right of the row. Tap the corner (`CMD:TAP 0.92 0.05`): the request opens in
   Focus. Answer it: back on the page, at the next page turn the mark is gone.
6. **Snooze.** Snooze an agent from Now (Focus, the crescent): no pip for it after the next page
   turn, and a request or a finish from it brings no banner and no pulse. When the 30 minutes pass
   (`snz` in `CMD:ALINK DUMP`), its pip comes back with the next page turn and its next request
   pulses again.
7. **Desk mode.** On a USB host, open the Deck: an outline pin left of the legend mark. Tap it
   (`CMD:TAP 0.72 0.046`): it fills (`ALINK desk 1`, `ALINK deck desk live`, **one fast refresh**)
   and `CMD:ALINK STATUS` says `desk 1`. Leave the Deck in front with agents at work: the reader does
   not sleep; the Deck follows the agents with at most one `deck repaint` a minute for ages, states
   and figures (each one `ALINK ui deck draw=<ms> mode=fast`, a half refresh every 15th paint); a
   new request still repaints at once (within 3 s), and the hero's ribbon grows (`deck desk: graph
   again for sid <sid>` at most every 30 s while its call count moves). Unplug: the pin goes (one
   fast refresh), `deck desk off`, and the reader sleeps after its usual timeout; plugged in again
   the filled pin is back (the choice is kept in NVS across reboots). `CMD:ALINK DESK 0` or a second
   tap turns it off.
8. **Power.** `CMD:BATT CLEAR`, then an hour of reading on the cell with two agents working and
   two or three requests: `CMD:BATT LOG` shows no more `hi` time per hour than a drain log taken
   before Folio (the pulses run on the 80 MHz idle loop; a pulse is at most 0.6 s of light per
   request), and no `on` time beyond what the page turns and banners cost.

Without a device: `ctest --test-dir build/aui` (108 tests; S8's in `PulseTest.cpp`: the mark for
every state, seen and unseen and snoozed; the order and the plus; due after 2 s and not when
hushed, snoozed or dismissed; a request before a finish; every banner look inside its box and no
title text; the glow's steps against a fake light, on, off, changed by the user mid-pulse, queued,
cancelled; silent under alert 2, in quiet hours and with glow 0. `DeckTest`: the pin on a USB host
only. `LegendTest`: the settings rows on the last page.) `ctest --test-dir build/al` (144 tests;
S8's: a request's `hush`, the cosmetic floor of `RepaintGate`).

### H9. Blot and the Colophon (the fun)

Design and refresh budgets: [FUN.md](FUN.md). Pictures: `preview/colophon-*.png`,
`preview/deck-blot.png`, `preview/legend-3.png`. Watch the serial log throughout: **no step here
may add a refresh**; count the `ALINK ui` lines and the sleep path's paints.

1. **The switch.** `CMD:ALINK STATUS` ends `fun 2`. Legend, last page: a third row, Blot's mark and
   "Blot", three values (cross, Blot, Blot with the dial), the third inverted. Tap the row
   (`CMD:TAP 0.5 0.281`): `ALINK fun 0`, the cross inverted, **one fast refresh**; twice more:
   `fun 1`, `fun 2`. The rows above still work (`0.5 0.121`, `0.5 0.201`). `CMD:ALINK FUN 3`
   answers `ALINK_ERR`.
2. **Blot on the quiet Deck.** Linked, no agent sessions (close them, or link to a PC with none):
   Home > Agents shows Blot asleep in the middle, the rail and the dock as before, **one fast
   refresh**. Leave it five minutes: no `deck repaint`. `CMD:ALINK FUN 0`, leave and open the Deck
   again: the PC-with-a-check mark is back.
3. **The ledger.** `CMD:ALINK FUN 2`. With the reader linked, let an agent finish two turns in one
   hour, and in the next hour one more and one that fails. Within 2 s of each:
   `ALINK day <n>: done <d> failed <f> run <r>`. `CMD:ALINK DAY` prints `done=3 failed=1`, in
   `hours=` (24 bytes from midnight, local; low nibble finished, high nibble failed) `02` for the
   first hour and `11` for the second, and `files=`, `added=`, `removed=`, `secs=` that are the
   Deck's chips for those turns added up. Leave it
   linked ten minutes with the finished sessions sitting there: no further `ALINK day` line (a
   finish counts once).
4. **The Colophon.** From Home or the Deck (not a book), press the power button to sleep. The log:
   the sleep popup, then `ALINK ui colophon draw=<ms> done 3 failed 1 run 1 mood <m>`. The panel:
   one pass to white, then the page, **no more flashes than the default sleep screen makes** (compare
   with `FUN 0`). Check against [colophon-day](preview/colophon-day.png): spokes at the right hours
   (noon at the top, midnight at the bottom, morning on the left), the two-turn hour longer, the
   failed hour's spoke ending in a ring, a bead at the current time, Blot in the hub, the counts
   and chips under the dial, the last day of the week row filled over its rule. No large black
   area, no ghost of the screen before.
5. **Blot's mood.** Sleep with a request waiting: Blot is wide-eyed with a "!". With an agent at
   work: thinking dots. With only finished agents: smiling. With one failed and nothing waiting:
   the frown. With no PC in reach (walk away, wake, sleep again): asleep, and the page still shows
   the day.
6. **Waking.** Wake the reader: Home paints with a half refresh and no trace of the dial stays (if
   one does, that is `needsWakeRefresh` in `main.cpp`, which the fun does not touch). The link
   comes back; `CMD:ALINK DAY` still shows the day (it was stored: one NVS write per sleep, and only
   when the ledger changed).
7. **When it must not show.** Sleep from inside a book: the book's usual sleep screen (cover or
   your setting), not the Colophon. Set the sleep screen to Blank, then to Quick Resume, then to a
   transparent mode, and sleep from Home each time: each keeps its own screen. `CMD:ALINK FUN 1`
   and sleep from Home: the usual sleep screen. On a morning before any turn finished and with no
   agents running: the usual sleep screen.
8. **A new day and the run.** The next day, after one finished turn, sleep from Home: yesterday's
   spokes are gone, the week row has two filled days at the right and "2" beside them.
   `CMD:ALINK DAY` shows `days=00000003 run=2`.
9. **Power.** `CMD:BATT CLEAR`, an hour linked on the cell with agents working, then
   `CMD:BATT LOG`: no more `hi` or `on` time per hour than the same hour with `FUN 0` (the ledger
   scan runs on passes the loop makes anyway; nothing here holds the CPU or the panel).
10. **Everything else.** A book opens, turns pages, sleeps to its cover and wakes; the banner, the
    pips, the keyboard, `agentlink ota` and `agentlink power` behave as in H1 to H8.

Without a device: `ctest --test-dir build/aui` (127 tests; the fun's 18 in `ColophonTest.cpp`:
Blot's mood for every mix of states; a finish counted once, in its local hour, across midnight
and time zones; figures that arrive late; a session that sits finished through forty other
finishes; the day rolling over; the run through a day off, a late-seen finish and more than 32
days; a clock that goes back; when the page is due; every scene inside its zones with nothing
filled larger than a spoke's cap; Blot on the quiet Deck only with the fun on. `LegendTest`: three
settings rows.)

### H10. The audit fixes

The fixes for [AUDIT.md](AUDIT.md)'s P0s and the panel-life P1s; each finding there names its
commit. Watch `ALINK ui <screen> draw=<ms> mode=fast|half` throughout and count the lines.

1. **A hold does not carry over (P0-1).** Two requests waiting. Hold Allow on the first, answer it
   on the PC during the hold, let go: the log shows `focus: hold dropped`, no `cmd … approve` for
   the second request, and the second request on screen with nothing sent. The same with Always.
2. **Review's buttons (P0-2).** Review a two-page diff. Turn to the last page and tap the left
   button's place (`0.266 0.9`) within half a second: nothing is sent. Deny is on the left, Allow
   (hold) on the right where the page-turn tap lands; a tap on Allow sends nothing. In Focus too,
   Deny `0.266 0.746` is left of Allow.
3. **Taps act on the shown layout (P0-3).** In Focus with a request, answer it on the PC and tap at
   once where Deny was: nothing is sent, the screen repaints to what is now there; a tap after the
   paint acts as drawn. The same while a second request takes the screen.
4. **The standing rule (P0-4).** A request whose rule is long (a Bash command of 80 characters):
   the Always row shows it whole on two lines, with an hourglass (session) or a folder (project),
   and a warning when it is wide (`*`, `**`). A rule longer than two lines: the row is hatched with
   a small PC, and nothing happens on a hold. Pictures: `focus-rule-wide`, `focus-rule-locked`.
5. **Desk mode (P1-2).** Desk on, on USB, agents working: `deck repaint` at most every 5 minutes
   unless something urgent comes (a request still paints within 3 s). One hour: at most 12 cosmetic
   repaints, plus one half refresh every few fast ones.
6. **The banner's strip (P1-3).** In a book, a request: the banner paints **only its strip**
   (`mode=fast`, no grey pass, no page re-render in the log); a second agent finishing within 3 s
   adds no paint; the count changing paints nothing. Dismiss: one strip paint. The text under the
   strip is intact after it goes. On a page with images, or held over 10 minutes: a full render as
   before.
7. **A flapping link (P1-4).** Pull USB with no BLE for 5 s and put it back: no lost state is
   drawn. Leave it out 15 s: the Deck shows a hatched band at the rail's foot (not a hatched screen),
   Focus and Review hatch their buttons. Flap it every 3 s for a minute: at most two lost paints.
   When it comes back, the next paint is a half refresh.
8. **One refresh per answer (P1-5).** Answer a request from Focus with others waiting: the next
   request shows in **one** paint (not a grey one and then the next). From Review: one paint, and
   Review closes. On BLE the same, the fold waiting up to 0.8 s.
9. **The shared cadence (P1-6).** Keyboard and Pair: every few fast paints a half refresh, as on
   the Deck (`mode=half` in the log). Leave a Folio screen on for over 10 minutes untouched, then
   tap: the next paint is a half refresh.
10. **The empty dock (P1-1).** With the daemon just restarted (no status line yet): the dock shows
    two empty tracks and a plug; a tap on it does nothing. After the first status line: bars, and
    a tap opens Gauges. Picture: `deck-nousage`.
11. **Hold marks and refusals (P1-8, P1-9).** Allow, Send, Stop, Always and grant options carry a
    ring in their corner (one arc: 1 s, two: 1.5 s); Deny, On PC and the eye none. Tap Allow
    once: its ring shows inverted and "Hold to confirm" shows under the answers (in Review, in
    place of the page dots); one paint. On the Now leaf only the ring inverts. With a request
    open, the hourglass steps down by itself: each minute, then every 15 s in the last one. Force a refusal (hold Allow while
    the request clears on the PC): the button keeps its check, with a dashed frame and a warning;
    the reason shows as a mark (hourglass: the request is gone) or in readable type.
12. **Smaller ones.** Review: removed lines are no longer struck (P1-17). Focus: the Now tab keeps
    its place whether a request waits or not (P1-13); a swipe up on a request's text opens Review,
    from the rail or tabs it changes the agent (P1-12); a cut request text ends in a dotted rule
    and the count of hidden lines (P1-14). Deck: the hero's options are words parted by dots, no
    frames (P1-21).
13. **A book opens with one render.** End an agent's turn away from its terminal (a done banner
    waits), leave Home idle over 10 minutes, then open a book: the log shows `ALINK banner: kind 2
    … , with the page` before **one** `Page render` line, and the banner and pips are on that
    page. Again with no banner (pips only), right after the Deck, and on a wake from sleep into a
    book: one `Page render` each. A banner that comes after the page is up still paints once
    (on this panel a whole-page one-pass refresh, as no strip-only refresh exists for it yet).

Without a device: `ctest --test-dir build/aui` and `build/al` (the guard, the rule fit, the desk
hash, the link debounce, the shared cadence, the dock, the hold marks, the refusals and the open
gate (`Pulse.ABookOpensWithOneRender`) each have a test).

### H11. Home

Folio's Home ([HOME.md](HOME.md)): the agents' card above the book's, a dock of marks below. Watch
`ALINK ui home draw=<ms> mode=fast|half` (one line per paint) and `ALINK home repaint: urgent …`
(one per paint Home asked for itself). Taps below are for the open card unless said.

1. **It is Home.** Boot, or back out of any screen: Home shows the rail (link mark, the PC's name,
   battery, no back mark), the agents' card, the book with its cover, title, author and progress,
   and four or five marks at the foot. `CMD:ALINK STATUS` ends `fun 2 home 1`. One fast refresh on
   entry; after a wake, one half.
2. **The reader is still one tap.** Tap the book `0.5 0.714` (folded card: `0.5 0.424`): the book
   opens at its page, as from the classic Home. Side key down does the same. Back in Home, the
   progress figure matches.
3. **The dock.** With four marks: library `0.129 0.946`, files `0.375 0.946`, transfer
   `0.621 0.946`, settings `0.867 0.946`. With five (plugins on, or a catalog server set):
   `0.104`, `0.3`, `0.496`, `0.692`, `0.89`. Each opens its screen; back returns to Home.
4. **The agents' card.** Head `0.5 0.169` opens the Deck (side key up and a swipe up from the foot
   too). With an agent shown and the link live, the hero `0.5 0.381` opens Focus on that agent; back
   returns to Home. The tallies match the Deck's agents by state; the two small bars match the
   Deck's dock.
5. **Idle costs nothing.** Leave Home up for 10 minutes with agents working and nothing waiting:
   **no** `ALINK ui home` line. Agents finishing, failing, starting: none. The reader sleeps on its
   usual timeout.
6. **A request.** Start one: within 3 s one fast paint; the frame is heavy, Blot shows "!", the hero
   holds the request. Answer it on the PC: one more paint. Three requests inside 3 s: one paint,
   then at most one per 3 s. Count: never more than 20 paints in a minute.
7. **The fold.** End every agent: one paint, the card folds to its head, Blot sleeps, up to three
   books read before show under the book; a row `0.5 0.636` opens that book. Start an agent: one
   paint, the card opens.
8. **No PC, no radio.** Forget the PC (or a fresh reader): the folded card shows a PC and a plug; a
   tap opens the Deck, which leads to pairing. Bluetooth off with no cable: the Bluetooth-off mark.
   Neither repaints on its own.
9. **Link lost.** With agents shown, pull the cable with no BLE: nothing for 10 s, then one paint,
   a hatched band at the rail's foot, the agents still as they were; the hero now opens the Deck.
   Flap it every 3 s for a minute: at most two lost paints. Put it back: no paint of its own; the
   next one is a half. With the card folded, losing the link paints nothing.
10. **No book, no cover.** A card with no book opened yet: an open-book mark, and a tap opens the
    library. A book with no cover: a drawn blank with the title. A new book's cover: one "Loading"
    popup the first time, none after.
11. **Wake.** Sleep and wake on Home with agents live: one half refresh, then at most one fast when
    the link's state arrives. No ghost of the sleep screen. From Home (not a book) the sleep screen
    is still the Colophon.
12. **Panel.** No area of Home is solid black wider than a frame line. After an hour on Home with
    requests coming and going: no ghosting; half refreshes arrive every few fast ones.
13. **Back to classic.** `CMD:ALINK HOME 0`: the classic Home shows at once, with its Agents line.
    `HOME 1`: Folio's again. The same from the Legend's last page, fourth row `0.5 0.361`; the
    three rows above still answer at `0.121`, `0.201`, `0.281`. The choice survives a reboot.
14. **Keys** (a board with front keys, if one is at hand): left and right move an outline along the
    dock, one paint each; confirm opens the mark; with none chosen, confirm opens the waiting
    request, else the book.

Without a device: `ctest --test-dir build/aui -R Home` (geometry, tap sizes, the fold, the link
states, the hits, the urgent set and the gate each have a test).

### H12. User-test fixes

The blind user test's findings, with the bench's two fixes (hold hint, countdown) merged from
`usertest-fixes`. Needs a 0.31 daemon (core `3d7a4d4`) for steps 4 and 5; an older one works
without the error text. Watch `ALINK focus repaint` and `ALINK ui` lines.

1. **Hold, at once** (the bench's fix, merged from `usertest-fixes`; H10 step on the hold has it
   too). Tap Allow and let go at once: nothing is sent; on the **first** release the hold mark
   inverts, and on a request "Hold to confirm" shows in the context row (Review: in the page dots'
   row). On the Now leaf only the mark inverts: nothing moves. One paint. A refusal's row wins.
2. **Countdown.** Leave a request open in Focus, and in Review, with 3 min left: the timer reads
   `3m`, `2m`, `1m`, then `45s`, `30s`, `15s`, one paint per step and none between (at most one a
   minute, then one per 15 s); never during a hold. The figure is the step's, so it is never ahead
   of the time left. The hourglass now means time left only: turn durations show a clock.
3. **Open on PC.** On a request tap the monitor: within a moment the PC with a check and "Answer on
   PC" fill the screen for 2 s (a tap skips it), then the next request or back where you came from.
   The Deck's spine and hero, and the agent's Now leaf, mark the agent as waiting on the PC
   (monitor, "Answer on PC").
4. **Expired.** Let a request run out on the reader: the card keeps "!", the Now leaf shows the PC
   card with a struck hourglass, and the rail shows the struck hourglass where the time was. The
   Deck's spine shows the same marks.
5. **A failed turn.** Make a turn fail (an API error, or `/exit` mid-tool with Copilot): the banner
   in a book shows the error's start where the figures were (no flask), a tap opens Focus on the
   agent: the cross and the error's text in a card under the meta line. Idle afterwards still shows
   the failed mark; the next prompt clears it. Review of that agent with no message shows the error.
6. **The form.** AskUserQuestion with three questions: a pick shows checked for about 0.7 s, then
   the next question. Swipe right or Back: the question before, picks kept. After the last, a
   summary (each header and its pick) with Send. Leave with Back on the first question and reopen
   from the banner: the picks and the page are still there. Side tabs never cover an option row.
7. **The book's band.** With marks on (Legend), a book's text starts below a 52 px band; the pips
   and the banner sit in it and never cover a line. A page turn with the banner up draws both in one
   pass. Swipe up on a done or failed banner: it goes (a request's banner does not).
8. **Words under marks.** The Now bar reads Type, On PC, Stop, Notify, Snooze under its marks. Tap
   the bell: a heavier frame, the filled bell, "Notify on". Tap the moon: a heavier frame and
   "Snoozed". Each one paint.
9. **Trail.** Tap a call: a ring round it, and the footer shows its kind, how it went (working,
   done, failed), its sub-agent and a monitor (its detail is on the PC). Tap it again: the counts.
10. **The Legend.** A grid mark on Folio's Home rail (`0.835 0.046`) opens it. It now also explains
    expired, the hold, the dock's `5h` and `wk` bars and the pace tick. The settings have a page of
    their own: rows at `0.5 0.121`, `0.201`, `0.281`, `0.361`. Classic Home's Agents line has a mark.
11. **Deck hero.** A request or a new agent: the hero's first content after it showed empty
    repaints once (within 3 s), not at the next unrelated paint.

Without a device: `ctest --test-dir build/aui -R "UserTest|Countdown|HoldHint|Format"`.

### H13. Nothing moved

R1 of the second pass ([REFINE.md](REFINE.md) §8) adds Kit II (`lib/AgentUi/include/AgentUi/Parts.h`),
the `agentui::v2` tokens and the font names `Read` and `Fine`, and links none of it into a screen:
the build is the same size as before it (5 591 898 B of flash, 118 044 B of static RAM). It builds
and passes its host tests; on the panel nothing should differ.

1. Flash the build. Note the two size lines of `pio run -e agentlink-x4pro`: they should read
   `RAM: ... used 118044 bytes` and `Flash: ... used 5591898 bytes`.
2. Open Home, the Deck, Focus on a request, Review and a book with a banner. Each looks as in the
   pictures of commit `ad8123fe` (`git show ad8123fe:docs/agentlink/overhaul/preview/home-request.png`,
   `deck-request.png`, `focus-request-diff.png`, `review-diff-1.png`, `pulse-request.png`), and paints
   as many times as before: one paint for each open, the same `ALINK ... repaint` lines.
3. Nothing new in the log, no new timer: a reader left on Home with the PC idle makes no paint.

Without a device: `ctest --test-dir build/aui -R "Calm|Parts"` (19 tests). The pictures of every
scene other than `kit2` are unchanged byte for byte; `python3 lib/AgentUi/tools/explore.py pairs
home-request` draws one beside its `ad8123fe` picture.

### H14. One hand

R2 of the second pass ([REFINE.md](REFINE.md) §8) redraws every glyph from Lucide, the source of the
reader's own menu icons, in a line measured in pixels (2 px up to 36 px, 4 px from 44 px), makes the
five states one ink family and replaces Blot with Blot II (FUN.md §2). No layout moves. It builds
and passes its host tests. Flash 5 593 326 B, static RAM 118 052 B.

1. Open the reader's own Settings, then Folio's Home (`CMD:ALINK HOME 1`). The gear and the folder
   of Home's dock and the Bluetooth mark of its head (on BLE) are the same drawings as the reader's
   own: thin, round ends.
2. Walk Home, the Deck, Focus on a request and the Legend. Every line glyph is thin and round; none
   is cut at its edge. The five states are a ring (idle), a ring with its right half filled
   (working), a ring with a check (done), a solid disc with a white bang (needs you) and a solid
   disc with a white cross (failed). The first-pass screens keep their sizes and places.
3. With a request waiting, Home shows Blot wide-eyed with the solid "needs you" disc at his upper
   left. No bang, dots, cross, plus or "zZ" of his own anywhere (Home, the quiet Deck, the
   Colophon).
4. With nothing waiting and nothing failed, put the reader to sleep from Home and wake it with the
   power button: Home's first paint shows him with one eye open and a yawn. The next paint that
   comes for another reason (an agent starts, a tap) shows his mood. Count the `ALINK ui home`
   lines: one for the wake, none added for him. With a request waiting at the wake he is wide-eyed
   at once.
5. Answer a request on the reader (allow, deny or an option), then go back to Home: he is happy on
   that paint even while an agent works, and his usual face on the next. On the quiet Deck the
   same thanks shows once instead.
6. `CMD:ALINK AGE 1`, then leave Home and open it again: a droplet without feet. `CMD:ALINK AGE 7`,
   the same: Blot. `CMD:ALINK AGE 30`: Blot with a curl at his tip and a drop beside it. Each
   answers `ALINK_OK` and logs `ALINK blot: day <n>, stage <s>`; the value survives a sleep. On the
   first day roll after a day with a finished turn the log says `ALINK blot: day <n+1>`, once.

Without a device: `ctest --test-dir build/aui -R "Pet|Kinds"` (15 tests).
`python3 lib/AgentUi/tools/explore.py pairs home-request deck-request focus-request-command
colophon-day` draws the first pass beside R2.

### H15. Home at a glance

R3 of the second pass ([REFINE.md](REFINE.md) §8) rebuilds Folio's Home ([HOME.md](HOME.md)) as a
glance: zones of fixed size, Blot with his state mark, the lead agent's name and one line, the
others as pips, the book, three titles and an unframed dock. No tallies, usage, countdown, frames or
fold. It builds and passes its host tests. Flash 5 599 286 B, static RAM 118 052 B. Watch `ALINK ui home draw=<ms> mode=fast|half` (one line
a paint) and `ALINK home repaint: urgent <hash> link <n> lead <sid> state <n> request <rid> pips <n>`
(one a paint Home asked for itself; `link` 0 off, 1 never paired, 2 not there, 3 live, 4 lost;
`state` 0 idle, 1 working, 2 done, 3 needs you, 4 failed). Tap points are fractions of the panel.

1. **A request waits.** Home shows Blot with the solid disc at his upper left, one name, the run
   glyph and the request's title on one or two lines, a pip for each other agent, the book (cover,
   title, author, a gauge with no figure), three titles and four or five dock glyphs. No frame
   anywhere but the cover's outline. Count the marks: at most 28 (the host count for this scene is
   23).
2. **Taps.** Tap Blot `0.148 0.161`: the Deck, 1 fast refresh (`ALINK ui deck`). Back. Tap the pips
   `0.365 0.261`: the Deck. Back. Tap the name `0.448 0.126`: Focus on that request. Back: the
   Deck, not Home. Back: Home.
3. **Answer it** in Focus: the Deck, with the thanks. Back: Home repaints once within 3 s (one
   `home repaint` line with `request 0` or the next request's id).
4. **No agent.** End every agent: one paint; Blot sleeps, the name, the line and the pips are empty,
   and the rule under the agents, the book, the titles and the dock have not moved by a pixel
   (compare against a photo of step 1). Tap where the name was: the Deck.
5. **The link.** With an agent shown, pull the cable (USB) or switch the PC's Bluetooth off: after
   the shared 10 s debounce, 1 fast refresh, a hatched band 8 px high under the head and the link
   glyph struck (Bluetooth struck, or the struck monitor on USB); the content stays, and the name
   opens the Deck. Link back: 1 fast refresh, the band gone. With no agent shown the same paints
   show the empty state instead: "Waiting for the PC" with the struck monitor when a PC is known
   (`CMD:ALINK UNPAIR` and a reboot for "Pair with a PC" with the Bluetooth glyph), "Bluetooth is
   off" with the radio's tile off and no cable.
6. **Idle costs nothing.** Leave Home open for 10 min with agents working and no state changing:
   **no** `ALINK ui home` line, whatever calls they make. Each state change (an agent finishing, a
   request) is one paint, at most one per 3 s.
7. **Keys** (a board with front keys): left and right move a 4 px underline along the dock, one
   paint each; Confirm opens the glyph; with none chosen, Confirm opens the waiting request, else
   the book.

Without a device: `ctest --test-dir build/aui -R "Home|Calm"` (17 Home tests and the calm rules
over every `home-*` scene).

### H16. The Deck, the desk, the gauges

R4 of the second pass ([REFINE.md](REFINE.md) §6.2 to §6.4) rebuilds the Deck as a list: the lead
(the agent that most needs a look: its 48 px state, its name, the kind glyph and title, up to two
Fine lines of the command) in a box of 168 px for any number of agents, then rows of 72 px (a 32 px
state, the name, one Fine line), the page dots only with more pages, and an unframed dock (the usage
cell with two gauges and no figures, the Legend, on a USB host the pin). Desk mode is the same
screen with one-line rows of 56 px. Gauges is the one place for figures. It builds and passes its
host tests. Flash 5 591 922 B, static RAM 118 052 B. The reader's own build holds eight agents
(`AGENTLINK_MAX_SESSIONS`), so its Deck has at most two pages: the lead and six rows, then one row.
Watch `ALINK ui deck draw=<ms> mode=fast|half` and `ALINK ui gauges draw=<ms> ...` (one line a
paint) and `ALINK deck repaint: urgent <hash> desk <hash> link <n> sessions <n> waiting <n> lead
<sid> page <n>` (one a paint the Deck asked for itself; `link` 0 never paired, 1 live, 2 lost,
3 Bluetooth off, 4 not there). Tap points are fractions of the panel.

1. **Five agents.** Open the Deck: the lead and four rows, each a state glyph, a name and one line
   (what it asks, what it is doing, how it ended, the error's start; an idle row has no line). No
   age, figure, call chip, frame or countdown anywhere; one rule, under the lead.
2. **Eight agents.** Start agents until there are eight: the lead keeps its height (compare against
   a photo of step 1: the rule has not moved), rows fill down to the foot, and the page dots appear
   with the eighth. A side key or a swipe up: the second page, its row at the lead's top, the side
   tabs black while there are two pages.
3. **Gauges.** Tap the usage cell `0.223 0.951`: Gauges, 1 fast refresh. Each window: the label, one
   gauge with its pace tick and figure, the time to the reset under it (the warning glyph and the
   time left when it will run out); a rule; one row an agent with its context gauge and figure. With
   the PC's usage forced to 100% the figure "100%" fits inside the column. A tap anywhere but back
   does nothing; back `0.115 0.046`: the Deck.
4. **The link.** Pull the cable (USB) or switch the PC's Bluetooth off: after the shared 10 s
   debounce, 1 fast refresh, the 8 px band under the head and the link glyph struck; the rows stay,
   nothing is hatched, the dock's tracks are empty and the usage cell opens nothing. Link back, open
   Gauges, pull it again: 1 fast refresh, the band over the last values (figures and times stay,
   nothing hatched); link back: 1 fast refresh with the values of now.
5. **The desk.** On a USB host tap the pin `0.877 0.951`: it is underlined and the rows become one
   line with the name larger, 1 fast refresh, and `ALINK deck desk live`. Leave it an hour with idle
   agents: **no** `ALINK ui deck` line (0 paints). Change a state (start a turn): 1 paint within 3 s.
   Tap the pin again: the rows have their lines back, `ALINK deck desk off`, and the next paint is a
   clean one.

Without a device: `ctest --test-dir build/aui -R "Deck|Dock|Gauges|Calm"` (the Deck's zones, two
pages for twelve agents, the lead's box in every scene, deskHash against an hour of the clock, the
dock's trust rule, Gauges' figures and the calm rules over every `deck-*` and `gauges*` scene).

### H17. A request, calmly

R5 of the second pass ([REFINE.md](REFINE.md) §6.5) rebuilds Focus's shell and Request page: one
head (back, the agent's name, the countdown as a tag while a request waits, a dot a page, the
battery) and no tabs; the request in fixed zones (the title row, the note, the text in the open with
no frame, the notice line, the bar); a bar of three cells (Deny or Dismiss at the left, More in the
middle, Allow or Send at the right, equal frames and 48 px glyphs, no black at rest); everything
else on a sheet that More opens over the bar (Always allow with its rule whole, Answer on the PC,
Read it all). It builds and passes its host tests. Flash 5 594 854 B, static RAM 118 052 B. Watch
`ALINK focus repaint: leaf request rid <n> acts <n>` (one line a paint) and `ALINK ui focus
draw=<ms> mode=fast|half`. Tap points are fractions of the panel: Deny `0.223 0.951`, More
`0.5 0.951`, Allow `0.777 0.951`.

1. **A short command.** Ask for a shell command of five short lines: all of it on the page, in Fine,
   no box round it and no dog-ear at the content's bottom right.
2. **Allow is held.** Tap Allow and let go: nothing is sent, the notice line says "Hold to confirm",
   1 paint. Hold it 1 s: the cell goes black with a white check (the armed paint), then the result:
   2 fast refreshes in all, and the daemon's log has the approval.
3. **Deny is a tap.** On the next request tap Deny: sent at once (`cmd <n> sent: kind 2`).
4. **The sheet.** Tap More: the sheet over the bar in 1 fast refresh. A tap on one of its rows
   within 0.5 s does nothing (no `cmd` line). A tap above it `0.5 0.3`: it closes, nothing sent.
   Back and a swipe down close it the same way.
5. **Always allow.** More, then hold Always allow 1.5 s: the rule shown on its two Fine lines was
   whole (compare with the daemon's), with its scope mark (folder: this project; hourglass: this
   session) and, for a wide rule, the warning; the grant is in the daemon's log.
6. **A rule too long.** Ask for a request whose rule does not fit two lines: the notice line says
   "Too long: answer on the PC"; on the sheet the row says it too, has no hold mark, and a hold on
   it does nothing.
7. **Answered elsewhere.** With the sheet open, answer the request on the PC: the sheet closes with
   the request (the next one, or back), and nothing is sent from the reader.
8. **A long diff.** A diff longer than the page: its first 21 lines and the dog-ear at the bottom
   right; a tap on the text opens Review.
9. **The pages.** The side keys and sideways swipes turn Request, Now and Details (the Trail), and
   the filled dot follows; a tap on the dots turns to the next page. In a form a sideways swipe
   moves between its questions instead. With the sheet open the side keys move a 4 px frame over
   its rows and Confirm acts on the framed one.

Without a device: `ctest --test-dir build/aui -R 'Focus|Calm'` (the zones of §6.5 in every scene,
equal Deny and Allow cells, no hit box for an absent act, the sheet's 500 ms guard and its closing on
a change of request or rule, the locked rule row, the calm rules over every request scene and the
two sheet scenes).

### H18. Now and Details

R6 of the second pass ([REFINE.md](REFINE.md) §6.6, §6.7) rebuilds Focus's Now page and its Details
page (the Trail). Now has the same zones in every state: the head, the state block (the 48 px state
glyph, what the agent does on one or two lines, its age as a tag), one content block (the last
message as plain text, the question with its replies, a failed turn's error, a job's time and exit
status; a queued message on its last row), the notice line and a bar of Type, More and Stop. More's
sheet holds Open on the PC, Notify when done, Snooze 30 min and, after a job, Run again. Details
holds the model and mode, the branch and pull request, the context and the turn's figures, then the
map and a foot line that names the call tapped. It builds and passes its host tests. Flash 5 589 170 B,
static RAM 118 052 B. Watch `ALINK focus repaint: leaf now rid 0 acts <n>` (one line a paint) and
`ALINK cmd <n> sent: kind <n>`. Tap points are fractions of the panel: Type `0.223 0.951`, More `0.5 0.951`, Stop
`0.777 0.951`.

1. **A working agent.** Open an agent at work: the half-filled ring, what it does on one or two
   lines and its age at the right; the last message as plain text with no box (a dog-ear at the
   bottom right when it goes on; a tap opens it in Review); Type, More and Stop in the bar, each with
   its word.
2. **Stop is held.** Tap Stop and let go: nothing is sent, its hold mark inverts. Hold it 1 s: the
   turn stops (the daemon's log has the cancel), Stop is gone from the bar and nothing else on the
   page moved.
3. **The sheet.** Tap More: three rows with whole words (Open on the PC, Notify when done, Snooze 30
   min) in 1 fast refresh. Tap Notify: the row is framed heavy with a check at its right, 1 paint,
   and the sheet stays open. Tap it again: off. Snooze the same; a second tap ends the snooze.
4. **A question.** A finished turn that asks something: the question as text and its reply rows
   over the bar. Tap one: nothing is sent. Hold one 1 s: it is typed into the agent's terminal.
5. **A failed turn.** A turn that ended in an error: the solid disc with the cross in the state
   block and the error's text in the content block.
6. **Details.** Turn to the second page: the model, the branch, the context and the turn's figures
   are here and nowhere else in Focus; the map under the rule. Tap a call: the foot line names it
   (its kind, how it went); tap it again: the foot line is empty.

Without a device: `ctest --test-dir build/aui -R 'Focus|Calm'` (the Now zones equal in every
`focus-now-*` scene, no word in a cell cut, Stop's hold, a sheet toggle that changes one row, the
map's 64 cells, Details' tag lines, and the calm rules over every `focus-now-*` and `focus-trail-*`
scene).

### H19. Reading, the Legend, the sleep page

R7 of the second pass ([REFINE.md](REFINE.md) §6.8, §6.10, §6.11) rebuilds Review, the Legend and
the Colophon. Review has the head of Kit II in one font (back, the agent's name, the countdown tag
while a request waits, the battery), a 32 px path line (the kind glyph, the path in Fine, the diff
counts at the right), the lines (code in Fine on a 24 px pitch, 27 a page; prose in Read on 40 px,
16 a page) and a 32 px foot line with the page dots or a notice. On a last page that answers, the
bar of Focus's Request page takes the bottom: Deny in the left cell, Allow (hold 1 s) in the right,
no More; the foot line then sits on the notice line above the bar and the page holds 23 code lines
(14 of prose). The Legend is one column of twenty rows a page: a 24 px glyph and a phrase in Label,
a caption in Fine where a group starts (states, kinds of call, actions, marks, drawn things), five
pages, the settings on the last. The Colophon keeps its dial; Blot sleeps in its hub with "day N"
under him, the counts in Read, the figures in Fine, the week as seven pips. It builds and passes its
host tests. Flash 5 580 366 B, static RAM 118 052 B. Watch `ALINK review rid <n>: <kind>, <n> bytes,
<n> lines, <n> pages`, `ALINK cmd <n> sent: <act> rid <n>`, `ALINK review rid <n>: request
cleared` and `ALINK ui colophon draw=<ms> ...`. Tap points are fractions of the panel: Deny `0.223
0.951`, Allow `0.777 0.951` (the Request page's).

1. **Paging a diff.** Open a diff of several pages: the head does not change as you page, 1 fast
   refresh a page, and the dots stay at the foot of the page on every page but the last, where they
   sit just above the bar.
2. **The last page.** Turn to the last page and tap where Deny is within 0.5 s of the turn: nothing
   is sent. After that, Deny is in the left cell and Allow in the right, the same places as on the
   request; Allow takes a hold of 1 s.
3. **Answered on the PC.** Answer the request on the PC while Review is open: the cells go and the
   foot line shows the monitor with a check and "Answered on the PC" (the log has `request cleared`).
4. **The Legend.** One column, twenty rows a page, each glyph the one the screens draw, a tap on the
   dots turns the page; the rows take no tap. On the last page each setting moves to its next value
   with 1 paint, the 4 px underline under the chosen one.
5. **The sleep page.** Let the reader sleep outside a book with the fun at 2 on a day with a
   finished turn: the Colophon shows Blot asleep, "day N" under him and the week's seven pips; no
   more flashes than the default sleep screen.

Without a device: `ctest --test-dir build/aui -R 'Review|Legend|Colophon|Ledger|Calm'` (the head
equal on every page, the line counts, Deny and Allow in the Request page's boxes, the 500 ms guard
after the turn, a message's Type and On PC, every Legend line on the 32 px pitch with its phrase
whole, every §4.4 glyph a screen draws named in the Legend, Blot and "day N" in the dial, seven
pips, three sizes, and the calm rules over every `review-*`, `legend-*` and `colophon-*` scene).

### H20. A running head

R8 of the second pass ([REFINE.md](REFINE.md) §6.9) turns Pulse into a running head, as a printed
book has one: 32 px across the column over the text where the banner was a framed card of 48 px in
a band of 52. A request, a finished or a failed turn shows its state glyph (24 px: the solid disc, the
ring with the check, the disc with the cross), the agent's name in Fine bold, the request's title or
the turn's summary in Fine cut to the room, the other agents as 16 px pips at the right (four, then
"+n") and a 2 px hairline under it. With nothing waiting, finished or failed, the pips stand alone at
the right with no rule. The black tab, the kind glyph, the "+2" pill, the chevron, the turn's figures
and the error's text are gone. The band kept above the text is 32 px (marks on), the strip a head-only
paint shows 48 px from the panel's top. It builds and passes its host tests. Flash 5 575 526 B, static
RAM 118 028 B. Watch `ALINK head: kind <n> rid <n> sid <n>`, `ALINK pips: <n> marks, needs you rid
<n>` and `ALINK banner strip: <ms> ms, fast, no grey pass`.

1. **Reading with the marks on.** A strip of 32 px above the text, the pips at its right while agents
   live, nothing else. A page of this book holds as many lines as without Folio, or one fewer.
2. **A request arrives.** The solid disc, the name and the title on that line, a hairline under it,
   1 strip refresh (one `banner strip` line); the text under it did not move. Other agents' pips stay
   at its right; another request waiting shows as its agent's pip, with no refresh of its own.
3. **Tap it.** Anywhere on the head, from the panel's top edge down to the hairline: Focus on that
   agent. Back: the book, with the head gone or showing the next request. A tap just under the
   hairline is the page's. A sideways or upward swipe on a request's head leaves it where it is.
4. **A finished turn.** The ring with the check and the turn's summary; swipe up on the head (or
   sideways): gone, 1 strip refresh, and the agent is acked on the other screens. A tap instead opens
   Focus's Now page with the last message.
5. **The marks off** (the Legend's setting). No strip is kept: the text starts at the top. A request
   draws the head over the page's top line, white down to the strip's foot, and takes it away again
   when answered (2 strip refreshes, at least 3 s apart).

Without a device: `ctest --test-dir build/aui -R 'Pulse|Glow|Calm'` (the first line under the head
at the smallest margin, a page turn drawing the page and the head in one pass, two strip paints for
a request, the touch rules, the head's looks, and the calm rules over every `pulse-*` scene).

### H21. The walk

R9 of the second pass ([REFINE.md](REFINE.md)) ends it: every Folio screen is on Kit II, and the older
screens take its head, its line and radius and its glyph sizes (the keyboard, the quick-reply tiles,
pairing, the update screen). Nothing of the first pass is left: no first Kit, no Title or Tiny, no 20,
28, 36, 44 or 52 px glyph, no sixth state glyph. It builds and passes its host tests. Flash 5 563 142 B,
static RAM 118 028 B. Twenty minutes, in this order; count the refreshes from the `ALINK ui <screen>
draw=<ms> mode=fast|half` lines (one a paint) and the `ALINK banner strip` lines.

1. **Wake on Home** with the power button. Blot wakes (his waking face; no paint of its own: the wake's
   paint shows it). 1 `ui home` line.
2. **A request arrives while reading.** The running head: the solid disc, the name, the title, a
   hairline; 1 `banner strip` line, the text unmoved.
3. **Open it, read it, More, close, hold Allow, back to the book.** A tap on the head: 1 `ui focus`.
   The Request page shows the content with a dog-ear when it goes on. More: the sheet, 1 fast; close
   it: 1 fast. No press counts for 500 ms after the sheet's paint. Hold Allow (the right cell) 1 s: it
   turns black for the hold, 1 paint when it ends, then the result. Back: the book, 1 `banner strip`
   line as the head goes.
4. **The Deck with five agents.** One lead, four rows, the dock: 1 `ui deck`. **Gauges** from the dock's
   usage cell: 1 `ui gauges`; back.
5. **Desk mode** on USB, the Deck pinned, 10 quiet minutes: 0 `ui deck` lines (`deck desk` once on
   entry), and no paint for the clock.
6. **Now, Stop, a reply by keyboard.** Focus's Now page: 1 `ui focus`. Hold Stop 1 s while the agent
   works. Type: the keyboard (1 `ui keys`): its head is the back chevron, the keyboard glyph and the
   repository in Label, the battery at the right; the keys in a 2 px line with the 6 px radius; Send
   is a framed key with the 32 px send glyph, not black. The tiles key shows 32 px tiles. Send a reply.
7. **Details** (the third page dot): the four tag lines and the map, 1 `ui focus`.
8. **A diff in Review to its last page.** Turn pages with the side keys (1 `ui review` each); the last
   page's bar is Deny left and Allow right, no press for 500 ms after the turn.
9. **The Legend** from the dock: 1 `ui legend` a page.
10. **Sleep.** The Colophon: Blot asleep with "day N", the counts, the week as seven pips.

On every screen: one heavy thing at most (the pet, one 48 px glyph or the answer pair), the 2 px line
and its 4 px double only, three type sizes, the 6 px radius only, no frame round content, no hatch but
the lost band and a gauge's tail. Pairing (`ui pair`) and the update screen show the same head with the
Bluetooth or download glyph, a 48 px glyph above the passkey in 48 px digits or above the gauge.

Without a device: `ctest --test-dir build/aui` (CalmTest walks every scene: `Calm.EverySceneIsChecked`,
the style, the calm rules and the budgets) and `ctest --test-dir build/al`.

## 7. If something looks wrong

- `CMD:ALINK HOME 0`: the classic Home, with Agents as one of its lines (`HOME 1` returns; kept in
  NVS as `home`). The Legend's last page has the same switch.
- `CMD:ALINK FUN 0`: no Blot and no Colophon; the sleep screen and the quiet Deck are as before
  (`FUN 1` keeps Blot only). Kept in NVS (`fun`); the day's ledger (`day`) stays and is ignored.

- `agentscreens::OPEN_CLEAN` (above): a half refresh on every Folio screen's first paint.
- `CMD:ALINK GLOW 0`: no frontlight pulses (kept in NVS; `GLOW 1` requests, `GLOW 2` requests and
  finishes). The Legend's last page has the same switch.
- `CMD:ALINK PIPS 0`: no marks in a book's corner (the banner stays).
- `CMD:ALINK DESK 0`: Desk mode off; the Deck sleeps and repaints as on the cell.
- Back to the build before Folio: `git checkout 4fa968bc && pio run -e agentlink-x4pro -t upload`
  (and core's `main` for the daemon; a 0.29 reader works against the 0.30 daemon too). The NVS keys
  `pips`, `glow`, `desk`, `fun` and `day` stay behind in namespace `alink`; the old build ignores them.

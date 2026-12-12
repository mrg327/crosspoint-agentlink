# Folio: UI/UX and panel-life audit

Audit of `exp/overhaul` (reader) and `claude/exp-overhaul` (core), 2026-12-09. Read-only: the code
and the 57 pictures in [preview/](preview/) were read; nothing was built, run or measured. Every
finding below is from reading the code unless it says otherwise, so each P0 names a short test to
confirm it on the panel.

Paths are relative to this repository; `core:` means the core checkout. Sizes: **S** up to half a
day, **M** one or two days, **L** more.

Sizes on the panel: 480 x 800 at about 4.3 inches is about 217 ppi, 8.5 px per mm. So 56 px is
6.6 mm, 64 px 7.5 mm, 72 px 8.4 mm, 96 px 11.2 mm. The fonts are rasterised for 150 dpi, so on this
panel they are about 0.69 of their nominal size: `Tiny` is about 5.5 pt, `Code` 6.9 pt, `Label`
8.3 pt, `Body` 9.7 pt, `Title` 11 pt.

Counts: **4 P0, 24 P1, 22 P2.**

## 1. The two hardware questions

### 1.1 The empty usage dock (`has=00`)

**Why.** The daemon only learns usage from Claude Code's status line. `agentlink-hook statusline`
must be the `statusLine` command in `~/.claude/settings.json` (`agentlink hooks statusline` prints
the block; `core:daemon/crates/agentlink/src/hooks.rs:89-145`). Without it `record_usage` is never
called (`core:daemon/crates/agentlink-core/src/hook_source.rs:421-431`), so no `usage` message is
ever sent. Four more ways to get the same result with the hook installed:

- The figures live in memory only (`core:.../registry.rs:222`). The morning install restarts the
  daemon, so the dock stays empty until the next status-line run.
- A device that connects gets the last reading only if it is under an hour old
  (`core:.../usage.rs:286-288`).
- Only local sessions count (`hook_source.rs:429`), only for a subscription account, and only
  after the session's first API response (`usage.rs:6-8`). An API-key account never has figures.
- [MORNING.md](MORNING.md) section 5 does not mention the status line at all.

The reader side looks right: the hello claims flag 13 (`lib/AgentLink/src/Link.cpp:341`,
`src/agentlink/AgentLinkService.cpp:242`) and the decoder is sound (`Link.cpp:1545-1592`). I did
not run it. **To tell the cases apart:** the same status line feeds `ctx`, `mdl` and `pr`. If
`CMD:ALINK DUMP` shows sessions with no model and no context either, the hook is not installed. If
they are there and usage is not, it is the account or the restart.

**What the screens show.** With no usage ever (`at == 0`) each row is `DockState::None`
(`lib/AgentUi/src/Deck.cpp:227`):

- **Dock:** nothing at all. No labels, no tracks, a blank 64 px band (`Deck.cpp:725`). The band
  still takes a tap (`Deck.cpp:411`).
- **Gauges:** the words "5h" and "wk", no bars, a rule, and agent rows only for agents with a
  known context figure, which also comes from the status line. In practice an almost blank page
  (`lib/AgentUi/src/Gauges.cpp:110,124`). No preview shows this state:
  [gauges-unknown.png](preview/gauges-unknown.png) is the *stale* state, with dashes.

Fix: finding P1-1.

### 1.2 The tap that did not turn the page

**It never worked by default, and Folio did not break it.** Upstream's default is swipe only:
`uint8_t pageTurnGesture = SWIPE_ONLY; previousPageGesture = SWIPE_ONLY`
(`src/CrossPointSettings.h:417-418`, from upstream commit `b6cbb5e1`, "CrossInk style swipe and
tap controls"). `ReaderUtils::detectTouchPageTurn` returns before it reads the tap when neither
direction allows taps (`src/activities/reader/ReaderUtils.h:120-124`).

Folio is not in the way:

- `git log 4fa968bc..HEAD` shows no change to `src/activities/reader`, `MappedInputManager` or
  the settings.
- The page-turn tap is read before `handleAgentInput()` (`EpubReaderActivity.cpp:859` against
  `:897`), and tap reads do not consume the event.
- With no banner and no needs-you pip, `agentbanner::touch` returns at once
  (`AgentBanner.cpp:84`). With a banner it only takes taps on the banner's band.

To get tap turns: Settings, Controls, set the page-turn gestures to "Tap and swipe". With the
reader menu on "Tap", the centre third stays reserved; `0.85 0.5` is outside it.

One real Folio side effect in tap mode: while a needs-you pip shows, a tap in the top-right 72 x
64 px opens the request instead of turning the page (P2-17).

## 2. Refreshes per flow

Counted from the code, X4 Pro (no vibration motor, so an armed hold repaints). "Fast" is the DU
partial refresh, "half" the 1.7 s clean one. Every Folio paint redraws the whole frame; there is
no region refresh.

| Flow | Paints | Avoidable | Notes |
| --- | --- | --- | --- |
| Home to Deck | 1 fast | 0 | |
| Deck to Focus (text request, Now) | 1 fast | 0 | Now waits up to 0.5 s for the graph first |
| Deck to Focus (diff), body in under 0.7 s | 1 fast | 0 | |
| Deck to Focus (diff), body later (BLE) | 2 fast | 0 | second paint held to the 3 s floor (P1-7) |
| Turn a leaf, switch agent | 1 fast each | 0 | |
| Allow from Focus, result in under 0.3 s | 2 fast | 0 | armed invert, then next request or close |
| Allow from Focus, result slower (BLE) | 3 fast | 1 | the 0.3 s fold times out (P1-5) |
| Deny from Focus | 1 to 2 fast | 0 to 1 | same fold |
| Open Review | 1 fast, 2 if the text is slow | 0 | hourglass, then text |
| Page Review | 1 fast a page | 0 | a full 4 KB diff is about 8 pages |
| Allow from Review | 3 fast | 1 | armed, a stale Focus frame, then next or close (P1-5) |
| A refused command | 2 fast | 1 | cross, then cleared after 1.5 s |
| Focus to Keys | 1 **half** | 1 half | Keys forces a half on every open (P1-6) |
| Request while reading (EPUB), ignored | 2 page renders | 1 | banner on, banner off; each is the reader's full page path, with a grey pass when anti-aliasing is on (P1-3) |
| Banner, open, allow, back to the book | 4 | 0 | banner, Focus, armed, book page; the two page renders each add a grey pass |
| Pips | 0 | 0 | drawn by page turns only |
| Deck left open on battery | 0, plus 1 per request coming or going | 0 | 3 s floor |
| Link drops and returns | 2 fast | 2 | full-screen hatch on and off (P1-4) |
| **Desk mode, one hour** | about 60 fast, 4 of them half | about 50 | repaints every minute whenever an age or countdown moved (P1-2) |
| Legend page, a setting toggle | 1 fast each | 0 | |

**Half refresh cadence.** Folio's screens share one counter: a half refresh every N paints, N =
"Refresh frequency", default 15 (`src/activities/agentlink/AgentScreens.cpp:27-33`). Three things
are outside it (P1-6): the keyboard and the pairing screen keep their own counters and open with a
half refresh each time; the book has its own counter, so a run of up to 28 fast refreshes can
cross from one to the other without a clean one; and a half refresh done by the book does not
reset Folio's counter. No path asks for a full refresh, and nothing cleans the panel after a
screen was held for a long time.

## 3. P0: broken or risky

### P0-1. A hold carries over to the next request (Focus)

**Status: fixed** in `3bc2d60a` (the hold is dropped on any change of request, session or rule).

- **What.** When the request under a held finger clears (answered on the PC, or its window ends),
  `loop()` calls `switchRequest(1)` (`AgentDetailActivity.cpp:647`) and the next waiting request
  takes the screen. The hold is not cancelled: there is no `hold.cancel()` anywhere in
  `src/activities/agentlink/`. On release, `stillPressed()` (`:816`) compares kind, indexes, hold
  time and label only, not the request. Allow on request B looks the same as Allow on request A,
  so `activate()` sends `approve(B, heldMs)` with a hold time the daemon accepts. The same path
  sends `approveRule` for B's rule from the Always button.
- **Why it matters.** It approves, or saves a standing rule for, a request that was never on the
  panel. It happens exactly when people hurry: the hourglass is nearly out, the finger goes down,
  the window ends mid-hold. Core's own rule is that a hold is "cancelled when the request is
  answered, replaced, cleared or handed back" (`core:docs/design/STANDING-RULES.md:129-131`).
- **Confirm.** Two requests waiting. Hold Allow on the first, answer it on the PC during the
  hold, let go. Watch `cmd … sent: kind … rid` in the log.
- **Fix.** Call `hold.cancel()` in `switchRequest`, `switchAgent`, `showLeaf` and wherever `rid`
  changes; add `rid` (and the rule's hash) to `pressed` and to `stillPressed`.
- **Size.** S.

### P0-2. A second tap while paging Review denies the request (Review)

**Status: fixed** in `fcb83b88` (a 500 ms guard after a page turn; Deny left, Allow right, in Focus too).

- **What.** A tap on the right two thirds turns the page (`lib/AgentUi/src/Review.cpp:431`). On
  the last page Deny sits in the bottom right, where a right thumb taps to page
  ([review-diff-last.png](preview/review-diff-last.png)). `turnTo()` sets the page at once
  (`AgentMessageActivity.cpp:312-322`) and `buttonAt()` is live from that moment (`:324-333`),
  about half a second before the panel shows the buttons. Deny is a tap with no hold and no undo
  (`:369-373`).
- **Why it matters.** A double tap, or a second tap because e-ink seemed slow, denies a request
  the owner was still reading. The agent is told "denied".
- **Confirm.** A two-page diff. `CMD:TAP 0.8 0.9` twice, 200 ms apart.
- **Fix.** Ignore a touch-down on the action buttons until 500 ms after the paint that first
  showed them (stamp `millis()` at the end of `render()`). Better still, also swap the two
  buttons, here and on the Request leaf: Deny at the left, Allow (hold) at the right. A stray tap
  on a hold button sends nothing.
- **Size.** S.

### P0-3. Taps act on a layout the panel has not shown yet (Focus)

**Status: fixed** in `5e3209d5` (a stale touch repaints and acts on nothing).

- **What.** Focus keeps one `view` and one `geo`. Both are rebuilt in `loop()` whenever the model
  changes (`refresh()`), but the repaint waits for the gate (`AgentDetailActivity.cpp:728`), which
  holds an urgent repaint until 3 s after the last paint and never repaints for cosmetic changes.
  Hit-testing uses the new `geo`. Three cases:
  1. **After an answer.** The next request's Deny is live at the same place as soon as the clear
     arrives, about 0.5 s before it is drawn. A second tap denies request 2 unseen.
  2. **A request arrives while the Now leaf shows.** `rebuild()` switches the leaf itself
     (`:74-77`). For up to 3 s the panel shows the Now leaf while the Request leaf's buttons take
     the touches. Deny then lies over the area where the message card and the reply rows are
     drawn ([focus-now-done-ask.png](preview/focus-now-done-ask.png) against
     [focus-request-diff.png](preview/focus-request-diff.png)).
  3. **Cosmetic changes** (a queued card going, replies appearing) move cards under the finger
     without any repaint.
- **Why it matters.** Deny, non-granting options and Dismiss are taps. A tap aimed at what is on
  the panel can answer something else.
- **Confirm.** Case 1: two requests; tap Deny twice 300 ms apart. Case 2: open an agent's Now
  leaf, trigger a request within 3 s, tap `0.75 0.75`.
- **Fix.** Do what the Deck already does: keep `shownView` and `shownGeo`, copy them in
  `repaint()` under the render lock, and hit-test only those. Add the 500 ms guard of P0-2 after
  any paint that changed `rid` or the leaf.
- **Size.** M.

### P0-4. The standing rule can be saved without being readable (Focus, Always)

**Status: fixed** in `9859a7a3`, glyphs `4ebbbca1` (two lines, scope and breadth marks; a longer rule locks the row).

- **What.** The Always row draws the rule on one line of `Code`, cut at the end with an ellipsis
  (`lib/AgentUi/src/Focus.cpp:825`). The row has room for about 35 characters; a rule may be 160
  bytes (`lib/AgentLink/include/AgentLink/Model.h:142`). The row always shows the folder glyph
  (`Focus.cpp:821-823`): the rule's scope (session or project) and its breadth (`ruleWide`, "`*`
  matches anything") are decoded and never drawn.
- **Why it matters.** A 1.5 s hold saves a rule the owner could not read in full, with a breadth
  they were not told. Core lists this as the approval-safety gap its rules exist to close: no
  ellipsis anywhere, show scope and breadth, lock the row when the rule cannot be shown whole
  (`core:docs/design/STANDING-RULES.md:110-131`).
- **Fix.** Make the row two lines of `Code` (96 px, the content box gives up one line) and wrap
  the rule. If it still does not fit, draw the row off and leave the rule to the PC. Replace the
  fixed folder with a scope glyph (`hourglass20` for session, `folder20` for project) and add
  `warn20` at the right when the rule is wide. Put both on the Legend.
- **Size.** M.

## 4. P1: clearly visible polish, gaps and panel life

### Panel life

**P1-1. No usage: an empty dock that opens a blank page (Deck, Gauges).**
**Status: fixed on the reader** in `0364e18f` (a and d; the empty dock does not open Gauges, so (b) is not reached). Left: (c), core.
See 1.1. `Deck.cpp:725`, `Gauges.cpp:110-124`; no preview covers the state.
Why: the first thing the owner saw on hardware looked broken, and nothing says what to do.
Fix: (a) in state `None` draw both tracks empty with the dash, as for stale figures, so the dock
never vanishes; (b) on Gauges, when no usage ever came, draw `plug20` and one `Tiny` line with the
command, `agentlink hooks statusline`; (c) core: keep the last reading on disk and send it on
connect, and have `agentlink status` say whether a status line was ever seen; (d) add the
status-line step to MORNING.md section 5. Size: S on the reader, S in core.

**P1-2. Desk mode repaints every minute, all day (Deck).**
**Status: fixed** in `5a7fa753` (quantised hash, 5-minute floor). Left: the 30-minute stop and quiet hours.
`allHash` hashes the whole view (`Deck.cpp:364`), which holds each agent's age ("3m"), the
request's seconds left and the battery. The view is rebuilt every 30 s (`AgentsActivity.cpp:29`)
and the cosmetic gate opens every 60 s (`lib/AgentLink/include/AgentLink/Repaint.h:44`). So while
any session is under an hour old, or a request waits, the Deck repaints once a minute: about 60
full-frame refreshes an hour, about 500 in a working day, about 1 400 if the reader stays on the
cable overnight. That is the rate of someone reading without pause; it is not dangerous, but it
is the largest source of wear in Folio and most of it shows nothing new.
Fix: in Desk mode hash a quantised view: ages in 5-minute steps under an hour, no seconds left,
no battery; raise `COSMETIC_REPAINT_MS` to 5 minutes; stop cosmetic repaints after 30 minutes
with no change of state, and between the daemon's quiet hours. Expect under 12 an hour. Size: S.

**P1-3. A banner costs two full page renders, with no floor (Pulse over a book).**
**Status: fixed** in `97f04608` (3 s floor, no count in the hash, the strip only on one fast refresh). Left: a "banner: off" setting.
`agentbanner::poll()` returning true makes the EPUB reader repaint the page
(`EpubReaderActivity.cpp:2698`). That is the reader's whole page path: with text anti-aliasing on
(the default, `CrossPointSettings.h:303`) a black-and-white base plus a grey pass
(`EpubReaderActivity.cpp:2247-2323`), and it counts toward the book's half-refresh cadence. The
banner hash includes the "+N" count (`lib/AgentUi/src/Pulse.cpp:161-177`), so each further request
repaints again, and there is no 3 s floor as on the agent screens. Four requests that come and are
answered at the PC can flip the page eight times.
Fix: give the banner the same `RepaintGate` (3 s floor); leave `more` out of the hash; when only
the banner changed, draw it on the stored black-and-white frame and show it with one fast refresh,
no grey pass; consider a setting "banner: off" for owners who find pips and glow enough. Size: M.

**P1-4. A flapping link redraws the whole screen in hatching every 3 s (all agent screens).**
**Status: fixed** in `981134f8` (lost after 10 s, one link paint per 30 s, a hatched band, a half refresh on return).
Link state is in every urgent hash. Lost draws 1 px diagonal lines over most of the screen
([deck-lost.png](preview/deck-lost.png), `Deck.cpp:806-822`); back draws them all away. BLE at the
edge of range or a daemon restart alternates the two at the gate's 3 s floor. Fine 1 px diagonals
are also what a fast refresh clears worst.
Fix: show Lost only after the link has been down 10 s; allow one link-state repaint per 30 s;
use a half refresh for the paint that removes the hatching; and replace the full-screen hatch
with the struck link mark plus a hatched rail only (it also keeps the last content readable, as
PLAN 7.2 promises). Size: M.

**P1-5. An answer costs one refresh more than it needs (Focus, Review).**
**Status: fixed** in `f3e7f1b2`.
(a) The repaint waits 300 ms for the command's result (`AgentDetailActivity.h:158`). Over BLE the
result is later, so the screen repaints once to un-arm the button and again when the request
clears. (b) Review closes as soon as the answer is accepted (`AgentMessageActivity.cpp:418-421`),
before the request clears, so Focus is painted once more with the answered request and live
buttons, then replaced.
Fix: fold for 800 ms on BLE (the transport is known); in Review wait for the clear as Focus does
(`ANSWER_CLEAR_MS`), and let Focus skip its paint when it is about to switch or close. Size: S.

**P1-6. The half-refresh cadence is not shared everywhere, and nothing cleans a long-held frame.**
**Status: fixed** in `981134f8` (Keys and Pair on `present()`, one counter in the renderer, a clean refresh after 10 minutes held or Desk off).
`AgentKeysActivity.h:158` and `AgentPairActivity.h:35` start at `paintsUntilHalf = 1`: a 1.7 s
half refresh on every open, against PLAN 6.5. The book's counter and Folio's are separate. A frame
held for hours (Desk mode, a Deck left open, a banner nobody answers) is followed by a fast
refresh, which is when a ghost of the heavy black parts (the 6 px hero frame and its tab, an
inverted option, the banner's black tab) is most likely.
Fix: move Keys and Pair to `agentscreens::present()`; keep one counter in the display layer that
any half or full refresh resets; in `present()` use a half refresh when the previous frame was up
for more than 10 minutes; do one when Desk mode is switched off. Size: S.

**P1-7. A diff that arrives after 0.7 s waits for the 3 s floor (Focus).**
The first paint waits 700 ms for the review body (`AgentDetailActivity.h:126`). A body that comes
at 0.9 s (PLAN 11.1 expects up to 1.5 s on BLE) is an urgent change, but the gate holds it until
3 s after the first paint. The owner looks at an empty box
([focus-request-loading.png](preview/focus-request-loading.png)) for two seconds of a 60 s window.
Fix: wait 1.5 s on BLE, or let a fetch this screen asked for bypass the floor once. Size: S.

### Interaction

**P1-8. Nothing says a button needs a hold, and a short hold gives nothing back.**
**Status: fixed** in `dafd38ed` (a ring per hold button; inverted after two early releases). Since then: inverted, with
"Hold to confirm", after the first early release.
Allow, Always, Send, Stop, Run again and the reply rows look like tap buttons. A press let go
early sends nothing and paints nothing (`AgentDetailActivity.cpp:385-390`,
`AgentMessageActivity.cpp:366`). The armed cue is a repaint, so it shows about 1.5 s after the
finger went down; in daylight the frontlight tick is invisible.
Why: a first-time tap on the big black tick does nothing, with no hint.
Fix: a hold mark that costs no refresh: a 20 px ring with a short arc, drawn inside the bottom
right corner of every hold button, two arcs for the 1.5 s ones, and on the Legend. After two short
presses in a row on the same button, repaint once with the mark inverted. Size: S, plus one glyph.

**P1-9. A refused Allow turns into a second cross (Focus, Review).**
**Status: fixed** in `dafd38ed` (the glyph kept, a dashed frame and a warning; known reasons as marks, others in `Label`).
`Focus.cpp:909` swaps the glyph for `cross44`, so the black Allow button shows a white cross next
to Deny's black cross ([focus-refused.png](preview/focus-refused.png),
[review-refused.png](preview/review-refused.png)). It reads as "denied", or as two Deny buttons.
The reason is the daemon's raw English in `Tiny` ("hold too short").
Fix: keep the tick; draw `warn20` in the button's top right corner and a 4 px dashed frame. Map
the daemon's known reasons to glyphs (hold: the hold mark; stale: `hourglass20`; on PC:
`monitor20`) and keep text only for unknown ones, in `Label`. Size: S.

**P1-10. The countdown is frozen, and an expired request just vanishes (Focus, Deck, Review).**
**Status: partly fixed**: Focus repaints the countdown as it steps (hours from a day, then minutes,
then 15 s in the last minute). The Deck and Review countdowns and the expiry state are not done.
The hourglass shows the seconds left when the frame was painted and never moves
([focus-request-diff.png](preview/focus-request-diff.png), "46s"). On the Request leaf, when the
window ends the screen jumps to the next request or closes (`AgentDetailActivity.cpp:643-649`),
with no sign of why. Review handles it well: buttons off and a PC mark
([review-cleared.png](preview/review-cleared.png)).
Fix: show the deadline as a clock time (`clock20` and "14:32"), which stays true without a
repaint, and repaint once at 10 s left with the chip inverted. On expiry keep the Request leaf as
Review does, buttons off and `monitor28` in place of the timer, until the next touch. Size: M.

**P1-11. Snooze is one tap, shows no state and cannot be undone (Focus, Now).**
`Focus.cpp:264`: always on, a tap, 30 minutes. A snoozed agent has no pip, no banner and no glow,
even for a request (`Pulse.cpp:35,79`), so its requests time out in silence. The button sits
beside the bell at the screen's edge ([focus-now-working.png](preview/focus-now-working.png)).
Known gap in NOTES.
Fix: draw the moon filled while `snz` is in the future, with the time left under it in `Tiny`; a
tap on it ends the snooze (`cmd snooze` with 0); show a small moon in place of the age on the
Deck's spine; let a request from a snoozed agent still draw its pip. Size: S, plus a glyph size.

**P1-12. A vertical swipe changes the agent (Focus).**
**Status: fixed** in `b65363b6` (from the rail or tabs: the agent; from a request's text: Review).
`AgentDetailActivity.cpp:839-841`. The natural reason to swipe up on a diff or a long question is
to read more. Instead the screen becomes another agent, possibly on its Request leaf, with only
the name in the rail changing.
Fix: a vertical swipe that starts in the content box opens Review; one that starts in the rail or
the tabs changes the agent. Or drop the gesture and rely on the count pill and the Deck. Size: S.

**P1-13. The tabs move when a request comes or goes (Focus).**
**Status: fixed** in `d2b8ec3f`.
`Focus.cpp:645-652` lays out two or three equal cells. Now is the right-hand tab beside a request
([focus-request-diff.png](preview/focus-request-diff.png)) and the left-hand one without
([focus-now-working.png](preview/focus-now-working.png)). PLAN 7.7's mockup keeps three fixed
cells, and Principle 3 is "stable geometry".
Fix: always three cells, Request, Now, Trail; an absent one is an empty cell. Size: S.

**P1-14. Allow is offered for content that is not all on screen (Focus, Request).**
**Status: partly fixed** in `338b802f` (the dotted rule and the hidden count). Left: the 28 px eye, locking Always.
The box shows the first lines; the eye and the chevron at its foot are 20 px
([focus-request-command.png](preview/focus-request-command.png)). A command's tail, where `&&
rm` would be, can be out of sight while Allow is live. The watch locks Approve until the text was
read (`core:docs/design/STANDING-RULES.md:127`). PLAN 7.9 chose speed here on purpose; this
finding is about making the cut obvious.
Fix: when the text is cut, end the box with a dotted rule and the count of hidden lines in
`Label`, as the diff's `~ 9` does, and draw the eye at 28 px. Consider locking Always, not Allow,
until Review was opened once. Size: S.

### Legibility

**P1-15. `Tiny` is about 5.5 pt on this panel.**
It carries the model's name, the context figures, "5h" and "wk", the project and branch under a
request, a refusal's reason and the Trail's lane numbers
([deck-request.png](preview/deck-request.png) meta row, [gauges.png](preview/gauges.png)). At a
reading distance of 35 cm it is below what most people read without effort.
Fix: move figures and the context row to `Code` (6.9 pt) or `Label`; show the model as a glyph
plus a short code in `Code`; keep `Tiny` for nothing a decision depends on. Size: M.

**P1-16. The pips are 1.4 mm (Pulse).**
`PIP = 12`, gap 6 (`Tokens.h:25-26`). "Finished" is a 12 px ring with a 4 px dot and "working" a
ring half filled (`Kit.cpp:290-298`); after a fast refresh they will be hard to tell apart
([pulse-pips.png](preview/pulse-pips.png)).
Fix: 18 px marks, 8 px gap, 3 px strokes; make "finished" a tick, not a ring with a dot, so the
four shapes differ in outline and not only in fill. Six still fit in 148 px. Size: S.

**P1-17. Removed lines are struck through (Review, Request).**
**Status: fixed** in `b2320a22` (no strike; the hollow bar 2 px).
A 1 px line through 6.9 pt text ([review-diff-1.png](preview/review-diff-1.png)). What an edit
removes is what the owner most needs to read.
Fix: drop the strike; the hollow gutter bar already marks the line. If more is wanted, draw the
removed text in regular and the added in bold, and widen the bars to 6 px. Size: S.

**P1-18. "--" draws as one dash in three previews.**
[focus-request-command.png](preview/focus-request-command.png) ("build —release"),
[deck-request.png](preview/deck-request.png), [review-text.png](preview/review-text.png). The
scene text is plain `--release` (`lib/AgentUi/test/ReviewScenes.cpp:70`); other double dashes on
the same lines draw correctly. It may be a quirk of the PC renderer. If the panel does the same,
a flag in a command being approved reads wrongly.
Fix: check one command on the panel; if it reproduces, switch kerning off for `Code`. Size: S.

**P1-19. Text outside Latin, Cyrillic and Hebrew draws as boxes.**
The UI fonts cover Latin, Latin Extended, Cyrillic and Hebrew
(`lib/EpdFont/builtinFonts/ubuntu_10_regular.h`); anything else becomes the replacement glyph
(`lib/EpdFont/EpdFont.cpp:268`). Branch names, diffs and commands with CJK, arrows or emoji will
show boxes, and right-to-left text is not shaped. The previews cannot show this: the host metrics
are ASCII only.
Fix: in the daemon, map common symbols (arrows, ticks, box drawing, curly quotes) to ASCII for
devices, and count what could not be drawn so the reader can show `warn20` and a figure on the
request. Add one non-ASCII scene to the previews. Size: M.

### States and gaps

**P1-20. The banner and pips exist only in the EPUB reader.**
`agentbanner::poll()` and `draw()` are called from `EpubReaderActivity` alone. In the XTC reader,
the library, Home and Settings a request shows nothing; only the glow says so, and not in
daylight. The Home tile count (PLAN 16) is not built.
Fix: draw the pips row in the Home and library headers on their own paints (no extra refresh),
and add the banner hooks to `XtcReaderActivity`. Size: M.

**P1-21. The hero's pills look like buttons and do nothing (Deck).**
**Status: fixed** in `0b9222f2` (plain `Label` parted by dots).
[deck-question.png](preview/deck-question.png), [deck-done-tall.png](preview/deck-done-tall.png):
framed, rounded option and reply pills. A tap on one opens Focus like the rest of the card
(`Deck.cpp:618`).
Fix: draw them without frames, as plain `Label` separated by a middle dot, or let a tap on one
open Focus with that option already picked. Size: S.

**P1-22. The side tabs are missing where the side keys page (Review, Legend).**
`drawSideTabs` is called by the Deck and Focus only. Review and the Legend, where the keys turn
pages, have none (NOTES S5). The previews show no side tabs at all, because the activity draws
them and not `lib/AgentUi`, so their look beside the content has never been seen: on the Deck and
in Focus they sit 2 px from the first spine's glyph and the content box
(`AgentScreens.cpp:184-189`).
Fix: move the side tabs into the Kit, draw them on every screen whose keys act, and reserve a
12 px gutter for them. Size: S.

**P1-23. The Legend does not explain enough to stand alone.**
[legend-1.png](preview/legend-1.png) to [legend-3.png](preview/legend-3.png) name glyphs. They do
not show: the four pip shapes, the hold, the ring on a running call, the small cross on a failed
one, the raised sub-agent calls, hatching, the pace tick and the hatched tail of a bar, the corner
tab, the pills, or any gesture. `rerun` is labelled "Run again" but also means "resets in" on the
dock. On page 2 "Claude Code", "Other agent" and "Pull request" touch each other.
Fix: a fourth page, "marks and moves", drawn with the Kit: one bar with its tick and tail, a short
ribbon, the pips, a hold button, and three gesture rows (side keys, swipe, back). Two words for
`rerun`. Shorten to "Claude", "Agent", "PR". Size: M.

**P1-24. A grant option looks like any other row (Focus, options).**
[focus-options.png](preview/focus-options.png): "Yes", "Yes, and don't ask again", "No". The
second takes a 1.5 s hold and grants; nothing shows it (NOTES S6). Whether "Yes" is a tap depends
on the daemon's `grantMask`.
Fix: the hold mark of P1-8 at the right of every row that holds, and `always20` at its left when
it grants. Size: S.

## 5. P2: nice to have

| # | Screen | What | Fix | Size |
| --- | --- | --- | --- | --- |
| P2-1 | Rail | The name is cut at the end ("crosspoi…", [kit.png](preview/kit.png), `Kit.cpp:72`); PLAN 6.2 says names are cut in the middle, as the hero does | `Cut::Middle` for the Focus and Review rails | S |
| P2-2 | Gauges | The label starts at x 20, the bar at 40 and ends at 440, the figure ends at 460 ([gauges.png](preview/gauges.png)); no link mark in the rail, unlike the Deck; no weekday for a far reset (known) | One left and one right edge for label, bar and figure; reuse the Deck's rail; "Thu" from the time zone offset | S |
| P2-3 | Deck | Page dots are 8 px in a 12 px strip, touching the dock ([deck-12.png](preview/deck-12.png)); Review and Legend use 12 px | 12 px dots in a 20 px strip; take 8 px from the hero's body | S |
| P2-4 | Deck spine | A question shows "?" twice, state and kind ([deck-request.png](preview/deck-request.png), api); an exit code is "✓ 0" ([deck-job.png](preview/deck-job.png)) | No kind glyph for a question; a tick alone for exit 0 | S |
| P2-5 | Deck hero | The tool's name as a word ("Edit") under the summary ([deck-working.png](preview/deck-working.png), `Deck.cpp:595`) repeats the ringed last glyph of the ribbon | Drop the word | S |
| P2-6 | Ribbon | The rule runs through the glyphs and shows as dashes between them ([deck-working.png](preview/deck-working.png)) | Put the rule under the glyphs, 4 px below, unbroken | S |
| P2-7 | Ages | "now" is a word ([deck-job.png](preview/deck-job.png)) | "<1m", or nothing | S |
| P2-8 | Meta row | An empty 44 px band with its hairline when nothing is known ([deck-job.png](preview/deck-job.png)); the branch is cut to "feat…gin" with room to spare ([deck-request.png](preview/deck-request.png)) | Give the band to the body when empty; let the branch take the free width before the pull request | S |
| P2-9 | Form | The "2/3" question pill looks like the rail's "1/3" request pill ([focus-form.png](preview/focus-form.png)); it only steps forward; a single pick cannot be cleared; single and multiple choice look alike; the option descriptions of PLAN 7.6 are not drawn | Dots for questions; a ring or a box at the left of each row; a second tap clears | M |
| P2-10 | Request | While the body loads the box is empty and looks like an empty diff ([focus-request-loading.png](preview/focus-request-loading.png)); the eye appears twice, in the box and as a button | `hourglass20` in the middle of the box; keep one eye | S |
| P2-11 | Trail | Cells do nothing on a tap; the lane labels are a tiny glyph and digit ([focus-trail-full.png](preview/focus-trail-full.png)); no legend | A tap shows the call's tool and target in the header row | M |
| P2-12 | Review | A tap on the kind glyph jumps to the last page (`AgentMessageActivity.cpp:545`), which nothing shows; the rail has no agent mark, unlike Focus; a refusal's reason takes the page dots' place | Draw the page figure "2/8" beside the glyph as the jump target; keep the dots | S |
| P2-13 | Touch | Rail marks are 56 px (6.6 mm) with no gap; the Desk pin, a lasting setting, is next to the Legend mark. Reply rows are 56 px hold targets | 64 px marks; 64 px reply rows | S |
| P2-14 | Left hand | Allow is always left, Deny right; the back mark is top left; a swipe right that starts near the left edge is "back", not "previous leaf" | One "mirror" setting on the Legend's last page that swaps the primary pair and the Now bar's order | M |
| P2-15 | Glow | From a dark light a request flashes to 25% twice ([Pulse.h](../../../lib/AgentUi/include/AgentUi/Pulse.h) `GLOW_DARK`); the reader has no night rule of its own, only the daemon's quiet hours. Wear on the LEDs is negligible: under 0.6 s per request and no settings write | 8% from dark; a single 300 ms pulse instead of two; skip the hold tick when the armed repaint is on its way anyway | S |
| P2-16 | Refresh | `OPEN_CLEAN` is a compile-time switch | `CMD:ALINK CLEAN 0|1` and a Legend row, so ghosting can be judged without a flash | S |
| P2-17 | Pulse | With a needs-you pip, the top-right 72 x 64 px opens the request; in tap mode that corner turns pages | Take the tap only inside the pips' own row plus 12 px | S |
| P2-18 | Deck lost | Only glyphs and names survive under the hatch; PLAN 7.2 keeps the last content | See P1-4 | S |
| P2-19 | Data unused | The session's host name (several PCs look the same), the request overflow count on the Deck, the times of the last steps, `input_sub` | A host initial after the name when more than one host is linked; "+N" on the hero's tab | M |
| P2-20 | Copy | `STR_AGENTS_HOLD`, `SENT`, `DONE`, `RELEASE`, `NO_SESSIONS`, `NO_USB` are no longer drawn | Remove them from english.yaml | S |
| P2-21 | Deck | With three spine slots and fewer agents the lower third is blank ([deck-question.png](preview/deck-question.png)) | Let the tall hero grow by the unused slots | S |
| P2-22 | Message card | Always 144 px, even for one line ([focus-now-meta.png](preview/focus-now-meta.png)) | Size it to one, two or three lines | S |

## 6. Words still on screen

Content (names, commands, messages, the daemon's titles) is left out.

| Word | Where | Verdict |
| --- | --- | --- |
| "5h", "wk" | Dock, Gauges | Keep; move out of `Tiny` (P1-15) |
| "now" | Ages | Replace (P2-7) |
| "+12 earlier" | Trail | Keep the figure; replace "earlier" with a back-pointing `rerun20` |
| "Waiting for the PC" | Deck, never linked | Keep: it is the one instruction on the screen |
| The tool's name ("Edit") | Hero, working | Drop (P2-5) |
| "hold too short" and other reasons | Refusals | Glyphs for the known ones (P1-9) |
| "Marks", "Glow" | Legend settings | Keep; "Marks" is called "pips" everywhere else in the docs, pick one |
| Legend words | Legend | Keep; shorten three (P1-23) |
| "%" | Dock, Gauges | Keep |

## 7. Power, speed and memory, from the code

- **No timers on battery:** holds. The Deck rebuilds its view when the link's version moves and
  repaints only through the gate; Gauges, Legend and Trail never repaint by themselves.
- **Awake time:** every agent screen keeps the reader awake while any request waits
  (`agentscreens::requestWaiting`). With a 300 s answer window and an agent that asks often, a
  Deck left open may not sleep for a long time. The panel still powers down after 30 s.
- **Pairing window:** the Deck calls `holdPairWindow()` on every loop pass while not linked
  (`AgentsActivity.cpp:143`), so a Deck showing "Waiting for the PC" keeps the radio advertising
  until auto-sleep.
- **Draw time:** glyphs and hatching are drawn pixel by pixel (`AgentCanvas.cpp`). The lost
  state's hatch is about 46 000 `drawPixel` calls, still small beside a 0.5 s refresh. Only the
  panel can give the `draw=` figures.
- **Memory:** Focus is held under 6 KB by a `static_assert`; Review takes 8.3 KB while open. The
  deepest stack, book, Focus, Review, Keys, is well inside the budget.

## 8. The ten to fix first

**Safety of answers**

1. **P0-1** Cancel the hold when the request changes. S.
2. **P0-2** Guard the last page's buttons in Review, and swap Deny and Allow. S.
3. **P0-3** Hit-test what is shown, not what will be shown, in Focus. M.
4. **P0-4** Show the whole standing rule with its scope and breadth, or lock the row. M.

**Panel life**

5. **P1-2** Desk mode: quantise what it hashes and repaint every 5 minutes at most. S.
6. **P1-3** Banner: a 3 s floor, no repaint for the count, one fast refresh without the grey
   pass. M.
7. **P1-4** Link lost: debounce it, and stop hatching the whole screen. M.
8. **P1-5 and P1-6** Drop the extra refresh per answer; put Keys and Pair on the shared cadence;
   clean the panel after a long-held frame. S each.

**First impressions**

9. **P1-1** The empty dock: draw the empty tracks, say how to feed them, keep the reading across
   daemon restarts, add the step to MORNING.md. S.
10. **P1-8 with P1-9** A hold mark on every hold button, and a refusal that does not look like
    Deny. S.

Next after these: P1-10 (the frozen countdown), P1-11 (snooze state), P1-15 and P1-16 (type and
pip sizes).

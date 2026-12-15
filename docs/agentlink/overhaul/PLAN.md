# Folio: the AgentLink overhaul on the reader

Status: plan, written 2026-12-09 for an overnight build on the experimental branches
`exp/overhaul` (this fork) and `claude/exp-overhaul` (core agentlink). Nothing here has run on
hardware. The owner reviews the result on an Xteink X4 Pro with
[MORNING.md](MORNING.md), which the builders fill in as they go.

**The second pass replaces parts of this plan.** After the owner's first look, the screens were rebuilt
on one system ([REFINE.md](REFINE.md), branch `exp/folio-2`). REFINE.md §3 replaces §6 (the design
system) and its §6 replaces the screens of §7 here; its §7 replaces the budgets of §11 where they
differ. What else the second pass changed is listed under §6 and §7 below. This plan keeps the
model, the interaction, the architecture, the protocol and the rules for builders.

The first version of AgentLink on the reader is described in [../MVP.md](../MVP.md) and
[../PLAN.md](../PLAN.md). Folio replaces its screens and adds to its data, and keeps its link, its
pairing, its keyboard, its firmware update and its drain log as they are.

## 0. How to read this

| You are | Read |
| --- | --- |
| The owner | §1, §3, §7 (the screens), §8, then [MORNING.md](MORNING.md) |
| A builder | §2, §5, §6, the parts of §7 your stream names, §9, §11, your stream in §12, and all of §13 |
| A reviewer of the protocol | §10 |

Words used here: **Pulse** is what the reader shows while you read a book. **Deck** is the agents'
home screen. **Focus** is one agent, shown as leaves you turn. **Review** is a full-screen pager
for something you are asked to approve, or for an agent's last message. **Keys** is the keyboard,
unchanged. **Desk** is a mode of the Deck for a reader that stands on a USB cable. A **request** is
what the protocol calls an `attention`: an approval or a question that waits for you.

## 1. Vision

You are reading. Your agents are working on the PC. The reader should tell you three things
without making you stop: whether anything needs you, what the agents are doing, and what it costs.
It should let you answer in one hold of a finger, and when the answer deserves a look it should
show you the thing itself: the diff, the plan, the whole command, as pages you turn with the side
keys.

Folio is built on that. A few marks in the corner of the page carry the state of every agent, and
they change only when you turn the page, so they cost the panel nothing. A request brings a banner
and one soft pulse of the frontlight. The Deck opens in about half a second with the agent that
needs you already opened up, the others as one-line spines under it, and your plan usage as two
bars at the foot. One tap opens Focus, where a request can be answered at once or read first.
Review is where the reader does something a watch or a phone notification cannot: it is an e-ink
page, and a 60-line diff reads well on it.

Words are kept for names, numbers and content. Everything else is a glyph, a rule or a bar, and
one Legend page explains them all.

## 2. Principles

1. **Glyph first.** Text appears only where it is the content: a project's name, a number, a
   command, a diff, a message. A state, an action, a tool, a mode or a link is a glyph. Every glyph
   is on the Legend page with one word.
2. **Rule, not fill.** The screen is white with black rules: 2 px hairlines, 4 px rules, a 6 px
   frame for the one thing that needs you. Black fill is kept for the primary action and for small
   badges. A page stays under about 12% ink, so a fast refresh moves few pixels and leaves little
   to ghost. Hatching means "not live" and nothing else. There is no grey.
3. **Stable geometry.** Rails, rows and bars sit at fixed places with fixed sizes. When content
   changes, only its own pixels change. Nothing reflows because a name got longer.
4. **Pages, not scroll.** The two side keys mean "previous and next page of what is in front of
   me" on every screen: spines on the Deck, leaves in Focus, pages in Review.
5. **Hold to commit.** Anything that lets an agent go on, types into its terminal or stops it
   takes a hold: 1 s to allow, answer, send a reply, stop or run again, 1.5 s to save a standing
   rule. A tap can look, deny, hand the request back to the PC, or change how you are told (bell,
   snooze). The daemon enforces the floors for the holds that matter, so a bug on the reader
   cannot approve by accident.
6. **Unknown is never zero.** A figure the reader does not have, or no longer trusts, is drawn as
   nothing or as a dash over an empty track.
7. **Repaint only for urgency.** A screen repaints by itself only when what needs you changes, and
   then at most once every 3 s. Everything else waits for the next repaint or the next touch.
8. **Fast open.** Agent screens open with a fast refresh and share one ghost-clearing cadence,
   instead of each opening with a 1.7 s half refresh.
9. **Nothing periodic on battery.** No timer fetches, polls or repaints while the reader runs on
   its cell. Fetches happen when you open or turn something.
10. **The reader proposes, the daemon decides.** Every action is a `cmd` the daemon checks. The
    reader never keeps a secret, never runs anything and never decides what an answer means.

## 3. What exists today and what changes

| Area | Today (MVP) | Folio |
| --- | --- | --- |
| While reading | A black banner 2 s after a request; a dot once it is swiped away; a white banner for a finished turn | The banner redrawn as a framed card, pips for every active agent, one frontlight pulse (Pulse, §7.1) |
| Home | Tiles two across: state glyph, name, age | The Deck: a hero card that shows the content, one-line spines, a usage dock (§7.2) |
| One agent | Three step tiles and a message card | Focus with three leaves: Request, Now, Trail (§7.5 to §7.8) |
| Approving an edit | The file's path, nothing else | The diff, with added and removed line counts, read in Review (§7.9, §10) |
| Approving a plan | The raw JSON of the tool call | The plan as prose pages |
| A long command | 160 bytes, then paging inside a small box | The whole text in Review |
| What the agent says it is doing | Not shown | The agent's own one-line note beside the request, marked as the agent's |
| Plan usage | Not shown | Two bars: 5-hour window and week, with reset time and run-out warning (§7.2, §7.3) |
| The work so far | The last three steps, guessed on the reader | The daemon's graph: up to 64 calls with sub-agents (§7.8) |
| Shown per agent | Project, state, age, summary, last message | Also model, mode, branch, pull request, context fill, turn figures, job estimate and exit, queued message |
| Actions | Allow, always, deny, on PC, pick a reply, answer questions, type | Also stop, snooze, notify when done, drop a queued message, rerun a job, send a suggested reply |
| Waiting requests held | 2 | 4 |
| Sessions held | 8 | 12 |
| Opening a screen | About 1.8 s (half refresh) | About 0.6 s (fast refresh) |
| A reader on the desk | Sleeps like any other | Desk mode: a live board while on a USB host |
| Protocol | 0.29 | 0.30: review bodies and notes (§10) |

Kept as they are: the link (USB and BLE), pairing and its screen, the keyboard with swipe typing
and quick-reply tiles, firmware update, the drain log, the 80 MHz idle, the panel power-down, the
rule that the reader stays awake only while a request waits, and every serial test hook.

## 4. The model

```
                    a book page
                +-----------------+        Pulse: pips, banner, glow
                |  .  .  .   o o *|  <---  (drawn by the page's own paints)
                |  text           |
                +--------+--------+
            tap banner   |      Home > Agents
          +--------------+-----------------+
          v                                v
   +-------------+   tap a card     +-------------+   tap dock    +---------+
   |   Focus     | <--------------- |    Deck     | ------------> | Gauges  |
   | Request leaf|                  | hero        |   tap [::]    +---------+
   | Now leaf    |   swipe up/down  | spines      | ------------> | Legend  |
   | Trail leaf  |   = next agent   | usage dock  |               +---------+
   +------+------+                  +-------------+
          | tap content / message
          v
   +-------------+        +-------------+
   |   Review    |        |    Keys     |   (from Now, or from a message's last page)
   | diff / plan |        +-------------+
   | command     |
   | message     |
   +-------------+
```

The class names of the MVP stay, so the files that are shared with upstream change by a few lines
at most:

| Folio | Class (activity name) | File |
| --- | --- | --- |
| Deck | `AgentsActivity` ("Agents") | `src/activities/agentlink/AgentsActivity.*` |
| Focus | `AgentDetailActivity` ("AgentDetail") | `src/activities/agentlink/AgentDetailActivity.*` |
| Review | `AgentMessageActivity` ("AgentMessage") | `src/activities/agentlink/AgentMessageActivity.*` |
| Pulse | `agentbanner` | `src/activities/agentlink/AgentBanner.*`, `src/agentlink/AgentGlow.*` |
| Gauges | `AgentGaugesActivity` ("AgentGauges") | new |
| Legend | `AgentLegendActivity` ("AgentLegend") | new |
| Keys | `AgentKeysActivity` | unchanged |

An activity whose name starts with "Agent" counts as an agent screen
(`ActivityManager::isForegroundAgentScreen()`), which the banner logic relies on.

## 5. Interaction model

Inputs on the X4 Pro: the touch panel (tap, hold, four swipes, the back swipe from the left edge),
the two side keys, the capacitive Home key and the Power key. Boards with front buttons keep
working through the same mapped buttons (`MappedInputManager::Button`).

| Input | Deck | Focus | Review | A book (Pulse) |
| --- | --- | --- | --- | --- |
| Tap | Hero or spine: open that agent. Dock: Gauges. Legend mark: Legend. Pin: Desk on or off | A leaf tab: that leaf. A button: its action. The content box or the message card: Review. The count pill: the next waiting request | Right two thirds: next page. Left third: previous page | Banner: open it. Pips with a waiting request: open it |
| Side keys (up / down) | Previous / next page of spines | Previous / next leaf | Previous / next page | The book's own page turn |
| Swipe left / right | | Next / previous leaf | Next / previous page | On the banner: hide it |
| Swipe up / down | Next / previous page of spines | Next / previous agent, in Deck order | | |
| Back key, back mark, swipe from the left edge | Leave | Back to where it was opened from | Back | |
| Hold 1 s | | Allow, send answers, stop, a suggested reply, rerun | Allow, on the last page | |
| Hold 1.5 s | | Always (save the standing rule) | | |
| Confirm (button boards) | Open the hero | The primary button; held, its hold | Next page | Open the banner |

Rules that hold everywhere:

- **A hold is armed, then released.** The finger goes down on the button; nothing is painted. When
  the hold time is reached the button is armed: on a board with a vibration motor it buzzes; on the
  X4 Pro, which has none, the frontlight ticks once (if Glow is on) and the button repaints
  inverted. Lifting the finger on the button sends the command. Sliding off, or lifting early,
  sends nothing. The first early lift inverts the hold mark and says "Hold to confirm" (one
  repaint).
- **After an answer** the next waiting request opens, from any agent. When none waits, the screen
  closes and you are back where you came from. An accepted answer paints nothing of its own.
- **A refused command** shows a cross on its button and the daemon's short reason under the action
  block for 1.5 s, in one repaint.
- **Nothing navigates during a hold.**
- **Link lost:** every agent screen keeps its last content under hatching, and nothing on it acts.

## 6. Design system

> **Replaced by [REFINE.md](REFINE.md) §3.** What the second pass changed: the 8 px grid with a 16 px
> margin and three indents (64, 112, 160); three type sizes, Read, Label and Fine (Title and Tiny are
> gone from Folio, and `agentui::Font` has six values); a 2 px line and its 4 px double (6 px and 3 px
> lines are gone); one radius, 6 px; frames only on cells, option rows and the sheet; hatch only for
> the lost band and a gauge's tail; Kit II's sixteen parts in `Parts.h` (the first Kit, `Kit.h`, its
> cards, buttons in five styles, chips, pills, tabs, ribbon and spine, is gone); the house-line glyphs
> at 24, 32 and 48 px with the states also at 16 (the 20, 28, 36, 44 and 52 px sizes and the sixth
> state glyph, the question, are gone; a waiting question is the Wait state); the refresh policy of
> §6.5 is unchanged. The text of §6 below is the first pass's, kept for its reasons.

### 6.1 Geometry

The screen is 480 x 800 in portrait. The bezel covers a little of each edge, so everything is laid
out inside `agentscreens::screenArea()`: on the X4 Pro about x 7, y 9, 466 wide, 788 high. Layout
code takes that box as its input and never assumes the numbers; the numbers below are for that box.

| Token | Value | Use |
| --- | --- | --- |
| `GRID` | 8 | every position and size is a multiple of 4, most of 8 |
| `PAD` | 12 | inside a card, left and right of a row |
| `GAP` | 8 | between blocks |
| `RAIL_H` | 56 | the top rail of every agent screen |
| `TABS_H` | 56 | the leaf tabs in Focus |
| `HERO_H` / `HERO_TALL_H` | 280 / 424 | the Deck's hero card with 5 spines / with 3 |
| `HERO_HEAD_H` / `HERO_META_H` | 56 / 44 | the hero's first and last row |
| `SPINE_H` | 72 | one agent on the Deck |
| `STRIP_H` | 12 | page dots between the spines and the dock |
| `DOCK_H` | 64 | the usage dock |
| `BTN_PRIMARY_H` | 96 | allow, deny, send |
| `BTN_SECOND_H` | 72 | always |
| `BTN_QUIET_H` | 64 | on PC, review |
| `BAR_H` | 80 | the action bar in the Now leaf (buttons 72) |
| `BANNER_H` | 56 | the banner over a page |
| `PIP` / `PIP_GAP` | 12 / 6 | the marks on a page |
| `R_CARD` / `R_BTN` / `R_CHIP` | 12 / 10 / 8 | corner radii |
| `W_HAIR` / `W_RULE` / `W_HEAVY` | 2 / 4 / 6 | stroke weights |
| `TOUCH_MIN` | 56 | the smallest side of anything you can tap |

The Deck adds up exactly: 56 + 8 + 280 + 8 + 5 x 72 + 12 + 64 = 788, and with the tall hero
56 + 8 + 424 + 8 + 3 x 72 + 12 + 64 = 788. Focus leaves have 788 - 56 - 56 = 676 px under the tabs.

### 6.2 Type

Seven built-in fonts are in the image already; Folio adds none. They are rasterised at 150 DPI,
so they are larger than their point sizes suggest. Layout uses the line heights below.

| Role | Font | Line height | Ascent | Letters in 440 px | Use |
| --- | --- | --- | --- | --- | --- |
| `Title` | Noto Sans 16 bold (`NOTOSANS_16_FONT_ID`) | 45 | 36 | about 22 | an agent's name |
| `Body` | Noto Sans 14 (`NOTOSANS_14_FONT_ID`) | 40 | 32 | about 27 | prose: a message, a plan, a question |
| `BodyBold` | the same, bold | 40 | 32 | | |
| `Label` | Ubuntu Sans 12 (`UI_12_FONT_ID`) | 30 | 24 | about 32 | titles of requests, figures, short lines |
| `LabelBold` | the same, bold | 30 | 24 | | |
| `Code` | Ubuntu Sans 10 (`UI_10_FONT_ID`) | 25 | 20 | about 39 | commands, diffs, paths |
| `CodeBold` | the same, bold | 25 | 20 | | added lines of a diff |
| `Tiny` | Ubuntu 8 (`SMALL_FONT_ID`) | 20 | 16 | about 49 | units, line numbers, the model's name |

There is no monospaced font. A diff does not need columns to line up: each line carries its mark in
a gutter, and its indentation is drawn as space (§7.9).

Text that does not fit is cut, never shrunk: names in the middle ("crossp…agentlink"), paths at
the start ("…/src/link/Model.cpp"), everything else at the end. The cut always falls on a
character boundary.

### 6.3 Components

All of them are drawn by `lib/AgentUi` (§9.1) through one small canvas interface, so the same code
draws on the panel and into a picture on the PC.

| Component | Looks like | Notes |
| --- | --- | --- |
| Rail | Back mark, then a title or the link mark, then marks and the battery at the right; a 2 px rule under it | 56 px. The back mark's touch box is 64 x 56 |
| Battery | A 26 x 14 outline with a nub, filled in quarters | Quarters, so it changes rarely |
| Card | A rounded frame, radius 12 | 2 px normally, 4 px for the hero, 6 px plus a black corner tab when it needs you |
| Button: primary | Black fill, white glyph | Allow, send. Armed: white fill, 6 px frame, the glyph in black |
| Button: outline | 4 px frame, black glyph | Deny |
| Button: quiet | 2 px frame, black glyph | On PC, review, the Now leaf's bar |
| Button: off | 2 px frame, hatched | An action that is not possible now |
| Bar | A 2 px track, filled from the left; an optional pace tick above; an optional hatched tail | Usage, context, a job's progress. Empty track with a dash when unknown |
| Chip | A glyph and a short figure, no frame | "+12", "-3", "3 files", "1h05" |
| Pill | A rounded 2 px frame with a figure | "1/3" waiting requests |
| Tabs | Equal cells with one glyph each; the active one has a 6 px rule under it | Focus leaves |
| Page dots | 12 px dots, the current one filled; "3 / 9" above 7 pages | Review, Legend |
| Ribbon | The newest calls as 28 px glyphs on a rule, sub-agent calls smaller and raised | The Deck's hero, the Now leaf |
| Hatch | 45 degree lines every 8 px | Link lost; an action that is off |
| Side tabs | Two black tabs at the side keys | Shown where the side keys page |

### 6.4 Glyphs

Glyphs are 1-bit masks made by `scripts/gen_agent_glyphs.py` from shapes on a 24-unit grid, in the
pixel sizes each screen needs. A mask costs `ceil(px / 8) * px` bytes (60 B at 20 px, 112 B at 28,
180 B at 36), and a size nobody draws is dropped by the linker. Names are `<shape><px>` in
`namespace agentglyph`, for example `agentglyph::wait36`.

Shapes that exist today and stay (some in new sizes): `wait`, `work`, `done`, `error`, `idle`,
`question`, `edit`, `run`, `read`, `search`, `web`, `other`, `tests`, `check`, `cross`, `always`,
`monitor`, `monitor_off`, `monitor_ok`, `monitor_off_thin`, `back`, `next`, `spark`, `bt`,
`bubble`, `keyboard`, `send`, `stop`, `bolt`, `hourglass`, `update`, and the keyboard's and the
pairing screen's own.

New shapes (23). The drawing hints are on the 24-unit grid; the builder may adjust them, and the
Legend preview is where they are judged.

| Shape | Meaning | Hint |
| --- | --- | --- |
| `agent` | A call to a sub-agent | One disc at the left joined to two discs at the right (a fork) |
| `plan` | Planning, plan mode | Three short rows, each a small box and a line; the first box ticked |
| `git` | A git or gh call; a branch | A vertical line with a disc at each end and a branch curving off to a third disc |
| `mcp` | A call to an MCP tool | A plug: a rounded body, two prongs up, a cord down |
| `trail` | The Trail leaf | Four discs on a line that bends once, the last one a ring |
| `eye` | Review | An almond outline with a disc |
| `bell` | Notify when done, off | A bell outline with a clapper |
| `bell_on` | Notify when done, on | The same, filled |
| `snooze` | Snooze | A crescent |
| `pin` | Desk mode, off | A pin outline, slanted |
| `pin_on` | Desk mode, on | The same, filled |
| `rerun` | Run again; a window's reset | Three quarters of a ring with an arrow head |
| `queue` | A message waits to be typed | Three stacked lines with an arrow into the top one |
| `legend` | The Legend page | Four small squares in a square |
| `pr` | A pull request | Two discs on a line and an arrow joining a third from the side |
| `files` | Files changed | Two sheets, one behind the other |
| `clock` | A time of day | A ring with two hands |
| `warn` | Runs out early; bypass mode | A triangle with a bar and a dot |
| `plug` | Linked by USB | A cable plug seen from the side |
| `folder` | Where a rule is saved; the project | A folder outline |
| `bot` | An agent that is not the spark's | A rounded head with two eyes and an antenna |
| `diff` | A diff to review | A plus above a minus |
| `accept` | Accept-edits mode | Two chevrons pointing right |

Which glyph means what:

| Group | Glyph | Sizes (px) |
| --- | --- | --- |
| State: needs you (approval) / asks a question | `wait` / `question` | 52, 44, 36, 28 |
| State: working, done, error, idle | `work`, `done`, `error`, `idle` | 52, 44, 36, 28 |
| Call kinds, in the daemon's order 0 to 11 | `other`, `read`, `edit`, `run`, `search`, `web`, `agent`, `question`, `plan`, `git`, `tests`, `mcp` | 36, 28, 20 |
| Answers | `check`, `cross` | 44, 20 |
| | `always` | 36 |
| Quiet actions | `monitor`, `eye`, `keyboard`, `stop`, `bell`, `bell_on`, `snooze`, `rerun`, `queue` | 36 |
| Rail marks | `back`, `plug`, `bt`, `monitor_off`, `pin`, `pin_on`, `legend`, `spark`, `bot`, `run` (a job) | 28 |
| Leaf tabs | `wait`, the state glyph, `trail` | 28 |
| Small marks | `git` (branch), `pr`, `files`, `clock`, `hourglass`, `rerun` (reset), `warn`, `folder`, `spark`, `bot`, `bubble`, `diff`, `eye`, `tests`, `plan`, `accept`, `bolt` | 20 |
| Banner | `wait`, `done`, `error`, `next` | 28 |

Mode marks: plan mode is `plan20`, accept-edits is `accept20`, auto and don't-ask are `bolt20`,
bypass is `warn20`. The default mode shows nothing.

### 6.5 Refresh policy

- **Modes.** `FAST_REFRESH` (about 0.5 s, differential) for everything; `HALF_REFRESH` (1.7 s) to
  clear ghosting. No screen asks for a full refresh.
- **One cadence.** `agentscreens::nextRefresh()` loses its per-screen counter. All agent screens
  share one counter: a half refresh every N paints, N being the reader's "Refresh frequency"
  setting (default 15). A screen's first paint is a fast one like any other. This is what upstream's
  Home screen and reader menus already do on this panel.
- **One switch.** `agentscreens::OPEN_CLEAN` (a `constexpr bool`, false) restores a half refresh
  on each screen's first paint, in case fast opens ghost on the owner's unit.
- **Self-repaints.** `agentlink::RepaintGate` stays: a screen hashes what is urgent and what is
  everything, repaints by itself for an urgent change at most every 3 s, and lets the rest ride
  along. Each screen's urgent set is in §7 and §11.1.
- **Results fold.** A command waits up to 300 ms for its result so that an answer costs one repaint.
- **No animation.** Nothing ticks or pulses on the panel. Focus repaints a request's countdown
  when it steps as drawn (hours from a day, then minutes, then 15 s in the last minute); elsewhere a countdown shows the
  time left when it was painted.

## 7. Screens

> **Replaced by [REFINE.md](REFINE.md) §6.** What the second pass changed: Home at a glance (Blot, the
> lead, one pip an agent, the book, a dock); the Deck as a lead and rows with no hero, spines or cards;
> Gauges with one gauge part; Focus with page dots for its three pages (no tabs), a bar of three cells
> (Deny or Dismiss left, More, Allow or Send right, held) and the More sheet holding Always allow,
> Answer on the PC, Read it all, Open on the PC, Notify, Snooze and Run again; Details with four tag
> lines and the map (no ribbon, chips or meta line); Review with Focus's bar on its last page; Pulse
> as a running head of 32 px (no card, pill or chevron); the Legend as one column of 24 px glyphs and
> phrases; the Colophon in the three type sizes with Blot asleep; the keyboard, tiles, pairing and
> update screens on the head part and the tokens. The mockups below are the first pass's.

The mockups are 58 columns wide, 8 px a column. They are not to scale from top to bottom: the
notes at the right give the real heights. They show layout and content, not pixels; the pictures
the builders render (§9.3) are the closer view. Glyphs are written as short tags:

```
(!) needs you    (?) asks    (~) working    (v) done    (x) failed    ( ) idle
[>_] run   [ed] edit   [rd] read   [sr] search   [wb] web   [ag] sub-agent
[pl] plan  [gt] git    [ts] tests  [mc] mcp      [..] other
[v] allow  [x] deny    [vv] always [pc] on the PC   [eye] review   [kb] keyboard
[st] stop  [bl] bell   [zz] snooze [rr] run again   [send] send    [qu] queued
[*] the agent's mark   [br] branch   [pr] pull request   [fi] files   [fo] folder
[hg] time left   [rs] resets in   [ck] clock   [/!] warning   [bu] message
[usb] [bt] [pc/] the link: USB, Bluetooth, lost   [pin] desk   [::] legend
[tr] trail   [diff] a diff   [#=] battery   <  back   >  opens
[####--] a bar    ^ the pace tick    //// hatching: not live, or off
pips:  *  needs you    c  working    o  finished, not seen    x  failed
```

Project names (`webapp`, `firmware`, `infra`, `notes`, `api`, `docs`), `<pc>` and `<model>` stand
for what the daemon sends.

### 7.1 Pulse: what a book page shows

Pulse is drawn by `agentbanner::draw()`, which the EPUB reader calls at the end of each page
render, as today. It has three parts.

**Pips.** A row of up to six 12 px marks in the top right corner of the page, one per agent that
is active or wants a look, in Deck order:

```
+----------------------------------------------------------+
|                                              c  c  o  x  |  pips: 12 px, top right
|  It was the best of times, it was the worst of times,    |
|  it was the age of wisdom, it was the age of             |
|  foolishness, it was the epoch of belief, it was the     |
|  epoch of incredulity, it was the season of Light, it    |
|  was the season of Darkness, it was the spring of hope,  |
|  ...                                                     |
+----------------------------------------------------------+
```

| Mark | Drawn as | Shown for |
| --- | --- | --- |
| needs you | a filled disc | a session with a waiting request (its banner was swiped away, or has not come up yet) |
| failed | a cross | a session in error that has not been seen |
| finished | a ring with a dot | a session that is done and has not been seen |
| working | a ring, right half filled | a session that is starting or working |

Idle, ended and seen sessions show nothing, so a quiet PC leaves the page clean. A seventh agent
turns the sixth mark into a plus. The marks sit on a white patch 4 px larger than the row, like
today's dot.

Pips never ask for a repaint. `agentbanner::poll()` keeps their state current and the next page
turn draws it. They are display only, with one exception kept from today: when a needs-you mark
shows, a tap on the corner opens that request. A snoozed session shows no mark until its snooze
ends.

**Banner.** One banner at a time, over the top lines, 56 px high, with today's rules: it appears
2 s after the request (the daemon's own window for a user who is at the terminal), not at all for
a hushed one, a request goes before a finish, a tap opens it, a sideways swipe hides it. What
changes is how it looks:

```
+----------------------------------------------------------+
| +======================================================+ |
| |###|  webapp                          [>_]   +1    >  | |  banner 56, 4 px frame
| |#!#|                                                  | |
| +======================================================+ |
|  epoch of incredulity, it was the season of Light, it    |
|  was the season of Darkness, it was the spring of hope,  |
|  ...                                                     |
+----------------------------------------------------------+
```

A request: a white card with a 4 px frame, a black tab at the left with the white "!", the
project's name in `Title`, the glyph of what is asked, a "+1" pill when more requests wait, and
the open mark. No title text.

```
+----------------------------------------------------------+
| +------------------------------------------------------+ |
| | (v)  infra            [fi]3  +40 -12  [ts]v       >  | |  2 px frame
| |                                                      | |
| +------------------------------------------------------+ |
|  epoch of incredulity, it was the season of Light, it    |
|  ...                                                     |
+----------------------------------------------------------+
```

A finished turn: a 2 px frame, the done glyph, the name and the turn's figures (files, lines added
and removed, tests). A failed turn: a 4 px frame and the error glyph. While a banner shows, the
pips are not drawn; the banner's pill carries the count.

**Glow.** One pulse of the frontlight when something needs you, so that a reader lying beside the
keyboard is noticed without a sound. `src/agentlink/AgentGlow.*` runs a small state machine from
the service tick, whatever screen is in front:

| Event | Pulse |
| --- | --- |
| A request becomes due (the same 2 s rule as the banner; never for a hushed or snoozed one) | two short pulses |
| A turn finishes and the banner rules would show it; only with Glow set to 2 | one long pulse (300 ms) |
| A hold is armed (§5) | one tick (80 ms) |

A pulse with the light on raises the brightness by 35 points (lowers it above 60) for 150 ms and
puts it back. With the light off it turns the light on at 25% for 150 ms and off again. If the
user changes the light during a pulse, the pulse ends and restores nothing. Nothing is written to
the settings. The daemon's alert mode silent and its quiet hours (`cfg.alert`, `cfg.quiet_until`)
switch Glow off, as they switch the watch's buzz off.

Settings, kept in NVS namespace `alink`: `pips` (1 on, 0 off; default 1) and `glow` (0 off,
1 requests, 2 requests and finishes; default 1). Set with `CMD:ALINK PIPS 0|1` and
`CMD:ALINK GLOW 0|1|2`, and on the Legend's last page (§7.4).

### 7.2 Deck

```
+----------------------------------------------------------+
| <    [usb] <pc>                      [pin]  [::]   [#=]  |  rail 56
|                                                          |
|----------------------------------------------------------|
|##=======================================================+|  hero 280: 6 px frame,
|#!#  (!) webapp                            [*]       2m  ||    black corner tab
|##+                                                      ||    head 56
||   [>_] Run shell command                               ||
||   [*] Build, then run the unit tests once              ||    the agent's note
||   npm run build && npm test -- --watch=false \         ||
||     --reporter=dot --bail                              ||    body 172
||                                                        ||
||                                            [hg] 48s    ||
||  ----------------------------------------------------  ||
||   <model>  [pl]  [br] feat/login  [pr]128  [####--] 62 ||    meta 44
|+========================================================+|
|  (~) firmware                                      14m   |  spine 72
|      [ed] [>_] [rd]                          [###---]    |
|----------------------------------------------------------|
|  (v) infra                                          1h   |
|      [fi]3  +40 -12  [ts]v                   [##----]    |
|----------------------------------------------------------|
|  (x) notes                                          3h   |
|      [>_] 1                                  [#-----]    |
|----------------------------------------------------------|
|  (?) api                                            5m   |
|      Which port should the server use?       [####--]    |
|----------------------------------------------------------|
|  ( ) docs                                           2d   |
|                                                          |
|----------------------------------------------------------|
|                         o  O  o                          |  strip 12: page dots
|  5h [###########^-----------]  42%    [rs] 2h10          |  dock 64
|  wk [####----^--------------]  18%    [rs] 3d5h          |
+----------------------------------------------------------+
```

**Rail.** Back; the link mark (`plug`, `bt`, or `monitor_off` when the link is down) and the PC's
name in `Label`; the desk pin, only while a USB host is on the cable (§7.11); the legend mark; the
battery. There is no "Agents" title.

**Hero.** The first session of `Model::ordered()` (needs you, failed, working, done, idle) is
drawn large. With five or more sessions the hero is 280 px and five spines follow; with four or
fewer it is 424 px and three spines follow. Its frame says how urgent it is: 6 px and a black
corner tab with the white "!" when it waits for you, 4 px otherwise.

- *Head, 56 px:* the state glyph at 44 px, the name in `Title` (cut in the middle), the agent's
  mark (`spark` where `agentscreens::isClaude()` says so today, `bot` for any other agent, `run`
  for a job) and the age.
- *Body, 172 px (316 px in the tall hero),* by what the session is doing:

| The session | Body |
| --- | --- |
| waits for an approval | The tool's glyph and the request's title in `LabelBold`. The agent's note with its mark, when there is one. The request's text in `Code`: 2 lines with a note, 4 without (8 and 9 in the tall hero). At the foot: `eye` and "+12 -3" when there is a diff to review; the hourglass and the seconds left at the right |
| asks a question | The question in `Body` (3 lines), then its options as pills on one line; "+2" when not all fit |
| works | The ribbon of its calls, 56 px. Its summary in `Body`, 2 lines. The current tool's name in `Code` |
| is done | The turn's figures as chips: files, lines added and removed, tests, duration. The last message's start in `Body`: 3 lines (4 in the tall hero). In the tall hero also the agent's closing question in `BodyBold`, when it asked one, and its suggested replies as pills |
| failed | The error glyph's line: a job's exit status as a chip; the summary or the last message's start |
| is idle | The last message's start, or nothing |
| is a job | The command; a bar of elapsed time against the estimate; when it ended, the exit status and the duration |

- *Meta, 44 px:* the model's name in `Tiny`; the mode's mark when it is not the default; the
  branch with its mark, cut in the middle; the pull request's number with `check20` when approved
  or `cross20` when changes are asked; a 64 x 8 context bar and its figure. Whatever is unknown is
  left out, and the rest closes up from the left; the context bar stays at the right.

The hero does not act: no allow or deny on the Deck. A tap anywhere on it opens Focus.

**Spines.** One agent per 72 px row, separated by hairlines: the state glyph at 36 px, the name in
`LabelBold`, the age at the right, and a second line that depends on the state: the tool's glyph
and the request's title for one that waits (or the start of its question), the last three calls as
20 px glyphs for one that works, the turn's chips for one that is done, the exit status for a job
that failed, nothing for an idle one. A 48 x 8 context bar sits at the right of the second line
when the figure is known. A tap opens Focus for that agent.

More agents than fit: the side keys or a vertical swipe page the spines, the hero stays, and the
12 px strip above the dock shows 8 px page dots. The side tabs are drawn only then.

**Dock.** Two rows, "5h" and "wk", each: the label in `Tiny`, a bar 250 px wide, the figure, the
reset mark and the time until the window resets ("2h10", "3d5h"). A tick above the bar marks how
much of the window has passed: a fill beyond the tick means you spend faster than the window
refills. When the daemon projects that the window runs out before it resets, the warning glyph and
the time until then replace the reset figure, and the rest of the bar is hatched.

A window is shown only while the reader's clock is set, the window has not reset, and the reading
is less than an hour old (the rule of core's GAUGES.md). Otherwise its row is an empty track with
a dash. If no usage ever arrived, the dock is empty. A tap on the dock opens Gauges.

**The tall hero and the done state:**

```
+----------------------------------------------------------+
| <    [bt] <pc>                              [::]   [#=]  |  rail 56
|                                                          |
|----------------------------------------------------------|
|+--------------------------------------------------------+|  hero 424: 4 px frame
||    (v) infra                              [*]      1h  ||
||                                                        ||
||   [fi]3   +40 -12   [ts]v   [hg] 12m                   ||    the turn's figures
||                                                        ||
||   The retry now backs off from 1 s to 30 s and gives   ||
||   up after five tries. The tests pass. I left the      ||    last message,
||   old constant in place because the worker still       ||
||   reads it ...                                         ||    up to 6 lines
||                                                        ||
||   Shall I remove the old constant too?                 ||
||   [ Yes, remove it ]  [ Keep it ]                      ||    the agent's question
||                                                        ||
||  ----------------------------------------------------  ||
||   <model>  [br] fix/retry  [pr]131 v       [##----] 31 ||
|+--------------------------------------------------------+|
|  (~) firmware                                      14m   |  3 spines
|      [ed] [>_] [rd]                          [###---]    |
|----------------------------------------------------------|
|  ( ) docs                                           2d   |
|                                                          |
|----------------------------------------------------------|
|                                                          |
|                                                          |
|----------------------------------------------------------|
|                                                          |
|  5h [###########^-----------]  42%    [rs] 2h10          |
|  wk [####################///]  91%    [/!] 1d2h          |  runs out early
+----------------------------------------------------------+
```

**Link lost.** The last content stays under hatching, the link mark is struck through, nothing is
tappable except back and the legend, and the dock's rows are empty tracks:

```
+----------------------------------------------------------+
| <    [pc/] <pc>                             [::]   [#=]  |  the link mark, struck
|----------------------------------------------------------|
|+--------------------------------------------------------+|
||/ / / / / / / / / / / / / / / / / / / / / / / / / / / / ||
||/ / (~) webapp  / / / / / / / / / / / / / / / / / / / / ||  last content, hatched
||/ / / / / / / / / / / / / / / / / / / / / / / / / / / / ||
|+--------------------------------------------------------+|
| / / (~) firmware  / / / / / / / / / / / / / / / / / / /  |
|----------------------------------------------------------|
| / / ( ) docs  / / / / / / / / / / / / / / / / / / / / /  |  nothing acts
|----------------------------------------------------------|
|  5h [---------- - ----------]                            |
|  wk [---------- - ----------]                            |  figures not trusted
+----------------------------------------------------------+
```

**No agents, never linked.** As today: linked with no sessions is the one large `monitor_ok`
glyph; never linked is the thin struck `monitor_off_thin` glyph over the line "Waiting for the PC"
(`STR_AGENTS_SEARCHING`), and the Deck keeps calling `agentlinksvc::holdPairWindow()` while it is
not linked.

**Repaints by itself for:** the link going or coming, a session appearing or leaving, a request
appearing or clearing, and the hero becoming another session. Ages, states, figures, the dock and
the order of the spines ride along. Usage arriving never repaints.

### 7.3 Gauges

```
+----------------------------------------------------------+
| <    <pc>                                          [#=]  |  rail 56
|----------------------------------------------------------|
|                                                          |
|   5h                                             42%     |  Title figures
|   [######################^---------------------------]   |
|   [rs] 2h10   [ck] 16:00                                 |  resets in / at
|                                                          |
|   wk                                             91%     |
|   [###########################################^//////]   |
|   [/!] 1d2h   [ck] Thu 09:30      [rs] 3d5h              |  runs out in / at
|                                                          |
|----------------------------------------------------------|
|   webapp        <model>              [########--] 62%    |  context, per agent
|   firmware      <model>              [#####-----] 48%    |
|   infra         <model>              [###-------] 31%    |
|   api           <model>              [#########-] 88%    |
|   notes                              [----- - --]        |
+----------------------------------------------------------+
```

Opened by a tap on the dock. Each window gets a 400 x 20 bar with its pace tick, its figure in
`Title`, and a line of marks and figures: the time until it resets and the clock time of the
reset; and, when the daemon projects a run-out, the warning glyph, the time until then and its
clock time. Under a rule, one row per agent with a known context figure, fullest first: its name,
its model and a 160 x 10 bar. It never repaints by itself; back, or a tap, leaves.

### 7.4 Legend

```
+----------------------------------------------------------+
| <    [::]                                          [#=]  |  rail 56
|----------------------------------------------------------|
|       (!)                (?)                (~)          |
|     needs you           asks              working        |  glyph 36, one word
|                                                          |
|       (v)                (x)                ( )          |
|       done              failed              idle         |
|                                                          |
|      [>_]               [ed]               [rd]          |
|       run               edit               read          |
|                                                          |
|      [sr]               [wb]               [ag]          |
|     search               web             sub-agent       |
|                                                          |
|      [pl]               [gt]               [ts]          |
|      plan                git               tests         |
|                           ...                            |
|                         O  o  o                          |  pages: side keys
+----------------------------------------------------------+
```

Opened from the Deck's rail. Every glyph Folio uses, three across, each at 36 px over one word in
`Label`, in the groups of §6.4: states, calls, actions, marks. The side keys page it. This page is
where the words live, so the other screens can go without them; its words are `tr(STR_AGENTS_…)`
strings in `lib/I18n/translations/english.yaml` (English only for now).

Its last page holds the two Pulse settings as rows that toggle on a tap: marks while reading, and
the frontlight pulse (off, requests, requests and finishes).

### 7.5 Focus: the shell

Focus shows one agent. It is `AgentDetailActivity`, opened for a session id from the Deck, from a
banner or from the keyboard's strip.

- **Rail, 56 px:** back; the agent's name in `Title`; its mark; a "1/3" pill when more than one
  request waits anywhere (a tap goes to the next one, wrapping); on the Request leaf the hourglass
  and the seconds left; the battery.
- **Tabs, 56 px:** up to three equal cells, one glyph each, the current one underlined with a 6 px
  rule: Request (`wait28`, or `question28` for a question; only while this agent has a waiting
  request), Now (the state glyph), Trail (`trail28`; only when the daemon serves graphs and the
  session is not a job).
- **Leaves:** the 676 px under the tabs.

It opens on the Request leaf when the agent has a waiting request, otherwise on Now. Opened with
`requestOnly` (from the keyboard's strip) it has no tabs and closes when its request goes, as
today. A swipe up or down moves to the next or previous agent in Deck order without leaving the
screen. After an answer the next waiting request opens, from any agent; when none waits, Focus
closes.

### 7.6 Focus: the Request leaf

```
+----------------------------------------------------------+
| <    webapp                 [*]   1/3   [hg] 48s   [#=]  |  rail 56
|----------------------------------------------------------|
|       (!)        |        (~)        |       [tr]        |  tabs 56
|  ================                                        |
|  [ed] Edit file                                          |  title 44
|  [*] Back off between retries                            |  the agent's note 30
| +------------------------------------------------------+ |
| | ...src/net/retry.rs                       +12 -3     | |  content box:
| | - - - - - - - - - - - - - - - - - - - - - - - -  41  | |
| |    fn next_delay(&self) -> Duration {                | |    the review's first
| | o      Duration::from_secs(1)                        | |
| | #      let step = self.tries.min(5);                 | |    lines; a tap opens
| | #      Duration::from_secs(1 << step)                | |
| |    }                                                 | |    Review
| | . . . . . . . . . . . . . . . . . . . . . . . .  9   | |
| |                                              [eye] > | |
| +------------------------------------------------------+ |
|  [fo] webapp   [br] feat/login                           |  context 30
|                                                          |
| +##########################+  +------------------------+ |
| |###########[v]############|  |          [x]           | |  allow (hold 1 s) 96,
| |##########################|  |                        | |
| +##########################+  +------------------------+ |    deny (tap)
| +------------------------------------------------------+ |
| | [vv]  Edit(src/net/**)                          [fo] | |  always (hold 1.5 s) 72
| +------------------------------------------------------+ |
| +--------------------------+  +------------------------+ |
| |           [pc]           |  |         [eye]          | |  on PC, review 64
| +--------------------------+  +------------------------+ |
+----------------------------------------------------------+
```

From the top:

1. **Title, 44 px.** The glyph of what is asked at 36 px and the daemon's title in `LabelBold`.
2. **Note, 30 px,** only when the daemon sent one: the agent's mark and the agent's own
   description of the call in `Label`. The mark says whose words these are. The note is a claim,
   not a fact: the content below is what would run.
3. **Content box,** as high as is left. What it shows, in this order of preference:
   - a diff to review: the reader fetches the review body when the leaf opens and draws its first
     lines exactly as Review does (§7.9), with the path and "+12 -3" on the first line;
   - a plan to review: its first lines in `Body`;
   - otherwise the request's text in `Code`, wrapped; the full text is fetched when the preview
     was cut, as today.
   When there is more than fits, the foot of the box shows `eye` and the open mark. A tap on the
   box opens Review. There is no paging inside the box.
4. **Context, 30 px.** The folder mark and the project, the branch mark and the branch, in `Tiny`.
5. **Actions,** from the bottom up, each present only when the daemon offers it (`acts`):
   - *On PC* (`monitor`, tap: hands the request to the terminal and focuses it) and *Review*
     (`eye`, tap), 64 px, quiet.
   - *Always*, 72 px, only when the request offers a standing rule: `always36`, the rule's exact
     text in `Code` and the folder mark for where it is saved. Hold 1.5 s. It allows this request
     and saves the rule, as today (`Link::approveRule`).
   - *Allow* (primary, `check44`, hold 1 s) and *Deny* (outline, `cross44`, tap), 96 px.

With a note and a rule the content box has room for 10 lines of `Code`; without them, 15.

A question, a form of several questions, and a notice to dismiss keep today's buttons, order and
actions (`rebuild()` and `activate()` in the activity), drawn with the new kit:

```
+----------------------------------------------------------+
| <    api                    [*]         [hg] 52s   [#=]  |  rail 56
|----------------------------------------------------------|
|       (?)        |        (~)        |       [tr]        |
|  ================                                        |
|  (?) Port                                                |
|                                                          |
|  Which port should the dev server use?                   |  the question, Body
|                                                          |
| +------------------------------------------------------+ |
| |  3000                                                | |  one option per row,
| |  The default; the proxy already points at it         | |
| +------------------------------------------------------+ |    72 px, description
| +######################################################+ |
| |# 8080 ###############################################| |    in Tiny; picked =
| |# Free on this machine ###############################| |
| +######################################################+ |    inverted
| +------------------------------------------------------+ |
| |  5173                                                | |
| |  What the bundler picks by itself                    | |
| +------------------------------------------------------+ |
|                                                          |
| +##########################+  +------------------------+ |
| |##########[send]##########|  |          [pc]          | |  send (hold 1 s),
| +##########################+  +------------------------+ |
|                                                          |    on PC
+----------------------------------------------------------+
```

Each option is a 72 px row with its label in `LabelBold` and its description in `Tiny`; a picked
one is inverted. Options that grant a permission still take the hold. *Send* is a primary button
with a 1 s hold.

**Repaints by itself for:** its request appearing or clearing, the review body or the full text
arriving, the result of a command, a hold becoming armed on a board without a motor, and the
countdown as it steps.

### 7.7 Focus: the Now leaf

```
+----------------------------------------------------------+
| <    firmware               [*]                    [#=]  |  rail 56
|----------------------------------------------------------|
|                  |        (~)        |       [tr]        |  no request: 2 tabs
|                    ================                      |
|   (~)   14m                           [#######---] 71%   |  state 52, age, context
|                                                          |
|   <model>   [>>]   [br] ota-delta   [pr]77 o             |  meta 44
|----------------------------------------------------------|
|    .   .                    . .                          |  ribbon 56: sub-agent
|   [rd][sr][ed][>_][ed][rd][ag]  [ed][ts][>_][ed][>_]o    |    calls raised, the
|   -----------------------------------------------------  |    running one a ring
|   Applying the patch to the second slot and              |
|   checking its hash                                      |  summary, 2 lines
|----------------------------------------------------------|
| +------------------------------------------------------+ |
| | [qu] also bump the version in the manifest ...   [x] | |  a queued message
| +------------------------------------------------------+ |
|                                                          |
|                                                          |
|                                                          |
| +--------+ +--------+ +--------+ +--------+ +--------+   |
| |  [kb]  | |  [pc]  | |  [st]  | |  [bl]  | |  [zz]  |   |  bar 80: keyboard, PC,
| +--------+ +--------+ +--------+ +--------+ +--------+   |    stop (hold), bell,
|                                                          |    snooze
+----------------------------------------------------------+
```

1. **State, 72 px.** The state glyph at 52 px, the age in `Title`, a 120 x 10 context bar with its
   figure at the right.
2. **Meta, 44 px.** As on the hero: model, mode mark, branch, pull request.
3. **Ribbon, 56 px,** while the agent works or has calls in this turn: its newest calls as 28 px
   glyphs on a rule, oldest at the left; a sub-agent's call is 20 px and sits 8 px higher; the one
   still running is a ring; a failed one carries a small cross. Without a graph from the daemon,
   the last three calls the reader saw.
4. **Summary,** two lines of `Body`, while it works.
5. **Cards,** in the space that is left, top down, each only when it applies. A card that does
   not fit is left out whole: first the queued message, then the figures, then the question; the
   message card goes last, because it is the way into Review:
   - *Queued message:* the queue mark, the start of the message you queued, and a cross that drops
     it (tap; they are your own words).
   - *Figures* of a finished turn, as chips.
   - *Message card:* the last message's start, three lines of `Body`; a tap opens Review.
   - *The agent's question* in `Body` and its suggested replies as 56 px rows. A 1 s hold on a row
     types that reply into the agent's terminal and presses Enter (`cmd type`, argument
     100 + its index).
   - *A job:* a bar of elapsed time against its estimate; when it ended, its exit status.
6. **Action bar, 80 px,** five quiet buttons 72 px high:

| Button | Glyph | Does | When |
| --- | --- | --- | --- |
| Keyboard | `keyboard36` | opens Keys for this agent | when `agentscreens::canType()` allows |
| On PC | `monitor36` | focuses its terminal (`cmd focus`) | always |
| Stop | `stop36` | interrupts the turn, after a 1 s hold (`cmd cancel`) | while it works, when the daemon types into terminals |
| Bell | `bell36` / `bell_on36` | arms or disarms "notify when done" (`cmd notify_done`) | while it works |
| Snooze | `snooze36` | no banner, pip or glow from this agent for 30 minutes (`cmd snooze`) | always |

A button that does not apply now is drawn off (hatched) and does nothing. For a job that ended,
the keyboard's place holds *Run again* (`rerun36`, 1 s hold, `cmd rerun`).

```
+----------------------------------------------------------+
| <    infra                  [*]                    [#=]  |  rail 56
|----------------------------------------------------------|
|                  |        (v)        |       [tr]        |
|                    ================                      |
|   (v)   1h                            [###-------] 31%   |
|                                                          |
|   <model>   [br] fix/retry   [pr]131 v                   |
|----------------------------------------------------------|
|   [fi]3   +40 -12   [ts]v   [hg] 12m                     |  the turn's figures
|----------------------------------------------------------|
| +------------------------------------------------------+ |
| | [bu] The retry now backs off from 1 s to 30 s and    | |  message card:
| |      gives up after five tries. The tests pass ...   | |
| |                                                    > | |    a tap opens Review
| +------------------------------------------------------+ |
|   Shall I remove the old constant too?                   |
| +------------------------------------------------------+ |
| |  Yes, remove it                                      | |  suggested replies:
| +------------------------------------------------------+ |
| +------------------------------------------------------+ |    hold 1 s types it
| |  Keep it                                             | |
| +------------------------------------------------------+ |
| +--------+ +--------+ +////////+ +--------+ +--------+   |
| |  [kb]  | |  [pc]  | |//[st]//| |  [bl]  | |  [zz]  |   |  stop is off: not
| +--------+ +--------+ +////////+ +--------+ +--------+   |    working
+----------------------------------------------------------+
```

**Repaints by itself for:** the state becoming input, done or error; the last message changing
(as today); a queued message (`qd`); the result of a command.

### 7.8 Focus: the Trail leaf

```
+----------------------------------------------------------+
| <    firmware               [*]                    [#=]  |  rail 56
|----------------------------------------------------------|
|                  |        (~)        |       [tr]        |
|                                        ================  |
|   (~)  47         +12 earlier                            |  calls this turn
|                                                          |
|  [rd]   [sr]   [rd]   [ed]   [>_]   [ed]   [rd]   [ag[   |  8 x 8 cells of 56 px,
|                                                    1     |
|  (sr)   (rd)   (rd)   [ed]   (wb)   (rd)]  [ts]x  [>_]   |    oldest first
|   1      1      1             1      1                   |
|  [ed]   [ag[   [ag[   (sr)   (rd)   [ed]   (ed)   (rd)   |  ( ) a sub-agent's call
|          1      2      1      2             2      1     |
|  (ts)]  (rd)]  [gt]   [>_]   [ed]   [ts]   [>_]o         |  [ and ] fork and merge
|   2      1                                               |
|                                                          |  x failed, o running
|                                                          |
|                                                          |
|----------------------------------------------------------|
|  [rd]9  [ed]11  [>_]8  [sr]5  [ts]3  [ag]3  [wb]1  [gt]1 |  counts by kind
+----------------------------------------------------------+
```

The turn so far as a map, from the daemon's graph (core GRAPH.md): at most the newest 64 calls,
oldest first, eight to a row in 56 px cells.

- A call of the agent itself is its kind's glyph at 28 px.
- A sub-agent's call is its glyph at 20 px inside a 36 px ring, with the lane's number (1 to 7) in
  `Tiny` under it, so the calls of one sub-agent can be followed.
- The call that starts a sub-agent carries an opening bracket on the right edge of its cell; the
  sub-agent's last call carries a closing bracket.
- A running call has a dotted ring; a failed one a small cross at its corner. A call that went
  well carries nothing.

The header shows the state glyph, the number of calls in the turn, and "+12 earlier" when the
daemon left older ones out. The footer counts the calls by kind, most frequent first.

The reader asks for the graph when the leaf opens and, after that, only when a touch repaints the
leaf and the call count has changed (at most once every 2 s). No timer runs. It never repaints by
itself.

### 7.9 Review

Review is `AgentMessageActivity`, made general. It pages one text, full screen:

| Opened from | Shows | Fetched with |
| --- | --- | --- |
| The Request leaf, a diff | the review body | `cmd review` (new, §10) |
| The Request leaf, a plan | the plan | `cmd review` |
| The Request leaf, anything else | the request's full text | `cmd detail` with the request's id |
| The Now leaf's message card, a done banner | the agent's last message | `cmd detail` with the session's id |

```
+----------------------------------------------------------+
| <    webapp        [diff]  +12 -3       [hg] 31s   [#=]  |  rail 56
|----------------------------------------------------------|
|   ...src/net/retry.rs                                    |  the path, CodeBold
|  - - - - - - - - - - - - - - - - - - - - - - - - -  41   |  hunk: rule + line no.
|     fn next_delay(&self) -> Duration {                   |
|  o      Duration::from_secs(1)                           |  removed: hollow bar,
|  #      let step = self.tries.min(5);                    |    struck through
|  #      Duration::from_secs(1 << step)                   |  added: solid bar, bold
|     }                                                    |
|  . . . . . . . . . . . . . . . . . . . . . . . . .  9    |  9 lines not shown
|  - - - - - - - - - - - - - - - - - - - - - - - - -  58   |
|     pub fn give_up(&self) -> bool {                      |
|  o      self.tries > 3                                   |
|  #      self.tries >= MAX_TRIES                          |
|     }                                                    |
|                                                          |
|                          ...                             |  27 Code lines a page
|                                                          |
|                       O  o  o  o                         |  page dots
+----------------------------------------------------------+
```

**Rail:** back; the name; the kind's glyph (`diff`, `plan`, the tool's glyph, or `bubble`); for a
diff "+12 -3"; for a request the hourglass and the seconds left, refreshed by each page turn.

**A diff** is drawn from the body's line marks (§10.3):

| Line | Drawn as |
| --- | --- |
| The first line: the path | `CodeBold`, cut at the start |
| `@ 41` a hunk | a dashed hairline with the line number in `Tiny` at the right (no number when the daemon does not know it) |
| a space: context | `Code` |
| `-` removed | a hollow 4 px bar in the gutter; `Code` with a 1 px line through it |
| `+` added | a solid 4 px bar in the gutter; `CodeBold` |
| `~ 9` left out | a dotted hairline with the count in `Tiny` |

The gutter is 16 px. Leading spaces become indentation of 5 px each, at most 80 px. A line that
wraps continues 10 px further in and keeps its bar. A page holds 27 lines of `Code`.

**The last page of a request** ends in *Allow* (hold 1 s) and *Deny*, and holds 22 lines. Reading
to the end and then deciding is the point of Review; whoever wants to decide at once does it on
the Request leaf. Always, on PC and the other actions stay on the leaf.

```
+----------------------------------------------------------+
| <    webapp        [diff]  +12 -3       [hg] 12s   [#=]  |  the last page
|----------------------------------------------------------|
|  - - - - - - - - - - - - - - - - - - - - - - - - -  112  |
|     #[test]                                              |
|  #  fn backs_off() {                                     |
|  #      let r = Retry::new();                            |
|  #      assert_eq!(r.next_delay().as_secs(), 1);         |
|  #  }                                                    |
|                                                          |
|                                                          |
| +##########################+  +------------------------+ |
| |###########[v]############|  |          [x]           | |  allow (hold 1 s),
| |##########################|  |                        | |
| +##########################+  +------------------------+ |    deny
|                       o  o  o  O                         |
+----------------------------------------------------------+
```

**A plan and a message** are prose in `Body`, 16 lines a page (14 on a last page with buttons):

```
+----------------------------------------------------------+
| <    api           [pl]                 [hg] 44s   [#=]  |  rail 56
|----------------------------------------------------------|
|                                                          |
|   Move the session store to SQLite                       |  prose in Body,
|                                                          |
|   1. Add a migrations folder and the first               |    16 lines a page
|      schema: sessions, tokens.                           |
|   2. Replace the JSON file store behind the              |
|      same trait.                                         |
|   3. Run the old tests against both stores.              |
|   4. Remove the JSON store once they pass.               |
|                                                          |
|   Not in this change: the cache, the admin page.         |
|                                                          |
|                         O  o                             |
+----------------------------------------------------------+
```

**A last message** ends, as today, in the keyboard and on-PC buttons:

```
+----------------------------------------------------------+
| <    infra         [bu]                            [#=]  |  a last message
|----------------------------------------------------------|
|                                                          |
|   ... old constant in place because the worker           |
|   still reads it.                                        |
|                                                          |
|   Shall I remove the old constant too?                   |
|                                                          |
|                                                          |
| +--------------------------+  +------------------------+ |
| |           [kb]           |  |          [pc]          | |  the last page: reply
| +--------------------------+  +------------------------+ |
|                       o  o  O                            |
+----------------------------------------------------------+
```

**Opening.** The text is fetched once, whole (at most 4096 bytes), before the first paint: Review
waits up to 700 ms for it, as the message reader does today, so a quick link costs one paint. A
slower one paints the rail and an hourglass and repaints once when the text is in. After that,
paging needs no link.

**The answer window.** A request waits on the reader for the daemon's answer window (60 s unless
`~/.agentlink/answer_window` says otherwise, up to 300 s). If it ends while you read, or the
request is answered at the PC, the request leaves the reader: the buttons on the last page are
drawn off, the rail's hourglass becomes the PC mark, and the text stays readable. Extending the
window while Review is open is in §16.

**Repaints by itself for:** the text arriving, once; its request clearing.

### 7.10 Keys

The keyboard, its swipe typing and its quick-reply tiles are unchanged. Its strip's needs-you disc
still opens the request (Focus with `requestOnly`).

### 7.11 Desk mode

A reader standing on a USB cable beside the monitor can be a live board. While a USB host is on
the cable the Deck's dock shows a pin (the rail's, before the second pass). Tapped, it is underlined
and Desk mode is on; the choice is kept in NVS (`alink` / `desk`). While Desk mode is on, a USB host
is present and the Deck is in front:

- the reader does not go to sleep (`preventAutoSleep()`);
- the Deck's rows are one line (REFINE.md 6.3);
- the Deck also repaints for changes that are not urgent, at most every 5 minutes
  (`COSMETIC_REPAINT_MS`), and only for what `deskHash()` sees: a state, a name, the lead's lines,
  a usage bar by 5% steps. It holds no clock, so a quiet desk is not repainted at all. (The first
  pass said once a minute; the code's floor was always 5 minutes. The second pass's Deck draws no
  calls, so the graph is no longer asked for.)

Unplugged, or with another screen in front, none of this applies: on its cell the reader behaves
exactly as without Desk mode. The panel still powers down 30 s after its last frame.

## 8. Features

What the owner gains, where its data comes from, and which stream builds it (§12).

| # | Feature | What you get | Data | Streams |
| --- | --- | --- | --- | --- |
| 1 | Review an edit | The diff of what the agent wants to change, with line counts, before you allow it | attention `rv`, `rl`, `la`, `lr`; `cmd review` (new, 0.30) | S2 S3 S5 S6 |
| 2 | Review a plan | The plan as prose pages instead of raw JSON | the same, `rv` = plan | S2 S3 S5 S6 |
| 3 | The agent's note | What the agent says the call is for, beside the request | attention `note` (new, 0.30) | S2 S3 S6 |
| 4 | Long commands in full | Up to 4096 bytes, full screen, properly paged | `cmd detail` (0.11) | S5 |
| 5 | Usage | The 5-hour and weekly windows: used, pace, reset, run-out | `usage` (0.10) | S3 S4 |
| 6 | Context fill | A bar per agent | session `ctx` (0.10) | S3 S4 S7 |
| 7 | Model, mode, branch, pull request | On the hero and the Now leaf | session `mdl`, `pm`, `br`, `pr`, `prs` | S3 S4 S7 |
| 8 | Trail | The turn's calls with sub-agents | `graph`, `cmd graph` (0.22) | S3 S7 |
| 9 | Turn figures | Files, lines added and removed, tests, duration | session `fc`, `la`, `lr`, `tp`, `dur` (0.14) | S3 S4 S7 |
| 10 | Stop | Interrupt a running turn with a hold | `cmd cancel` | S3 S7 |
| 11 | Notify when done | Arm one agent for a finish banner and pulse | `cmd notify_done`, session `ntf` | S3 S7 |
| 12 | Snooze | 30 minutes without marks from one agent | `cmd snooze`, session `snz` | S3 S7 S8 |
| 13 | Suggested replies | One hold types the agent's own suggested answer | session `q`, `rp`; `cmd type` with 100 + index | S3 S7 |
| 14 | Queued message | See it, drop it | session `qd`; `cmd unqueue` (0.17) | S3 S7 |
| 15 | Jobs | Estimate bar, exit status, run again | session `eta`, `exit`; `cmd rerun` (0.9) | S3 S7 |
| 16 | Pips | Every agent's state in the corner of the page, free of refreshes | the model | S8 |
| 17 | Glow | A frontlight pulse for a request | the model, `cfg.alert`, `cfg.quiet_until`, `cfg.done_buzz` | S3 S8 |
| 18 | Desk mode | A live board on a USB cable | the model | S8 |
| 19 | Legend | Every glyph, one word each | none | S1 S4 |
| 20 | Fast open | Screens appear in about 0.6 s | none | S1 S4 S5 S6 |
| 21 | More at once | 4 waiting requests and 12 sessions held | the model | S3 |
| 22 | A hold you can feel | The light ticks and the button inverts when a hold is armed | none | S6 S8 |

Everything except rows 1 to 3 uses data the daemon already has and already sends to the watch. The
reader only had to ask for it (two feature flags in its hello) and decode it.

## 9. Architecture

### 9.1 `lib/AgentUi`: screens as pure functions

A new library beside `lib/AgentLink`, with the same shape (`library.json` with `srcDir: src`,
`includeDir: include`; pure C++; host tests by CMake). It holds everything about how Folio looks
and nothing about the device. It may include `lib/AgentLink` headers (the model's types); it never
includes Arduino, the renderer, the HAL, I18n or the settings.

```
lib/AgentUi/
  library.json
  include/AgentUi/
    Box.h        Box and its cuts: cutTop, cutBottom, cutLeft, cutRight, inset, centred
    Canvas.h     Font roles and the Canvas interface
    Tokens.h     the numbers of §6.1
    Glyphs.h     the generated masks (scripts/gen_agent_glyphs.py writes here)
    Text.h       fitText, wrapText, LineSpan
    Format.h     ages, durations, counts, clock times
    Kit.h        the components of §6.3
    Kinds.h      tool name to call kind; kind, state, mode and agent to glyph
    Legend.h     S1      Deck.h, Gauges.h   S4      Review.h   S5
    Focus.h      S6, S7  Pulse.h            S8
  src/           one .cpp per header that needs one
  test/
    CMakeLists.txt   standalone: cmake -S lib/AgentUi/test -B build/aui
    RecordCanvas.*   the host canvas: records every call; stand-in font metrics
    HostMetrics.inc  generated advance widths for the seven fonts (ASCII)
    Scenes.*         scripted models and views, shared by tests and previews
    *Test.cpp        GoogleTest
    preview_main.cpp agentui_preview: writes one JSON file of drawing calls per scene
  tools/
    gen_host_metrics.py   the repo's TTFs to HostMetrics.inc (Pillow)
    preview.py            the JSON files to PNG pictures (Pillow)
```

**The canvas.** Screens draw through this and nothing else:

```cpp
namespace agentui {
enum class Font : uint8_t { Title, Body, BodyBold, Label, LabelBold, Code, CodeBold, Tiny };

class Canvas {
 public:
  virtual ~Canvas() = default;
  virtual int textWidth(Font font, const char* text, size_t len) const = 0;
  virtual int lineHeight(Font font) const = 0;
  virtual int ascent(Font font) const = 0;
  virtual void fill(const Box& box, bool ink = true) = 0;
  virtual void frame(const Box& box, int weight, bool ink = true) = 0;
  virtual void roundFill(const Box& box, int radius, bool ink = true) = 0;
  virtual void roundFrame(const Box& box, int radius, int weight, bool ink = true) = 0;
  virtual void line(int x1, int y1, int x2, int y2, int weight, bool ink = true) = 0;
  virtual void glyph(const agentglyph::Glyph& glyph, int x, int y, bool ink = true) = 0;
  // y is the top of the line box, as GfxRenderer::drawText takes it.
  virtual void text(Font font, int x, int y, const char* text, size_t len, bool ink = true) = 0;
  virtual void hatch(const Box& box, int pitch = 8) = 0;
};
}  // namespace agentui
```

`ink = false` draws in white, for marks on a black ground and for clear patches.

**A screen is three pure functions and a plain struct.** For the Deck:

```cpp
struct DeckView { ... };   // fixed-size fields only: numbers, enums, char arrays, glyph pointers
// What to show, from the model. No renderer, no metrics: may run in loop() without the lock.
void buildDeckView(const agentlink::Model&, const DeckInputs&, DeckView& out);
// Where everything is: boxes for every zone and everything you can tap. Geometry from Tokens only.
void layoutDeck(const Box& area, const DeckView&, DeckLayout& out);
// Draws it. Fits and cuts text with the canvas's metrics.
void drawDeck(Canvas&, const DeckLayout&, const DeckView&);
// What the repaint gate compares.
uint32_t urgentHash(const DeckView&);
uint32_t allHash(const DeckView&);
```

Rules for the library:

- No heap. Views, layouts and line indexes are fixed-size or caller-supplied; no `std::string`,
  no `std::vector`, no `new`.
- Layout never measures text. Row heights come from `Tokens.h`, so a layout is the same on the
  panel and on the PC, and `loop()` can hit-test without the renderer.
- Drawing never decides content. If a line is absent from the view, draw leaves it out; it does
  not look at the model.
- Every string in a view is already cut to its byte limit on a character boundary; draw cuts to
  the pixel width with `fitText`.
- Words come in through the view (`const char*` the activity got from `tr()`), never from the
  library.

### 9.2 On the device

`src/activities/agentlink/AgentCanvas.{h,cpp}` holds `GfxCanvas`, the one `Canvas` on the panel:
it maps the eight roles to font ids and styles and calls `GfxRenderer`. It also holds the two
helpers every agent screen ends its `render()` with:

```cpp
// The shared ghost-clearing cadence (§6.5).
HalDisplay::RefreshMode agentscreens::nextRefresh();
// Shows the buffer and logs `ALINK ui <screen> draw=<ms> mode=fast|half`.
void agentscreens::present(GfxRenderer&, const char* screen, uint32_t drawStartedMs);
```

An activity then has this shape, the same for every screen:

```cpp
void loop() {
  if (link version or link state changed) { buildXView(model, inputs, next); hashes = ...; }
  if (gate.due(urgent, all, millis())) show();            // show(): under RenderLock, shown = next;
                                                          // layoutX(area, shown, layout); requestUpdate()
  ... input: hit-test against `layout` ...
}
void render(RenderLock&&) {
  const uint32_t t = millis();
  renderer.clearScreen();
  GfxCanvas canvas(renderer);
  drawX(canvas, layout, shown);
  agentscreens::present(renderer, "deck", t);
}
```

`GfxRenderer` is used only on the render task or under `RenderLock`, text metrics included. That
is why layout does not measure, and why a text that must be wrapped ahead of drawing (Review) is
wrapped under the lock.

### 9.3 Previews on the PC

No hardware is at hand while Folio is built, so every screen is drawn on the PC first:

1. `Scenes.cpp` builds named scenes: a model in a given state and the view made from it
   ("deck-request", "deck-done-tall", "deck-lost", "focus-request-diff", "review-diff-last", ...).
2. `agentui_preview` draws each scene into a `RecordCanvas` and writes
   `build/aui/preview/<scene>.json`: the list of calls, glyph masks included.
3. `lib/AgentUi/tools/preview.py` paints each list into a 480 x 800 one-bit PNG with Pillow,
   using the repo's own font files at the size the firmware rasterises them (points x 150 / 72
   pixels), and writes `docs/agentlink/overhaul/preview/<scene>.png`.

The pictures are committed. They are what a builder looks at before saying a screen is done, and
what the owner sees in [MORNING.md](MORNING.md) next to each hardware test. They are close to the
panel, not identical: the PC measures text with Pillow, the reader with its own rasteriser, so a
line may break a word earlier or later. The layout itself (every box) is identical, because layout
does not measure.

The same scenes feed the tests: every box inside the screen area, no two tappable boxes
overlapping, every tappable box at least 56 px on its shorter side, every text call inside its
zone, hashes stable for equal views and different for the changes §7 calls urgent.

### 9.4 The data plane

The link and the model live in `lib/AgentLink` and are extended, not replaced (S3):

| Change | Detail |
| --- | --- |
| Protocol | `PROTO_MINOR` 30 |
| Hello | claims the graph and usage extensions in `feats_more` (flags 12 and 13), through two new `LinkConfig` flags |
| Welcome | keeps whether the daemon types into terminals (`replies` present), its time zone offset, and from `cfg`: `alert`, `quiet_until`, `done_buzz` |
| Session | also decodes keys 5, 7, 13, 14, 16, 18, 19, 20, 22, 23, 24, 25, 30 to 35: branch, start, snooze, notify, step result, suggested replies, estimate, exit, model, mode, pull request and its state, the turn's figures, the queued message |
| Request | also decodes keys 17 to 21: review kind and length, note, lines added and removed |
| `usage` (type 23) | decoded and kept with the time it came |
| `graph` (type 28) | decoded and kept for one session at a time |
| Limits | `MAX_SESSIONS` 12, `MAX_ATTENTIONS` 4 |
| Commands | `fetchGraph`, `fetchReview`, `cancel`, `snooze`, `notifyDone`, `unqueue`, `rerun`, `typeReply` |
| Fetches | the one `Detail` buffer also serves a review body; a chunk is taken for a review only when it carries `rv` |

`Link::version()` keeps its rule: it bumps only when something a screen shows by itself changed.
Usage, context, the graph and the new session figures do not bump it; they have their own
counters (`usageVersion()`, `graphVersion()`) for screens that care when the user acts.

The link stays one allocation in PSRAM. It grows from about 21 KB to about 31 KB: sessions from
8 x 0.5 KB to 12 x 0.7 KB, requests from 2 x 2.0 KB to 4 x 2.2 KB, 0.2 KB each for usage and the
graph.

### 9.5 What stays out of shared files

Folio changes upstream's files in three places only, each a line or two: `test/CMakeLists.txt`
(one `add_subdirectory` for the new host tests), `src/main.cpp` (unknown `CMD:ALINK` verbs go to
`agentlinksvc::command()`), and `lib/I18n/translations/english.yaml` (the Legend's words). The
EPUB reader's two hooks (`agentbanner::draw()`, `handleAgentInput()`) keep their signatures.

## 10. Protocol 0.30 and the daemon

One protocol change, in core: the daemon already sees the whole tool call it asks you to approve,
and until now it sent the reader a title and 160 bytes. 0.30 lets a device ask for a **review
body**, and adds the agent's **note**.

### 10.1 The numbers

| Where | Number | Name | Meaning |
| --- | --- | --- | --- |
| attention | key 17 | `rv` | what there is to review: 1 a diff, 2 a plan. A `uint`, so an unknown kind costs the review and not the request. 0 is never sent |
| attention | key 18 | `rl` | the review body's length in bytes, at most 4096. Always with `rv` |
| attention | key 19 | `note` | the agent's own description of the call, at most 120 bytes |
| attention | key 20 | `la` | lines the edit adds. Only with `rv` 1 |
| attention | key 21 | `lr` | lines it removes. Only with `rv` 1 |
| cmd | op 22 | `review` | send request `rid`'s review body from byte `arg` (default 0) as `detail` chunks |
| detail | key 6 | `rv` | on every chunk of a review body: its kind. Absent on every other chunk |
| device.rs | | `REVIEW_MINOR = 30` | the gate |

All five attention keys and the op are free today (attention 17 and up, base ops 22 to 31, detail
6 and up). Nothing is renumbered.

```cddl
; in attention
  ? 17 => uint,          ; rv    what the device may read before it answers, a review_kind value (proto 0.30,
                         ;       REVIEW.md). A uint, not the enum, so that a kind a device does not know costs
                         ;       the review, not the request. Keys 17-21 only to devices with proto >= 0.30
  ? 18 => uint,          ; rl    the review body's length in bytes (<= 4096); the device fetches it with
                         ;       cmd_op_review. Always with rv
  ? 19 => tstr,          ; note  the agent's own description of this call, <= 120 bytes. Agent content
  ? 20 => uint,          ; la    lines the edit under review adds; with rv = review_kind_diff
  ? 21 => uint           ; lr    lines it removes

review_kind = review_kind_diff / review_kind_plan
review_kind_diff = 1     ; a line diff (REVIEW.md: the line marks)
review_kind_plan = 2     ; prose: a plan to approve

cmd_op_review = 22  ; send request `rid`'s review body from byte `arg` (0 = from the start) as detail chunks
                    ; that carry `rv`; a result follows the last (proto 0.30)

; in detail
  ? 6 => uint    ; rv     this chunk is part of request `rid`'s review body (its review_kind); absent on
                 ;        a chunk of the request's text or of a last message (proto 0.30)
```

`cmd review` answers like `cmd detail`: chunks of at most 1024 bytes cut on character boundaries,
in order from `arg`, each with `rid`, `sid`, `off`, `total` and `rv`, then `result ok`. It fails
with `stale` when the request is gone, `denied` when the request has no review body, when the
offset is not a character boundary, or when the device's privacy is `meta`, and `unsupported` for
a device below 0.30.

### 10.2 Which requests get a review

| Tool call | `rv` | Body | `la` / `lr` |
| --- | --- | --- | --- |
| `Edit` | 1 | the path, then one hunk: the line diff of `old_string` against `new_string` | counted |
| `MultiEdit` | 1 | the path, then one hunk per edit | summed |
| `Write` | 1 | the path, then one hunk with every line of `content` as added | lines of `content` / 0 |
| `ExitPlanMode` with a `plan` string | 2 | the plan, cleaned as last messages are (`lastmsg::clean`) | none |
| anything else | none | | |

For `ExitPlanMode` the title becomes "Review plan" and the 160-byte text the plan's start, instead
of the tool's name and its JSON. Whether the plan arrives as `tool_input.plan` has not been checked
against a live session: the code takes it when it is a string and falls back to today's behaviour
when it is not.

A later change may read the file to number the lines and to diff a `Write` against what is there
(§16). Tonight the daemon uses only what the tool call carries, so it reads no file.

### 10.3 The review body

Plain UTF-8, at most 4096 bytes, lines ended by `\n`. A plan (`rv` 2) is just its text. A diff
(`rv` 1) is:

```
src/net/retry.rs            the first line: the path as the tool call gives it
@                           a hunk starts; "@ 41" when the daemon knows the line number
 fn next_delay(&self) {     a space: a line that stays
-    Duration::from_secs(1) a minus: a line that goes
+    let step = ...;        a plus: a line that comes
~ 9                         nine lines left out here (unchanged lines, or the cut at the end)
```

- A line's mark is its first byte; the text follows at once (a context line starts with the space).
- Tabs are sent as two spaces, a trailing `\r` and trailing spaces are dropped, other control
  characters become `?`.
- A line longer than 200 bytes is cut on a character boundary and ends in `…`.
- Inside a hunk, runs of more than 6 unchanged lines keep the 3 before and the 3 after a change
  and put `~ n` between them.
- A body that would pass 4096 bytes is cut at a line end and its last line is `~ n` with the
  number of lines dropped. `la` and `lr` still count the whole diff.

The diff is line based: the longest common subsequence of the two texts' lines. Above 250 000
cells (lines x lines) the daemon does not search and sends every old line as removed and every new
line as added, which is still a true review. No new crate is added.

### 10.4 The note

`note` is the tool call's own `description` field when it is a non-empty string (a shell command's
description, a sub-agent task's description), with control characters turned into spaces, cut to
120 bytes on a character boundary with `…`. It is the agent describing its own call. The reader
shows it with the agent's mark and never in place of the request's text.

### 10.5 In the daemon

- `daemon/crates/agentlink-core/src/review.rs` (new): `Review { kind, body, added, removed }`,
  `review::of(tool, input) -> Option<Review>`, `review::note_of(tool, input) -> Option<String>`,
  the line diff and its cut, with unit tests. No daemon state, no IO.
- `broker.rs`: `Request` gains `review` and `note`; `request_of` fills them; the function that
  builds the `Attention` sets keys 17 to 21; `Pending` keeps the review beside `full`;
  `Broker::review(rid)` hands it out as `Broker::detail(rid)` does the text.
- `device.rs`: `REVIEW_MINOR`; `Conn::send` clears the five keys for a peer below it; a
  `review_cmd` beside `detail_cmd`; the op is refused below the minor.
- `agentlink-proto`: the fields on `Attention` and `Detail`, `CmdOp::Review`, `PROTO` 0.30.
- `protocol/`: the CDDL, `gen_names.py`, vectors `attention_review_diff`, `attention_review_plan`,
  `cmd_review`, `detail_review`, and the conformance and handshake vectors moved to 0.30 as commit
  `666b6a7` did for 0.29.
- Docs: `docs/design/REVIEW.md` (new, with front matter), `docs/design/PROTOCOL.md` (the
  "(proto 0.30)" tags and the new keys), `daemon/README.md` (a section).
- `daemon/tools/review_e2e.py`: a daemon with a scratch home, a device on the WebSocket at 0.30
  and one at 0.29, hook payloads for an edit, a write, a plan and a shell command.

### 10.6 Compatibility

| Reader | Daemon | What happens |
| --- | --- | --- |
| 0.29 (today's) | 0.30 | The daemon sends none of keys 17 to 21 and refuses op 22: the reader behaves as before |
| 0.30 | 0.29 | The reader never sees `rv`, so it never sends `cmd review`; Review shows the request's full text as for any long request. The graph and usage still work (they are 0.22 and 0.10) |
| 0.30 | 0.30 | Everything |
| The watch (at or below 0.29) | 0.30 | As a 0.29 reader: nothing new reaches it |

The reader decides by the minor in the welcome (`Link::peerMinor()`), as it does for the keyboard's
0.27 and 0.28 parts.

### 10.7 Privacy and the trace

A review body and a note are agent content, like a request's text. `note` is sent where the
request's `text` is sent. `cmd review` is refused where `cmd detail` is refused (privacy `meta`).
In the trace they are treated as the request's text and the detail chunks are today: whatever the
trace does for those, it does for these. `la` and `lr` are counts and are not content.

## 11. Budgets

The reader's app slot is 6 553 600 B and the image is 5 486 534 B (83.7%) with 115 692 B of static
RAM before this work (`pio run -e agentlink-x4pro` at `4fa968bc`). The figures below are limits to
build to, not measurements. Each stream measures and writes its own numbers into §17.

### 11.1 Per screen

| Screen | First paint | Repaints by itself for | Draw, at 240 MHz | Object (views, layout) | Heap while open |
| --- | --- | --- | --- | --- | --- |
| A page with Pulse | the page's own | a banner showing or going (fast); never for pips | 3 ms added to the page | 160 B static | none |
| Deck | fast | link, sessions coming or going, requests coming or going, a new hero (3 s floor). Desk mode: anything, 60 s floor | 40 ms | 4 KB | none |
| Gauges | fast | nothing | 25 ms | 1 KB | none |
| Legend | fast | nothing | 30 ms | 0.5 KB | none |
| Focus, Request | fast | its request, the review or full text arriving, a result, an armed hold, the countdown's step | 35 ms | 5 KB; 8 KB on a board with a larger form (the X4 Pro's 6 x 6) | none (the link's one `Detail`) |
| Focus, Now | fast | state into input, done or error; a new last message; a queued message; a result | 35 ms | the same object | none |
| Focus, Trail | fast | nothing | 45 ms | the same object | none |
| Review | fast, after at most 700 ms of waiting for the text | the text arriving, once; its request clearing | 30 ms | 1 KB | 8.5 KB in one PSRAM block: the text (4.1 KB) and 700 line spans (4.2 KB) |
| Keys | unchanged | unchanged | unchanged | unchanged | unchanged |

From a tap to a visible screen: building the view (under 2 ms), drawing (under 45 ms), a fast
refresh (about 0.5 s): about 0.6 s, against about 1.8 s today. Review adds the fetch: about 0.1 s
on USB and up to about 1.5 s on BLE for a full 4 KB body.

At 80 MHz the same drawing takes three times as long, which is why a paint raises the clock for
itself, as today.

### 11.2 Flash and RAM

| | Limit | Why |
| --- | --- | --- |
| Flash, the whole of Folio | +150 KB: at most 5 636 534 B (86.0% of the slot) | leaves 917 KB for what comes after |
| Static RAM | +2 KB | cadence counter, pips and glow state, three settings |
| The link (PSRAM) | about 31 KB, from about 21 KB | §9.4 |
| Any one activity object | 6 KB; 9 KB with a larger form (the X4 Pro, which has PSRAM) | two views and a layout |
| Stack in draw functions | 512 B of locals | they run on the render task |

Flash by stream: S1 30 KB, S3 12 KB, S4 30 KB, S5 16 KB, S6 25 KB, S7 25 KB, S8 12 KB. A stream
that passes its share says so in §17 and names what it would drop. Cheap things to drop, in this
order: glyph sizes used once, the Trail's footer, the Gauges page's clock times, the Legend's
settings page.

On a board without PSRAM (the `agentlink` env, not built tonight) the model keeps 8 sessions and
2 requests: `AGENTLINK_MAX_SESSIONS` and `AGENTLINK_MAX_ATTENTIONS` default to 8 and 2 in
`Model.h`, and the `agentlink-x4pro` env sets 12 and 4.

### 11.3 Power

| What | Effect on the cell |
| --- | --- |
| Pips | None: no repaint, no timer. They are drawn by page turns that happen anyway |
| Banner | As today: one fast refresh to show, one to go |
| Glow | At most 0.6 s of light per request. No clock change: the 50 ms idle slices at 80 MHz time it well enough |
| Fast open | Less than today: a fast refresh drives the panel for about a third of a half refresh's time |
| Deck, Focus, Review | No timers. Fetches (graph, review, message) only when a touch asks. Self-repaints as rare as today's |
| Usage and the wider session data | A few more bytes in messages the daemon already sends; `usage` at most every 5 minutes while the PC is in use |
| A review body over BLE | Up to 4.2 KB once, on a tap: about a second of radio |
| Desk mode | Only on a USB host, where the cable pays and the clock is at 240 MHz already |
| Keep-awake | Unchanged: only while a request waits (and Desk mode on a USB host) |
| 80 MHz idle, panel power-down, BLE idle behaviour | Unchanged. Nothing here holds the CPU or the panel |

### 11.4 How they are checked

- Flash and static RAM: the two lines `pio run` prints, per stream, into §17.
- Object and buffer sizes: `static_assert(sizeof(...) <= ...)` in the code, so a host test build
  fails when one grows past its limit.
- Draw time: the `ALINK ui <screen> draw=<ms> mode=<fast|half>` line each paint logs. Only the
  panel can say; it is in every hardware test.
- Repaints: the same line. A hardware test counts them.

## 12. Workstreams

Eight streams, built one after another in this order, in the same two checkouts. Each leaves both
repositories building and passing their checks, and leaves what worked before working, or replaced
by its better version as noted. Each has a *must* list, which is the stream, and a *stretch* list
for the time that is left. A builder who is 90 minutes in and still on the must list stops adding,
makes what exists pass its checks, commits, and writes down what is missing in §17 and in
[MORNING.md](MORNING.md).

| Id | Title | Repo | Needs |
| --- | --- | --- | --- |
| S1 | Design system: `lib/AgentUi`, glyphs, canvas, previews, Legend | fork | |
| S2 | Protocol 0.30: review bodies and notes in the daemon | core | |
| S3 | Reader data: decode and command everything Folio shows | fork | S2 |
| S4 | Deck, usage dock, Gauges | fork | S1, S3 |
| S5 | Review | fork | S1, S3 |
| S6 | Focus: the shell and the Request leaf | fork | S5 |
| S7 | Focus: the Now and Trail leaves | fork | S6 |
| S8 | Pulse, Desk mode, wrap-up | fork | S4, S7 |

### S1. Design system

**Goal.** The foundation every screen is built on, and the way to see a screen without a reader.

**Design.** §6 and §9.1 to §9.3; the Legend, §7.4.

**Must.**

1. `lib/AgentUi` as in §9.1: `Box`, `Canvas`, `Tokens`, `Text` (`fitText` with end, middle and
   start cuts; `wrapText` for prose and for code with a hanging indent, into caller-supplied
   `LineSpan`s), `Format` (age "now / 14m / 3h / 2d", duration "45s / 12m / 1h05", time left
   "48s / 2h10 / 3d5h", count "999 / 1.2k", clock "14:45"), `Kinds`, and of `Kit`: rail, battery,
   card, the four button styles with their armed state, bar (fill, pace tick, hatched tail, unknown
   dash), chip, pill, page dots, hatch.
2. Glyphs: `scripts/gen_agent_glyphs.py` writes `lib/AgentUi/include/AgentUi/Glyphs.h`;
   `src/activities/agentlink/AgentGlyphs.h` becomes a one-line include of it; the 23 new shapes
   and the sizes of §6.4; every name in use today still exists.
3. Host side: `RecordCanvas`, `gen_host_metrics.py` and `HostMetrics.inc`, `agentui_preview`,
   `preview.py`, the scenes `kit` (every component in every state) and `legend-1`, `legend-2`,
   and tests for all of item 1. `test/CMakeLists.txt` gains one `add_subdirectory` line.
4. Device side: `AgentCanvas.{h,cpp}` with `GfxCanvas`, the shared `agentscreens::nextRefresh()`
   beside the old one, `OPEN_CLEAN`, `agentscreens::present()`.
5. `AgentLegendActivity` drawing the Legend's glyph pages through the library, with its words in
   `english.yaml`. Until S4 it opens with a tap on the PC glyph at the right of the Agents header.
6. `docs/agentlink/overhaul/MORNING.md` (the skeleton of §15) and
   `docs/agentlink/overhaul/preview/` with the first pictures.

**Stretch.** Tabs, ribbon and pips in `Kit`. A `README.md` in `lib/AgentUi` saying how to add a
screen and render its preview.

**Done when.** `ctest` passes for `build/aui` and still 110 of 110 for `build/al`; the builder has
looked at `kit.png` and `legend-1.png` and every glyph can be told apart at its smallest size; the
firmware builds, `pio check` finds nothing, the format check is clean; the old screens look as
they did.

**Hardware test H1.** Open Agents, tap the PC glyph: the Legend opens with one fast refresh (the
log says `mode=fast`), the side keys page it, Back returns. Every glyph is legible. Note the
`draw=` time.

### S2. Protocol 0.30

**Goal.** The daemon offers a review body and a note for a request, to devices that speak 0.30.

**Design.** All of §10.

**Must.** Everything in §10.1 to §10.7 in the order core's conventions give (structure.md
S-NEW-03): the CDDL, `gen_names.py`, the vectors, `agentlink-proto`, `review.rs`, `broker.rs`,
`device.rs`, the docs, the e2e script. One issue (`scripts/issue new`, area `protocol`), claimed
before the first edit and closed with the checks that passed.

**Stretch.** Copilot CLI's `edit`, `create` and `apply_patch` calls, where their payloads carry
the old and new text. A note for web fetches (their prompt).

**Done when.** `scripts/check --changed` and `scripts/check daemon protocol docs` pass with no
SKIP in those areas and `lint_rust.py` at or below 574; `review.rs` has tests for an edit, a
multi-edit, a write, a plan, a 300-line edit that is cut, the cell cap, CRLF and tabs, a note that
is cut; `device.rs` has tests that a 0.29 device gets none of the keys and `unsupported`, that a
0.30 device gets chunks with `rv`, and that privacy `meta` is refused; `review_e2e.py` passes.

**Hardware test H2.** None of its own: it is seen through H5 and H6. On the PC:
`agentlink status` shows the daemon at 0.30 and the watch, if it is linked, working as before.

### S3. Reader data

**Goal.** The link decodes, keeps and commands everything the Folio screens show. No screen
changes yet.

**Design.** §9.4; §10 for the new keys; core's `protocol/agentlink.cddl` and `protocol/ext/` for
the rest.

**Must.**

1. `python3 lib/AgentLink/tools/sync_core.py <core>` after S2: names, vectors, `CORE_REV`.
2. Everything in the table of §9.4, with the model limits as build flags (§11.2).
3. Session deltas follow the CDDL's rules: an absent key is unchanged; a delta with any of keys 30
   to 34 replaces the turn's figures and one that changes the state clears them; `ctx` 255, an
   empty `q`, an empty `rp` and an empty `qd` mean none.
4. `usage` is a full replacement: a window absent from the message is unknown.
5. Commands refuse on the reader what the daemon would refuse: `cancel` and `rerun` under 1000 ms,
   `typeReply` past the session's replies, `fetchGraph` to a daemon below 0.22, `fetchReview` to
   one below 0.30 or for a request without `rv`.
6. `src/main.cpp`: a `CMD:ALINK` verb it does not know goes to `agentlinksvc::command()`, which
   gains `DUMP`: the model on the serial console, one line per session with the new fields, one
   for usage, one for the graph.
7. Host tests for each item, against core's vectors where they exist (byte for byte for commands).

**Stretch.** `pty_device.cpp` and `usb_e2e.py` fetch a review from the real daemon and compare it.

**Done when.** `ctest` passes for `build/al` with at least 25 new tests; `usb_e2e.py` passes
against the rebuilt daemon; the firmware builds within 12 KB; the old screens work unchanged.

**Hardware test H3.** With a 0.30 daemon and agents running: `CMD:ALINK STATUS` shows the link up;
`CMD:ALINK DUMP` shows model, mode, branch and context for a session that has them, the usage
figures the PC's status line shows, and a graph after opening a session. The old screens behave
as before.

### S4. Deck

**Goal.** The agents' home: hero, spines, usage dock, with the Gauges page.

**Design.** §7.2, §7.3; the rules of §6.5; the shape of §9.2.

**Must.**

1. `Deck.h`: view, build, layout, draw and hashes for every row of §7.2's table, both hero
   heights, paging, link lost, no agents, never linked, and privacy `meta` (no text anywhere).
2. The dock and its rule for what is trusted, as one tested function from a `Usage` and a clock
   to what a row shows.
3. `AgentsActivity` rebuilt on it: the repaint gate with the urgent set of §7.2, the shared
   cadence, the inputs of §5, `holdPairWindow()` while not linked, awake only while a request
   waits, the Legend from the rail.
4. `AgentGaugesActivity` (§7.3).
5. Scenes and pictures: `deck-request`, `deck-question`, `deck-working`, `deck-done-tall`,
   `deck-error`, `deck-job`, `deck-12` (three pages), `deck-lost`, `deck-empty`, `deck-never`,
   `deck-meta`, `gauges`, `gauges-unknown`.

**Stretch.** The hero's ribbon from the daemon's graph, fetched once when the Deck opens or the
hero changes. The spine's second line for every state.

**Done when.** Tests: every box inside the area, tappable boxes at least 56 px and not
overlapping, the urgent hash changing for a new request and a new hero and not for an age, a
context figure or usage; the pictures looked at; builds and checks as for S1; flash within 30 KB.

**Hardware test H4.**

1. Home, Agents: the Deck opens with one fast refresh. Note `draw=`.
2. With one agent working and one idle: the tall hero shows the working one; its spine shows the
   other. Tap the spine: that agent's screen opens; Back returns.
3. Make an agent ask for permission: within 3 s the hero becomes that agent with the heavy frame
   and the tab; one repaint. Answer at the PC: one repaint, the hero changes back.
4. Let agents work for five minutes without touching the reader: no repaint (no `ALINK ui deck`
   line) unless a request came. Touch the screen: the ages and bars are current.
5. Six or more sessions: the side keys page the spines, the dots follow, the hero stays.
6. The dock against the PC's status line: the two figures match; the reset times are right to the
   minute; the tick sits where the window's elapsed share is. Tap the dock: Gauges. Back.
7. Stop the daemon: the Deck is hatched (on USB within 15 s) and nothing opens. Start it: it
   comes back.
8. Leave the Deck for a minute with no request: the reader sleeps as it would elsewhere.

### S5. Review

**Goal.** A full-screen pager for a diff, a plan, a long request or a last message.

**Design.** §7.9; §10.3 for the body's line marks.

**Must.**

1. `Review.h`: the body into line spans by kind (path, hunk, context, added, removed, left out,
   prose), wrapped with indentation, paged (27 and 22 lines of code, 16 and 14 of prose), drawn;
   a line with no valid mark is context, so a body from a newer daemon still reads.
2. `AgentMessageActivity` gains a constructor for a request (session, request, what to show) and
   keeps the one for a last message; it fetches with `fetchReview`, `fetchDetail` or
   `fetchLastMessage`, waits up to 700 ms before its first paint, copies the text, and pages
   without the link from then on.
3. The last page: allow (hold 1 s) and deny for a request; keyboard and on PC for a message, as
   today. The hold logic moves into a small helper that S6 reuses.
4. A request that clears while it is read: buttons drawn off, the PC mark in the rail, text kept.
5. Until S6, the old request screen opens Review on a tap in its text box, when the request has a
   review body or its text was cut.
6. Scenes and pictures: `review-diff-1`, `review-diff-last`, `review-plan`, `review-text`,
   `review-message-last`, `review-cleared`, `review-loading`.

**Stretch.** A tap on the rail's kind glyph jumps to the last page.

**Done when.** Tests: every mark, a malformed body, CRLF, a 4096-byte body staying within 700
spans, indentation and wrapping, page counts; the done banner's message path works as before (its
hardware test in MVP.md still describes it); builds and checks; flash within 16 KB.

**Hardware test H5.**

1. Ask an agent for an edit of about 30 lines and let it ask for permission. Open the request,
   tap the text: Review opens within about a second with the path, the hunks, removed lines
   struck and added lines bold. Compare with the diff in the terminal.
2. Page to the end with the side keys: one fast refresh a page; the last page shows allow and
   deny. Hold allow: the edit happens on the PC.
3. The same, and let the answer window run out while reading: the buttons go off, the text stays,
   the terminal asks.
4. An agent in plan mode presenting its plan: Review shows the plan as prose.
5. A shell command longer than the box: Review shows all of it.
6. A finished turn's banner: the message opens as before; its last page has the keyboard.

### S6. Focus: the shell and the Request leaf

**Goal.** One agent as leaves, and the request screen rebuilt as the first leaf, with everything
today's request screen does.

**Design.** §7.5, §7.6; §5 for the hold.

**Must.**

1. `Focus.h`: the shell (rail, tabs, leaf area) and the Request leaf for an approval (title, note,
   content box with a review excerpt or text, context, actions), for a question, a form and a
   notice.
2. `AgentDetailActivity` rebuilt on it. Its request logic stays: the button board (`rebuild()`,
   `activate()`), picks, the pending command and answers, the 300 ms fold, the 1.5 s result. Only
   how it is laid out and drawn changes.
3. The shell's inputs: side keys and sideways swipes turn leaves, a vertical swipe changes agent,
   the pill goes to the next waiting request, back in its three forms.
4. A basic Now leaf with what the old session screen had: state and age, summary, the message
   card into Review, keyboard and on PC.
5. The armed cue: a buzz on a board with a motor (`FREEINK_CAP_HAPTIC`), an inverted button on
   one without.
6. `requestOnly`, the flow after an answer, link lost, the shared cadence.
7. Scenes and pictures: `focus-request-diff`, `focus-request-plan`, `focus-request-command`,
   `focus-request-norule`, `focus-question`, `focus-form`, `focus-notice`, `focus-now-basic`,
   `focus-lost`.

**Stretch.** The count pill. Changing agent by vertical swipe.

**Done when.** Tests for layout (every variant of the leaf: boxes inside, buttons at least 56 px,
none overlapping, the content box never under 6 lines) and hashes; the pictures looked at; builds
and checks; flash within 25 KB.

**Hardware test H6.**

1. Reading a book, an agent asks to run a command: banner, tap, the Request leaf with one fast
   refresh. Hold allow: after 1 s the button inverts; lift: the command runs; the page is back.
   Count the refreshes: banner, leaf, armed, page.
2. The same, lift before 1 s: nothing is sent, the terminal still waits.
3. Deny with a tap. On PC with a tap: the terminal has the prompt and is in front.
4. A request that offers a rule: hold Always 1.5 s; the rule is in the settings file it names.
5. An edit: the content box shows the diff's first lines with "+n -n"; the agent's note is above
   it when the agent gave one. Tap the box: Review.
6. A question with options; a form of several questions; a notice: each as before, in the new
   look.
7. Two agents ask at once: after the first answer the second opens.
8. The side keys turn to Now and back. With `requestOnly` (from the keyboard's strip) there are
   no tabs.
9. Unplug or stop the daemon with the leaf open: hatched, nothing acts.

### S7. Focus: the Now and Trail leaves

**Goal.** Everything else about an agent, and what you can do to it without the keyboard.

**Design.** §7.7, §7.8.

**Must.**

1. The Now leaf of §7.7 in full: state row, meta row, ribbon, summary, the cards, the action bar
   with its on, off and armed states.
2. The actions: stop (hold), bell, snooze, drop the queued message, a suggested reply (hold), run
   again (hold), each through the link's command and each showing the daemon's refusal.
3. The Trail leaf of §7.8, with the fetch rule there.
4. Scenes and pictures: `focus-now-working`, `focus-now-done-ask`, `focus-now-queued`,
   `focus-now-job`, `focus-now-error`, `focus-now-meta`, `focus-trail-small`, `focus-trail-full`
   (64 calls, three sub-agents), `focus-trail-empty`.

**Stretch.** The lane kind's glyph at a fork. The Trail's footer.

**Done when.** Tests: layout for every card combination that §7.7 allows (the cards never overlap
the bar; a card that does not fit is left out whole, the queued message first, then the figures,
then the question, the message card last);
the graph's bits decoded to the right glyph, ring and bracket; builds and checks; flash within
25 KB.

**Hardware test H7.**

1. An agent at work: Now shows its model, branch and context; the ribbon grows when you touch the
   screen again, not by itself.
2. Hold stop for 1 s: the agent's turn is interrupted in its terminal.
3. Tap the bell, let the turn finish with another window in front: the banner shows (and the
   pulse, after S8).
4. A turn that ends with a question and suggested replies: hold one; it is typed into the
   terminal and the agent goes on.
5. Queue a message from the keyboard while the agent works; Now shows it; tap its cross: it is
   gone, and `agentlink status` agrees.
6. A command of 20 s or more in a shell set up with `agentlink shell-init`: the bar against its
   estimate (from its second run on); when it ends, its exit status; hold Run again.
7. Trail for a turn with sub-agents: their calls ringed and numbered, a failed call crossed, the
   count matching the terminal's.

### S8. Pulse, Desk mode, wrap-up

**Goal.** The reading page's marks and pulse, the board on the desk, and a branch ready to flash.

**Design.** §7.1, §7.11; §15.

**Must.**

1. `Pulse.h`: which marks show and in what order; when a request is due and when a finish is
   wanted (the banner's rules, moved out of `AgentBanner.cpp` so they can be tested); the banner's
   drawing in its three kinds.
2. `agentbanner` on it: the new look, the pips, snooze respected; its three functions and their
   meaning for the EPUB reader unchanged.
3. `src/agentlink/AgentGlow.{h,cpp}` from the service tick; the hold's tick in the helper of S5.
4. Settings `pips`, `glow`, `desk` in NVS with `CMD:ALINK PIPS`, `GLOW`, `DESK`; the two rows on
   the Legend's last page.
5. Desk mode on the Deck (§7.11), with a cosmetic floor in `RepaintGate`.
6. Wrap-up: glyph sizes nobody draws removed from the generator's list; the old `nextRefresh`
   overload removed if nothing uses it; MVP.md's "Sizes" table gains Folio's row and its "Reader
   UI" parts point here; §17 complete; MORNING.md complete, with every picture and every hardware
   test, and the list of what was not built.
7. Scenes and pictures: `pulse-pips`, `pulse-request`, `pulse-request-more`, `pulse-done`,
   `pulse-error`, `deck-desk`.

**Stretch.** A long press on the pips' corner opens the Deck from a book.

**Done when.** Tests: the mark for every session state, seen and unseen, snoozed; the order and
the plus; a request due after 2 s and not when hushed, snoozed or dismissed; glow's steps on a
fake light, with the light on, off, and changed by the user mid-pulse; the cosmetic floor.
MVP.md's done-banner hardware test still describes what happens, or is corrected. Everything
builds and every check of §13 passes on both branches.

**Hardware test H8.**

1. MVP.md's "Hardware test: the done banner", all ten steps, in the new look.
2. Reading, with two agents at work: two marks in the corner after the next page turn, and no
   refresh that you did not cause. One finishes: its mark changes at the next page turn.
3. An agent asks: after 2 s the light pulses twice and the banner shows. With the terminal in
   front: neither. `CMD:ALINK GLOW 0`: banner only.
4. With the light off: the pulse turns it on briefly and off again. Change the brightness during
   a pulse: it stays where you put it.
5. Swipe the banner away: a filled mark stays in the corner; a tap on it opens the request.
6. Snooze an agent from Now: no mark, banner or pulse from it; after the snooze ends they return.
7. On a USB host, pin the Deck: it stays awake and follows the agents at most once a minute; a
   request still shows at once. Unplug: it sleeps as before.
8. `CMD:BATT LOG` after an hour of reading with agents working: no more `hi` time than before
   Folio.

## 13. Rules for builders

These hold for every stream. The brief each builder gets repeats them with the paths of its
machine and, for core, the two trailer lines to end each commit message with.

**Branches.** Commit only to `exp/overhaul` in the fork and `claude/exp-overhaul` in core. Never
merge, never push to another branch, never open a pull request. After each finished set of commits
run `git push origin <branch>`.

**Commits in the fork.** `<type>: summary`, at most 50 characters, types `feat`, `fix`,
`refactor`, `docs`, `test`, `chore`, `perf` (`.agents/rules/git-workflow.md`). No trailers of any
kind. One commit per step that builds.

**Commits in core.** `area: summary (issue ID)`, as in its `git log`. File the issue with
`scripts/issue new`, claim it before the first edit, log on it, and close it with the commit and
the checks that passed (`issues/README.md`). End each message with the two trailer lines from the
brief.

**What never goes into a commit, a comment, a document or a test.** Hostnames, usernames, home
directory paths, or the names of AI models. Use `<pc>`, `<model>`, `webapp`, `firmware`, `infra`,
`notes` in examples and scenes.

**The working tree.** Never use `git checkout`, `restore`, `stash` or `reset` on files you did not
change. Stage by name (`git add <paths>`), never `-A` or `-a`: the `freeink-sdk` submodule shows
as modified after a build, that is expected, and it is never committed. Generated I18n headers,
`build/` and `.pio/` are ignored and stay uncommitted. These generated files are committed:
`lib/AgentUi/include/AgentUi/Glyphs.h`, `lib/AgentUi/test/HostMetrics.inc`,
`lib/AgentLink/include/AgentLink/agentlink_names.h`, `lib/AgentLink/test/vectors.inc`,
`lib/AgentLink/CORE_REV`, and the pictures in `docs/agentlink/overhaul/preview/`.

**Disk.** About 8 GB are free. No git worktree, no second clone, no second PlatformIO environment
(only `agentlink-x4pro` is built; the `agentlink` env for boards without PSRAM is not built
tonight), no build directory beyond `.pio/`, `build/al`, `build/aui` and core's `daemon/target`.
Look at `df -h` before a long build. Under 2 GB free: delete core's
`daemon/target/debug/incremental`, and if that is not enough, stop and say so.

**Checks in the fork,** all of them before each push:

```sh
pio run -e agentlink-x4pro                 # the two size lines go into §17
pio check -e agentlink-x4pro --fail-on-defect low --fail-on-defect medium --fail-on-defect high
cmake -S lib/AgentLink/test -B build/al -G Ninja && cmake --build build/al \
  && ctest --test-dir build/al --output-on-failure
cmake -S lib/AgentUi/test -B build/aui -G Ninja && cmake --build build/aui \
  && ctest --test-dir build/aui --output-on-failure
./bin/clang-format-fix -g                  # needs clang-format 21 on PATH; then git diff is empty
```

clang-format 21 comes from `pip install 'clang-format==21.*'` in a venv outside the repository;
new files must be tracked (`git add -N`) for the script to see them. After a change to the link,
also the end-to-end run against the real daemon:

```sh
uv run lib/AgentLink/tools/usb_e2e.py --core <core> --device build/al/agentlink_pty_device \
  --bin <core>/daemon/target/debug
```

After a change to a screen: `build/aui/agentui_preview` and `lib/AgentUi/tools/preview.py`, and
look at the pictures.

**Checks in core:** `scripts/check --changed`, and `scripts/check daemon protocol docs` by name.
A SKIP in the summary means that area did not run. `scripts/check.d/lint_rust.py` stays at or
below 574 findings.

**Code in the fork.** The rules in `.agents/rules/` apply. In particular: all AgentLink code in
`src/` stays inside `#if defined(CROSSPOINT_AGENTLINK)`; user-facing words go through
`tr(STR_*)` with the key added to `english.yaml` only; sizes come from `screenArea()` and
`Tokens.h`, never from 480 and 800; the renderer is used only on the render task or under
`RenderLock`, and `requestUpdateAndWait()` never while holding it; activities are made with
`makeUniqueNoThrow` and free what they hold in `onExit`; comments describe the code as it is.
Nothing that exists only on the ESP32-S3 is called outside a guard, so the other env still
compiles.

**Code in core.** `docs/conventions/` applies: no `unwrap()` or `expect()` outside tests,
`agentlink-proto` uses no workspace crate, no new crate, and for the protocol PROTO-12 to
PROTO-27 (never reuse a number, new keys optional and in ascending order, one minor per change,
a `<FEATURE>_MINOR` gate, a vector for every new key and type, names from `gen_names.py`).

**Protocol safety.** A device below 0.30 must see no new key and no new message. A 0.30 reader
must work against a 0.29 daemon. Both directions have a test.

**When it does not fit.** The must list goes first and whole. A stretch item that is not finished
is taken out again, not left half in. What was not built, and why, goes into §17 and MORNING.md
in one plain line each.

**Hardware.** There is none tonight. Say "builds and passes its host tests", never "works". Each
stream copies its hardware test from §12 into MORNING.md, corrected to what was really built:
the real log lines, the real commands, the real number of refreshes to expect.

## 14. Risks

| Risk | What it would look like | What limits it |
| --- | --- | --- |
| Nothing ran on a panel | Ghosting after fast opens; marks too fine; text clipped by a pixel | `OPEN_CLEAN` puts the half refresh back with one constant. Previews at the firmware's font sizes. The hardware tests name what to look for. `CMD:ALINK GLOW 0` and `PIPS 0` switch Pulse's new parts off |
| The PC measures text differently from the reader | A line breaks one word earlier or later than in a picture | Layout does not measure, so boxes are the same; draw cuts to the real width on the reader |
| The request screen is rebuilt in one night | An answer that does not send, or sends the wrong thing | The decision logic (`rebuild`, `activate`) is kept, only drawing and layout change. The daemon refuses short holds and stale requests whatever the reader sends. H6 walks every answer |
| Flash | The image grows past its share | A share per stream, measured each time, with a list of what to drop (§11.2) |
| Eight streams in a night | The last ones are not reached | The order puts foundations and data first. Each stream leaves a working reader: without S7 the Now leaf is the basic one; without S8 the old banner works as before |
| The plan tool's payload is assumed | No plan review, and today's raw text instead | The daemon takes `plan` only when it is a string and falls back otherwise |
| A 60 s answer window is short for reading a diff | The request goes back to the terminal mid-read | The text stays readable and the terminal asks. The window can be set up to 300 s. Extending it from Review is the first item of §16 |
| A diff cut at 4096 bytes | A large edit is shown in part | `la` and `lr` count the whole; the body's last line says how much is missing; the terminal has the rest |
| Core's types change under the watch | The watch's own crates stop compiling when their pin of core moves | New fields are optional and default to absent. The issue for S2 says which structs grew |
| A review over BLE | A second or more before Review paints | One fetch, on a tap. The 700 ms wait, then an hourglass and one repaint |
| The frontlight pulse | Distracting, or visible flicker from the PWM | A setting, off with one command. One pulse per request, none when hushed |
| The pips' corner | They sit on a page's own content or take a tap meant to turn the page | A white patch as today's dot has; only a needs-you mark takes a tap |
| The env for boards without PSRAM is not built | It no longer compiles, or its heap is short | Model limits stay at 8 and 2 there; nothing S3-only outside guards; said in MORNING.md as not checked |
| Disk fills up | A build fails half way | The rules in §13; core's incremental cache can go |

## 15. The morning review

[MORNING.md](MORNING.md) is the owner's sheet. S1 creates it with these headings and every stream
fills in its part:

1. **Flash.** The two branches to pull, how to build and restart the daemon from core's branch,
   and `pio run -e agentlink-x4pro -t upload` for the reader.
2. **What was built.** One row per stream: done, partly or not; its commits.
3. **Not built, and known gaps.** One plain line each.
4. **Sizes.** Flash and static RAM before and after.
5. **Look first.** The pictures in `preview/`, in the order of a first walk: a page with pips, the
   banner, the Deck, the Request leaf, Review, Now, Trail, Gauges, Legend.
6. **Hardware tests H1 to H8,** each step with what should happen, how many refreshes it should
   cost and which `ALINK` log line shows it. Where a step can be driven from the serial console,
   the `CMD:TAP`, `CMD:SWIPE` and `CMD:SCREENSHOT` lines to do it.
7. **If something looks wrong.** The switches: `OPEN_CLEAN`, `CMD:ALINK GLOW 0`, `CMD:ALINK PIPS
   0`, `CMD:ALINK DESK 0`, and how to go back to the build before Folio (`4fa968bc`).

## 16. Deferred

Not tonight, in rough order of worth:

- **Reading extends the answer window.** A command from Review that restarts the request's window
  while pages are being turned. It touches how a hook waits for its answer in the daemon, which
  is no place for a late-night change.
- **Line numbers and diffs from the file on disk.** `@ 41` in hunk headers, and a `Write` shown as
  a diff against the file it replaces. The body's format already has room for both.
- **Opening the Deck from a book** with one gesture.
- **A sleep screen that shows the Deck** as it was when the reader went to sleep.
- **The Home tile** showing how many agents work and wait.
- **Allow from the Deck** for a request you can judge from the hero.
- **Word-level marks inside changed lines** of a diff.
- **Notebook edits, and other agents' edit tools,** as review bodies.
- **Voice** through the PC's microphone; the terminal's scrollback; the pointer.
- **What happened while the reader was away** (`snapshot.away`, which the daemon does not fill).
- **Region refresh,** when the display library offers a stable one.
- **Landscape.** Everything is laid out from the screen area, but only portrait was drawn.
- **Legend words in other languages.**
- **The env for boards without PSRAM:** build it, measure its heap, decide what of Folio it gets.

## 17. Status

Builders: change your row when you start and when you stop, and add the two size lines of your
last `pio run`.

| Stream | State | Commits | Flash (B) | Static RAM (B) | Not built / notes |
| --- | --- | --- | --- | --- | --- |
| before Folio | | `4fa968bc` | 5 486 534 | 115 692 | |
| S1 design system | done (builds, passes host tests) | see `git log` (S1: glyphs, AgentUi, canvas, Legend, docs) | 5 502 510 (+14 252 from 5 488 258 measured here before S1) | 117 692 (+0) | Legend settings rows left to S8. Glyph masks are `inline constexpr` (one copy per image). Kit has tabs, pips and ribbon (stretch). `agentscreens::present(renderer, screen, startMs, opening)` takes an `opening` flag for `OPEN_CLEAN`. Firmware host suite: 1352 of 1352 pass (S1 review). The Legend keeps the reader awake while a request waits, as the Agents screen does |
| S2 protocol 0.30 (core) | done (builds, passes host tests and `review_e2e.py`) | core `1fecc09`, `8bfc4c7`, issue 20261209-d672 | n/a (no firmware change) | n/a | Stretch: Copilot `edit` / `create` reviewed, a web fetch's `prompt` is its note; `apply_patch` not. `agentlink status` shows no proto: the 0.30 is seen in the trace's `welcome` (H2). Grew: `agentlink_proto::Attention` (rv, rl, note, la, lr) and `Detail` (rv); new `ReviewKind`, `CmdOp::Review`. The `@ <line>` form is reserved, never sent. Detail chunks of a review carry `rv`; S3 must keep them apart from the request's own text by it |
| S3 reader data | done (builds, passes host tests and `usb_e2e.py`) | `b5f68957`, `17ea3940`, `8ddf8895`, `4912cf2e`, docs | 5 506 614 (+4 104 from S1's 5 502 510) | 117 716 (+24: the banner's two arrays at 12 and 4) | Core at 0.30 (`CORE_REV` 20243d9). `sizeof(Link)` 29 736 B (Session 704 B, Attention 2 136 B). Stretch built: `pty_device` and `usb_e2e.py` fetch a review from the real daemon. Not built: a command for the welcome's own replies (`cmd type` below 100); the `agentlink` env. Next streams: `Link::usage()`, `graph()`, `usageVersion()`, `graphVersion()`, `repliesOffered()`, `tzOffsetMin()`, `alertMode()`, `quietUntil()`, `doneBuzz()`; `Detail::isReview(rid)`; the AgentUi host build does not set the 12/4 limits (it uses only names today): a stream that puts `Model` into AgentUi views adds them to `lib/AgentUi/test/CMakeLists.txt` |
| S4 Deck | done (builds, passes host tests) | `7a827a71`, `69e101ea`, the Deck commit and docs (see `git log`) | 5 528 914 (+22 300 from S3's 5 506 614) | 117 716 (+0) | `lib/AgentUi` `Deck.h` (view, build, layout, draw, `hitDeck`, hashes, `usageRow()` the dock's trust rule) and `Gauges.h`; `AgentsActivity` rebuilt as the Deck, `AgentGaugesActivity`; `agentscreens::deckInputs()` fills a `DeckInputs` from the link for any screen; `RailView::titleFont`. Stretch built: the hero's ribbon from the graph (one `fetchGraph` per new working hero), every spine state's second line. `sizeof`: two `DeckView`s and a `DeckLayout` within 4 KB (static_assert). Not built / deviations: the pin's rail slot is empty (S8); Gauges view+layout 1.5 KB, not 1 KB; Gauges clock times only within a day (no weekday words); the AgentUi host build now compiles `lib/AgentLink/src/Model.cpp` with 12/4. Focus is still the old `AgentDetailActivity`, opened by sid |
| S5 Review | done (builds, passes host tests) | `5820041a`, `f0bb7d61`, `c8a0e898`, `e8ee32df` and docs (see `git log`) | 5 536 466 (+7 552 from S4's 5 528 914) | 117 716 (+0) | `lib/AgentUi` `Review.h` (`ReviewText`: 4097 B of text and 700 `LineSpan`s in one 8.3 KB block, PSRAM on open; `indexReview`, `reviewPages`, view, layout, draw, `hitReview`, hashes); `AgentMessageActivity` is Review, with a request constructor `(renderer, input, sid, rid)`; `src/activities/agentlink/AgentHold.h` is the hold (touch and Confirm, `armedCue()`), used by Review and the old request screen: S6, S7 and S8 reuse it. Stretch built: a tap on the rail's kind glyph goes to the last page. New glyph size `diff28`. Deviations: a refused answer's cross and reason stay until the next page turn, not 1.5 s; the rail's name is `LabelBold` beside a diff's counts (else `Title`); link lost closes Review (as the old reader did); no side tabs (no Kit component). Until S6 Review opens from a tap in the old request screen's text box (`reviewable()`: rv, or text cut) |
| S6 Focus: Request | done (builds, passes host tests) | `1a19ef19`, `b63ddad9`, `96ac688a` and docs (see `git log`) | 5 541 058 (+4 592 from S5's 5 536 466) | 117 716 (+0) | `lib/AgentUi` `Focus.h` (shell: rail, timer, count pill, side tabs; Request leaf in five variants: approval with diff, plan or text excerpt, options, question, form, notice; a basic Now leaf; lost and refused states; `layoutFocus`, `drawFocus`, `hitFocus`, hashes; 14 tests, 12 scenes); `Review.h` exports `indexReviewText` and `drawReviewLine`, which the excerpt reuses. `AgentDetailActivity` is Focus, same constructor and name; its decision logic (`Button`, `rebuild`, `activate`, picks, `pendingCmd`, `pendingAnswers`, `CMD_FOLD_MS`, `ANSWER_CLEAR_MS`, `switchRequest`, `fetchDetail`, `requestOnly`) is kept: `activate` differs from `4fa968bc` only by a new `Kind::Review` (opens Review), the board conditions and holds are unchanged. S5's temporary text-box tap is gone; the excerpt and the Review button open Review. Paints through `present(renderer, "focus", ...)`. Stretch built: the count pill (tap: next request) and a vertical swipe to the next agent. Deviations: the first paint waits up to 700 ms for the diff body; a form with one pick per question pages on by itself; a refusal's cross and reason stay until the next press. Not built: grant rows look like any other row; no Trail leaf (S7); the Now leaf is basic and `turnLeaf` assumes two leaves |
| S7 Focus: Now, Trail | done (builds, passes host tests) | see `git log` (S7: Kit shared parts, Now and Trail in AgentUi, the activity, docs) | 5 549 150 (+8 092 from S6's 5 541 058) | 117 716 (+0) | `Focus.h`: the Now leaf of 7.7 in full (state, meta, ribbon, summary; cards queued, figures, job, message, question with replies, left out whole in the order queued, figures, question, job, message; the bar's five buttons on, off, armed, refused) and the Trail of 7.8 (`trailMark`, `trailCell`, header, 64-call map, footer); `focusNowActs()` and `focusCommand()` (pure: which acts, what each sends, its hold); `FocusLeaf::Trail`, `FocusHit::Leaf`. `Kit.h` gained the shared ribbon (`ribbonFrom`, `ribbonCall`; a ring round the running call and a small cross on a failed one, as 6.3 says, which the Deck's hero now draws too), `drawTurnChips`, `drawCtxBar`, `drawMetaLine`, `drawSmallCross`, `drawDottedRing`, `TurnChips`, `NO_EXIT`, `CTX_NONE` (moved from `Deck.h`). `AgentDetailActivity`: `Kind::Now` buttons from the view's acts, one `Link` call each; the Trail tab at peer minor 22 or later for a non-job; graph asked for on opening Trail or Now on a working agent, then only on a tap on the leaf when `n` moved (2 s floor), the paint waiting up to 0.5 s for it; refusals clear after 1.5 s (Request leaf too). 10 new host tests (`FocusNowTest.cpp`), 11 scenes (`focus-now-basic` became `focus-now-working`). Stretch built: the lane kind's mark at a fork, the Trail footer. New word: `STR_AGENTS_EARLIER`. Not built: a snoozed mark on the snooze button; the hold-to-type reply has no separate armed cue beyond the inverted row |
| S8 Pulse, Desk, wrap-up | done (builds, passes host tests) | `48009aa3`, `4cb94d04`, `970c344b`, `7c4f07e3`, `38db5e95` and docs (see `git log`) | 5 556 226 (+7 076 from S7's 5 549 150; Folio +67 968 from 5 488 258) | 117 796 (+80) | `lib/AgentUi` `Pulse.h` (`requestDue`, `finishWanted`, `pipOf`, `PulseMemory`, `buildPulseView`, `drawPulse` in three looks and the pips, `bannerHash`/`pipsHash`; `GlowPulse` over a `GlowLight`, `GlowWatch`); Kit pips gained the ring with a dot and the plus. `agentbanner` on Pulse (signatures kept); `src/agentlink/AgentGlow.*` from `agentlinksvc::tick()` and `AgentHold::armedCue()`; settings `pips`, `glow`, `desk` in NVS `alink` with `CMD:ALINK PIPS/GLOW/DESK` and the Legend's last page (new glyph `glow28`, words `STR_AGENTS_PIPS`, `STR_AGENTS_GLOW`); Desk mode on the Deck (`DeskPin`, `DeckHit::Pin`, `RepaintGate::setCosmetic`, `COSMETIC_REPAINT_MS` 60 s, rebuild every 30 s, graph again at most every 30 s). The link keeps a request's `hush` (key 12). Wrap-up: 17 unused glyph sizes out of the generator (no flash change), MVP.md points here, its done-banner test in the new look; MORNING.md complete with H8. Deviations: a finish also pulses at glow 1 for a session armed to notify; a pulse switched off by the user puts the stored brightness back. Not built: the stretch (long press on the pips' corner opens the Deck: it would compete with the page's own long press); the old `nextRefresh(int&)` stays (Keys and Pair use it); the `agentlink` env |

# Folio, second pass: a calm instrument

This is the plan for the second pass over Folio, the AgentLink screens of the reader
([PLAN.md](PLAN.md), [HOME.md](HOME.md), [FUN.md](FUN.md)). The first pass built every screen and
made it safe to answer from. The owner's review of it on the device:

- The screens are busy. They ask the reader to track too much, which contradicts the first line of
  the vision: a calm instrument.
- The little creature is liked, and so is the tamagotchi idea. The glyphs are liked.
- It needs polish, and one aesthetic on every page.
- The pet and the icons should be iterated. They feel separate from the device.
- The overall UX should be iterated too.

This document says why the screens read as busy (§1), turns "calm" into rules a test can check
(§2), defines one visual system (§3), shows three icon directions (§4) and four pets (§5) and
recommends one of each, simplifies every flow with a before and an after (§6), sets the budgets
(§7) and cuts the work into nine streams that are built one at a time (§8).

What does not change: the model, the protocol, the daemon, the refresh policy, and every rule that
keeps an answer safe (§6.12). This pass changes what is drawn and where it is reached, not what a
press does.

Pictures to look at first, all in [`preview/`](preview/):

| Picture | What it shows |
| --- | --- |
| `pet-direction-a.png` to `-d.png` | Four pets, five moods each (§5). First sketches, drawn by `lib/AgentUi/tools/explore.py` |
| `icon-direction-1.png` to `-3.png` | Three icon directions on the same sixteen things, beside the reader's own icons and the first pass (§4) |
| every other picture | The first pass, as built. Each stream replaces the ones of its screens |

## 1. Diagnosis

### 1.1 The counts

Every Folio screen was profiled twice: from its code, element by element, and from its preview
scene, by counting the drawing calls `agentui_preview` records. The table is the second count,
which anyone can repeat (`build/aui/agentui_preview <dir>`, then count the `text`, `glyph` and
frame ops of a scene). A text run is one line of text. For comparison: a page of a book has one
kind of element, its text.

| Scene | Text runs | Glyphs | Frames | Marks (text + glyphs) | Type roles | Glyph sizes |
| --- | --- | --- | --- | --- | --- | --- |
| `home-request` | 21 | 17 | 11 | 38 | 7 | 20, 28, 36, 44, 96 |
| `home-working` | 16 | 23 | 12 | 39 | 8 (every role there is) | 20, 28, 36, 44, 96 |
| `deck-12` (first of 3 pages) | 35 | 28 | 12 | 63 | 5 | 20, 28, 36, 44 |
| `deck-request` (5 agents) | 37 | 26 | 9 | 63 | 5 | 20, 28, 36, 44 |
| `focus-request-command` | 12 | 19 | 6 | 31 | 5 | 20, 24, 28, 36, 44 |
| `focus-request-diff` | 20 | 19 | 8 | 39 | 6 | 20, 24, 28, 36, 44 |
| `focus-now-working` | 16 | 28 | 9 | 44 | 4 | 20, 24, 28, 36, 52 |
| `focus-now-done-ask` | 21 | 21 | 10 | 42 | 5 | 20, 24, 28, 36, 52 |
| `focus-trail-full` | 31 | 79 | 22 | 110 | 3 | 20, 28 |
| `gauges` | 23 | 5 | 8 | 28 | 4 | 20, 28 |
| `legend-1` | 20 | 22 | 4 | 42 | 1 | 28, 36 |
| `review-diff-last` | 3 beside the code | 6 | 3 | 9 | 4 | 20, 28, 44 |
| `pulse-request-more` | 2 beside the book | 2, and the pips | 1 | 4 | 3 | 28, pips of 12 |

The count from the code also takes bars, ticks and rules as elements and comes out higher: 48 on
Home with a request (up to 52), 82 on a Deck of twelve, 41 to 45 on a request, 52 on the Now
leaf, 85 on a full Trail, 50 on Gauges. What the numbers do not show:

- **Home** says "needs you" five times at once: a heavy frame, Blot's bang, the "!" tally, the
  44 px disc and the hourglass.
- **The Deck** draws usage a third time (Home's card, the Deck's dock, Gauges), at a third scale,
  and its hero is 280 or 424 px high depending on how many agents there are.
- **A request** has three focal points (its title, the black Allow, the rule), 112 px of chrome
  above the content (14% of the screen) and 232 to 256 px of answers under it (32%).
- **The Now leaf** tells the state three times (tab, disc, card), and in some states the words
  under its five bar marks are cut ("Notify ...", "Run ag...").
- **Pulse** is small in marks but heavy in form: a framed card with a tab over the page, a band of
  52 px kept free on every book page (6.5%), and pips that are a second set of state marks beside
  the banner's discs.
- **Gauges** hatches its whole body when the link is lost.
- **Review** is already calm. Its head changes font when a diff has counts.

### 1.2 Five causes

1. **Everything is at one level.** The first pass followed "show the state" and showed all of it
   everywhere. Home repeats the Deck (tallies, usage, a hero with a countdown). The Deck repeats
   Focus (model, branch, context, the ribbon of calls). Nothing is behind a tap, so everything is
   in front of the eye.
2. **Many things shout at once.** There are three weights of frame (2, 4 and 6 px), black buttons,
   hatched buttons, 44 and 52 px discs. On Home with a request five different marks say "needs
   you". When five things are urgent, none is.
3. **No shared measure.** Nine button and card heights from 56 to 424 px, three radii and some
   made on the spot, four stroke widths and dashed ones, four styles of bar, three ways to draw a
   container, nine glyph sizes (12, 20, 24, 28, 36, 44, 52, 96, 120), eight type roles of which
   Home uses seven or eight and Focus up to six. The eye reads every difference as meaning, and
   here most differences mean nothing.
4. **Absence is drawn.** A button that does nothing is hatched, and hatch is the heaviest ink on
   the screen. A lost link is shown three ways: a band, dashed tracks, a hatched body. A thing
   that is not there, or cannot be used now, should not be drawn.
5. **The pictures come from two hands.** The reader's own icons are Lucide drawings: a 24-unit
   grid, a 2-unit line, round ends, outlines only. Folio draws the same folder, book, gear,
   Bluetooth rune, plug and moon a second time: heavier (the line grows with the size, to 5 px at
   52 px), with sharp joins, partly filled. Blot's mood marks (a bang, dots, a cross, a plus,
   "zZ") are a third set. So the icons feel separate from the device and the pet feels separate
   from the icons (§4.1).

### 1.3 Faults found on the way

These are fixed by the stream that rebuilds the screen, whatever else it does:

- Home: a question's body overflows its box by 6 px.
- Home and Deck: "100%" does not fit the figure boxes (46 and 52 px wide).
- Deck: a rule is drawn under an empty meta row; the Deck draws its own page dots, not the Kit's.
- Focus and Review each hold a copy of the timer and of the diff counts; `textMid`, `glyphMid`
  and `wrapped` exist in more than one file.
- Kit: `drawSpine` has a branch for `live == false` that nothing calls.
- PLAN.md 7.11 says Desk mode repaints once a minute; the code's floor is five minutes.

## 2. Calm, made concrete

Calm is not a taste here. It is ten rules, and `CalmTest` (stream R1) checks the ones marked with
a T on every preview scene, so a later change cannot make a screen busy again without a test
saying so.

| # | Rule | Measure |
| --- | --- | --- |
| C1 | **One focal point.** A screen has at most one heavy group: the pet (in an empty state with one 48 px glyph beside him), one 48 px glyph, or one answer pair. Everything else is drawn in the 2 px line | T: a scene draws at most two 48 px glyphs, both in one zone, and beside the pet at most one; a 4 px stroke is drawn only inside a 48 px glyph and as the frame or underline of the chosen thing |
| C2 | **A budget of marks.** A mark is a text run or a glyph outside the content block (a message, a command, code, a book, the map, the Legend's rows). The pet is three | T: Home 28, Deck 12 + 3 a row, Focus Request 14, Focus Now 20, Details 22, Review 12, Pulse 8, Gauges 10 + 2 a row, Legend 8 beside its rows. On Home, the Deck and Focus that is a third to a half of the first pass |
| C3 | **A fact once.** A screen says a thing one way. "Needs you" is one mark. Usage is one bar | T: no scene draws the same state glyph twice for one agent; reviewed by eye |
| C4 | **Three levels.** Glance (Home, Pulse) answers "does anything need me?". List (Deck) answers "which one, doing what?". Detail (Focus, Review, Gauges) answers the rest. A level adds to the one above and does not repeat it | the tables in §6 name the level of every fact |
| C5 | **Quiet defaults.** Zero, idle, unknown and "not possible now" draw nothing. No hatched button, no "0", no empty row with a rule | T: no `hatch` op except the lost band and a bar's tail |
| C6 | **One column.** Text starts on the column's left edge or after one of three picture columns: a glyph (indent 64), the pet (112), a book cover (160). A figure or a tag may stand against the column's right edge | T: outside a cell and the sheet, every text run starts at the column edge or an indent, or ends at the column's right edge |
| C7 | **Stable geometry.** A zone keeps its box whatever its content. Nothing folds, no height depends on a count | T: the layout of each screen is equal across its scenes, zone by zone |
| C8 | **Whitespace separates.** Zones are parted by 16 px of paper, or by one hairline when a tap target must end. Never by a frame | T: no frame op outside cells, option rows, the sheet, a book's cover and the page dots |
| C9 | **Words are content.** Names, paths, commands, messages and a sheet's rows are words. A state, a kind and an action are glyphs. A word is never cut to fit a button | T: no text run ends in "..." inside a cell |
| C10 | **Ink is spent on meaning.** Black is small marks and the moment of a hold | every scene at or under 10% ink (`preview/calm.tsv`); a book page with the running head adds under 0.5% |

Progressive disclosure, in one table. "Sheet" is the More sheet of §6.5.

| Fact or action | First pass | Second pass |
| --- | --- | --- |
| Counts of agents by state | Home tallies, Deck | Home: one pip an agent, no figures |
| Usage (5 h, week) | Home head, Deck dock, Gauges | Deck dock as two thin bars, figures on Gauges |
| Context of an agent | Deck rows, Deck hero, Focus | Gauges and Focus Details |
| Model, mode, branch, pull request | Deck hero, Focus Now | Focus Details |
| The calls of a turn (ribbon) | Deck hero, Focus Now | Focus Details, as the map |
| Ages ("12m") | Home, Deck rows, Focus | Focus Now only |
| The countdown of a request | Home, Deck, Focus, Review | Focus and Review heads |
| Always allow, with its rule | on the Request leaf | the sheet, rule shown whole |
| Answer on PC, Read it all | on the Request leaf | the sheet; a tap on the content also opens Review |
| Notify, Snooze, On PC, Run again | five marks on the Now bar | the sheet, as rows with whole words |
| The three leaves of Focus | a row of tabs | three page dots in the head; side keys and swipes as today |

## 3. One visual system

One page of rules. Every screen is built from it, and nothing on a screen is outside it.

### 3.1 Grid and spacing

- The unit is **8 px**. Every box edge is on the 8 px grid, measured from the screen area's
  origin (`screenArea()`, about 466 x 788 at 7, 9).
- The **column** is the area less a 16 px margin on each side: 434 px. All content lives in it.
- A picture stands in a column of its own at the left: a glyph in 48 px (a 32 px glyph is centred
  in it, a 48 px glyph fills it), the pet in 96 px, a book cover in 150 px. Text beside it starts
  at an indent of **64**, **112** or **160 px**. Nothing else starts a line.
- Zones are 16 px apart. Lines that belong together are 8 px apart, or on their line pitch.
- Heights come from a short list: 32 (a foot or notice line, the running head), 56 (the head, a
  one-line row), 72 (a two-line row, a cell, the dock).

### 3.2 Type: three sizes

| Role | Face | Size and pitch | Used for |
| --- | --- | --- | --- |
| **Read** | Noto Sans 14, regular and bold | 29 px on 40 | What you read: a message, a question, a book title. Bold for an agent's name where it leads |
| **Label** | Ubuntu Sans 12, semibold and extrabold | 25 px on 32 | The UI's own voice: names in rows, titles, a sheet's rows, figures |
| **Fine** | Ubuntu Sans 10, semibold and extrabold | 21 px on 24 | Commands, code, paths, a second line, a timer |

Title (33 px) and Tiny (17 px) leave Folio. Nothing is larger than Read, so a screen has no
headline to compete with its content; nothing is smaller than Fine, so nothing is a strain.
Figures are Label. "100%" is 65 px wide in Label, so a figure box is 72 px. The three pitches
(40, 32, 24) are multiples of the unit, so baselines land on the grid. Review's code moves from a
25 px to a 24 px pitch (cap height 14, descender 4: the lines stay clear of each other).

### 3.3 Line: two weights

- **2 px** is the line. Rules, frames, bars' tracks and every glyph at 24 and 32 px use it.
- **4 px** is the emphasis: the one chosen thing (a picked option's frame, the underline under a
  chosen cell) and the 48 px glyphs.
- 6 px, 3 px and dashed lines are gone.

### 3.4 Corners and frames

- One radius: **6 px**, the reader's own (its lists, pop-ups and controls use 6). Discs and dots
  are round. Nothing else has a radius.
- **A frame means "press me".** Only three things are framed: a cell of an action bar, an option
  row, and the sheet. Content is never framed: no card round a message, a request or a book.
- A frame is 2 px. A 4 px frame means chosen (a picked option, a switch that is on).
- An unframed target (a dock glyph, a list row, the lead) shows it is chosen with a 4 px
  underline, 32 px wide, under its glyph.

### 3.5 Black, white, hatch

- The panel shows black and white. Folio draws no grey: real grey needs the slow grey pass and
  cannot be laid over a fast refresh, and the reader's dithered light grey is a third texture.
- **Black fill** is for three things only: small marks (a state disc, a bar's fill, the battery),
  the pet, and a cell while a finger holds it (black with a white glyph, for the length of the
  hold).
- **Hatch** is for two things only: the lost band (one strip, 8 px high, under the head) and the
  projected tail of a usage bar. A thing that does nothing is absent, not hatched.
- White is the default. A screen's ink stays at or under 10% (C10).

### 3.6 The parts (Kit II)

Every screen is built from these and from nothing else. The first Kit's cards, buttons in five
styles, chips, pills, tabs, ribbon and spine go when their last user is rebuilt.

| Part | What it is |
| --- | --- |
| **Head** | 56 px. Left: back (24 px chevron in a 64 x 56 box), then one glyph and a Label name. Right: up to two 24 px marks in 56 px boxes, a timer, page dots, the battery. No rule under it. On a book page it is the running head: 32 px with a hairline (§6.9) |
| **Lost band** | A hatched strip, 8 px high, under the head across the column, and the link glyph struck. The only sign of a lost link, on every screen |
| **Rule** | A 2 px hairline across the column. Used only where two tap targets meet |
| **Row** | A list row: a 32 px glyph in the glyph column, a LabelBold name, and in the 72 px row one Fine line under it. No frame. A one-line row is 56 px |
| **Option row** | A row in a 2 px frame, 56 or 72 px. Picked: a 4 px frame and a check at its right |
| **Cell** | One button of a bar: a 2 px frame, 72 px high, a glyph (32 px, or 48 px for an answer), optionally one whole Label word beside it. Held: black, glyph white. The hold mark (§6.5) sits at its right end |
| **Bar** | Three slots at the bottom of the column, 8 px apart: a left cell, More in the middle (72 px wide), a right cell. Deny is always left, Allow always right, and an act that must be held is always in the right cell. An act that is absent leaves its slot empty, so no cell moves |
| **Dock** | A row of unframed 32 px glyphs in 72 px cells at the bottom of Home and the Deck |
| **Sheet** | A panel over the lower part of the column: 2 px frame, white, option rows of 72 px with whole words (§6.5) |
| **Gauge** | The one bar: a 2 px track, an 8 px solid fill, a pace tick 16 px high, a hatched tail for the projection, and a 72 px figure box |
| **Pips** | One 16 px state mark an agent, 8 px apart, at most 6 and then "+3" in Fine |
| **Page dots** | 12 px dots, at most 7, then "3 / 9" in Fine |
| **Notice line** | 32 px, always at the same place above the bar: a 24 px glyph and one Fine line. Empty when there is nothing to say |
| **Dog-ear** | A folded corner, 24 px, at the bottom right of text that goes on. It means "there is more: tap to read it all" (§4.3) |
| **Tag** | A 24 px glyph and a Fine word with no frame: a timer, a branch, a count |
| **Pet** | Blot in a 96 px box with the state glyph at his upper left (§5) |

### 3.7 Motion on e-ink

- Nothing moves by itself. A paint follows an event: a press, a change of state, a page turn.
- A press is answered by one paint. A hold shows black while it lasts and one paint when it ends.
- The sheet opens with one fast refresh and closes with one, or with the paint of what it did.
- The countdown keeps the steps of the user-test fix (3m, 2m, 1m, 45s, 30s, 15s; NOTES H12.2).
  It is the only clock Folio runs on battery.
- The gates stay as they are: 3 s between urgent repaints, 5 min for cosmetic ones, a clean
  refresh after a frame held 10 min, a half refresh every 15 paints.
- The pet never causes a paint (§5.3).

### 3.8 Tokens

`lib/AgentUi/include/AgentUi/Tokens.h` after R1. Old names stay until the last screen that uses
them is rebuilt (R9 removes them).

| Token | Value | Replaces |
| --- | --- | --- |
| `UNIT` | 8 | `GRID` |
| `MARGIN` | 16 | `PAD` 12 |
| `GAP`, `GAP_ZONE` | 8, 16 | `GAP` 8 |
| `GLYPH_COL`, `INDENT_GLYPH`, `INDENT_PET`, `INDENT_COVER` | 48, 64, 112, 160 | |
| `HEAD_H`, `HEAD_SLIM_H` | 56, 32 | `RAIL_H`, `BANNER_H` 56 |
| `ROW_H`, `ROW1_H` | 72, 56 | `SPINE_H` 72 |
| `LEAD_H` | 168 | `HERO_H` 280, `HERO_TALL_H` 424 |
| `CELL_H`, `DOCK_H` | 72, 72 | `BTN_PRIMARY_H` 96, `BTN_SECOND_H` 72, `BTN_QUIET_H` 64, `BAR_H` 80, `DOCK_H` 64 |
| `FOOT_H` | 32 | |
| `RADIUS` | 6 | `R_CARD` 12, `R_BTN` 10, `R_CHIP` 8 |
| `W_LINE`, `W_HEAVY` | 2, 4 | `W_HAIR` 2, `W_RULE` 4, `W_HEAVY` 6 |
| `GLYPH_S`, `GLYPH_M`, `GLYPH_L` | 24, 32, 48 | 20, 28, 36, 44, 52 |
| `PET` | 96 | |
| `PIP`, `PIP_GAP` | 16, 8 | 12, 6 |
| `FIGURE_W` | 72 | 46, 52 |
| `TOUCH_MIN` | 56 | unchanged |

`Font` gains the names `Read`, `ReadBold`, `Fine` and `FineBold` for `Body`, `BodyBold`, `Code`
and `CodeBold` (the same values, so the metrics do not move). `Title` and `Tiny` stay in the enum
for the older screens until R9.

While both generations exist, the second pass's tokens and parts live in the namespace
`agentui::v2` (`v2::ROW_H`, `v2::drawHead`), because some names are taken with other values
(`DOCK_H` 64, `W_HEAVY` 6) or by the first Kit (its bar, pips and page dots). A screen is
converted when it uses nothing of the first generation. R9 deletes the first generation and
lifts `v2` out.

## 4. Iconography that belongs to the device

### 4.1 Why the icons feel separate

They are separate. Measured on the masks the firmware links:

| | The reader's own icons | Folio, first pass |
| --- | --- | --- |
| Source | Lucide drawings (ISC licence), rasterised by the SDK | drawn in `scripts/gen_agent_glyphs.py` |
| Grid | 24 units | 24 units |
| Line | 2 units: 2 px at 24 px, 3 px at 32 px | grows with the size: 2 px at 20, 3 at 28, 4 at 36, 5 at 44, 5 to 6 at 52 |
| Ends and joins | round | sharp |
| Fill | none: outlines only | mixed: outlines, solid discs, solid parts |
| Sizes | 24, 32 | 12, 20, 24, 28, 30, 34, 36, 44, 48, 52, 96, 120 |

Folio draws nine things the reader already has (folder, file, book, library, gear, Bluetooth,
plug, refresh, moon) a second time in the heavier hand. Blot's mood marks are a third set, and
the 12 px pips a fourth. The top two rows of each `icon-direction` picture show the two hands
side by side.

### 4.2 Three directions

Each direction draws the same sixteen things: five states (idle, working, done, needs you,
failed), six kinds of request (run, edit, read, search, question, agent) and five objects (folder,
bell, monitor, keyboard, more). The pictures show them at 24, 32 and 48 px, the states also as
16 px pips, and every size as the panel shows it.

**Direction 1. Print: the page's own things.** ![Print](preview/icon-direction-1.png)

- Grid 24. Line 2 px at 24 and 32 px, 4 px at 48 px.
- Straight strokes only, except a lens and a disc. Corners are square or cut at 45 degrees, the
  angle of a folded corner. Ends are square.
- Three motifs carry it: the sheet with a folded corner, the ribbon with a notch, the torn edge.
- The states are pages: blank (idle), filling with lines (working), checked (done), a ribbon with
  a bang (needs you), torn with a cross (failed).
- For: it is the language of a book, and one motif runs through the set.
- Against: the five states share one outline, so they cannot be told apart at a glance and not at
  all at 16 px (the pips row of the picture shows it). It is a third hand beside the reader's own
  icons, so it does not close the gap. The cut corners read as technical, not as paper.

**Direction 2. House line: the reader's own drawings, ink for the states (recommended).**
![House line](preview/icon-direction-2.png)

- Every thing and every action is a Lucide drawing, taken from the same source as the reader's
  menus: 24-unit grid, round ends, round joins, outline only.
- The line is measured in pixels, not units: **2 px at 24 and 32 px, 4 px at 48 px**. A drawing
  scaled up no longer takes a heavier line with it, so a screen never shows a third weight.
- Three sizes: 24 px beside text and in the head, 32 px in rows, cells and the dock, 48 px for the
  one focal mark.
- The five states are the exception, and they are ink: a ring (idle), a ring with its right half
  filled (working), a ring with a check (done), a solid disc with a paper bang (needs you), a
  solid disc with a paper cross (failed). At a glance they differ by mass: empty, half, full.
  This is the part of the first pass's glyphs that worked, kept.
- The pips are the same five drawings at 16 px. One set of state marks, at four sizes.
- The rule to remember: **line is the device, ink is the agents.** A line glyph says what a thing
  is. An ink mark says how an agent is.
- For: Folio and the reader's menus are drawn by one hand, from one source. All of the about
  sixty things Folio needs exist as Lucide drawings (checked: §4.4). Its things are outlines, so
  the state marks and the pet are the only ink on a screen.
- Against: by itself it is anonymous. The character has to come from the pet, the states and one
  paper motif (§4.3).

**Direction 3. Ink: the pet's construction.** ![Ink](preview/icon-direction-3.png)

- Every glyph is a solid shape with round corners, built like Blot from discs, ellipses and
  round boxes. The detail is paper showing through, 2 px wide.
- For: one family with the pet. Strong at small sizes.
- Against: the most ink (on these sixteen at 24 px: 45% of their boxes, against 30% for the house
  line and 21% for print). The states lose their contrast: done, needs you and failed are all
  solid discs. And it is the heaviest possible neighbour for the reader's thin icons: it widens
  the gap the owner saw.

### 4.3 Recommendation

Direction 2, with two additions.

1. **The states stay ink** (above), and **the pet's marks are the state glyphs** (§5). So there
   is one state vocabulary on Home, the Deck, Focus, Pulse and beside the pet.
2. **One motif from print: the dog-ear.** A folded corner, 24 px, drawn in the 2 px line at the
   bottom right of text that goes on. It replaces the eye-and-chevron foot, the "more" chevrons
   and the corner tab of the first pass. It is what a reader does to a page, and it is the only
   mark in Folio that is not a Lucide drawing, a state or the pet.

Directions 1 and 3 stay as sheets. `lib/AgentUi/tools/explore.py` keeps them drawable.

### 4.4 The set

Sizes: every glyph exists at 24 px. The ones a row, a cell or the dock draws also at 32 px. The
states, check, cross, Bluetooth and Bluetooth off, monitor-check and monitor-off, and download
also at 48 px. The five states also at 16 px. A 24 px mask is 72 B, 32 px 128 B, 48 px 288 B:
about 66 + 28 + 12 masks and the pips come to 12.0 KB, and with the pet (5.2 KB) to 17.1 KB. The
first pass's list is 36.2 KB.
Both figures leave out the passkey digits (8 KB), which do not change.

Lucide file names (`lib/AgentUi/tools/lucide/`, version 1.89.0, with its licence):

| Folio's name | Lucide | Folio's name | Lucide |
| --- | --- | --- | --- |
| run | `terminal` | monitor | `monitor` |
| edit | `pencil` | monitor_off | `monitor-off` |
| read | `file-text` | monitor_ok | `monitor-check` |
| search | `search` | eye | `eye` |
| web | `globe` | keyboard | `keyboard` |
| agent, bot | `bot` | stop | `square` |
| question | `circle-question-mark` | bell, bell_on | `bell`, `bell-ring` |
| plan | `list-checks` | snooze | `moon` |
| git | `git-branch` | rerun | `rotate-cw` |
| tests | `flask-conical` | queue | `list-plus` |
| mcp | `plug` | send | `send` |
| other, more | `ellipsis` | back, next | `chevron-left`, `chevron-right` |
| check, cross | `check`, `x` | accept | `chevrons-right` |
| always | `check-check` | bolt | `zap` |
| plug (the USB link) | `usb` | pin | `pin` |
| bt, bt_off | `bluetooth`, `bluetooth-off` | legend | `info` |
| spark (agents) | `sparkle` | trail (details) | `waypoints` |
| pr | `git-pull-request` | files | `files` |
| clock, hourglass | `clock`, `hourglass` | warn | `triangle-alert` |
| folder | `folder` | bubble | `message-square-text` |
| diff | `diff` | glow | `sun` |
| library, gear | `library`, `settings` | transfer | `arrow-up-down` |
| puzzle | `blocks` | home | `house` |
| gauges | `gauge` | book (no book yet) | `book-open` |
| update | `download` | backspace | `delete` |
| undo, continue | `undo-2`, `play` | commit | `git-commit-horizontal` |

First-pass names that the table does not list take these drawings until their screens are
rebuilt: `yes` and `no` are `check` and `x`, `explain` is `circle-question-mark`,
`monitor_off_thin` is `monitor-off`, `pin_on` is `pin` (from R4 a pin that is on shows the 4 px
underline).

Not Lucide: the five states and their pips (ink, below), the hold marks (a thin ring with a heavy
arc, kept from the audit, redrawn with the 2 px ring), the dog-ear (two strokes, drawn by the
Kit), the Colophon's dial, the passkey digits, and the pet.

The states, on the 24-unit grid (as `ink_state` in `explore.py` draws them):

| State (glyph name) | Drawing |
| --- | --- |
| idle (`idle`) | a circle of radius 10 at 12, 12, stroked |
| working (`work`) | the same, and the half disc right of x = 12 filled |
| done (`done`) | the same, and the stroke 8.2, 12.3 to 10.9, 15.0 to 15.8, 9.6 |
| needs you (`wait`) | the disc filled; in paper a stroke 12, 6.8 to 12, 12.8 and a dot at 12, 16.6 |
| failed (`error`) | the disc filled; in paper the strokes 8.6, 8.6 to 15.4, 15.4 and 15.4, 8.6 to 8.6, 15.4 |

The first pass has a sixth state glyph, `question`, a disc with a question mark. It goes: a
waiting question is "needs you" (`wait`), and the kind glyph beside it says it is a question.
Five states, five moods of the pet. Until its last first-pass user is rebuilt, `question` at the
state sizes is the `circle-question-mark` drawing.

## 5. The pet

The owner likes the little creature and the tamagotchi idea. What is wrong with him today is not
his looks. He is decoration: he sits on Home beside a tally that says the same thing, his mood
marks are a private set (a bang, dots, a cross, a plus, "zZ"), and five moods are five whole
masks. Each direction below is judged on three things: is he the status or beside it, does he
belong to the reader, and what does he cost.

### 5.1 Four directions

Each has the five moods the model already gives (`agentui::moodOf`: alert, sad, busy, happy,
asleep). All four are drawn by `explore.py`.

**A. Blot II, the ink drop refined (recommended).** ![Blot II](preview/pet-direction-a.png)

- The same creature, redrawn: a smooth drop with a leaning tip, two feet, the same eyes.
- Moods: asleep (lids down), happy (smiling lids, a smile), busy (eyes to the side, a flat
  mouth), alert (wide eyes, a small round mouth), sad (drooping lids, a frown).
- **His mark is the state glyph**, 24 px, at his upper left: done, working, needs you, failed.
  Asleep has no mark. The private marks go.
- He is built in layers: one body, and one small face drawn in white over it. So a mood is a
  288 B face, not a 1 152 B mask, and he can have more than one body.
- Home: he is the picture of the agents zone, and with his mark he is the status. The disc, the
  tallies and the heavy frame that said the same are gone. A tap on him opens the Deck.
- Deck: he is not on a Deck that has agents. On an empty or quiet Deck he sits in the lead's
  place, asleep. He also draws every empty state with one glyph beside him: never paired
  (Bluetooth), Bluetooth off, no PC, handed to the PC, an update running.
- Colophon: he sleeps on the sleep page, with his age under him ("day 12").
- Cost: three bodies and six faces, 5.2 KB (today: five moods, 5.9 KB). About 3 200 black
  pixels (3 400 full grown), under 0.9% of the panel.

**B. Leaf, the page creature.** ![Leaf](preview/pet-direction-b.png)

- A sheet with a folded corner, two dots for eyes, two short legs, drawn in the 4 px line.
- Moods are things that happen to paper: the corner folds deep (asleep), the page fills with
  lines (busy), the corner turns black like a flag (alert), the edge tears (sad).
- Home: stands in the agents zone. Deck: the lead's place when it is empty. Colophon: lies flat
  under the dial, a page of the day.
- For: he is made of the reader's own material and drawn in the icons' line. The least ink: a
  fifth of his box, where the other three fill a third.
- Against: a sheet of paper with eyes is the most common mascot there is. His face is small.
  He replaces a creature the owner likes.

**C. Tassel, the bookmark sprite.** ![Tassel](preview/pet-direction-c.png)

- A ribbon that hangs from the rule above it. Its length and its tail are the mood: short and
  tucked in (asleep), tails spread (happy), swinging (busy), long and stiff (alert), frayed (sad).
- Home: hangs from the top of the agents zone. Pulse: he could be the mark on a book page, a
  ribbon looking over the top edge. Colophon: lies across the dial.
- For: the strongest tie to the reader. No other device has this pet.
- Against: his face is 9 units wide and does not read below 96 px. A ribbon can do little: his
  five moods are harder to tell apart than Blot's. He replaces a creature the owner likes.

**D. Pot, the ink-pot critter.** ![Pot](preview/pet-direction-d.png)

- A jar of ink with a face in the ink. The cork is the mood: on (asleep), tipped like a hat
  (happy), off with a pen dipping in (busy), popped (alert), off and nearly empty with a drop
  spilt (sad).
- Tamagotchi: the level of ink rises over the days.
- For: growth is a quantity you can read. He is Blot's home, so the two could live together.
- Against: a container, not a companion: the face is behind glass, and the cork is a small
  part to carry five moods. He replaces a creature the owner likes.

### 5.2 Recommendation

**A, Blot II.** The owner likes him, and what made him feel apart was not his body but his marks
and his place. Both are fixed: his marks are the state glyphs every other screen draws, and on
Home he is the status instead of sitting beside it. He is the one large ink shape on any screen,
which is the rule of §4.3 said with a face: line is the device, ink is the agents. He is also the
cheapest to build and to store. B, C and D stay as sheets.

One idea from D is worth keeping for later: the ink level as a second, slower sign. It is in
§9 as a question, not in a stream.

### 5.3 Tamagotchi touches that cost no refresh

The rule of FUN.md stays: **a feature may not cause a refresh.** Each touch below rides a paint
that happens for another reason.

| Touch | When | What changes | Refreshes | State |
| --- | --- | --- | --- | --- |
| Mood | every paint of Home, a quiet Deck, the Colophon | face and mark | 0 | none: derived from the model |
| Waking | the first paint of Home after the reader wakes, unless the mood is alert or sad | the waking face: one eye open, a yawn. The next paint, whenever it comes, shows the mood | 0: the wake paint | 1 flag in RAM |
| Thanks | you answered a request on the reader | he is happy on the next paint of Home or the Deck, once, even if agents work | 0 | 1 flag in RAM |
| Growing | his age is the count of days on which a turn finished | three bodies: a droplet (days 1 to 6), Blot (7 to 29), Blot with a curl and a drop (30 on) | 0 | `alink/age`, 2 B in NVS, written at most once a day when the day ledger rolls |
| His age | the Colophon | "day 12" in Fine under him | 0: the sleep screen's own paint | the same |
| Sleeping with the reader | the Colophon | always asleep there | 0 | none |

He never announces that he grew. One morning he is different.

With the Fun setting off there is no pet: his box on Home shows the lead agent's state glyph at
48 px, so the layout does not move.

### 5.4 Construction

- Bodies: `BLOT_BODY[1..3]` in `explore.py`, 96 px masks. The belly is an ellipse (centre 12,
  15.4, radii 7.8 and 6.9); the tip is the hull of five discs from (12, 14.8, r 7.2) to (14.9,
  3.2, r 0.8), which gives a smooth lean; two feet.
- Faces: `BLOT_FACE`, six of them (five moods and waking), each a 48 px mask placed at 24, 40 in
  his box and drawn in white (`Canvas::glyph` with `ink = false`). The alert eyes take radius 2.8
  so every face fits its mask; the generator fails if a face has ink outside it.
- The mark: the 24 px state glyph at 2, 2 in his box.
- The Kit draws him with one call: `drawPet(canvas, box, mood, stage, waking)`.

## 6. The screens, before and after

In the sketches: `(!)` needs you, `(~)` working, `(v)` done, `(x)` failed, `( )` idle; `[ ]` a
frame; `====--` a gauge; `>_` and other two-letter marks are glyphs. Sizes are in px of the
480 x 800 panel. Each "after" names its level (C4) and its budget of marks (C2).

### 6.1 Home (glance)

Before, with a request waiting (38 marks, 11 frames):

```
+----------------------------------------------+
| (bt) <pc>                         [::]  [#=] |  rail 56: link, host, Legend, battery
|+============================================+|  card, 6 px frame when a request waits
||  ,--.   (!)2   (~)1   (v)1   ( )1        > ||  Blot with "!", four tallies, a chevron
|| (o o)!  5h [####----] 42%  wk [##----] 18% ||  two bars, two figures
||--------------------------------------------||
|| (!) webapp                       [hg] 2m   ||  hero: 44 px disc, name, countdown
|| >_ Run shell command                       ||  kind, title
|| *  Build, then run the unit tests once     ||  the agent's note
||    npm run build && npm test -- --watch=   ||  the command, two lines
||                                  (c) 1m    ||  age
|+============================================+|
|+--------------------------------------------+|  books card
|| [cover]  Moby-Dick; or, The Whale          ||
|| [     ]  Herman Melville                   ||
|| [     ]  [########----------]  42%         ||
|+--------------------------------------------+|
|[  |||\  ] [   <>   ] [   ^v   ] [   ()   ]   |  dock 72: four framed buttons
+----------------------------------------------+
```

After (at most 28 marks, no frame):

```
+----------------------------------------------+
|  (bt)                             (i)   [#=] |  head 56: link, Legend, battery
|                                              |
|  (!),--.     webapp                          |  the pet with the state mark; the name
|    (o o)     >_ Run shell command            |  kind and title, at most two lines
|    `-..-'                                    |
|              (~) (~) (v)                     |  the other agents, one pip each
|  ------------------------------------------  |
|  [cover]     Moby-Dick; or, The Whale        |
|  [     ]     Herman Melville                 |
|  [     ]                                     |
|  [     ]     ########------------            |  how far, no figure
|  ------------------------------------------  |
|  The Dispossessed                            |  three more books, always
|  Piranesi                                    |
|  A Wizard of Earthsea                        |
|                                              |
|     |||\        *         ^v         ()      |  dock 72: no frames
+----------------------------------------------+
```

- **Goes:** the host name, the tallies, the chevron, both usage bars, the hero's disc, countdown,
  note, command and age, both cards' frames, the dock's frames, the progress figure, the fold.
- **Merges:** Blot and the state disc are one thing: the pet with the state mark.
- **Behind a tap:** everything about an agent beyond its name and what it asks. A tap on the pet
  opens the Deck. A tap on the name and title opens Focus on that agent when it waits or works,
  else the Deck. Nothing on Home answers a request.
- **Stable:** the zones are 184, 226 and 168 px whatever is in them. With no agent the pet sleeps
  and the two lines are empty. Never paired: the pet, a 48 px Bluetooth glyph and one Label line.
- **Zones** (y from the area's top): head 0, agents 64 to 248 (pet at 16, 72; name at indent 112,
  y 72; title lines from y 112; pips at y 192), rule 256, book 272 to 498 (cover 150 x 226; text
  at indent 160; gauge on the zone's last line), rule 506, recent books 514 to 682 (three rows of
  56), dock 716 to 788.
- **Keys and the urgent set** stay as in HOME.md. The chosen zone shows the 4 px underline.

### 6.2 Deck (list)

Before, five agents and a request (63 marks):

```
+----------------------------------------------+
| <  (bt) <pc>                      [g]   [#=] |  rail
|+####----------------------------------------+|  hero 280 (424 with four agents or fewer)
||   (!) webapp                     [hg] 2m   ||
|| >_ Run shell command                       ||
|| *  Build, then run the unit tests once     ||
||    npm run build && npm test -- --watch=   ||
||                                  (c) 1m    ||
|| <model> [m] [br] feat/login  128  62 [==-] ||  model, mode, branch, PR, context
|+--------------------------------------------+|
| (!) api                                  5m  |  rows of 72: state, name, age,
|     ?  Which port should the      88 [===-]  |    a line, context figure and bar
| (x) notes                                3h  |
|     npm test failed in 3 suites   12 [=---]  |
| (~) firmware                            14m  |
|     [ed][>_][rd]                  48 [==--]  |    or the last calls
| (v) infra                                1h  |
|     [f]3  +40 -12  [t][v][c] 12m  31 [=---]  |    or the turn's figures
| ( ) docs                                 2d  |
| 5h [##########------------] 42%  (c) 2h10    |  dock 64: usage, a second time
| wk [####------------------] 18%  (c) 3d5h    |
+----------------------------------------------+
```

After (12 marks and 3 a row: 27 here):

```
+----------------------------------------------+
| <  (bt) <pc>                            [#=] |  head 56
|                                              |
|  (!)   webapp                                |  the lead, 168, always: 48 px state,
|        >_ Run shell command                  |    name, up to three lines
|        npm run build && npm test             |
|  ------------------------------------------  |
|  (!)   api                                   |  rows of 72: state, name, one line
|        Which port should the server use?     |
|  (x)   notes                                 |
|        npm test failed in 3 suites           |
|  (~)   firmware                              |
|        Edit src/ota/delta.rs                 |
|  (v)   infra                                 |
|        Bumped the base image                 |
|  ( )   docs                                  |
|                                              |
|                    o . .                     |  page dots, only with more pages
|    5h ====--          (i)          -o-       |  dock 72: usage as two bars, Legend,
|    wk =-----                                 |    the Desk pin (on USB power)
+----------------------------------------------+
```

- **Goes:** the hero's frame, corner tab, countdown, note, age and meta row; the rows' ages,
  context bars, call chips and turn figures; the dock's figures and reset times; the rail's
  Gauges mark (the dock's bars open Gauges).
- **Merges:** a row's second line is one Fine line whatever the state: what it asks, what it does,
  how it ended. The lead is a row grown tall, not a different thing.
- **Behind a tap:** a row or the lead opens Focus. Usage figures, context: Gauges. Model, branch,
  calls: Focus Details.
- **Stable:** the lead is 168 px for any number of agents. Six rows follow on the first page and
  eight on the next, so twelve agents take two pages where they took three.
- **Zones:** head 0, lead 64 to 232, rule 240, rows from 248, foot 680 to 712, dock 716 to 788.
- **Empty states:** no live agent: the pet asleep in the lead's place. Never paired, or Bluetooth
  off: the pet and one 48 px glyph. No sentence. With the Fun setting off the 48 px glyph stands
  alone (linked and quiet: the monitor with a check).

### 6.3 Desk mode (list, on a stand)

Before, a row:

```
| (~) firmware                            14m  |  ages count up, so the Deck repaints
|     [ed][>_][rd]                  48 [==--]  |    every 5 min for nothing new
```

After:

```
|  (~)   firmware                              |  one line a row, the name in Read bold,
|  (v)   infra                                 |    no ages: a repaint only when a
|  ( )   docs                                  |    state changes
```

- Desk mode is the Deck with one-line rows of 56 px and the pin in the dock underlined. Nothing
  else differs.
- No age is drawn, so the Desk hash changes only with a state, a name, a row's line or a usage
  bar that moved by a 5% step. On a quiet desk the panel is not refreshed at all. The 5 min
  cosmetic floor stays in the code as the upper bound, and PLAN.md 7.11 is corrected to say
  5 min.

### 6.4 Gauges (detail)

Before (28 marks, three type sizes for figures):

```
+----------------------------------------------+
| <  <pc>                                 [#=] |
| 5h                                      42%  |  the figure in Title
| [#################------------------------]  |
| (c) 2h10   (r) 17:55                         |
| wk                                      91%  |
| [######################################---]  |
| (c) 1d2h   (r) 3d5h                          |
| api      <model>     [#########-]       88%  |
| webapp   <model>     [######----]       62%  |
| firmware <model>     [#####-----]       48%  |
+----------------------------------------------+
```

After (10 marks and 2 a row):

```
+----------------------------------------------+
| <  (g)                                  [#=] |  head
|  5h    ===========|------------        42%   |  one gauge: fill, pace tick, figure
|        (c) 2h10                              |    time to the reset
|  wk    =======================|--      91%   |
|        (c) 3d5h                              |
|  ------------------------------------------  |
|  api             =================--   88%   |  context, one row of 56 an agent
|  webapp          ============-------   62%   |
|  firmware        =========----------   48%   |
+----------------------------------------------+
```

- **Goes:** the host name, the model word in each row, the second time tag, the Title figures.
- **Merges:** one gauge part for usage and for context; one figure role (Label, 72 px box).
- **Lost link:** the lost band under the head. The gauges keep their last values; the body is not
  hatched. Unknown is drawn as an empty track with no figure, never as 0.
- Only Back leaves the screen, as today.

### 6.5 Focus: the shell, the Request page and the sheet (detail)

Before (31 to 39 marks; 112 px of chrome, 248 px of answers):

```
+----------------------------------------------+
| <  infra                   [hg] 1m  [g] [#=] |  rail 56
|        (!)        |        (~)               |  tabs 56
|  ==================                          |
| >_ Run shell command                         |  title
| *  Build the release and run it with the     |  note
|+--------------------------------------------+|
|| cargo build --release --locked --target    ||  content box, 300 px
||  x86_64-unknown-linux-gnu &&               ||
||  RUST_LOG=agentlink=debug ./target/        ||
||                                  (eye) >   ||
|+--------------------------------------------+|
| [f] infra  [br] fix/retry                    |  context
|+--------------------+ +####################+ |
||         x          | |######## v ########o| |  deny, allow (black, hold 1 s) 96
|+--------------------+ +####################+ |
|+--------------------------------------------+|
|| vv  Bash(cargo build:*)              [f] o ||  always (hold 1.5 s) 72
|+--------------------------------------------+|
|+--------------------+ +--------------------+ |
||        [pc]        | |       (eye)        | |  on PC, read it all 64
|+--------------------+ +--------------------+ |
+----------------------------------------------+
```

After (at most 14 marks; 56 px of chrome, 72 px of answers):

```
+----------------------------------------------+
| <  infra                  [hg] 1m  o . . [#=]|  head 56: timer, page dots
|                                              |
|  >_    Run shell command                     |  title 56
|        Build the release and run it with the |  the agent's note, Fine
|  cargo build --release --locked --target     |  the content, no box: 21 lines of
|   x86_64-unknown-linux-gnu &&                |    Fine where 10 to 15 fitted
|   RUST_LOG=agentlink=debug ./target/         |
|   x86_64-unknown-linux-gnu/release/          |
|   agentlinkd --trace /tmp/t                  |
|                                              |
|                                           /| |  a dog-ear, only if there is more
|                                              |  notice line 32, empty
| +----------------+ +------+ +---------------+|
| |       x        | | ...  | |      v      o ||  deny, more, allow (hold 1 s) 72
| +----------------+ +------+ +---------------+|
+----------------------------------------------+
```

The sheet, after a tap on More:

```
|   x86_64-unknown-linux-gnu &&                |
| +------------------------------------------+ |  one fast refresh; it covers the bar
| | vv   Always allow                      O | |  hold 1.5 s. The rule whole, with
| |      Bash(cargo build:*)                 | |    its scope and its breadth
| |      [f] this project   [=] this command | |
| | [pc] Answer on the PC                    | |  tap
| | (e)  Read it all                         | |  tap: opens Review
| +------------------------------------------+ |
+----------------------------------------------+
```

- **Goes:** the tabs row (the three leaves are three pages: side keys and sideways swipes as
  today, three dots in the head show where you are, a tap on the dots turns to the next); the
  content's frame; the context row (it is on Details); the black Allow.
- **Merges:** Allow, Deny and More are one bar of three cells with one look. Deny is left, Allow
  right, as the audit fixed it. Both answer glyphs are 48 px: the pair is this page's one heavy
  group (C1), and neither answer is drawn stronger than the other.
- **Behind a tap:** Always allow, Answer on the PC and Read it all are rows of the sheet, with
  whole words. A tap on the content also opens Review.
- **The hold** shows as before: the hold mark at the right end of the cell or row that must be
  held, black while a finger is on it, "Hold to confirm" on the notice line after a first short
  press.
- **Several requests:** a "1/3" tag at the right of the title row, tap for the next, as today.
- **Options and questions:** option rows of 56 px in the content block. A question's option rows
  (`drawPickRow`) have a 2 px frame, 4 px when picked, and a mark at the right: a circle for a
  single choice, a square for a multi-choice, filled when picked. An option's description takes a
  second line (Fine) when every row of the question fits tall; otherwise no row shows one. A Text
  or Number question (proto 0.32) has one answer row instead, and a question with Other has an
  Other row last ([MVP.md](../MVP.md#questions-on-the-reader)). Send takes the bar's right cell
  once a form is complete.
- **Zones:** head 0, title 64 to 120, note 120 to 152 (kept empty when there is none), content
  160 to 668, notice 676 to 708, bar 716 to 788. The sheet is anchored at 788 and is 264 px high
  with three rows (the Always row is 104).
- **The sheet's rules:** it opens with one fast refresh and takes no press for 500 ms after its
  paint. It covers the bar, so nothing under it can be pressed. A tap above it, Back or a swipe
  down closes it and does nothing else. Side keys move the 4 px frame; Confirm acts on the
  framed row (a hold where the row needs one). A change of request, session or rule closes it and
  drops any hold.

Where each act of the first pass lives (`FocusAct`; the Now page's acts are built in R6):

| Act | Second pass |
| --- | --- |
| Allow (hold 1 s), Send (hold 1 s) | the bar's right cell |
| Deny, Dismiss | the bar's left cell |
| Option, Toggle | option rows in the content block; an option that grants holds 1.5 s, as today |
| Answer (proto 0.32) | a Text or Number question's box, or the Other row: a tap opens the answer keyboard |
| Always (hold 1.5 s) | the sheet's first row |
| On PC | the sheet: "Answer on the PC" |
| Review | the sheet: "Read it all"; a tap on the content |
| Keys | the Now bar's left cell: Type |
| Stop (hold 1 s) | the Now bar's right cell, while the agent works |
| Reply (hold 1 s) | reply rows in the Now page's content block |
| Message | a tap on the message opens it in Review |
| Unqueue | the cross of the queued row |
| Bell, Snooze, On PC, Rerun (hold 1 s) | the Now page's sheet |

An act that the request or the PC does not offer has no cell and no row: its slot stays empty
and the other cells do not move. More is drawn only when the sheet has a row.

### 6.6 Focus: the Now page (detail)

Before (44 marks):

```
+----------------------------------------------+
| <  firmware                        [g]  [#=] |  rail
|        (~)        |       [tr]               |  tabs
| (~~) 14m                       71 [=====--]  |  52 px disc, age in Title, context
| <model> [m] [br] ota-delta           [pr] 77 |  meta line
| [e][>][r][r][e][>][s][s][s][r][e][>]         |  ribbon: twelve calls
| Applying the patch to the                    |  summary
| second slot and checking its h...            |
|+--------------------------------------------+|
|| [b] I moved the retry logic                ||  message card
||     into its own module and                ||
||     gave it a cap of five dou...     (eye) ||
|+--------------------------------------------+|
|+------+ +------+ +------+ +------+ +------+  |
|| [kb] | | [pc] | | [st]o| | [be] | | [mo] |  |  five cells, words in Tiny
|| Type | |On PC | | Stop | |Notify| |Snooze|  |
|+------+ +------+ +------+ +------+ +------+  |
+----------------------------------------------+
```

After (at most 20 marks):

```
+----------------------------------------------+
| <  firmware                        . o . [#=]|  head
|                                              |
|  (~)   Applying the patch to the second      |  the state at 48 px, what it is
|        slot and checking its hash       14m  |    doing, its age
|                                              |
|  I moved the retry logic into its own        |  the last message in Read, no card:
|  module and gave it a cap of five            |    13 lines, a dog-ear if longer
|  doublings. The tests pass.                  |
|                                              |
|                                              |  notice line
| +----------------+ +------+ +---------------+|
| | [kb]  Type     | | ...  | | [st]  Stop  o ||  type, more, stop (hold 1 s)
| +----------------+ +------+ +---------------+|
+----------------------------------------------+
```

- **Goes:** the tabs, the 52 px disc with the age in Title, the context bar, the meta line, the
  ribbon, the message card's frame, three of the five cells, the Tiny words.
- **Merges:** one state block for every state: the state glyph, one or two lines, the age. Under
  it one content block: the last message, or the question with its reply rows, or the error, or
  the job. The states differ in what the block holds, not in how the page is built.
- **Behind a tap:** On PC, Notify when done, Snooze 30 min and Run again are rows of the sheet,
  with whole words and a 4 px frame when on. Model, mode, branch, pull request, context, the
  turn's figures and the calls are on Details.
- **Words stay where the user test asked for them:** Type and Stop keep a whole Label word beside
  the glyph. Stop is drawn only while the agent works; its slot is empty otherwise, so nothing
  moves when a turn ends. A translation that does not fit its cell is left out, never cut.
- **A queued message** takes the last row of the content block, with its cross (tap: drops it).
  The message above it then has 11 lines.
- **Zones:** head 0, state 64 to 136, content 144 to 668, notice 676 to 708, bar 716 to 788.

### 6.7 Focus: Details (the Trail leaf)

Before: 110 marks with a full map. After: at most 22 marks and the map.

```
+----------------------------------------------+
| <  firmware                        . . o [#=]|
|  [bo]  <model>   [m] plan                    |  four lines of tags, Fine
|  [br]  ota-delta        [pr] 77              |
|  ctx   ==============------            71%   |
|  (c) 14m    [f] 3    [df] +40 -12            |
|  ------------------------------------------  |
|  o--o--o--o                                  |  the map, redrawn in the 2 px line:
|      `--o--o--(~)                            |    24 px kind glyphs, lanes for
|                                              |    sub-agents
|  >_  cargo test    done    [pc]              |  foot: the picked call, else empty
+----------------------------------------------+
```

- This page takes what Home, the Deck and Now gave up: the meta line, the context, the turn's
  figures. It is the one place for them.
- The footer's counts go. The foot line shows the picked call only.

### 6.8 Review (detail)

Before, a last page (9 marks):

```
+----------------------------------------------+
| <  webapp         [df] +19 -2     [hg] 15s   |  rail: the name changes font with counts
|   #[test]                                    |
|   fn backs_off() {                           |  code, 25 px pitch
|       let mut r = Retry::new();              |
|                   o o o o #                  |  page dots
|+--------------------+ +####################+ |
||         x          | |######## v ########o| |  deny, allow 96
|+--------------------+ +####################+ |
+----------------------------------------------+
```

After (at most 12 marks):

```
+----------------------------------------------+
| <  webapp                     [hg] 15s  [#=] |  head: one font
|  [df]  src/net/retry.rs            +19 -2    |  path line 32
|   #[test]                                    |
|   fn backs_off() {                           |  code, 24 px pitch
|       let mut r = Retry::new();              |
|                   . . . . o                  |  foot 32: dots, or a notice
| +----------------+          +---------------+|
| |       x        |          |      v      o ||  the Focus bar's two answer cells
| +----------------+          +---------------+|
+----------------------------------------------+
```

- Review was the calm screen of the first pass and changes least. Its head no longer changes
  font: the diff counts move to a path line. Its foot line is always in the same place. Its last
  page has the two answer cells of the Focus bar in the same boxes, so the answers are where the
  hand learned them. More is not drawn there: Always and Answer on the PC stay on the Request
  page, as in the first pass.
- The 500 ms guard after a page turn stays. Answered elsewhere: the cells are absent and the
  monitor-check glyph stands in the notice line with one Label line.
- 27 lines a page, 23 on a last page.

### 6.9 Pulse: a book page (glance)

Before:

```
+----------------------------------------------+
| +###+--------------------------------------+ |  a banner of 48 in a band of 52: a
| |(!)| webapp                     [>_]  >   | |    black tab, a framed card
| +###+--------------------------------------+ |
|  It was the best of times, it was the        |
|  worst of times, it was the age of           |
```

After:

```
+----------------------------------------------+
|  (!) webapp  Run shell command      (~) (v)  |  a running head of 32: state, name,
|  ------------------------------------------  |    title, the others as pips
|  It was the best of times, it was the        |
|  worst of times, it was the age of           |
```

- A printed book has a running head: a quiet line over the text with the title on it. Folio's
  mark on a book page becomes one. It is the same Head part as everywhere, in its slim form:
  a 24 px state glyph, the name in Fine bold, the title in Fine. The other agents are pips at
  its right: at most four, then "+n".
- **Goes:** the card, its frame and black tab, the kind glyph, the "+2" pill, the chevron, the
  turn's figures, the error's prose. The band shrinks from 52 to 32 px, which gives most book
  settings a line of text back.
- **Quiet:** when nothing waits, finished or failed, the head is the pips alone at its right,
  with no rule. With marks off (the Legend's setting) no band is kept and the head overlays the
  page on an event only, as the banner does today.
- **Touch:** a tap on the head opens Focus on its agent; a swipe up on a done or failed head
  sends it away; the page's own taps start under the band. All as today, on a smaller target that
  lies against the panel's top edge.
- The strip that is refreshed shrinks from 64 to 48 px. The glow is unchanged.

### 6.10 Legend (reference)

Before: twenty entries a page in a grid of three columns, a 36 px glyph over one word each (42
marks). After, a list of symbols as a printed book has one:

```
+----------------------------------------------+
| <  (i)                           o . . . [#=]|
|  States                                      |  a caption in Fine where a group starts
|  (!)   Needs you: a request waits            |  rows on a 32 px pitch: a 24 px glyph
|  (~)   Working                               |    and a phrase in Label
|  (v)   Done                                  |
|  (x)   Failed                                |
|  ( )   Idle                                  |
|  Kinds                                       |
|  >_    A shell command                       |
|  /     An edit to a file                     |
+----------------------------------------------+
```

- One column, 20 rows a page, a phrase where there was a word. The rows are not tap targets, so
  they keep the line pitch, not the 56 px of a row. About five pages where there were four.
- The rows are the Legend's content. Beside them the page has its head and nothing else.
- Fewer entries need explaining: the sheet's rows carry their own words, and there are five
  states, not six. New rows: the pet and his moods, the dog-ear, More, the hold mark, the pips,
  the lost band.
- The settings page keeps its rows of 56 px. A chosen value shows the 4 px underline.

### 6.11 The Colophon and the older screens

- **Colophon:** the same page, set in the three type sizes. The pet sleeps on it with his age.
  The week row is seven pips. The dial stays.
- **Keys, the quick-reply tiles, pairing, the update screen, the message header:** the Head part,
  the new glyphs and the tokens. No change of behaviour. Stream R9.

### 6.12 Answer safety: nothing here regresses it

| Rule (source) | How the second pass keeps it | Test that must stay green |
| --- | --- | --- |
| Hold to allow: 1 s for Allow, Send, Stop, a reply, Run again; 1.5 s for Always (PLAN 5) | unchanged; `AgentHold` is not touched | the hold tests of `FocusTest`, `ReviewTest` |
| A hold is dropped when the request, the session or the rule changes (audit P0-1) | unchanged; opening or closing the sheet also drops it | P0-1 tests |
| No press for 500 ms after a page turn; Deny left, Allow right (audit P0-2) | unchanged; the same guard after the sheet paints | P0-2 tests, new sheet guard test |
| A tap hits only what is drawn; a stale touch repaints and does nothing (audit P0-3) | hit tests come from the new layouts; a cell that is absent has no box | P0-3 tests, rewritten per layout |
| A standing rule is shown whole, with scope and breadth; too long locks it (audit P0-4) | the rule is shown whole in the sheet's Always row; a rule that does not fit in two Fine lines locks the row | P0-4 tests, moved to the sheet |
| Read before answer: the whole request can be read on the reader (Review), and in Review the answers are on the last page only (PLAN 7.9) | unchanged. The Request page shows 21 lines where it showed 10 to 15, a dog-ear says when there is more, and a tap on the content opens Review | `ReviewTest` |
| Hold hint on a first short press; stepped countdown; the handed screen; expired marks; the failed card; the form summary; words with the Now bar's marks (user test, NOTES H12) | each kept; the hint and a refusal use the notice line, the words are whole | `ctest -R "UserTest\|Countdown\|HoldHint\|Format"` |
| Deny and Allow have equal weight | both are 2 px cells with 48 px glyphs; no black Allow | `CalmTest` |

## 7. Budgets

The baseline is the build after the user-test fixes (MORNING.md): flash 5 591 898 B (85.3% of the
6 553 600 B slot), static RAM 118 044 B, `build/aui` 162 tests, `build/al` 150 tests.

### 7.1 Refreshes

The panel's life comes first. No flow of the first pass gets a refresh more, except the actions
that move into the sheet, which cost the sheet's one fast refresh.

| Flow | First pass | Second pass |
| --- | --- | --- |
| Home to Deck, Deck to Focus, a page of Focus or Review | 1 fast each | the same |
| Home: fold or unfold the agents | 1 fast | gone: nothing folds |
| Allow from Focus or Review | 2 fast (3 on a slow link) | the same |
| Deny | 1 to 2 fast | the same |
| Always allow | 2 fast | 3 fast: the sheet, the hold, the result |
| Answer on the PC, Read it all from a request | 1 fast | 2 fast: the sheet, then the screen it opens |
| Notify, Snooze, On PC, Run again from Now | 1 fast | 2 fast: the sheet, then the page with the row's result |
| Open the sheet and close it | none | 2 fast |
| A request while reading | 2 strip paints of 64 px | 2 strip paints of 48 px |
| Pips on a book page | 0 | 0 |
| Desk mode, a quiet hour | up to 12 (ages) | 0 |
| The link drops and returns | 2 fast | 2 fast |
| The countdown of an open request | at most 6 steps | the same (NOTES H12.2) |
| The pet: mood, waking, thanks, growing | 0 | 0 |

The gates do not change: 3 s between urgent repaints, 5 min between cosmetic ones, a clean refresh
after a frame held 10 min, a half refresh every 15 paints, nothing periodic on battery but the
countdown.

### 7.2 Flash

| | Limit |
| --- | --- |
| The whole second pass, at any commit | +60 KB: at most 5 651 898 B (86.2% of the slot) |
| At the end of R9 | at or under the baseline: 5 591 898 B |

The end can be under the baseline because the glyph list shrinks from 36.2 KB to about 17.1 KB
(§4.4), the first Kit goes, and every screen draws less. The peak is in R2 to R6, while a rebuilt
screen links the new sizes and the others still link the old ones: expect +8 to +15 KB there.
Nothing of the exploration sheets is linked: `explore.py`, `svgline.py` and the Lucide files are
host tools.

Expected by stream, as a change against the stream before: R1 +1 KB, R2 +4 KB, R3 -1 KB, R4 -3 KB,
R5 +3 KB, R6 -3 KB, R7 0, R8 -1 KB, R9 -15 KB. A stream that is more than 4 KB over its line says
so in §10 and names what it would drop.

### 7.3 RAM

| | Limit |
| --- | --- |
| Static RAM | +64 B: the pet's two flags and his age; nothing else is static |
| Any activity object | 6 KB, as before (`static_assert`); the sheet's state is 2 B in its activity |
| Heap | none new. The library still allocates nothing |
| NVS | one new key, `alink/age`, 2 B, written at most once a day |
| Locals in a draw function | 512 B, as before |

### 7.4 Ink and time

- Ink: every scene at or under 10% black pixels, written by `preview.py` into
  `preview/calm.tsv`. The first pass is at 12 to 13% on Home and a full Deck.
- A book page with the running head: under 0.5% more than the page alone.
- Draw time: every screen draws fewer ops than before; the `ALINK ui <screen> draw=<ms>` line
  stays and each hardware test reads it. No screen may be slower than its first-pass figure.

## 8. Workstreams

Nine streams, built one at a time, in this order, in the same checkout. Each leaves the build and
every test passing, pushes, and writes its row into §10. A stream reads this document's sections
named under "Design" and the code it touches before it edits.

### 8.0 Rules for every stream

- **Branch.** Commit only to `exp/folio-2` in the fork, and push only there
  (`git push origin exp/folio-2`). Never merge, never open a pull request.
- **Commits.** `<type>: summary`, at most 50 characters; types `feat`, `fix`, `refactor`, `docs`,
  `test`, `chore`, `perf`. No trailers of any kind. One commit per step that builds.
- **The working tree.** Stage by name (`git add <paths>`), never `-A` or `-a`. The `freeink-sdk`
  submodule shows as modified after a build and is never committed. Never use `git checkout`,
  `restore`, `stash` or `reset` on a file you did not change.
- **Names.** No hostnames, usernames, home directory paths or names of AI models in a commit, a
  comment, a document, a scene or a test. Use `<pc>`, `<model>`, `webapp`, `firmware`, `infra`,
  `notes`. The person who owns this work is "the owner" or "they".
- **Disk.** About 7 GB are free. No git worktree, no second clone. Build directories: `.pio/`,
  `build/al`, `build/aui`, and a scratch directory for the firmware `test/` suite that is deleted
  after use. Look at `df -h` before a long build.
- **Checks, all before each push:**

  ```sh
  pio run -e agentlink-x4pro                 # the two size lines go into §10 and NOTES.md §4
  pio check -e agentlink-x4pro --fail-on-defect low --fail-on-defect medium --fail-on-defect high
  cmake -S lib/AgentLink/test -B build/al -G Ninja && cmake --build build/al \
    && ctest --test-dir build/al --output-on-failure
  cmake -S lib/AgentUi/test -B build/aui -G Ninja && cmake --build build/aui \
    && ctest --test-dir build/aui --output-on-failure
  ./bin/clang-format-fix -g                  # clang-format 21 on PATH; then git diff is empty
  build/aui/agentui_preview build/aui/preview && python3 lib/AgentUi/tools/preview.py
  ```

  Then look at the pictures you changed. `pio` is the one in PlatformIO's own environment
  (`~/.platformio/penv/bin/pio`); clang-format 21 comes from `pip install 'clang-format==21.*'`
  in a venv outside the repository. New files must be tracked (`git add -N`) for the format
  script to see them.
- **Generated and committed:** `lib/AgentUi/include/AgentUi/Glyphs.h`,
  `lib/AgentUi/test/HostMetrics.inc`, the pictures in `preview/`, `preview/calm.tsv`.
- **Code.** PLAN.md §13 "Code in the fork" applies: AgentLink code in `src/` stays inside
  `#if defined(CROSSPOINT_AGENTLINK)`; words go through `tr(STR_*)` with the key in
  `english.yaml` only; sizes come from `screenArea()` and `Tokens.h`, never from 480 and 800; the
  library allocates nothing; comments describe the code as it is.
- **Safety.** Every row of §6.12 holds after every stream. A test that guards one of them is
  ported to the new layout, never deleted.
- **The protocol and core** are not touched. If a stream finds it must change them, it stops and
  says so in §10.
- **When it does not fit.** The must list goes first and whole. What was not built, and why, goes
  into §10 in one plain line.
- **Hardware.** There is none while the streams run. Say "builds and passes its host tests",
  never "works". Each stream adds its hardware test to NOTES.md §6 under the number given here,
  corrected to what was really built: the real log lines, commands and counts of refreshes.

### R1. Foundation and exploration sheets

**Goal.** The visual system of §3 exists in code beside the first pass and is checked by a test.
The exploration sheets are finished. No screen looks different yet.

**Design.** §2, §3, §4.2, §5.1.

**Files.** `lib/AgentUi/include/AgentUi/Tokens.h`, `Canvas.h`; new `Parts.h` and
`src/Parts.cpp`; `lib/AgentUi/test/` (new `CalmTest.cpp`, `PartsTest.cpp`, a `kit2` scene in
`Scenes.cpp`, `RecordCanvas.*` if it must record more); `lib/AgentUi/tools/preview.py`,
`explore.py`, `svgline.py`; `lib/AgentUi/README.md`; `docs/agentlink/overhaul/NOTES.md`.

**Must.**

1. Tokens of §3.8, added in `agentui::v2`; the old ones stay. `Font` gets the four new names.
2. The parts of §3.6 in `Parts.h`, in `agentui::v2`: head (with its slim form), lost band, rule,
   row, option row, cell, bar, dock, sheet (layout, draw, hit), gauge, pips, page dots, notice
   line, dog-ear, tag, pet. Each has a layout function that works from tokens only and never
   measures text, and a draw function. No heap. Glyphs are passed in, so the parts work with the
   first-pass masks until R2. `drawPet` draws today's mood mask until R2.
3. `CalmTest`: the rules marked T in §2 as checks over the scenes, driven by a table that lists
   which scenes are converted and their budget of marks. In R1 only `kit2` is converted; for all
   other scenes the test prints its numbers and passes.
4. `preview.py` writes `preview/calm.tsv`: scene, marks, frames, ink in percent.
5. `explore.py`: add to each pet sheet a band "at home": the pet in a 434 x 184 agents zone with
   a name and a title line in the repo's fonts, at true size and twice enlarged. Add a `pairs`
   mode that writes `pair-<scene>.png`: the picture of `ad8123fe`
   (`git show ad8123fe:docs/agentlink/overhaul/preview/<scene>.png`) beside today's. Re-render
   the seven sheets.
6. A `kit2` scene and picture with every part once, each in its states (a cell: plain, held,
   chosen, with a word, with the hold mark).

**Done when.** The checks of §8.0 pass. Flash is within 1 KB of the baseline, static RAM is
equal. `kit2.png`, the seven sheets and `calm.tsv` are committed. `CalmTest` fails if a part of
`kit2` draws a 6 px stroke, a radius other than 6, a font outside the three sizes or a hatch
outside the lost band and a gauge's tail.

**Previews.** `kit2.png`, `pet-direction-{a,b,c,d}.png`, `icon-direction-{1,2,3}.png`,
`calm.tsv`.

**Hardware test H13. Nothing moved.** Flash the build. Open Home, the Deck, Focus on a request,
Review and a book with a banner: each looks as in the pictures of `ad8123fe`. Note the two size
lines. Without a device: `ctest --test-dir build/aui -R "Calm|Parts"`.

### R2. The glyph set and Blot II

**Goal.** Every glyph Folio draws is the house line of §4.3, the five states are the ink family,
and Blot II replaces Blot: layers, three bodies, waking, thanks. Layouts do not move: the new
drawings are also made at the sizes the first-pass screens ask for.

**Design.** §4.3, §4.4, §5.2, §5.3, §5.4.

**Files.** `scripts/gen_agent_glyphs.py`, `lib/AgentUi/include/AgentUi/Glyphs.h` (generated),
`lib/AgentUi/tools/svgline.py`, `lib/AgentUi/tools/lucide/`, `Parts.*` (`drawPet`),
`Colophon.h` and the day ledger (`src/agentlink/AgentDay.*`: the age), `Home.cpp`, `Deck.cpp`,
`Colophon.cpp` and `Legend.cpp` (the pet's call sites), the activity that sends an answer (the
thanks flag), the wake path of Home (the waking flag), `lib/AgentUi/test/` (new `PetTest.cpp`),
`docs/agentlink/overhaul/FUN.md`, `licenses/README.md` (the Lucide row also names
`lib/AgentUi/tools/lucide/LICENSE`).

**Must.**

1. The generator draws every name of the table in §4.4 from its Lucide file with
   `svgline.stroke_rows`: a 2 px line up to 36 px, 4 px from 44 px. The states are the ink
   family of §4.4 (`idle`, `work`, `done`, `wait`, `error`). The hold marks, the dial and the
   passkey digits stay drawn shapes, the hold ring in the 2 px line. `Kinds` gets the five-state
   mapping for the rebuilt screens (a waiting question is `wait`); the first-pass mapping stays
   for the first-pass screens until R9.
2. It emits every (name, size) pair the screens draw today, so nothing moves, and the new sizes:
   every name at 24, the row, cell and dock glyphs at 32, the 48 px list, the five states at 16.
3. The pet: three body masks of 96 px and six face masks of 48 px (§5.4), from the shapes in
   `explore.py`. The generator fails if a face has ink outside its mask. The five whole mood
   masks go. `drawPet` draws body, white face and the 24 px state glyph.
4. His age: `alink/age` counts the days that had a finished turn, raised when the day ledger
   rolls. Stage 1 below 7, stage 2 below 30, then stage 3. A serial command `CMD:ALINK AGE <n>`
   sets it, for the hardware test.
5. Waking and thanks (§5.3), as two flags in RAM that the next paint of Home or the Deck clears.
   Neither is in a hash: a test proves that changing them, or his age, changes no hash.
6. FUN.md describes Blot II. The Legend's pet row keeps a small mask until R7.

**Done when.** The checks pass. No shape of the first pass is left in the generator except the
hold marks, the dial, the digits and the pet's parts. Flash is at most 4 KB over R1.
`PetTest` covers the stages' limits, the faces' boxes, the mark of each mood and the hashes.

**Previews.** All scenes (every glyph changed), `kit2.png`, and pairs for `home-request`,
`deck-request`, `focus-request-command`, `colophon-day`.

**Hardware test H14. One hand.** (1) Open the reader's Settings and Folio's Home side by side in
memory: the folder, gear and Bluetooth marks are the same drawings. (2) Walk Home, the Deck, a
request, the Legend: every line glyph is thin and round, the five states are a ring, a half, a
check in a ring and two solid discs. (3) Blot: with a request waiting he is wide-eyed with the
"needs you" disc at his upper left; no bang, dots or "zZ" anywhere. (4) Let the reader sleep and
wake it on Home with nothing waiting: he has one eye open; the next paint shows his mood. No
paint happens for it (`ALINK ui` lines). (5) Answer a request on the reader and go back to Home:
he is happy once. (6) `CMD:ALINK AGE 1`, `7`, `30`, each followed by leaving and opening Home:
droplet, Blot, Blot with a curl and a drop. Without a device: `ctest --test-dir build/aui -R Pet`.

### R3. Home

**Goal.** Home as §6.1: a glance.

**Design.** §2, §3, §6.1, §5.2 (the pet on Home).

**Files.** `lib/AgentUi/include/AgentUi/Home.h`, `src/Home.cpp`, `test/HomeScenes.*`,
`test/HomeTest.cpp`, `src/activities/agentlink/AgentHomeActivity.*`,
`docs/agentlink/overhaul/HOME.md`.

**Must.**

1. The zones and coordinates of §6.1, from the parts of `Parts.h` and the new glyph sizes only.
2. The agents zone: the pet (or the 48 px state glyph with Fun off), the lead agent's name, its
   kind glyph and title on at most two lines, the other agents as pips (six, then "+n"). The lead
   is chosen as the Deck chooses it.
3. Taps: the pet opens the Deck; the name and title open Focus on the lead when it waits or
   works, else the Deck. The book and the recent rows as today. Keys as HOME.md, with the 4 px
   underline on the chosen zone.
4. The fold and its state are removed. The zones never change size.
5. Quiet, never paired, Bluetooth off, no PC, link lost (the lost band): each drawn with the pet
   and at most one 48 px glyph and one Label line. No book: the book zone holds the 32 px
   `book-open` glyph in the glyph column and one Label line.
6. Hashes: the urgent hash holds the lead's state, request and title and the pips; book progress
   is cosmetic. The pet's flags are in neither.
7. The two Home faults of §1.3 are gone. `CalmTest` is on for every `home-*` scene at 28 marks.

**Done when.** The checks pass; every `home-*` scene is under its budget and under 10% ink;
`HomeTest` covers the taps, the keys, the hashes and the empty states; HOME.md describes the new
Home; flash is not above R2.

**Previews.** Every `home-*` scene; `pair-home-request.png`, `pair-home-quiet.png`.

**Hardware test H15. Home at a glance.** (1) With a request waiting, Home shows the pet with the
disc, one name, one line, pips, the book, three titles and the dock: count the marks, at most 28.
(2) Tap the pet: the Deck, 1 fast refresh. Back. Tap the name: Focus on that request. (3) Answer
it: the Deck (leaving a Focus opened from Home lands there); back: Home repaints once within 3 s. (4) No agent: he sleeps, the two lines are
empty, nothing else moved. (5) Unplug or switch the PC's Bluetooth off: the band under the head
and the struck link glyph, 1 fast refresh; back: 1 fast refresh. (6) Leave Home open for 10 min
with agents working: 0 paints unless a state changed. Without a device:
`ctest --test-dir build/aui -R "Home|Calm"`.

### R4. Deck, Desk mode and Gauges

**Goal.** The Deck as §6.2, Desk mode as §6.3, Gauges as §6.4.

**Design.** §2, §3, §6.2, §6.3, §6.4.

**Files.** `lib/AgentUi/include/AgentUi/Deck.h`, `Gauges.h`, `src/Deck.cpp`, `src/Gauges.cpp`,
`test/DeckScenes.*`, `test/DeckTest.cpp`, `test/GaugesTest.cpp`,
`src/activities/agentlink/AgentsActivity.*`, `AgentGaugesActivity.*`,
`docs/agentlink/overhaul/PLAN.md` (7.11: 5 min).

**Must.**

1. The lead of 168 px for any number of agents; rows of 72 px; six rows on the first page, eight
   on the next; the page dots part; the dock with the usage cell (two gauges, no figures; an
   unknown value is an empty track), the Legend and, on a USB host, the pin.
2. A row's Fine line by state: what it asks, what it does, how it ended, the error's start.
   No age, context, chips or figures on the Deck.
3. Desk mode: rows of 56 px with the name in Read bold; the pin underlined; `deskHash` holds no
   age (a state, a name, a row's line, a usage bar by 5% steps), so a quiet desk does not
   repaint.
4. Gauges: the one gauge part, one figure role, the time to the reset as a tag, a row of 56 px an
   agent for context. The lost band, not a hatched body. Unknown is an empty track.
5. Empty states with the pet (§6.2). Hit tests and hashes from the new layouts.
6. The Deck faults of §1.3 are gone, with the dead `drawSpine` branch. `CalmTest` is on for every
   `deck-*` and `gauges*` scene.

**Done when.** The checks pass; twelve agents take two pages; the layout of the lead is equal in
every scene (a test); flash is at or under R3.

**Previews.** Every `deck-*` and `gauges*` scene; `pair-deck-request.png`, `pair-deck-12.png`,
`pair-gauges.png`.

**Hardware test H16. The Deck, the desk, the gauges.** (1) Five agents: the lead and five rows,
each a state, a name and one line. (2) Start a seventh and an eighth agent: the lead does not
change height; dots appear with the eighth. (3) Tap the usage cell: Gauges; the figures fit
("100%" with the PC's usage forced high). Back. (4) Pull the link: the band, not hatch; Gauges
keeps its values. (5) On a USB host tap the pin: it is underlined, the rows become one line. Leave
it an hour with idle agents: 0 paints (`ALINK ui deck` lines); change a state: 1 paint within 3 s.
Without a device: `ctest --test-dir build/aui -R "Deck|Gauges|Calm"`.

### R5. Focus: the shell, the Request page and the sheet

**Goal.** Focus as §6.5: 56 px of chrome, the content in the open, one bar of three cells, the
rest behind the sheet. Every safety rule of §6.12 holds.

**Design.** §2, §3, §6.5, §6.12.

**Files.** `lib/AgentUi/include/AgentUi/Focus.h`, `src/Focus.cpp` (the shell and the Request
page), `test/FocusScenes.*`, `test/FocusTest.cpp`,
`src/activities/agentlink/AgentDetailActivity.*`, `lib/I18n/translations/english.yaml` (the
sheet's words).
`AgentHold.h` is not changed.

**Must.**

1. The head with the timer tag and three page dots. The tabs row is gone; the leaves turn with
   the side keys and sideways swipes as today, and a tap on the dots turns to the next. The Now
   and Trail leaves keep their first-pass bodies under the new head until R6.
2. The Request page's zones of §6.5: title row, note line, the content without a frame (21 lines
   of Fine), the dog-ear when it is cut, the notice line, the bar.
3. The bar: Deny left (tap), More, Allow right (hold 1 s), 2 px cells of 72 px, 48 px answer
   glyphs, the hold mark at the right end, black while held. The notice line carries the hold
   hint, a refusal's reason and "the rule is too long".
4. The sheet: Always allow with the rule whole and its scope and breadth marks (hold 1.5 s;
   locked when the rule does not fit two Fine lines), Answer on the PC, Read it all. Only the
   rows the request has. One fast refresh to open; no press for 500 ms after its paint; it covers
   the bar; a tap above, Back or a swipe down closes it; side keys move the 4 px frame and
   Confirm acts; a change of request, session or rule closes it and drops the hold.
5. Options, questions and forms: option rows with a 4 px frame and a check when picked; the
   summary and Send as today. The "1/3" tag for several requests.
6. Every test of P0-1 to P0-4 and of the user-test fixes is ported and passes. New tests: the
   sheet's guard, its closing on a change, the locked rule, the hit boxes of an absent cell.
7. `CalmTest` is on for `focus-request-*`, `focus-options`, `focus-question`, `focus-form*`,
   `focus-rule-*`, `focus-refused`, `focus-notice`, `focus-handed`, `focus-lost` and two new
   scenes, `focus-sheet` and `focus-sheet-locked`, at 14 marks (the sheet: 12).

**Done when.** The checks pass; `ctest -R "UserTest|Countdown|HoldHint|Format"` passes; no test
that guarded a safety rule was deleted; flash is at most 3 KB over R4.

**Previews.** The scenes above; `pair-focus-request-command.png`, `pair-focus-request-diff.png`.

**Hardware test H17. A request, calmly.** (1) A shell command of five lines: all of it is on the
page, no box round it, no dog-ear. (2) Tap Allow and let go: nothing is sent, "Hold to confirm"
on the notice line, 1 paint. Hold 1 s: black, then the result: 2 fast refreshes. (3) Tap Deny on
the next: sent at once. (4) Tap More: the sheet in 1 fast refresh; tap a row within 0.5 s:
nothing; tap above it: closed, nothing sent. (5) More, hold Always for 1.5 s: the rule shown was
whole; the grant is in the daemon's log. (6) A rule too long for two lines: the row is locked and
the notice says so. (7) While the sheet is open, let the request be answered on the PC: the sheet
closes with the request. (8) A diff longer than the page: the dog-ear; a tap on the text opens
Review. (9) Side keys and swipes turn Request, Now, Details; the dots follow. Without a device:
`ctest --test-dir build/aui -R "Focus|Calm|UserTest|HoldHint"`.

### R6. Focus: the Now page and Details

**Goal.** The Now page as §6.6 and Details as §6.7.

**Design.** §2, §3, §6.6, §6.7, §6.12.

**Files.** `Focus.h`, `src/Focus.cpp` (Now and Trail), `test/FocusNowTest.cpp`,
`test/FocusScenes.*`, `AgentDetailActivity.*`, `english.yaml`.

**Must.**

1. The state block (48 px state glyph, one or two Label lines, the age as a tag) and one content
   block for every state: the last message in Read without a card, the question with its reply
   rows (hold 1 s), the error, the job, the handed screen.
2. The bar: Type in the left cell, More in the middle, Stop in the right cell (hold 1 s, drawn
   only while the agent works; its slot is empty otherwise). Type and Stop are a 32 px glyph
   with a whole Label word. A queued message is the content block's last row with its cross.
3. The sheet's rows: On PC, Notify when done, Snooze 30 min (a 4 px frame and a check when on),
   Run again (hold 1 s, only after a job ended). The sheet of R5, with its guard.
4. Details: four lines of tags (model and mode, branch and pull request, the context gauge, the
   turn's time, files and diff), a rule, the map in the 2 px line with 24 px kind glyphs, a foot
   line for the picked call.
5. The ribbon, the turn chips, the meta line and the context bar of the first Kit lose their last
   users. `CalmTest` is on for `focus-now-*` (20 marks) and `focus-trail-*` (22 and the map).

**Done when.** The checks pass; the Now page's layout is equal in every `focus-now-*` scene but
for the content block (a test); no word in a cell is cut; flash is at or under R5.

**Previews.** Every `focus-now-*` and `focus-trail-*` scene; `pair-focus-now-working.png`,
`pair-focus-trail-full.png`.

**Hardware test H18. Now and Details.** (1) A working agent: the half disc, what it does, its
age; the last message as plain text. Type, More, Stop. (2) Hold Stop 1 s: the turn stops; Stop
is gone from the bar and nothing else moved. (3) More: three rows with whole words; tap Notify:
the row is framed heavy with a check, 1 paint; again: off. (4) A finished turn with a question:
the reply rows; hold one: it is typed. (5) A failed turn: the solid disc with the cross and the
error's text. (6) Details: the model, branch, context and the turn's figures are here and
nowhere else; tap a call: the foot line names it. Without a device:
`ctest --test-dir build/aui -R "FocusNow|Trail|Calm"`.

### R7. Review, the Legend and the Colophon

**Goal.** Review as §6.8, the Legend as §6.10, the Colophon as §6.11.

**Design.** §3, §6.8, §6.10, §6.11, §5.3 (his age).

**Files.** `Review.h`, `src/Review.cpp`, `test/ReviewScenes.*`, `test/ReviewTest.cpp`,
`src/activities/agentlink/AgentMessageActivity.*`; `Legend.h`, `src/Legend.cpp`,
`test/LegendTest.cpp`, `AgentLegendActivity.*`; `Colophon.h`, `src/Colophon.cpp`,
`test/ColophonScenes.*`, `test/ColophonTest.cpp`; `english.yaml`; FUN.md.

**Must.**

1. Review: the head in one font; a path line with the kind glyph, the path and the diff counts;
   code in Fine on a 24 px pitch (27 lines, 23 on a last page), prose in Read on its 40 px pitch
   (16 lines, 14 on a last page, as before); the foot line at one place; the last page's bar is
   the Focus bar's layout with Deny and Allow in the same boxes and no More; the 500 ms guard;
   answered elsewhere: no cells, the monitor-check glyph and one line. A message's last page
   keeps Type (left) and On PC (right), as cells with words.
2. Legend: one column, 20 rows a page on a 32 px pitch, a 24 px glyph and a phrase in Label, a
   Fine caption where a group starts. Groups: states; kinds; actions; marks; drawn things (the
   pet's moods, the dog-ear, More, the hold mark, the pips, the lost band, usage and its pace
   tick). Then the settings rows of 56 px, with the 4 px underline on the chosen value.
3. Colophon: the three type sizes, the pet asleep with "day N" under him, the week as seven pips,
   the dial as it is.
4. `CalmTest` is on for `review-*` (12 marks), `legend-*` (8 beside the rows) and `colophon-*`.

**Done when.** The checks pass; Review's paging tests pass with the new line counts; the Legend
names every glyph of §4.4 that a screen draws; flash is within 1 KB of R6.

**Previews.** Every `review-*`, `legend-*` and `colophon-*` scene; `pair-review-diff-last.png`,
`pair-legend-1.png`, `pair-colophon-day.png`.

**Hardware test H19. Reading, the Legend, the sleep page.** (1) Open a diff of several pages:
the head does not change as you page; 1 fast refresh a page; the dots stay in their line.
(2) On the last page tap where the page-turn zone is, within 0.5 s of the turn: nothing is sent.
Deny is left, Allow right, as on the request. (3) Answer on the PC while Review is open: the
cells go, the monitor with a check shows. (4) The Legend: one column, twenty rows a page, each
glyph the one the screens draw; the settings toggle with 1 paint each. (5) Let the reader sleep:
the Colophon shows the pet asleep, "day N", the week's pips; no more flashes than the default
sleep screen.
Without a device: `ctest --test-dir build/aui -R "Review|Legend|Colophon|Calm"`.

### R8. Pulse

**Goal.** A book page as §6.9: a running head, not a banner.

**Design.** §3.6 (the head's slim form), §6.9.

**Files.** `lib/AgentUi/include/AgentUi/Pulse.h`, `src/Pulse.cpp`, `test/PulseScenes.*`,
`test/PulseTest.cpp`, `src/activities/agentlink/AgentBanner.*`,
`src/activities/reader/EpubReaderActivity.*` (the one reader that calls `agentbanner::band()`:
the number changes, its code should not).

**Must.**

1. The running head: 32 px, a 24 px state glyph, the name in FineBold, the title in Fine cut to
   the room, the other agents as 16 px pips at the right (four, then "+n"), a hairline under it.
   Nothing waits, finished or failed: the pips alone, no rule.
2. The band is 32 px where it was 52, the head 32 where the banner was 48, the refreshed strip 48
   where it was 64. With marks off no band is kept and the head overlays on an event.
3. Touch as today on the band: a tap opens Focus, a swipe up sends a done or failed head away,
   the page's taps start under the band. A request's head does not go on a swipe.
4. A test proves the first line of text never lies under the head at the smallest margin, and
   that a page turn with the head up draws both in one pass.
5. `CalmTest` is on for `pulse-*` at 8 marks; the head adds under 0.5% ink to the page.

**Done when.** The checks pass; the glow's tests are untouched and pass; the firmware's own host
suite passes once (`cmake -S test -B <scratch>/test -G Ninja`, build, `ctest`; the directory is
deleted afterwards), because this stream touches a reader activity; flash is at or under R7.

**Previews.** Every `pulse-*` scene; `pair-pulse-request.png`, `pair-pulse-pips.png`.

**Hardware test H20. A running head.** (1) Read with marks on: a strip of 32 px above the text,
pips at its right when agents live, nothing else. A page of this book now holds as many lines as
without Folio, or one fewer. (2) A request arrives: the disc, the name and the title on that
line, a hairline under it, 1 strip refresh; the text under it did not move. (3) Tap it: Focus.
Back: the book, the head gone or showing the next. (4) A finished turn: the ring with the check;
swipe up on the head: gone. (5) Marks off in the Legend: no strip; a request draws the head over
the page's top line and takes it away again. Without a device:
`ctest --test-dir build/aui -R "Pulse|Calm"`.

### R9. Polish and wrap-up

**Goal.** One aesthetic on every page, nothing of the first pass left behind, the documents true.

**Design.** All of it; §3.8 (what is removed), §7.

**Files.** `src/activities/agentlink/AgentKeysActivity.*` (the keyboard and the quick-reply
tiles), `AgentPairActivity.*`, `AgentOtaActivity.*`, `AgentMessageActivity.*` (its header),
`AgentScreens.*`; `Kit.*`, `test/KitTest.cpp`, `Tokens.h`, `Text.*`,
`scripts/gen_agent_glyphs.py`, `Glyphs.h`; every document in `docs/agentlink/overhaul/`.

**Must.**

1. The older screens (keys, tiles, pairing, update, message header) on the Head part, the tokens
   and the 24, 32 and 48 px glyphs. No change of behaviour.
2. Remove: the first Kit's parts that nothing calls, the old tokens, `Title` and `Tiny` from
   Folio's code, the old glyph sizes and the sixth state glyph from the generator, the copies of
   `textMid`, `glyphMid`, `wrapped`, the timer and the diff counts (one each, in `Text.h` or
   `Parts.h`).
3. `CalmTest` is on for every scene with no exemption. `calm.tsv` shows every scene at or under
   10% ink.
4. All pictures regenerated; pairs for `home-request`, `deck-12`, `focus-request-command`,
   `focus-now-working`, `review-diff-last`, `pulse-request`, `gauges`, `legend-1`.
5. The documents: PLAN.md points to this document where §6 and §7 of it are replaced and corrects
   what the second pass changed; HOME.md and FUN.md describe what is built; NOTES.md has the size
   rows of R1 to R9 and the tests H13 to H21; MORNING.md has a section for the second pass: what
   to flash, what to look at first, what was not built.
6. The firmware `test/` suite once, in a scratch directory that is deleted afterwards.

**Done when.** The checks pass; flash is at or under 5 591 898 B and never passed 5 651 898 B;
static RAM is at most 118 108 B; §10 is complete.

**Previews.** All.

**Hardware test H21. The walk.** Twenty minutes, in this order, counting refreshes from the
`ALINK ui` lines: wake on Home (the pet wakes), a request arrives while reading (the running
head), open it, read it, More, close, hold Allow, back to the book; the Deck with five agents,
Gauges, Desk mode on USB for 10 quiet minutes (0 paints); Now, Stop, a reply by keyboard;
Details; a diff in Review to its last page; the Legend; sleep (the Colophon). On every screen:
one heavy thing at most, one line weight and its double, three type sizes, no frame round
content, no hatch but the lost band. Without a device: `ctest --test-dir build/aui` and
`ctest --test-dir build/al`.

## 9. Questions for the owner

None of these blocks a stream. Each has a default, which is built.

1. **The pet.** Blot II is built. Leaf, Tassel and Pot are on the sheets. The layers (a body, a
   white face, a state mark) would carry any of them, so a change of mind costs one stream of
   R2's size, not a redesign.
2. **The ink level.** Pot's one good idea, a level that rises over the days, could be given to
   Blot later as a second, slower sign (a jar on the Colophon). Not built.
3. **Answer on the PC** is one tap deeper than before, in the sheet. If the owner uses it on most
   requests it should take the bar's middle cell and Always should stay in the sheet alone.
4. **The running head** keeps 32 px of every book page while marks are on. The other choice is
   marks off by default: no band, and a head that covers the top line while a request waits.
5. **Home's lower half** shows three more books. It could show nothing: more paper, fewer taps.
6. **Words.** The Legend now explains in phrases: it is the one page where words are the
   content. The pet's age on the sleep page is written "day 12"; a bare figure is the other
   choice.

## 10. Status

Each stream fills its row: what was built, the commits, the two size lines, what was not built.

| Stream | State | Commits | Flash (B) | Static RAM (B) | Notes |
| --- | --- | --- | --- | --- | --- |
| Plan and first sketches | done | `chore: sketch tools and direction sheets`, `docs: Folio second pass plan (REFINE.md)` | 5 591 898 (baseline) | 118 044 | `explore.py`, `svgline.py`, 67 Lucide drawings and seven sheets; nothing linked |
| R1 Foundation and sheets | done: builds and passes its host tests | `feat: v2 tokens and the Read and Fine fonts`, `feat: Kit II parts and the kit2 scene`, `test: CalmTest checks the calm rules`, `chore: preview.py writes calm.tsv`, `chore: pets at home, explore.py pairs`, `docs: R1 in README, NOTES and REFINE` | 5 591 898 (+0) | 118 044 (+0) | Parts.h linked into no screen. For later streams: the grid counts from the area's top left or from the column's right edge and the area's bottom (434 and 788 are not multiples of 8); the bar's left cell is 168 px and its right 178; a full head with a timer keeps a name of 56 px (`HEAD_NAME_MIN`) by leaving out marks, and seven dots with a timer leave 42; CalmTest exempts a head's text from C6 (a text that follows a glyph by up to 16 px is a tag or a "+n"), counts answer-size glyphs as 44 to 52 px until R2, and its C3 knows the first pass's state masks only; pips draw the first pass's 20 px masks centred on 16 px slots and kept inside their box. Not built: nothing of the list was left out; C10 (ink) is reported in calm.tsv, not tested. The firmware test/ suite passes 1537 of 1538: `clipping_selection_text` fails before R1 too, since it compiles a slice of EpubReaderActivity.cpp that now calls the first pass's `agentBand()` (book band, `77fdbd9a`); R8 (Pulse) touches that hook |
| R2 Glyphs and Blot II | done: builds and passes its host tests | `feat: house-line glyphs and Blot II's layers`, `feat: Blot's age, waking and thanks`, `chore: previews in the house line`, `docs: R2 in FUN, NOTES, REFINE and licenses` | 5 593 326 (+1 428) | 118 052 (+8) | Every name of §4.4 is its Lucide drawing (2 px to 36 px, 4 px from 44 px), the states the ink family at 16, 24, 32, 48 and the first pass's 28 to 52 px; `question` is `circle-question-mark`. Blot II: `pet_body{1,2,3}_96`, six 48 px faces, `pet28` for the Legend; `v2::drawPet` on Home, the quiet Deck and the Colophon. Kinds: `State`, `stateOf`, `stateGlyph<PX>`. For later streams: `HomeView::pet` and `DeckView::pet` are the last members and no hash reads them (keep them last); the activity fills them in `render()` and clears what was shown (`agentday::petShown`); `deckShowsPet()`; thanks and waking never override Alert or Sad (a choice: a touch never hides a wait or a failure); waking is raised only by a wake that lands on Home; new `v2::TAG_W` (96) for a row's tag, since a 24 px glyph and "12m" did not fit `FIGURE_W`; the hold marks also at 24 px; `explore.py` reads the first pass's shapes from `ad8123fe`'s generator. The Colophon keeps the mood of the moment (its "day 12" and always-asleep are R7's). Not built: nothing of the list was left out. The firmware test/ suite passes 1543 of 1544: `clipping_selection_text` fails as before R1 (R8's hook) |
| R3 Home | done: builds and passes its host tests | `feat: knowsPc tells unpaired from absent`, `feat: Home at a glance`, `chore: Home previews and pairs`, `docs: R3 in HOME, NOTES and REFINE` | 5 599 286 (+5 960) | 118 052 (+0) | Home on Kit II in the zones of §6.1, from 23 to 25 marks (`home-many`) and 2.3% to 6.1% ink; CalmTest on for all 15 `home-*` scenes (budget 28); `home-nousage` and its picture removed, `home-unpaired` and `home-many` added. Choices: the lead's line is its request (kind glyph and title), a question, else a working agent's turn summary (no kind glyph: it would change with every call), a job's run, the last message or the failure; an idle lead has none. The link's state is urgent, so the empty states and link lost or back paint once each; a working lead's summary is urgent as its title. Never paired and not there are told apart by the new `agentlinksvc::knowsPc()` (a link since boot, or a BLE bond, `agentlinkble::hasBond()`); two words in english.yaml (`STR_AGENTS_PAIR_PC`, `STR_AGENTS_BT_OFF`). `kindGlyph<24>` added. Taps are at least `TOUCH_MIN` (56, the recent rows), not the first pass's 60. For later streams: `HomeLayout` keeps the `v2::HeadLayout` and `v2::DockLayout`; CalmTest's zone function takes no scene, so Home's come from an empty view and HomeTest checks they are equal in every scene. Not built: flash is 5 960 B above R2, against "not above R2": Home is the first screen to link Kit II (about 2.8 KB, shared by R4 to R8) and the house-line glyphs at its sizes (about 4 KB); R9 recovers it when the first pass's sizes go. The front keys still choose dock glyphs only, as HOME.md had them. The firmware test/ suite passes 1548 of 1549: `clipping_selection_text` fails as before R1 (R8's hook) |
| R4 Deck, Desk, Gauges | done: builds and passes its host tests | `refactor: Parts share textLeft and textLines`, `feat: Deck, Desk mode and Gauges on Kit II`, `chore: Deck and Gauges previews and pairs`, `feat: Gauges repaints when the link drops`, `docs: R4 in PLAN, NOTES and REFINE` | 5 591 922 (-7 364) | 118 052 (+0) | The Deck in the zones of §6.2 (lead 64 to 232, rule 240, rows from 248, foot 680, dock 716), Desk mode as §6.3 and Gauges as §6.4; the first pass's hero, spines, dock rows, ribbon and its own page dots are gone, with the dead `drawSpine` branch. CalmTest is on for all 17 `deck-*` and 3 `gauges*` scenes (`Converted` gains marks a row; the zone function takes the scene); `deck-12-p3` and its picture removed, `deck-nopc`, `deck-btoff` and `gauges-lost` added; deck-request 25 marks of 27, ink 0.7% to 5.5%. Choices: the lead's title is Home's (the same rule; HomeTest checks they agree) and a row's line is its start; only an approval has a detail (its command on two Fine lines), else the title wraps on two Label lines; a later page has no lead and its eight rows start at the lead's top; Desk mode keeps six and eight rows a page, so a page holds the same agents with the pin on or off. `DeckLink` gains `Off` and `Absent` and `DeckInputs` `radioOff` and `paired`, so the empty states are Home's (not there: `monitor_off48`, which §6.2 does not name); no sentence, so `searching` is no longer drawn. The dock: the usage cell 168 px at the left (it opens Gauges once a reading came), the Legend at 176, the pin at the right edge; a window never received is an empty track without the first pass's plug glyph (the Dock test checks two labels, two bare tracks and no tap; `usageRow` and its tests unchanged). `deskHash` hashes no pace tick and no battery (they ride along with another paint), and no row line while the rows are one line (none is drawn), so an hour of the clock moves it 0 times (a test). The Deck draws no calls, so it no longer asks for the daemon's graph, in Desk mode or out of it. A lead that waits on its PC shows the monitor and "Answer on PC"; the struck hourglass of an expired request went (`pcWhy` stays in the view). Gauges: one row of 56 px an agent fits ten under the windows (the host's twelve-agent scene shows the ten fullest; the reader holds eight); it now repaints once when the link is lost or back, so its lost band can show; only back leaves (a tap elsewhere did before). New `v2::textLeft`, `v2::textLines` and `RowView::nameFont` in Parts. Not built: nothing of the list was left out. For later streams: the Row part centres its glyph in the row, so a row with no line has its glyph below the name's centre (R9 may align it); Home still has its own copies of the text helpers. The firmware test/ suite passes 1556 of 1557: `clipping_selection_text` fails as before R1 (R8's hook) |
| R5 Focus: shell, Request, sheet | done: builds and passes its host tests | `feat: Focus shell, Request page and sheet`, `chore: Focus previews and pairs`, `docs: R5 in NOTES and REFINE` | 5 594 854 (+2 932) | 118 052 (+0) | The head of Kit II with page dots (no tabs; a tap on the dots turns the page; the countdown only on the Request page, so Now does not repaint for it), the zones of §6.5 (title 64-120, note 120-152, content 160-668 unframed, notice 676-708, bar 716-788), the bar and the sheet as listed; CalmTest on for the 15 request scenes (budget 14) and the new `focus-sheet` and `focus-sheet-locked` (12, the sheet's own marks). Ported (audit P0-1 to P0-4 and the user test): `Hits`, `TheRuleIsShownWholeOrNotOffered`, `HoldHintSaysToHoldAndARefusalWins`, `HoldHintMovesNothing`, `UrgentHash*`, `CountdownStepsAsItIsDrawn`, `EveryApprovalVariant`, `EveryFormPage`; new: `TheSheetTakesNoPressFor500MsAfterItsPaint`, `TheSheetClosesWhenTheRequestOrTheRuleChanges`, `ALockedRuleRowCannotBeHeld`, `AnAbsentActHasNoHitBox`, `DenyAndAllowAreEqualInEveryRequestScene`, `NoRuleThatFittedTheFirstPassIsLockedNow`, `TheDogEarWhenTheContentIsCut`. Choices: More is 82 px, not 72, so the side cells are equal (168) and on the grid; Dismiss goes to the sheet when Deny is there; Send is a 32 px glyph; the bar is not drawn while the link is lost; a short press on a sheet row inverts its hold mark (the notice line is under the sheet); a key acts only on a drawn act (never on a closed sheet's row); the sheet's words reuse `STR_AGENTS_ALWAYS`, `_OPEN_ON_PC` and `_REVIEW` (now "Always allow", "Answer on the PC", "Read it all", also the Legend's words) and add `STR_AGENTS_RULE_TOO_LONG`, since each new key costs an offset in every language; Review's hunk and left-out numbers are Fine, not Tiny. For later streams: `FocusLayout` keeps only the head's back, timer and dots (`FocusHead`; drawFocus lays the head out again) and derives the title (`focusTitle`) and the dog-ear (`focusEar`), to keep PLAN 11.2's 6 KB (6 124 B); `FocusView::paged` replaces `tabs`. Not built: nothing of the list was left out; the Now and Trail pages keep their first-pass bodies (R6). The firmware test/ suite fails only `clipping_selection_text`, as before R1 (R8's hook) |
| R6 Focus: Now, Details | done: builds and passes its host tests | `feat: Focus Now page and Details`, `chore: Now and Details previews and pairs`, `docs: R6 in NOTES and REFINE` | 5 589 170 (-5 684) | 118 052 (+0) | Now in the zones of §6.6 (head 0-56, state 64-136, content 144-668, notice 676-708, bar 716-788), equal in all 11 `focus-now-*` scenes; one content block (the last message in Read, 13 lines or 11 over a queued row, a dog-ear when it goes on; the question and its reply rows, hold 1 s; a failed turn's error; a job's gauge or exit status and time); the bar Type, More, Stop (hold 1 s, only while the agent works); the sheet Open on the PC, Notify when done, Snooze 30 min (taps with a 4 px frame and a check while on; they keep the sheet open) and Run again (hold 1 s, after a job). Details (§6.7): four Fine tag lines (model and mode; branch, pull request and its review state as a glyph; the context gauge and its figure; the turn's time, files, diff and tests), a rule at 200, the map of 9 cells of 48 px a row with 24 px kind glyphs on the 2 px line, sub-agents' calls hung under it and joined in their lane, and a 32 px foot line naming the tapped call. CalmTest is on for the `focus-now-*` scenes at 20 marks (16 at most) and the `focus-trail-*` scenes at 22 (19 at most); `focus-now-sheet` added. Ported: FocusNow (zones, content parts, bar, hold, sheet, commands, replies, node marks, 64 calls, urgent, model) and FocusUserTest (the bar names its marks, a tapped call shows in the foot line). Choices: the state lines are the summary while it works, a job's command, "Answer on PC" while it waits on the PC, and nothing for a finished, idle or failed turn (the glyph says it; the error is the content); the age tag is `TAG_W` wide; a cut message ends on its last whole word; replies and Stop are left out without a daemon that types, Type without a keyboard path; Snooze a second time sends 0 (ends it); the sheet's words reuse `STR_AGENTS_ON_PC`, `_NOTIFY` and `_SNOOZE` (now "Open on the PC", "Notify when done", "Snooze 30 min", also the Legend's), no new key; Now no longer asks for the graph. Not built: the drop count ("+12 earlier") is not drawn and lanes are told apart only by hanging stems and same-lane joins, since the map has no room for a lane label; a job that exited non-zero keeps the done state glyph beside its cross (the state comes from the session, which R6 does not change); the ribbon, turn chips, meta line, context bar and five-cell bar have no user in Focus, and the Kit's copies stay until R9. The firmware test/ suite was not re-run in this review. |
| R7 Review, Legend, Colophon | done: builds and passes its host tests | `feat: Review on Kit II with the Focus bar`, `feat: the Legend as a list of symbols`, `feat: Colophon in three sizes, Blot asleep`, `chore: R7 previews and pairs`, `docs: R7 in FUN, NOTES and REFINE` | 5 580 366 (-8 804) | 118 052 (+0) | Review (§6.8): the head of Kit II in one font (back, name, the countdown as a tag while a request waits, battery), a 32 px path line (kind glyph, the path in Fine cut at its start, the diff counts at the right), code in Fine on 24 px (27 lines, 23 on a last page with cells), prose in Read on 40 px (16, 14), a 32 px foot line (dots, a refusal, the hold hint, loading, or the monitor-check and "Answered on the PC"); the last page's bar is `v2::layoutBar` with Deny left and Allow (hold 1 s) right and no More, the boxes equal to `focus-request-diff`'s (`DenyAndAllowAreInTheRequestPagesBoxes`); a message's last page keeps Type and On PC as cells with words. One helper for the countdown and the diff counts (`formatCountdown`, `formatDiff`, and `v2::textRight`), used by Review and Focus. The Legend (§6.10): 68 rows in five groups with Fine captions, one column of 20 lines on the 32 px pitch, a 24 px glyph centred in the glyph column, the phrase in Label at 64; five pages, the settings (56 px rows, the 4 px underline on the chosen value) on the last; the rows take no tap; a tap on the dots turns the page; `NamesEveryGlyphTheScreensDraw` walks every home-, deck-, gauges, focus-, review- and colophon- scene. The Colophon (§6.11): the dial as it was, Blot asleep (`v2::drawPet`) in its hub with "day N" in Fine under him, the counts in Read, the figures in Fine beside 24 px glyphs, the week as seven 16 px pips (done or idle) with the run in Label. CalmTest is on for `review-*` (12; 5 to 10 drawn), `legend-*` (8; 2 drawn) and `colophon-*` (18: two counts and three figures of a glyph and a text each, seven pips and the run). Ported: the P0-2 guard (`TheLastPageTakesNoPressFor500MsAfterTheTurn`), the paging tests with the new counts. Choices: the Kind tap that jumped to the last page is gone (the 32 px path line is under `TOUCH_MIN`); on a last page with cells the foot line sits on the notice line above the bar, elsewhere at the bottom of the page, since 27 code lines leave no room for both; while the link is lost Review shows the lost band and no cells; a message with no keyboard path leaves Type's cell empty; the cleared notice is on the foot line of every page; the Legend's phrases are new `STR_LEGEND_*` keys and its captions reuse `STR_SETTINGS_TITLE` for the settings; `pet28`, `dial28`, `glow28` and `home28` are gone, the settings rows draw `pet24`, `dial24` and the 24 px glyphs; CalmTest allows the Legend's hatch samples inside its content; the Colophon's ColophonView drops its mood (he always sleeps) and gains his age and the word "day" (`STR_AGENTS_DAY`); new `STR_AGENTS_ANSWERED_PC`, `_PC_SHORT`. Not built: nothing of the list was left out. The firmware test/ suite passes 1582 of 1583: `clipping_selection_text` fails as before R1 (R8's hook) |
| R8 Pulse | done: builds and passes its host tests, except the ink line (below) | `test: clipping harness stubs agentBand`, `feat: Pulse as a running head`, `chore: Pulse previews and pairs`, `docs: R8 in NOTES and REFINE` | 5 575 526 (-4 840) | 118 028 (-24) | The running head of §6.9: `layoutPulse` is Kit II's slim head across the column (32 px: a 24 px state glyph, the name in FineBold, the title in Fine, the pips' slot of 128 px, a 2 px hairline); `PULSE_BAND_H` 32 (was 52), `PULSE_HEAD_H` 32 (was 48), `PULSE_STRIP_H` 48 (was 64); with nothing waiting, finished or failed, the pips alone at the right, no rule. The pips are the other agents (the head's own is left out), four, then "+n"; `PulseView` keeps four and the count. The card, tab, kind glyph, "+2" pill, chevron, turn figures and error text are gone (`ask`, `more`, `turn`, `error` left the view; `title` came). Touch moved into the library (`pulseTouch`, tested): a tap from the panel's top edge to the head's bottom, full width, opens Focus; under it the page's; a done or failed head goes on a swipe up or sideways starting on it or up to 32 px under it; a request's head never goes on a swipe (the reader no longer calls `dismiss`). EpubReaderActivity is unchanged; only `agentbanner::band()` moved to 32. Choices: a tap on a done or failed head opens Focus (its Now page holds the last message), not the message screen, so `Touch::OpenMessage` is no longer returned (the reader's case stays); the title is the request's title or question, or the turn's summary (`sum`), never the error, and empty under privacy meta; with fewer than four pips the title takes the room they leave; with the marks off the head clears the whole 48 px strip white, so the cut top line ends on a clean edge where the strip refresh ends; the `clipping_selection_text` harness gains an `agentBand()` stub, so the firmware suite passes 1587 of 1587. Scenes: `pulse-page` (the page alone) and `pulse-overlay` (marks off) added; CalmTest on for all 7 `pulse-*` at 8 marks (4 to 7 drawn); tests for the first line under the head at margins 0 to 5, a page turn drawing page and head in one pass, two strip paints for a request with the 3 s gate, the touch rules and the head's looks; the Glow tests untouched. Not built: the ink line. preview.py now prints what the head adds over `pulse-page`: 0.73% (done) to 0.87% (request with three pips), against "under 0.5%". The hairline alone is 0.23% (868 px), the 24 px disc 0.10%, the FineBold name about 0.13%, so the head the list asks for cannot fit 0.5% with any title. Dropping it would mean a 1 px rule or no bold name, which §3.3 and §6.9 do not allow; the owner or R9 should choose. For R9: the first Kit's `drawPips(Pip*)`, `bannerBox`-era sizes and `Pip::More` have no Pulse user now; `BannerKind`, `bannerHash` and `AgentBanner` keep their old names |
| R9 Polish | done: builds and passes its host tests, except the Pulse ink line (R8) | `refactor: one Kit and glyph set, older screens`, `chore: R9 previews and pairs`, `docs: R9 in PLAN, NOTES, MORNING, REFINE` | 5 563 142 (-12 384) | 118 028 (+0) | Earlier lists: the R6 leftover is built, a job that exited non-zero now shows the failed state glyph beside its cross (`focusNowFrom`). The older screens on the Head part and the tokens: the message header (`drawHeader`, 56 px, back, a 24 px glyph, the name in Label, the battery), the keyboard and quick-reply tiles (32 px tile glyphs, 2 px lines, radius 6, the chosen candidate's 4 px underline, Send a framed key with `send32`), pairing (48 px digits and runes, `bt24` and `bt48`) and update (`update24`, `update48`, the progress as the Gauge part); the same words, keys, taps and refresh gates. Removed: Kit.h, Kit.cpp and KitTest.cpp, the first tokens, the fonts Title and Tiny (`Font` is Read, ReadBold, Label, LabelBold, Fine, FineBold), the first pass's 20, 28, 36, 44 and 52 px glyphs, the `question` state glyph, `Look`, `sessionLook`, `lookGlyph` and `agentGlyph` (Kinds has `sessionState`), `Pip::More`, the pips' overhang; one `glyphMid`, `textLeft`, `textLines`, `formatCountdown` and `formatDiff` (Home's and Focus's copies gone). Moved: the turn chips and exit code to Focus, `drawSmallCross` to Parts, `Pip` to Pulse. `agentui::v2` is now `agentui`. Glyphs.h holds 166 glyphs. CalmTest checks every scene with no exemption (`EverySceneIsChecked`); every scene is at or under 10% ink in calm.tsv. The `kit` sheet and its picture are gone; `kit2` moved to `scenes::sheets()`, drawn by the preview but not a screen. Not built: the Pulse head still adds 0.73% to 0.87% ink over its page (R8's line, left for the owner); the Details drop count ("+12 earlier") is still not drawn; the older screens draw through GfxRenderer, so they have no host pictures and were walked in code only; `BannerKind`, `bannerHash` and `AgentBanner` keep their names. The firmware test/ suite passes 1573 of 1573 |

# Folio: the fun

Two features that do nothing for the work and make the reader feel lived in ([PLAN.md](PLAN.md)
is the rest of Folio). Built and host-tested only: **nothing here has run on a panel yet**. The
hardware tests are H9 and H14 (Blot II) in [NOTES.md](NOTES.md).

| | What | Where | Refreshes it adds |
| --- | --- | --- | --- |
| **Blot** | A drop of ink with a face. His face and the state mark at his shoulder are how the agents are doing; his body grows with the days you use him. | Home's agents card; the quiet Deck; the hub of the Colophon | 0 |
| **The Colophon** | The day's closing page: a 24-hour dial of finished turns, the day's figures, the last seven days. | The sleep screen, when the reader is put down outside a book | 0 |

One switch: the Legend's last page, row **Blot** (off, Blot, Blot and the Colophon), or
`CMD:ALINK FUN 0|1|2`. It ships at 2.

## 1. Why these two

The owner asked for what a first-party team would add: small, polished, a little surprising, not
part of the device's job. Eight ideas were on the table. The rule that chose between them is the
panel's: **a feature may not cause a refresh**. E-ink wears with every waveform, so the fun has to
ride on paints that happen anyway. Two paints do: a screen that is being drawn for its own reasons,
and the sleep screen, which the reader paints every time it is put down.

| Idea | Verdict |
| --- | --- |
| Sleep-screen "day in agents" poster | **Built: the Colophon.** The sleep screen is painted anyway and then stays for hours: the one place a picture costs nothing and is looked at most. |
| Living mascot | **Built: Blot**, redrawn as Blot II in the second pass (section 2): three bodies, six faces and the state marks, about 5.3 KB, drawn only inside paints that happen anyway. |
| Sundial / agent clock face | **Folded into the Colophon**: its dial is a 24-hour clock, with a bead where the day stood when the page was made. A live clock face would repaint on a timer. |
| Streak / garden | **Folded into the Colophon**: the row of seven days and the run's length. |
| Generative art from the day's work | **Folded into the Colophon**: the dial is drawn from the day and looks different every day. |
| Finish animation | Not built. Even three fast frames are three refreshes per finish that nothing else needs, dozens a day. |
| Year in review | Not built. It needs a year of history the reader does not keep (16 finishes and 32 days are held), or a protocol change. |
| Haiku of the commits | Not built. It is words (principle 4: glyphs over words) and needs commit text the protocol does not carry. |

Neither feature needs a protocol change: the daemon, the link and the model are untouched.

## 2. Blot II

A drop of ink (the reader is an ink screen) with a leaning tip, two feet and a face. The second
pass ([REFINE.md](REFINE.md) §5) redrew him in layers, so he is one creature with the rest of the
screen and costs a third of what he did:

1. **A body** for his age, 96 px, solid ink.
2. **A face** for his mood, a 48 px mask drawn in white over the body at (24, 40) of his box, so the
   eyes and mouth are paper.
3. **A mark**: the 24 px state glyph of his mood at his upper left (2, 2), the same ring, half,
   check and discs every other screen draws for an agent (§4.4 of REFINE.md). His private marks of
   the first pass (a bang, dots, a cross, a plus, "zZ") are gone.

`agentui::drawPet(canvas, box, mood, stage, waking)` draws the three. He always shows the most pressing
thing (`agentui::moodOf`):

| Mood | When | Face | Mark |
| --- | --- | --- | --- |
| Alert | a request or a question waits | wide eyes, a small round mouth | needs you (solid disc, paper bang) |
| Sad | a turn failed | lids sloping down, a frown | failed (solid disc, paper cross) |
| Busy | an agent works | eyes to the side, a flat mouth | working (half-filled ring) |
| Happy | a turn finished, nothing else is going on | smiling lids, a smile | done (ring and check) |
| Asleep | nothing | lids down | none |

### His touches

The tamagotchi part. Each rides a paint that happens for another reason; none asks for one, starts
a timer or is read by a repaint hash (`PetTest` holds that).

| Touch | When | What changes | State |
| --- | --- | --- | --- |
| Growing | his age is the number of days on which a turn finished | three bodies: a droplet (days 0 to 6), Blot (7 to 29), Blot with a curl and a drop (30 on) | NVS `alink` / `age`, 2 bytes, raised when the day ledger rolls on from a day with a finished turn: written at most once a day |
| Waking | the reader wakes from sleep onto Home | the first paint of Home shows his waking face (one eye open, a yawn); the next paint, whenever it comes, his mood | a flag in RAM, used by that first paint |
| Thanks | you answered a request on the reader (allow, always, deny, an option or a form) | he is happy on the next paint of Home or the Deck that shows him, once, even while agents work | a flag in RAM, cleared by the paint that shows it |

A touch never hides a request that waits or a turn that failed: with the mood Alert or Sad he shows
that mood, and thanks waits for a paint where he can be happy. He never announces that he grew: one
morning he is different. `CMD:ALINK AGE <n>` sets his age, for the hardware test (H14).

Where he lives:

- **Home**, the picture of the agents card ([home-request](preview/home-request.png)). With the fun
  off his place shows the mood's 52 px state glyph, so nothing moves.
- **The quiet Deck.** Linked, no agents: Blot sleeps where the PC-with-a-check mark was
  ([deck-blot](preview/deck-blot.png); with the fun off it is the old mark,
  [deck-empty](preview/deck-empty.png)). It tells the same thing, "all is well, nothing runs".
- **The hub of the Colophon**, asleep, in the body of his age, with "day N" (his age) under him in
  Fine. The page is put down for the night: he sleeps whatever the agents' mood was.
- The Legend: his moods in the drawn rows, and the 24 px `pet` glyph on his settings row.

Blot never moves and never repaints by himself. A change of mood, of age or a touch is seen the next
time something else paints.

## 3. The Colophon

A colophon is the note at the end of a book that says how it was made. This one closes the day
([colophon-day](preview/colophon-day.png), [colophon-busy](preview/colophon-busy.png),
[colophon-alert](preview/colophon-alert.png), [colophon-failed](preview/colophon-failed.png),
[colophon-first](preview/colophon-first.png)). From the top:

- **The dial.** 24 hours round a ring, midnight at the bottom, the morning up the left side, noon
  at the top. An hour in which a turn finished grows a spoke: one turn is 22 px, each further turn
  15 px, up to six. A spoke that ends in a ring had a failed turn in that hour. Hours with nothing
  are a dot. A bead on the ring marks the time the page was made, to the half hour. Blot sleeps in
  the hub, with "day N" under him in Fine.
- **The counts.** Turns finished (the 32 px done glyph) and, when there are any, turns failed (the
  failed glyph), each count in Read.
- **The figures.** Files changed, lines added and removed, the agents' working time: the sums of
  the turn figures the daemon sends with a finish, each a 24 px glyph and its figure in Fine. A
  figure no finish carried is left out, never shown as zero (principle 6).
- **The week.** Seven 16 px pips, the oldest at the left, today at the right over a short rule: a
  done pip for a day with a finished turn, an idle pip for one without. A run of two days or more
  is counted beside them in Label. Today does not break a run until it is over.

Three type sizes (Read, Label, Fine) and one word ("day"); no title: 2 to 4 % of the panel is ink.

**When it shows.** The reader goes to sleep, and all of these hold:

- the fun is at 2;
- it was not put down on a book (a book keeps its cover or whatever the sleep setting says);
- the sleep screen setting is not Blank, Quick Resume or one of the transparent modes (they keep
  theirs);
- the ledger holds today, and a turn finished today or agents were there when it went to sleep.

Otherwise the sleep screen is what it was. The page is always dark on light, whatever the Dark /
Light sleep setting says: a page of black held for hours is what the panel likes least.

**The ledger.** The page is drawn from what the reader itself saw (`agentui::DayLedger`, 124
bytes): per local hour the finished and failed turns, the day's sums, a 32-day map of days with a
finished turn, and the last 16 finishes so none is counted twice. It is counted while linked, on
main-loop passes that run anyway (at most every 2 s, a scan of twelve sessions). A finish is a
session sitting in `done` or `error` with a new state-change time, so one that happened while the
reader slept is still counted when it wakes and links, in the hour it happened, as long as the
session has not moved on. What the reader never saw (two turns of one session during one sleep) is
not on the page: the Colophon is the day as seen from the reader, not the daemon's books.

The ledger is written to NVS (`alink` / `day`, 128 bytes) on the way to sleep, and only when it
changed. Sleep is a chip reset on this board, so it is read back at boot. A reboot that is not a
sleep (an update, a crash) loses what was counted since the last sleep.

## 4. Budgets

### Panel

| | Refreshes per hour | Per day, typical | Mode |
| --- | --- | --- | --- |
| Blot on the Deck | 0 added | 0 added | Drawn inside the Deck's own paint (fast, with the screens' shared half-refresh cadence). The quiet Deck does not repaint by itself, with Blot or without. |
| The Colophon | 0 added | 0 added. Every sleep already paints a sleep screen; with 5 to 15 sleeps outside a book a day, 5 to 15 of those paints show the Colophon instead of the logo, a cover or a picture. | The sleep screens' own: one clean pass to white, then the page, both `kSleepClean` (half refresh on this panel). Exactly the default sleep screen's two. |

- No timer, no animation, no frame of its own. Neither feature calls `requestUpdate()`.
- No full refresh is added anywhere, and the half-refresh cadence of the agent screens is untouched.
- A clean pass **before** the page: the sleep path's white half refresh, as before the default
  screen. A clean pass **after**: a wake from a sleep outside a book lands on Home with
  `needsWakeRefresh`, so Home's first paint is a half refresh (`main.cpp`, unchanged).
- Nothing solid: the largest filled shape on the Colophon is a spoke's 16 px cap; Blot's body is
  about 60 px across. A host test holds the first (`Colophon.EverySceneDrawsInsideItsZones`).
  Total ink is 1.8 to 4.2 % in the five preview scenes; the default Dark sleep screen is about 97 %.
- On the cable, Desk mode's rule stands (one cosmetic repaint a minute at most, only on a change):
  Blot adds no field that changes by itself.

### Power

- Nothing periodic: no timer, no wake source, no change to the 80 MHz idle or the panel power-down.
- The ledger scan runs inside `agentlinksvc::tick()` while a link exists: under 200 comparisons
  every 2 s on a loop that runs anyway.
- One NVS write of 128 bytes per sleep, and only when the day changed.
- Drawing the Colophon is about 900 small fills and Blot's three masks, once, in a sleep path that
  already clears and paints the screen.
- Blot's age: one NVS write of 2 bytes on the first ledger roll of a day after a day with a finished
  turn. The touches are two flags in RAM.

### Flash and RAM

| | Cost |
| --- | --- |
| Flash | +11 504 B: 5 567 738 B, 85.0 % of the app slot (was 5 556 234 B, 84.8 %). `firmware.bin` 5 573 120 B, 980 480 B of the OTA slot free |
| Static RAM | +144 B (117 940 B): the ledger with its zone (128 B) and the page's inputs |
| Heap | none |
| Stack | the page's view and layout, about 120 bytes, in the sleep path |

Blot II: three bodies of 1 152 bytes, six faces of 288 bytes and the 28 px whole mask of the
Legend (112 bytes), about 5.3 KB; the first pass's five whole faces were 5.8 KB. His marks are the
24 px state glyphs, shared with every screen. R2 (the glyph set and Blot II) came to +1 428 B of
flash and +8 B of static RAM over R1 (REFINE.md §10).

## 5. Turning it off

| | Blot on the Deck | Colophon |
| --- | --- | --- |
| `CMD:ALINK FUN 0`, or the row's cross | off | off |
| `CMD:ALINK FUN 1` | on | off |
| `CMD:ALINK FUN 2` (default) | on | on |

The status line after `ALINK_OK` ends with `fun <n>`. `CMD:ALINK DAY` prints the ledger. The
setting is NVS `alink` / `fun`; an older build ignores it and the `day` blob. At 0 the ledger is
still counted (it costs nothing and the page is right the day the switch goes back on).

## 6. Code

| | |
| --- | --- |
| `lib/AgentUi/include/AgentUi/Colophon.h`, `src/Colophon.cpp` | `Mood`, `moodOf`; Blot II's `petStage`, `petBody`, `petFace`, `petMark`, `PetTouch`, `petMood`, `petWaking`; `DayLedger`, `ledgerRoll`, `ledgerNote`, `ledgerScan`, `ledgerStreak`, `ledgerDayCounts`; `ColophonView`, `layoutColophon`, `colophonPet`, `colophonAge`, `drawColophon`, `colophonDue`. Pure, as the rest of AgentUi. |
| `lib/AgentUi/src/Parts.cpp` | `agentui::drawPet`: body, face in white, mark |
| `scripts/gen_agent_glyphs.py` | Blot's three bodies (`pet_body1_96` to `pet_body3_96`), six faces (`pet_asleep48` to `pet_waking48`; it fails if a face has ink outside its mask), `pet28`, `dial28` |
| `lib/AgentUi/src/Home.cpp`, `Deck.cpp`, `Legend.cpp` | `HomeView::pet` and `DeckView::pet` (last, read by no hash), `deckShowsPet`; the third settings row |
| `src/agentlink/AgentDay.*` | the ledger on the device: load, count, store, draw, `CMD:ALINK DAY`; Blot's age and the two touches (`petTouch`, `petWake`, `petThank`, `petShown`, `setPetAge`) |
| `src/agentlink/AgentLinkService.*` | `funMode()`, `setFun()`, `CMD:ALINK FUN`, `CMD:ALINK AGE` |
| `src/activities/agentlink/` | Home and the Deck put the touches into the view before they draw and clear what they showed; Focus and Review raise thanks when an answer is sent; `main.cpp` raises waking on a wake onto Home |
| `src/activities/boot_sleep/SleepActivity.cpp` | nine lines: the Colophon in place of the sleep screen when it is due |
| `lib/AgentUi/test/ColophonTest.cpp`, `ColophonScenes.*`, `PetTest.cpp` | the ledger and the page; Blot's moods, stages, faces, marks, touches and hashes; 5 scenes, plus `deck-blot` |

## 7. Not built, and limits

- The page counts what the reader saw (section 3). An exact day needs the daemon to keep it: a
  protocol change, left out on purpose.
- Away from the PC the page uses the reader's own clock and the last zone a PC sent; Blot is then
  asleep, whatever the agents do.
- Blot shows on Home, the quiet Deck and the Colophon. A mood in the Deck's rail was left out: the
  rail is full, and a mark that changes there would ask for repaints.
- His age counts days the reader saw a turn finish while linked, so a reader that stays away from
  the PC does not age him. A reboot that is not a sleep keeps his age (it is written when it
  grows) but forgets the two touches.
- No words means no date on the page. The bead says when; the week row says which day.

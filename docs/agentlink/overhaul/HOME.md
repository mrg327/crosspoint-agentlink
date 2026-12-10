# Folio: Home

Home is the reader's first screen, shared by the agents and the book. It is a glance (REFINE.md
§6.1, C4): **does anything need me, and my book.** Everything else is one tap away. Built and
host-tested only: **nothing has run on a panel yet**. The hardware test is [NOTES.md](NOTES.md) H15
(H11 tested the first pass).

Pictures are drawn on the host from the same code the reader runs
(`lib/AgentUi/tools/preview.py`); the cover in them is a stand-in for the book's own bitmap.
[pair-home-request](preview/pair-home-request.png) and [pair-home-quiet](preview/pair-home-quiet.png)
show the first pass beside this one.

| A request waits | Agents at work | Nothing running |
| --- | --- | --- |
| ![](preview/home-request.png) | ![](preview/home-working.png) | ![](preview/home-quiet.png) |

## 1. What Home has to do

1. Show at a glance whether an agent needs the owner, and which one.
2. Open the book being read in one tap, as before.
3. Reach the Deck, the library, the files, the transfer screen and the settings in one tap each.
4. Stay honest with no PC, no agents, Bluetooth off, or no book.
5. Cost the panel and the cell no more than the classic Home when nothing needs the owner.

The first pass did all five with 38 marks and 11 frames; the owner found it busy. This pass does
them with at most 28 marks, no frame, and nothing that folds.

## 2. The design

Zones of fixed size, y from the top of the screen area (466 x 788 on the X4 Pro), built from the
second pass's tokens and parts (`Parts.h`) only. The column is the area less 16 px each side.

| Zone | y | Holds |
| --- | --- | --- |
| Head | 0 to 56 | The link glyph at the left (Bluetooth or USB; struck when lost; none when there is no link, since the agents zone says why). The Legend glyph and the battery at the right. No host name, no back |
| Lost band | 56 to 64 | Hatched, only while the link is lost |
| Agents | 64 to 248 | Blot at 16, 72 with his state mark at his upper left. At indent 112: the lead agent's name in Read bold at y 72; its kind glyph and title on at most two Label lines from y 112; at y 192 the other agents as 16 px pips, six and then "+n" |
| Rule | 256 | |
| Book | 272 to 498 | The cover 150 x 226; at indent 160 the title in Read (two lines), the author in Label, and on the zone's last line one gauge with no figure |
| Rule | 506 | |
| Recent | 514 to 682 | Three books read before, one Label line of 56 px each |
| Dock | 716 to 788 | Unframed 32 px glyphs in 72 px cells: library, files, plugins or catalog (as on the classic Home), transfer, settings |

**The lead** is the agent the Deck leads with (the first live session in the model's order: a
waiting one first). Its line is what it asks (the request's kind glyph and title, or a question's
mark and text), else what its turn is about (a working agent's summary, a job's run glyph), else
how it ended (the last message, the failure). An idle lead has a name and no line. With the privacy
setting that hides agent text, the line is empty.

**Blot carries the state.** His mark is the 24 px state glyph of his mood, so the lead has no
state glyph of its own (C3). With the fun off (`FUN 0`) his box shows the lead's 48 px state glyph
instead, and nothing with no agent.

**Gone from the first pass:** the host name, the tallies, the chevron, both usage bars (the Deck and
Gauges have them), the hero's disc, countdown, note, command and age, both cards' frames, the
dock's frames, the progress figure, the fold.

### Taps and keys

| Where | Does |
| --- | --- |
| Blot (his column, the zone's height) and the pips' line | The Deck |
| The lead's name and title | Focus on the lead while it waits or works on a live link; else the Deck. Leaving that Focus (Back, an answer, the request ending, a lost link) goes to the Deck, not Home |
| The book zone | Opens the book. Empty shelf: the library |
| A recent row with a book | Opens it. An empty row takes no tap |
| A dock glyph | Opens its screen |
| The Legend glyph | The Legend |
| Top band of the head | The control centre, as on every Home |
| Swipe up from the foot | The Deck |
| Side key up / down | The Deck / the book |
| Front keys (boards that have them) | Left, right: choose a dock glyph (the 4 px underline under it, one fast refresh). Confirm: open it; with none chosen, the lead's request (Focus, left to the Deck) when it waits, else the book. Back: the book |

Nothing on Home answers a request. Allow, Deny and the holds stay in Focus and Review, one tap
away, where the audit's guards are. Every tap box is at least 56 px (`TOUCH_MIN`) on its short side;
a host test holds it for every state. The recent rows are 56 px, the smallest.

## 3. States

Each state keeps every zone's box (HomeTest compares them across all scenes). An empty state is
Blot, one 48 px glyph and one Label line at indent 112.

| State | Picture | What shows |
| --- | --- | --- |
| A request waits | [home-request](preview/home-request.png) | Blot alert with the solid disc; the run glyph and the request's title; five pips |
| A question waits, book has no cover | [home-question](preview/home-question.png) | The question mark and the question; a framed blank cover with the open book |
| Working | [home-working](preview/home-working.png) | The turn's summary, no kind glyph (it would change with every call) |
| Done | [home-done](preview/home-done.png) | The last message's first lines |
| Failed | [home-failed](preview/home-failed.png) | The failure |
| Twelve agents | [home-many](preview/home-many.png) | Six pips and "+5" |
| Linked, no agent | [home-quiet](preview/home-quiet.png) | Blot asleep; the two lines and the pips empty |
| Never paired | [home-unpaired](preview/home-unpaired.png) | The Bluetooth glyph, "Pair with a PC". The pet opens the Deck, which leads to pairing |
| A PC is known, not there | [home-nopc](preview/home-nopc.png) | The struck monitor, "Waiting for the PC" |
| Bluetooth off, no cable | [home-btoff](preview/home-btoff.png) | The struck Bluetooth glyph, "Bluetooth is off" |
| Link lost with an agent shown | [home-lost](preview/home-lost.png) | The last content stays, the band under the head, the link glyph struck; the lead opens the Deck |
| No book yet | [home-nobook](preview/home-nobook.png) | The open book in the glyph column, "No open book"; the zone opens the library |
| First run: no PC, no book | [home-first](preview/home-first.png) | Both of the above |
| The fun off (`FUN 0`) | [home-plain](preview/home-plain.png) | The lead's 48 px state glyph in Blot's box |
| Front keys, five dock glyphs | [home-keys](preview/home-keys.png) | The 4 px underline under the second |

"Never paired" and "not there" are told apart by `agentlinksvc::knowsPc()`: a PC linked since boot,
or a bond in the BLE store (read while the stack is up). A build without BLE never says "Pair".

Every `home-*` scene keeps the calm rules (`CalmTest`, budget 28 marks) and is under 10% ink
([calm.tsv](preview/calm.tsv): 2.3% to 6.1%).

## 4. Refresh budget

Home never repaints on a timer. It rebuilds its view from the link's state when the link reports a
change, hashes it, and lets the shared gate (`agentlink::RepaintGate`) decide.

- **Urgent** (`urgentHash`): the link's state (live, lost, off, never paired, not there); the lead's
  identity, state, request and title; the pips (one state an agent). At most one paint per 3 s.
- **Cosmetic** (`allHash`): everything else, the book's progress, the battery and the dock's choice
  among it. It rides along with the next paint and causes none (the cosmetic timer is off).
- **Neither:** Blot's stage, waking and thanks. They ride the paint that comes.

| State | Paints |
| --- | --- |
| Entering Home | 1 fast (half after a wake, or when the shared cadence or a long-held frame asks) |
| Idle, agents working, calls and ages moving | **0** |
| An agent changes state, a request appears or clears, the lead changes | 1 fast, at most 1 per 3 s; changes inside 3 s fold into one |
| A working lead's turn summary changes | 1 fast (it is the lead's title) |
| Link lost (after the shared 10 s debounce) or back | 1 fast |
| A cover seen for the first time | 1 extra (the "Loading" popup while the thumbnail is made), once per book |
| A dock glyph chosen by key | 1 fast per press |
| A tap that opens nothing | 0, or 1 when something cosmetic moved |

All paints go through `agentscreens::present`, so the shared cadence (a half refresh every 15
paints, a clean one after a frame held 10 min) applies. Black: the largest fill is a gauge's 8 px
bar (a test holds every fill to 16 px on its short side); Blot is a 96 px glyph, about half ink.

Power: no timer, no fetch, no keep-awake, no hold of the pairing window.

## 5. Cost

| | Before (R2, `ddf8a202`) | This pass (R3) |
| --- | --- | --- |
| Flash | 5 593 326 B | 5 599 286 B, **+5 960 B** (85.4% of the 6 553 600 B slot) |
| Static RAM | 118 052 B | 118 052 B (+0) |

The growth is Home being the first screen built on Kit II: the parts it links (the head, the pips,
the gauge, the dock, the battery; about 2.8 KB that later streams share) and the house-line glyphs
at its sizes that nothing linked before (the 48 px states and link glyphs, the 32 px dock, the 24 px
kinds; about 4 KB). The first pass's sizes they stood beside are gone since R9, which made Kit II
the one Kit (`agentui`, no `v2`) and left one glyph set: 16, 24, 32 and 48 px (flash 5 563 142 B).

Heap while Home is open: the activity is under 6 KB (asserted), of which two views and a layout are
under 4 KB (asserted). The classic Home's cover snapshot buffer (48 KB) is not taken: a paint reads
the thumbnail from the card again, and paints are rare. The cover's height (226) is the classic
theme's, so thumbnails already cached serve.

## 6. The first pass, and why it changed

The first pass had two cards and a dock: the agents' card (Blot, four tallies, two usage bars, the
Deck's hero) folded to its head when no agent showed, and the room went to the books read before.
It was honest and complete, but it asked the owner to track 38 marks, and its height moved. The
second pass keeps its fixed places and its one-tap reach, and moves everything that is not the
glance one level down (REFINE.md §2, C4): usage to the Deck's dock and Gauges, the request's body
and countdown to Focus, counts to the pips.

## 7. Going back

- `CMD:ALINK HOME 0` on the serial console, or the Legend's last page, fourth row (the house).
  `HOME 1` returns. Kept in NVS (`alink` / `home`, default 1). It takes effect at once: the Home on
  screen swaps itself.
- `CMD:ALINK STATUS` now ends `… fun 2 home 1`.
- The classic Home is untouched and still holds its Agents line.

## 8. Code

| File | Holds |
| --- | --- |
| `lib/AgentUi/include/AgentUi/Home.h`, `src/Home.cpp` | View, layout, drawing, hit test, hashes, from `Parts.h`. Pure; no device types |
| `lib/AgentUi/test/HomeTest.cpp`, `HomeScenes.*` | 17 tests; the 15 scenes behind the pictures (`CalmTest` and the scene-wide tests cover them too) |
| `src/activities/agentlink/AgentHomeActivity.*` | The screen: shelf, cover, gate, input |
| `src/activities/ActivityManager.cpp` | `goHome` picks the Home |
| `src/agentlink/AgentLinkService.*`, `AgentLinkBle.*` | The setting, `HOME 0\|1`, `radioOff()`, `knowsPc()` (`hasBond()`) |

No protocol change; the daemon and core are as they were.

## 9. Not built, and limits

- Nothing measured on the panel: draw time, the look of the cover next to Folio's line work, touch
  sizes.
- The first paint after a wake is not held for the link, so a wake with agents live paints twice.
- The folder mark means both "project" (Legend) and Files (dock).
- The `agentlink` env (boards without PSRAM or touch) was not built; the key path is host-tested
  for its drawing only.
- The cover is the book's own bitmap, dithered as on the classic Home, with the renderer's 1 px
  outline; no restyle to match Folio.
- Recent books show their title only: no author, no progress, no cover.
- The front keys choose dock glyphs only, as before; the agents and the book are reached by
  Confirm (the lead's request, else the book), the side keys and Back.
- A working lead's title is its turn's summary, which is urgent: an agent that rewrites its summary
  often repaints Home that often, at most once per 3 s.
- Only English has the new words ("Home", the Legend's row, "Pair with a PC", "Bluetooth is off").

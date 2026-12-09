# Folio: Home

Home, shared by the agents and the book. Until now the agents were one line in Home's menu; the
reader is as much an agent console as a book, and its first screen now says so. Built and
host-tested only: **nothing has run on a panel yet**. The hardware test is
[NOTES.md](NOTES.md) H11.

Pictures are drawn on the host from the same code the reader runs
(`lib/AgentUi/tools/preview.py`); the cover in them is a stand-in for the book's own bitmap.

| A request waits | Agents at work | Nothing running |
| --- | --- | --- |
| ![](preview/home-request.png) | ![](preview/home-working.png) | ![](preview/home-quiet.png) |

## 1. What Home has to do

1. Show at a glance whether an agent needs the owner, and which one.
2. Open the book being read in one tap, as before.
3. Reach the Deck, the library, the files, the transfer screen and the settings in one tap each.
4. Stay honest with no PC, no agents, Bluetooth off, or no book.
5. Cost the panel and the cell no more than the classic Home when nothing needs the owner.

## 2. Options considered

| | Option | For | Against |
| --- | --- | --- | --- |
| 1 | **Two cards and a dock.** Agents card above, book card below, one row of marks at the foot | Both halves visible at once; fixed places, so a tap lands where it did yesterday; reuses the Deck's hero | The hero is shorter than on the Deck (176 px of body, not 300) |
| 2 | Two pages, Read and Agents, swiped | Each half gets the whole screen | One half is always hidden: a request waits unseen on the other page, or the book does. Each swipe is a refresh |
| 3 | The Deck as Home, with the book as one spine | Agents fully in front | The reader stops being a reader first; no cover; library and settings one more step away |
| 4 | One hero slot that holds whatever matters most (request, else book), the rest in a list | Strong focus | The layout moves under the finger when a request comes; a tap aimed at the book can land on Allow's neighbour. The audit's P0-3 was this fault |
| 5 | Classic Home plus a status band | Smallest change | Still one line for the agents: what the owner asked to leave behind |

**Chosen: 1.** It is the only one where neither half is ever hidden and nothing moves under a
finger. The one layout change it has (the agents card folds to its head when there is no agent to
show, and the room goes to recent books) happens only when the first agent appears or the last one
leaves, not while a request is on screen.

## 3. The design

480 x 800, drawn inside the panel's safe area (466 x 788). From the top:

| Part | Height | Holds |
| --- | --- | --- |
| Rail | 56 | Link mark and the PC's name, battery. No back mark: Home is where back ends |
| Agents card | 348, or 116 folded | **Head** (108): Blot, four tallies (needs you, working, done, failed), a chevron, the 5 h and weekly usage as two small bars. **Hero** (56 + 176): the Deck's hero card for the agent that matters most, drawn by the Deck's own code |
| Books card | 268, or 500 when the agents card is folded | Cover 150 x 226, title (up to 3 lines), author, progress bar and percent. Folded: up to 3 books read before, one row of 72 each |
| Dock | 80 | Library, Files, Plugins or Catalog (as on the classic Home), Transfer, Settings. Marks only, 72 high |

Gaps of 12 between parts. The agents card's frame is 6 px while its hero waits for the owner and
4 px otherwise; Blot's "!" carries the rest, so the card has no corner tab.

Glyphs over words: the only words are the PC's name, the agent's own text (project, request,
question) and the book's title and author. Tallies, usage, link, dock are marks and figures. Six
new marks (library, gear, transfer, puzzle, Bluetooth off, home) are in the Legend.

Every tappable box is at least 60 px (7 mm) on its short side; the dock's marks are 72 px, the
cards far larger. A host test holds this for every scene.

### Taps and keys

| Where | Does |
| --- | --- |
| Hero | Opens Focus on that agent (while the link is live; else the Deck) |
| Rest of the agents card | Opens the Deck |
| Book | Opens the book. Empty shelf: the library |
| A recent book | Opens it |
| A dock mark | Opens its screen |
| Top band of the rail | The control centre, as on every Home |
| Swipe up from the foot | The Deck, as on the classic Home |
| Side key up / down | The Deck / the book |
| Front keys (boards that have them) | Left, right: choose a dock mark (an outline, one fast refresh). Confirm: open it; with none chosen, the waiting request, else the book. Back: the book |

Nothing on Home answers a request. Allow, Deny and the holds stay in Focus and Review, one tap
away, where the audit's guards are.

## 4. States

| State | Picture | What shows |
| --- | --- | --- |
| A request waits | [home-request](preview/home-request.png) | Heavy frame, Blot alert, the request in the hero |
| A question waits, book has no cover | [home-question](preview/home-question.png) | The same; a drawn blank cover with the title |
| Working | [home-working](preview/home-working.png) | The agent's current call |
| Done | [home-done](preview/home-done.png) | The last message's first lines |
| Failed | [home-failed](preview/home-failed.png) | The failure |
| Linked, no agent | [home-quiet](preview/home-quiet.png) | Card folded, Blot asleep, recent books |
| Never linked to a PC | [home-nopc](preview/home-nopc.png) | Folded; a PC mark and a plug. The card opens the Deck, which leads to pairing |
| Bluetooth off, no cable | [home-btoff](preview/home-btoff.png) | Folded; the Bluetooth-off mark |
| Link lost with agents shown | [home-lost](preview/home-lost.png) | The last state stays, the rail's foot is hatched, the hero opens the Deck |
| No book yet | [home-nobook](preview/home-nobook.png) | An open-book mark; the card opens the library |
| First run: no PC, no book | [home-first](preview/home-first.png) | Both of the above |
| The fun off (`FUN 0`) | [home-plain](preview/home-plain.png) | A plain mark where Blot was |
| Front keys, five dock marks | [home-keys](preview/home-keys.png) | The chosen mark outlined |
| No usage yet | [home-nousage](preview/home-nousage.png) | Empty tracks, as on the Deck's dock |

With the privacy setting that hides agent text, the hero shows marks and figures only (tested).

## 5. Refresh budget

Home never repaints on a timer. It rebuilds its view from the link's state when the link reports a
change, hashes it, and lets the Deck's gate (`agentlink::RepaintGate`) decide. Its urgent set is
**narrower** than the Deck's:

- the waiting requests (their ids and their count),
- which agent is the hero, while it waits,
- whether there is an agent to show at all (the fold),
- the link lost under shown agents (after the shared 10 s debounce, at most once per 30 s).

Everything else rides along with the next paint and causes none: other agents, states, ages,
tallies, usage, Blot's face, the battery, the link coming or going while nothing is shown. The
cosmetic timer is off. Urgent paints are at most one per 3 s. All paints go through
`agentscreens::present`, so the shared cadence (a half refresh every few fast ones, and after a
frame held over 10 minutes) applies as on the Deck.

| State | Paints |
| --- | --- |
| Entering Home | 1 fast (half after a wake, or when the shared cadence or a long-held frame asks) |
| Idle, linked or not, agents working or not | **0 per hour** |
| A request appears, or clears | 1 fast each, at most 1 per 3 s; several changes inside 3 s fold into one |
| The first agent appears, or the last leaves | 1 fast (the fold) |
| An agent finishes, fails, starts, changes call | 0 |
| Link lost, agents shown | 1 fast after 10 s, at most 1 per 30 s. Its return: nothing on its own; the next paint is a half |
| Link lost or back, card folded | 0 |
| Wake from sleep with agents live | 1 half, then up to 1 fast when the link's state arrives. Accepted; holding the first paint for the link was not built |
| A cover seen for the first time | 1 extra (the "Loading" popup while the thumbnail is made), once per book |
| A dock mark chosen by key | 1 fast per press |
| A tap that opens nothing | 0 |

Worst case with requests coming all the time: 20 fast paints a minute, the same ceiling as the
Deck. Black: the largest filled area is 16 px on its short side (a test holds it); the hatch for a
lost link is a band, not the screen. Nothing dark is held.

Power: no timer, no fetch (the usage bars use what the link already has; no graph is asked for), no
keep-awake, no hold of the pairing window. Home sleeps on the reader's usual timeout. Desk mode
stays the Deck's.

## 6. Cost

| | Before (`b92b99dd`) | With Home |
| --- | --- | --- |
| Flash | 5 573 094 B (85.0%) | 5 585 354 B (85.2%), **+12 260 B** |
| `firmware.bin` in the 6 553 600 B OTA slot | 5 578 464 B | 5 590 736 B: fits, 962 864 B (14.7%) free |
| Static RAM | 117 964 B | 117 964 B (+0) |

Heap while Home is open: the activity is under 6 KB (asserted), of which two views and a layout are
under 4 KB (asserted). The classic Home's cover snapshot buffer (48 KB) is not taken: a paint reads
the thumbnail from the card again, and paints are rare. The cover's height (226) is the classic
theme's, so thumbnails already cached serve.

## 7. Going back

- `CMD:ALINK HOME 0` on the serial console, or the Legend's last page, fourth row (the house).
  `HOME 1` returns. Kept in NVS (`alink` / `home`, default 1). It takes effect at once: the Home on
  screen swaps itself.
- `CMD:ALINK STATUS` now ends `… fun 2 home 1`.
- The classic Home is untouched and still holds its Agents line.

## 8. Code

| File | Holds |
| --- | --- |
| `lib/AgentUi/include/AgentUi/Home.h`, `src/Home.cpp` | View, layout, drawing, hit test, hashes. Pure; no device types |
| `lib/AgentUi/include/AgentUi/Deck.h` | `buildHero`, `drawHero`: the Deck's hero, shared |
| `lib/AgentUi/test/HomeTest.cpp`, `HomeScenes.*` | 13 tests; the 14 scenes behind the pictures (the scene-wide tests cover them too) |
| `src/activities/agentlink/AgentHomeActivity.*` | The screen: shelf, cover, gate, input |
| `src/activities/ActivityManager.cpp` | `goHome` picks the Home |
| `src/agentlink/AgentLinkService.*` | The setting, `HOME 0\|1`, `radioOff()` |
| `scripts/gen_agent_glyphs.py` | The new marks |

No protocol change; the daemon and core are as they were.

## 9. Not built, and limits

- Nothing measured on the panel: draw time, the look of the cover next to Folio's line work, touch
  sizes.
- The first paint after a wake is not held for the link, so a wake with agents live paints twice.
- The folder mark means both "project" (Legend) and Files (dock).
- The `agentlink` env (boards without PSRAM or touch) was not built; the key path is host-tested
  for its drawing only.
- The cover is the book's own bitmap, dithered as on the classic Home; no restyle to match Folio.
- Recent books show title, author and a small progress bar, no covers.
- Only English has the new word ("Home", the Legend's row).

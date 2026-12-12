# Folio, second pass: morning sheet

The owner found the first pass busy: too much to track, glyphs and pet apart from the device. The
second pass ([REFINE.md](REFINE.md)) rebuilds every Folio screen on one system so it reads as a calm
instrument: an 8 px grid, three type sizes (Read, Label, Fine), a 2 px line and its 4 px double, one
6 px radius, frames only on what you press, one glyph set at 24, 32 and 48 px, Blot II, and a calm
budget that a test checks on every scene. Branch `exp/folio-2`, from `ad8123fe`.

Built and host-tested only: **nothing has run on a panel**.

## 1. Screen by screen

Before is the picture at `ad8123fe` (`git show ad8123fe:docs/agentlink/overhaul/preview/<file>`),
after is the file of the same name in [preview/](preview/). `pair-<scene>.png` shows both side by side.

| Screen | What changed, and why | Before -> after |
| --- | --- | --- |
| Home | One focal point: Blot with his state mark, the lead agent's name and one line, the others as pips, the book, an unframed dock. Tallies, usage bars, cards, fold and countdown went: they said the same thing again. | `home-request` -> `home-request` (`pair-home-request`), `home-quiet` -> `home-quiet` (`pair-home-quiet`); the same for `home-question`, `-working`, `-done`, `-failed`, `-nopc`, `-btoff`, `-lost`, `-nobook`, `-first`, `-plain`, `-keys`; `home-nousage` -> removed; new `home-unpaired`, `home-many` |
| Deck | A list: the lead in a fixed 168 px box, rows of 72 px (state, name, one line), no hero card, spines or ribbon. Twelve agents fit two pages. | `deck-request` -> `deck-request` (`pair-deck-request`), `deck-12` -> `deck-12` (`pair-deck-12`); the same for `deck-12-p2`, `-question`, `-working`, `-job`, `-error`, `-done-tall`, `-blot`, `-lost`, `-empty`, `-never`, `-meta`, `-nousage`; `deck-12-p3` -> removed; new `deck-nopc`, `deck-btoff` |
| Desk mode | The Deck's rows as one line each, the pin underlined; an hour of clock moves no paint. | `deck-desk` -> `deck-desk` |
| Gauges | One figure per window, rows of 56 px; repaints once when the link drops or returns. | `gauges` -> `gauges` (`pair-gauges`), `gauges-unknown` -> `gauges-unknown`; new `gauges-lost` |
| Focus: Request | One head with page dots, no tabs; the content unframed; a bar of Deny, More, Allow (hold 1 s). Always allow, Answer on PC and Read it all moved to a sheet behind More. | `focus-request-command` -> same name (`pair-focus-request-command`), `focus-request-diff` -> same (`pair-focus-request-diff`); the same for `focus-request-plan`, `-loading`, `-norule`, `focus-question`, `focus-options`, `focus-form`, `focus-form-summary`, `focus-notice`, `focus-handed`, `focus-lost`, `focus-refused`, `focus-rule-locked`, `focus-rule-wide`; new `focus-sheet` (`pair-focus-sheet`), `focus-sheet-locked` |
| Focus: Now | A state line (48 px glyph, what it does, age), one content block (last message, question, error or job), a bar of Type, More, Stop. Ribbon, meta line and cards went. | `focus-now-working` -> same (`pair-focus-now-working`); the same for `focus-now-done-ask`, `-error`, `-failed`, `-job`, `-job-ended`, `-meta`, `-onpc`, `-queued`, `-refused`; new `focus-now-sheet` |
| Focus: Details (Trail) | The facts the other pages gave up, four tag lines and the map. | `focus-trail-full` -> same (`pair-focus-trail-full`); the same for `focus-trail-empty`, `-picked`, `-small` |
| Review | One head font, a 32 px path line with the diff counts, the Focus bar in the same boxes on the last page; no big black Allow. | `review-diff-last` -> same (`pair-review-diff-last`); the same for `review-diff-1`, `-plan`, `-text`, `-message-last`, `-cleared`, `-refused`, `-loading`; new `review-hint`, `review-lost` |
| Pulse (over a book) | A 32 px running head with a hairline, as a printed book has, instead of a framed 48 px card in a 52 px band; pips alone when nothing waits. | `pulse-request` -> same (`pair-pulse-request`), `pulse-pips` -> same (`pair-pulse-pips`); the same for `pulse-request-more`, `pulse-done`, `pulse-error`; new `pulse-page`, `pulse-overlay` |
| Legend | One column of glyph and phrase, Fine captions; settings on the last page. | `legend-1` -> same (`pair-legend-1`); the same for `legend-2` to `legend-4`; new `legend-5` |
| Colophon (sleep page) | Three sizes only, Blot asleep in the dial with "day N", the week as seven pips. | `colophon-day` -> same (`pair-colophon-day`); the same for `colophon-busy`, `-alert`, `-failed`, `-first` |
| Kit | Kit II replaces the first Kit; the sheet is no longer a screen. | `kit` -> `kit2` |
| Keyboard, tiles, pairing, update, message | Kit II's head, 2 px lines, 6 px radius, 32 px tile glyphs, no black Send, passkey in 48 px digits. Drawn by the renderer: no host pictures; check by eye (H21 step 6). | none -> none |

## 2. Pet and icon directions

Sheets: `pet-direction-a.png` to `pet-direction-d.png` and `icon-direction-1.png` to
`icon-direction-3.png`, drawn by `lib/AgentUi/tools/explore.py` (needs Pillow), current with the code.

- **Pets.** A Blot II (built), B Leaf (a page with a face), C Tassel (a bookmark ribbon), D Pot (an
  ink pot). Blot II was kept because the owner likes him; what set him apart was his private marks
  and his place, so his mark is now the state glyph every screen uses and on Home he is the status.
- **Icons.** 1 Print (cut corners, page motifs), 2 House line (built: the reader's own Lucide
  drawings, 2 px line, ink only for the five states and the pet), 3 Ink (solid shapes like Blot).
  House line closes the gap with the reader's menus; the one motif kept from Print is the dog-ear.
- **To switch the pet:** in `scripts/gen_agent_glyphs.py` replace `PET_BODY` and `PET_FACE` with the
  chosen pet's shapes (the drawings are in `explore.py`), run `python3 scripts/gen_agent_glyphs.py`,
  rebuild. Layers (body, white face, state mark) and `drawPet` stay, so it is about one stream of R2's size.
- **To switch the icons:** replace the Lucide entries in `LUCIDE_NAMES` of the same script with the
  `printed` or `inked` drawings from `explore.py`, regenerate, rebuild, and re-run the previews.

## 3. Hardware checks

In [NOTES.md](NOTES.md) §6: H13 (nothing moved, R1), H14 (one hand: glyphs and Blot II), H15
(Home), H16 (Deck, Desk mode, Gauges), H17 (a request), H18 (Now and Details), H19 (Review, Legend,
Colophon), H20 (the running head), and **H21, the whole walk in twenty minutes**: start there.
H10 and H12 still describe the answer-safety behaviour (hold to allow, read before answer, the touch
guard, rules shown whole); their pictures of the bar, band and Trail are the first pass's, so judge
the looks by H17 to H21. Switches if something looks wrong: NOTES.md §7.

## 4. Flash (reader only)

Core is unchanged by this pass: keep the 0.31 daemon (core `claude/exp-overhaul`, `d4ca12e`).

```sh
cd <fork checkout>
git fetch origin && git switch exp/folio-2 && git pull --ff-only
pio run -e agentlink-x4pro
pio run -e agentlink-x4pro -t upload        # USB, serial console closed
# or: agentlink ota .pio/build/agentlink-x4pro/firmware.bin
```

Back: `git switch exp/overhaul` (the first pass, `ad8123fe`) and flash the same way.

Size: flash 5 563 142 B of the 6 553 600 B OTA slot (84.9%, 990 458 B free), 28 756 B less than
`ad8123fe`. Static RAM 118 028 B of 327 680 B (36.0%).

## 5. Checks (final run, clean build dir)

`pio run -e agentlink-x4pro` SUCCESS; `pio check` (low, medium, high) no defects; build/al 150 of 150;
build/aui 216 of 216 (CalmTest checks every scene); firmware `test/` suite in a scratch dir, deleted
after: 1573 of 1573; clang-format 21.1.8: clean. Every preview, pair and sheet regenerated: no
byte changed; `Glyphs.h` regenerates identical. Books, the BLE/USB link, OTA's transfer and the drain
log have no code change since `ad8123fe` beyond the bond check (`hasBond`), Blot's wake hook and the
OTA screen's drawing; the keyboard changed in drawing only. The USB end-to-end run against a daemon
was not repeated.

## 6. What is left

- Run H13 to H21 on a panel: draw times, refresh counts, power and touch are host numbers only.
- Pulse's head adds 0.73% to 0.87% ink to a book page against the plan's 0.5% (the hairline alone is
  0.23%). A 1 px rule or no bold name would meet it: the owner's choice.
- Details draws no "+12 earlier" when the map drops calls, and tells sub-agents apart by stem only.
- The older screens have no host pictures, so CalmTest does not see them.
- `BannerKind`, `bannerHash` and `AgentBanner` keep the first pass's names.
- Owner questions, each with a built default: REFINE.md §9.

## 7. Commits

Fork `exp/folio-2`, on `ad8123fe`:
plan `89091a4b` `b89df8fe` `6f8dd511` `024c0d6d`;
R1 `e3c9b9cf` `7e98e45c` `1a8241b1` `012c15d6` `2d95b67d` `117dc8c0`;
R2 `a137f325` `74e1f97f` `0f52b304` `ddf8a202`;
R3 `2ebb8ec7` `ad3302f8` `02ec78bd` `02f2a83f`;
R4 `de299dc7` `dc6b9fa2` `ebfbddb5` `907ff24b` `9acbe27a` `24d850db`;
R5 `29be58e6` `9dfd81b5` `3cacd296`;
R6 `dfc2d193` `9604bc1c` `094b833e` `19abb635`;
R7 `c1e4c9c9` `642b2bf4` `98269b37` `5be20ee5` `1f729556` `5c3454de`;
R8 `6a3eae49` `f8da4251` `8668bdb8` `fe0aa7f0`;
R9 `f2ad85a9` `7a54b544` `50bded46`;
this sheet: the commit that adds MORNING-2.md.
Core: no change.

# AgentUi

How Folio looks, and nothing about the device ([PLAN.md §9.1](../../docs/agentlink/overhaul/PLAN.md)).
Pure C++: no Arduino, no renderer, no heap. Screens draw through `agentui::Canvas`; the reader's
canvas is `GfxCanvas` (`src/activities/agentlink/AgentCanvas.*`), the PC's is `RecordCanvas`
(`test/`).

| Header | What |
| --- | --- |
| `Box.h` | a rectangle and its cuts |
| `Canvas.h` | the three type sizes in two weights (`Read`, `ReadBold`, `Label`, `LabelBold`, `Fine`, `FineBold`; REFINE §3.2) and the canvas interface |
| `Tokens.h` | the grid, the column, the indents, the heights, the line weights, the radius, the glyph and pet sizes, the pitches (REFINE §3.8) and the roles' line heights |
| `Glyphs.h` | generated masks: `python3 scripts/gen_agent_glyphs.py` (needs Pillow). The house line of REFINE §4.4: Lucide drawings from `tools/lucide/` at 24 and 32 px in a 2 px line and at 48 px in a 4 px line, the five states in ink (also at 16 px for the pips), the hold marks, the passkey digits and Blot II's parts (three bodies, six faces) |
| `Text.h` | `fitText` (end, middle, start cuts), `wrapText` (prose, code) |
| `Format.h` | ages, durations, time left and the countdown, counts, the diff's counts, clock times |
| `Kinds.h` | tool name to call kind; the five states (`State`, `sessionState`); kind, state and mode to glyph |
| `Parts.h` | Kit II, the sixteen parts (REFINE §3.6): head and slim head, lost band, rule, row, option row, cell, bar, dock, sheet, gauge, pips, page dots, notice line, dog-ear, tag, pet; and the shared helpers `column`, `glyphMid`, `textLeft`, `textRight`, `textLines`, `drawSmallCross` |
| `Home.h` | Home at a glance (REFINE §6.1) |
| `Deck.h` | the Deck and Desk mode (§6.2, §6.3) |
| `Gauges.h` | Gauges (§6.4) |
| `Focus.h` | Focus: the shell, the Request page and the sheet, the Now page, Details (§6.5 to §6.7) |
| `Review.h` | Review (§6.8) |
| `Pulse.h` | the running head on a book page and its rules (§6.9) |
| `Legend.h` | the Legend (§6.10) |
| `Colophon.h` | Blot's moods, his stages, faces, marks and touches; the day's ledger; the Colophon (the sleep screen; §6.11, `docs/agentlink/overhaul/FUN.md`) |

## One system

Every screen uses only `Parts.h` and `Tokens.h` (REFINE §3), and every scene is listed in
`test/CalmTest.cpp` with its budget of marks and its zones: the calm rules of REFINE §2 are checked
on every scene, with no exemption (`Calm.EverySceneIsChecked`). `test/PartsTest.cpp` checks the
parts' boxes (inside, on the 8 px grid, tap targets of 56 px and apart, the bar's fixed slots, the
sheet's hit test). The `kit2` sheet draws every part in its states; it is a picture of the kit, not a
screen, so CalmTest does not walk it (`scenes::sheets()`).

The older screens (the keyboard and its quick-reply tiles, pairing, the update screen) draw through
`GfxRenderer` in `src/activities/agentlink/`, but take the head from `drawHead` (through
`agentscreens::drawHeader`), and the tokens, the line, the radius and the 24, 32 and 48 px glyphs
from here.

## Adding a screen

1. `include/AgentUi/<Screen>.h` and `src/<Screen>.cpp`: a view struct (fixed-size fields only), a
   layout struct (boxes for every zone and everything tappable), `layout<Screen>(area, view, out)`
   from `Tokens.h` only (layout never measures text), and `draw<Screen>(canvas, layout, view)`.
   Words come in through the view; the activity gets them from `tr()`.
2. Add it to `test/CMakeLists.txt` (the `agentui` library), a scene to `test/Scenes.cpp` (`all()`
   and `draw()`), its scenes to `SCREENS` in `test/CalmTest.cpp`, and a `<Screen>Test.cpp`: boxes
   inside the area, tappable boxes at least `TOUCH_MIN` and apart, every text call inside its zone.
3. The activity in `src/activities/agentlink/` builds the view, lays it out under the
   `RenderLock`, hit-tests against the layout in `loop()`, and in `render()` draws through a
   `GfxCanvas` and ends with `agentscreens::present(renderer, "<screen>", started)`.

## Previews

```sh
cmake -S lib/AgentUi/test -B build/aui -G Ninja && cmake --build build/aui && ctest --test-dir build/aui
build/aui/agentui_preview build/aui/preview
python3 lib/AgentUi/tools/preview.py      # writes docs/agentlink/overhaul/preview/<scene>.png
```

`preview.py` also writes `calm.tsv` there: each scene's text runs, glyphs, frames and ink in percent
(REFINE §2, C10: at most 10).

Two more tools draw pictures that are not scenes:

- `tools/explore.py` draws the exploration sheets (`pet-direction-{a,b,c,d}.png`,
  `icon-direction-{1,2,3}.png`): the pet and icon directions of REFINE §4 and §5, each pet also at
  home in Home's agents zone. `explore.py pairs <scene>...` writes `pair-<scene>.png`: the scene at
  `ad8123fe`, the first pass's last commit, beside today's.
- `tools/svgline.py` strokes the Lucide drawings in `tools/lucide/` at a line width in panel pixels;
  the glyph generator uses it for every line glyph.

The PNGs use the repo's TTFs at the firmware's pixel sizes; text metrics for the tests come from
`test/HostMetrics.inc` (`python3 lib/AgentUi/tools/gen_host_metrics.py`). A line may break a word
differently on the panel; the boxes are the same.

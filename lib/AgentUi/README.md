# AgentUi

How Folio looks, and nothing about the device ([PLAN.md §9.1](../../docs/agentlink/overhaul/PLAN.md)).
Pure C++: no Arduino, no renderer, no heap. Screens draw through `agentui::Canvas`; the reader's
canvas is `GfxCanvas` (`src/activities/agentlink/AgentCanvas.*`), the PC's is `RecordCanvas`
(`test/`).

| Header | What |
| --- | --- |
| `Box.h` | a rectangle and its cuts |
| `Canvas.h` | the eight type roles (with the second pass's names `Read`, `ReadBold`, `Fine`, `FineBold`) and the canvas interface |
| `Tokens.h` | geometry (PLAN §6.1) and the roles' line heights; the second pass's tokens in `agentui::v2` (REFINE §3.8) |
| `Glyphs.h` | generated masks: `python3 scripts/gen_agent_glyphs.py` (needs Pillow). The house line of REFINE §4.4: Lucide drawings from `tools/lucide/` in a 2 px line up to 36 px and a 4 px line from 44 px, the five states in ink, and Blot II's parts (three bodies, six faces) |
| `Text.h` | `fitText` (end, middle, start cuts), `wrapText` (prose, code) |
| `Format.h` | ages, durations, time left, counts, clock times |
| `Kinds.h` | tool name to call kind; kind, state, mode and agent to glyph; the five states (`State`, `stateGlyph`) for the rebuilt screens |
| `Kit.h` | rail, battery, card, buttons, bar, chip, pill, page dots, hatch, tabs, pips, ribbon (the first pass) |
| `Parts.h` | Kit II, the second pass's sixteen parts in `agentui::v2` (REFINE §3.6): head and slim head, lost band, rule, row, option row, cell, bar, dock, sheet, gauge, pips, page dots, notice line, dog-ear, tag, pet |
| `Legend.h` | the Legend screen |
| `Colophon.h` | Blot's moods, his stages, faces, marks and touches; the day's ledger; the Colophon (the sleep screen; `docs/agentlink/overhaul/FUN.md`) |

## The second pass

A screen of the second pass ([REFINE.md](../../docs/agentlink/overhaul/REFINE.md)) uses only
`Parts.h` and `agentui::v2`'s tokens, and then joins the table of converted scenes in
`test/CalmTest.cpp` with its budget of marks and its zones: from then on the calm rules of REFINE §2
are checked on its scenes. `test/PartsTest.cpp` checks the parts' boxes (inside, on the 8 px grid,
tap targets of 56 px and apart, the bar's fixed slots, the sheet's hit test). The `kit2` scene draws
every part in its states.

## Adding a screen

1. `include/AgentUi/<Screen>.h` and `src/<Screen>.cpp`: a view struct (fixed-size fields only), a
   layout struct (boxes for every zone and everything tappable), `layout<Screen>(area, view, out)`
   from `Tokens.h` only (layout never measures text), and `draw<Screen>(canvas, layout, view)`.
   Words come in through the view; the activity gets them from `tr()`.
2. Add it to `test/CMakeLists.txt` (the `agentui` library), a scene to `test/Scenes.cpp` (`all()`
   and `draw()`), and a `<Screen>Test.cpp`: boxes inside the area, tappable boxes at least
   `TOUCH_MIN` and apart, every text call inside its zone.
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

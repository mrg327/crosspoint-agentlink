# AgentUi

How Folio looks, and nothing about the device ([PLAN.md §9.1](../../docs/agentlink/overhaul/PLAN.md)).
Pure C++: no Arduino, no renderer, no heap. Screens draw through `agentui::Canvas`; the reader's
canvas is `GfxCanvas` (`src/activities/agentlink/AgentCanvas.*`), the PC's is `RecordCanvas`
(`test/`).

| Header | What |
| --- | --- |
| `Box.h` | a rectangle and its cuts |
| `Canvas.h` | the eight type roles and the canvas interface |
| `Tokens.h` | geometry (PLAN §6.1) and the roles' line heights |
| `Glyphs.h` | generated masks: `python3 scripts/gen_agent_glyphs.py` |
| `Text.h` | `fitText` (end, middle, start cuts), `wrapText` (prose, code) |
| `Format.h` | ages, durations, time left, counts, clock times |
| `Kinds.h` | tool name to call kind; kind, state, mode and agent to glyph |
| `Kit.h` | rail, battery, card, buttons, bar, chip, pill, page dots, hatch, tabs, pips, ribbon |
| `Legend.h` | the Legend screen |
| `Colophon.h` | Blot's moods, the day's ledger, the Colophon (the sleep screen; `docs/agentlink/overhaul/FUN.md`) |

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

The PNGs use the repo's TTFs at the firmware's pixel sizes; text metrics for the tests come from
`test/HostMetrics.inc` (`python3 lib/AgentUi/tools/gen_host_metrics.py`). A line may break a word
differently on the panel; the boxes are the same.

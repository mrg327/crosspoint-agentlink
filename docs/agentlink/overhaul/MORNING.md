# Folio: the morning review

The owner's sheet for the overnight build of [PLAN.md](PLAN.md). Every stream fills in its part.
Nothing here has run on a panel: each stream says "builds and passes its host tests", and the
hardware tests below are what to check on the X4 Pro.

## 1. Flash

Branches: `exp/overhaul` in this fork, `claude/exp-overhaul` in core.

```sh
# Reader
git fetch origin && git checkout exp/overhaul
pio run -e agentlink-x4pro -t upload

# Core (once a stream has changed it; S1 did not)
git fetch origin && git checkout claude/exp-overhaul
cd daemon && cargo build && <restart agentlinkd as usual>
```

## 2. What was built

| Stream | State | Commits |
| --- | --- | --- |
| S1 design system | done (builds and passes its host tests) | see PLAN §17 |
| S2 protocol 0.30 | | |
| S3 reader data | | |
| S4 Deck | | |
| S5 Review | | |
| S6 Focus: Request | | |
| S7 Focus: Now, Trail | | |
| S8 Pulse, Desk, wrap-up | | |

**S1.** `lib/AgentUi`: `Box`, `Canvas`, `Tokens`, `Text` (`fitText`, `wrapText`), `Format`,
`Kinds`, `Kit` (rail, battery, card, four buttons with their armed state, bar, chip, pill, page
dots, hatch, and from the stretch list tabs, pips and the ribbon), `Legend`. The glyph set moved to
`lib/AgentUi/include/AgentUi/Glyphs.h` with the 23 new shapes and Folio's sizes; the masks are now
`inline constexpr`, so a mask used in several files is kept once (this alone saved 2.4 KB of
flash). On the reader: `GfxCanvas` (`src/activities/agentlink/AgentCanvas.*`), the shared refresh
cadence `agentscreens::nextRefresh()`, `agentscreens::OPEN_CLEAN` and `agentscreens::present()`,
and the Legend screen (`AgentLegendActivity`), opened from the PC glyph at the right of the Agents
header. On the PC: `RecordCanvas`, `agentui_preview` and `lib/AgentUi/tools/preview.py`, which
painted the pictures in `preview/`. The old screens are unchanged and still use their own counters.

## 3. Not built, and known gaps

- S1: the Legend's last page does not hold the two Pulse settings rows (PLAN 7.4); they belong
  with Pulse (S8), which adds the settings.
- S1: the firmware host suite (`test/CMakeLists.txt`) includes `lib/AgentUi/test`. The S1 review
  configured and ran it once in a scratch directory, deleted after: 1352 of 1352 passed.
- `pio check` with no `-e` checks the `default` env, which does not define
  `CROSSPOINT_AGENTLINK`, so it skips every AgentLink screen. Run it with `-e agentlink-x4pro`
  (PLAN 16) as well; at S1 both find no defects.
- S1: the `agentlink` env (boards without PSRAM) was not built (PLAN 13).

## 4. Sizes

`pio run -e agentlink-x4pro`:

| | Static RAM (B) | Flash (B) |
| --- | --- | --- |
| before S1 (`12589d27`, this machine) | 117 692 | 5 488 258 |
| after S1 | 117 692 (+0) | 5 502 510 (+14 252) |

The plan's baseline (115 692 / 5 486 534 at `4fa968bc`) came from another build machine; the
deltas above are measured on one.

## 5. Look first

The pictures in [`preview/`](preview/), in the order of a first walk (later streams add theirs):

| Picture | What |
| --- | --- |
| [legend-1](preview/legend-1.png), [legend-2](preview/legend-2.png), [legend-3](preview/legend-3.png) | The Legend's three pages |
| [kit](preview/kit.png) | Every Kit component in every state |

Render them again with:

```sh
cmake -S lib/AgentUi/test -B build/aui -G Ninja && cmake --build build/aui
build/aui/agentui_preview build/aui/preview && python3 lib/AgentUi/tools/preview.py
```

## 6. Hardware tests

The serial console takes `CMD:TAP fx fy [ms]` and `CMD:SWIPE ms fx1 fy1 fx2 fy2 …` (fractions of
the screen as shown, portrait), and `CMD:SCREENSHOT` ([../MVP.md](../MVP.md), Test hooks). Watch the
log for `ALINK` lines.

### H1. The Legend (S1)

1. Home > Agents. The Agents screen looks and behaves as before (tiles, header, refreshes).
2. Tap the PC glyph at the right of the Agents header (`CMD:TAP 0.923 0.051`). The Legend opens
   with **one fast refresh**: the log shows `ALINK ui legend draw=<ms> mode=fast`. Note the
   `draw=` time (the plan's budget is 30 ms at 240 MHz).
3. Page 1 holds the six states, the eleven call kinds and the first actions (allow, deny,
   always), with a hairline between the groups and three dots at the foot, the first filled.
4. Press the lower side key (or `CMD:SWIPE 300 0.7 0.5 0.3 0.5`): page 2, one more
   `ALINK ui legend … mode=fast` line. Again: page 3. A further press does nothing (no paint, no
   log line). The upper side key goes back a page.
5. Every glyph can be told from the others and reads at 36 px; each word fits its cell. Compare
   with `preview/legend-*.png`; a word may break a pixel or two differently on the panel.
6. Back (the Back key, the back mark at the top left `CMD:TAP 0.081 0.046`, or a swipe from the
   left edge `CMD:SWIPE 300 0.02 0.5 0.4 0.5`): the Agents screen returns, as before.
7. Refreshes: the Legend shares one counter with every Folio screen: every Nth paint (N = Settings
   > Refresh frequency, default 15) is a half refresh (`mode=half`). Paging through 15 times shows
   one `mode=half` line.
8. Ghosting: after Back, and after a few page turns, nothing of the previous page should remain.
   **If fast opens ghost,** set `constexpr bool OPEN_CLEAN = true;` in
   `src/activities/agentlink/AgentScreens.h` and flash again: each Folio screen's first paint is
   then a half refresh (`mode=half` on open), page turns stay fast.
9. Sleep: with no request waiting, the Legend left alone sleeps after the normal auto-sleep time.
   With a request waiting on the PC (one tile in "needs you" on the Agents screen), open the
   Legend and leave it: the reader stays awake, as on the Agents screen.

## 7. If something looks wrong

- `agentscreens::OPEN_CLEAN` (above): a half refresh on every Folio screen's first paint.
- `CMD:ALINK GLOW 0`, `CMD:ALINK PIPS 0`, `CMD:ALINK DESK 0`: added by later streams (S8).
- Back to the build before Folio: `git checkout 4fa968bc && pio run -e agentlink-x4pro -t upload`.

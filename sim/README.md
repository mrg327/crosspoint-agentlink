# Host simulator

Runs the real AgentLink firmware (the activities in `src/`) on macOS or Linux. Only the hardware
is faked: display, touch, buttons, SD card and the USB link. A scenario file drives the
device, checks what it shows and sends, and compares screenshots with saved goldens. Use it to
check a feature round before the final test on the real device.

## Use

```
scripts/sim build                    # configure and build build/sim/crosspoint-sim
scripts/sim list                     # list scenarios
scripts/sim run                      # run all scenarios in parallel (not _smoke)
scripts/sim run agentkeys/* -j 4     # names or globs; _smoke runs only when named
scripts/sim run foo --update         # write goldens instead of comparing
scripts/sim run --out /tmp/mine      # own output root, for runs from two sessions at once
scripts/sim run --skip-daemon        # leave out the `link daemon` scenarios
scripts/sim test                     # component tests (ctest), including runner_test
scripts/sim test --skip-daemon       # without the daemon_* tests, which run a real agentlinkd
```

Each scenario writes to `build/sim/out/<name>/`: `result.json`, `device.log`, one PNG per `shot`,
and `<shot>.diff.png` for a failed comparison (red = changed pixels). The exit code is 1 when
any scenario fails. Scenario processes share no files, so they are safe to run in parallel.

Run one scenario by hand:

```
build/sim/crosspoint-sim --scenario sim/scenarios/x.scn --out build/sim/out/x --name x \
    [--golden-root sim/golden] [--update] [--echo] [--core-bin <dir>]
```

## Checks and the flash gate

| Command | What it does |
| --- | --- |
| `scripts/check sim` | Build, sim component tests except `daemon_*`, gtests except the slow ones (`SLOW_GTESTS` in `scripts/check`), the scenarios without `link daemon`, and the twin check. Takes 15 s or less when warm (3 to 10 s measured, depending on machine load). On success it writes `build/sim/.green` with HEAD and the tree hash. |
| `scripts/check full` | All of the above, plus the slow gtests, the `daemon_*` component tests, the `link daemon` scenarios and `pio run -e agentlink-x4pro` (skipped with a warning if pio is missing). Needs Rust to build `agentlinkd`. |
| `--no-gtest` | Skips the gtests. Writes no stamp. |

- The PlatformIO upload of `env:agentlink*` runs `scripts/require_sim_green.py`. It refuses to
  flash unless `build/sim/.green` matches the exact tree. The tree hash also covers uncommitted
  edits in `freeink-sdk` (except the files that `patches/freeink-sdk` patches) and
  `platformio.local.ini`.
- The gate does not see an OTA flash (`agentlink ota`). Run `scripts/check sim` before one.
- The sim builds with the `agentlink-x4pro` flags. For `env:agentlink` (X4/X3) a green stamp
  covers the shared logic, not the C3 build flags or heap.
- `SKIP_SIM_GATE=1` overrides the gate. Each skip is logged in `build/sim/gate-skips.log`.
- CI runs `scripts/check sim --no-gtest` in the `sim` job; the `unit-tests` job runs the gtests.

## Window

```
cmake -S sim -B build/sim-sdl -G Ninja -DSIM_SDL=ON && ninja -C build/sim-sdl
build/sim-sdl/crosspoint-sim --window [--scale N] [--speed N] [--ws 127.0.0.1:7878] [--link none]
```

By default the window links to your running daemon over WebSocket (`--ws`, default
`127.0.0.1:7878`). `--link none` gives no link. `--scale N` (1 to 8) enlarges each pixel.
`--speed N` runs device time N times faster than real time. `--ws-smoke SECONDS` waits up to SECONDS
for the link; it exits 0 as soon as the link is up, 1 otherwise (component test `daemon_ws_test` covers the same path
against an isolated daemon).

| Input | Action |
| --- | --- |
| Mouse | Touch |
| Arrow keys | Up, down, left, right |
| `H` / Home | Home button |
| `P` / End | Power button |
| Esc / Backspace | Back |
| Enter | Confirm |
| Space | Pause or resume |
| `.` | While paused: step 100 ms |

The X4 Pro has no left/right, Back or Confirm buttons, so the left and right arrows, Esc,
Backspace and Enter do nothing on it.

Without `--window` the sim never opens a window and needs no display. `--headless` says so
explicitly and cannot be combined with `--window`.

The sim paints instantly, while the panel takes a few hundred ms. So waits between touches in
scenarios are tuned to the sim, and a 1 ms input stream tests event handling at sim loop speed,
not what the device's loop (10 ms or more per pass) can deliver.

## Hand-copied twins

`sim/app/SimApp.cpp` mirrors the boot order and `onAgentLinkLine` of `src/main.cpp`, which the sim
cannot compile. The twin check keeps the copy honest; the rest of `sim/app` is sim-only code
(routes, render scheduler, transport and radio stubs) with no device twin.

| Sim file | Device files |
| --- | --- |
| `sim/app/SimApp.cpp` | `src/main.cpp` |

`sim/app/TWINS.json` stores the hash of each device file as last reviewed. Rule: when a device
file changes, review its twin, then run `sim/tools/check_twins.py --stamp`. `scripts/check sim`
runs `sim/tools/check_twins.py` and fails on any mismatch or missing file. `--twins PATH` uses
another manifest.

## Link modes

The `link` line decides who is on the other end of the USB link. Put it before `boot`.

- `link script` (default, mode A): the scenario plays the daemon. Time is virtual: nothing
  sleeps, so holds and waits cost nothing, and runs are repeatable. Use `recv` to send messages
  and `expect tx` to check what the device sent.
- `link daemon` (mode B): a real `agentlinkd`, built from `lib/AgentLink/CORE_REV`, runs in an
  isolated home and talks over a pseudo-terminal. Time is wall-clock. Use `daemon start`, `hook`,
  `wait-hook`. `expect tx` also works; `recv` does not (the daemon is the sender).
- `link none`: no transport; the reader shows "no link".

## Scenario language

One command per line. `#` starts a comment (at the start of a word, outside quotes). Words are
split on spaces; use "double quotes" for text with spaces. Errors report `file:line`.
All coordinates are logical pixels, as in the saved PNG.

| Command | Meaning |
| --- | --- |
| `link script\|daemon\|none` | Link mode (see above). |
| `boot` | Start the firmware. |
| `run <ms>` | Run the firmware loop for that time. |
| `tap <x> <y>` | Touch down 60 ms, then up. |
| `hold <x> <y> <ms>` | Touch held for that time. |
| `swipe <x1> <y1> <x2> <y2> [ms=250]` | Moving touch from point to point. |
| `touch down\|move\|up <x> <y>` | Touch primitives; no time passes. |
| `press <button> [ms=120]` | Button down, wait, up. |
| `button down\|up <button>` | Button primitive. Names: `back confirm left right up down power home`. |
| `usb on\|off` | USB power as the board sees it. |
| `recv vector <path>` | Send a protocol vector from `lib/AgentLink/test/vectors.inc`, e.g. `base/attention_ask_questions`. |
| `recv cbor <diag>` | Send an envelope written in CBOR diagnostic notation: ints, text, `h'hex'`, arrays, maps, `true false null`, floats. Bare words are text, so `{key: 1}` works. |
| `recv hex <digits>` | Send raw envelope bytes. |
| `expect screen <Activity>` | Top activity name, e.g. `AgentKeys`. |
| `expect tx <type> [{pattern}]` | The device sent a message of this type (name or number) since the last matching `expect tx`, whose body (key 3) contains the pattern. Maps match as subsets, arrays by position. |
| `expect tx <type> {pattern} id $c` | `$name` in a pattern captures the value there (`{0: $kid}`); a trailing `id $c` captures the envelope id. Later `recv cbor` and patterns use them: `recv cbor {0: 9, 1: 30, 2: $c, 3: {0: true}}`. Use them for ids the device picks (keyboard `kid`, cmd ids) instead of hard-coding. |
| `expect no-tx <type> [{pattern}]` | No such message since the last `expect tx`. |
| `expect model <path> <op> <value>` | Check the device's model (table below). Ops: `== != < <= > >=`; text also `contains`. |
| `expect link up\|searching` | Link state. |
| `expect log "text"` | The device log contains the text. |
| `shot <name>` | Save `<out>/<name>.png` and compare with `sim/golden/<scenario>/<name>.png`. |
| `wait-until <condition> [timeout <ms>]` | Run the loop until a condition holds (`screen`, `link`, `tx`, `model`, `log`). Default timeout 5000 ms. |
| `daemon start` | Mode B: start the real daemon. |
| `hook <id> <event> [tty] @file.json\|{inline json}` | Mode B: run `agentlink-hook copilot <event>` in the background. `@file` is relative to the scenario. `tty` runs it on a pseudo-terminal, as from a Copilot terminal session. |
| `wait-hook <id> [timeout_ms]` | Mode B: run the loop until the hook exits (wall clock; default 10000). |
| `expect hook <id> exit <n> [stdout contains "text"]` | Mode B: check the hook result. |

A failed `expect`, `shot` or timeout is recorded and the scenario goes on. A scenario error
(bad command, bad number, missing vector) stops it.

The X4 Pro wires only the `up`, `down`, `power` and `home` buttons. `back`, `confirm`, `left` and
`right` are accepted but have no effect, and a warning goes to the device log.

### Model paths

Sessions are indexed in display order (the order of the list on screen), from 0.

| Path | Value |
| --- | --- |
| `sessions.count`, `attentions.count`, `attentions.overflow` | numbers |
| `link.state` | text: `up`, `searching`, `none` |
| `sessions.<i>.sid`, `.state`, `.agent`, `.ctx`, `.n` | numbers (`state`: 0 start, 1 work, 2 input, 3 error, 4 done, 5 idle, 6 ended) |
| `sessions.<i>.repo`, `.tool`, `.sum`, `.q`, `.qd`, `.br`, `.mdl`, `.er` | text |
| `attentions.<i>.rid`, `.sid`, `.kind`, `.questions`, `.opts` | numbers (`kind`: 0 approval, 1 question, 2 error, 3 done) |
| `attentions.<i>.title`, `.text` | text |

Message type names: `hello welcome snapshot session_upd gone attention clear cmd result detail
cfg batt ping pong log kb_start kb_stroke kb_cands usage fw_begin fw_chunk fw_ack power graph
kb_replies kb_text`.

## Goldens

Goldens are 1-bit PNGs in `sim/golden/<scenario-name>/<shot>.png`, matched pixel for pixel. You
can open them in any viewer.

1. Write the scenario with its `shot` lines.
2. `scripts/sim run <name> --update` writes or replaces the goldens.
3. Open the PNGs in `build/sim/out/<name>/` and in `sim/golden/` and check them by eye. A golden is
   a claim that the screen looks right; do not commit one you have not looked at.
4. Commit the scenario and its goldens together. Later runs fail on any pixel difference.

## Add a scenario

1. Create `sim/scenarios/<area>/<name>.scn`. The scenario name is its path without `.scn`.
2. Start with `link script`, `boot`, and a `run` long enough for the first screen.
3. Drive it with `recv`, `tap`, `press`; check with `expect` and `shot`.
4. `scripts/sim run <area>/<name> --update`, review the PNGs, run again without `--update`.

Scenario areas include `approval/` (hold-to-approve, deny, standing rule, clear reasons, results)
and `speed/` (the machine-speed suite: inputs no person could produce).

Examples are in `sim/scenarios/_smoke/` (they test the runner and run only when named).

## Layout

- `sim/runner/`: scenario parser, interpreter, CBOR notation, PNG and golden compare, the scripted
  link port, and `main.cpp`. Tests: `sim/runner/test/runner_test.cpp`.
- `sim/app/TWINS.json`, `sim/tools/check_twins.py`: the twin list and its check.
- `sim/app/`: the firmware's globals and boot. The screen stack (`ActivityManager.cpp`), the
  AgentLink core (`AgentLinkCore.cpp`) and the loop steps (`AgentLoop.cpp`, `MainLoopActions.cpp`)
  are the device's own code. The sim supplies only the parts that differ: an inline render
  scheduler and routes to the screens it does not have (`SimActivityRoutes.cpp`), the USB transport
  and no-op radio calls (`SimAgentLinkService.cpp`), and link-time stubs (`SimStubs.cpp`). Settings use the device's `PrefsSettingsStore` over the
  Preferences shim. The inline scheduler renders on the calling thread, so the sim does not test the
  device's render-task handoff or the rule that `requestUpdateAndWait()` must not hold the render lock.
- `scripts/sim`: the command line above.

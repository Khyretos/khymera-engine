# Test harness: repeatable runs, input tapes, screenshot compare

ENG-F69. A game test that plays the game the way a person would and
checks the pictures: record your input once, play it back on every
change, compare the screenshots with ones you approved.

## Quick start

```sh
# 1. Play 10 seconds (600 frames) and record what you press
tools/check_game my_game --frames 600 --record tests/tapes/walk.tape

# 2. Play it back and take screenshots at frames 300 and 590
tools/check_game my_game --frames 600 --replay tests/tapes/walk.tape \
    --shots 300:/tmp/shots/mid.png,590:/tmp/shots/end.png --headless

# 3. Happy with them? They become the references
mkdir -p tests/refs/my_game && cp /tmp/shots/*.png tests/refs/my_game/

# 4. From now on, every run compares
tools/check_game my_game --frames 600 --replay tests/tapes/walk.tape \
    --shots 300:/tmp/shots/mid.png,590:/tmp/shots/end.png \
    --expect tests/refs/my_game --headless
```

The last command prints one line per picture (how many pixels differ,
mean and largest difference, PSNR) and FAILED when one differs too much.
A failing picture also gets `diff/<name>.diff.png` next to it: the
reference dimmed, the pixels that changed in magenta.

## What makes a run repeatable

`--frames N` sets `KHY_FIXED_DT=60`: every frame advances exactly 1/60 s
of game time, however long it took to draw. Physics, animation, scripts
and timers see the same times on a fast GPU, on lavapipe in CI and under
a debugger. The game quits by itself after frame N (and after the last
screenshot has come back from the GPU).

Things that still change a picture between machines: different GPUs
round differently (the default tolerance, 8 of 255 per channel and 0.2%
of the pixels, absorbs that between lavapipe runs; compare references
made on the same kind of device), randomness seeded from the clock (seed
from a constant in tests), and anything threaded that finishes in a
different frame (asset streaming: wait a few frames before the first shot).

## The switches

Developer builds only (shipping builds compile them out, khy/DevTools.h).

| Switch | What it does |
|---|---|
| `KHY_FIXED_DT=60` or `=0.0166` | Fixed frame time: frames a second (above 1) or seconds. No sound card is opened (`KHY_AUDIO=on` opens it): sound is mixed on the game clock, so music bars and the end of a sound land in the same frame everywhere |
| `KHY_WINDOW=1280x720` | Pins the window at that size for the run (benchmarks, videos, screenshots, a phone's shape on a PC). It wins over the size and full screen saved in settings.json, which stay saved for the next run without it, and over a game's `setFullscreen`; the log says once when a saved mode was passed over. The window can't be resized, so tiling desktops (Hyprland, Sway, i3) float it at that size instead of stretching it. Works in shipping builds too |
| `--size 1280x720` (or `--size=1280x720`) | The command-line way to the same pin as `KHY_WINDOW`; the flag wins when both are given. Tests use it to check labels and layout at other window sizes. Without a pin and without a size saved in settings.json, the window opens at the game's own size scaled to 80% of the screen (between 0.5x and 2x), not always 1280 x 720 |
| `KHY_INPUT_RECORD=run.tape` | Records keyboard, text, mouse and touch input; written when the game quits |
| `KHY_INPUT_PLAYBACK=run.tape` | Pushes a tape's events back in, each in the frame it was recorded in; mouse motion also moves the real pointer there (ImGui reads it), so leave the mouse alone while it plays |
| `KHY_FPS=0`, `1` or `2` | The big frame-rate readout off, on, or with the frame time (over the settings; docs/GAME_SHELL.md) |
| `KHY_SHOTS=120:/tmp/a.png,300:/tmp/b.png` | Screenshots (PNG, what the player sees, UI included; `.ppm`: 16 bits a channel, see "Night videos") at those frames. Give absolute paths: a program in `bin/<kind>/` moves to `bin/runtime/` at start, and a relative name would land there. `KHY_SHOTS=@/abs/list.txt` reads the same list from a file (commas or one per line): a long video's list is more than one variable may hold on Linux (128 KiB, "Argument list too long") |
| `KHY_SHOT_THREADS=2` | How many threads pack the PNG files, at low priority (default: a quarter of the cores, 1 to 4). `0` packs each file on the game's thread before the frame goes on, as before 2026-11-12 |
| `KHY_QUIT_AT_FRAME=360` | Quits after that many frames |
| `KHY_SETTINGS_READONLY=1` | Never writes settings.json (G858). A run with `KHY_QUIT_AT_FRAME` or `KHY_SHOTS` is read-only by itself, so a proof on a software GPU can't leave its lowered settings (shadows off, render scale 0.75) for the next run. `KHY_SETTINGS_SAVE=1` saves anyway |
| `KHY_PROBES_TIMED=1` | Live light probes keep their time budget (2 ms a frame) under the harness instead of a fixed count, and a probe bake (`probes.bake`) goes in play's 4 ms slices instead of a whole bounce in one frame (task 162c): for benchmarks and speed videos, at the cost of the same lighting every run. Without it (task 159) the harness relights a count sized to the grid (the grid once in about 30 frames, 4 to 32 probes) on the same worker as play and waits for it, so the light is the same every run and the frame costs about what play costs |
| `KHY_OPTION_<NAME>=text` | What the game's scripts read with `khy.option("name")` (nil when unset): a run's own switches, e.g. which level to start in |

`check_game --frames/--record/--replay/--shots/--expect` sets them for you.

### Night videos: keep all ten bits (task 133e)

On a 10-bit swapchain (the default where the screen offers one, khy/ColorFormats.h)
the screen shows smooth dark gradients, but a PNG keeps 8 bits a channel, so a
night video showed steps (rings round the lamps' pools) the screen did not.
Name the files `.ppm` instead (`KHY_SHOTS=1:/tmp/v/f00001.ppm,...`): they are
written 16 bits a channel (binary PPM) with all ten bits, and ffmpeg makes a
10-bit video of them:

```bash
ffmpeg -framerate 60 -i /tmp/v/f%05d.ppm -c:v libx265 -pix_fmt yuv420p10le -crf 18 night.mp4
```

On an 8-bit swapchain a `.ppm` is 8 bits a channel. A PPM is bigger than a PNG
(22 MB a 1440p frame), so keep the clip short or the folder on a big disk.

## Frame rate in a recording

A run with `KHY_SHOTS` also runs **without vsync and without the frame cap** (the log says so): the readout would otherwise count the wait for the display and read far under the benchmark's number (task 15k).

A video is a screenshot every frame or every second frame (`KHY_SHOTS` with
a long list, `KHY_FIXED_DT=60`, then ffmpeg). Saving a picture costs time
that the game does not cost: the copy out of GPU memory, and packing the
PNG. The frame-rate readout (`KHY_FPS=1` or `2`, khy/FpsCounter.h) used to
count that time, so a scene the benchmark measured at 163 frames a second
showed 36 to 53 in its own video. Now:

- The PNG files are packed on writer threads (`KHY_SHOT_THREADS`), so the
  game's thread only copies the picture and hands it over. When the writers
  fall behind (4 pictures waiting for each), the hand-over waits for them.
- The copy, the hand-over and any such wait are timed and left out of the
  frame they fell in. The big number, the milliseconds and "low" are the
  game's own; a line under them says what the rate was with the saving,
  for example `47 with frame saving`. Without `KHY_SHOTS` nothing is timed
  and the line is not there.
- When the run ends the log has one line to hold against a benchmark:
  `recording: 1800 frame(s) after the first 120, 960 picture(s), 4 writer
  thread(s): 6.13 ms a frame without frame saving (163 fps, what the
  readout shows), 9.80 ms with it (102 fps)`.

What is not taken out, because it can't be timed from the game's thread:
the GPU's own copy of the picture (a fraction of a millisecond at 1280x720),
and the cores the writer threads use. On a machine with few cores, or in a
scene that uses every core, the number can read a little under the
benchmark's; `KHY_SHOT_THREADS=1` leaves the game more cores, at a slower
recording. The benchmark (`--benchmark`) stays the measurement; the readout
in a video is there so a before/after can be seen.

## Tapes

A tape is a text file, one event per line, so a short one is easy to
write by hand or to edit:

```
khy-input-tape 1
# frame kind fields...
30 keydown 26 119 0 0      # W pressed (scancode 26, key 'w', no modifiers, not a repeat)
90 keyup 26 119 0 0
120 mousedown 1 1 640 360  # left button, single click, at (640, 360)
121 mouseup 1 1 640 360
150 text hello
```

Kinds: `keydown`/`keyup` (scancode key mod repeat), `text` (spaces as
`\s`), `motion` (x y xrel yrel buttons), `mousedown`/`mouseup` (button
clicks x y), `wheel` (x y mouse_x mouse_y), `fingerdown`/`fingerup`/
`fingermove` (id x y dx dy pressure), `focuslost` (the window lost focus:
held keys are let go). Lines may come in any order; they play sorted by
frame. While a tape plays, real input to the window is ignored.

A `motion`, `mousedown` or `mouseup` line that ends in `touch` is SDL's
mouse copy of a finger, as a phone sends it (the engine reads it as
`fromTouch`): `120 mousedown 1 1 200 600 touch`. Menus and the UI treat it as
a finger (a drag scrolls a menu, a slider moves only from its knob), so a
phone-size window plus these lines checks touch menus in the cloud.

Gamepads are read by polling, not from events, so a tape doesn't hold
them: script a virtual pad with `KHY_VIRTUAL_PAD_SCRIPT` (docs/INPUT.md).

## Input smoke test: does the player still reach the game?

`tools/ci/check_input_smoke.py` runs `khy_input_smoke` (tools/input_smoke/main.cpp) on a virtual
display and plays the way a person does, through real window events: `Window::warpMouse`,
`injectMouseButton`, `injectKey`, `injectText` and a virtual gamepad (`VirtualPad`). Every event takes the whole
way: SDL, the engine's `InputEvent`, every module's `onInput`. It looks for the buttons on screen (the UI's
own elements, so a layout change does not break it) and says which part heard it:

| Stage | What is played | What counts as heard |
|---|---|---|
| main menu button | click Play on the title | the game's `onPlay` runs |
| HUD button | click a button of a game's own page | its `click` handler runs |
| text field | click a text field, type `khy` | the field holds `khy` |
| tool panel | click a button in a Dear ImGui window (what the editor's panels are) | the button answers and the tools hold the mouse |
| pause menu | Esc, then click Resume, then the pad's Start | the shell's page is Pause, None, Pause |
| settings slider | Settings, the Game tab, click the bar of a game slider | the slider's `onChange` runs and the value moved |

One line a stage, `input_smoke: PASS <stage>` or `input_smoke: FAIL <stage>: <why>`, then
`input_smoke: RESULT n of 10 passed`. Exit code 0 only when all 10 passed. Read the **first** FAIL:
the stages go on in order (a menu that does not open fails the ones that need it too).
`--shots 200:/tmp/a.png` saves what the engine drew at that frame, to look at a failed stage.

When it runs: in CI after the build (`Input reaches the menus, the HUD and the tool panels`), and in
`./khy check input-smoke`, which the PC's batch checks run. A new kind of input (a new menu, a new
control) gets a stage in `buildStages()` in tools/input_smoke/main.cpp and the count in
`STAGES` in the script.

Why it exists: after the SDL work the UI module still listened to a hook the application had stopped
calling, so every game menu, HUD and text field heard nothing, and no test said so. This one does:
on that build 9 of the 10 stages fail.

## Comparing pictures yourself

```sh
khy_imgdiff tests/refs/my_game /tmp/shots            # folder against folder
khy_imgdiff --tolerance 4 --max-diff 0.001 ref.png new.png --diff /tmp/diffs
```

Exit code 0 when every picture matches. In C++ the same check is
`khy::harness::compareImages` / `imagesMatch` (engine/src/backends/sdl/TestHarness.h).

## A virtual display without DRI3 (Xvfb)

On an X server that lacks the DRI3 extension (Xvfb and other virtual displays) a hardware Vulkan driver such as Mesa's RADV can crash
inside the first present. The Vulkan backend asks the X server for DRI3 before it picks a GPU (`VulkanDevice::pickPhysicalDevice`). Without
it, hardware GPUs are skipped with a warning and a software one (lavapipe: `VK_ICD_FILENAMES=.../lvp_icd.*.json`) is used. If there is none,
Vulkan stops with a plain message and the engine goes on with the OpenGL tier. `KHY_PRESENT_CHECK=0` skips the check (try the GPU anyway).
`KHY_PRESENT_CHECK=pretend` acts as if DRI3 were missing (tests; with `KHY_PRESENT_CHECK_CPU_IS_HARDWARE=1` the software GPU counts as
hardware too). What was run: lavapipe on Xvfb (works), and the pretend modes (message, then OpenGL, no crash). Not run: a real RADV card.

## The games' Lua tests as a gate stage

`python3 tools/ci/game_lua_tests.py --bin build/bin` runs the KD and CB tests that prove a row by a log line alone
(KD's `tests/run.sh` tests, CB's `KHY_OPTION_PROOF=` modes), headless, a fixed number of 1/60 s frames each, and prints
one `PASS` or `FAIL <why>` line per test; exit 1 when any fails. Optional (about 9 minutes), run by BUILD on the PC
next to khy_tests. `--list` names the tests, `--only a,b` runs some. A new test is one entry in its `TESTS` table: the
run and a rule that reads the log.

---
id: platforms/no-controller-in-the-browser
title: "Browser controllers: start pads on the main thread, map raw ones"
area: platforms
kind: fix
status: queued
date: 2026-11-30
tasks: [rule]
tags: [web, gamepad, controller, 8bitdo, playstation, xbox, input, focus, iframe]
what: "No controller worked in any browser demo, and keys were not read until the game was clicked."
why: "A device coming or going has no InputEvent, so since the InputEvent change no module passed it to the input devices: only pads present at the start were opened, and a browser shows a pad later. The web start also ran on a worker, raw pads had scrambled buttons, and a framed game had no keyboard focus."
how: "The application hands unmapped events to the input devices; no early start on the web; allow pad events without window focus there; give pads whose mapping is not 'standard' a layout by shape and maker (WebPads); focus the demo page's game frame when it loads."
purpose: Any game exported for the web.
settings:
  - name: KHY_INPUT_LOG
    default: "off"
    range: "0 or 1 (in a browser: ?KHY_INPUT_LOG=1)"
    does: Logs every key and every gamepad button or axis the engine sees.
proof: []
---

## What it looked like, and why

| In the browser | Cause |
|---|---|
| A controller plugged in (or first pressed) after the start does nothing, no "connected" line in the log; on every platform | `SDL_EVENT_JOYSTICK_ADDED` has no `khy::InputEvent`, and only events that have one reached the modules, so `InputDevices` never saw it (`Application.cpp` now hands it over). Check with `KHY_VIRTUAL_INPUT_LATE=2:pad` |
| The same in a browser only | `SDL_InitSubSystem(SDL_INIT_JOYSTICK)` on a `std::thread` (a web worker): Emscripten delivers `gamepadconnected` to the thread that asked, which had ended |
| Buttons scrambled (8BitDo D-input, raw PlayStation, DirectInput pads) | The browser's `mapping` is empty, and SDL's one default for browser pads expects the standard order |
| The pad stops when the page around the game is clicked | SDL drops pad events when its window has no keyboard focus |
| Keys do nothing on a demo page until the game is clicked | The focus stayed on the page around the game's frame |

## The test

`tools/website/web-demos/pads.sh <site address>` emulates Xbox, PlayStation
and 8BitDo pads (both modes) in Chromium and Firefox, appearing after the
game has started, and checks the engine's input log; `tests/test_web_pads.cpp`
plays each raw layout on a virtual joystick. The layouts are the ones such
devices commonly report; they have not been tried on every real pad.

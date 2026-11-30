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
why: "The early input start ran SDL's joystick subsystem on a worker; browsers tell only that thread about pads, and it had finished. A pad appears only after a button press, so none was ever seen. Raw pads would also have had scrambled buttons, and a framed game had no keyboard focus."
how: "No early start on the web; allow pad events without window focus there; give pads whose mapping is not 'standard' a layout by shape and maker (WebPads); focus the demo page's game frame when it loads."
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
| A controller does nothing, no "connected" line in the log | `SDL_InitSubSystem(SDL_INIT_JOYSTICK)` on a `std::thread` (a web worker): Emscripten delivers `gamepadconnected` to the thread that asked |
| Buttons scrambled (8BitDo D-input, raw PlayStation, DirectInput pads) | The browser's `mapping` is empty, and SDL's one default for browser pads expects the standard order |
| The pad stops when the page around the game is clicked | SDL drops pad events when its window has no keyboard focus |
| Keys do nothing on a demo page until the game is clicked | The focus stayed on the page around the game's frame |

## The test

`tools/website/web-demos/pads.sh <site address>` emulates Xbox, PlayStation
and 8BitDo pads (both modes) in Chromium and Firefox, appearing after the
game has started, and checks the engine's input log; `tests/test_web_pads.cpp`
plays each raw layout on a virtual joystick. The layouts are the ones such
devices commonly report; they have not been tried on every real pad.

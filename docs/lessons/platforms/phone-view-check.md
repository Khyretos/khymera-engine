---
id: platforms/phone-view-check
title: Look at a demo at phone shape before it goes on the phone
area: platforms
kind: method
status: merged
date: 2026-11-13
tasks: [135]
tags: [phone, android, layout, settings panel]
what: On Kees's upright phone the settings panel covered half the Physics demo.
why: Kees saw a broken demo that was fine on the PC.
how: Run a desktop window in phone shape with touch prompts before building the APK.
source: thread lesson file lessons/phone-view-check.md
---

## The lesson as written by its thread

What happened: the Physics demo was fine on a PC, but on Kees's upright phone the settings panel covered the top half and the camera followed nothing. Nobody had looked at it in a phone-shaped window.

The check that found it, in the cloud, in one command (tested 2026-11-13):

    KKE_PROMPT_STYLE=touch KKE_TARGET=android KKE_WINDOW=540x1200 KKE_MAIN_MENU=0 KKE_SKIP_INTRO=1 \
    KKE_FIXED_DT=60 KKE_SHOTS=200:/abs/path/shot.png KKE_QUIT_AT_FRAME=203 xvfb-run -a ./demos/<demo>

- The log line `touch controls: stick left, ... button X ...` lists the touch buttons the demo got. Any button the demo doesn't use (Jump, Crouch in a viewer) is clutter: pick the buttons with `kke::TouchLayoutOptions::buttons` before commitDefaults.
- Real finger input works in a tape (`fingerdown/fingermove/fingerup id x y dx dy pressure`, x and y 0..1): hold the stick at about (0.23, 0.89), tap buttons, drag the free view. That gives a motion video of what a phone player does, without the phone. Example: project files: task135/walk.tape.
- Panels that are fine on a PC (DemoPanelModule Open) fold on touch; ImGui windows start hidden.

The cloud picture is only for layout. The look check stays on the real phone.

From the thread lesson file lessons/phone-view-check.md.

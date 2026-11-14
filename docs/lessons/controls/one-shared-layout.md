---
id: controls/one-shared-layout
title: Every demo uses the same third-person controls, shown on screen
area: controls
kind: direction
status: merged
date: 2026-11-13
tasks: [131]
tags: [controls, gamepad, keyboard, prompts, sprint, shoot, input]
what: "All demos and games share one layout: left stick walks, click left stick or hold Shift sprints, right stick or mouse moves the camera, L2/right mouse aims, R2/left click shoots or acts (one press = one shot), d-pad or number keys change items. An on-screen prompt bar shows the buttons and lights up when pressed."
why: Kees could not find how to set off the grenade, the C4 or the jackhammer; controls must be intuitive and visible.
how: kke/DemoControls.h + DemoControlsModule (added after InputModule); a controls report per demo fails on clashes or unbound basics.
purpose: Start every game from the shared layout; add actions to its slots instead of inventing keys.
kees: the controls aren't intuitive ... just walking with a joystick, camera manipulation with the other joystick, sprinting by holding the thumbstick, and with shift ... you should be able to click to shoot, not let it shoot automatically
source: Kees 2026-11-13 12:35
settings:
  - name: KKE_CONTROLS_REPORT
    does: writes the demo's controls report (used by tools/ci/check_demo_controls.sh)
  - name: bar key H
    does: shows or hides the prompt bar (off with touch prompts)
proof: [showcase/editor/task131b/, showcase/editor/task131c/]
related: [controls/press-and-hold-clash, controls/touch-buttons-from-prompts]
---

## Slots

fire R2/LMB, aim L2/RMB, use X/F, interact Y/E (a tap, so a hold can reset), jump A/Space,
items d-pad left/right + Q/Z/1-9, scenes LB/RB + Tab/`, reset = hold Y/R, camera closer d-pad up/down,
bar H. Vehicle demos (flying, sea) use `Layout::Own`, still audited.

## Never

- "previous" on Shift+key (Shift is sprint).
- A press and a hold on one button ([press-and-hold clash](press-and-hold-clash.md)).

Kees OK'd the controls on 2026-11-13 17:07. An independent review before hand-off found 25 real bugs.

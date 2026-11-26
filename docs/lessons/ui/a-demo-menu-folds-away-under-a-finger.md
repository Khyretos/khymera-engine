---
id: ui/a-demo-menu-folds-away-under-a-finger
title: "A demo menu folds away with the button that opened it; a phone gets small buttons too"
area: ui
kind: fix
status: queued
date: 2026-11-26
tasks: [rule]
tags: [touch, phone, demo-panel, menu]
what: "Kees (b42 on his phone): the demo menu could not be closed (the pause menu's Demo settings put it in the keyboard state, and only ui.back left that), its rows were too small to hit, and upright it covered almost the whole screen."
why: "Kees 2026-11-26: 'make it natural for people to be able to hide it or minimize it', with the same button that opens it; next or previous weapon, next or previous demo and the camera view as their own small buttons."
how: "DemoPanelModule: a Hide/Show button beside the title (mouse or finger); under a finger the panel is never Active, panel.toggle folds and unfolds it; on a phone rows, steps and the title are 44dp and more and the panel takes at most 42% of the height. DemoControlsModule gives TouchLayoutOptions::small: item before and after, scene before and after, camera.toggle and panel.toggle (Menu) in a row along the top, left of pause; those leave the big buttons for the thumb's actions."
purpose: "Every demo on a phone or a touch screen, and the panel with a mouse."
proof: [tests/test_touch_controls.cpp, engine/src/modules/DemoPanelModule.cpp, engine/ui/demo_panel.rml]
source: "Kees's phone test of b42, 2026-11-26"
related: []
---

## How to check it

On the phone: the Menu button opens the panel and closes it again; Hide folds it; the top row changes the
item, the scene and the view. On the PC: F1 for the mouse, Hide on the panel. [theory] until the new APK.

## Lesson

Whatever opens a menu closes it again, with the same finger.

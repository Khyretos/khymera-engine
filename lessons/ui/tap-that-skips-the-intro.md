---
id: ui/tap-that-skips-the-intro
title: The tap that skips the intro does not reach the game
area: ui
kind: fix
status: queued
date: 2026-11-21
tasks: [218, 218i]
tags: [intro, touch, phone, menu, tap, load screen]
what: "On the phone, tapping to skip the intro of a demo left its menu useless."
why: "The press that skipped the intro was eaten by the intro, but its motion and release arrived later at the menu as the end of a press it never saw begin (finger, the mouse copy SDL makes of a finger, a key)."
how: "Application remembers the fingers, mouse button and keys pressed during the intro or the load screen and drops their motion and release events in the event loop (noteIntroEvent / introLeftover)."
purpose: "Skipping an intro never affects the game itself."
kees: "tapped on the screen to skip the intro and then suddenly the menu is rendered useless ... you can skip, but it should not affect the game itself"
source: Kees voice note 32, 2026-11-21 (task 218-7)
settings: []
proof: []
related: []
---

## How to check it

Phone: start a demo, tap during the intro: the demo opens and its menu works. Not seen on a phone
from the cloud; if the menu is still stuck, the cause is something else and a log from the phone is needed.

## Lesson

Whatever consumes a press owns its whole life, down to the release.

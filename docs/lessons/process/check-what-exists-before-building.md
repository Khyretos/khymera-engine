---
id: process/check-what-exists-before-building
title: Check what the engine already does before writing code
area: process
kind: method
status: merged
date: 2026-11-01
tasks: [earlier]
tags: [reuse, tennis, touch, phone]
what: Getting tennis playable on the phone mostly needed what already existed.
why: Rebuilding existing features wastes days.
how: Search the engine and docs first; build only the gap.
source: thread lesson file lessons/check-what-exists-before-building.md
---

## The lesson as written by its thread

Task: "get tennis playable on the phone with touch controls".

What happened: before writing any touch code, reading docs/TOUCH.md and
TennisModule::defineControls showed the engine already builds on-screen
controls from a game's bindings (kke::TouchControls::autoLayout):
- an action bound to a pad's left stick -> a move stick,
- actions on the pad's face buttons -> round buttons (South first, biggest),
- Start/menu actions -> never buttons; a pause button is always added.
Tennis binds topspin/flat/slice/lob to South/West/East/North, so it got
four shot buttons and a move stick for free. The phone build plus a match
was all that was needed; Kees played it and OK'd the controls.

Lesson: when a feature is "make X work on platform Y", first grep the
docs and the game's input setup. Bind actions to controller buttons and
the touch layout follows; steer it with kke::TouchLayoutOptions only if
the guess is wrong.

Tested: Poco F5 Pro, tennis APK, 2026-11-01.

From the thread lesson file lessons/check-what-exists-before-building.md.

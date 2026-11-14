---
id: controls/touch-buttons-from-prompts
title: Touch buttons come from the prompts and say what they do
area: controls
kind: fix
status: merged
date: 2026-11-14
tasks: [131b, 131c, 135]
tags: [touch, phone, buttons, prompts, labels, android]
what: On the phone every demo showed every button a game could use, and the labels were generic ("Next scene" on a shadows button).
why: A phone screen has no room for buttons that do nothing; a wrong label is a broken control.
how: Derive the on-screen buttons from what the screen already tells the player (the prompts), let the prompts decide their words too, and change words in place so a finger on the stick is never let go.
purpose: A game's touch layout is generated from its prompts, never hand-placed.
source: Kees's phone check; 131b and 131c job sheets
proof: [showcase/editor/task131b/, showcase/editor/task131c/]
related: [controls/one-shared-layout, platforms/phone-view-check]
---

## Lessons (tested)

- 131b: a guessed layout shows every action the game could take; make the controls report fail on a button
  nothing reads. Also `app.getModule<T>()` is null until the app starts its modules: use the reference
  `addModule<T>()` returns in main.
- 131c: rebuilding the layout to change a label lets go of a finger on the stick every time.

Waiting: Kees's phone tap test.

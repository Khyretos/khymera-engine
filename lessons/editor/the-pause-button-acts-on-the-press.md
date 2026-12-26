---
id: editor/the-pause-button-acts-on-the-press
title: "The status bar's Running/Paused button acts on the press, and every pause change is logged"
area: editor
kind: fix
status: queued
date: 2026-12-20
tasks: [G927]
tags: [editor, status-bar, pause, logging]
what: "After a KD start in the editor, Pause took 2-4 presses before the status bar said Paused. It was seen on every KD start."
why: "Phone-thread checks on f6cf67b52, 20 Dec (SEEN)."
how: "Not proven by a run here. Nothing in the engine unpauses on a timer, so the likely cause is that the press and release land apart. The bar's left items (the error and warning badges) grow while KD starts and its first frames are slow, so a release can land off the button and ImGui does not count the click. The Running/Paused button now acts on the press (flatButton onPress, ImGui's item activation). Each run.toggle logs the new state, and frameStart logs any pause change the editor's Pause or Play did not ask for, with its frame."
purpose: "One press pauses. If one still doesn't, the log says whether the press never came or something undid it."
proof: [engine/src/modules/EditorShellUi.cpp, engine/src/modules/EditorModule.cpp, engine/include/khy/modules/EditorModule.h]
source: "EDITOR, proof-run finding 20 Dec"
---

## How to check it

Start KD in the editor and press Play, then the status bar's Running button once at once. The status bar says Paused, and the log says "run.toggle: the game is paused now". Do it on 3 starts. If a press still does not take, the log line "the game is running now, not by the editor's Pause or Play (frame N)" names when something else changed it. Not run here.

## The lesson

A button whose neighbours change size while the program is busy loses clicks made on release: a toggle that must always answer should act on the press.

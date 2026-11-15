---
id: editor/play-means-the-editor-steps-aside
title: Play means the editor steps aside
area: editor
kind: fix
status: merged
date: 2026-11-14
tasks: [158]
tags: [editor, play, run, f5, f2, usability]
what: "Kees opened a game in the editor, saw 'running' and could not tell how to play it on its own or how to get the editor out of the way."
why: A game maker has to feel the game as a player does (whole window, mouse, keys) many times an hour; if that takes guessing, they stop checking how it plays.
how: "A green Play button first in the run controls and Run > Play the Game (F5) unpause the game and close the editor; a hint at the top says 'Playing. F2: back to the editor' for 5 seconds."
purpose: Every game and demo can be played from the editor with one click and brought back with one key.
settings:
  - name: Play (F5)
    default: "off"
    range: button, Run menu, F5
    does: unpauses the game and hides the editor; the game gets the whole window, mouse and keys
  - name: hint time
    default: 5 s
    range: "seconds (EditorModule::playGame)"
    does: "how long the 'Playing. F2: back to the editor' hint shows, fading over its last second"
proof: [showcase/editor/task158-3/]
---

## What happened

The editor showed "running" beside pause and step, but the game played inside
the scene view with the editor around it. There was no button that said Play,
and nothing said F2 closes the editor.

## The fix

`EditorModule::playGame()` (engine/src/modules/EditorShellUi.cpp): unpause, close
the editor, start the hint. The green **Play** button sits first in the scene
view's strip, the Run menu starts with **Play the Game** (F5, command `run.play`).
`playHint()` draws on ImGui's foreground list even while the editor is closed
(EditorModule::renderUi calls it before its "not open" return).

## How to check it

Open any demo with F2, press Play (or F5): the editor goes, the hint shows at the
top for 5 seconds, the game takes the mouse. F2 brings the editor back.

## Lesson

A mode the user can't name is a mode they can't leave. Give the main action a
plain word on a button (Play) and say, on screen, the one key that brings them back.

## Soucouyant result (2026-11-15)

Merged with 158-3 on soucouyant (PC batch 15, HEAD 679a709d, 2986 pass, 0 fail).

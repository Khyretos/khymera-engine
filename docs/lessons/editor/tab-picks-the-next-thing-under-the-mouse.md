---
id: editor/tab-picks-the-next-thing-under-the-mouse
title: "Tab picks the next thing under the mouse in the Scene view"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G933]
tags: [editor, picking, keyboard, usability]
what: "Furniture inside a house or behind a wall could only be reached by clicking the same spot again, which nobody guesses; the tester asked for Tab to cycle stacked things."
why: "LIST tier-1 row G933; tester usability log 19 Dec row 48."
how: "With the mouse over the Scene view and no text field active, Tab runs the pick under the mouse and takes the thing after the current pick in m_underMouse (nearest first), with a status line naming it and its place in the stack."
purpose: "Anything stacked under the mouse can be picked from the keyboard, with no hunting for an empty spot."
proof: [engine/src/modules/EditorViewport.cpp]
source: "EDITOR, LIST tier-1 rows 19 Dec"
---

## How to check it

proof-recipe.md "Tab through what is under the mouse (G933)".

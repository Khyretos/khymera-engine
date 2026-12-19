---
id: editor/h-isolates-the-picked-things-in-the-view
title: "H isolates the picked things in the Scene view, for the picture only"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G923]
tags: [editor, isolate, breakables, usability]
what: "A house's furniture could not be seen or worked on: right-click on a house had no Isolate, and hiding things to get at it was saved with the level."
why: "LIST tier-1 row G923; tester usability log 19 Dec rows 29 and 30."
how: "setIsolated fades every other model to sight opacity 0 (instanceVisible untouched, so Save and the tree eye are unchanged), ScriptModule::setIsolated skips other script bodies in the draw list and ScriptBreakables::setOnly leaves other breakables' pieces out; pickAt only sees what is kept. H, the right-click menu, and Play turn it off."
purpose: "One thing inside a crowded level can be looked at and edited alone, without changing the level."
proof: [engine/src/modules/EditorViewport.cpp, engine/src/ScriptBreakables.cpp, engine/src/modules/ScriptModule.cpp]
source: "EDITOR, LIST tier-1 rows 19 Dec"
---

## How to check it

proof-recipe.md "Isolate (G923)".

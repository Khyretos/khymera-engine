---
id: editor/hide-is-only-the-picture-and-a-cut-away-shows-inside
title: "Hide is only the picture (no physics wakes); a cut-away shows a house's rooms"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G899]
tags: [editor, breakables, hide, physics, cutaway, houses]
what: "Hiding a breakable took its bodies out of the physics: setInWorld woke everything round them (13 -> 324 awake) and what stood on it fell, so a house's furniture spilled out. Hidden is now only not drawn; Delete alone takes bodies out. New: a scene view cut-away (breakable pieces over a height not drawn, clicks go through) and right-click Hide, Lock, See inside."
why: "Tester rows 19 Dec (hide woke physics; a house's right-click had no Hide); Kees 19 Dec 16:24 NL: the items inside the house are hard to reach and explode out."
how: "ScriptBreakables::setEdits keeps physicsOut (deleted) apart from takenOut (not drawn); setCutAbove marks a piece kNoList in refreshMeshes when its middle is over the cut. EditorViewport: Cut away toggle + height, pick ray for pieces starts at the cut plane, scene menu Hide/Lock/See inside."
purpose: "Looking at something never changes the game: hiding or cutting away only changes the editor's picture."
proof: [engine/src/ScriptBreakables.cpp, engine/src/modules/EditorViewport.cpp, tests/test_breakable_buckets.cpp, docs/EDITOR.md]
source: "EDITOR, tester rows 19 Dec + user message 19 Dec 16:24 NL"
---

## How to check it

See docs/EDITOR.md "See inside a house: cut away, hide, lock, plans", and proof-recipe.md "See inside".

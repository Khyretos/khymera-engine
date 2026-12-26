---
id: editor/overlapping-props-ease-apart-the-shallow-way
title: "Overlapping props ease apart the shallow way, in one undo step"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G924]
tags: [editor, physics, placement]
what: "Find overlapping things only named props placed into each other; each had to be dragged apart by hand, or it burst out on Play. Kees asked for a gentle settle of overlapping props."
why: "Kees 19 Dec 16:24 NL: he builds the KD level himself and wants overlapping props settled gently."
how: "pushApart finds the separating axis two boxes go into each other least and pushes along it by that depth plus 5 mm; easeApart runs rounds of those, fixed boxes holding still, two moving ones taking half each, a breakable's pieces as one. Right-click > Ease overlapping things apart (scene.easeApart) moves each row through its gizmo target, one undo step. A copy the editor placed with a rigid body is kinematic while editing, so the settle check missed it: ScriptModule::prefabCopyOfBody says it falls, and it moves as its model row (what Save keeps)."
purpose: "A level with props sunk into floors or each other is made calm in one click, and Play no longer throws them about."
proof: [engine/src/EditorEdits.cpp, engine/src/modules/EditorViewport.cpp, tests/test_editor_edits.cpp]
source: "EDITOR, Kees 19 Dec"
---

## How to check it

proof-recipe.md "Ease apart" (item 9 on 5f6dd2289).

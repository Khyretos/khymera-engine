---
id: editor/colliders-and-invisible-walls-show-name-and-resize
title: "Colliders and invisible walls show, say what they are and take size handles"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G930]
tags: [editor, physics, colliders, invisible-walls, usability]
what: "On the KD level the invisible walls could not be seen, \"Invisible wall 1\" was really a 120 m floor slab, its Centre and Half size were greyed, and a picked body showed nothing when Outlines had been switched off earlier."
why: "LIST tier-1 row G930; tester usability log 19 Dec rows 38 and 45."
how: "Toolbar toggle Show colliders + invisible walls (prefs showColliders) draws every box near the camera, invisible ones magenta and clickable. colliderName names them Floor, Ceiling, Wall north/south/east/west or Block. ScriptModule::sizeBody resizes a script's static box, kept as sizedBodies; the Scale handles and the Inspector's Half size use it."
purpose: "Where the level stops you can be seen, picked, named and fixed in the editor, with no script edit."
proof: [engine/src/EditorEdits.cpp, engine/src/modules/EditorViewport.cpp, engine/src/modules/EditorInspector.cpp, engine/src/modules/ScriptModule.cpp, tests/test_editor_edits.cpp]
source: "EDITOR, LIST tier-1 rows 19 Dec"
---

## How to check it

proof-recipe.md "Colliders and invisible walls (G930)". Tests EditorEdits.AnInvisibleColliderIsNamedForWhatItIs and EditorEdits.ABoxMadeBiggerInTheEditorReadsBack.

---
id: editor/a-scripts-level-moves-into-the-scene-by-place
title: "Move into Scene: a script's level becomes editor copies, found again by place"
area: editor
kind: technique
status: queued
date: 2026-12-19
tasks: [G899]
tags: [editor, scene, level, bake, kreative-destruction]
what: "A level a script builds every run (KD town 1 roads, pavements, trees, tiles) could only be hidden in the editor. Move into Scene places an editor copy of each static model and box in the scene and keeps the script's own unseen with no collider, so the script still works. The originals are found each run by script, model file and spawn place in cm, not spawn number."
why: "Kees 19 Dec: everything in a level must be editable in the editor, level content in level files; he could not rebuild the KD street with more Synty."
how: "ScriptModule keeps where models.spawn put each model (m_spawnedAt) and editor_placed.json bakedModels keys \"town1.lua SM_Env_Road_01.fbx@x,y,z\" (cm); a spawn with such a key is hidden and skipped by asset colliders, the tree and models.visible. Static boxes go through removedBodies and become scene_box prefab copies (white 1 m cube, collider, scale = size, tint = colour, hidden = invisible wall). What the script moves, shows, animates, holds or nests (m_drivenModels), tilted boxes, glass and other shapes stay. Scenes now keep each copy's texture; .kkb format 2 keeps tint, hidden, name, group and script."
proof: [engine/src/modules/EditorScenesUi.cpp, engine/src/modules/ScriptEditorScenes.cpp, tests/test_editor_edits.cpp, tests/test_ids.cpp, tests/test_scene_bake.cpp]
source: "EDITOR plan 19 Dec (editor level plan, part a2)"
---

## How to check it

KD in the editor: File > Move Script Content into Scene > town1.lua, then Save Scene As "town1". The status bar says how
many models and boxes moved and what stayed with the script. Restart: the street looks the same, but every road tile,
pavement and tree is the scene's own (Delete removes it for good, the gizmo moves it, Save keeps it). Ctrl+Z before
saving brings the script's own back.

## Traps

- A key by spawn number ("town1.lua#412") moves when the script spawns one thing more earlier on; a key by place does not.
- Hiding the original is not enough: its asset colliders (interactions.json body shapes) and models.visible(true) from
  the script would bring it back on top of the copy.
- A thing the script keeps changing (a dormant house it swaps, a lamp it switches) must stay with the script: a copy
  would not follow it.

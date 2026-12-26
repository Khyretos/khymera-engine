---
id: editor/move-into-scene-takes-lights-colours-and-friction
title: "Move into Scene left lights, models.color colours and box friction behind"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G899]
tags: [editor, scene, lights, prefab, physics, kreative-destruction]
what: "G899's first cut moved a script's models and static boxes, but a level's lamps stayed in the script, a model's models.color colours fell back to the material's, and every box copy got the default friction (an icy ramp became grippy). Paint was also dropped when a scene was opened again."
why: "Coordinator 19 Dec: the whole level must be editable; the G899 limits are mine to close."
how: "Script lights are baked away by script and place (bakedLights; slot kept, forced off) and copied as scene_light_* prefabs (a light part, now with inverseSquare). giveSurfaceTo copies live material colours into materialColours; scenes keep colors and paint (.kkb format 3 look_json). Boxes read RigidWorld::surface and use scene_box_f<friction>_b<bounce> prefabs (a static body, so the prefab keeps them)."
purpose: "A copy made for the scene is the thing as the game showed it: look, light and feel all go with it, or the editor says what stayed behind."
proof: [engine/src/modules/EditorScenesUi.cpp, engine/src/modules/ScriptEditorScenes.cpp, engine/src/SceneFile.cpp, tests/test_scene_bake.cpp, tests/test_editor_edits.cpp, tests/test_prefab.cpp, tests/test_ids.cpp]
source: "EDITOR G899 follow-up, 19 Dec"
---

## How to check it

KD in the editor: File > Move Script Content into Scene > town1.lua. The status bar names the lights moved. Save,
reopen the scene: lamps shine from the scene's light copies with the same pools (inverse square), coloured
models keep their colours, and the scene_box_f* prefabs in Assets > Prefabs hold the boxes' friction.

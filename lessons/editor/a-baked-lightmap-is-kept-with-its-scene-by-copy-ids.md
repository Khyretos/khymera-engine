---
id: editor/a-baked-lightmap-is-kept-with-its-scene-by-copy-ids
title: "A baked lightmap is kept with its scene by its copies' ids, and loads with no script"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [87]
tags: [editor, lightmaps, scenes]
what: "The editor's Bake lightmap (87 step 3) drew the copies with the picture for that session only: nothing said which copies use it, so a game had to call models.lightmap with the same copies from a script."
why: "Row 87 rest (coordinator 19 Dec): the level keeps which copies use which lightmap, the game loads it without a script."
how: "Bake writes lightmaps/<name>.lightmap.json (khy::LightmapRecord: picture, scene, unwrap options, the copies' entity ids in bake order), baking only copies with a stable id. ScriptModule reads the open scene's records when the scene changes and, once every copy stands, draws them with bakeLightmaps reuse. A sidecar, not a scene-file field: the baked .kkb scene format needs flatc to grow."
purpose: "A level baked once in the editor is drawn with its lightmap in the game, and a missing copy says to bake again instead of drawing a wrong unwrap."
proof: [engine/src/Lightmap.cpp, engine/src/modules/ScriptIds.cpp, engine/src/modules/EditorLightsUi.cpp, tests/test_lightmap.cpp]
source: "EDITOR, row 87 after QW's step 3"
---

## How to check it

proof-recipe.md "Lightmap kept with the scene" (item 87-4 on QW's 87 step 3).

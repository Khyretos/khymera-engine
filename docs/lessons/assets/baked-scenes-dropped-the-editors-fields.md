---
id: assets/baked-scenes-dropped-the-editors-fields
title: "A baked scene (.kkb) dropped tint, hidden, name, group and script: format 2 keeps them"
area: assets
kind: fix
status: queued
date: 2026-12-19
tasks: [G899]
tags: [scene, bake, flatbuffers, editor, shipped-game]
what: "The editor saves each thing's tint, hidden, name, group and own script in scenes/*.scene.json, but engine/schemas/scene.fbs never had them. A shipped game reads only the .kkb, so tinted roads came out white and hidden invisible walls showed. Scenes also lost a copy's texture on Save Scene."
why: "G899 moves script levels (tinted road and pavement boxes, invisible walls) into scenes; a shipped KD would have shown them wrong."
how: "scene.fbs objects get script, label, group, tint, hidden at the table's end; SceneBake writes and reads them; kSceneBakeVersion 2 makes older bakes stale (the text is read). saveOpenScene writes m_placed.textures into o.texture, openScene reads it back, SceneLoader matches a texture by file name."
purpose: "Every field the text scene has must be in the bake; tests/test_scene_bake.cpp EveryFieldSurvives sets every field, editor ones too."
proof: [engine/schemas/scene.fbs, engine/src/SceneBake.cpp, tests/test_scene_bake.cpp]
source: "EDITOR G899, 19 Dec"
---

## How to check it

`tests/test_scene_bake.cpp` SceneBake.EveryFieldSurvives: the object with a script, name, group, tint and hidden comes
back from its bake the same as its text. The generated reader was extended by hand; `tools/bakedata/regen_schemas.sh`
with flatc 25.12.19 should give the same file.

---
id: editor/a-made-land-shows-its-maker-and-its-settings
title: "A land a script made shows its script and its settings, and is made again on a change"
area: editor
kind: direction
status: queued
date: 2026-12-19
tasks: [G899]
tags: [editor, terrain, kreative-destruction]
what: "The land a script made was a row called Terrain ground N, with nothing to say where it came from or how to change it. It is now Terrain (made by look.lua) with a script mark; its Inspector shows terrain.create's settings (place, size, detail, mountains), a change makes the land again from that script alone, and it is saved with the scene or in the game's data (from)."
why: "User 19 Dec 15:34 NL: generated terrain needs a script icon and its parameters (position, size, mountains) adjustable; humans are visual. KD's tutorial land is 2200 m and must shrink."
how: "ScriptTerrain::settings() table; terrain.create records madeWith/given and lays settingsOverride (editor_placed.json terrain) over the script's numbers; from= is kept and in terrain.info; ScriptModule::remakeTerrain reruns only the owner; EditorModule::terrainInspector, DataEditor::props(under) for from; live link terrain.set/clear/remake/brush/save."
purpose: "Generated content is never a dead end in the editor: it shows what made it and offers the maker's knobs, generic for every game."
proof: [engine/src/ScriptTerrain.cpp, engine/src/EditorEdits.cpp, engine/src/modules/EditorTerrainUi.cpp, engine/src/EditorData.cpp, tests/test_script_terrain_world.cpp, tests/test_editor_edits.cpp]
source: "EDITOR, user ask 19 Dec 15:34 NL, KD's from proposal"
---

## How to check it

Biomes or KD in the editor: the Scene tree shows Terrain (made by look.lua) with a mountain icon. Pick it: Terrain
generator lists Size; drag it smaller, let go: the land is made again smaller a moment later. Save, run again: still
small. Live link: `command terrain.set=size:300`, `command terrain.remake`, `command terrain.brush=cuthole:10:10:4`.

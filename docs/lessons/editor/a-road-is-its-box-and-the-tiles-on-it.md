---
id: editor/a-road-is-its-box-and-the-tiles-on-it
title: "A road is its box and the tiles on it: delete and move take both"
area: editor
kind: direction
status: queued
date: 2026-12-19
tasks: [G899]
tags: [editor, scene, physics, kreative-destruction]
what: "KD lays Synty road tiles 3 cm over a grey static road box. Deleting the box left the tiles, so the road stayed; a tile could only be hidden. Script models are now deleted for real (baked away, as Move into Scene keeps its originals), a static body's look (script models lying flat on its top covering at least half of it) is deleted and moved with it, and deleting one tile deletes its whole road."
why: "User 19 Dec 11:47 NL: couldn't rebuild the KD street; BUILD's real-window check 19 Dec found the look and the body were two rows."
how: "ScriptModule::liesFlatOn / bodyDressing / dressedBody find the look by geometry, no game code; EditorModule::deleteOne bakes the dressing with setModelsBaked in the same undo step; the body's gizmo set carries each tile by the body's change, saved with applyPlacement. Locks on static bodies and breakables are saved (body:<place>, break:...). editor.move(nil, ...) moves any picked thing with handles; scene.* live steps go through."
purpose: "What the player sees as one thing is one thing in the editor, found from what is on screen, not from how a script happened to build it."
proof: [engine/src/modules/ScriptEditorScenes.cpp, engine/src/modules/EditorBuilderUi.cpp, engine/src/modules/EditorViewport.cpp, engine/src/modules/EditorModule.cpp, engine/src/modules/LiveLinkModule.cpp, tests/test_ids.cpp]
source: "EDITOR, BUILD findings on the real KD level, 19 Dec"
---

## How to check it

KD in the editor: click a road, press Del. The status bar says "Deleted Body N (static) and the M models lying on it
(its look)" or names the tile as part of the road; the grey and the tiles both go. Ctrl+Z brings both back. Pick a
road body, drag it 3 m: its tiles come along; Save, run again: road and tiles stand where they were moved.

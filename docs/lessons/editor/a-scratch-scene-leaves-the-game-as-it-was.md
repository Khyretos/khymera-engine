---
id: editor/a-scratch-scene-leaves-the-game-as-it-was
title: "A scratch scene leaves the game as it was: own placements kept, start unchanged"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G899]
tags: [editor, scenes, save]
what: "Save Scene As from the game's own world moved every placed thing out of editor_placed.json into the new scene, wrote game.json startScene, and the game then started in the editor's last scene. There was no way back to the script-built world. Now its placements stay in editor_placed.json, set aside while a scene is open, and only Start the Game Here changes the start."
why: "Usability check 19 Dec (rows 13, 25, 26): a scratch Save Scene As on KD rewrote the real game's start and placements."
how: "ScriptModule::takeEditorKeyed copies or moves editor#N entries; openScene and saveSceneAs keep them in m_noScene; savePlacedOverrides writes them back to editor_placed.json; closeScene restores them (File > Open Scene > The Game's Own World). sceneRun no longer writes startScene. The game opens only game.json's startScene."
purpose: "Trying something in a scene can never change the real game."
proof: [engine/src/modules/ScriptEditorScenes.cpp, engine/src/modules/ScriptBindings.cpp, tests/test_ids.cpp]
source: "EDITOR, usability check 19 Dec rows 13, 25, 26"
---

## Lesson

A command named "Save As" must leave the original as it was. Check every file it writes, game.json included.

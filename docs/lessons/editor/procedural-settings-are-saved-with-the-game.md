---
id: editor/procedural-settings-are-saved-with-the-game
title: "Procedural animation settings are saved with the game and every body takes them"
area: editor
kind: fix
status: queued
date: 2026-12-07
tasks: [G351]
tags: [editor, animation, procedural, editor-first, save]
what: "The panel audit (EP-6): the Procedural animation page changed a live body only; the settings were gone when the game stopped."
why: "Editor-first: a setting the editor changes and can't keep is not editable."
how: "Save for the game writes CharacterIk::settingsToJson to editor_procedural.json beside the scripts. ScriptModule reads it at start (and on change in dev builds) and gives it to each body once it has bones, after the game's own set-up; Back to saved gives it again."
purpose: "Tuning the feet, lean and balance in the editor lasts and ships with the game."
---
Code: engine/src/animation/procedural/CharacterIk.cpp (settingFields, settingsToJson, settingsFromJson), engine/src/modules/ScriptAnim.cpp
(updateProceduralSettings), EditorProceduralAnimUi.cpp. Tests: CharacterIk.SettingsGoThroughTheSavedFileUnchanged,
CharacterIk.ASavedFileSetsOnlyWhatItNamesAndSaysWhatItSkipped.

Trap: the template's PlayerBody writes strideScale every frame (its stride warp from speed), so a slider or saved value
for it never showed (the first proof picture read 1.00 with 1.23 saved). The page now shows it as a live value and the
file leaves it out. Before putting a setting on the page, grep the games for per-frame writes to it.
The save goes through khy::isolation (makeFolders, ofstream) like every editor write: IsolationWrites.NoRawWritersInTheEditor fails on a raw std::ofstream.

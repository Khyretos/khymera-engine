---
id: editor/a-group-and-every-row-move-hide-and-delete-as-one
title: "A group moves, hides and deletes all it holds, lamps too; every row can go"
area: editor
kind: direction
status: queued
date: 2026-12-19
tasks: [G899]
tags: [editor, scene, lights, groups]
what: "Groups held models only and could not be deleted, so a headlamp mesh and its four light panels could not be one thing. Lamps now join groups (editor or light.point group=), a group's eye, padlock, move and Del act on all of it in one undo step, and Del works on every Scene row kind: script lamps stay off for good, game-made things go for this run, the land opens Cut hole."
why: "User 19 Dec 15:34 NL: if I select the group, can I move, hide and delete all 5 elements? Everything should be deletable, toggleable and selectable."
how: "PlacedLight::group + ScriptModule::lightGroup; EditorModule::groupMembers/groupLights/deleteGroup; groupGizmo moves unlocked lamps by their gizmoTargets; deleteOne per kind (setLightsBaked, setInWorld, setItemHidden); DynamicMeshRenderer::setHidden stops drawing and shadows; runCommand group=<name> + scene.hide/lock + edit.delete."
purpose: "What a person grouped is one thing in every action, and no row is left that the editor cannot take away."
proof: [engine/src/modules/EditorModule.cpp, engine/src/modules/EditorBuilderUi.cpp, engine/src/modules/EditorShellUi.cpp, engine/src/modules/EditorWatchUi.cpp, engine/src/SphereImpostors.cpp, engine/src/modules/ScriptEditorScenes.cpp]
source: "EDITOR, user ask 19 Dec 15:34 NL"
---

## How to check it

Any game with lamps: right-click a lamp > Put in group "Car"; put a model in "Car" too. Click the Car folder: the move
handles move both; the folder's eye hides both; Del deletes both; Ctrl+Z brings both back. Live link:
`command group=Car`, `command scene.hide`, `command edit.delete`.

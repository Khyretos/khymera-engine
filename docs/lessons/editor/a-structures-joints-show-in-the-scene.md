---
id: editor/a-structures-joints-show-in-the-scene
title: "A structure's joints show in the scene and are picked there"
area: editor
kind: fix
status: queued
date: 2026-12-06
tasks: [G326]
tags: [editor, joints, nails, plaster, breakables, gizmo, editor-first]
what: "Kees 6 Dec (via the coordinator): the nails and plaster holding a house could not be seen or picked in the editor, only made in Lua."
why: "Editor-first: what holds a structure together must be inspectable where it is, or tuning a house means guessing from code."
how: "EditorJointGizmos.cpp: with a breakable structure picked, every joint still holding it is a marker at RigidBreakables::jointAnchor (a dot for a point joint, a square on the face for a surface joint, in its type's colour). A click on a piece narrows them to that part (partOfBody), a click on a marker picks the joint. Inspector > Joints lists them; the picked one shows its strength and has Undo (its type's motion) and Remove."
purpose: "Nails, screws and plaster are seen, picked and let go in the editor, the same way the game's tools do."
---
Code: engine/src/modules/EditorJointGizmos.cpp, hooks in EditorViewport.cpp (jointOverlay, jointPartAt) and EditorWatchUi.cpp (watchInspectorExtras).
Picture: editor-joint-gizmos-1206.png (cloud, a board screwed and nailed to two studs). KHY_EDITOR_JOINT=<n> picks the n-th joint for pictures.
Since G326c each point joint keeps where it was driven, so nails on one bond get their own markers (before, they sat on top of each other at the bond's middle).
Trap (cloud pictures): the editor keeps its layout in the user folder, so an old layout can hide the scene view behind Problems. Run with a fresh HOME.

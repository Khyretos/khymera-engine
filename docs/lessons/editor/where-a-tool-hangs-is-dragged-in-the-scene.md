---
id: editor/where-a-tool-hangs-is-dragged-in-the-scene
title: "Where a tool hangs on the hip is dragged in the scene, not typed"
area: editor
kind: fix
status: queued
date: 2026-12-06
tasks: [G293]
tags: [editor, holding, holster, worn, gizmo, tools, editor-first]
what: "The Holding tab set a worn tool's belt loop only as two numbers (Loop below top, Out from hip). Kees wants to see and place where a tool sits when it is put away, like the grip, by eye in the scene."
why: "Typing metres for a spot on the body is guesswork; every other place in the editor (grips, seats, held items) has a handle you drag."
how: "The template player reports the worn tool through khy::reportShownEquip: the hip socket as parent, the tool's top as own (up loopBelowTop, out out). EditorModule::studioWornGizmo puts the Move gizmo on that point while the Holding tab shows the thing; a drag reads it back in the hip's frame and writes worn.loopBelowTop and worn.out. Undo keeps the two values, not a world matrix, since the body moves."
purpose: "A tool's worn spot is placed by eye in the editor and kept in interactions.json, with nothing hard-coded."
---
Code: engine/src/modules/EditorStudioUi.cpp (studioWornGizmo), games/template/animation/PlayerModule.cpp (the report), PlayerBody::holsterHip.
Picture hook: KHY_EDITOR_HOLD=models/magnet.obj@player in Kreative Destruction.
Not yet seen on the PC.

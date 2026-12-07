---
id: editor/any-character-holds-an-item-by-its-grip
title: "Any character holds an item in a hand by its grip, set in the Inspector"
area: editor
kind: fix
status: queued
date: 2026-12-07
tasks: [G293]
tags: [editor, holding, grip, characters, npc, editor-first]
what: "Only the player could hold a thing (player.hold). An NPC with a clipboard needed a script that moved the item to a bone position every frame, as KD's foreman does with his helmet."
why: "Kees asked for a clear way to make a character hold an item, and editor-first means it must be set without code."
how: "Nest the item under the character in the Scene tree, then Inspector > Model > Held in: right hand, left hand or one of its slots. ScriptModule::holdIn puts the item's first grab point in the palm that Equipment measures, as player.hold does. It is saved as editor_placed.json held. Lua: models.hold, models.letGo, models.heldBy."
purpose: "A character in a scene holds a prop in its hand with no script, and the grip edits show in that hand."
---
Code: engine/src/modules/ScriptNesting.cpp (holdIn, holdFrame, updateHolds), Inspector row in EditorInspector.cpp; test EditorEdits.HeldInAHandReadsBackAndAnEmptyOneIsDropped.
Each frame updateHolds sets every hold again from the grab point as it is now, so a grip moved in Assets > Where a hand holds it moves the item in the hand at once.
Fingers do not close round it yet: a placed character has no pose modifier to bend them.

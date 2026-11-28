---
id: animation/slots-are-data-on-the-character
title: "Attachment slots are data on the character, made in the editor and used from Lua"
area: animation
kind: fix
status: queued
date: 2026-11-28
tasks: [G135]
tags: [slots, sockets, equipment, attach, interactions, lua]
what: "Kees (voice note 0): the editor's assistant said the engine has no hip slots; the only slots were six fixed C++ ones (hands, back, hips, head) in kke::Equipment, with nothing a game or Lua could add or move."
why: "Where a character carries things differs per character and per game; a fixed list makes every game inherit one body plan."
how: "A slot is an interactions.json shape of kind slot on the character's model: a bone, a place and turn in its space, and fits tags. Lua: slots.list, where, attach (ModelModule::attach every frame), detach, add and remove (the running game only; the editor's Save interactions keeps them). editor.shape returns a slot's frame for the character viewer (editor thread). Equipment's six C++ defaults stay for the hands until part 2. [theory]"
purpose: "Anything worn or carried on a body: a named frame on a bone, kept as the asset's data (Unreal's sockets, Godot's BoneAttachment3D)."
proof: [engine/src/modules/ScriptSlots.cpp, engine/src/Interactions.cpp]
source: "Voice notes 2026-11-28 note 0, TASKS G135"
related: []
---

## How to check it

In a script: `slots.add(hero, {name = "hip_left", bone = "pelvis", pos = Vec(0.18, 0, 0)})`, then
`slots.attach(hero, "hip_left", sword)`: the sword rides on the hip as the hero walks; `slots.list(hero)` lists it.

## Lesson

A place on a body is data about that body. Keep it with the asset's other interaction shapes so one editor and one
file hold it, and give scripts the same calls the editor uses.

---
id: editor/a-paused-edit-is-drawn-at-once
title: "A body or breakable deleted while paused kept showing until the game ran again"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G899]
tags: [editor, physics, breakables, kreative-destruction]
what: "In the paused editor a deleted road box and a deleted breakable sign stayed on screen (BUILD's real KD check on 404fd35ac: 0.15% of pixels changed). The script bodies' batched mesh and the breakables' piece buckets are made in ScriptModule::update, and Application skips every module's update while paused; only rendering runs."
why: "Coordinator 19 Dec 14:19Z: delete must look like delete on the real KD level, the user's original blocker."
how: "The draw-list part of update moved into ScriptModule::buildDrawLists. Every edit that changes what is drawn (takeOutRemovedBodies, moveBody) sets m_drawListsStale; ScriptModule::frameStart, which runs paused too, builds the lists again once when the game is paused and they are stale."
purpose: "Anything that changes the drawn world from the editor must be drawn on the next frame whether the game runs or not; check which module call makes the picture before trusting update()."
proof: [engine/src/modules/ScriptModule.cpp, engine/include/khy/modules/ScriptModule.h]
source: "EDITOR, BUILD findings on the real KD level, 19 Dec"
---

## How to check it

KD in the editor, paused. Pick the caution sign (Breakable 1, game.lua) and press Del: it is gone on the next frame.
Pick a road box row (Body N, static) and press Del: the box goes at once. Ctrl+Z brings both back at once.

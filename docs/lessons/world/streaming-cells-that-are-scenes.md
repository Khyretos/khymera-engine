---
id: world/streaming-cells-that-are-scenes
title: world.stream with scenes = true loads cells as scenes on worker threads
area: world
kind: technique
status: queued
date: 2026-11-23
tasks: [F64]
tags: [streaming, scenes, threads]
what: "Streaming scenes needed a load and unload function of boilerplate in every game, and a game that forgot scene.loadAsync stalled the frame."
why: The common case should be fast without the game author knowing about worker threads.
how: "scenes = true makes world.stream write that load and unload (scene.loadAsync at the cell's middle, world.done or world.failed when it lands, scene.unload on the way out), in the calling script's own globals."
purpose: Use scenes = true for tile worlds; give your own load only when a cell is not a scene.
proof: []
---

## What happened

F64 said worker-thread loading inside the engine was not yet done: it was only there if the game wired scene.loadAsync itself.

## The fix

A small Lua chunk in engine/src/ScriptWorld.cpp, run with the script's environment so a stub scene table works in tests. Test: `ScriptWorld.ScenesTrueLoadsEachCellAsASceneInTheBackground`.

## How to check it

`khy_tests --gtest_filter='ScriptWorld.*'`.

## Lesson

A chunk run from a binding gets the calling function's _ENV, not the global table, in a sandboxed VM.

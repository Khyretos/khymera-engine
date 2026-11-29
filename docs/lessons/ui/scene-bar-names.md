---
id: ui/scene-bar-names
title: Every scene has a name in the demo's bottom bar
area: ui
kind: fix
status: queued
date: 2026-11-22
tasks: [218]
tags: [demo controls, scenes, destruction demo]
what: The destruction demo's bottom bar said "Breach a house" on the concrete slab scene, because the list of scene names had 7 entries for 8 scenes.
why: The bar is how a player (and a video) knows which scene is loaded; a wrong name reads as a bug in the scene.
how: One name list in the enum's order, with a static_assert that its size equals the scene count, so a new scene without a name does not compile.
purpose: A demo that adds a scene adds its name in the same place, and the compiler says when it forgot.
settings: []
proof: []
---

## What happened

The slab scene (`kSlab`, the eighth scene) was added after the bar's list was written, so the bar showed the last name it had, "Breach a house".

## The fix

`demos/destruction_demo/DestructionDemoModule.cpp`: `sceneNames[]` holds all eight names ("Concrete slab" is new) and `static_assert(std::size(sceneNames) == kSceneCount)` fails to compile when a scene is added without one.

## How to check it

The build itself: remove the last name and the demo does not compile. On screen: `./khy demo destruction`, pick the slab scene, the bar says "Concrete slab".

## Lesson

Put the scene names next to the enum and check the count at compile time instead of trusting two lists to stay in step.

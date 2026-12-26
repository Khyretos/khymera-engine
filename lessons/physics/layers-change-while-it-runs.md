---
id: physics/layers-change-while-it-runs
title: "Collision layers follow the editor's picker and change while the game runs"
area: physics
kind: technique
status: queued
date: 2026-11-25
tasks: [G43]
tags: [collision, layers, editor, prefab, level, brush, lua]
what: "The editor's layer picker only reached a prefab copy's body when it was made, brushes had no layers, and a script could not change a body's layers."
why: "A setting that only works after a restart, or only for some things, reads as broken: people stop trusting the picker."
purpose: "A game maker ticks a box in the editor and sees it work in the running game: a gate only enemies bump into, a floor the pieces fall through."
how: "RigidWorld::setSurface (the Inspector's live Layer, G41) swaps the body's collision group and wakes it. Copies compare their body's layers to the prefab's each frame and fix them; physics.setLayer gives one copy its own, kept when its body is made again. Brushes keep layers by name; blockout.boxes hands them to physics.box."
---
One picker in code (editor::collisionLayersPicker) for prefabs and brushes, so the two can't drift apart.
Build on what is there: the editor thread had already added RigidWorld::surface/setSurface with layers, so the Lua and the picker use that instead of a second way to set them.

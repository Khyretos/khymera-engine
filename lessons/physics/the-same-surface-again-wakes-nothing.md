---
id: physics/the-same-surface-again-wakes-nothing
title: "Setting a body's surface again wakes it only when something changed"
area: physics
kind: fix
status: queued
date: 2026-12-21
tasks: [G984]
tags: [physics, sleep, editor, prefabs]
what: "KD showed 520 of 1015 bodies awake for minutes on some starts and after Move into Scene in a running editor. Jolt sleeps a body that stays in place (a heap too, tested), so they were woken again and again. RigidWorld::setSurface woke its body on every call, and updatePrefabBodies sets a copy's layers again each update when they read back otherwise."
why: "G984 round 3 (BUILD on 451b063b5, the phone thread on 5acc4d5ed)."
how: "JoltWorld::setSurface compares with the body's surface first and wakes it only on a change (layers do not count for a body in a group of its own, which keeps it). Every 10 s the log names bodies awake 10 s without moving, with the call that woke them most (setTransform, setVelocity, setMotion, setSurface, addImpulse)."
purpose: "A level at rest stays asleep, and when something keeps bodies awake the log says which call does it."
proof: [engine/src/backends/jolt/JoltWorld.cpp, tests/test_rigid_world.cpp]
source: "EDITOR, G984 round 3 on 3d5a0283e"
---

## How to check it

`khy_tests --gtest_filter=RigidWorld.SettingTheSameSurfaceAgainWakesNothing`, then proof-recipe.md "G984 round 3":
KD opened in a running editor several times, Physics now: awake stays near 7; if not, the log's "awake for 10 s
without moving" line names the call.

## The lesson

A setter that wakes on every call turns any "keep it in sync each frame" loop into a body that never sleeps. Wake on a
change, and when bodies stay awake, count who woke them: the physics' own sleep was never the problem.

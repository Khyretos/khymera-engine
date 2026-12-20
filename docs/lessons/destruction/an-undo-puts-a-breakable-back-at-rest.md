---
id: destruction/an-undo-puts-a-breakable-back-at-rest
title: "Undoing Move into Scene puts a breakable back at rest, and wakes nothing round it"
area: destruction
kind: fix
status: queued
date: 2026-12-20
tasks: [G906]
tags: [editor, breakables, undo, sleep, overlap-finder]
what: "After Move into Scene and undo, Breakable 47 came back \"paused (it would move: awake)\" while 46 was asleep. Find overlapping things then listed it against Breakable 8, the hut it stands in. Before the move there was no overlap. It was seen twice, once on a fresh start with no Play."
why: "Phone-thread G906 r2 on dbd4c24c8, 20 Dec (SEEN)."
how: "The undo takes the scene's copy away, and RigidWorld::remove wakes what rests round it. Then it puts the original back with setInWorld, which wakes the body's own top and what rests on it. Now ScriptBreakables::setEdits remembers whether a breakable was at rest when it went out (sleptOut). After putting one back, everything that was at rest before, the returned one included, is put to sleep again. removeSceneWreck takes the copy away with removeAtRest, which keeps what was at rest round it asleep."
purpose: "An undo gives back the scene as it was, at rest too, so the overlap finder (which skips what has settled) sees what it saw before."
proof: [engine/src/ScriptBreakables.cpp, engine/include/khy/ScriptBreakables.h, engine/src/modules/ScriptModule.cpp, tests/test_breakable_buckets.cpp]
source: "EDITOR, proof-run finding 20 Dec"
---

## How to check it

BreakableBuckets.ABreakablePutBackAtRestStaysAsleep and BreakableBuckets.TakingACopyAwayAtRestWakesNothingBesideIt pass. On KD, right-click Breakable 47 and pick Move into Scene (this one), then Edit > Undo. Watch shows it "asleep (nothing moves)" like 46, and Find overlapping things lists no pair. Not run here.

## The lesson

Taking something out of the physics and putting it back is not the same as leaving it: the wake that came with each step has to be undone too.

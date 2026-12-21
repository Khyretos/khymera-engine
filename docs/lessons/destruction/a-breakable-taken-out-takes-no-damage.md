---
id: destruction/a-breakable-taken-out-takes-no-damage
title: "A breakable taken out of the world takes no damage, so an undo puts it back as it went"
area: destruction
kind: fix
status: queued
date: 2026-12-21
tasks: [G1014]
tags: [breakables, editor, undo, move-into-scene, physics]
what: "On 40992f280, KD in a running editor: Move Script Content into Scene, then Undo, left 1,030 bodies where the level had 1,015. Move takes the script's breakable out of the world while the scene's copy stands in for it. Out, it still took blasts and the breakables' own breaking (weight, settling, hanging), so the undo brought it back in pieces."
why: "G1014, a regression found by BUILD's G984 round 3 run (lines file G984-r3-40992f280-lines.txt)."
how: "RigidBreakables gets setParked/parked. A parked object is skipped wherever a follower is: hits, blasts, the weight solver, settling, hanging, landing crush, pulverize. Strike and shatter leave it alone too. ScriptBreakables::setEdits parks a breakable when it takes it out of the world, and unparks it when it puts it back."
purpose: "An undo of Move into Scene, or of a delete, gives back the level as it was, body for body."
proof: [engine/src/RigidBreakables.cpp, engine/src/ScriptBreakables.cpp, tests/test_breakable_buckets.cpp]
source: "EDITOR, G1014 on 40992f280"
---

## How to check it

Run `khy_tests --gtest_filter=BreakableBuckets.ABreakableTakenOutTakesNoDamageAndComesBackWhole`. It takes a wall out
and blasts where it stood: nothing breaks. Then it runs 2 s, puts the wall back whole, and blasts it again: now it
breaks. In the editor: Move into Scene, break the scene's copy, then Undo. The body count is the one from before the move.

## The lesson

Taking a thing out of the world's physics is not the same as taking it out of the game. Its own systems still run on
it: here the breakables' blasts, weight and settling, which never asked whether its bodies were in the world. A thing
put aside for an undo has to be frozen in every system that could change it, or the undo returns something else. The
follower flag (a network client's copy, which breaks only where its host says) already listed every place that breaks
an object, so parking reused that list.

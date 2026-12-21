---
id: destruction/a-piece-cap-never-takes-a-big-piece
title: "A piece cap never takes a big piece, and takes what is out of view first"
area: destruction
kind: fix
status: queued
date: 2026-12-21
tasks: [G1029]
tags: [debris, cap, maxLivePieces, phone, wreck, breakables, KD]
what: "KD phone P41: during a sledge hit on the shed, the house wreck's roof slab vanished between two frames and its 4 skylight panes stayed in the air (2 of 2 takes; at cap 2000 it stayed). The live-piece cap (250 on a phone) took the oldest resting piece whatever its size, and a baked wreck (~500 pieces) starts over the cap with every piece as old as the bake."
why: "Kees's alpha: what you see must not pop out of the world."
how: "Caps rank pieces: resting, out of view (camera shown), smaller by halvings of volume, older; a piece with a side of debrisKeepSize (1 m) or more is never taken. Per-object trims start no new weight solve. Test DebrisTrim.* fails on the old rule (KHY_TRIM_BY_SIZE=0)."
purpose: "Every game with rigid breakables on a capped device (KD and CB wrecks on the phone)."
kees: "Alpha row G1029 (phone P41 film)."
source: "Phone P41 film and before/after picture (bug-40992f280-roof-slab-vanishes.mp4); code reading of RigidBreakables::trimDebris; cloud standalone gtest."
settings:
  - name: RigidBreakables::debrisKeepSize
    default: "1.0"
    range: "0 (any size) - 20 m"
    does: a loose piece this long or longer is never removed by maxDebris or maxBodiesPerObject
related: [destruction/piece-cap-per-breakable, destruction/a-clearly-overloaded-joint-breaks-before-the-solve-settles]
---

## Lesson

A budget that removes things must ask what the player will notice: a big
piece, a piece in view, a piece something rests on. Age alone is a poor
rule when many pieces share one birth time (a loaded wreck).

## Proof [proven, cloud gtest; phone film owed]

DebrisTrim.TheCapTakesSmallPiecesOutOfViewFirstAndNeverABigOne: an old
2.4 m slab and ten 20 cm bits, cap 6: the slab and the five bits in view
stay. With KHY_TRIM_BY_SIZE=0 the slab goes first (the bug).
Side effect [proven, one cloud run, chaotic]: in the G1019 strip-house test
other loose pieces stay lying on what stands, so the weight solve over 8 s
is 16 984 iterations (G1019 alone 10 187, before G1019 12 086); each step
stays capped by stressWorkPerStep.

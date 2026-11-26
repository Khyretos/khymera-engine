---
id: performance/hulls-by-key
title: "A breakable's piece hulls are found again by key, not by their points"
area: performance
kind: fix
status: queued
date: 2026-11-26
tasks: [225]
tags: [hulls, compound, jolt, sledge, memory, breakables, structures, frame time]
what: "CB soak 2026-11-26: a sledge hit cost about 14 ms even when it threw nothing; 4.7 ms was rebuilding the house body. The compound path copied, hashed and compared every piece's points (1 300 pieces of ~1 200 points) to find each hull again, and kept a copy of all of them for good (up to 65 536 hulls), which fits the soak's memory climbing early and then staying flat."
why: "60+ fps (Kees); the frame of a hit is the one people watch."
how: "RigidWorld::BodyDesc::partRefs + partKeys: the caller hands each part by pointer with a key that names its hull for good. RigidBreakables keys a piece by its object's serial and its piece number (pieces never change shape), and JoltWorld keeps only the hull shape per key, not the points. Test: a 1 296-part compound of about 1.58 M points built again: 10 ms by points, 0.2 ms by key."
purpose: "Any game with large breakable structures; any compound built again and again from parts that never change."
kees: "60+ fps"
source: "Cloud CB soak (PROOF=soak, KKE_LUA_SLOW_MS) with per-phase timers in crackHit and makeBody (coordinator 2026-11-26 09:06). Test Structure.ACompoundByKeyIsTheSameShapeAndBuildsNoHullTwice."
related: [performance/the-cheapest-work-is-unneeded-work, performance/only-look-at-what-a-hit-reaches]
---

## Lesson

A cache keyed by a hash of its input still pays for reading the whole input on
every lookup, and keeps a copy to compare against. When the caller already
knows the thing never changes, let it name it: a key it owns turns a hash of
1.5 million points into one map lookup per part, and nothing needs keeping but
the result.

## Proof [proven, cloud run; PC numbers theory]

Cloud CB sledge runs (llvmpipe, 480x270): makeBody in a hit 4.7 ms -> about
2 ms; the hit as a whole 12-17 ms -> 5-7 ms together with
performance/only-look-at-what-a-hit-reaches. The memory part is [theory] until
a long soak shows the climb gone.

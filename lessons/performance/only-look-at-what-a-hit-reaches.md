---
id: performance/only-look-at-what-a-hit-reaches
title: "A hit, a blast and the frame's mesh pass only look at the pieces they can change"
area: performance
kind: fix
status: queued
date: 2026-11-26
tasks: [225]
tags: [breakables, structures, sledge, c4, blast, mesh, frame time, boxes]
what: "CB soak 2026-11-26: a sledge hit ~14 ms, a C4 3-9 ms, breakables.update 7.7 ms a frame. A hit worked out every piece's box from its corners (3.4 ms) and looked at every corner before the crack distance; a blast ran bond damage on every piece of every house, also far out of reach (pistol shots too); every frame looked at all 3 700 pieces for a few loose stones."
why: "60+ fps (Kees)."
how: "RigidBreakables keeps each piece's box (Object::boxOf, made while loading). crackHit skips a piece before its corners when its centre is outside the crack. blast() skips a piece whose boxes are all further than the blast's radius and core from the blast (unless the object has fracture modes, which break along faults anywhere). ScriptBreakables::refreshMeshes skips a breakable with nothing awake now or last frame and the same version, and a standing (held) or gone piece when the version is the same: a fixed body never moves, and a crack, a split or a piece going changes the version."
purpose: "Any game with large breakable structures (CB houses, KD buildings, the destruction demo)."
kees: "60+ fps"
source: "Cloud CB soak (PROOF=soak, KHY_LUA_SLOW_MS) with per-phase timers (coordinator 2026-11-26 09:06). Test Structure.StillWallsArentLookedAtAgainButTheirChangesStillShow."
related: [performance/hulls-by-key, performance/work-out-what-changed]
---

## Lesson

Time the phases of the slow call before changing anything: the hit's cost
was not the cut itself but loops over the whole house around it. Ask of each
loop "which of these can this change at all?" and test that first, with the
cheapest fact there is (a stored box, a version number, an awake flag).

## Proof [proven, cloud run; PC numbers theory]

Cloud CB runs (llvmpipe, 480x270): the hit's find 3.3-3.9 ms -> moved to the
load; mesh pieces looked at a frame 3 672 -> 384 (only the moving ones);
a frame's mesh pass 1.5-2 ms -> about 1.2 ms with loose rubble about.

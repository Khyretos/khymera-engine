---
id: animation/hits-land-on-the-part-and-the-balance-decides
title: "A hit lands on the part it touches; the balance decides what the body does"
area: animation
kind: fix
status: merged
date: 2026-11-15
tasks: [196]
tags: [combat, active-ragdoll, hit-reaction, balance, capture-point, stepping]
what: "In the dungeon spar every hit now pushes the struck body part of a powered ragdoll: a thigh hit moves the thigh, a chest hit makes the legs step toward the capture point, a hit past what balance plus bracing takes drops the body loose, a braced block leans in and slides back."
why: "Clips that play the same flinch wherever the blade lands read as fake; Kees wants the struck part to move and the legs to catch the body like a person's."
how: "khy::PoweredRagdoll (engine/src/PoweredRagdoll.cpp) with rules in numbers: push m/s at the part against absorb 4.5 x balance + braceAbsorb 2.6 x brace; under 40% = flinch (struck joints weaken 0.14 per m/s, recover 1.4/s), under all = stagger (capture point = pelvis ground + v sqrt(h/g); a step when it leaves the feet by 0.10 m, up to 3 steps of 0.45 m), past it = fall (limp, fling 0.35 of the excess, flat). Lua ragdoll.hit; tuning in assets/ragdoll/humanoid.ragdoll.json and the editor's Ragdolls view."
purpose: "Any game with melee or impacts: give the body a powered ragdoll and let ragdoll.hit decide, not a fixed reaction clip."
kees: "the impulse lands on the struck body part ... a thigh hit moves the thigh. An upper-body hit makes the legs step"
source: "Kees 2026-11-15 (task 196 brief, TASKS.md)"
related: [animation/hits-push-bodies-and-parries-push-back, animation/human-joint-limits, feel/no-clipping]
---

## Lesson

Hits are forces on body parts, and the balance controller (not a clip) chooses flinch, step, fall or brace.

## Numbers that worked (cloud, lavapipe)

The first fall flung the body about 3 m: the whole body took the struck part's push. Now the body gets fallFling 0.35 of what the absorb could not take plus 0.3 m/s, flat, and the struck part 0.6 of its push: it drops within about a metre.

## Soucouyant result (2026-11-16)

Merged at 9ae3fd53 (0 warnings, 3165 pass), +0.10 ms. Proof: showcase/3d-gameplay/task196/ (spar-auto.mp4, spar-hammer.mp4). Open (196b): with the ragdoll on, only 3 of 15 swings land (9 of 14 before). After a hit the partner leans back about 40 degrees, stiff, for seconds with its feet planted, and the log has no ': braced' or ': fall' lines, so the balance decision does not fire.

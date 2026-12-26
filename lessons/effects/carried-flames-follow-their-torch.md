---
id: effects/carried-flames-follow-their-torch
title: A carried flame rides with its torch; a lying piece is held by its long side
area: effects
kind: fix
status: merged
date: 2026-11-14
tasks: [133j]
tags: [dungeon, torch, particles, follow, trail, held item, long axis, camera, close-up, mist, shadow rays]
what: "In the dungeon the held torch's flame left a trail of 3-4 soft puffs while he ran, TorchStick_01 showed nothing in the hand, and close-ups needed the free camera by hand."
why: A flame that stays behind reads as a bug, not as fire; a torch that vanishes from the hand breaks the scene; and a look check that needs a person at the controls cannot be repeated.
how: "Particle layers got follow (0..1): each move() of a started emitter carries its living particles along by that share; the built-in torch uses 0.9. PlayerModule::hold measures the piece with khy::modelHeldShape: a piece whose longest side is 1.5 x its height lies in its file and is turned so that side points up, the wide end (the head) on top. The dungeon got KHY_OPTION_CAM=<shot> and KHY_OPTION_CLOSE=1 (camera.hold close shots, frames in the log)."
purpose: "Any effect on a moving thing (a torch, a lantern, a burning arrow): let it follow its emitter. Any model held in a hand: measure its long side, do not assume it stands upright in its file."
source: 133h's soucouyant run, 2026-11-14 20:10 UTC
settings:
  - name: follow (particle layer)
    default: 0
    range: 0 to 1
    does: how much of each emitter move its living particles take (1 rides along, 0 leaves a trail); CPU layers only
  - name: khy::modelHeldShape lyingRatio
    default: 1.5
    range: above 1
    does: how much longer than its height a piece must be to count as lying on its side
  - name: KHY_OPTION_CAM
    range: feet, hand, side, gem, walltorch, walltorch_side, props
    does: the dungeon's camera keeps to one close shot (with the tour too)
  - name: KHY_OPTION_CLOSE
    default: 0
    range: 0 or 1
    does: the dungeon plays every close shot for 3 s and logs their frames
proof: [showcase/3d-gameplay/task133j/]
related: [world/place-by-the-part-that-matters]
---

## What happened

The flame's particles lived 0.3 to 0.5 s and stayed where they were born. At a run (5 m/s) the torch had
moved 1.5 to 2.5 m on before they died, so they showed as separate puffs behind him. TorchStick_01 (and
Ornate_02) showed no torch in the hand; the measuring code took the model's height as its length.

## The fix

`engine/src/ParticleLibrary.cpp` + `ParticleSim::carry`: `follow` on a layer; the torch effect uses 0.9
(a short lean back, no trail; `inherit` dropped, it would push the flame ahead). `engine/src/ModelShape.cpp`
`modelHeldShape`: the grip and the flame's place, measured along the long side, turned up when the piece
lies (logged once: `player.hold: model N lies on its side in its file`). The dungeon logs where the head
ended up (`dungeon: torch in hand: ...`) and, after 4 s, what is on (`dungeon: at 4 s: mist off, shadow
rays khy, torch shadows rays, ray pass X ms`).

MIST=0 vs the shadow rays: in `Application.cpp` the shadow-ray pass depends only on the rays setting; the
mist turns on the fog grid, nothing else. The cloud run with MIST=0 kept the torch's ray pass (0.08 ms on
the software GPU, the log line above).

## How to check it

`ParticleLibrary.AFollowingFlameStaysOnACarriedTorch`: one second at 5 m/s, the farthest particle is over
1.2 m behind with follow 0, under 0.3 m with 0.9, under 0.1 m with 1.
`ModelShape.ALyingTorchIsHeldByItsLongSideHeadUp` and `ModelShape.AnUprightTorchIsHeldAsItStands`.

## Lesson

An effect on something that moves must move with it: give the emitter's particles a share of its motion,
not only its velocity at birth. And never assume a model stands upright in its file: measure its long side.

## Soucouyant result (2026-11-14)

Merged at ff76c8dd: the puff trail behind the running torch is gone, and
switching the mist off keeps the shadow rays. Still open (task 133k): on the
Ornate_01 and _02 torches the held flame floats above or beside the basket
(the wall torches are fine), and TorchStick_01 is held 0.83 m in front of
the body, too far.

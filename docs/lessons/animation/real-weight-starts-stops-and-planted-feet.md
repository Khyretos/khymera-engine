---
id: animation/real-weight-starts-stops-and-planted-feet
title: "Animations get weight: no pops, planted feet, a turn order"
area: animation
kind: fix
status: merged
date: 2026-11-14
tasks: [121]
tags: [weight, inertialization, pops, foot lock, stairs, turn order, settle]
what: "Movement felt weightless: arm flips on stairs, sliding feet, pops between clips. Kees: animations must feel heavy and grounded."
why: Weight is the top animation priority; pops and slides make any character look cheap.
how: A pose pop detector first, then inertialization between clips, foot locking, a head-chest-hips turn order, settling, a swing-foot rise limit with look-ahead, and a ground-speed clamp on stairs.
purpose: Keep these on in every game with characters; turn one off only to compare.
kees: The hanging finally looks a lot better ... the toes, you can see that they are bent and it's not clipping
source: Kees 2026-11-13 (animations feel weightless); OK 2026-11-14 17:20
settings:
  - name: KKE_ANIM_WEIGHT
    default: 1
    range: 0 or 1
    does: 0 turns every 121 fix off (for before videos)
  - name: KKE_INERTIA / KKE_FOOT_LOCK / KKE_TURN_ORDER / KKE_SETTLE / KKE_ANIM_FIXES
    default: 1
    range: 0 or 1
    does: each fix on its own
  - name: KKE_POSE_POPS
    default: 0
    range: 0 or 1
    does: logs every pose pop, split into 'in the clip' and 'made after'
  - name: anim.inertialize
    range: Lua
    does: inertialized blend for a game's own clip switches
proof: [showcase/3d-gameplay/task121/]
related: [animation/stance-leg-carries-the-weight, animation/ledge-hang-hands-on-the-edge]
---

## Numbers (cloud)

Tour foot slide 19.2 -> 2.1 cm mean, pops 151 -> 61, stairs pops 109 -> 6, ledge hand inside
18.3 -> 2.3 cm; the pose work costs 0.074 ms.

## Lesson (tested)

Measure before fixing. The "arm flips" on stairs were not an IK pole problem: the ground speed spiked
on each step-up, the mixer jumped to sprint for a frame and the foot lifted at once. Clamping the speed
to what was commanded and limiting how fast a swinging foot may rise took the stairs from 109 pops to
6, and the pop detector's "in the clip / made after" split is what showed it.

## Open

Real start and stop clips (Mixamo walk start, walk stop, run stop) wait for Kees's downloads.

---
id: animation/carried-things-stay-out-of-the-body
title: "A carried thing never passes through the body that carries it"
area: animation
kind: fix
status: merged
date: 2026-11-15
tasks: [122c]
tags: [carry, held item, lantern, clipping, hand ik]
what: "Lifting the lantern, it passed through the character's own chest."
why: "Bodies and objects cannot pass through each other (Kees's body-limits rule); the hand-avoid shapes kept the hand out of the body but not the thing in it."
how: "When something is held, build a capsule for it in the hand's space from the model's bounds (radius times 0.9) and hand it to the body avoidance as the held shape, on the holding side only; the hand IK then keeps the whole capsule outside the trunk capsules, not just the hand. Nothing held: no held shape."
purpose: "Every held prop: tools, weapons, lanterns, crates."
kees: "bodies cannot pass through objects ... the hand inside the lantern."
source: Kees 2026-11-14 17:31 UTC (body limits rule); PC run of 122b (lantern through the chest during the lift)
settings:
  - name: KHY_CARRY_CLEAR
    default: KHY_ANIM_WEIGHT (1)
    range: 0 or 1
    does: keeps the held thing's capsule out of the body
proof: [showcase/3d-gameplay/task122c/]
related: [animation/hands-stop-at-surfaces, animation/hold-a-tool-by-its-grips, feel/no-clipping]
---

## Measure

`KHY_ANIM_STATS=1` logs "carry clear": frames carrying, and in how many the
carried thing was more than 5 mm inside the body. Cloud walk_demo lantern
tour with the fit on: 473 carrying frames, 0 inside.

## Soucouyant result (2026-11-15)

Merged with 122c on soucouyant (PC batch 16, HEAD 666cfb8f, 2998 pass, 0 warnings). 122c landed in part: the checks that still failed on soucouyant went on to 122d, so look there before calling this fully solved.

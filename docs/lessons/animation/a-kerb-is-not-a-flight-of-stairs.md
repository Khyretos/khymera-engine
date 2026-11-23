---
id: animation/a-kerb-is-not-a-flight-of-stairs
title: "A kerb is not a flight of stairs: one riser is walked over, the hips ease down"
area: animation
kind: fix
status: queued
date: 2026-11-23
tasks: [218]
tags: [stairs, kerb, step, hips, pelvis, ik, legs, reach]
what: "On a single low step (a 5 cm kerb between grass and pavement in the destruction games) the hips dropped at once and the legs reached out into impossible poses."
why: "Kerbs, doorsteps and ledges are everywhere in a town; a body that crouches and lunges at each one looks broken, and players notice it at once."
how: "StairGait took over the feet at any riser from 5 cm (riserMin), so one kerb started the tread-by-tread stair gait: planned steps for a staircase that wasn't there, the hips crouched to reach them (standing knee 53-77 degrees, hips down at 2.3-3.5 m/s, 5x the twitch frames). Now the stair gait needs a flight: minRisers (2) risers in a row with treads no deeper than maxTread (1 m) between them. A riser on its own is walked over by the plain foot placement (FootPlacer), like flat ground. The pelvis also goes down no faster than pelvisDropSpeed (0.6 m/s) for a lower foot."
purpose: "Every character on uneven town ground: kerbs, doorsteps, single ledges. Stairs still use the stair gait."
kees: "the leg animation that it tries to reach out with their legs to some impossible like positions. That is very strange looking. I need you to prioritize that"
source: "Bug 218-34, Kees 2026-11-23 (Kreative Destruction and the destruction demo); reproduced in tests/test_kerb_gait.cpp."
settings:
  - name: StairGait::Settings minRisers / maxTread
    default: 2 / 1.0
    range: C++ (1 = the old behaviour, any riser)
    does: how many risers in a row make a flight of stairs, and the deepest tread between them (m)
  - name: FootPlacer::Settings pelvisDropSpeed
    default: 0.6
    range: 0 (no limit) to 2 m/s
    does: how fast the hips may go down for a lower foot
related: [animation/stairs-tread-by-tread-gait, animation/plan-each-step-onto-one-tread]
---

## Lesson

Switch to a special gait only for the shape it was made for: test for a
real flight (several risers close together), not a single height change.
Ease the hips down at a human speed: a lower foot should stretch the leg a
little, not drop the body at once.

## Proof (cloud harness, tests/test_kerb_gait.cpp, UAL walk 1.6 m/s and jog 3.6 m/s)

KerbGait.AFiveCentimetreKerbIsWalkedOverLikeFlatGround. 5 cm kerb, walk:
standing knee 77 -> 133 degrees (flat 143), hips down at 2.28 -> 0.46 m/s
(flat 0.46), twitch frames 50 -> 11 (flat 9). Down 5 cm: knee 53 -> 136,
hips 3.46 -> 0.66 m/s, twitch 54 -> 10. Jog: twitch 104/140 -> 39 (flat 37).
Legs never past straight (0.999 of their length). Stairs tests unchanged.

---
id: animation/a-held-foot-settles-onto-the-ground
title: "A held (locked) foot settles onto the ground under it, not at the height it was taken at"
area: animation
kind: fix
status: merged
date: 2026-11-15
tasks: [122h]
tags: [foot, lock, float, knee, dunes, slope, stance, ik]
what: "On the dunes, the beam and stepping off a bank the standing soles floated 1.5-12 cm over the ground for whole stances, with the standing knee bent by as much (122g route: soles 8.9 mm off on average, p95 61 mm; standing knee 149 degrees)."
why: "A floating standing foot reads as weightless, and the bent knee under it is the 'walking with bent knees' Kees named in 122c."
how: "Found by switching the parts off one at a time (KKE_FOOT_LOCK=0: soles -2.4 mm, knee 155) and the new KKE_GAIT_TRACE=<mm> log line (every standing sole further off than that, with where and the knee). CharacterIk's foot lock held a foot at the height it took hold at, moved only by the clip's own lift. The clip calls a foot down a little before it touches, the body's rise moves the ground under it on a dune, and stepping down off a 0.4 m bank the hold was taken 12 cm over the sand. Now a held foot eases (groundSettle 14/s) onto the ground under the spot it is held on: the held point (ball or ankle) at the ground plus its rest height plus what the clip has it over its rest. Ground more than 8 cm above (a step's riser) or 16 cm below (an edge, a ray past the beam) is left alone. With the feet down the standing legs could stretch a little more: StandTall reach 0.97 -> 0.98."
purpose: "Every character with foot locking (CharacterIk footLock, on by default)."
kees: "it feels like the character is floating"
source: "Kees in 122c; the 122g PC run's check_log (2026-11-15 19:00 UTC)."
settings:
  - name: CharacterIk::Settings footLock.groundSettle
    default: 14
    range: 0 to 40 (1/s; 0 = off)
    does: how fast a held foot settles onto the ground under it
  - name: CharacterIk::Settings footLock.settleReach / settleDrop
    default: 0.08 / 0.16
    range: m
    does: ground further above / below the hold than this is not this foot's
  - name: CharacterIk::Settings tall.reach
    default: 0.98
    range: 0.95 to 0.99
    does: share of the leg a standing leg stretches to
related: [animation/walk-tall-with-a-straight-stance-knee, animation/real-weight-starts-stops-and-planted-feet, animation/a-riser-is-climbed-eased-never-in-one-frame]
---

## Lesson

A foot lock fixes where a foot is along the ground; its height belongs to the
ground under that spot. Hold the place, let the height settle.

## Proof (cloud, walk_demo stations, KKE_FIXED_DT=60; the cloud reproduces the PC's numbers exactly)

| station | soles mean (p95) before -> after | standing knee before -> after |
|---|---|---|
| dunes (1250 frames) | 14.5 (57) -> 4.8 (51) mm | 146.7 -> 152.9 |
| narrow wall (900) | 17.0 (74) -> 6.6 (36) mm | 149.6 -> 150.9 |
| run, jump, lantern (2400) | 8.8 (121) -> 4.1 (27) mm | 148.7 -> 148.0 |

## Soucouyant result (2026-11-16)

Merged at 17d7d978 (0 warnings, 3184 pass). check_log passes for route, end, throw, riser and settle-after. Proof: showcase/3d-gameplay/task122h/. Soles sit 2.5 mm off the ground. Later, 122i's stair gait brought back foot slides of 14-44 cm on stairs; that is being fixed in 122i-fix.

---
id: effects/a-spark-streak-is-its-speed-times-its-stretch
title: A spark's streak is its speed times its stretch, so a slow ember needs a small stretch
area: effects
kind: fix
status: queued
date: 2026-12-19
tasks: [203]
tags: [particles, sparks, embers, campfire, tone mapping]
what: "The campfire's embers looked like pale rods on the Windows PC (dungeon_demo AT=hall, 49e3e11e1): they rose to 3 m/s and drew 0.05 s of travel, 15 cm by 2 cm, in a light of (5, 1.6, 0.3)."
why: "stretch is seconds of travel, not a length: a shower spark (stretch 0.05, gone in half a second) and a drifting ember can't share it. Their top speed is rise over drag, and a light far above 1 is bleached white by tone mapping."
how: "Campfire embers: rise 0.8 over drag 1.2 (0.67 m/s at most), stretch 0.012, light (1.6, 0.45, 0.07) cooling to red. ParticleSim::streakOf is the streak the renderer draws, and the test measures it."
purpose: "Embers read as orange specks drifting up, not as white rods."
proof: [tests/test_particle_library.cpp]
source: "Windows list E on 49e3e11e1 (QW, 19 Dec 2026)"
---

## The lesson

A spark is drawn from where it is back along its velocity times its `stretch` (seconds). Work out the streak before
picking the number: top speed is `rise / drag` for a spark that rises, so with rise 1.2 and drag 0.4 an ember
reaches 3 m/s and a stretch of 0.05 draws it 15 cm long. Keep a slow ember's streak within about its own width
(a hair of motion blur), and keep its light near 1 to 2 so it stays orange after tone mapping. Check it on the
streak as drawn (`ParticleSim::streakOf`, the same call `ParticleEffects` uses), not on the numbers in the effect.

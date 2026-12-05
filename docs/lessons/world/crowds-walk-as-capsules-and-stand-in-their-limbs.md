---
id: world/crowds-walk-as-capsules-and-stand-in-their-limbs
title: "Crowds walk as capsules and stand in their limbs (character.limbs)"
area: world
kind: technique
status: queued
date: 2026-12-05
tasks: [rule]
tags: [crowd, character, capsule, limb wraps, convex hull, jolt, kontact, physics]
what: "Exact limbs on every person cost too much while walking (about 18 ms a step for 1,000 and 61 mm deep in each other); capsules alone miss the real arms of people who stand."
why: "Bench, research/contact-theory.md section 37: a limb placed each step has no speed, so walking limbs sink into each other; standing ones do not. Switching shapes blindly flapped (6,286 switches in 5 s) and switching back left pairs 58 mm deep."
how: "character.limbs(id, model): StandShape (khy/CrowdShapes.h) gives a person its limb wraps (limbWraps: a hull per limb of its skinned model in its pose) once it is slower than 0.3 m/s at its spot, the capsule again when pushed 0.5 m off it or when its input moves it; RigidWorld::setCharacterWraps refuses a shape that would touch anything, so the switch is asked again next frame."
---
Bench numbers (one cloud core, 1,000 people): 0.7 to 1.8 ms a step against 0.3 to 0.9 for capsules alone, no pair over
20 mm. In the engine it is [theory] until a PC run with a crowd game measures it.

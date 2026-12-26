---
id: physics/an-arrow-pierces-by-the-energy-it-brings-across-the-surface
title: An arrow pierces by the energy it brings across the surface, or glances off hard ones
area: physics
kind: technique
status: queued
date: 2026-12-19
tasks: [187]
tags: [arrows, bow, ballistics, ricochet, projectiles]
what: "Bow arrows in khy::Projectiles (Type::arrow, bullet.fire{kind = \"arrow\"}): drop and drag, then through, glance or stick by speed, angle and hardness."
why: "A bullet's rules don't fit an arrow: the Recht-Ipson limit speed is for small fast rounds, and an angle-only ricochet can't make a slow arrow bounce off a helmet that a fast one pierces."
how: "Through when 0.5 m (v cos)^2, the energy into the surface, beats a quarter of the material's bullet_resistance times the path (thickness / cos). Short of it: off a material with a ricochet angle (hard), into one without (soft), as deep as energy / resistance goes. Drag 0.0024 /m from Cd 2 on 5e-5 m^2 for 30 g."
purpose: "One rule set gives the plan's cases: a slow arrow bounces off a metal helmet, a fast one pierces it and stops in the head, the same fast one on the slant glances off."
proof: [tests/test_projectiles.cpp]
source: "LIST row 187 (QW, 19 Dec 2026), research/souls-dungeon-tools.md 5b"
---

## The lesson

Decide an arrow's hit on the energy it brings into the surface, not its whole energy: a slanted arrow brings less
(cos squared) and has a longer path to cut (thickness / cos), so angle and speed work together without a separate
angle table. Let hardness decide what happens when it falls short: a material that ricochets (steel, stone) throws it
off, a soft one keeps it. Keep the numbers in the shared materials (a quarter of bullet_resistance), so a game tunes
arrows and bullets in one place. The FEMFX bodies lab (182) keeps its own Poncelet model for an arrow inside soft tissue.

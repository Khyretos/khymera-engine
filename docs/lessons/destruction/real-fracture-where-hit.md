---
id: destruction/real-fracture-where-hit
title: Walls break where they are hit (real-time fracture)
area: destruction
kind: fix
status: merged
date: 2026-11-14
tasks: [144, 144b, 144c]
tags: [fracture, voronoi, cracks, impact, material, crater, papers]
what: Breaking used pre-cut pieces. Kees sent two papers and asked for objects that split where hit, with crack shapes and pieces that depend on the impact and the material.
why: Pre-cut pieces look the same every time; impact-shaped cracks sell the hit.
how: "Impact fracture after Mueller et al. 2013 (fracture patterns, volumetric approximate convex decomposition) and Hahn and Wojtan 2016 (fast boundary-element estimates): shards, splinters or web patterns clipped into the hit piece, a Hertz contact estimate, a crater; the weight solver stays on the root chunks so cutting adds no solver cost."
purpose: Turn fracture on for hero objects; keep voxel pieces for heavy frame buildings.
kees: looks very good
source: Kees 2026-11-13 17:50 (papers); OK 2026-11-14 17:20
settings:
  - name: RigidBreakables::Options::fracture
    default: off in the engine, on in the destruction demo
    does: real fracture on hits
  - name: KHY_DESTRUCT_FRACTURE
    range: 0 or 1
    does: 0 = old pieces + voxel cut (before videos)
  - name: piecesPerHit
    default: 40
    does: cap on pieces cut by one hit
  - name: KHY_DESTRUCT_SWING
    range: m/s[@frame]
    does: crane ball swing for the clip; 7+ m/s cuts
proof: [showcase/physics/task144/, showcase/physics/task144c/]
sources: [Mueller, Chentanez, Kim 2013, Real Time Dynamic Fracture with Volumetric Approximate Convex Decompositions (SIGGRAPH), Hahn, Wojtan 2016, Fast Approximations for Boundary Element Based Brittle Fracture Simulation (SIGGRAPH)]
related: [destruction/feels-detailed-not-is-detailed, destruction/street-holds-60-fps]
---

## Cost

Rifle hit 0.65 ms average, 2.63 ms worst in the cloud (PC worst 1.43 ms); a ball 1-6 ms with the cap of 40.

## Lesson 144 (tested)

Swapping a shared helper (ScriptBreakables crumble's clipSolid for khy::clipSolid) silently changed 132b's
crumbs and the implosion heap took 10 s instead of 6 s to go quiet; only the 5-way Demolition test caught
it. Bisect by commit, keep 132b's own clip.

## Lesson 144c (tested)

When a hit "shows no crater", check what it hits first: the crane ball hung before the steel middle column
of the wall, and steel never breaks. Moving the mast 1.75 m put the ball before a brick panel: 189 pieces
cut, the crater clear.

Next: 144d the Synty crane model and a ball on a linked chain; 153 a ropes and chains demo.

---
id: effects/water-spray-not-balls
title: "Water spray: soft stretched streaks, no little balls"
area: effects
kind: fix
status: merged
date: 2026-11-14
tasks: [140]
tags: [water, spray, particles, streaks, film, fluid]
what: In the water demo's Clear mode the spray showed as small round spheres over the surface.
why: Visible balls break the look of water instantly.
how: khy::FluidSprayRenderer draws soft motion-stretched premultiplied streaks; the thin film a dam break leaves (slow, near floor or wall, enough neighbours) stays in the surface instead of being drawn as spray.
purpose: Fluids in a game draw spray as streaks and keep slow film in the surface.
source: Kees 2026-11-13 17:07 (screenshot)
settings:
  - name: graphics.waterSpray ('Splash spray')
    default: "on"
    does: the player's spray setting
  - name: KHY_WATER_SPRAY=balls
    does: the old look, for before videos
  - name: film rule
    default: < 0.8 m/s, within 1.5 cells of a wall, >= 8 neighbours
    does: which particles are film, drawn at 1.6x radius in the surface
proof: [showcase/rendering/task140/]
---

## Lesson (tested)

"Few neighbours" is not the same as "flying". The spray test only counted the water around each
particle, so a dam break's thin film on the floor and walls was drawn as spray too. The first fix ("slow
means film") then turned drops at the top of their flight, and single drops on a wall, into bigger white
beads. When a look classifies particles, check every class in a still at the moments it changes (a drop's
apex, a drop alone on a wall), not just the common case.

Result on the PC: beads gone, cost nothing, about 200 fps. Tuning against light walls is 140b.

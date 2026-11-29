---
id: effects/mist-moves-heavy-not-like-water
title: Mist moves heavy, like air pushed by wind, not like water
area: effects
kind: fix
status: merged
date: 2026-11-14
tasks: [96d]
tags: [mist, density, heaviness, liquid, damping, gust]
what: The mist reacted well but sloshed like a liquid. Kees wants a density setting and heavier motion.
why: Mist that sloshes reads as water; heavy, slow motion sells air and fog.
how: "Two knobs: density (how thick it looks) and heaviness (how heavy it moves). Heaviness spreads a gust over 0.3 s, slows the slump wave and the eddies, and makes wind changes felt over time; mass and drag rise only a little."
purpose: Tune density for the look and heaviness for the feel separately in any game with mist.
kees: it feels like it's still very liquidy, so something like density needs to be able to be adjusted as a parameter and to make it move a little bit heavier ... Because right now it feels more like water
source: Kees 2026-11-14 17:20
settings:
  - name: mist.set{heaviness}
    default: 1
    range: 0..3
    does: how heavy it moves; 0 = the 96b mist exactly (bit-identical)
  - name: mist density (pause row 'Mist density')
    default: 1
    range: 0..2 scale
    does: how thick it looks (extinction)
  - name: KHY_DEMO_MIST_HEAVINESS / KHY_DEMO_MIST_DENSITY
    does: the same for videos
proof: [showcase/rendering/task96d/]
related: [effects/mist-reacts-to-actions-and-wind]
---

## Why it read as liquid

The shallow-water slump wave plus an instant gust kick.

## What heaviness h does

Gust burst over 0.3 s, mass 1+0.1h, slump wave force 1/(1+3h), bank creep 0.03+0.01h, air blur
0.2+0.12h, swirl 1/(1+0.7h), runner eddy beat 1/(1+0.8h), drag 1+0.1h, wind change felt over 0.6h s.

## Measured (one axe swing)

h0: fastest 6.74 m/s at 0.02 s, bank half-life 0.97 s. h1: 3.65 m/s at 0.32 s, half-life 1.87 s, no
back-flow, 75% of the mist moved. A first try with mass 1+0.3h and drag 1+0.35h lost too much reaction
(56% moved): keep mass and drag small, the slowness comes from the burst.

## Soucouyant result (2026-11-14)

Merged at 197ceecf with heaviness 1 as the default; GPU cost stays at
0.26 ms. Waiting for Kees's look.

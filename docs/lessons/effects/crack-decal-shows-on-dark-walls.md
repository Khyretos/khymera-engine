---
id: effects/crack-decal-shows-on-dark-walls
title: "The crack decal has pale chipped edges, so it shows on a dark wall"
area: effects
kind: fix
status: queued
date: 2026-11-25
tasks: [218, 225]
tags: [crack, decal, hammer, wall, visible, dark]
what: "PC batch 34 (CB, zz_hammer): sledgehammer hits 1-4 showed dust but no crack growing. The game places the built-in 'crack' decal each hit, but it drew only thin near-black lines: on a dark red panel in shade they vanished."
why: "Kees: a wall takes a few hits, the crack grows, then it bursts."
how: "Decals.cpp 'crack': a wider dark split with pale chipped edges either side (the material under the surface) and a crushed pale spot at the hit. The pale edge carries it on dark walls, the dark split on light ones. Don't tint it dark (a game's color multiplies the texture)."
purpose: "Every crack decal: walls, glass, ground."
kees: "the crack grows"
source: "Coordinator 2026-11-25 (b34 films); cloud close-up of the hammer hits."
related: [destruction/hammer-cracks-then-bursts]
---

## Lesson

A mark has to read against the darkest surface it lands on: give it a
light part and a dark part, not one colour.

## Proof [theory until the PC film]

Cloud close-up before the change: four hits left only faint black hairlines
under the dust. Judge the new one on the PC film.

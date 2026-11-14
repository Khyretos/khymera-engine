---
id: animation/feet-touch-the-ground
title: "Feet touch the ground, never float above it"
area: animation
kind: direction
status: open
date: 2026-11-14
tasks: [122c, 133h]
tags: [feet, ground, contact, floating, ik]
what: "The walking character looked like it floated above the surface instead of standing on it."
why: "A character that hovers has no weight; Kees has raised floating feet before."
how: "Plant the soles on the ground surface, flush or a hair into it, never above; check what is drawn (the sole mesh), not only the foot bone."
purpose: "Before showing any character on the ground, check the gap between the drawn sole and the surface close up."
kees: "it feels like the character is floating. He is not flat on the surface ... instead of actually touching the ground, or a little bit inside of it to make it seem like they're actually on the ground."
source: Kees 2026-11-14 21:50 UTC; earlier the dungeon floor (133h)
related: [feel/no-clipping, world/place-by-the-part-that-matters]
---

## Lesson

The sole sits on the ground, flush or slightly in it. A visible gap reads
as floating, a deep overlap as clipping; aim between the two.

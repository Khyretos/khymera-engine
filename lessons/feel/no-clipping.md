---
id: feel/no-clipping
title: "Nothing passes through anything: Kees hates clipping"
area: feel
kind: direction
status: standing
date: 2026-11-14
tasks: [rule, 122b, 133h, 134, 137]
tags: [clipping, penetration, hands, cloth, props, feet, contact]
what: Bodies, hands, feet, cloth and props never visibly pass through each other. A tiny gap is fine; a visible overlap is a bug.
why: Clipping is the first thing that makes a game look broken to Kees; he prefers a small gap over any overlap.
how: Contact rules with a small allowed squeeze, grips on real edges, placing pieces by the part that matters, and as-drawn clipping tests (what is drawn, not only what is simulated).
purpose: "Before showing any scene, check it close up for overlaps: hands on props, feet on floors, cloth on bodies, two characters on one spot."
kees: I still see clipping and I hate that
source: Kees 2026-11-08 12:56 (cloth look), repeated for the lantern (122b), dungeon floor (133h), clerks (133i)
related: [animation/hands-stop-at-surfaces, cloth/cloth-comes-to-rest, world/place-by-the-part-that-matters, world/citizens-never-overlap]
---

## Where it came up

- Cloth: shirt seams, sheets falling through sheets, the cape and the curtain (2026-11-07/08).
- 122b: the hand inside the lantern; "a bounding box cannot go through another bounding box unless
  specific requirements or rules are applied."
- 133h: feet and props sunk into the dungeon floor tiles.
- 133i: two shop clerks standing inside each other.

## How to apply

- Draw-only tricks must still pass the as-drawn clipping tests (134: a drawn-gap fix was turned OFF
  because the drawn layers crossed where they fold).
- Between a gap and an overlap, pick the gap (cloth: a rest band of about 0.8 thickness).

---
id: effects/mist-reacts-to-actions-and-wind
title: "Mist reacts: gusts, wakes, wind, and no rings from above"
area: effects
kind: fix
status: merged
date: 2026-11-14
tasks: [96b]
tags: [mist, gust, wake, wind, rings, per pixel, fog, vortex]
what: The ground mist was only a clear area round the player, ignored the axe swing and the wind, and showed concentric rings round the camera from above.
why: Kees wants reactive mist like CS2 smoke; rings read as a rendering bug.
how: The mist map stores the change from a resting pattern, moved shallow-water style (thins and piles, slump rolls the bank back, vortex-street eddies behind movers). Actions fire gusts. The mist is drawn per pixel along the ray instead of in the coarse fog grid, which removed the rings.
purpose: Use mist.gust for every action that should push air (swings, throws, landings, blasts).
kees: The mist, it acts very good ... it looks very good
source: Kees 2026-11-12 11:05; OK 2026-11-14 17:20
settings:
  - name: mist.set{wake, gust, wind, turbulence, swirl, slump}
    range: Lua
    does: how much movers stir it, gust strength, wind response, curl, swirl, how fast the bank rolls back
  - name: mist.gust(origin, dir, strength, radius, spread)
    range: Lua
    does: an action's push
  - name: KKE_DEMO_MIST
    does: the 40 s four-shot proof run in kke_demo, with a FAIL line per shot
proof: [showcase/rendering/task96b/]
related: [effects/reactive-means-visible-motion, effects/mist-moves-heavy-not-like-water, effects/mist-costs-a-quarter-ms]
---

## Tuning that worked

Slump x2 and change-viscosity 0.03 keep wakes about 3 s (slump x6 and 0.1 closed holes in about 1 s).
Strong vorticity confinement (x80) blew up.

## Lesson (tested)

A thin effect averaged over coarse depth slices shows rings, because how much of it lies in front of the
ground jumps where the ground crosses a slice. Draw thin layers per pixel along the ray, and test the
drawing against an exact integral from the camera that showed the fault: the old way missed by more than
0.01, the new one stays within 0.004. Measure a gust by the push it gives (flow speed ahead of the swing),
not by the change over the whole map.

Demo gotcha: taking the axe needs the character facing it (setFacing after a teleport).

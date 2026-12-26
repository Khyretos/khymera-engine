---
id: destruction/a-thrown-stone-is-a-rigid-sphere
title: "A thrown stone is a plain rigid sphere, released from the hand at the throw's fast moment"
area: destruction
kind: fix
status: merged
date: 2026-11-15
tasks: [122g]
tags: [throw, rock, physics, breakable, femfx, reset]
what: "In walk_demo 'throw a stone' played an odd arm movement and no stone flew; Reset left the stones lying."
why: "An action must do what it says: a throw shows a stone leaving the hand and landing, and a reset puts everything back."
how: "The old throw used breakable.ball, which only exists in a FEMFX build: without FEMFX it hit a Lua error and nothing was made. The stone is now a physics.sphere (7.5 cm, density 2400, bounce 0.25) with a Synty rock drawn on it. player.strike('OverhandThrow') plays the UAL2 overhand throw on the arms' layer; the stone follows player.hand('right') until the hand moves forward faster than 3.5 m/s after the draw-back (or 1.1 s), then leaves with 13 m/s toward the aim. The demo keeps the last 12 and Reset removes them with the vases rebuilt, the lantern put back and the brazier put out."
purpose: "Any thrown thing in any demo or game: a rigid body (physics.sphere / box) works in every build; breakable.ball is for FEMFX builds only."
kees: "there is an option to throw a rock, but it does some weird animation. I don't see an actual physical rock being thrown ... when I click to throw a rock and I reset it, the throw rock is not reset as well"
source: Kees 2026-11-15 13:28 UTC, on walk_demo
related: [animation/look-at-what-you-act-on]
---

## Lesson

Make thrown things from rigid bodies, let them go from the hand at the
throw's fastest moment, and make Reset clear everything a player made.

## Proof (cloud, lavapipe)

KHY_OPTION_TOUR=1 KHY_OPTION_START=bell KHY_OPTION_RESETAT=6: the throw at
2.9 s with the wind-up, the vases broken by frame 300 with rubble and the
stone on the ground; at 6 s the log says "walk: reset (stones, vases,
lantern, brazier)" and the scene is as it started.

## Soucouyant result (2026-11-15)

Merged at 370748d2 (task 122g); the build and tests passed on soucouyant, videos pending in /media/development/Software/khymera-engine/showcase/3d-gameplay/task122g/.

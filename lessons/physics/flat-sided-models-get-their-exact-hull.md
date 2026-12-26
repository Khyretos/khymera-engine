---
id: physics/flat-sided-models-get-their-exact-hull
title: "A flat-sided model's fitted collider is its exact hull, and never reaches below it"
area: physics
kind: fix
status: queued
date: 2026-11-26
tasks: [183]
tags: [collider, shape fit, hull, prism, triangle, editor, physics]
what: "Mouse tests on b64: Make collider from mesh on the editor's Triangle (a prism) fitted round tubes. They stuck out past its faces and below it, the ridge stayed bare, and after Play it lay 14 cm up and tilted. The fit only knows rounded or tapered boxes, so a triangle's slopes were filled with cylinders."
why: "A collider people can see should match the model; a thing that hovers and tilts on its own collider looks broken."
how: "khy/ShapeFit: a flat-sided convex mesh (at most 12 face planes and 64 corners, every corner behind every face, and the grid's solid filling its hull) is one exact hull part of its own corners (Frustum::points, prefab \"points\"); a box model its exact box; one plain part that fits (a cylinder, a ball) stays. The search pays for reaching below the model and any part still below is lifted at the end."
purpose: "Ramps, roofs, wedges and tents that collide where they are drawn; any fitted collider stands on the model's own bottom."
source: "Mouse-test thread on b64 [proven, in-editor input] via the coordinator 2026-11-26 13:19. Tests ShapeFit.APrismIsOneExactHullThatNeverReachesBelowIt, ShapeFit.NoFittedPartReachesBelowTheModel, Prefab.AFittedHullPartRoundTripsAsItsCorners."
related: [physics/a-box-is-only-as-good-as-its-fit, physics/level-ramps-exact-hulls]
---

## Lesson

A fitting search only finds the shapes its primitive can make. Before
searching, ask whether the exact answer is cheap: a convex model with a few
flat faces is its own hull, and that is both exact and as cheap to collide as
the search's best. Then keep the hard rule outside the search too (nothing
below the model), because a score only discourages.

## Proof [proven, cloud unit tests; the editor picture is theory]

The editor's own shapes (khy/ShapeMesh, default sizes, 4 parts), before and
after: Triangle 4 parts reaching 17.5 cm below it, coverage 0.94, spill 0.06 ->
one hull of its 6 corners and 5 faces, lowest point 0, coverage 1.0, spill 0,
9 wireframe edges; Cube 1.6 cm below -> its exact box at 0; Sphere 4.7 cm below
-> 0; Cylinder unchanged at 0. Kept: a box is a Box, a cylinder a round part, a
cone a tapered one (the ShapeFit tests).

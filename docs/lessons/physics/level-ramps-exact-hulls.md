---
id: physics/level-ramps-exact-hulls
title: "Level panel ramps and steps collide as themselves, not as their box"
area: physics
kind: fix
status: queued
date: 2026-11-25
tasks: [G45]
tags: [level, blockout, wedge, stairs, cylinder, hull, collision]
what: "blockout.boxes gave a wedge, a cylinder or stairs as the box round it: a ball lay still on top of a ramp, a player walked on air beside a post."
why: "Kees asked for it (lessons gaps G45): things should roll down ramps made in the Level panel."
purpose: "Blockout levels play like the finished level: ramps, round posts and steps behave as they look."
how: "levelCollisionBoxes: stairs give a box per step (exact, cut like boxes); a wedge or a cylinder gives its exact convex hull corners in LevelBox::points (brush frame), passed on by blockout.boxes. Test: a ball dropped on a hull ramp rolls off the low end."
---
Give collision the same shape list the bake draws (brushSolid): one source of truth for what a brush is.
A hull cannot be carved by a box cut without real clipping, so it stays whole and the docs say so.

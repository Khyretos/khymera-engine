---
id: libraries/isometric-tiled-maps-load
title: Isometric Tiled maps load and draw from the top row down
area: libraries
kind: technique
status: queued
date: 2026-11-23
tasks: [F19]
tags: [tiled, 2d]
what: "twod.tiled refused every Tiled map that was not orthogonal, so isometric art could not be used."
why: Isometric levels are common in Tiled and a game should not have to redraw them as flat grids.
how: "A diamond cell sits at ((col - row + h - 1) w/2, (col + row) h/2) in the map picture, its tile stands on the bottom edge, and rows are drawn top first; objects are turned from tileheight units into the same picture."
purpose: Use twod.tiled on an isometric .tmx; it draws only, collision stays on orthogonal layers.
proof: []
---

## What happened

The F19 note said "not yet: isometric Tiled maps".

## The fix

The loader accepts isometric maps; ScriptTwoD builds one quad per cell from the diamond formula and puts objects through the same projection. Test: `khy_tests --gtest_filter='TwoDIsometric.*'`.

## How to check it

Run the test, or load an isometric .tmx with `twod.tiled` and look at the draw order.

## Lesson

A tile taller than its diamond must be anchored on the diamond's bottom edge, or every tall tile sits too high.

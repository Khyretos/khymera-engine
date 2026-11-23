---
id: world/cells-in-front-load-first
title: Streamed cells in front of the camera load before the ones behind it
area: world
kind: technique
status: queued
date: 2026-11-23
tasks: [F78]
tags: [streaming, camera]
what: "Streaming loaded by distance only, so a fast turn showed an empty far cell while a near cell behind the player loaded first."
why: What the player looks at should be in before what they cannot see.
how: "A focus can carry a facing; with lookAhead set, a cell in front has up to lookAhead metres (at most half its distance) taken off its load order, so the cell you stand in still loads first."
purpose: Set lookAhead on world.stream for big worlds; the camera focus faces the camera.
proof: []
---

## What happened

The F78 note asked for the view direction to decide which cell loads first.

## The fix

`WorldStreamer::loadOrder` and `setFocus(id, pos, forward)`. Test: `WorldStreamer.CellsInFrontOfAFocusThatLooksLoadSooner`.

## How to check it

`kke_tests --gtest_filter='WorldStreamer.*'`.

## Lesson

Cap a priority bonus relative to the thing it adjusts (half the distance), or the bonus can put a far cell before the one under your feet.

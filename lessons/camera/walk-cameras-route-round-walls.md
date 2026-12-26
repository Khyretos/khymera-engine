---
id: camera/walk-cameras-route-round-walls
title: A scripted walk goes from doorway to doorway, a body's width off every wall, looking level
area: camera
kind: fix
status: merged
date: 2026-11-16
tasks: [156k]
tags: [camera, clipping, interiors, walk, path, lift, procedural city]
what: "PC run 2026-11-15 21:20 (156j): the inside walk's camera passed through a wall's edge in the lobby and, riding the lift, looked up through the floor slabs (task156k-ev-walk-05.png: a ceiling filling the frame)."
why: "The walk went in a straight line from the street door to the lift, whatever stood between. Its look target was mixed point to point, so riding 12 m up, the look point jumped to the top storey in the first third of the ride: the camera tipped up at the slabs going by."
how: "demos/crowd_demo/src/TownWalk.h: a storey's walls as segments on the floor plan (doorways open, stair and shaft cells solid), walkRoute = the shortest way over the doorways' approach points keeping 0.3 m off every wall (a visibility graph, Lozano-Perez and Wesley 1979), walkKeepClear = the least move out of any wall. insideCamera routes the lobby leg with it, keeps the eye 0.24 m off the walls of the storeys walked, and turns the look between stops' directions level with the eye."
purpose: "Every scripted or follow camera indoors: route it through the plan's doors, guard the eye against the walls, and turn it by direction, not by mixing look points at different heights."
source: "156j PC walk frames; Kees: hates clipping"
settings:
  - name: walk radius
    default: "0.3 m (guard 0.24 m)"
    range: "0.2 - 0.5 m"
    does: "how far the walk's eye stays off a wall"
proof: [showcase/3d-gameplay/task156k/]
related: [world/lifts-open-ride-and-shut, world/buildings-need-circulation]
---

## What happened

Walking from the lobby door to the lift, the camera cut through the corner of a wall; riding up, it
looked at the ceilings passing through the car's open front.

## The fix

`demos/crowd_demo/TownWalk.{h,cpp}` (new), `CrowdDemoModule::insideCamera`. Tests:
tests/test_town_156k.cpp (WalkGoesThroughTheDoorwayNotTheWall, CameraIsKeptOffAWall).

## How to check it

inside-walk.mp4: no frame inside a wall or floor; the log line `inside walk: lobby route N legs` says
whether the lobby needed a way round.

## Lesson

A camera path made of straight lines between named points is only safe in an empty room. Ask the plan.

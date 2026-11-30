---
id: world/lifts-open-ride-and-shut
title: A lift's doors slide open for whoever stands at them, and its car rides with its rider
area: world
kind: fix
status: merged
date: 2026-11-15
tasks: [156j]
tags: [lift, elevator, doors, interiors, procedural city, camera, polygon office, animation]
what: "PC batch 22 (156i): the lift doors never opened, so the interior walk passed through them and spent about 8 s in a dark close-up in the shaft; the car stayed at the foot while the camera rose past it; lift-door.png showed no door (its camera stood on the shaft's side of a wall that faced either way)."
why: "A building you can go up in must work the way a person knows: you call it, the doors open, you step in, they shut, you ride, they open at your floor. Anything else reads as a broken set or as clipping, which Kees hates."
how: "TownDresser takes a lift wall's door parts out of its file (POLYGON Office's '..._Door_L' and '_Door_R'; plain steel leaves inside the wall for the stand-in and the Shopping Plaza wall), so liftDoors(piece, open) places them slid apart along the wall. CrowdDemoModule::updateLifts: the car follows the camera's storey when the camera is in its shaft, but only once every door of the shaft is shut; a storey's doors open while the car stands there and the camera is in front, for 4 s after it arrives (time to step out) and 2 s after someone steps in (they ride soon, and the car waits for shut doors), once the car has stood still 0.5 s (riding past a storey opens nothing); a car within 8 cm of a storey stops level with it. The rider's position is the camera director's eye of the frame (m_shotEye), not app.camera(): a directed camera (the interior walk) leaves app.camera() where it was, and the first cloud run opened no door at all. The walk waits at each door (InsideStop::hold). The car got a lit panel. The cameras take the door's landing side as the one away from the car."
purpose: "Any lift, door or gate a player or a camera goes through: give the moving parts their own models and drive them from the rider's position, never let the camera pass a closed one."
source: "PC batch 22 report (2026-11-15 09:13), showcase/3d-gameplay/task156i/inside-walk.mp4 and lift-door.png"
settings:
  - name: lift door speed
    default: "1.25 (0.8 s from shut to open)"
    range: "0.5 - 3 per second"
    does: how fast the leaves slide
  - name: lift dwell
    default: "4 s after arriving, 2 s after stepping in"
    range: "1 - 6 s"
    does: how long the doors stay open with nobody in front
  - name: lift call distance
    default: 3 m
    range: "1.5 - 5 m"
    does: how near the door (on its landing side, within 1.5 m of eye height) someone must be to keep it open
proof: [showcase/3d-gameplay/task156j/]
related: [world/buildings-need-circulation]
---

## What happened

The 156i interior walk went in at an office's glass door, across the lobby and "into the lift" through
its closed doors; the car stood at the foot of the shaft while the camera rose through the dark shaft.

## The fix

demos/crowd_demo/src/TownDresser.cpp: `kitModel(ElevatorDoor)` keeps the file's door parts aside;
`liftLeaves(set)` makes them models of their own (or two steel leaves in the stand-in's doorway) with
their slide distance; `liftDoors(piece, open, left, right)` places them. The crowd demo spawns them with
each lift wall (CrowdDemoTown.cpp `spawnKit`) and moves them in `updateLifts`; the worlds demo's city
spawns them shut. The interior walk (`KHY_CROWD_VIEW=inside`) holds 1 s at the door, 3.4 s inside the
car and 1.6 s at the top.

## How to check it

`KHY_CROWD_VIEW=inside` video: the doors open before the camera reaches them, shut behind it, the car
rises with the camera (its lit ceiling stays overhead) and the doors open at the top. No frame passes
through a closed leaf.

Cloud log of the walk (lavapipe, stand-ins): `lift: unit 108 storey 0 doors opening at 6.0 s`, `doors shut at 13.0 s`, `car leaves 0.0 m ... (rider in it)`, then `storey 4 doors opening` at the top.

## Lesson

Drive a door from where the frame is really seen from (the director's eye), not from a camera object
a director may bypass. Moving parts get their own models and are driven by whoever uses them; a camera path waits for the
doors it goes through.

## Soucouyant result (2026-11-15)

Merged at 3c435809: lifts follow the director, but the door leaves are not visible yet, leaving an open empty shaft (task 156k). Proof /media/development/Software/khymera-engine/showcase/3d-gameplay/task156j/.

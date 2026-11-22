---
id: world/lift-walls-stand-on-their-doorway
title: A lift wall stands on its doorway, faces its landing; its car has doors of its own
area: world
kind: fix
status: merged
date: 2026-11-16
tasks: [156k]
tags: [lift, elevator, doors, polygon office, interiors, procedural city, camera]
what: "PC run 2026-11-15 21:20 (156j): lift-door.png showed an open, empty shaft and no door leaves; in the walk the camera looked out through the car's open front at the floors going by."
why: "Four things. The interiors were culled by distance from app.camera(), which a camera director leaves behind (the interior walk), so the walk's own lift walls, doors and car could be left out. POLYGON Office's lift wall carries its shaft: (-0.15, 0, -2.50)..(2.65, 3, 0.23), the doors at z 0.04..0.08; centring its thickness on the wall line stood the doorway and its doors 1.1 m out in the landing. Half the lift walls faced the shaft, so that shaft stood in the landing. The still's camera stood 2.2 m out, inside the doors' 3 m call reach, so they had slid open. And the car had no front: riding, you saw the slabs pass."
how: "cullInterior measures from the director's eye (m_shotEye). kitModel(ElevatorDoor) puts the door parts' plane on the line (the front face less 0.12 m without parts) and never turns a lift wall along z; TownLayout::placePlans lays every lift wall from the shaft's cell, so +z faces the landing (tests/test_town_156k.cpp LiftWallsFaceTheirLanding). kitLiftCar has a front: fixed panels either side of a 1.0 m doorway; TownDresser::carDoors places two steel leaves that open with the landing's doors and shut while the car rides (CrowdDemoModule::placeCarDoors, made on the first updateLifts). KKE_CROWD_FREE_EYE=lift stands 3.4 m out, so the still shows the doors shut."
purpose: "Any lift, gate or door set from a pack: find the doorway's plane from the door parts, not the bounds; face the piece by what is behind it; a moving room needs its own doors."
source: "156j PC stills and walk frames (task156k-ev-lift-door.png, -walk-05.png), kke_model_info --parts"
settings:
  - name: car doorway
    default: "0.75 - 1.75 m across the car's front, 2.15 m high"
    range: "fixed by the kit"
    does: "where the car's leaves close"
proof: [showcase/3d-gameplay/task156k/]
related: [world/lifts-open-ride-and-shut]
---

## What happened

The lift still looked into an open shaft; the walk rode up with nothing between the camera and the
passing floors.

## The fix

`CrowdDemoModule::cullInterior` (the director's eye), `demos/crowd_demo/src/TownDresser.cpp` (`kitModel`, `kitLiftCar`, `carDoors`), `TownLayout.cpp`
(`placePlans`), `CrowdDemoTown.cpp` (`updateLifts`, `placeCarDoors`).

## How to check it

lift.mp4 (TEST-156k.md): the landing's doors and the car's open together, shut before it rides, open at
the top. lift-door.png: two shut leaves in the doorway.

## Lesson

A pack's piece can hold more than its name says (a lift wall with its shaft): place it by the part that
matters, and give anything that carries a camera the walls and doors a person would see.

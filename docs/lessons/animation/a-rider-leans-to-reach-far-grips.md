---
id: animation/a-rider-leans-to-reach-far-grips
title: A rider leans forward to far grips, and a bike's hands go to the handlebar ends
area: animation
kind: fix
status: merged
date: 2026-11-28
tasks: [158]
tags: [vehicle, motorbike, rider, hands, handlebar, reach, lean, animation studio]
what: "On a sports bike the rider's hands stopped short of the handlebars, even with the hand points set on the grips."
why: "Kees 2026-11-28: the rider has to hold the grips, and the first guess should be close."
how: "RiderRig turns the three spine bones forward in 2.5 degree steps while a wrist is further than the arm reaches, then turns the neck back so the head stays up. For bikes VehicleModel guesses the hand points from the outer tenth on each side of the handlebar part, not from the part's middle."
purpose: Any bike or vehicle whose grips are low or far ahead of the seat.
settings:
  - name: lean limit
    default: 50 degrees
    range: over spine_01 to spine_03
    does: the most a rider bends toward far grips; it stops earlier when leaning no longer helps
  - name: reach used
    default: 0.97 of the arm
    range: 0.9 to 1
    does: the elbow keeps a slight bend
proof: [tests/test_vehicle_model.cpp]
---

## What happened

The default hand points sat at the middle of the handlebar part, 20 cm low and
13 cm ahead of the real grips on SM_Veh_Motorbike_01. Once set on the grips in
the editor, they were further than the arms reach from an upright back.

## The fix

`engine/src/animation/RiderPose.cpp` (the lean), `engine/src/VehicleModel.cpp`
(`gripsOf`); tests `RiderPose.TheBackLeansToGripsOutOfReach` and
`VehicleModel.ABikesHandsGoToTheEndsOfItsHandlebars`.

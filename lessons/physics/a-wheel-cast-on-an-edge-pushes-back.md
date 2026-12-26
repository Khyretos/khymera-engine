---
id: physics/a-wheel-cast-on-an-edge-pushes-back
title: A big wheel's cylinder cast on a step's edge pushes the vehicle back
area: physics
kind: fix
status: queued
date: 2026-12-21
tasks: ["G697"]
tags: [jolt, vehicle, wheel, suspension, tracks, roller, kerb, step, cast]
what: "KD's roller (8000 kg, its drums the 0.75 m stand-in wheels at its tracks' ends) rocked at a step in front of the test house for 18 s and never touched it (Windows trace on 23ff9c932: the front wheels' contact normal 19 degrees from up, the roller's speed flipping back to +1.45 m/s, the house 0%)."
why: "Jolt pushes a wheel's suspension along the contact's normal (VehicleConstraint.cpp, neg_contact_normal), and a cylinder cast meets a step's edge with that normal tilted back at the wheel: the bigger the wheel, the higher the step it can meet that way. Only the rear pair drove, and its pull lost to that push."
how: "A machine on tracks feels the ground with rays (VehicleDesc::wheelRays, set by describeVehicle for splitTrackedModel parts; JoltWorld uses Jolt's VehicleCollisionTesterRay for it). A ray only meets the step's flat top, so it steps up; the chassis box (from the wheels' middles up) is what meets a wall. A standalone Jolt model with the roller's chassis: cylinders climbed 12 cm and were pushed back 17 to 41 times in 30 s from 15 to 45 cm steps; rays climbed all of them. Tyres stay cylinders (their width meets kerbs as a tyre's does). A/B: KHY_TRACK_RAYS=0; one machine: vehicle.spawn tracks.rays = false."
purpose: "Any vehicle with big wheels or stand-in wheels (tracks, drums, rollers) that must get over steps, kerbs and rubble: check the wheel cast's contact normal at the edge before blaming the engine's pull."
source: HARD tasks thread, G697 round 3, 2026-12-21
---

## What happened

The trace line per half second showed the front wheels moving from the ground onto a static body with a tilted normal
each time the roller slowed and bounced back. The roller never touched the house, so no steady load ever reached it.

## Check

`VehicleModel.ATrackedMachineStepsOntoAStepItsDrumsWouldBePushedBackFrom` drives the roller's chassis at a 20 cm step
the way KD's tests/roller.lua drives it (throttle 0.5 under 3 km/h) and needs it on top of the step, never rocked back.

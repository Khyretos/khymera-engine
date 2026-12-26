---
id: animation/a-short-rise-and-a-sprint-down-go-to-the-clip-legs
title: A run onto a short rise and a sprint down go to the clip legs, not the stair gait
area: animation
kind: fix
status: open
date: 2026-11-29
tasks: [122]
tags: [stairs, stair-gait, sprint, run, jog, regression, walk_demo]
purpose: Running onto a two-step platform keeps the run (no knees down and slide), and sprinting down a flight from a standing start keeps the legs under the body (no fold at the bottom).
what: "b12 on the PC (walk_demo): running onto a two-step platform the knees went down and slid for 0.8 s; sprinting down from a standing start the legs folded under near the bottom. The 27 Nov build was clean."
why: "(1) b12 made every rise up a stepped flight (no jog hand-over going up); a run onto a two-riser platform then stepped two treads at a pace the gait times for a flight, and the body ran on past the feet. (2) The jog hand-over going down was only decided while the gait was off; a standing start at the head of the flight had the gait on already, so 1.8 m/s was stepped down a flight its steps follow at 1.0 m/s and the feet fell behind."
how: "StairGait: up, a jog onto a rise of at most maxJogRisers (2) risers ending on a floor (a tread of jogTopFloor 0.6 m or more) goes to the clip's legs again; a longer flight is still stepped. Down, the hand-over is also decided standing at the head of the flight (both feet on the top floor), and turns the gait off there. The starter's controller keeps a stair's pace while a jog goes down (PlayerBody::onStairs counts jogging down)."
source: walk_demo cloud shots, TOUR=1 START=run and START=stairsdown SPRINT=1, before and after, against the 27 Nov build (bac40b1d0)
---

Measured in the cloud (lavapipe, [theory] until a PC run): the run onto the platform now matches the
27 Nov build frame for frame; the sprint down keeps upright legs down the whole flight at 1.8 m/s
(the stair pace), where b12 knelt at the bottom. The starter's long flight is still stepped at every pace.
Tried and dropped: holding the up pace only with a riser next and longer flat steps (planStep): no visible change.
A leg staying raised standing on the slope at the foot of the stairs was already in the 27 Nov build: not this regression.

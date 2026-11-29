---
id: animation/a-fast-turn-steadies-the-swinging-arms
title: Steadying the arms in a fast turn flipped an arm; the sprint-turn flail is the clips'
area: animation
kind: fix
status: open
date: 2026-11-29
tasks: [122]
tags: [turn, arms, sprint, steady, starter, theory]
purpose: Turning hard while sprinting does not make the arms flail.
what: "Kees on the web demo: turning while holding Shift makes the arms flail."
why: "A sprint turn blends clips whose arms swing wide; at a fast yaw the blend jumps between them and the hands fly out. With every procedural layer off the arms still flew out, so it comes from the clips."
how: "Tried: CharacterIk measures the body's yaw rate; HeldArm::steadyArms steadies the hands against the chest from Steady::turnFrom 120 to turnFull 300 deg/s. Dropped as a default (turnFrom = turnFull = 0, off): it flipped the right arm 88 degrees in a frame on a 180 degree reversal for a small visible gain. Still open: blend the sprint and jog arm swings differently in a turn."
source: "the starter game, a 180 degree sprint reversal and a 150 deg/s circle (scratch repro)"
---

The turn rate comes from the yaw of the body's forward in the world, smoothed at 12/s, so a single
frame's snap does not steady the arms. Failure recorded (Kees: fail 100 times to succeed once). Test that caught it:
AnimationWeight.PlantedFeetStayPutOnAWalkStopTurnAndRun (on.added 7 pops, upperarm_r 68-88 degrees at 7.2 s).
Even with the inertia, turn-order and body-limit layers off the arms fly out in the reversal: the clips do it.

---
id: animation/a-fast-turn-steadies-the-swinging-arms
title: A fast turn steadies the clip's swinging arms against the chest
area: animation
kind: fix
status: open
date: 2026-11-29
tasks: [122]
tags: [turn, arms, sprint, steady, starter, theory]
purpose: Turning hard while sprinting does not make the arms flail.
what: "Kees on the web demo: turning while holding Shift makes the arms flail."
why: "A sprint turn blends clips whose arms swing wide; at a fast yaw the blend jumps between them and the hands fly out. With every procedural layer off the arms still flew out, so it comes from the clips."
how: "CharacterIk measures the body's yaw rate (smoothed); HeldArm::steadyArms steadies the hands against the chest from Steady::turnFrom (120 deg/s) to full at turnFull (300 deg/s), weightless (nothing held). [theory]: small visible change in the cloud frames, to be checked on the PC."
source: "the starter game, a 180 degree sprint reversal and a 150 deg/s circle (scratch repro)"
---

The turn rate comes from the yaw of the body's forward in the world, smoothed at 12/s, so a single
frame's snap does not steady the arms. A circle at 150 deg/s keeps most of its swing; a reversal
(about 400 deg/s) holds the hands near the chest. Test: the 180 degree sprint reversal frames in
the scratch repro (turn mode); the visual change is small, so the PC check decides.

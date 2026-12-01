---
id: camera/the-camera-height-rides-a-gimbal
title: "The follow camera's height rides a gimbal: steps are one smooth rise"
area: camera
kind: fix
status: open
date: 2026-12-01
tasks: [243]
tags: [camera, follow camera, stairs, smoothing, spring, third person, tour]
what: "Kees 2026-11-30: gimbal the camera, smooth out the camera following the character on stairs. The capsule climbs a flight in bursts (a step-up is 5-8 cm in one frame), and the camera followed the height as fast as the walk, so the view bobbed once a step."
why: "The third person rig smoothed its focus with one exponential lag on all three axes (14/s: a 20 cm step shown over about 0.07 s); the walking tour's shots looked straight at the body's height."
how: "CameraRig::Settings::verticalSmoothing (0.25 s) and verticalMaxTrail (0.6 m): the height follows a critically damped spring (the closed form of Game Programming Gems 4, 1.10, as Unity's SmoothDamp), the across lag stays; never more than verticalMaxTrail behind (a fall, a jump keep the body in view). The walk demo's tour does the same in Lua (CAMSMOOTH=0 shows it as before, CAMTRACE=1 logs the look point). Test: CameraRig.HeightFollowsStepsSmoothlyWithoutOvershoot (a run up nine 20 cm steps never shows more than 5 cm in a frame, settles exactly)."
purpose: "Up stairs, slopes and bumps the view glides like a gimbal-held camera while the body steps."
settings:
  - name: "CameraRig::Settings::verticalSmoothing / verticalMaxTrail"
    does: "Seconds the height takes to catch up (0 = with the across lag), and the most it trails."
proof: [engine/src/CameraRig.cpp, engine/include/khy/CameraRig.h, tests/test_camera_rig.cpp, demos/walk_demo/scripts/walk.lua]
source: "Game Programming Gems 4, 1.10 'Critically Damped Ease-In/Ease-Out Smoothing' (Lowe), idea only; Cinemachine's per-axis damping (docs.unity3d.com), idea only"
related: [physics/a-step-up-keeps-the-walking-speed, camera/walk-cameras-route-round-walls]
---

[theory] until a PC run. The spring only takes the height: the across lag keeps its 14/s, so turning and walking feel as before. A spring rather than a slower exponential: the exponential starts its catch-up at full speed (a jolt at each step), the spring starts and ends at rest. The trail limit sets the spring's speed to what it moved, so it never snaps back.

Stairs proof (cloud 640x360, CAMTRACE=1): the look point's jolt up the flights 13.04 to 0.41 mm RMS, its largest move in a frame 225 to 15.9 mm.

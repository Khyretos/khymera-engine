---
id: camera/chase-camera-fans-its-ray
title: "The chase camera casts a fan of rays round its arm, not one"
area: camera
kind: fix
status: queued
date: 2026-11-25
tasks: [218, 225]
tags: [camera, chase, third person, spring arm, collision, pole, crack, rubble, breach]
what: "Chaos Buddies batch 29 and 33: the chase camera went through thin poles and into the cracked pieces round a breach (b33 film about 170 s: two frames inside the wall). Its spring arm cast one ray from the pivot: it passed beside a pole or through a crack between pieces, and the camera's near plane then showed their insides."
why: "Kees: never see through walls; the camera is shared by every game (khy::CameraRig)."
how: "CameraRig third person: besides the middle ray, Settings::probeRays (6) rays from the pivot that open to probeRadius at the arm's end; each one's hit counts by how far it gets along the arm, and the arm stops 0.5 x probeRadius before the nearest. From the pivot, never from beside it: a ray starting inside a wall the character leans on would pull the arm in for nothing. Held shots (camera.hold, CB's chase proof and knock-out camera) get the same test from Lua: camera.clear(head, eye) returns the safe eye (CameraRig::clearArm)."
purpose: "Every follow, chase or over-the-shoulder camera."
kees: "never see through walls"
source: "Bug from CB batch 29 and the b33 film (list thread 2026-11-25). Tests CameraRig.ThinPolesBesideTheArmStopItToo and ClearArmStopsAHeldShotAtThePoleToo."
settings:
  - name: CameraRig::Settings probeRays / probeRadius
    default: "6 / 0.2"
    range: "0-16 / m"
    does: rays round the arm besides the middle one (0 = one ray), and how wide the fan opens at the arm's end
related: [camera/cameras-look-through-fences, camera/walk-cameras-route-round-walls]
---

## Lesson

A camera is not a point: its near plane is a small window, so a single ray
lets it slide past what stands just beside the line. Cast a thin fan from
the pivot instead, and stop the arm before whichever ray hits first.

## Proof [theory until the PC film]

Test: a pole 5 cm thick, 12 cm off the arm, 2 m behind: one ray keeps the
full 3.5 m arm (behind the pole); the fan stops the camera in front of it.

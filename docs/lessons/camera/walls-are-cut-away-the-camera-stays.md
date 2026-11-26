---
id: camera/walls-are-cut-away-the-camera-stays
title: "The camera stays put: what is in the way is cut away round the player"
area: camera
kind: direction
status: queued
date: 2026-11-26
tasks: [225]
tags: [camera, third person, cutout, see-through, wall, split screen, vehicle, ship, CameraRig]
what: "Kees 2026-11-25 23:21 (PC MVP47: the chase camera pulled in, lifted and swung until it looked straight down): the camera never moves on its own. MVP50 turned CameraRig avoidWalls off and added a see-through circle round the player, but only CB, KD and the starter game set it; every other CameraRig game kept walls in the way."
why: "Kees: \"the camera should not be physical, you want to see the player at all times\" and \"it should never move on its own ... make the wall invisible or draw a circle around the player\"."
how: "After its rig update every game writes the rig's circle into the lighting for that player: app.lighting().cutouts[player] = rig.cutout() (CameraRig::Cutout is Lighting::CameraCutout). Application clears the circles before each frame's update, so a rig that stops (a menu, a crane cab, a top-down view) leaves no hole behind. Split screen uses one slot per player; each view's lighting block takes the circle nearest its camera. When the player is a ride (a car, the plane, a ship) the circle's point moves toward the camera by the ride's half length, so the ride itself is never cut. The cut is in every lit opaque surface shader, GL tier too (cube, glow, model, model_toon, cloth: the GL variants compile the same files with KKE_GL_TIER)."
purpose: "Every follow, chase or over-the-shoulder camera, in every game."
kees: "it should never move on its own ... make the wall invisible or draw a circle around the player"
source: "Coordinator 2026-11-25 23:51 (on CB MVP50). Test CameraRig.ItsCutoutGoesIntoTheLightingAndEachViewGetsItsOwnPlayers."
settings:
  - name: CameraRig::Settings cutoutRadius
    default: "0.9"
    range: "0-3 m"
    does: how wide the see-through circle is at the player (0 = none)
related: [camera/chase-camera-fans-its-ray, camera/cameras-look-through-fences]
---

## Lesson

Do not move the camera to get past a wall; cut the wall instead. One line
after the rig update hands the rig's circle to the lighting, and the shaders
discard what is between the camera and the player inside it, with a dithered
rim. Clear the circles every frame so a stopped rig cannot leave a hole, and
when the player is a vehicle, start the circle at its back end, not its middle,
or the vehicle cuts itself.

## Proof [theory until the PC run]

Unit test only (the block carries each view's own player's circle; cleared
means none). No frames looked at yet for these games.

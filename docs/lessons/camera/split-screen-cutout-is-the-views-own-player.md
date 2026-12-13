---
id: camera/split-screen-cutout-is-the-views-own-player
title: "Split screen views cut out walls for the nearest player, not their own"
area: camera
kind: fix
status: queued
date: 2026-12-13
tasks: [G614]
tags: [camera, split-screen, see-through, rendering]
what: "In split screen each view's lighting block took the camera cutout of whichever player stood nearest that view's camera, so a friend near your camera got the see-through hole in your view and your own walls stayed solid."
why: "Lighting::cutouts had no owner per view; composeShared and the camera fade picked by distance."
how: "Application::View::cutout names the view's player (LocalPlayersModule sets it from PlayerModule::inputPlayer). Lighting::viewCutout(eye, own) picks the own one when set, else the nearest; LightingBuffer::setCutout carries it per view, ModelModule::updateCameraFade gets view 0's."
purpose: "Each player always sees themselves through their own walls, however the players stand."
---
Proof: test CameraRig.ItsCutoutGoesIntoTheLightingAndEachViewGetsItsOwnPlayers (player two at player one's camera)
and 2- and 4-view shots before/after on the same build.

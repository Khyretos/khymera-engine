---
id: world/a-2d-camera-stays-inside-the-level
title: "A 2D camera stays inside the level whatever the window's shape"
area: world
kind: fix
status: queued
date: 2026-12-06
tasks: [G252]
tags: [2d, camera, twod, bounds, window, cave]
what: "Kees's demo review: the 2D Cave looked bugged. Its script kept the camera 8 units from the level's ends, right for a 4:3 window; a 16:9 one is 21.3 units wide, so the view showed the empty void past the left wall."
why: "A clamp written in a script for one window shape. The view's width follows the window, so only the engine knows how far the camera may go."
how: "twod.bounds(minX, minY, maxX, maxY) keeps the view inside a box of the world (ScriptTwoD::boundedCamera): the camera stops where the view would show past an edge, a view bigger than the box is centred. The cave calls twod.bounds(0, 0, level.width, level.height) and follows the hero freely; it also got its exit: a lit door, E, a win screen."
purpose: "No 2D game shows what lies past its level's edges, on any window or phone."
---
Test: ScriptTwoD.BoundsKeepTheViewInsideTheLevelForAnyWindow.
Cloud shots (1024x576): before, a blue void left of the cave's wall; after, the wall at the screen's edge, the door prompt and the win screen.
The hero did not get stuck: a probe showed him walking the hills and turning at the crates every few seconds. Not yet seen on the PC.

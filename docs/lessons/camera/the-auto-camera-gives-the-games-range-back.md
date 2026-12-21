---
id: camera/the-auto-camera-gives-the-games-range-back
title: "The auto camera gives the game its own draw range back when the game takes the camera"
area: camera
kind: fix
status: queued
date: 2026-12-21
tasks: [G899]
tags: [camera, scenes, editor, draw-range]
what: "After KD's town was moved into a scene file, the plain game drew 2,646 m instead of the 900 m it asks for (balance.json viewRange, look.lua camera.range), so a mountain stood behind the street. autoFrameCamera raised the far plane to frame the whole scene at the start and never put it back once the game's own camera took over."
why: "G899 step 7, BUILD on 451b063b5: street right, speed the same, draw range 900 m before and 2,646 m with the scene."
how: "khy::AutoCameraRange keeps the game's range from before the raise and the one the auto camera set. When the game moves the camera, the far plane goes back to the game's range unless the game set another one itself since. ScriptModule keeps one as m_autoCameraRange."
purpose: "A scene file looks and draws the same as the script-built level: the auto camera only borrows the range while it frames the scene."
proof: [engine/include/khy/AutoCameraRange.h, engine/src/modules/ScriptPrefabBodies.cpp, tests/test_auto_camera_range.cpp]
source: "EDITOR, G899 step 7 on b1ff88cf5"
---

## How to check it

`khy_tests --gtest_filter=AutoCameraRange.*`. By hand: a game that calls `camera.range(900)` and has two copies 1,200 m
apart reads about 2,462 m while it is framed whole, and 900 again once a player copy with Follow camera comes in
(before this fix it stayed at 2,462). On a PC: proof-recipe.md "G899 step 7 round 2".

## The lesson

A helper that changes a setting for its own purpose must give it back when it hands over. The auto camera already let
go of the camera's place when the game moved it, but the range it had raised looked like the game's own, so it stayed.
Keep what was there before the change, and give it back unless the owner has changed it since.

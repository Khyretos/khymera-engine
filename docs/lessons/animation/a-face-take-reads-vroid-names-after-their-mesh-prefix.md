---
id: animation/a-face-take-reads-vroid-names-after-their-mesh-prefix
title: "A face take finds a VRoid face's shapes under their mesh and material prefix"
area: animation
kind: fix
status: queued
date: 2026-12-21
tasks: [G893]
tags: [animation, face, capture, vroid, blendshapes]
what: "models.faceClip refused the VRoid sample with 'the model has no blend shape a face take can move': its shapes are named Face.M_F00_000_00_Fcl_MTH_A, and guessFaceRetarget only knew the bare Fcl_ names, so no take could ever drive the only face in the repo."
why: "G893 proof: a take driving a character's face. Making it provable from a recorded clip showed the take never reached her face."
how: "guessFaceRetarget also indexes each name from its 'fcl' part on, as FaceRig::bind already did. Tests FaceCapture.GuessFindsTheShapesUnderTheRigsOwnNames (prefixed names) and Vrm.AFaceTakeFindsTheSamplesOwnShapes (the real file)."
purpose: "One rule for reading a model's shape names, shared by every reader of them."
proof: [engine/src/FaceCapture.cpp, tests/test_face_capture.cpp, tests/test_vrm.cpp]
source: "EDITOR, G893 round 2, 21 Dec"
---

## How to check it

`khy_tests --gtest_filter=FaceCapture.*:Vrm.*` passes. `python3 tools/face/film_face_take.py --selftest --bin <copy of bin> --out <dir>` runs clean (before the fix the game stopped with "the model has no blend shape a face take can move").

## The lesson

Test a name matcher on the real file's names, not on the names the docs show: the sample's spelling had a prefix the test never had.

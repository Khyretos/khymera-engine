---
id: animation/a-webcam-take-becomes-a-bvh-clip-with-the-engines-bone-names
title: "A webcam take becomes a BVH clip with the engine's bone names, body, hands and fingers"
area: animation
kind: fix
status: queued
date: 2026-12-21
tasks: [G995]
tags: [mocap, bvh, mediapipe, capture, retarget, tools]
what: "Kees wanted to record small captures at his desk, face and body with fingers, to show a pose. Only the face had a tool. tools/body/capture_body.py turns MediaPipe pose and hand points into a BVH clip named with the engine's own bones. tools/capture/record.py records from the webcam (mirrored preview, countdown) and runs the face and body tools."
why: "G995 (Kees 21 Dec 08:44Z: mini motion capture with the camera, face and also body and fingers, then simple tests)."
how: "Each bone points along its two points and turns about that line by a second line (the bend, the palm, heel to toe); a straight limb turns the least way. The spine and neck share the turn between hips, shoulders and head. Hands go to the nearest wrist in the picture. The frame numbers are written in the file's depth-first joint order."
purpose: "A pose shown to the webcam plays on any character in the engine (models.retarget), with no suit and nothing paid."
proof: [tools/body/capture_body.py, tools/capture/record.py, tests/test_mocap.cpp, tests/data/capture_body_selftest.bvh]
source: "EDITOR, G995 on b1ff88cf5"
---

## How to check it

`python3 tools/body/capture_body.py --selftest -o /tmp/t.bvh` (a made-up motion solved back, every point within 5 mm,
and a hand held at an angle with --hands-only) and `khy_tests --gtest_filter=Bvh.ABodyCaptureGoesOntoAUbcBody*`. With
a webcam: proof-recipe.md "G995 capture tools".

## The lesson

A BVH frame's numbers follow the joints in the order the file lists them, depth first, not the order a program keeps
its bones in. The tool's own reader read them back in its own order, so its self-test passed while the engine put a
raised right arm into a sideways swing. A writer's test must read the file as any other reader does, here by the names
in the file, and the clip must be checked on a real character as well. A second one: holding the last seen turn for a
point the camera can't see froze a hidden arm for good. MediaPipe's guess for a hidden point is better than an old
pose.

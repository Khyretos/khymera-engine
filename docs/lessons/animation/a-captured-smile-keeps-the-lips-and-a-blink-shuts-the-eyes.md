---
id: animation/a-captured-smile-keeps-the-lips-and-a-blink-shuts-the-eyes
title: "A captured smile keeps the lips closed on VRoid, and a captured blink shuts the eyes"
area: animation
kind: fix
status: queued
date: 2026-12-21
tasks: [G893]
tags: [face, capture, mediapipe, vroid, blink, smile]
what: "Kees's real face take on the VRoid sample (BUILD on b6f744455): a closed-lip smile opened her mouth wide at 11.4 s, and blinks closed her eyes only about halfway. The smile drove Fcl_MTH_Joy, which drops the lower lip 1.64 times as far as Fcl_MTH_A. MediaPipe scored the shut eyes 0.76-0.86, and smoothing took a quick blink's peak down further, to about 0.6-0.7."
why: "G893 round 3."
how: "The smile drives Fcl_MTH_Fun (a closed smile that lifts the lower lip) first; Joy only for a rig without it. A MediaPipe take's blink scores are spread when read (0.2 open, 0.65 shut, eased). The morphs a blink drives are smoothed a quarter as long. The film tool takes its shut-mouth picture at a moment without a smile, and pictures the shut and open eyes."
purpose: "A smile, a blink and a talking mouth on the character look like the face that was recorded."
proof: [engine/src/FaceCapture.cpp, tests/test_face_capture.cpp, tools/face/film_face_take.py]
source: "EDITOR, G893 round 3 on b6f744455"
---

## How to check it

`khy_tests --gtest_filter=FaceCapture.*` (ASmileKeepsTheLipsAndABlinkShutsTheEyes). On the PC: proof-recipe.md "G893
round 3", the same take filmed again: closed eyes at the blink, a closed smile at 11.4 s.

## The lesson

Pick a target shape by what it does to the mesh, not by its name. "Joy" sounds like a smile, but it is VRoid's open,
laughing mouth; measuring how far each shape moves the lower lip showed this at once. A capture's scores also need
checking against a real face: a model that never scores a shut eye above 0.86 needs its range spread, and smoothing
made for jitter must not flatten a motion that lasts a tenth of a second.

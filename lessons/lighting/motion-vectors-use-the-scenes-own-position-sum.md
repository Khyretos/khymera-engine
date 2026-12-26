---
id: lighting/motion-vectors-use-the-scenes-own-position-sum
title: "A walking character tore into fragments under FSR 2 and 3"
area: lighting
kind: fix
status: queued
date: 2026-12-13
tasks: [G675]
tags: [rendering, upscaler, fsr, motion vectors, skinning, models]
what: "A mannequin walking (clip plus models.move) drew in torn pieces with the temporal upscalers (FSR 3.1 and FSR 2) and whole with FSR 1. It was worse the more it moved."
why: "The per-object motion pass is depth-tested (LESS_OR_EQUAL) against the scene's depth. It computed (viewProj*model)*position while model.vert computes viewProj*(model*position). The rounding differed, a share of the pixels failed the test and kept the camera's motion, and FSR reused the wrong history there."
how: "motion_objects.vert takes the model matrix and the jittered viewProj apart and does the scene's own sum. Both shaders declare invariant gl_Position. The push is 208 bytes; devices under that keep the camera's motion, as before."
purpose: "Moving, animated characters stay whole and sharp under the temporal upscalers."
---
Proof: Chaos Buddies, the G158 mannequin walking with the Cast arms on layer 1, FSR 3.1 at 0.75 scale (cloud). Frames 80/150/220 are torn before and whole after. Before used the same binary with the old shaders. Narrowed down first: FSR 1 was whole, and turning off the see-through changed nothing. Test ShaderInfo.MotionVectorsLandOnTheSceneDepth.

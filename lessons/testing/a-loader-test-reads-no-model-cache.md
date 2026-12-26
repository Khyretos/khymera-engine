---
id: testing/a-loader-test-reads-no-model-cache
title: "A test of the model loader parses the file itself, never the model cache"
area: testing
kind: fix
status: queued
date: 2026-12-06
tasks: [rule]
tags: [tests, model-cache, fbx, floats]
what: "ModelAsset.NoAnimationsLoadsTheSameMeshAndSkeleton failed on the PC with n76: boundsMin one float step apart between the load with clips and the one without; the cloud passed."
why: "Each load has its own cache key (the options differ), and the PC's cache held one of the two from another build (Debug beside Release share the user cache): the rest-pose skinning that makes the bounds rounds differently there. Vertex positions are copied, not computed, so they matched."
how: "The test sets KHY_MODEL_CACHE=0 for its two loads (tests/TestEnv.h ScopedEnv), so both are parsed by the build under test."
purpose: "Any test that compares two loads of a file: turn the model cache off or point it at a fresh folder."
---
The cache itself is fine for games: one float step in a bound changes nothing a player sees.

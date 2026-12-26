---
id: platforms/hair-is-drawn-on-the-gl-tier-from-cpu-ribbons
title: "Hair is drawn on the GL tier from ribbons the CPU builds"
area: platforms
kind: fix
status: queued
date: 2026-12-15
tasks: [G820]
tags: [hair, opengl, gl-tier, fallback]
what: "jiggle_demo on OpenGL showed a bald head with the log saying box braids were loaded: HairRenderer skipped the GL tier on purpose, as its points are built by a compute shader."
why: "The GL tier has no compute shaders and no storage buffers, so HairRenderer made nothing there. Two GL push-range patches could not help: nothing was ever drawn."
how: "On the GL tier HairRenderer keeps the guides from update() and, in draw(), builds the hairs with HairStrands::ribbons (the CPU copy of the same curve). It draws them with DynamicMeshRenderer: glRibbonLook turns each normal across the ribbon, darkens the roots, clears uv (glow). No hair shadow there. Test Hair.GlTierRibbonsFaceTheCameraWithNoGlow. [theory: not built]"
purpose: "A feature with no path on a tier gets a CPU fallback, not silence, so a game looks the same on every machine."
proof: [engine/src/HairRenderer.cpp, tests/test_hair.cpp]
source: "Windows G262 run 9f0c6592f (HD 4600, GL)"
related: []
---

## How to check it

jiggle_demo with KHY_RENDERER=gl and KHY_JIGGLE_HAIR="box braids": she has braids, as on Vulkan. Log the frame time with and without hair on the HD 4600.

## Lesson

Before tuning a GL fault, check that the feature has a GL path at all.

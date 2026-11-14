---
id: effects/see-through-surfaces-and-screen-passes
title: Contact shadows run before see-through surfaces draw
area: effects
kind: fix
status: merged
date: 2026-11-14
tasks: [147, 147b]
tags: [water, contact shadows, depth, transparent, speckles, nan, black dots]
what: Dark speckled marks ran along the back wall of the water scene; later dark dots along the tank lip and a grainy surface close up (147b).
why: Speckles and dots read as broken rendering.
how: "147: run passes that mean 'what blocks light' (contact shadows) on the solid scene's depth, before the see-through water writes depth. 147b: a shader that builds a direction from neighbouring pixels gets a safe fallback for a lonely pixel (no NaN)."
purpose: "Any see-through surface (water, glass) in a game: check screen-space passes that run after it."
source: 140 thread 2026-11-13 22:25; 147 PC run 2026-11-14 03:56
proof: [showcase/rendering/task147/, showcase/rendering/task147b/]
---

## Lesson 147 (tested)

A see-through surface that writes depth turns into an invisible "solid" for every screen-space pass that
runs after it. The quickest proof was to draw the suspect flat green: the artefact stayed, so it came from
a later pass, not from the water's own shading. Cost +0.03 ms GPU.

## Lesson 147b (tested, queued)

When a shader builds a direction from neighbouring pixels, the single lonely pixel is the case that
breaks: cross a vector with itself, normalise zero, get NaN, and NaN shows as black. Give every such pixel
a safe fallback. To find where grain comes from, swap one ingredient for a constant (here a flat normal):
if the grain goes, you've found its source.

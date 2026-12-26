---
id: performance/vrs-leaves-blended-and-see-through-draws-alone
title: "Variable-rate shading leaves blended and see-through draws at full rate"
area: performance
kind: fix
status: queued
date: 2026-11-28
tasks: [G148]
tags: [vrs, shading rate, amd, windows, transparency, see-through, blocks]
what: "On a friend's AMD Windows PC, Kreative Destruction showed 8x8 blocks; switching Variable-rate shading off fixed it. Only model shaders were marked full rate; every other blended or stencil pipeline (particles, smoke, grid, UI, glow, fades) took the coarse rate from the rate image."
why: "A coarse tile on something see-through repeats one colour over 2x2 or 4x4 pixels of a soft edge or a gradient, which reads as blocks (8x8 is AMD's tile). Opaque surfaces hide it, blended ones show it."
how: "rhi::needsFullRate(desc): a pipeline that asks for it, blends or tests stencil is built with KEEP, KEEP at 1x1 (VulkanGraphicsPipeline), whatever the rate image says. Opaque draws still follow the rate image. VRS stays off unless the game (render.shadingRate) or the player (graphics.shadingRate) turns it on, as UE5 ships its adaptive VRS off."
purpose: "Every pipeline made through the RHI; no game needs to mark its blended pipelines by hand."
kees: "yes that was the setting that fixed it"
source: "Kees 2026-11-28 22:36 via the coordinator (G148); UE5 r.VRS.ContrastAdaptiveShading default 0: https://dev.epicgames.com/documentation/en-us/unreal-engine/variable-rate-shading-in-unreal-engine"
settings:
  - name: graphics.shadingRate
    default: "game"
    range: game, off, foveated, adaptive, both
    does: the player's choice; "game" follows render.shadingRate, which is off unless the game asks
related: [performance/variable-rate-shading]
---

## Lesson

Coarse shading is for opaque surfaces. Anything that blends or cuts through
(stencil see-through) stays at one shade per pixel; decide that from the
pipeline's state, not from a flag each caller must remember.

## Proof

tests/test_shading_rate.cpp SeeThroughAndBlendedDrawsStayFullRate. [theory]
until the friend's AMD PC runs a build with VRS on and shows no blocks.

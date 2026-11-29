---
id: performance/shadow-casters-sized-to-the-cascade
title: Draw a shadow caster only where it covers a texel, and keep the far cascade
area: performance
kind: fix
status: queued
date: 2026-11-23
tasks: [PF6, PF8]
tags: [shadows, cascades, hair, culling, sun shadows, frame time]
what: Sun shadows cost 7.29 ms in biomes and 5.13 ms in cloth_hair; every caster went into all four cascades every frame.
why: The far cascades cover the most ground at the fewest texels a metre, so most of what they draw is a speck or the same as last frame.
how: "Casters under one texel of radius skip a cascade (hair under 8 texels across), and graphics.shadowCacheFrames keeps the far cascade for up to N frames."
purpose: Size shadow work to what the cascade can show; KHY_SHADOW_MIN_TEXELS=0 and KHY_SHADOW_CACHE=1 give the old picture for A/B.
source: job sheets TEST-PF8-shadow-cache, TEST-PF6-shadow-casters
---

## Lesson (cloud-tested; PC numbers pending)

A caster's size in texels, not in metres, decides whether it is worth drawing: the same cup is 40 texels in
the nearest cascade and a tenth of one in the farthest. The test is one division per cascade
(`ShadowMap::texelsPerMetre`) and one length per caster, on both the CPU path and the GPU culler, so the two
paths keep drawing the same picture. Hair has its own, stricter limit, because the head's mesh already casts
the blob.

The far cascade changes least from frame to frame, so it can be kept: the pass loads the atlas, clears only
the nearer tiles and redraws those. Any change of sun, view count or atlas size, or a far sphere that moved
more than 10% of its radius, draws it again.

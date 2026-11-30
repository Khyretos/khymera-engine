---
id: performance/virtual-texturing-terrain
title: Virtual texturing a layered terrain
area: performance
kind: technique
status: merged
date: 2026-11-01
tasks: [F09]
tags: [virtual texturing, terrain]
what: A layered terrain drawn through a virtual texture.
why: Many layers at the cost of one.
how: See the body (tests/test_virtual_texture.cpp).
source: thread lesson file lessons/virtual-texturing-terrain.md
---

## The lesson as written by its thread

Tested 1 Nov 2026 on khymera-engine (branch claude/virtual-texturing): tests/test_virtual_texture.cpp
(7 tests) and cookbook runs with a 1024 m terrain (project files: f09-virtual-texturing/).

### The idea (Sean Barrett's sparse virtual textures; Wicked Engine's terrain, MIT)
A terrain shader that blends 4 layers, triplanar, with detiling does up to 24 texture reads
a pixel, every frame. Instead, blend once into one huge texture over the whole terrain and
read that. The huge texture never exists whole: it is cut into 128 px pages, and only the
pages the screen needs are made, into a fixed atlas (the page cache).

1. Page table: a small integer texture with one level per mip. Each entry says which atlas
   slot holds that page, or, while it is missing, the slot of the finest page above it.
   Keep that true on the CPU when a page arrives or leaves (walk the subtree, stop where a
   finer page owns it), and upload only the rectangle that changed.
2. Feedback: the shader works out the mip from the uv derivatives and sets one bit per page
   (one pixel in 16 writes, a different one each frame). The CPU reads it two frames later,
   adds each page's parents, and makes the missing ones coarse first.
3. The atlas pages have a 4 px border, so bilinear never bleeds into the next page.
   Trilinear = two lookups (mip and mip + 1), mixed.
4. Making a page: one instanced quad per page into the atlas, running the same blend
   function as the live shader with height and normal from the height field.

### Policy
- Evict the least recently wanted page, but never one wanted in the last 8 reads (a
  sliver of a page can miss a 1-in-16 read) and never the top page.
- When nothing can be evicted, raise a mip bias for the whole texture after 8 such frames;
  lower it again after 120 calm frames. Thrashing looks worse than slightly soft.
- Painting or sculpting marks the touched pages stale; they are made again when next
  wanted, the old page showing until then.

### Gotchas
- Share the blend code in an include, but keep the old shader's exact instructions:
  swapping texture() for textureGrad() moved height-blend edges by a pixel on lavapipe.
  Use a #define so only the new shaders take the explicit gradients.
- Anything sampled in a branch needs explicit gradients (textureGrad / textureLod / texelFetch).
- A top-down texture stretches on cliffs: keep the live triplanar blend above a steepness.
- Integer page tables need a nearest sampler (usampler2D + texelFetch).
- Make it a mode beside the old way, with a player on/off and a cache size.

### Round 3 lesson (tested 2026-11-01, RX 9070 XT)
Measure where the cost is before optimising. Going to 4x the cache pages and BC3
compression (a quarter of the bytes read) changed nothing, and halving the texture
reads saved about 0.03 ms. So the VT shader's cost on a fast GPU is its fixed
per-pixel work (derivatives, the lod, the page-table decode, the feedback branch),
not bandwidth or misses. VT pays off only when the live material costs more than
that fixed work: many layers, normal maps, decals, or a weak GPU (Steam Deck).

From the thread lesson file lessons/virtual-texturing-terrain.md.

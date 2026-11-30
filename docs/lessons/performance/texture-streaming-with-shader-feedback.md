---
id: performance/texture-streaming-with-shader-feedback
title: Texture streaming driven by shader feedback
area: performance
kind: technique
status: merged
date: 2026-11-01
tasks: [F61]
tags: [textures, streaming, memory]
what: Textures stream by what the shaders actually sample.
why: Big worlds within memory.
how: See the body (tests/test_texture_streaming.cpp).
source: thread lesson file lessons/texture-streaming-with-shader-feedback.md
---

## The lesson as written by its thread

Tested 1 Nov 2026 on khymera-engine (branch claude/texture-streaming): tests/test_texture_streaming.cpp
(6 tests including the settings test), plus a khy_demo run with a 2048 px plane seen far, near and
far again (project files: f61-texture-streaming/).

### The idea (from Wicked Engine, MIT)
Don't guess which mips a texture needs from its distance. Let the pixel shader tell you.
1. Each material gets a slot number, which goes in a push constant.
2. The shader turns the UV derivatives into "the resolution I need here":
   lod = log2(texels per pixel) at a pretend 65536 px width, resolution = 65536 >> lod.
   It ORs one bit for that resolution into the slot (atomicOr). Only one pixel in 16 writes,
   which keeps the atomics cheap.
3. Each frame: copy the buffer to a readback buffer (one per frame in flight), then clear it.
   Read it on the CPU once that frame's fence has passed, about two frames later.
4. The highest bit set is what the screen wanted.

### The policy
- Always keep a "tail": the small mips that fit in 64 KB (128 px for a BC7 2048 px texture).
  Then something is always there to draw.
- In: jump straight to the wanted level. Loading one level per frame looks slow.
- Out: wait until nothing has wanted the current size for 255 decisions, or for 4 when memory is
  short (past 80% of the VMA heap budget, or past the player's cap). This stops thrashing when the
  camera turns.
- The file is read on a worker thread. The upload happens on the main thread, capped at 32 MB a frame.

### Without bindless
A new mip range means a new VkImage, so a new texture. Every descriptor set that binds the old one
has to be made again, and the material has to point at the new set. Retire the old texture and set
only after the frames in flight are done with them. Key the feedback slot by set, so the draw code
can find it in one lookup.

### Gotchas
- Take the derivatives before any early return. dFdx needs uniform control flow.
- Shaders that write storage buffers need the fragmentStoresAndAtomics device feature. Build a
  second shader variant, so GPUs without the feature still run.
- An image with no KTX2 copy can't stream on its first start: there are no mips on disk yet.
- Make every effect adjustable: an on/off switch, a detail scale (0.25..1) and a memory cap
  for the player.

From the thread lesson file lessons/texture-streaming-with-shader-feedback.md.

---
id: world/a-million-animated-people
title: Drawing a million animated people
area: world
kind: technique
status: merged
date: 2026-11-08
tasks: [earlier]
tags: [crowds, gpu, instancing]
what: A person is 32 bytes on the GPU, not an object.
why: Huge crowds at 60 fps.
how: See the body (tests/test_big_crowd.cpp).
source: thread lesson file crowd/lesson.md
---

## The lesson as written by its thread

Tested in khymera-engine (tests/test_big_crowd.cpp, games/crowd_demo on lavapipe;
soucouyant numbers pending).

### The idea

Don't make a person an object. Make a person 32 bytes:

```cpp
struct CrowdAgentGpu {       // std430, read by every crowd shader
    glm::vec4 posYaw;        // feet xyz, yaw
    uint32_t look;           // body | layer<<8 | action<<16 | from<<20 | blend<<24
    float phase, fromPhase;  // seconds into the clip, and the clip it fades out of
    float spare;
};
```

Everything else lives once per **body**, not per person:

1. **Bake the clips** into skin matrices at 30 fps (3 `vec4` rows per bone per
   frame). The vertex shader reads two frames and lerps; a fade reads two
   clips. No CPU skinning, no pose per person.
2. **Take the travel out** of each walk clip and keep it as a speed. Play the
   clip at `rate = speed / clipSpeed`: feet stop sliding.
3. **Three mesh levels + a card.** The card stores UV + normal per pixel,
   not colour: every colour variant (texture array layer) shares one card,
   and it is lit like the mesh.
4. **Cull on the GPU**, per pass (view + each shadow cascade), in three
   dispatches: count per (body, level) → list (prefix offsets) → write one
   `VkDrawIndexedIndirectCommand` per (body, level). Order the commands
   level-major and one `vkCmdDrawIndexedIndirect(..., count, stride)` draws
   every mesh level; `gl_InstanceIndex` indexes the visible list.

### The town: two-phase ticks

Phase 1 (parallel): each walker decides from last tick's state only.
Phase 2 (serial): apply decisions that touch others (seats, chat partners),
then move. Same seed + same ticks = same town on 1 thread or 8 (the test
`TownWalkersStayOnTheirWaysAndRepeat` hashes both).

### Gotchas met

- `half` is a reserved word in GLSL: name it `halfSide`.
- A walk clip measured from the planted foot: use the *lower* foot's slide
  averaged over the whole cycle. A median of "nearly still" frames read a
  jog as 4.7 m/s instead of 2.3.
- A linear separation push lets two people overlap at walking speed; add a
  firmer push inside the personal space (`2.5 * (1 - d / space)`).
- A spot's straight walk from a node can cut through walls: only nodes
  within 8 m see a spot.
- A Vulkan buffer can't be size 0: drop empty mesh parts before upload.
- Synty source FBX of whole buildings are in centimetres: scale 100.

### Round 5 lesson: modular kit buildings show their bare sides

Synty's city kits (shops, flats) are a detailed front on a plain box. They are
meant to stand in a row, back to back. Placed one by one with random floor
counts, each step and gap bares a plain side, so it looks like faces are culled.
Tested fix: measure the model first. Count the triangles that face out of each
side, near that side (`worldSideDetail`). A front has hundreds, a plain side a
handful. Then:
- either build so that only fronts can show (even floors, filled middle, two
  flats at a corner, one nudged out past the other), or
- only use models with three or more detailed sides, and turn the plainest one
  away from the camera.
Check it from above as well as from the street.

From the thread lesson file crowd/lesson.md.

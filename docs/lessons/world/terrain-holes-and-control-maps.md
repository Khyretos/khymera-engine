---
id: world/terrain-holes-and-control-maps
title: Terrain holes that match physics, and layers via a control map
area: world
kind: technique
status: merged
date: 2026-11-01
tasks: [F76]
tags: [terrain, holes, control map, physics]
what: Drawn terrain holes must match collision holes exactly.
why: A player falling through drawn ground (or walking on a drawn hole) is a bug.
how: See the body.
source: thread lesson file lessons/terrain-holes-and-control-maps.md
---

## The lesson as written by its thread

### 1. Make drawn holes match collision holes exactly
Jolt's HeightFieldShape treats a sample equal to `cNoCollisionValue` (FLT_MAX) as missing. It then drops **every triangle that touches that sample**. Use the same rule when you build the mesh. Both split each cell on the diagonal from (x,z) to (x+1,z+1):

```cpp
// a=(x,z) b=(x+1,z) c=(x,z+1) d=(x+1,z+1)
if (!hole(a) && !hole(c) && !hole(d)) tri(a, c, d);
if (!hole(a) && !hole(d) && !hole(b)) tri(a, d, b);
```

Test it the way a player would meet it: cast rays down on a grid and check `ray.hit == !terrain.isHole(x, z)`. Then drop a ball into the hole and a second one beside it.

Pitfall: sample points that lie exactly on a cell diagonal. There, either triangle is a correct answer, so offset the test grid so no point lands on a diagonal.

### 2. Blend layers per pixel with a control map, not with vertex colours
- Put the shown weights into an RGBA8 texture with one texel per height sample.
- In the shader, sample it at the texel centres:
  `uv = ((p.xz - corner) / size * (n - 1) + 0.5) / n`
- Height blending: store a "height" in each layer texture's alpha. Then:

  ```
  e_i = w_i + h_i * k
  top = max(e) - 0.2
  b_i = max(e_i - top, 0)
  ```

  Normalise `b` at the end. Edges come out crisp, and stones stick up out of the grass.
- If you skip layers in branches (where w = 0), call `textureGrad` with derivatives you computed outside the branch. Implicit derivatives are undefined in non-uniform control flow.

### 3. Test a procedural texture without a GPU
- Run it twice with the same seed and expect identical output; a different seed should give a different result.
- Check that it tiles: the jump across the wrap should be no bigger than the jump between neighbouring pixels in the middle. Measure along each axis on its own, because ripple patterns are anisotropic.
- Check that the mean colour stays close to the colour you asked for.

From the thread lesson file lessons/terrain-holes-and-control-maps.md.

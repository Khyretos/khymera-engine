# Shape fitting: a few simple parts for a mesh (task 183)

`khy/ShapeFit.h` finds a handful of convex parts that stand in for a closed mesh: boxes, cylinders, tapered pieces. Use it for a cheap collision shape, an estimate of volume, or the cage of a soft body. Three ways in: C++ (`khy::shapefit`), Lua (`shapes.fit`) and the editor.

```cpp
auto result = khy::shapefit::fit(positions, indices);        // three indices a triangle
for (const auto& part : result.parts) {
    auto c = khy::shapefit::collider(part);                  // Box, Sphere, Capsule, or Hull points
}
// result.coverage: the share of the mesh's inside that the parts hold (0..1)
// result.spill:    the share of the parts' volume that lies outside the mesh
```

## In the editor

Click a model, open its **Collider** (+ Add component > Collider if it has none), and press **Make collider from mesh**. **Parts** sets the most it may use (1 to 12). The shape becomes **Fitted**, the parts are written into the prefab file (`collider.parts`), and the cyan wireframe in the scene view shows each part. Ctrl+Z undoes it. The play-mode body is one compound shape of one convex hull per part. A model that is not closed says so and changes nothing. Pick Box, Sphere, Capsule or Mesh in **Shape** to go back; the parts stay in the file until you fit again.

## In Lua

```lua
local m = models.load("assets/post.glb")
local r = shapes.fit(m, { parts = 4 })
for _, part in ipairs(r.parts) do print(part.kind, part.pos, part.half) end
```

Each part has `kind` (box, sphere, capsule, hull), `pos`, `rot` (degrees), `half`, `radius`, `roundness`, `taper` and `points` (its corners); `coverage`, `spill` and `volume` are on the result.

## What a part is

A rounded rectangle that gets narrower along its own z axis, with six controls: size (x, y, z), roundness (0 square, 1 a circle), taper (how much the far end shrinks) and dilation (grows it outward). It is the SuperFrustum of Ganeshan et al. (ICCV 2025) without the bulge and the onion shell. The distance is exact for straight parts and a close estimate when tapered.

## How it finds them

1. The mesh is filled into a grid: a ray up every column counts the surfaces it crosses, and what lies between a pair is inside. A mesh with holes or open sides has no inside along those columns, so it gives few or no parts.
2. The deepest voxel that no part covers yet is the seed. The region around it that is nearly as thick gives the part's axes (principal axes of its voxels).
3. A coordinate search moves, sizes, turns, rounds and tapers the part. It scores new inside covered as a gain and a voxel outside the mesh twice as a loss. It starts once from a box and once from a cylinder, and a roundness or taper that costs next to nothing is switched off, so a box stays a box.
4. What it covers is taken away; the loop repeats until `Options::coverage` (default 95%) is reached, `maxParts` is used up, or the next part would cover under 2% of the mesh.

5. A flat-sided convex model (a prism, a wedge, a ramp, a pyramid: at most 12 face planes and 64 corners, every corner behind every face) is then one exact part instead: the convex hull of its own corners (`Frustum::points`, written to the prefab as `"points"`; `shapefit::hullPart` makes one). A box model becomes its exact box. One plain part that already fits (a cylinder, a ball) stays, because a box, a ball or a capsule collides cheaper than a hull. Before this the editor's Triangle got round tubes that stuck out past its faces and below it, the ridge bare, and it lay 14 cm up and tilted after Play (mouse tests on b64).
6. No part reaches below the model's lowest point: the search pays for every cell it goes under, and what the grid's rounding still lets by is lifted out at the end. A body standing on a part below the model holds the model up off the floor.

The same mesh gives the same parts on every machine (no random numbers, no threads).

## What is not here

- Not the learned part of the paper: it uses a plain search, so it is slower to converge and less clever on odd shapes than the paper's gradient fitting.
- A capsule's rounded ends are inside the part's length: a long cylinder fitted as a capsule loses a little volume at the ends.
- The grid limits detail: 32 voxels on the longest side by default (`Options::grid`, up to 96).

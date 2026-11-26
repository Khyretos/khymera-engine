# Shape fitting: a few simple parts for a mesh (task 183)

`kke/ShapeFit.h` finds a handful of convex parts that stand in for a closed mesh: boxes, cylinders, tapered pieces. Use it for a cheap collision shape, an estimate of volume, or the cage of a soft body. It is C++ only for now (no Lua call, no editor button yet).

```cpp
auto result = kke::shapefit::fit(positions, indices);        // three indices a triangle
for (const auto& part : result.parts) {
    auto c = kke::shapefit::collider(part);                  // Box, Sphere, Capsule, or Hull points
}
// result.coverage: the share of the mesh's inside that the parts hold (0..1)
// result.spill:    the share of the parts' volume that lies outside the mesh
```

## What a part is

A rounded rectangle that gets narrower along its own z axis, with six controls: size (x, y, z), roundness (0 square, 1 a circle), taper (how much the far end shrinks) and dilation (grows it outward). It is the SuperFrustum of Ganeshan et al. (ICCV 2025) without the bulge and the onion shell. The distance is exact for straight parts and a close estimate when tapered.

## How it finds them

1. The mesh is filled into a grid: a ray up every column counts the surfaces it crosses, and what lies between a pair is inside. A mesh with holes or open sides has no inside along those columns, so it gives few or no parts.
2. The deepest voxel that no part covers yet is the seed. The region around it that is nearly as thick gives the part's axes (principal axes of its voxels).
3. A coordinate search moves, sizes, turns, rounds and tapers the part. It scores new inside covered as a gain and a voxel outside the mesh twice as a loss. It starts once from a box and once from a cylinder, and a roundness or taper that costs next to nothing is switched off, so a box stays a box.
4. What it covers is taken away; the loop repeats until `Options::coverage` (default 95%) is reached, `maxParts` is used up, or the next part would cover under 2% of the mesh.

The same mesh gives the same parts on every machine (no random numbers, no threads).

## What is not here

- Not the learned part of the paper: it uses a plain search, so it is slower to converge and less clever on odd shapes than the paper's gradient fitting.
- A capsule's rounded ends are inside the part's length: a long cylinder fitted as a capsule loses a little volume at the ends.
- The grid limits detail: 32 voxels on the longest side by default (`Options::grid`, up to 96).

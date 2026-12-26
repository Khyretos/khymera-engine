# shapes

A few simple parts that stand in for a model - boxes, cylinders, tapered pieces.

shapes.fit looks at a loaded model's triangles and finds a handful of convex parts that fill it: a cheap collision
shape, an estimate of volume, the cage for a soft body (khy/ShapeFit.h, docs/SHAPE_FIT.md). The model must be
closed (no holes in its skin): an open one gives few or no parts. The same Make from the mesh button is in the
editor, under the Collider of a prefab.


## shapes.fit(model, opts?) -> result

Fits a few convex parts to a loaded model; returns them and how well they fit.

Each part has a kind ("box", "sphere", "capsule" or "hull"), the middle pos, rot (pitch, yaw, roll in degrees),
half (half the width, height and length), radius (spheres and capsules), roundness (0 square to 1 round), taper
(how much the far end shrinks) and points (its corners, for a physics hull), all in the model's own space.
coverage is the share of the model's inside that the parts hold (0 to 1), spill the share of the parts'
volume outside the model, and volume the model's volume in cubic metres. A model with no inside gives no parts.

- `model` (integer): A model from models.load
- `opts` (table, optional): How hard to try
- returns `result` (table): parts, coverage, spill, volume

```lua
local m = models.load("assets/shapes/cube.obj")
local r = shapes.fit(m, { parts = 3 })
print(#r.parts, r.coverage)
```

## shapes.prefit(models, opts?) -> fitted

Fits many models on worker threads and keeps the fits, so shapes.fit finds them at once.

For a script that fits several models in a row (CB's base props): each listed model that no start has fitted
with these options yet is fitted on its own worker thread, and every fit is kept in memory and in the cache file
next to the model cache. A shapes.fit with the same options then returns at once. Models fitted before, listed
twice, or with no file on disk are skipped. Returns how many it fitted (0 on a warm start).

- `models` (table): Models from models.load
- `opts` (table, optional): The same options shapes.fit takes; pass the ones the later shapes.fit calls use
- returns `fitted` (integer): How many models it fitted

```lua
local a, b = models.load("assets/shapes/cube.obj"), models.load("assets/shapes/cube2.obj")
shapes.prefit({ a, b }, { parts = 6 })
local r = shapes.fit(a, { parts = 6 }) -- kept already
```

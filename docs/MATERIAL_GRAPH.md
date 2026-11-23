# Material graphs (task 220b)

A **material graph** builds a surface's look from nodes, the way Substance Designer, Blender's shader nodes or
Unreal's material editor do, on the editor's own node graph canvas. It is saved as data
(`materials/<name>.matgraph.json`) and **baked** to the texture maps the engine's shading already reads, so any model
can wear it and nothing new runs while the game plays.

## Making one

1. Editor: **Node Graph** tab, then **New material graph** (or the graph picker's *New material graph*). It starts with
   a noise into a colour ramp into the **Material** output, the noise as height too.
2. Space (or a right click on the canvas) adds a node; drag from a pin to wire it. The node search lists only material
   nodes while a material graph is open.
3. **Show look** (the toolbar toggle) shows, beside the graph, the colour map moved half a tile (its edges meet in the middle, so a
   seam would show there), a ball lit by a sun with the normal, roughness and metallic maps on it, and the normal map. It is baked again
   at 128 x 128 every time the graph changes.
4. **Save** (Ctrl+S) writes `materials/<name>.matgraph.json` in the game's folder and bakes it at 512 x 512 into
   `materials/<name>/`:

| File | What |
|---|---|
| `albedo.png` | The colour |
| `normal.png` | Tangent-space normals (OpenGL, +Y up), from the height's slope |
| `roughness.png`, `metallic.png` | Grey maps |
| `emission.png` | The glow (black when it has none) |
| `<name>.mtl` | An OBJ material with the PBR keys (`map_Kd`, `norm`, `map_Pr`, `map_Pm`, `map_Ke`): any `.obj` that says `usemtl <name>` wears it |
| `preview.obj` | A ball and a 1 m cube with texture coordinates, wearing it |

The graph checker under the canvas says what is wrong as you edit (codes M001 to M008): no Material output, two of
them, a node type it doesn't know, a wire from a pin that isn't there, a loop, a value that is not a number or a
colour, an unknown maths op, and (a hint) a node not wired into the output yet.

## In a game

```lua
-- Bake (again) from the file the editor saved; look.model is a ball and a cube wearing the result.
local look, why = matgraph.bake("materials/brick_wall.matgraph.json")
if not look then print(why) return end
models.spawn(look.model, { pos = Vec(0, 0, -3) })
print(look.physical, look.roughness)   -- "brick", 0.85 (the average)
```

A graph can also be written in Lua, as parts and wires, the way the cookbook recipe
`docs/cookbook/recipes/material_graph.lua` makes three:

```lua
local look = matgraph.bake({
  name = "brick_wall",
  nodes = {
    bricks = { "bricks", rows = 8, columns = 4 },
    tone   = { "ramp", low = "0.36 0.12 0.08", high = "0.62 0.26 0.16" },
    out    = { "output", roughness = 0.9, physical = "brick" },
  },
  wires = { "bricks.cell -> tone.t", "tone.color -> out.color", "bricks.bevel -> out.height" },
}, { size = 256, save = true })   -- save: also write materials/brick_wall.matgraph.json, for the editor
```

`matgraph.bake(graph [, {size, save}])` writes `materials/<name>/` in the game's folder and returns `name`,
`physical`, the average `color` (a Vec), `roughness` and `metallic`, the `folder`, the `files` written (`albedo`,
`normal`, `roughness`, `metallic`, `emission`, `mtl`, `preview`) and `model` (the preview, loaded); or nil and why.
`matgraph.check(graph)` lists the problems without baking.

## How it fits the 220 material system

A material graph adds no material format of its own. Its maps are the `ModelMaterial` fields every imported model
already has (albedo, normal, roughness and metallic textures, emissive), reached through the `.mtl` the importer
reads. The Material output's **Made of** is a material id of the shared material table (`kke/MaterialLibrary.h`,
Lua `materials.get`, task 220): brick, steel, stone, wood ... So the graph says how a surface looks and the table how
it weighs, breaks and sounds.

## The nodes

| Node | Pins in | Out | What |
|---|---|---|---|
| Material | Colour, Roughness, Metallic, Height, Bump strength, Glow, Made of | | The surface. *Made of* names the 220 material (brick, steel, wood ...) |
| Colour | Colour | Colour | One colour: `0.8 0.2 0.1` or `#cc3311` |
| Number | Value | Value | One number |
| Texture coordinates | Scale U, Scale V | U, V | Where the texel is, 0 to 1 across, times the scale |
| Noise | Scale, Octaves, Seed, U, V | Value | Smooth gradient noise 0..1, finer layers on top |
| Cells | Scale, Randomness, Seed, U, V | Distance, Cell, Edge | Cells round random points: stones, scales, cracks |
| Bricks | Rows, Columns, Mortar, Offset, U, V | Brick, Brick number, Bevel | Rows of bricks; Bevel rises from the mortar to the face |
| Checker | Count, U, V | Value | Squares, 1 and 0 in turn |
| Colour ramp | Position, Low, High | Colour | A colour between two picked by a number |
| Mix colours | A, B, Mix | Colour | A and B mixed |
| Brighten | Colour, Times | Colour | A colour times a number |
| Grey | Value | Colour | A number as a grey |
| Maths | Op, A, B | Value | add, subtract, multiply, divide, min, max, power |
| Remap | Value, Low, High | Value | Low to 0, High to 1, smooth in between: sharpens a pattern into areas |
| Invert | Value | Value | 1 minus it |

A pattern's U and V, left unwired (`auto`), are the texel's own. Wire **Texture coordinates** (or maths on it) into them to
stretch or shift a pattern. Every pattern's scale is rounded to a whole number of cells across, so every map **tiles**.
Everything is seeded: the same graph bakes the same maps on every machine.

## How it works

`kke/MaterialGraph.h` (`engine/src/MaterialGraph.cpp`) is plain C++ with no GPU work. A material graph is a
`kke::NodeGraph`, the same JSON and canvas as the logic graphs, with `"kind": "material"` and its own node library
(`matgraph::library()`). `check()` walks back from the output and orders the nodes; `bake()` runs that order once per
texel. Height becomes the normal map with a Sobel filter that wraps at the edges, so the normals tile too.

It does not (yet) make a shader: the maps are the material. A graph that must change while the game runs (a glowing
pulse, a scrolling lava) is a shader-graph job for later; time and world position nodes are left out on purpose.

## Sources

Ideas only; no code was copied.

- Ken Perlin, *Improving Noise*, SIGGRAPH 2002: gradient noise and its fade curve.
- Steven Worley, *A Cellular Texture Basis Function*, SIGGRAPH 1996: the cell pattern (nearest and second-nearest
  point).
- Inigo Quilez, articles on noise and tiling (iquilezles.org): wrapping the lattice at the period so noise tiles.
- Mark Jarzynski, Marc Olano, *Hash Functions for GPU Rendering*, JCGT 9(3), 2020: the PCG hash.
- Irwin Sobel, Gary Feldman, the Sobel operator (1968): slopes from height for the normal map.
- Wavefront MTL PBR extension (Clara.io, 2015): the `Pr`, `Pm`, `map_Pr`, `map_Pm`, `norm` keys.
- The node-based material editors that set the way of working: Allegorithmic (Adobe) Substance Designer, Blender's
  shader editor, Unreal Engine's material editor.

# matgraph

Material graphs - a surface's look from nodes, baked to texture maps any model can wear.

Material graphs (khy/MaterialGraph.h, docs/MATERIAL_GRAPH.md): patterns (noise, cells, bricks,
checker), colour and maths nodes wired into one Material output, the same graphs the editor's
Node Graph tab makes (New material graph). Baking evaluates the graph for every texel and writes
the maps the engine's shading reads (colour, normal from height, roughness, metallic, glow) with
an OBJ material and a preview into the game's materials/<name>/. The output's physical names the
220 material it is made of (materials.get). Every pattern tiles and is seeded.


## matgraph.bake(graph, opts?) -> look, why

Bakes a material graph to texture maps and loads a ball and a cube wearing them.

The graph is a file in the game's folder (materials/brick.matgraph.json, as the editor saves
it) or a table: name, nodes = {key = {"type", pin = value}}, wires = {"key.pin -> key.pin"}.
Node types drop their "mat:" (noise, cells, bricks, checker, uv, color, number, ramp, mix,
tint, grey, math, remap, invert, output). Writes materials/<name>/ in the game's folder.

- `graph` (string|table): A .matgraph.json path, or {name, nodes, wires}
- `opts` (table, optional): How
- returns `look` (table|nil): {name, physical, color, roughness, metallic, folder, files = {albedo, normal, roughness, metallic, emission, mtl, preview}, model}
- returns `why` (string|nil): When it didn't bake

```lua
local look = matgraph.bake({ name = "stone", nodes = { n = { "noise" }, out = { "output" } },
  wires = { "n.value -> out.height" } })
models.spawn(look.model, { pos = Vec(0, 0, -3) })
```

## matgraph.check(graph) -> problems

Lists what is wrong with a material graph, without baking it.

Each problem has a code (M001 no output ... M008 a node not wired in, a hint), a message, error (false for a hint) and the node's id.
- `graph` (string|table): As matgraph.bake takes it
- returns `problems` (table): { {code, message, error, node}, ... }; empty when it bakes

```lua
for _, p in ipairs(matgraph.check("materials/brick.matgraph.json")) do print(p.code, p.message) end
```

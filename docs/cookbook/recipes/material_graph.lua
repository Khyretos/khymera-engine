-- material_graph.lua: three surfaces made from nodes (docs/MATERIAL_GRAPH.md), baked to texture maps and worn by a
-- ball and a cube each: a brick wall, rusty steel and mossy stone. The same graphs open in the editor's Node Graph tab
-- (save = true writes materials/<name>.matgraph.json), where Show look and Save do the same from the canvas.
-- Every pattern tiles and is seeded: the same graph bakes the same maps on every machine.

local looks = {
  matgraph.bake({
    name = "brick_wall",
    nodes = {
      bricks = { "bricks", rows = 8, columns = 4, mortar = 0.07 },
      grain  = { "noise", scale = 24, octaves = 3 },
      tone   = { "ramp", low = "0.36 0.12 0.08", high = "0.62 0.26 0.16" },
      shade  = { "math", op = "add" },
      mortar = { "color", value = "0.72 0.69 0.64" },
      wall   = { "mix" },
      out    = { "output", roughness = 0.9, bump = 1.5, physical = "brick" },
    },
    wires = {
      "bricks.cell -> shade.a", "grain.value -> shade.b", "shade.value -> tone.t",
      "mortar.color -> wall.a", "tone.color -> wall.b", "bricks.mask -> wall.t",
      "wall.color -> out.color", "bricks.bevel -> out.height",
    },
  }, { size = 256, save = true }),

  matgraph.bake({
    name = "rusty_steel",
    nodes = {
      rust   = { "noise", scale = 6, octaves = 5, seed = 3 },
      patch  = { "remap", low = 0.5, high = 0.62 },
      steel  = { "color", value = "0.62 0.63 0.66" },
      orange = { "color", value = "0.45 0.2 0.08" },
      look   = { "mix" },
      metal  = { "invert" },
      rough  = { "math", op = "max", b = 0.3 },
      out    = { "output", bump = 0.6, physical = "steel" },
    },
    wires = {
      "rust.value -> patch.value", "steel.color -> look.a", "orange.color -> look.b", "patch.value -> look.t",
      "patch.value -> metal.value", "patch.value -> rough.a",
      "look.color -> out.color", "metal.value -> out.metallic", "rough.value -> out.roughness", "rust.value -> out.height",
    },
  }, { size = 256, save = true }),

  matgraph.bake({
    name = "mossy_stone",
    nodes = {
      stones = { "cells", scale = 5, seed = 2 },
      moss   = { "noise", scale = 4, octaves = 4, seed = 9 },
      cracks = { "invert" },
      grey   = { "ramp", low = "0.3 0.3 0.3", high = "0.55 0.53 0.5" },
      green  = { "color", value = "0.18 0.32 0.1" },
      where  = { "remap", low = 0.55, high = 0.7 },
      look   = { "mix" },
      out    = { "output", roughness = 0.95, bump = 2, physical = "stone" },
    },
    wires = {
      "stones.cell -> grey.t", "moss.value -> where.value", "grey.color -> look.a", "green.color -> look.b", "where.value -> look.t",
      "stones.edge -> cracks.value", "cracks.value -> out.height", "look.color -> out.color",
    },
  }, { size = 256, save = true }),
}

local shown = {}
for i, look in ipairs(looks) do
  print(string.format("%s: made of %s, roughness %.2f, metallic %.2f, maps in %s", look.name, look.physical,
    look.roughness, look.metallic, look.folder))
  shown[i] = models.spawn(look.model, { pos = Vec((i - 2) * 2.6, 0, -4) })
end

local turn = 0
hook.Add("Think", "matgraph.recipe", function(dt)
  turn = turn + dt * 20
  for i, inst in ipairs(shown) do models.move(inst, Vec((i - 2) * 2.6, 0, -4), turn) end
end)

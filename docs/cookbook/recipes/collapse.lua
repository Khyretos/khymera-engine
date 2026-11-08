-- collapse.lua: buildings that carry their own weight. A stone hall (two
-- columns under a concrete slab) and a brick wall in a steel frame.
-- B blows up the hall's left column: the slab can't hang off the other
-- one and comes down. N blows a hole in the wall: the bricks that lose
-- their hold fall, the ones on the steel stay stuck to it. M makes both
-- ten times weaker (a fire). (docs/cookbook/physics.md, docs/BREAKABLES.md)

if not breakable or not breakable.structure then
  print("collapse.lua: no breakable.structure in this build")
  return
end

local hall = breakable.structure { pos = Vec(-3, 0, -6), parts = {
  { pos = Vec(-1.5, 1.5, 0), size = Vec(0.5, 3, 0.5), material = "stone", chunk = 0.3 },
  { pos = Vec(1.5, 1.5, 0), size = Vec(0.5, 3, 0.5), material = "stone", chunk = 0.3 },
  { pos = Vec(0, 3.15, 0), size = Vec(4, 0.3, 1.2), material = "concrete", chunk = 0.6 },
} }

-- Only the frame is built into the ground (anchor); the bricks hang in it.
local wall = breakable.structure { pos = Vec(3, 0, -6), ground = false, parts = {
  { pos = Vec(-1.6, 1.5, 0), size = Vec(0.2, 3, 0.2), material = "steel", anchor = true },
  { pos = Vec(1.6, 1.5, 0), size = Vec(0.2, 3, 0.2), material = "steel", anchor = true },
  { pos = Vec(0, 3.1, 0), size = Vec(3.4, 0.2, 0.2), material = "steel" },
  { pos = Vec(0, 1.5, 0), size = Vec(3, 3, 0.2), material = "brick", chunk = 0.3 },
} }

input.define("collapse.column", "Blow up the hall's column", "B")
input.define("collapse.wall", "Blow a hole in the wall", "N")
input.define("collapse.fire", "Weaken both (fire)", "M")
hook.Add("Think", "collapse.keys", function()
  if input.pressed("collapse.column") then breakable.blast(Vec(-4.5, 1.2, -6), 1.0, 4e6, 6) end
  if input.pressed("collapse.wall") then breakable.blast(Vec(3, 1.6, -5.6), 1.0, 3e6, 15) end
  if input.pressed("collapse.fire") then
    breakable.sturdiness(hall, 0.1)
    breakable.sturdiness(wall, 0.1)
  end
end)

hook.Add("Break", "collapse.broke", function(id)
  print(string.format("%s: %d pieces, worst joint at %.0f%% of what it holds",
    id == hall and "Hall" or "Wall", breakable.pieces(id), breakable.stress(id) * 100))
end)

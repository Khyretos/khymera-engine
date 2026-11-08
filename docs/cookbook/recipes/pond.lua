-- pond.lua: a pond with waves, and crates that float in it. water.lake
-- makes the water; water.height says where its surface is under any
-- point, waves included, which is all floating needs. (docs/cookbook/world.md)

local POND = { x = 10, z = 10, size = 9, level = 0.9 }
water.lake { x = POND.x, z = POND.z, size = POND.size, level = POND.level, wind = 3, choppiness = 0.5 }

-- A stone rim round it, a little higher than the water: the pond is
-- 90 cm deep (climb the rim to wade in).
local rim = Vec(0.5, 0.48, 0.44)
local half = POND.size / 2
for _, side in ipairs { { 0, -half, POND.size + 1, 0.5 }, { 0, half, POND.size + 1, 0.5 }, { -half, 0, 0.5, POND.size }, { half, 0, 0.5, POND.size } } do
  physics.box { pos = Vec(POND.x + side[1], 0.55, POND.z + side[2]), size = Vec(side[3], 1.1, side[4]), color = rim, static = true }
end

-- Three light crates, dropped in.
local crates = {}
for i = 1, 3 do
  crates[i] = physics.box { pos = Vec(POND.x - 2 + i * 1.2, 1.5 + i * 0.4, POND.z), size = Vec(0.6, 0.6, 0.6),
                            density = 400, color = Vec(0.62, 0.45, 0.28) }
end

-- Floating: under the surface, a push up that grows with how deep it is,
-- and a little drag so they settle instead of bouncing forever.
hook.Add("Tick", "pond.float", function(dt)
  for _, crate in ipairs(crates) do
    local at = physics.position(crate)
    local depth = water.depth(at)
    if depth and depth > -0.3 then
      local v = physics.velocity(crate)
      local push = math.min(depth + 0.3, 0.6) * 25 * dt
      physics.setVelocity(crate, Vec(v.x * 0.98, v.y * 0.95 + push, v.z * 0.98))
    end
  end
end)

-- Wading: say so once when the player steps in or out.
local wet = false
hook.Add("Think", "pond.wade", function()
  local depth = water.depth(player.position())
  local now = depth ~= nil and depth > 0
  if now ~= wet then
    wet = now
    print(wet and string.format("In the water, %.2f m deep", depth) or "Out of the water")
  end
end)

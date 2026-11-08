-- endless_field.lua: a world bigger than you'd ever load at once. Jump the
-- starter level's low wall and walk out: the land round the player is cut
-- into 20 m cells, the cells near you load (a patch of ground, a few
-- standing stones and a tree, the same every visit) and the ones left far
-- behind unload. Walk any way you like; the game only ever holds what's
-- around you. (docs/cookbook/world.md)

local CELL = 20 -- the starter level's 40 x 40 m floor is exactly the four cells round 0, 0
local grass, stone, bark, leaves = Vec(0.36, 0.42, 0.36), Vec(0.55, 0.55, 0.58), Vec(0.4, 0.28, 0.18), Vec(0.25, 0.5, 0.22)
local bodies = {}   -- cell name -> the bodies its load made
local ours = {}     -- every body the field made, to tell the ground from them

-- The ground's height at x, z (the level's floor, a hill...), or nil where
-- there is none or one of our own stones or trees is in the way.
local function ground(x, z)
  local hit = physics.raycast(Vec(x, 60, z), Vec(0, -1, 0), 120)
  if hit and not ours[hit.body] then return hit.pos.y end
end

local function add(made, body)
  made[#made + 1] = body
  ours[body] = true
end

-- The same numbers for a cell every time it loads, from its position:
-- a small hash, so a stone is where it was when you come back.
local function rand(cx, cz, i)
  local h = (cx * 73856093 ~ cz * 19349663 ~ i * 83492791) % 1000003
  return h / 1000003
end

local ok, why = world.stream {
  grid = { prefix = "field", size = CELL, x = { -64, 64 }, z = { -64, 64 } },   -- 129 x 129 cells, 2.6 km across
  loadRadius = 40, unloadRadius = 56, requiredRadius = 20,
  maxLoading = 4, maxStarts = 2,
  load = function(cell)
    local made = {}
    local cx, cz = math.floor(cell.x / CELL), math.floor(cell.z / CELL)
    if cx >= -1 and cx <= 0 and cz >= -1 and cz <= 0 then  -- the starter level: it has its own ground
      bodies[cell.name] = made
      return true
    end
    -- The cell's own ground (not one of "ours": stones stand on it).
    made[#made + 1] = physics.box { pos = Vec(cell.x, -0.25, cell.z), size = Vec(CELL, 0.5, CELL), color = grass, static = true }
    -- Each stone and tree stands on the ground under it; none where there's no ground.
    for i = 1, 3 do
      local x = cell.minX + rand(cx, cz, i) * CELL
      local z = cell.minZ + rand(cx, cz, i + 10) * CELL
      local y = ground(x, z)
      if y then
        local h = 0.6 + rand(cx, cz, i + 20) * 1.6
        add(made, physics.box { pos = Vec(x, y + h / 2, z), size = Vec(0.7, h, 0.5), color = stone, static = true })
      end
    end
    local tx, tz = cell.minX + rand(cx, cz, 40) * CELL, cell.minZ + rand(cx, cz, 41) * CELL
    local ty = ground(tx, tz)
    if ty then
      add(made, physics.box { pos = Vec(tx, ty + 1.5, tz), size = Vec(0.4, 3, 0.4), color = bark, static = true })
      add(made, physics.sphere { pos = Vec(tx, ty + 3.6, tz), radius = 1.4, color = leaves, static = true })
    end
    bodies[cell.name] = made
    return true
  end,
  unload = function(cell)
    for _, b in ipairs(bodies[cell.name] or {}) do
      physics.remove(b)
      ours[b] = nil
    end
    bodies[cell.name] = nil
  end,
}
if not ok then print("No world: " .. tostring(why)) return end

-- The world streams around the player: tell it where they are every frame.
hook.Add("Think", "field.focus", function() world.focus("player", player.position()) end)

-- Say how much is held now and then, so you can watch it stay about the same.
timer.Create("field.count", 3, 0, function()
  print(string.format("%d cells loaded, %d loading, ready %s", #world.loaded(), #world.loading(), tostring(world.ready())))
end)

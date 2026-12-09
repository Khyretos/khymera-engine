-- luacheck: read globals cb
-- _mapgen.lua: a seeded map from map 1's pieces (G153 board re-roll; Kees 2026-11-29: "map 1 first, then the generator").
--
-- shared.cb.mapgen(seed, teams) -> a level table (blockout.define's form). The same seed and team count always give the
-- same map. What it places:
--   the field                 120 x 120 m, like map 1
--   the middle                a platform (12 to 18 m, 1 or 1.5 m high) with 2 or 4 ramps, and the centre crate drop on it
--   cover                     4 to 8 blocks in a ring round the middle, turned, kept off the bases' gates
--   the bases                 levels/base (made in the editor) as func_instance with $team: 2 to 4 of the four edges,
--                             each gate facing the middle; which edge gets which colour is shuffled
-- Loaded before arena.lua (the _ sorts first), which builds the generated map when cb.setup() has a seed.

shared.cb = shared.cb or {}

-- KHY_OPTION_PERFOFF=lamps,props,dressing,wire (developer and test builds): leave those parts out, to find what costs the
-- frame rate inside a base on a phone (BUILD n133: 22-23 FPS in the base, 49-56 in KD's tutorial on the same phone).
-- The camera's see-through walls have their own switch, KHY_OPTION_CAMERA_FADE=0.
local PERF_OFF = {}
for name in tostring(khy.option and khy.option("perfoff") or ""):gmatch("[%w_]+") do PERF_OFF[name] = true end
shared.cb.perfOff = function(name) return PERF_OFF[name] == true end

local TEAM_ORDER = { "red", "blue", "green", "yellow" }
-- base spots on the edges: position and the yaw that turns the base's gate (+x in levels/base) to the middle
local EDGES = {
  { pos = Vec(-38, 0, 0), yaw = 0 },
  { pos = Vec(38, 0, 0), yaw = 180 },
  { pos = Vec(0, 0, 38), yaw = 90 },
  { pos = Vec(0, 0, -38), yaw = -90 },
}

-- a small seeded random (Park-Miller): math.random is shared with every other script
local function rng(seed)
  local s = math.floor(math.abs(seed or 1)) % 2147483646 + 1
  return function(a, b)
    s = (s * 16807) % 2147483647
    local f = (s - 1) / 2147483646
    if not a then return f end
    return a + math.floor(f * (b - a + 1))
  end
end

local function pick(r, list) return list[r(1, #list)] end

shared.cb.mapgen = function(seed, teams)
  local r = rng(seed)
  teams = math.max(2, math.min(4, math.floor(tonumber(teams) or 2)))
  local brushes, entities = {}, {}
  local function brush(b) brushes[#brushes + 1] = b end

  brush { name = "field", pos = Vec(0, -0.2, 0), size = Vec(120, 0.5, 120), material = "grass" }

  -- the middle
  local size, height = pick(r, { 12, 14, 16, 18 }), pick(r, { 1.0, 1.5 })
  brush { name = "platform", pos = Vec(0, height * 0.5, 0), size = Vec(size, height, size), material = "concrete" }
  local ramps = { { "east", Vec(1, 0, 0), -90 }, { "west", Vec(-1, 0, 0), 90 }, { "south", Vec(0, 0, 1), 180 }, { "north", Vec(0, 0, -1), 0 } }
  local both = r(1, 3) > 1 -- two in three maps have four ramps
  local axisX = r(0, 1) == 0
  for i, ramp in ipairs(ramps) do
    if both or (axisX and i <= 2) or (not axisX and i > 2) then
      local at = ramp[2] * (size * 0.5 + 2)
      brush { name = "ramp " .. ramp[1], shape = "wedge", pos = Vec(at.x, height * 0.5, at.z), size = Vec(4, height, 4), yaw = ramp[3],
              material = "concrete" }
    end
  end
  brush { name = "drop centre", pos = Vec(0, height, 0), size = Vec(size - 4, 0, size - 4) }

  -- the bases: which edges, and which colour on which
  local edges = { 1, 2, 3, 4 }
  if teams == 2 then
    edges = (r(0, 1) == 0) and { 1, 2 } or { 3, 4 }
  elseif teams == 3 then
    table.remove(edges, r(1, 4))
  end
  for i = #edges, 2, -1 do -- shuffle
    local j = r(1, i)
    edges[i], edges[j] = edges[j], edges[i]
  end
  local gates = {}
  for i = 1, teams do
    local e = EDGES[edges[i]]
    entities[#entities + 1] = { class = "func_instance", pos = e.pos, yaw = e.yaw, props = { file = "base", ["$team"] = TEAM_ORDER[i] } }
    gates[#gates + 1] = e.pos * 0.72 -- just outside its gate, toward the middle
  end

  -- cover in a ring round the middle, not in front of a gate
  local n = r(4, 8)
  local placed, tries = 0, 0
  while placed < n and tries < 60 do
    tries = tries + 1
    local a, d = r() * math.pi * 2, size * 0.5 + 6 + r() * 12
    local at = Vec(math.cos(a) * d, 0, math.sin(a) * d)
    local clear = true
    for _, g in ipairs(gates) do
      if (Vec(at.x - g.x, 0, at.z - g.z)):length() < 9 then clear = false end
    end
    if clear then
      placed = placed + 1
      local h = pick(r, { 1.2, 1.6, 2.2 })
      brush { name = "cover " .. placed, pos = Vec(at.x, h * 0.5, at.z), size = Vec(r(2, 4), h, pick(r, { 0.6, 0.9, 1.2 })),
              yaw = r(0, 11) * 15, material = pick(r, { "concrete", "wood", "steel" }) }
    end
  end
  return { grid = 0.5, brushes = brushes, entities = entities }
end

-- shared.cb.ringmap(teams) -> the Ring map (Kees 2026-12-08: bases on the outer ends, the same way to the middle for every
-- base, a town in the middle that breaks). Four base spots on a circle, every gate facing the middle at the same
-- distance (RING.radius); 2 teams take two opposite spots. The town (town.lua) stands in the four corners between the
-- roads from the gates to the square in the middle, the same house turned a quarter each time, so every team's road and
-- cover is the same. The crate drop is the square.
shared.cb.RING = { radius = 50, field = 150, square = 14 }
shared.cb.ringmap = function(teams)
  local R = shared.cb.RING
  teams = math.max(2, math.min(4, math.floor(tonumber(teams) or 2)))
  local brushes, entities = {}, {}
  brushes[#brushes + 1] = { name = "field", pos = Vec(0, -0.2, 0), size = Vec(R.field, 0.5, R.field), material = "grass" }
  -- the roads: from each gate to the square, and the square (thin concrete on the grass)
  brushes[#brushes + 1] = { name = "square", pos = Vec(0, 0.06, 0), size = Vec(R.square, 0.02, R.square), material = "concrete" }
  for _, a in ipairs({ 0, 90 }) do
    local along = R.radius * 2 - 30
    brushes[#brushes + 1] = { name = "road " .. a, pos = Vec(0, 0.055, 0), size = Vec(along, 0.01, 6), yaw = a, material = "concrete" }
  end
  brushes[#brushes + 1] = { name = "drop centre", pos = Vec(0, 0.07, 0), size = Vec(R.square - 4, 0, R.square - 4) }
  local spots = { 1, 2, 3, 4 } -- red and blue face each other
  local SPOT = { -- radius out along -x, +x, +z, -z; yaw turns the base's gate (+x in levels/base) to the middle
    { pos = Vec(-R.radius, 0, 0), yaw = 0 }, { pos = Vec(R.radius, 0, 0), yaw = 180 },
    { pos = Vec(0, 0, R.radius), yaw = 90 }, { pos = Vec(0, 0, -R.radius), yaw = -90 },
  }
  for i = 1, teams do
    local e = SPOT[spots[i]]
    entities[#entities + 1] = { class = "func_instance", pos = e.pos, yaw = e.yaw, props = { file = "base", ["$team"] = TEAM_ORDER[i] } }
  end
  return { grid = 0.5, brushes = brushes, entities = entities }
end

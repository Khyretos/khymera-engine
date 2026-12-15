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
-- "fade" turns the camera's see-through off altogether (G849 round 2); KHY_OPTION_CAMERA_FADE=0 is the old clear circle.
local PERF_OFF = {}
for name in tostring(khy.option and khy.option("perfoff") or ""):gmatch("[%w_]+") do PERF_OFF[name] = true end
shared.cb.perfOff = function(name) return PERF_OFF[name] == true end

local TEAM_ORDER = { "red", "blue", "green", "yellow", "orange", "purple", "pink", "teal" } -- (5-8: the Ring only, G506)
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
  teams = math.max(1, math.min(4, math.floor(tonumber(teams) or 2)))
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
-- base, a town in the middle that breaks; 9 Dec 20:47: "a town that at each extreme has a building, which is the base
-- ... a little town ... and in the middle, the park"). Laid out the same for every base, turned a quarter each time:
--   the park       a green square in the middle (PARK half-size) with a paved plaza where the centre crates drop, four
--                  paths in from the loop street, and the park's trees, playground and benches (town_park.lua)
--   the loop       a street round the park (LOOP wide)
--   the streets    from the loop out to each base's gate (the gate sits GATE_OFF m to the side of the base's middle, so
--                  each street runs that far off the axis): houses on both sides (town.lua), never inside a base
--   the bases      levels/base at RADIUS on the four extremes, every gate facing the middle at the same distance
-- shared.cb.RING keeps the numbers for town.lua, town_park.lua and scenery.lua (no grass on the streets and the plaza:
-- shared.cb.noGrass rects). Every rect here is given in the frame of the base at +x (k = 0) and turned k quarters.
shared.cb.RING = { radius = 58, field = 150, square = 12, park = 16, loop = 6, road = 6, gateOff = 7, path = 3 }
shared.cb.noGrass = shared.cb.noGrass or {}
-- shared.cb.noGrassRect(x0, z0, x1, z1): keep the grass clumps off that rect (scenery.lua paints it bare before scattering)
shared.cb.noGrassRect = function(x0, z0, x1, z1)
  shared.cb.noGrass[#shared.cb.noGrass + 1] = { math.min(x0, x1), math.min(z0, z1), math.max(x0, x1), math.max(z0, z1) }
end
-- a quarter turn k times about the middle: (x, z) -> (-z, x), the way the bases go round (+x, +z, -x, -z)
local function quarter(x, z, k)
  for _ = 1, k % 4 do x, z = -z, x end
  return x, z
end
shared.cb.ringTurn = quarter
shared.cb.ringmap = function(teams)
  local R = shared.cb.RING
  -- 1 to 8 bases (G506): the first four on the ends as ever, 5 to 8 between them every 45 degrees, each turned to face
  -- the middle (arena.lua builds a base off square in its own frame) with its own street in from the loop's corner
  teams = math.max(1, math.min(8, math.floor(tonumber(teams) or 2)))
  shared.cb.noGrass = {} -- (made again with the map: the lobby's preview makes it too)
  R.diagonals = nil -- the diagonal bases' streets, for town.lua (G506)
  local brushes, entities = {}, {}
  local function slab(name, x0, z0, x1, z1, y, material, k, grassOff)
    local ax, az = quarter(x0, z0, k)
    local bx, bz = quarter(x1, z1, k)
    local lx, lz, hx, hz = math.min(ax, bx), math.min(az, bz), math.max(ax, bx), math.max(az, bz)
    brushes[#brushes + 1] = { name = name, pos = Vec((lx + hx) / 2, y, (lz + hz) / 2), size = Vec(hx - lx, 0.01, hz - lz), material = material }
    if grassOff then shared.cb.noGrassRect(lx - 0.3, lz - 0.3, hx + 0.3, hz + 0.3) end
  end
  brushes[#brushes + 1] = { name = "field", pos = Vec(0, -0.2, 0), size = Vec(R.field, 0.5, R.field), material = "grass" }
  -- the plaza in the park's middle (the centre crates drop on it)
  local sq = R.square / 2
  brushes[#brushes + 1] = { name = "square", pos = Vec(0, 0.06, 0), size = Vec(R.square, 0.02, R.square), material = "concrete" }
  shared.cb.noGrassRect(-sq - 0.3, -sq - 0.3, sq + 0.3, sq + 0.3)
  local P, L, W, G = R.park, R.loop, R.road / 2, R.gateOff
  for k = 0, 3 do
    -- the loop street round the park: four strips laid as a pinwheel (no two overlap, no flicker)
    slab("loop " .. k, -P, P, P + L, P + L, 0.055, "concrete", k, true)
    -- the street from the loop out to the gate of the base at +x turned k (its gate GATE_OFF to the side: z = -G)
    slab("street " .. k, P + L, -G - W, R.radius - 10.2, -G + W, 0.055, "concrete", k, true)
    -- a path from the plaza out to the loop, in line with the street
    -- (dirt: a park path, its steps sound of dirt, Kees 10 Dec)
    slab("path " .. k, sq, -G - R.path / 2, P, -G + R.path / 2, 0.058, "dirt", k, true)
  end
  brushes[#brushes + 1] = { name = "drop centre", pos = Vec(0, 0.07, 0), size = Vec(R.square - 4, 0, R.square - 4) }
  local spots = { 1, 2, 3, 4, 5, 6, 7, 8 } -- red and blue face each other (and green and yellow, orange and purple, ...)
  -- a spot at angle phi (degrees, from +x toward +z) out at the radius, its gate (+x in levels/base) to the middle:
  -- the engine's yaw turns +x to (cos y, -sin y), so y = 180 - phi
  local function spotAt(phi)
    local r = math.rad(phi)
    local x, z = R.radius * math.cos(r), R.radius * math.sin(r)
    if math.abs(x) < 1e-6 then x = 0 end
    if math.abs(z) < 1e-6 then z = 0 end
    return { pos = Vec(x, 0, z), yaw = (180 - phi + 180) % 360 - 180, phi = phi }
  end
  local SPOT = { -- radius out along -x, +x, +z, -z, then the four diagonals
    spotAt(180), spotAt(0), spotAt(90), spotAt(-90), spotAt(135), spotAt(-45), spotAt(45), spotAt(-135),
  }
  -- a diagonal base's street: the same street as the base at +x has (along x at z = -GATE_OFF), turned to its spot
  -- (a brush turned by -phi: the engine's yaw), from the loop's corner out to its gate; 1 mm over the loop (no flicker)
  for i = 5, teams do
    local e = SPOT[spots[i]]
    local r = math.rad(e.phi)
    local cs, sn = math.cos(r), math.sin(r)
    local x0, x1 = (P + L) * 1.2, R.radius - 10.2
    local mx, mz = (x0 + x1) / 2, -G
    local cx, cz = mx * cs - mz * sn, mx * sn + mz * cs
    brushes[#brushes + 1] = { name = "street " .. (i - 1), pos = Vec(cx, 0.056, cz), size = Vec(x1 - x0, 0.01, 2 * W), yaw = -e.phi,
                              material = "concrete" }
    local h = math.max(x1 - x0, 2 * W) / 2 + 0.3
    shared.cb.noGrassRect(cx - h, cz - h, cx + h, cz + h)
    R.diagonals = R.diagonals or {}
    R.diagonals[#R.diagonals + 1] = { a = Vec(x0 * cs - mz * sn, 0, x0 * sn + mz * cs), b = Vec(x1 * cs - mz * sn, 0, x1 * sn + mz * cs), half = W }
  end
  for i = 1, teams do
    local e = SPOT[spots[i]]
    entities[#entities + 1] = { class = "func_instance", pos = e.pos, yaw = e.yaw, props = { file = "base", ["$team"] = TEAM_ORDER[i] } }
  end
  return { grid = 0.5, brushes = brushes, entities = entities }
end

-- shared.cb.mapForTeams(name, teams) -> a level table (blockout.define's form) of a map made in the editor, with `teams`
-- bases (1 to 4) whatever the map (Kees 2026-12-09: "the maps should be able to handle from 1 to 4 teams, and it doesn't
-- matter how big or small the map is ... you don't need to tie them together"). Red, blue, green, yellow in that order:
-- a base past the count is left out (its walls, house, pad, computer and side drop: every brush whose name says that
-- team), and a team the map has no base for gets levels/base on the map's spot for it (SPOTS), its gate to the middle.
-- nil when the level can't be read.
local SPOTS = {
  -- the arena: red and blue are its own (x -30 and 30); green and yellow face each other across the middle
  arena = { green = { pos = Vec(0, 0, 27), yaw = 90 }, yellow = { pos = Vec(0, 0, -27), yaw = -90 } },
}
local ANY = { red = true, blue = true, green = true, yellow = true }
shared.cb.mapForTeams = function(name, teams)
  teams = math.max(1, math.min(4, math.floor(tonumber(teams) or 2)))
  local ok, lv = pcall(blockout.read, name)
  if not ok or not lv then return nil end
  local keep, has = {}, {}
  for i = 1, teams do keep[TEAM_ORDER[i]] = true end
  local brushes, entities = {}, {}
  for _, b in ipairs(lv.brushes) do
    local out = false
    for word in ((b.name or ""):lower()):gmatch("%a+") do
      if ANY[word] then
        if keep[word] then has[word] = true else out = true end
      end
    end
    if not out then brushes[#brushes + 1] = b end
  end
  for _, e in ipairs(lv.entities) do entities[#entities + 1] = e end
  for i = 1, teams do
    local team = TEAM_ORDER[i]
    local spot = not has[team] and SPOTS[name] and SPOTS[name][team]
    if spot then
      entities[#entities + 1] = { class = "func_instance", pos = spot.pos, yaw = spot.yaw, props = { file = "base", ["$team"] = team } }
    elseif not has[team] then
      print(string.format("_mapgen.lua: %s has no spot for a %s base (%d teams): left out", name, team, teams))
    end
  end
  return { grid = lv.grid, brushes = brushes, entities = entities }
end

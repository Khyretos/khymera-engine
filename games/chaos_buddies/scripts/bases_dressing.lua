-- (KHY_OPTION_PERFOFF=dressing leaves it out: _mapgen.lua)
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)
if shared.cb and shared.cb.perfOff and shared.cb.perfOff("dressing") then shared.cb.parking = {}; return end
-- bases_dressing.lua: makes each base read as a real base (Kees: roof, decoration, ground inside,
-- a road from the gate to the house door, a parking spot by the gate for a vehicle later).
--   * the roof is arena.lua's (a concrete roof on the house's beams, part of the house: it falls with it)
--   * ground: gravel yard inside the walls, a concrete floor in the house, a gravel forecourt outside the gate
--   * a road from the gate to the house door, with a dashed centre line
--   * a parking spot outside, right beside the gate: shared.cb.parking[team] = {pos, facing, size}
--   * Synty props: radio tower, floodlights, a small container, pallets, a cable spool, barrels, barriers
-- Everything is laid out for the red base and turned through the middle for blue (the level mirrors so).
-- Ground pieces are models only (no collision): the level's field still carries everything.

local BR = "POLYGON_BattleRoyale/"
models.limit(4000)

-- red's coordinates -> the team's (blue is red turned 180 degrees about the middle)
-- a spot given in the arena's red base, in `team`'s base of whatever map (arena.lua shared.cb.baseAt: every base is that
-- one moved and turned; the Ring's four, Map 1's, the arena's blue turned half round)
local function at(team, x, z) return shared.cb.baseAt(team, x, z) end
local function turn(team, yaw) return shared.cb.baseTurn(team, yaw or 0) end
-- every base the map has (arena.lua: the Ring has four)
local TEAMS = {}
for _, id in ipairs(shared.cb.teams or { "red", "blue" }) do if shared.cb.bases[id] then TEAMS[#TEAMS + 1] = id end end

local cache = {}
local function load(name)
  if cache[name] == nil then
    cache[name] = models.load(name) or false
    if not cache[name] then print("bases_dressing: no " .. name .. ", left out") end
  end
  return cache[name] or nil
end

local GROUP = setmetatable({}, { __index = function(_, team) return tostring(team):gsub("^%l", string.upper) .. " base" end })

-- What you walk on (Kees 10 Dec: "no concrete footstep heard"; PC check: the tiles are pictures with no collision, so
-- every step in the base landed on the map's grass field under them): each rectangle also gets a thin invisible floor of
-- its own sound material, its top at the tiles' height (a centimetre or two, which the walk steps onto).
local SOUND = audio and audio.materials and audio.materials() or {}
local SURFACE = { ["models/ground_concrete.obj"] = SOUND.Concrete, ["models/ground_gravel.obj"] = SOUND.Dirt }
local FLOOR_T = 0.05 -- m thick (its top is the tile's height)

-- A base's turn: quarter turns swap a box's x and z, what is over the quarter is the box's yaw (G506: the Ring's 8 bases
-- every 45 degrees)
local function square(team)
  local Y = turn(team, 0)
  local q = math.floor(Y / 90 + 0.5)
  return q % 2 == 1, Y - q * 90
end

-- A rectangle (red's coordinates) filled with tiles of `model`, each about `size` metres.
local function tiles(team, model, x0, z0, x1, z1, size, y, what, texture)
  local m = load(model)
  if not m then return 0 end
  x0, x1 = math.min(x0, x1), math.max(x0, x1)
  z0, z1 = math.min(z0, z1), math.max(z0, z1)
  local swap, off = square(team)
  local function sized(w, d) if swap then return d, w end return w, d end
  if SURFACE[model] then
    -- its top at the tiles' height (the whole base's ground is lifted onto the field's top, lift() below)
    local top = y
    local cx, cz = at(team, (x0 + x1) / 2, (z0 + z1) / 2)
    local w, d = sized(x1 - x0, z1 - z0)
    physics.box { pos = Vec(cx, top - FLOOR_T / 2, cz), size = Vec(w, FLOOR_T, d), yaw = off, static = true,
                  visible = false, material = SURFACE[model] }
  end
  local nx = math.max(1, math.floor((x1 - x0) / size + 0.5))
  local nz = math.max(1, math.floor((z1 - z0) / size + 0.5))
  local sx, sz = (x1 - x0) / nx, (z1 - z0) / nz
  local w, d = sized(sx, sz)
  for i = 1, nx do
    for j = 1, nz do
      local cx, cz = at(team, x0 + (i - 0.5) * sx, z0 + (j - 0.5) * sz)
      local t = models.spawn(m, { pos = Vec(cx, y, cz), scale = Vec(w, 1, d), yaw = off,
        group = GROUP[team] .. "/" .. what })
      if texture and models.texture then models.texture(t, texture) end
    end
  end
  return nx * nz
end

-- One painted line or patch (red's coordinates), stretched to the rectangle.
local function paint(team, x0, z0, x1, z1, y, tint)
  local m = load("models/ground_paint.obj")
  if not m then return end
  local cx, cz = at(team, (x0 + x1) / 2, (z0 + z1) / 2)
  local swap, off = square(team)
  local w, d = math.abs(x1 - x0), math.abs(z1 - z0)
  if swap then w, d = d, w end
  models.spawn(m, { pos = Vec(cx, y, cz), scale = Vec(w, 1, d), yaw = off, tint = tint, group = GROUP[team] .. "/Road paint" })
end

-- A dashed line from a to b (red's coordinates, along x or along z).
local function dashes(team, ax, az, bx, bz, y)
  local len = math.max(math.abs(bx - ax), math.abs(bz - az))
  local n = math.floor(len / 2)
  local dx, dz = (bx - ax) / len, (bz - az) / len
  for k = 0, n - 1 do
    local s0, s1 = k * 2 + 0.5, k * 2 + 1.5
    local x0, z0, x1, z1 = ax + dx * s0, az + dz * s0, ax + dx * s1, az + dz * s1
    if dx ~= 0 then z0, z1 = az - 0.06, az + 0.06 else x0, x1 = ax - 0.06, ax + 0.06 end
    paint(team, x0, z0, x1, z1, y)
  end
end

-- A Synty prop standing on the ground (red's coordinates); solid ones get an invisible box to bump into.
local function prop(team, name, x, z, yaw, solid, scale)
  local m = load(BR .. name)
  if not m then return end
  scale = scale or 1
  local lo, hi = models.bounds(m)
  local X, Z = at(team, x, z)
  local Y = turn(team, yaw or 0)
  models.spawn(m, { pos = Vec(X, -lo.y * scale, Z), yaw = Y, scale = scale, group = GROUP[team] .. "/Props" })
  if solid then
    local s = (hi - lo) * scale
    local quarter = math.floor(Y / 90 + 0.5) % 2 == 1
    physics.box { pos = Vec(X, s.y / 2, Z), size = quarter and Vec(s.z, s.y, s.x) or s, static = true, visible = false }
  end
end

local ROAD_Y0, FLOOR_Y0, YARD_Y0, PAINT_Y0 = 0.017, 0.015, 0.012, 0.021 -- (over the field's top: lift())
local GRAVEL = "models/ground_gravel.obj"
local CONCRETE = "models/ground_concrete.obj"
shared.cb = shared.cb or {}
shared.cb.parking = {}

-- The base's ground drawn on the field's top (PC check 10 Dec: the map's grass field is 5 cm high and the tiles were
-- drawn at 1-2 cm, so feet stood 4 cm over the tiles): every height below is lifted by where the field's top is, read
-- once per base in the yard before anything else stands there.
local function lift(team)
  if not physics.raycast then return 0 end
  local x, z = at(team, -23, -10)
  local hit = physics.raycast(Vec(x, 1, z), Vec(0, -1, 0), 1.5)
  local hy = hit and hit.pos and hit.pos.y
  if hy and hy > YARD_Y0 and hy < 0.15 then return hy + 0.002 - YARD_Y0 end
  return 0
end

local count = 0
for _, team in ipairs(TEAMS) do
  local L = lift(team)
  local ROAD_Y, FLOOR_Y, YARD_Y, PAINT_Y = ROAD_Y0 + L, FLOOR_Y0 + L, YARD_Y0 + L, PAINT_Y0 + L
  if L > 0 then print(string.format("bases_dressing: %s base ground drawn %.1f cm up, on the field's top", team, L * 100)) end
  -- 4. ground inside: the gravel yard, the house's concrete floor
  count = count + tiles(team, GRAVEL, -39.85, -12.85, -20.15, 12.85, 3, YARD_Y, "Yard")
  count = count + tiles(team, CONCRETE, -37.85, -9.85, -30.15, -2.15, 2.6, FLOOR_Y, "House floor")
  -- 5. the gravel forecourt outside the gate (the side drop zone is on it) ...
  count = count + tiles(team, GRAVEL, -19.85, 0.3, -11.85, 10.3, 3, YARD_Y, "Forecourt")
  -- ... the road: in through the gate (z 7), along the yard, to the house door (x -30, z -6)
  count = count + tiles(team, CONCRETE, -26, 5.5, -18.3, 8.5, 3, ROAD_Y, "Road")           -- gate stretch
  count = count + tiles(team, CONCRETE, -27.5, -7.5, -24.5, 5.5, 3, ROAD_Y, "Road")         -- along the yard
  count = count + tiles(team, CONCRETE, -30.15, -7.5, -27.5, -4.5, 2.65, ROAD_Y, "Road")    -- to the door
  dashes(team, -18.3, 7, -26, 7, PAINT_Y)
  dashes(team, -26, 7, -26, -6, PAINT_Y)
  dashes(team, -26, -6, -30.1, -6, PAINT_Y)
  -- the parking spot: right beside the gate, nose out to the field, 2.6 x 5 m, white lines on three sides
  count = count + tiles(team, CONCRETE, -19.75, 0.8, -14.75, 3.4, 2.6, ROAD_Y, "Parking")
  local white = Vec(1, 1, 1)
  paint(team, -19.75, 0.8, -14.75, 0.92, PAINT_Y, white)
  paint(team, -19.75, 3.28, -14.75, 3.4, PAINT_Y, white)
  paint(team, -19.75, 0.8, -19.63, 3.4, PAINT_Y, white)
  -- a yellow box in the bay: "a vehicle goes here"
  paint(team, -17.6, 1.7, -16.9, 2.5, PAINT_Y, Vec(1.0, 0.82, 0.2))
  local px, pz = at(team, -17.25, 2.1)
  local nx, nz = at(team, -16.25, 2.1) -- nose out to the field: +x in the red base, turned with the base
  shared.cb.parking[team] = { pos = Vec(px, 0, pz), facing = Vec(nx - px, 0, nz - pz), size = shared.cb.baseSize(team, Vec(5, 0, 2.6)) }

  -- the decoration (radio tower, floodlights, container, barriers, pallets, barrels) is props.lua's now
end
local _ = prop
print(string.format("bases_dressing: %d ground tiles, roads, parking spots and props in both bases; parking red at %.1f %.1f",
  count, shared.cb.parking.red.pos.x, shared.cb.parking.red.pos.z))

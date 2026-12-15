-- warehouse.lua: the house in each base as a two-floor warehouse (Kees 2026-11-28: "fill the base with
-- more stuff, make it look like a real warehouse, and make it have 2 floors so you can watch over the level").
--
-- The building itself is the level's (levels/arena.level.json, arena.lua builds it breakable):
--   walls 8 m high, "red house roof upper floor" + "red house roof stair landing" at 4.2 m,
--   "red house stair wall" closing the stair lane off the ground floor room, upper windows
--   ("red house window ..." cuts) toward the field and the yard, a concrete roof on top.
-- This script adds what is not part of the breakable house:
--   * steel stairs in the lane along the right wall (x -31.2 at the bottom to -36.8 at the top)
--   * a yellow railing on the upper floor along the stairwell
--   * a lamp on each floor
--   * warehouse props: tall racks along the outer front wall, shelves, pallets, boxes, barrels,
--     planks, a generator; inside on both floors and in the yard
-- Things on the upper floor fall when the floor under them is blown away (checked twice a second).
-- Laid out in the arena's red base; every other base is that one moved and turned (shared.cb.baseAt).
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)

local C, BR = "POLYGON_Construction/", "POLYGON_BattleRoyale/"
local FLOOR2 = 4.2 -- the upper floor's top (the level's "red house roof upper floor")
local GROUP = setmetatable({}, { __index = function(_, team) return tostring(team):gsub("^%l", string.upper) .. " base" end })
local M = audio and audio.materials() or {}
local STEEL_SOUND = M.Steel or M.Metal or 0
local STEEL, YELLOW = Vec(0.34, 0.37, 0.4), Vec(0.95, 0.75, 0.12)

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
    if not cache[name] then print("warehouse: no " .. name .. ", left out") end
  end
  return cache[name] or nil
end

local upstairs = {} -- {body, inst, size, x, z, yaw, scale, lift, color}: they fall with the floor
local count = 0

-- A model standing at height y (red's coordinates), with an invisible box to bump into.
local function prop(team, name, x, z, yaw, y, scale)
  local m = load(name)
  if not m then return end
  y, scale = y or 0, scale or 1
  local lo, hi = models.bounds(m)
  local X, Z = at(team, x, z)
  local Y = turn(team, yaw or 0)
  local inst = models.spawn(m, { pos = Vec(X, y - lo.y * scale, Z), yaw = Y, scale = scale, group = GROUP[team] .. "/Warehouse" })
  local s = (hi - lo) * scale
  local size = (math.floor(Y / 90 + 0.5) % 2 == 1) and Vec(s.z, s.y, s.x) or s
  local off = Y - math.floor(Y / 90 + 0.5) * 90 -- a base off square (G506)
  local body = physics.box { pos = Vec(X, y + s.y / 2, Z), size = size, yaw = off, static = true, visible = false }
  count = count + 1
  if y > 1 then
    upstairs[#upstairs + 1] = { body = body, inst = inst, size = size, x = X, z = Z, yaw = Y, off = off, scale = scale,
                                lift = -lo.y * scale - s.y / 2 }
  end
end

-- A plain steel block (red's coordinates; a half turn keeps its size).
local function block(team, x, y, z, size, color, up)
  local X, Z = at(team, x, z)
  size = shared.cb.baseSize(team, size)
  local off = shared.cb.baseOff and shared.cb.baseOff(team) or 0
  local body = physics.box { pos = Vec(X, y, Z), size = size, yaw = off, color = color, static = true, material = STEEL_SOUND }
  if up then upstairs[#upstairs + 1] = { body = body, size = size, x = X, z = Z, off = off, color = color } end
end

for _, team in ipairs(TEAMS) do
  -- the stairs: 16 steps of 26 cm up to the landing, each with a yellow nosing on its front edge
  local STEPS, RUN, LANE_Z = 16, 5.6, -9.35
  local rise, tread = FLOOR2 / STEPS, RUN / STEPS
  for k = 1, STEPS do
    local top = k * rise
    local x = -31.2 - (k - 0.5) * tread
    local h = math.min(top, 0.45)
    block(team, x, top - h / 2, LANE_Z, Vec(tread + 0.01, h, 0.98), STEEL)
    block(team, x + tread / 2 - 0.03, top + 0.006, LANE_Z, Vec(0.05, 0.012, 0.98), YELLOW)
  end
  -- Kees 15 Dec 20:36 + 20:53 (newest build: "the stairs walking is still bad"; "use just the regular slope one ... you
  -- should be able to run up the stairs"): an unseen ramp over the flight, its top through every step's front edge, so
  -- the body walks and runs it as a slope (the capsule climbed each 26 cm step in a burst: the clunk). The steps stay
  -- the picture. It rises toward -x here (a wedge rises toward +z: yaw -90), from one tread before the first step to the
  -- last step's front edge. KHY_OPTION_STAIR_RAMP=0: the steps only (before).
  if khy.option("stair_ramp") ~= "0" and physics.wedge then
    local x0, x1 = -31.2 + tread, -31.2 - (STEPS - 1) * tread
    local X, Z = at(team, (x0 + x1) / 2, LANE_Z)
    physics.wedge { pos = Vec(X, FLOOR2 / 2, Z), size = Vec(0.98, FLOOR2, x0 - x1), yaw = turn(team, -90), static = true,
                    visible = false, material = STEEL_SOUND }
    if team == TEAMS[1] then print(string.format("warehouse: stairs ramp %.2f m long, %.1f deg (walked as a slope)", x0 - x1, math.deg(math.atan(FLOOR2, x0 - x1)))) end
  end

  -- the railing along the stairwell on the upper floor (the hole is z -9.85..-8.85, x -36.8..-30.15)
  for i = 0, 4 do
    block(team, -36.75 + i * 6.55 / 4, FLOOR2 + 0.5, -8.8, Vec(0.06, 1.0, 0.06), YELLOW, true)
  end
  block(team, -33.475, FLOOR2 + 1.0, -8.8, Vec(6.6, 0.06, 0.06), YELLOW, true)
  block(team, -33.475, FLOOR2 + 0.5, -8.8, Vec(6.6, 0.05, 0.05), YELLOW, true)

  -- a lamp under each ceiling
  if light and light.point and not shared.cb.perfOff("lamps") then
    for _, y in ipairs({ 3.7, 7.7 }) do
      local X, Z = at(team, -34, -5.5)
      block(team, -34, y + 0.12, -5.5, Vec(0.9, 0.08, 0.25), Vec(0.95, 0.95, 0.9))
      light.point { pos = Vec(X, y - 0.2, Z), color = Vec(1, 0.92, 0.78), intensity = 3, range = 9 }
    end
  end

  -- the shelves, boxes, barrels, pallets and planks are props.lua's now: one real prop each, loose or breakable
end
local _ = prop -- (kept for things that stand still upstairs; props.lua has the rest)

-- The upper floor gone under a thing: it falls (a loose body, the model following it).
local function supported(u)
  -- from just under the floor slab up into it (the thing's own box starts above the floor, out of
  -- reach), at its middle and four points round it: the floor's strips have 2 cm gaps between them
  local dx, dz = math.min(0.3, u.size.x * 0.4), math.min(0.3, u.size.z * 0.4)
  for _, o in ipairs({ { 0, 0 }, { dx, dz }, { -dx, dz }, { dx, -dz }, { -dx, -dz } }) do
    if physics.raycast(Vec(u.x + o[1], FLOOR2 - 0.3, u.z + o[2]), Vec(0, 1, 0), 0.25) then return true end
  end
  return false
end
local function fall(u)
  local p = physics.position(u.body)
  physics.remove(u.body)
  u.body = physics.box { pos = p, size = u.size, yaw = u.off or 0, density = 400, static = false,
    visible = u.inst == nil, color = u.color, material = STEEL_SOUND }
  u.falling = true
  print(string.format("warehouse: no floor under the thing at %.1f %.1f any more: it falls", u.x, u.z))
end

local nextCheck = khy.time() + 2 -- the house's pieces settled in the world first
-- (G610: all of them every 0.5 s, 5 rays each, was a spike that doubled with 8 bases) a slice each frame, every one
-- about twice a second at 60 fps
local cursor = 0
hook.Add("Think", "cb.warehouse", function()
  local now = khy.time()
  local n = #upstairs
  if now >= nextCheck and n > 0 then
    for _ = 1, math.ceil(n / 30) do
      cursor = cursor % n + 1
      local u = upstairs[cursor]
      if not u.falling and not supported(u) then fall(u) end
    end
  end
  for _, u in ipairs(upstairs) do
    if u.falling and u.inst and physics.valid(u.body) then
      local r = physics.rotation(u.body)
      models.move(u.inst, physics.position(u.body) + Vec(0, u.lift, 0), u.yaw - (u.off or 0) + r.y, u.scale)
    end
  end
end)

print(string.format("warehouse: stairs, railing, lamps and %d props in both bases (%d things on the upper floors)",
  count, #upstairs))

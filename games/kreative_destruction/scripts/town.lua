-- town.lua: the second level (G156: main menu -> tutorial (the hut) -> congratulations -> the town). "Continue to
-- town" on job.lua's summary, or "The town" in the main menu's Play list, takes you there: a place of its own 200 m
-- east of the yard, on its own ground with a road, three wooden huts (the first job's hut again, quick money) and
-- two brick houses on steel posts under a steel ring beam and a concrete roof (Kees 2026-11-26: "houses which will
-- have steel beams, so people can experiment with that"). The computer and the skip come with you. Every piece
-- pays at the skip like the hut's. A house's steel stays whole: a hammer only rings off it (the grinder cuts it).
--
-- What you can edit, and where: TOWN below (where it is, where each building stands, the house's size and materials).
-- Runs hook "TownBuilt" (the list of structure ids) once; shared.town holds them; shared.enterTown() goes there.
if not breakable or not breakable.structure then return end

local O = Vec(200, 0, 0) -- the town's middle: far enough that the yard is out of sight
local TOWN = {
  origin = O,
  huts = { O + Vec(-10, 0, -8), O + Vec(0, 0, -8), O + Vec(10, 0, -8) },
  houses = { O + Vec(-8, 0, -21), O + Vec(8, 0, -21) },
  start = O + Vec(0, 0, 9), facing = Vec(0, 0, -1),
  -- the road along the front: the site's Synty road tiles (5 m wide) over a floor box as wide; no grass blades on it
  -- (phone n108: a bare dark box with the land's grass blades sticking up through it)
  -- (phone n110: nearly black; a box's colour is lit darker than the site's painted ground, so these are lighter than
  -- they look: color 0.22 grey drew (20, 23, 30) on the phone against the site road's (76, 78, 81)). `lift`: the tiles'
  -- top this far over the floor box (0.8 cm let the box show through on the phone).
  road = { model = "SM_Env_Road_01", z = 9, width = 5, length = 70, color = Vec(0.62, 0.62, 0.64), lift = 0.03 },
  -- grass, flat green with no blades (the land ends mid-town); 0.36, 0.45, 0.30 drew a dark grey-green on the phone
  ground = { z = -8, size = Vec(70, 0.5, 50), sink = 0.6, color = Vec(0.48, 0.62, 0.28) },
  skip = O + Vec(9, 0, 2), computer = O + Vec(-9, 0, 2),
  house = { width = 6.0, depth = 5.0, height = 2.8, wall = 0.24, post = 0.2, brick = 0.22, roof = 0.2,
            door = { width = 1.0, height = 2.1 }, window = { width = 1.2, height = 1.0, sill = 0.9 } },
}

-- A brick house's parts, from the middle of its floor (the same part table hut.lua makes).
local function houseParts()
  local h = TOWN.house
  local parts = {}
  local function part(pos, size, material, chunk, grain)
    parts[#parts + 1] = { pos = pos, size = size, material = material, chunk = chunk or 0, grain = grain or "y" }
  end
  local W, D, H, t, P = h.width, h.depth, h.height, h.wall, h.post
  local hx, hz = W / 2, D / 2
  -- Steel posts at the corners and in the middle of the long walls, full height, whole (chunk 0).
  for _, c in ipairs({ { -1, -1 }, { 1, -1 }, { -1, 1 }, { 1, 1 }, { 0, -1 }, { 0, 1 } }) do
    part(Vec(c[1] * (hx - P / 2), H / 2, c[2] * (hz - P / 2)), Vec(P, H, P), "steel", 0, "y")
  end
  -- Brick walls between the posts, cut round a hole {a0, a1, y0, y1} (along the wall).
  local function wall(alongX, fixed, a0, a1, hole)
    local function box(p0, p1, y0, y1)
      if p1 - p0 > 0.05 and y1 - y0 > 0.05 then
        local mid, len = (p0 + p1) / 2, p1 - p0
        if alongX then part(Vec(mid, (y0 + y1) / 2, fixed), Vec(len, y1 - y0, t), "brick", h.brick, "x")
        else part(Vec(fixed, (y0 + y1) / 2, mid), Vec(t, y1 - y0, len), "brick", h.brick, "z") end
      end
    end
    if not hole then return box(a0, a1, 0, H) end
    box(a0, hole[1], 0, H)
    box(hole[2], a1, 0, H)
    box(hole[1], hole[2], 0, hole[3])
    box(hole[1], hole[2], hole[4], H)
  end
  local dw, ww, sill = h.door.width, h.window.width, h.window.sill
  local win = { -ww / 2, ww / 2, sill, sill + h.window.height }
  -- Front (+z) and back: two halves each, either side of the middle post.
  wall(true, hz - t / 2, -hx + P, -P / 2, { -hx / 2 - dw / 2, -hx / 2 + dw / 2, 0, h.door.height }) -- front left: the door
  wall(true, hz - t / 2, P / 2, hx - P, { hx / 2 - ww / 2, hx / 2 + ww / 2, sill, sill + h.window.height })
  wall(true, -hz + t / 2, -hx + P, -P / 2)
  wall(true, -hz + t / 2, P / 2, hx - P, { hx / 2 - ww / 2, hx / 2 + ww / 2, sill, sill + h.window.height })
  wall(false, -hx + t / 2, -hz + P, hz - P, win)
  wall(false, hx - t / 2, -hz + P, hz - P, win)
  -- A steel ring beam on the walls, a steel girder across the middle, and a concrete roof on them.
  local rb = 0.18
  part(Vec(0, H + rb / 2, hz - rb / 2), Vec(W, rb, rb), "steel", 0, "x")
  part(Vec(0, H + rb / 2, -hz + rb / 2), Vec(W, rb, rb), "steel", 0, "x")
  part(Vec(-hx + rb / 2, H + rb / 2, 0), Vec(rb, rb, D - 2 * rb), "steel", 0, "z")
  part(Vec(hx - rb / 2, H + rb / 2, 0), Vec(rb, rb, D - 2 * rb), "steel", 0, "z")
  part(Vec(0, H + rb / 2, 0), Vec(rb, rb, D - 2 * rb), "steel", 0, "z")
  part(Vec(0, H + rb + h.roof / 2, 0), Vec(W + 0.3, h.roof, D + 0.3), "concrete", 0.4, "x")
  return parts
end

local built = false
-- G645: town 1 (town1.lua, layout v8) is the town; KHY_OPTION_TOWN_LAYOUT=old builds this old placeholder instead (before)
local function newTown() return shared.town1 and not (khy.option and khy.option("town_layout") == "old") end
local function build()
  if built then return end
  built = true
  if newTown() then
    local ids = shared.town1.build()
    shared.town = ids
    print(("town.lua: town 1 stands: %d buildings"):format(#ids))
    hook.Run("TownBuilt", ids)
    return
  end
  local ids = {}
  shared.structures = shared.structures or {}
  -- Its own ground: grass, and a road along the front where you arrive.
  local M = audio and audio.materials() or {}
  local GR = TOWN.ground
  physics.box { pos = O + Vec(0, -GR.size.y / 2, GR.z), size = GR.size, color = GR.color, material = M.Grass or M.Stone or 0, static = true }
  local R = TOWN.road
  physics.box { pos = O + Vec(0, -0.246, R.z), size = Vec(R.length, 0.5, R.width), color = R.color, material = M.Stone or 0,
    static = true }
  local from, to = O + Vec(-R.length / 2, 0, R.z - R.width / 2), O + Vec(R.length / 2, 0, R.z + R.width / 2)
  local tiles = shared.tileRow and shared.tileRow(R.model, from, to, 0, R.lift) or 0
  -- The land (look.lua's terrain, 400 m) ends at the town's middle: its grass blades grew on the left half only and
  -- through the road. The town's whole ground keeps them off, flat green like the yard (n108 phone).
  shared.bladesKeepOutExtra = shared.bladesKeepOutExtra or {}
  table.insert(shared.bladesKeepOutExtra, { lo = O + Vec(-GR.size.x / 2, -1, GR.z - GR.size.z / 2),
    hi = O + Vec(GR.size.x / 2, 1, GR.z + GR.size.z / 2) })
  -- and the land sinks under the ground box (it came up through it in patches)
  hook.Run("SinkLand", O + Vec(-GR.size.x / 2, 0, GR.z - GR.size.z / 2), O + Vec(GR.size.x / 2, 0, GR.z + GR.size.z / 2), O.y, GR.sink)
  if shared.bladesKeepOutRefresh then shared.bladesKeepOutRefresh() end
  print(("town.lua: the road: %d tiles of %s"):format(tiles, R.model))
  local function add(name, at, parts, cell)
    local id, why = breakable.structure { pos = at, parts = parts, exact = true, fracture = true, cell = cell }
    if not id then
      print(("town.lua: %s could not be built: %s"):format(name, tostring(why)))
      return
    end
    ids[#ids + 1] = id
    if shared.onWallLayers then shared.onWallLayers(id) end -- a building: the camera fade may fade it (00_tuning.lua)
    shared.structures[name] = { id = id, origin = at, parts = parts }
  end
  for i, at in ipairs(TOWN.huts) do
    if shared.hutParts then add("town_hut_" .. i, at, shared.hutParts, 0.05) end
  end
  local hp = houseParts()
  for i, at in ipairs(TOWN.houses) do add("town_house_" .. i, at, hp, 0.08) end
  shared.town = ids
  print(("town.lua: the town stands behind the yard: %d buildings"):format(#ids))
  hook.Run("TownBuilt", ids)
end
-- Go there: build it the first time, then you, the computer and the skip move to it.
local function enter()
  build()
  local st, facing, side = TOWN.start, TOWN.facing, Vec(9, 0, 0)
  local p1, f1
  if newTown() then p1, f1 = shared.town1.start() end
  if p1 then st, facing = p1, f1; side = Vec(facing.z, 0, -facing.x) * 9 end
  player.teleport(st, facing)
  if shared.kit and shared.kit.moveTo then
    if newTown() then shared.kit.moveTo(st + side + facing * 2, st - side + facing * 2) else shared.kit.moveTo(TOWN.computer, TOWN.skip) end
  end
  print("town.lua: you are in the town")
  hook.Run("TownEntered")
end
hook.Add("TownRequested", "town", enter)
shared.buildTown, shared.enterTown = build, enter -- tests

-- The main menu's Play list (main.cpp): "The town" starts there; "Tutorial" (or no menu) starts at the hut.
hook.Add("PlayMode", "town", function(mode)
  if mode == "town" then enter() end
end)
-- KHY_OPTION_TOWN=1 starts in the town (to try it without the menu or the first job).
hook.Add("Init", "town.option", function()
  if khy.option("town") == "1" then timer.Simple(0.1, enter) end
end)

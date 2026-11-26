-- game.lua: the destruction demo's level: a big flat yard. The scenes
-- (walls, the shooting range, ...) are built by DestructionDemoModule in
-- C++; this only lays the ground. It reloads while the game runs.

local M = audio and audio.materials() or {}

local function block(pos, size, color, material)
  return physics.box { pos = pos, size = size, color = color, material = material or M.Stone or 0, static = true }
end

-- The yard: 120 m of packed earth, a low kerb round it.
block(Vec(0, -0.25, 0), Vec(120, 0.5, 120), Vec(0.42, 0.40, 0.36))
local kerb = Vec(0.55, 0.52, 0.48)
block(Vec(0, 0.25, -60), Vec(120, 0.5, 0.5), kerb)
block(Vec(0, 0.25, 60), Vec(120, 0.5, 0.5), kerb)
block(Vec(-60, 0.25, 0), Vec(0.5, 0.5, 120), kerb)
block(Vec(60, 0.25, 0), Vec(0.5, 0.5, 120), kerb)

-- The world round the yard (Kees 2026-11-26 21:00: "generate like a general world around the platform, like
-- with mountains and stuff, so that it at least has a mood"): ridged mountains on every side, a level plain
-- under the yard, grass, rock and snow, and Synty trees and rocks on the slopes (the crowd demo's island,
-- demos/crowd_demo/scripts/island.lua, without its sea). A pack that isn't installed is left out.
local PLAIN = -0.6 -- the plain just under the yard's top (0)
local FLOOR = -2.0 -- the terrain's lowest point
local missing = {}
local function load(packs, name)
  for _, pack in ipairs(packs) do
    local id = models.load(pack .. "/" .. name)
    if id then return id end
    if not missing[pack] then
      missing[pack] = true
      print("destruction world: no " .. pack .. " here, its trees are left out")
    end
  end
  return nil
end
local function scatterAll(packs, names, rule)
  local loaded = {}
  for _, n in ipairs(names) do
    local id = load(packs, n)
    if id then loaded[#loaded + 1] = id end
  end
  local placed = 0
  for i, id in ipairs(loaded) do
    local r = {}
    for k, v in pairs(rule) do r[k] = v end
    r.model = id
    r.density = (rule.density or 1) / #loaded
    r.max = math.floor((rule.max or 5000) / #loaded)
    r.seed = (rule.seed or 1) * 100 + i
    local _, n = terrain.scatter(r)
    placed = placed + (n or 0)
  end
  return placed
end
if terrain and terrain.create then
  local size, height, seed = 900, 140, 7
  local ok, why = terrain.create { size = size, resolution = 513, pos = Vec(0, FLOOR, 0), height = height, seed = seed, ridged = true,
    feature = size * 0.14, roughness = 0.55, plain = 0.2, plainHeight = PLAIN - FLOOR,
    layers = { { name = "grass", color = Vec(0.27, 0.42, 0.16) }, { name = "rock", color = Vec(0.45, 0.44, 0.42) },
      { name = "earth", color = Vec(0.42, 0.36, 0.28) }, { name = "snow", color = Vec(0.93, 0.95, 0.98) } } }
  if ok then
    terrain.flatten(Vec(0, PLAIN, 0), 95 / 0.6, PLAIN) -- the yard and a strip of meadow round it level
    terrain.biomes { seed = seed, blend = 0.05,
      { layer = "snow", height = { PLAIN + 0.6 * height, 1e9 } },
      { layer = "rock", slope = { 34, 90 } },
      { layer = "grass" } }
    local clear = { { pos = Vec(0, 0, 0), radius = 90 } } -- nothing on the yard (120 m square) or right by it
    local n = scatterAll({ "POLYGON_NatureBiomes_MeadowForest" }, { "SM_Env_Tree_Birch_01", "SM_Env_Tree_Meadow_01", "SM_Env_Tree_Meadow_02" },
      { layer = "grass", density = 0.25, maxSlope = 26, maxHeight = PLAIN + 0.3 * height, scale = { 0.8, 1.3 }, sway = 0.25, seed = 1, clear = clear, max = 6000 })
    n = n + scatterAll({ "POLYGON_NatureBiomes_AlpineMountain" }, { "SM_Env_Pine_01", "SM_Env_Pine_02", "SM_Env_Pine_03" },
      { layer = "grass", density = 0.35, maxSlope = 32, minHeight = PLAIN + 0.1 * height, maxHeight = PLAIN + 0.5 * height,
        scale = { 0.8, 1.4 }, sway = 0.2, seed = 2, clear = clear, max = 8000 })
    n = n + scatterAll({ "POLYGON_NatureBiomes_AlpineMountain" }, { "SM_Env_Rock_01", "SM_Env_Rock_03", "SM_Env_Rock_05" },
      { layer = "rock", density = 0.15, align = true, scale = { 1.0, 3.0 }, seed = 3, clear = clear, max = 2000 })
    if n == 0 then
      n = scatterAll({ "POLYGON_Town", "POLYGON_City" }, { "SM_Env_Tree_01", "SM_Env_Tree_02", "SM_Env_Tree_03" },
        { layer = "grass", density = 0.2, maxSlope = 26, scale = { 0.9, 1.4 }, sway = 0.25, seed = 4, clear = clear, max = 6000 })
    end
    print(string.format("destruction world: mountains %d m high round the yard, %d trees and rocks", height, n))
  else
    print("destruction world: no terrain (" .. tostring(why) .. ")")
  end
end

hook.Add("Init", "destruction.sky", function()
  -- Real clouds drifting over the yard, a clear day.
  if weather and weather.set then weather.set("clear", 0) end
  if sky and sky.cloudVolume then sky.cloudVolume(1) end
  if sky and sky.cloudShadows then sky.cloudShadows(1) end
end)

hook.Add("Init", "destruction.hello", function()
  print("Destruction demo: WASD to walk, mouse to look, left click uses the tool in your hands, right click aims, 1-8 or Q/Z picks a tool. The bar at the bottom shows every button. F3: scenes and settings.")
end)

-- The island under the crowd demo (games/crowd_demo/README.md "The island and the sky").
--
-- CrowdDemoModule builds the town or the crowd's world in C++ on flat ground at height 0; this
-- script puts land under and round it: a plain at the middle for what is built there, mountains
-- round the plain, a strip of coast with beaches, and the open sea to the horizon. The weather and
-- the clouds over it are the engine's (weather.*, sky.*).
--
--   hook "CrowdIsland" (on, flat, size, seed): make the island (or take it away when `on` is false),
--     its plain `flat` metres round the middle, `size` metres across
--   hook "CrowdSky" (weather, clouds): weather.set(weather), sky.cloudVolume(clouds) (0 flat, 1 3D)
--   hook "CrowdClock" (on, hour): the day/night clock lights the town at that hour (or lets go)
--
-- Trees come from Synty's NatureBiomes packs when installed (MeadowForest low down, AlpineMountain
-- pines higher up), else POLYGON City's three trees; the land, its paint and the sea are there either way.

local SEA = -3.0     -- the sea's level: the town stands 3 m above it
local FLOOR = -40.0  -- the sea bed (the terrain's lowest point)
local PLAIN = -0.4   -- the plain under what is built (its own ground is at 0; CrowdDemoModule kIslandPlain)

local seaId = nil

-- A model from the first pack that has it, or nil (each missing pack logged once).
local missing = {}
local function load(packs, name)
  for _, pack in ipairs(packs) do
    local id = models.load(pack .. "/" .. name)
    if id then return id end
    if not missing[pack] then
      missing[pack] = true
      kke.log("island: no " .. pack .. " here, its trees are left out")
    end
  end
  return nil
end

-- Scatters every model of a list that loaded, sharing the density and the cap between them.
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

local MEADOW = { "POLYGON_NatureBiomes_MeadowForest" }
local ALPINE = { "POLYGON_NatureBiomes_AlpineMountain" }
local CITY = { "POLYGON_City", "POLYGON_City_SourceFiles" }

local function remove()
  if seaId then water.remove(seaId) end
  seaId = nil
  if terrain.exists() then terrain.remove() end
end

local function build(flat, size, seed)
  remove()
  local height = math.min(420, size * 0.08) -- the mountains over the plain
  terrain.create{ size = size, resolution = 1025, pos = Vec(0, FLOOR, 0), height = height, seed = seed, ridged = true,
                  feature = size * 0.12, roughness = 0.5,
                  island = 0.86, plain = math.min(0.6, flat / (size * 0.5) + 0.12), plainHeight = PLAIN - FLOOR,
                  layers = { { name = "grass", color = Vec(0.25, 0.40, 0.14) }, { name = "rock", color = Vec(0.44, 0.43, 0.41) },
                             { name = "sand", color = Vec(0.78, 0.71, 0.52) }, { name = "snow", color = Vec(0.93, 0.95, 0.98) } } }
  terrain.erode{ droplets = 80000, seed = seed, radius = 4 }
  -- Erosion leaves sediment at the mountains' feet: the plain under what is built level again.
  terrain.flatten(Vec(0, PLAIN, 0), (flat + 10) / 0.6, PLAIN)
  local snowLine, treeLine = PLAIN + 0.62 * height, PLAIN + 0.45 * height
  -- A small blend: it is a share of each range, and the sand's (the sea bed up to the beach) is 40 m.
  terrain.biomes{ seed = seed, blend = 0.05,
                  { layer = "snow", height = { snowLine, 1e9 } },
                  { layer = "rock", slope = { 34, 90 } },
                  { layer = "sand", height = { FLOOR - 1, SEA + 1.0 } }, -- the beaches and the sea bed, under the plain (PLAIN)
                  { layer = "grass" } }
  seaId = water.sea{ level = SEA, wind = 7, direction = 40, choppiness = 0.5, bank = 1.5 }
  -- Trees on the grass round the plain (none on what is built, none in the sea or on the beach).
  local clear = { { pos = Vec(0, 0, 0), radius = flat + 6 } }
  local n = scatterAll(MEADOW, { "SM_Env_Tree_Birch_01", "SM_Env_Tree_Birch_02", "SM_Env_Tree_Meadow_01", "SM_Env_Tree_Meadow_02" },
                       { layer = "grass", density = 0.35, maxSlope = 24, maxHeight = PLAIN + 0.22 * height, scale = { 0.8, 1.3 },
                         sway = 0.25, seed = 1, clear = clear, max = 12000 })
  n = n + scatterAll(ALPINE, { "SM_Env_Pine_01", "SM_Env_Pine_02", "SM_Env_Pine_03", "SM_Env_Pine_04" },
                     { layer = "grass", density = 0.5, maxSlope = 30, minHeight = PLAIN + 0.12 * height, maxHeight = treeLine,
                       scale = { 0.7, 1.4 }, sway = 0.2, seed = 2, clear = clear, max = 14000 })
  n = n + scatterAll(ALPINE, { "SM_Env_Rock_01", "SM_Env_Rock_03", "SM_Env_Rock_05" },
                     { layer = "rock", density = 0.2, align = true, scale = { 1.0, 3.0 }, seed = 3, max = 3000 })
  if n == 0 then
    -- No nature packs: POLYGON City's trees, fewer.
    n = scatterAll(CITY, { "SM_Env_Tree_01", "SM_Env_Tree_02", "SM_Env_Tree_03" },
                   { layer = "grass", density = 0.3, maxSlope = 26, maxHeight = treeLine, scale = { 0.9, 1.4 }, sway = 0.25, seed = 4,
                     clear = clear, max = 9000 })
  end
  kke.log(string.format("island: %.0f m across, mountains %.0f m, %d trees and rocks", size, height, n))
end

hook.Add("CrowdIsland", "island.build", function(on, flat, size, seed)
  if on then build(flat, size, seed) else remove() end
end)

hook.Add("CrowdSky", "island.sky", function(name, clouds)
  if weather then weather.set(name, 0) end
  if sky and sky.cloudVolume then sky.cloudVolume(clouds) end
end)

-- The living town's clock (docs/LIVING_TOWN.md): CrowdDemoModule keeps the time (kke::LifeSim) and
-- sets the hour every frame; here the engine's day/night clock takes over the light (sun, sky, moon
-- at night) when `on`, and lets go when not (the panel's Light row takes over again).
hook.Add("CrowdClock", "island.clock", function(on, hour)
  if not clock then return end
  if on then
    clock.set(hour)
    clock.pause() -- frozen: the town's clock moves it, at whatever speed the panel says
  else
    clock.stop()
  end
end)

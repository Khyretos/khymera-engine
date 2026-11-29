-- The island under the crowd demo (demos/crowd_demo/README.md "The island and the sky").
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
--   hook "CrowdEdge" (edge): the wild ring round the town for the next island (docs/WILDLIFE.md), or nil:
--     edge.lake = {x, z, r}, edge.pads = {{x, z, r}, ...} (the farm's and the cottages' ground),
--     edge.meadows = {{x, z, r}, ...} (grass the grazers eat), edge.trail = {{x, z, r}, ...} (the footpaths
--     to the cottages and the farm, a point every 6 m). The island digs the lake and fills it, levels
--     the pads, keeps trees off all of them, grows grass on the meadows and wears the paths into the grass.
--
-- Trees come from Synty's NatureBiomes packs when installed (MeadowForest low down, AlpineMountain
-- pines higher up), else POLYGON City's three trees; the land, its paint and the sea are there either way.

local SEA = -3.0     -- the sea's level: the town stands 3 m above it
local FLOOR = -40.0  -- the sea bed (the terrain's lowest point)
local PLAIN = -0.4   -- the plain under what is built (its own ground is at 0; CrowdDemoModule kIslandPlain)

local seaId = nil
local lakeId = nil
local edge = nil -- CrowdEdge's ring, or nil

-- A model from the first pack that has it, or nil (each missing pack logged once).
local missing = {}
local function load(packs, name)
  for _, pack in ipairs(packs) do
    local id = models.load(pack .. "/" .. name)
    if id then return id end
    if not missing[pack] then
      missing[pack] = true
      khy.log("island: no " .. pack .. " here, its trees are left out")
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
  if lakeId then water.remove(lakeId) end
  seaId, lakeId = nil, nil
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
  if edge then
    -- The wild ring: the farm's and the cottages' ground level, the lake dug and filled, the meadows open.
    for _, p in ipairs(edge.pads or {}) do
      local x, z, r = p[1], p[2], p[3]
      terrain.flatten(Vec(x, terrain.height(x, z), z), r + 4, terrain.height(x, z), 0.9)
      clear[#clear + 1] = { pos = Vec(x, 0, z), radius = r + 3 }
    end
    for _, m in ipairs(edge.meadows or {}) do
      local x, z, r = m[1], m[2], m[3]
      terrain.smooth(Vec(x, 0, z), r, 0.6)
      clear[#clear + 1] = { pos = Vec(x, 0, z), radius = r }
    end
    for _, t in ipairs(edge.trail or {}) do
      local x, z, r = t[1], t[2], t[3]
      terrain.paint(Vec(x, 0, z), r, "sand", 0.55) -- worn earth
      clear[#clear + 1] = { pos = Vec(x, 0, z), radius = r + 2 }
    end
    if edge.lake then
      local x, z, r = edge.lake[1], edge.lake[2], edge.lake[3]
      local shore = terrain.height(x, z)
      -- A level shore round it, out past the water's square corners (water.lake is a square the bowl shapes).
      terrain.flatten(Vec(x, shore, z), (r + 4) * 1.42 + 8, shore, 0.9)
      terrain.flatten(Vec(x, shore - 2.5, z), r, shore - 2.5)  -- the bowl
      terrain.smooth(Vec(x, 0, z), r + 6, 0.7)
      lakeId = water.lake{ x = x, z = z, size = r * 2 + 8, level = shore - 0.6, wind = 3, choppiness = 0.2, foam = 0.3, shallows = 1.2, bank = 0.6 }
      clear[#clear + 1] = { pos = Vec(x, 0, z), radius = r + 4 }
    end
  end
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
  -- Grass on the meadows, tufts that bend in the wind and that the grazers crop (terrain.graze).
  local tufts = 0
  if edge and terrain.grass then
    for i, m in ipairs(edge.meadows or {}) do
      local x, z, r = m[1], m[2], m[3]
      local _, c = terrain.grass{ pos = Vec(x, 0, z), radius = r, density = 90, max = 1000, height = 0.45, seed = 50 + i, maxSlope = 35 }
      tufts = tufts + (c or 0)
    end
  end
  khy.log(string.format("island: %.0f m across, mountains %.0f m, %d trees and rocks, %d tufts of grass", size, height, n, tufts))
end

hook.Add("CrowdIsland", "island.build", function(on, flat, size, seed)
  if on then build(flat, size, seed) else remove() end
end)

hook.Add("CrowdEdge", "island.edge", function(ring)
  edge = ring
end)

hook.Add("CrowdSky", "island.sky", function(name, clouds)
  if weather then weather.set(name, 0) end
  if sky and sky.cloudVolume then sky.cloudVolume(clouds) end
end)

-- The living town's clock (docs/LIVING_TOWN.md): CrowdDemoModule keeps the time (khy::LifeSim) and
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

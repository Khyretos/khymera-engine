-- scene_01_land.lua: heightfield land (khy/Terrain.h, docs/TERRAIN.md).
--
-- The bottom layer of every world (docs/PROCEDURAL_WORLDS.md section 2): a grid of heights, 4 bytes
-- a sample, cheap to make, draw and collide with, and as big as you like. Everything else in this
-- demo sits on it or in a hole cut into it. The four small demos are the steps of the recipe in
-- order, each on its own: noise, erosion, a river, biomes. Run them in that order in a game
-- (TERRAIN.md: biomes read the final shape, so they come last).

local MEADOW = "POLYGON_NatureBiomes_MeadowForest"
local NATURE = "POLYGON_Nature"

local LAYERS = {
  { name = "grass", color = Vec(0.26, 0.42, 0.14) }, { name = "rock", color = Vec(0.44, 0.43, 0.40) },
  { name = "dirt", color = Vec(0.38, 0.29, 0.18) }, { name = "snow", color = Vec(0.93, 0.95, 0.98) },
}

-- Trees and rocks from the Synty packs, each kind sharing the density (none if the pack is missing).
local function plant(ctx, rule, pack, names)
  local ids = {}
  for _, n in ipairs(names) do
    local id = ctx.load(pack, n)
    if id then ids[#ids + 1] = id end
  end
  local placed = 0
  for i, id in ipairs(ids) do
    local r = {}
    for k, v in pairs(rule) do r[k] = v end
    r.model, r.density, r.seed = id, (rule.density or 1) / #ids, ctx.seed * 10 + i
    local _, n = terrain.scatter(r)
    placed = placed + (n or 0)
  end
  return placed
end

local function trees(ctx, layer)
  local n = plant(ctx, { layer = layer, density = 0.9, maxSlope = 24, scale = { 0.8, 1.3 }, sway = 0.3, solid = 0.3, max = 1500 },
                  MEADOW, { "SM_Env_Tree_Birch_01", "SM_Env_Tree_Birch_02", "SM_Env_Tree_Meadow_01" })
  if n == 0 then -- the older nature pack
    n = plant(ctx, { layer = layer, density = 0.9, maxSlope = 24, scale = { 0.8, 1.3 }, sway = 0.3, solid = 0.3, max = 1500 },
              NATURE, { "SM_Tree_01", "SM_Tree_02", "SM_Tree_Pine_01" })
  end
  local r = plant(ctx, { layer = "rock", density = 0.6, align = true, scale = { 0.6, 1.5 }, solid = 0.5, max = 600 },
                  NATURE, { "SM_Rock_01", "SM_Rock_02", "SM_Rock_Small_01" })
  ctx.stat("b", string.format("%d trees, %d rocks (terrain.scatter, one draw per kind)", n, r))
end

-- The lowest and highest ground, every 8 m.
local function relief(size)
  local lo, hi = 1e9, -1e9
  for x = -size / 2, size / 2, 8 do
    for z = -size / 2, size / 2, 8 do
      local y = terrain.height(x, z) or 0
      lo, hi = math.min(lo, y), math.max(hi, y)
    end
  end
  return lo, hi
end

local function sounds(ctx)
  ctx.sound("ambience.meadow_day", { loop = true, volume = 0.5, category = "ambience", fade = 2 })
  ctx.sound("ambience.wind_soft", { loop = true, volume = 0.3, category = "ambience", fade = 2 })
end

local SIZE, RES = 256, 257

shared.worldScenes = shared.worldScenes or {}
shared.worldScenes[1] = {
  name = "land", title = "Heightfield land", file = "scene_01_land.lua", docs = "docs/TERRAIN.md",
  algorithm = "A grid of heights from layered noise (fBm), worn by droplet erosion (Beyer 2015)",
  demos = {
    {
      name = "noise hills",
      about = "Layered noise: big hills plus finer and finer detail (octaves). One height every metre over 256 m. Action: rougher or smoother.",
      build = function(ctx)
        local rough = { 0.3, 0.45, 0.6 }
        local k = 2
        local function make()
          ctx.terrain { size = SIZE, resolution = RES, height = 24, seed = ctx.seed, feature = 90, roughness = rough[k], rim = 0.45, layers = LAYERS }
          local lo, hi = relief(SIZE)
          ctx.stat("a", string.format("terrain.create: %d x %d heights, roughness %.2f, %.0f m from lowest to highest", RES, RES, rough[k], hi - lo))
          trees(ctx, "grass")
        end
        make()
        ctx.surround(LAYERS[1].color)
        sounds(ctx)
        ctx.view(Vec(-150, 95, 150), Vec(0, 0, 0))
        ctx.start(Vec(0, (terrain.height(0, 0) or 0) + 1, 0))
        ctx.use("roughness", function() k = k % #rough + 1 make() end)
      end,
    },
    {
      name = "ridges worn by rain",
      about = "Ridged noise makes sharp mountains; 60 000 raindrops then run downhill, cutting gullies and leaving fans of sediment. Action: rain again.",
      build = function(ctx)
        ctx.terrain { size = SIZE, resolution = RES, height = 60, seed = ctx.seed, ridged = true, feature = 150, roughness = 0.45, rim = 0.5, layers = LAYERS }
        local drops = 0
        local function rain(n)
          terrain.erode { droplets = n, seed = ctx.seed + drops, radius = 4 }
          drops = drops + n
          ctx.stat("a", string.format("terrain.erode: %d drops so far (about a second for 100 000 on this grid, at load)", drops))
        end
        rain(60000)
        ctx.surround(LAYERS[1].color)
        local lo, hi = relief(SIZE)
        terrain.biomes { seed = ctx.seed, blend = 0.18, { layer = "snow", height = { lo + 0.78 * (hi - lo), 1e9 } }, { layer = "rock", slope = { 34, 90 } }, { layer = "grass" } }
        trees(ctx, "grass")
        sounds(ctx)
        ctx.view(Vec(-160, hi + 70, 140), Vec(0, lo + (hi - lo) * 0.4, 0))
        ctx.start(Vec(0, (terrain.height(0, 0) or 0) + 1, 0))
        ctx.use("rain again", function() rain(40000) end)
        ctx.weather("rain", 3) -- the rain that wore it (weather.set; it clears when you leave)
      end,
    },
    {
      name = "island and river",
      about = "island = 0.75: the coast wanders with the noise, the land falls to the sea bed past it. terrain.river cuts a bed down from a spring to the sea.",
      build = function(ctx)
        ctx.terrain { size = SIZE, resolution = RES, height = 30, seed = ctx.seed, island = 0.75, feature = 100, layers = LAYERS }
        terrain.erode { droplets = 40000, seed = ctx.seed }
        -- The spring: the highest point near the middle.
        local best, by = Vec(0, 0, 0), -1e9
        for x = -60, 60, 6 do for z = -60, 60, 6 do
          local y = terrain.height(x, z) or 0
          if y > by then best, by = Vec(x, 0, z), y end
        end end
        local river = terrain.river { source = best, width = 6, depth = 1.4, layer = "dirt" } or {}
        terrain.biomes { seed = ctx.seed, blend = 0.2, { layer = "dirt", height = { -1e9, 1.5 } }, { layer = "rock", slope = { 32, 90 } }, { layer = "grass" } }
        ctx.stat("a", string.format("terrain.river: %d points from the spring at (%.0f, %.0f) down to the coast", #river, best.x, best.z))
        trees(ctx, "grass")
        -- The island stands in the open sea (to the horizon) over a sandy bed, so it has no edge to show.
        ctx.surround(Vec(0.55, 0.50, 0.38))
        ctx.sea { level = 0.9, wind = 5, direction = 40, choppiness = 0.4, bank = 1.0 }
        ctx.sound("ambience.water", { loop = true, volume = 0.4, category = "ambience", fade = 2 })
        sounds(ctx)
        ctx.view(Vec(0.1, 230, 40), Vec(0, 0, 0))
        ctx.start(Vec(best.x, by + 1, best.z))
      end,
    },
    {
      name = "biomes",
      about = "terrain.biomes paints every sample by height, slope and moisture (wetter in hollows): snow on top, rock on steep faces, dry and wet grass. Trees then grow on their own layer.",
      build = function(ctx)
        local layers = {
          { name = "grass", color = Vec(0.26, 0.42, 0.14) }, { name = "rock", color = Vec(0.44, 0.43, 0.40) },
          { name = "dry", color = Vec(0.62, 0.55, 0.30) }, { name = "snow", color = Vec(0.93, 0.95, 0.98) },
        }
        ctx.terrain { size = SIZE, resolution = RES, height = 50, seed = ctx.seed, feature = 120, roughness = 0.5, rim = 0.5, layers = layers }
        terrain.erode { droplets = 40000, seed = ctx.seed }
        ctx.surround(layers[1].color)
        local lo, hi = relief(SIZE)
        terrain.biomes { seed = ctx.seed, blend = 0.2,
          { layer = "snow", height = { lo + 0.75 * (hi - lo), 1e9 } },
          { layer = "rock", slope = { 35, 90 } },
          { layer = "dry", moisture = { 0, 0.4 } },
          { layer = "grass" } }
        ctx.stat("a", string.format("snow over %.0f m, rock over 35 degrees, dry grass where moisture < 0.4", lo + 0.75 * (hi - lo)))
        trees(ctx, "grass")
        sounds(ctx)
        ctx.view(Vec(-170, hi + 60, 120), Vec(0, lo + 10, 0))
        ctx.start(Vec(0, (terrain.height(0, 0) or 0) + 1, 0))
      end,
    },
  },
}

-- scene_05_farland.lua: big land round the camera (khy/TerrainStream.h, terrain.stream, docs/TERRAIN.md).
--
-- One heightmap stops at about 2 km. A big world is made of tiles that load round the camera on two
-- worker threads and unload behind it; noise tiles share their edge rows exactly, so there is no
-- seam in the ground or in its light. Each tile's chunks are drawn coarser the farther they are,
-- with skirts hiding the steps between detail levels.
--
-- Next (docs/PROCEDURAL_WORLDS.md phase P4): geometry clipmaps (Losasso & Hoppe 2004), nested rings
-- of the same grid round the camera, each twice as coarse as the one inside, blended over a band so
-- nothing pops. When P4 lands, this scene gets its "level colours" and "transition band" demos;
-- the stream's tiles stay as the data the rings read.

local function info(ctx, tile)
  local t = 0
  ctx.think(function(dt)
    t = t - dt
    if t > 0 then return end
    t = 0.5
    local i = terrain.streamInfo() or {}
    local p = camera.position()
    ctx.stat("a", string.format("tiles: %d loaded, %d loading (%.0f%% of the ones in reach)  ·  camera at %.1f km, %.1f km",
      i.loaded or 0, i.loading or 0, (i.progress or 0) * 100, p.x / 1000, p.z / 1000))
    ctx.stat("b", string.format("tile %d m; ground under the camera: %s", tile, (function()
      local y = terrain.height(p.x, p.z)
      return y and string.format("%.0f m", y) or "not loaded yet"
    end)()))
  end)
end

-- A straight flight of `km` kilometres at `height` metres over the ground, `seconds` long.
local function flight(km, height, seconds)
  local shots = {}
  local n = 8
  for k = 0, n do
    local x = -km * 500 + km * 1000 * k / n
    shots[#shots + 1] = { pos = Vec(x, height, 120 * math.sin(k)), look = Vec(x + 400, height * 0.4, 0), t = seconds * k / n }
  end
  return shots
end

shared.worldScenes = shared.worldScenes or {}
shared.worldScenes[5] = {
  name = "farland", title = "Far land", file = "scene_05_farland.lua", docs = "docs/TERRAIN.md",
  algorithm = "Streamed heightfield tiles round the camera, coarser far away (geometry clipmaps next, phase P4)",
  demos = {
    {
      name = "tiles round the camera",
      about = "32 x 32 tiles of 256 m (8 km a side) exist; only those within 700 m are made, on two workers, and those past 850 m go again. The camera circles: watch the counts.",
      build = function(ctx)
        ctx.stream { tile = 256, resolution = 129, seed = ctx.seed, height = 90, feature = 700, octaves = 5, roughness = 0.5,
                     x = { -16, 15 }, z = { -16, 15 }, loadRadius = 700, unloadRadius = 850, requiredRadius = 200 }
        camera.range(2200)
        info(ctx, 256)
        local shots = {}
        for k = 0, 12 do
          local a = k / 12 * math.pi * 2
          shots[#shots + 1] = { pos = Vec(math.cos(a) * 900, 260, math.sin(a) * 900), look = Vec(math.cos(a + 0.6) * 900, 60, math.sin(a + 0.6) * 900), t = k * 3 }
        end
        ctx.path(shots, { loop = true })
        ctx.start(Vec(0, 150, 0))
        ctx.sound("ambience.wind_strong", { loop = true, volume = 0.4, category = "ambience", fade = 2 })
      end,
    },
    {
      name = "flying 10 km",
      about = "A straight run of 10 km in 50 s (200 m/s): tiles ahead are made before the camera gets there, the ones behind unload. The frame never waits for a tile.",
      build = function(ctx)
        ctx.stream { tile = 256, resolution = 129, seed = ctx.seed + 7, height = 120, feature = 900, octaves = 6, roughness = 0.5,
                     x = { -24, 23 }, z = { -4, 3 }, loadRadius = 900, unloadRadius = 1100, requiredRadius = 250 }
        camera.range(2600)
        info(ctx, 256)
        ctx.path(flight(10, 280, 50), { loop = true })
        ctx.start(Vec(-5000, 300, 0))
        ctx.sound("ambience.wind_strong", { loop = true, volume = 0.45, category = "ambience", fade = 2 })
      end,
    },
    {
      name = "ridged mountains",
      about = "Ridged noise 400 m high over the same tiles, drawn out to 4 km. The far ridges are coarse chunks; normals come from the full heights, so they are lit like the near ones.",
      build = function(ctx)
        ctx.stream { tile = 512, resolution = 129, seed = ctx.seed + 3, height = 400, feature = 1800, octaves = 6, roughness = 0.45, ridged = true,
                     x = { -8, 7 }, z = { -8, 7 }, loadRadius = 2200, unloadRadius = 2600, requiredRadius = 400 }
        camera.range(4500)
        info(ctx, 512)
        ctx.path({ { pos = Vec(-1500, 650, -1500), look = Vec(800, 150, 800), t = 0 },
                   { pos = Vec(1500, 700, -1200), look = Vec(-400, 150, 900), t = 18 },
                   { pos = Vec(1200, 600, 1500), look = Vec(-900, 150, -600), t = 36 },
                   { pos = Vec(-1500, 650, -1500), look = Vec(800, 150, 800), t = 54 } }, { loop = true })
        ctx.start(Vec(0, 500, 0))
        ctx.sound("ambience.wind_strong", { loop = true, volume = 0.5, category = "ambience", fade = 2 })
      end,
    },
  },
}

-- scene_12_one_world.lua: every technique in its place, working as one (task 163, docs/PROCEDURAL_WORLDS.md section 3).
--
-- The other scenes show one brick each. This one runs them in the order the plan hands data on, on ONE piece of land:
--   1. land       terrain.create + terrain.erode: the heightfield is the bottom layer and the truth for heights
--   2. water      terrain.river from the highest spring: the valley the rest avoids
--   3. paint      terrain.biomes, then the town's pad flattened and painted dirt (terrain.flatten, terrain.paint),
--                 so every later stage reads the land as it ends up (one owner per spot)
--   4. town       house.generate: houses along streets, each the house kit's livable house, baked once as a static model
--   5. caves      a voxel world in the hill (ground = "terrain", holes = true): the terrain gives way over it, the cave
--                 walls wear the terrain's own layers (triplanar)
--   6. plants     the kit's low-poly trees and bushes (terrain.treeKit, terrain.bushKit) scattered on the grass layer only,
--                 so none grows on the town's dirt, the river's bed or the rock
--   7. life       effects that belong to the places: a bonfire in the town, fireflies in the wood, fog in the valley
-- Each stage logs its time ("one world: <stage> <ms> ms"). Bricks that are not in this build are skipped with a line saying so
-- (house.generate, terrain.treeKit, terrain.bushKit and the newer effects arrive in separate patches).

local SIZE, RES = 320, 321
local LAYERS = {
  { name = "grass", color = Vec(0.28, 0.44, 0.16) }, { name = "rock", color = Vec(0.45, 0.44, 0.41) },
  { name = "dirt", color = Vec(0.42, 0.33, 0.22) }, { name = "snow", color = Vec(0.93, 0.95, 0.98) },
}
-- Tunables (named here, the scene's own; the worlds demo has no settings page for them).
local T = {
  height = 34, town = { count = 24, streetLength = 70, pad = 9 }, -- pad: m round each house's middle flattened
  cave = { size = Vec(40, 22, 40), caves = 0.7, caveRadius = 2.2 },
  trees = { density = 0.25, max = 600 }, bushes = { density = 0.5, max = 900 },
  bake = 0.5,                                                -- how far each baked house is simplified
}

local function clock() return (os and os.clock and os.clock() or 0) * 1000 end

local function step(ctx, n, name, fn)
  local t0 = clock()
  local text = fn()
  local ms = clock() - t0
  khy.log(string.format("one world: %s %.0f ms%s", name, ms, text and (": " .. text) or ""))
  ctx.stat(tostring(n), string.format("%d. %s, %.0f ms%s", n, name, ms, text and (": " .. text) or ""))
end

-- The flattest open spot of a size on the land (lowest spread of heights over a grid of samples), away from the middle.
local function flatSpot(half)
  local best, bestSpread = Vec(0, 0, 0), 1e9
  for x = -SIZE / 2 + half + 10, SIZE / 2 - half - 10, 16 do
    for z = -SIZE / 2 + half + 10, SIZE / 2 - half - 10, 16 do
      local lo, hi = 1e9, -1e9
      for dx = -half, half, half / 2 do
        for dz = -half, half, half / 2 do
          local y = terrain.height(x + dx, z + dz) or 0
          lo, hi = math.min(lo, y), math.max(hi, y)
        end
      end
      if hi - lo < bestSpread and lo > 1.5 then best, bestSpread = Vec(x, (lo + hi) / 2, z), hi - lo end
    end
  end
  return best
end

-- The highest point (the spring, and the hill the cave goes into).
local function peak(r)
  local best, by = Vec(0, 0, 0), -1e9
  for x = -r, r, 6 do for z = -r, r, 6 do
    local y = terrain.height(x, z) or 0
    if y > by then best, by = Vec(x, y, z), y end
  end end
  return best
end

shared.worldScenes = shared.worldScenes or {}
shared.worldScenes[12] = {
  name = "one world", title = "One world: every technique in its place", file = "scene_12_one_world.lua", docs = "docs/PROCEDURAL_WORLDS.md",
  algorithm = "The stages in the plan's order on one land: heights, water, paint, town, caves, plants, life",
  demos = {
    {
      name = "one world",
      about = "Land, a river, a generated town on a flattened pad, a cave in the hill, our own trees and bushes on the grass only, and the effects that belong there. Reset: a new seed.",
      build = function(ctx)
        local town, spring
        step(ctx, 1, "land", function()
          ctx.terrain { size = SIZE, resolution = RES, height = T.height, seed = ctx.seed, feature = 110, roughness = 0.5, rim = 0.5, layers = LAYERS }
          terrain.erode { droplets = 50000, seed = ctx.seed }
          return string.format("%d x %d heights, eroded", RES, RES)
        end)
        step(ctx, 2, "water", function()
          spring = peak(90)
          local river = terrain.river { source = Vec(spring.x, 0, spring.z), width = 5, depth = 1.2, layer = "dirt" } or {}
          return string.format("a river of %d points from (%.0f, %.0f)", #river, spring.x, spring.z)
        end)
        local pad
        step(ctx, 3, "paint", function()
          terrain.biomes { seed = ctx.seed, blend = 0.2, { layer = "rock", slope = { 33, 90 } }, { layer = "grass" } }
          pad = flatSpot(T.town.streetLength * 0.5)
          return string.format("rock over 33 degrees; the town's pad at (%.0f, %.0f)", pad.x, pad.z)
        end)
        step(ctx, 4, "town", function()
          if not house or not house.generate then return "house.generate is not in this build (patch G485)" end
          town = house.generate { count = T.town.count, seed = ctx.seed, streetLength = T.town.streetLength }
          -- The town's (0, 0) so that its middle lands on the pad.
          local minX, minZ, maxX, maxZ = 1e9, 1e9, -1e9, -1e9
          for _, lot in ipairs(town.lots) do
            minX, minZ = math.min(minX, lot.plot.min.x), math.min(minZ, lot.plot.min.z)
            maxX, maxZ = math.max(maxX, lot.plot.max.x), math.max(maxZ, lot.plot.max.z)
          end
          local origin = Vec(pad.x - (minX + maxX) / 2, pad.y, pad.z - (minZ + maxZ) / 2)
          -- Flatten and paint under every lot and street first (stage 3's land, finished), then place the houses on it.
          for _, lot in ipairs(town.lots) do
            local c = origin + Vec((lot.plot.min.x + lot.plot.max.x) / 2, 0, (lot.plot.min.z + lot.plot.max.z) / 2)
            terrain.flatten(c, T.town.pad, pad.y)
            terrain.paint(c, T.town.pad, "dirt", 1)
          end
          for _, st in ipairs(town.data.streets) do
            for i = 1, #st.points - 1 do
              local a, b = st.points[i], st.points[i + 1]
              local len = math.sqrt((b[1] - a[1]) ^ 2 + (b[2] - a[2]) ^ 2)
              for s = 0, len, 4 do
                local p = origin + Vec(a[1] + (b[1] - a[1]) * s / math.max(len, 0.01), 0, a[2] + (b[2] - a[2]) * s / math.max(len, 0.01))
                terrain.flatten(p, st.width * 0.7, pad.y)
                terrain.paint(p, st.width * 0.6, "dirt", 1)
              end
            end
          end
          local baked = {}
          for _, lot in ipairs(town.lots) do
            local key = string.format("%s%d_%d", lot.building, lot.units, lot.seed)
            if baked[key] == nil then
              house.plan { type = lot.building, units = lot.units, seed = lot.seed, bake = { file = "models/one_world/" .. key, ratio = T.bake } }
              baked[key] = models.load("models/one_world/" .. key .. ".obj") or false
            end
            if baked[key] then ctx.spawn(baked[key], { pos = origin + Vec(lot.pos.x, 0, lot.pos.z), yaw = lot.yaw }) end
          end
          return string.format("%d buildings, %d homes, %d livable, %d overlaps", town.houses, town.homes, town.livable, town.overlaps)
        end)
        step(ctx, 5, "caves", function()
          local half = T.cave.size * 0.5
          local w = ctx.voxel { name = "hill caves", seed = ctx.seed, ground = "terrain", holes = true,
                                pos = Vec(spring.x - half.x, spring.y - T.cave.size.y + 4, spring.z - half.z), size = T.cave.size,
                                caves = T.cave.caves, caveScale = 10, caveRadius = T.cave.caveRadius, caveDepth = 2, edge = 6, sink = 4,
                                materials = { { name = "grass", layer = "grass", steep = "rock", physics = ctx.M.Grass or ctx.M.Dirt or 0 },
                                              { name = "rock", layer = "rock", physics = ctx.M.Stone or 0 } },
                                deformable = true }
          ctx.diggable(w)
          return "a voxel world in the hill: the terrain gives way over it, its walls wear the terrain's layers"
        end)
        step(ctx, 6, "plants", function()
          if not terrain.treeKit then return "terrain.treeKit is not in this build" end
          local trees, bushes = 0, 0
          local species = { "oak", "birch", "tall oak", "bushy" }
          for i, sp in ipairs(species) do
            local _, n = terrain.scatter { model = terrain.treeKit { species = sp, seed = ctx.seed + i }, layer = "grass", minWeight = 0.7,
                                           density = T.trees.density / #species, maxSlope = 22, scale = { 0.85, 1.2 }, sway = 0.3,
                                           solid = 0.3, max = T.trees.max // #species, seed = ctx.seed * 10 + i }
            trees = trees + (n or 0)
          end
          if terrain.bushKit then
            for i, style in ipairs({ "round", "flowering", "wild" }) do
              local _, n = terrain.scatter { model = terrain.bushKit { style = style, seed = ctx.seed + i }, layer = "grass", minWeight = 0.7,
                                             density = T.bushes.density / 3, maxSlope = 28, scale = { 0.8, 1.25 }, sway = 0.2,
                                             max = T.bushes.max // 3, seed = ctx.seed * 20 + i }
              bushes = bushes + (n or 0)
            end
          end
          return string.format("%d trees, %d bushes on the grass only%s", trees, bushes, terrain.bushKit and "" or " (terrain.bushKit is not in this build)")
        end)
        step(ctx, 7, "life", function()
          local names = {}
          for _, n in ipairs(fx.names and fx.names() or {}) do names[n] = true end
          local made = {}
          local function at(name, pos)
            if names[name] then ctx.fx(name, pos) made[#made + 1] = name end
          end
          at(names.bonfire and "bonfire" or "campfire", pad + Vec(0, 0.05, 0))
          at("fireflies", spring + Vec(30, 0, 30))
          at("ground_fog", Vec(0, (terrain.height(0, 0) or 0) + 0.3, 0))
          return table.concat(made, ", ")
        end)
        ctx.surround(LAYERS[1].color)
        ctx.sound("ambience.meadow_day", { loop = true, volume = 0.5, category = "ambience", fade = 2 })
        ctx.view(Vec(pad.x - 120, pad.y + 80, pad.z - 120), Vec(pad.x, pad.y, pad.z))
        ctx.start(pad + Vec(0, 1, 0))
      end,
    },
  },
}

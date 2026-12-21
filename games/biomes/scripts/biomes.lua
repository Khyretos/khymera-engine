-- biomes.lua: three landscapes from Synty's NatureBiomes packs on the
-- engine's terrain (ENG-F87, games/biomes/README.md, docs/TERRAIN.md).
--
-- Each biome is made the same way, in the order TERRAIN.md asks for:
--   1. terrain.create   the land from a seed
--   2. terrain.erode    rain wears valleys in and leaves fans of sediment
--   3. terrain.river    a channel down from a spring (meadow, alpine), filled by water.river
--   4. terrain.biomes   every height sample painted by height, slope and moisture
--   5. terrain.scatter  each biome's trees, rocks and flowers on its own layer
--   6. terrain.grass    tufts that bend in the wind near the camera's path
-- then a mood and weather, and the camera flies through it. When the flight
-- ends the next biome is built. Keys 1, 2 and 3 jump to one; Space holds.
--
-- Without the packs the land, its paint and the grass are still there and
-- the log says which pack is missing.

local SIZE, RES = 240, 257

-- The camera draws 100 m by default; the land is 240 m across and the flight skims its far side, so ground and trees past
-- 100 m were cut off (G401: rocks floated over a ridge whose far side was clipped, oaks lost their trunks). 400 m draws all of it.
local DRAW_RANGE = 400
-- Phone cost ladder (G401, G464): a run's own knobs, each alone, so the phone can say which part costs the frame. KHY_OPTION_RANGE=<m>
-- (draw range), KHY_OPTION_TREES / FLOWERS / ROCKS / BUSHES / GRASS = 0..1 times that part's density (1 = as designed, 0 = none).
local function knob(name, default) return tonumber(khy.option(name) or "") or default end
local THIN = { trees = knob("trees", 1), flowers = knob("flowers", 1), rocks = knob("rocks", 1), bushes = knob("bushes", 1), grass = knob("grass", 1) }
-- G464 (cheap far trees on the phone, the low-poly road instead of impostor cards): FARKIT=1 keeps the pack's trees only
-- within FARNEAR metres (default 50) of the flight's path and grows the rest as the engine's own low-poly trees
-- (terrain.treeKit, khy/TreeKit.h) of at most FARTRIS triangles (default 800), one per pack tree on its seed, as tall and
-- wide as that tree, in the pack's colours (FARLEAVES=r,g,b overrides them).
-- Off by default until the phone A/B (fps and the picture) says it holds.
local FARKIT = khy.option("farkit") == "1" and terrain.treeKit ~= nil
local FARNEAR = knob("farnear", 50)
local FARTRIS = math.floor(knob("fartris", 800))
-- FARLEAVES=r,g,b: the far trees' leaf colour in every biome (each biome's rule has its own; round 2 numbers are a first match).
local FARLEAVES = nil
do
  local r, g, b = (khy.option("farleaves") or ""):match("^%s*([%d.]+)%s*,%s*([%d.]+)%s*,%s*([%d.]+)")
  if r then FARLEAVES = Vec(tonumber(r), tonumber(g), tonumber(b)) end
end
-- G464 round 3 (phone 5367be345: the far kit trees near-black blocks with little haze; the pack's far trees hazy olive in
-- the meadow, mid-green in the alpine valley): every far colour is lit by FARLIGHT (default 2) and then mixed FARHAZE
-- (0..1, default 0.25) of the way to the biome's haze colour (rule.haze), as a pack crown's open leaves let the haze
-- behind it through and a solid kit crown does not. FARLIGHT=1 FARHAZE=0 give round 2's colours.
local FARLIGHT = knob("farlight", 2)
local FARHAZE = math.max(0, math.min(1, knob("farhaze", 0.25)))
local function farColour(c, haze)
  if not c then return nil end
  local lit = c * FARLIGHT
  local h = haze or lit
  return Vec(math.min(1, lit.x + (h.x - lit.x) * FARHAZE), math.min(1, lit.y + (h.y - lit.y) * FARHAZE), math.min(1, lit.z + (h.z - lit.z) * FARHAZE))
end
hook.Add("Init", "biomes.range", function()
  DRAW_RANGE = knob("range", DRAW_RANGE)
  if camera and camera.range then camera.range(DRAW_RANGE) end
end)

-- A pack's model by name, or nil (once per missing pack, a line in the log).
local missing = {}
local function load(pack, name)
  local id, why = models.load(pack .. "/" .. name)
  if not id and not missing[pack] then
    missing[pack] = true
    khy.log("biomes: " .. pack .. " not installed (" .. tostring(why) .. "): its models are left out")
  end
  return id
end

-- Scatters every model of a list that loaded, sharing the density between them.
local function kindOf(names)
  local n = names[1]:lower() -- SM_Env_Wildflowers_01, SM_Env_Sunflower_01, SM_Env_Bush_Flower_01
  if n:find("flower") then return "flowers" end
  if n:find("tree") or n:find("pine") or n:find("cactus") then return "trees" end
  if n:find("rock") or n:find("pebble") then return "rocks" end
  return "bushes" -- bushes, bramble, mushrooms, ground cover
end

-- A clear list with more circles on the end (a new list: the rule's own is shared).
local function plus(list, more, upTo)
  local out = {}
  for _, c in ipairs(list or {}) do out[#out + 1] = c end
  for k = 1, math.min(upTo or #more, #more) do out[#out + 1] = more[k] end
  return out
end

-- G464: circles of `radius` along the flight (the camera's ground point every 0.75 radius between its shots): inside them
-- the pack's trees stay, outside them the far kit trees stand.
local function nearFlight(shots, radius)
  local out = {}
  local function at(p)
    local g = terrain.height(p.x, p.z) or 0
    out[#out + 1] = { pos = Vec(p.x, g, p.z), radius = radius }
  end
  for i, shot in ipairs(shots) do
    if i > 1 then
      local a, b = shots[i - 1].pos, shot.pos
      local dx, dz = b.x - a.x, b.z - a.z
      local steps = math.max(1, math.ceil(math.sqrt(dx * dx + dz * dz) / (0.75 * radius)))
      for k = 1, steps - 1 do at(Vec(a.x + dx * k / steps, 0, a.z + dz * k / steps)) end
    end
    at(shot.pos)
  end
  return out
end

local farLog = { kit = 0, near = 0 }

local function scatterAll(pack, names, rule)
  rule.kind = rule.kind or kindOf(names)
  local loaded = {}
  for _, n in ipairs(names) do
    local id = load(pack, n)
    if id then loaded[#loaded + 1] = id end
  end
  -- G464 FARKIT=1: the pack's trees near the flight only (each circle leaves out the ones before it, so where they
  -- overlap nothing stands twice), the kit's trees everywhere else.
  local near = FARKIT and rule.far and rule.near or nil
  local placed = 0
  for i, id in ipairs(loaded) do
    local r = {}
    for k, v in pairs(rule) do r[k] = v end
    r.model = id
    r.density = (rule.density or 1) / #loaded * (THIN[rule.kind] or 1)
    r.kind, r.far, r.near = nil, nil, nil
    if r.density <= 0 then goto skip end
    r.seed = (rule.seed or 1) * 100 + i
    if near then
      for k, c in ipairs(near) do
        r.pos, r.radius, r.clear = c.pos, c.radius, plus(rule.clear, near, k - 1)
        local _, n = terrain.scatter(r)
        placed = placed + (n or 0)
        farLog.near = farLog.near + (n or 0)
      end
    else
      local _, n = terrain.scatter(r)
      placed = placed + (n or 0)
    end
    ::skip::
  end
  if near and #loaded > 0 then
    -- G464 round 2 (phone 20392d736: bright blocky kit trees, the far hill nearly bare): one stand-in per pack tree, on the
    -- same seed and density (so the far trees stand where the pack's would have), scaled to that tree's own height and
    -- crown width, in the pack's colours (rule.leaves / rule.bark; FARLEAVES=r,g,b for every biome).
    for i, id in ipairs(loaded) do
      local species = rule.far[(i - 1) % #rule.far + 1]
      local kit = terrain.treeKit{ species = species, seed = (rule.seed or 1) * 10 + i, maxTriangles = FARTRIS,
                                   leaves = FARLEAVES or farColour(rule.leaves, rule.haze), bark = farColour(rule.bark, rule.haze) }
      local plo, phi = models.bounds(id)
      local klo, khi = models.bounds(kit)
      local tallK = (phi.y - plo.y) / math.max(0.5, khi.y - klo.y)
      local wideK = math.max(phi.x - plo.x, phi.z - plo.z) / math.max(0.5, math.max(khi.x - klo.x, khi.z - klo.z))
      local k = 0.5 * (tallK + wideK)
      local r = {}
      for key, v in pairs(rule) do r[key] = v end
      local sc = rule.scale or { 0.8, 1.2 }
      r.model = kit
      r.scale = type(sc) == "table" and { sc[1] * k, sc[2] * k } or sc * k
      r.density = (rule.density or 1) / #loaded * (THIN[rule.kind] or 1)
      r.kind, r.far, r.near, r.leaves, r.bark, r.haze = nil, nil, nil, nil, nil, nil
      r.clear = plus(rule.clear, near)
      r.seed = (rule.seed or 1) * 100 + i -- the pack tree's own seed: the same places
      if r.density > 0 then
        local _, n = terrain.scatter(r)
        placed = placed + (n or 0)
        farLog.kit = farLog.kit + (n or 0)
      end
    end
  end
  return placed
end

local spawned = {}
local waters = {} -- the biome's water.lake and water.river ids, removed with it
local function spawn(pack, name, pos, yaw, scale)
  local id = load(pack, name)
  if not id then return end
  spawned[#spawned + 1] = models.spawn(id, { pos = pos, yaw = yaw or 0, scale = scale or 1 })
end

-- The lowest and highest ground (every 4 m), for snow lines and tree lines
-- that follow the land as erosion left it.
-- Also where the lowest point inside `inner` metres of the middle is (a lake).
local function heights(inner)
  local lo, hi, low, lowAt = 1e9, -1e9, 1e9, Vec(0, 0, 0)
  for x = -SIZE / 2, SIZE / 2, 4 do
    for z = -SIZE / 2, SIZE / 2, 4 do
      local h = terrain.height(x, z)
      lo, hi = math.min(lo, h), math.max(hi, h)
      if inner and math.abs(x) < inner and math.abs(z) < inner and h < low then low, lowAt = h, Vec(x, h, z) end
    end
  end
  return lo, hi, lowAt
end

local function ground(x, z, above)
  return Vec(x, terrain.height(x, z) + (above or 0), z)
end

-- A flight through control points {x, z, metres above ground, look x, z,
-- look above ground [, fov]}. Between them it is filled in every few metres
-- and never lower than 3 m over the ground within 8 m, so the camera
-- crosses ridges instead of going through them.
local function clearance(x, z)
  local top = terrain.height(x, z)
  for _, d in ipairs({ { 8, 0 }, { -8, 0 }, { 0, 8 }, { 0, -8 }, { 6, 6 }, { -6, 6 }, { 6, -6 }, { -6, -6 } }) do
    local h = terrain.height(x + d[1], z + d[2]) -- false past the edge
    if h then top = math.max(top, h) end
  end
  return top + 3
end

-- The shots of a flight (see flight), worked out before the trees go in.
local function plan(points)
  local shots = {}
  for i = 1, #points - 1 do
    local a, b = points[i], points[i + 1]
    local ya, yb = terrain.height(a[1], a[2]) + a[3], terrain.height(b[1], b[2]) + b[3]
    local la, lb = ground(a[4], a[5], a[6]), ground(b[4], b[5], b[6])
    local steps = math.max(1, math.floor(math.sqrt((b[1] - a[1]) ^ 2 + (b[2] - a[2]) ^ 2) / 6))
    for k = 0, steps - 1 do
      local t = k / steps
      local x, z = a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t
      local y = math.max(ya + (yb - ya) * t, clearance(x, z))
      shots[#shots + 1] = { pos = Vec(x, y, z), look = la + (lb - la) * t, fov = (t < 0.5) and a[7] or b[7] }
    end
  end
  local last = points[#points]
  shots[#shots + 1] = { pos = Vec(last[1], math.max(terrain.height(last[1], last[2]) + last[3], clearance(last[1], last[2])), last[2]),
                        look = ground(last[4], last[5], last[6]), fov = last[7] }
  return shots
end

-- Circles along the low part of a flight, for scatter's `clear`: where the
-- camera is less than `canopy` metres over the ground, no tree stands within
-- `radius` of it, so it flies down a glade instead of through the crowns.
local function corridor(shots, canopy, radius)
  local out = {}
  for _, shot in ipairs(shots) do
    local g = terrain.height(shot.pos.x, shot.pos.z)
    if g and shot.pos.y - g < canopy then out[#out + 1] = { pos = Vec(shot.pos.x, g, shot.pos.z), radius = radius } end
  end
  return out
end

-- A run's own switches (khy.option, KHY_OPTION_<NAME>; tools/compare_rendering.py
-- sets them): BIOME=1..3 starts there and stays, SECONDS sets every flight's
-- length, HOUR runs the sky's clock at that hour (11 the sun, 23 the moon),
-- WEATHER replaces each biome's own, PROBES=1 bakes live light probes over
-- the land, COMPARE=<name> times the flight and logs one line of numbers,
-- and VIEW=river looks at the river from its bank instead of flying.
local OPTION = {
  biome = tonumber(khy.option("biome") or ""),
  seconds = tonumber(khy.option("seconds") or ""),
  hour = tonumber(khy.option("hour") or ""),
  weather = khy.option("weather"),
  probes = khy.option("probes") == "1",
  compare = khy.option("compare"),
  view = khy.option("view"),
}

local function flight(shots, seconds)
  camera.path(shots, { seconds = OPTION.seconds or seconds, blend = 1.5 })
end

-- VIEW=river: instead of the flight, the camera stands on the bank looking
-- down the river (pictures of the water, tools/compare_rendering.py --view river).
-- terrain.river runs on to the land's edge: the water stops a little before it (a ribbon past
-- the edge hangs in the air, a straight line against the sky).
local function onLand(river, margin)
  local out, edge = {}, SIZE / 2 - margin
  for _, p in ipairs(river) do
    if math.abs(p.x) > edge or math.abs(p.z) > edge then break end
    out[#out + 1] = p
  end
  return out
end

-- Where VIEW=river looks from: on the bank, 10 m back and 7 m to the side, down the
-- river. Its clear list keeps trees and bushes off that spot and the line of sight
-- (nil without VIEW=river, so the flight's world stays as it is).
local function riverSpot(river)
  if OPTION.view ~= "river" or #river < 8 then return nil end
  local i = math.max(1, math.floor(#river * 0.4))
  local a, b = river[i], river[math.min(#river, i + 14)]
  local dx, dz = b.x - a.x, b.z - a.z
  local len = math.max(1e-3, math.sqrt(dx * dx + dz * dz))
  dx, dz = dx / len, dz / len
  local px, pz = a.x - dx * 10 - dz * 7, a.z - dz * 10 + dx * 7
  local groundY = terrain.height(px, pz) or a.y
  local pos = Vec(px, math.max(groundY + 2.5, a.y + 2.5), pz)
  local clear = { { pos = Vec(px, groundY, pz), radius = 10 } }
  for _, t in ipairs({ 0.35, 0.7 }) do
    local x, z = px + (b.x - px) * t, pz + (b.z - pz) * t
    clear[#clear + 1] = { pos = Vec(x, terrain.height(x, z) or a.y, z), radius = 7 }
  end
  return { pos = pos, look = b, clear = clear }
end

-- A clear list plus the river spot's, if there is one.
local function withSpot(list, spot)
  if not spot then return list end
  local out = {}
  for _, c in ipairs(list or {}) do out[#out + 1] = c end
  for _, c in ipairs(spot.clear) do out[#out + 1] = c end
  return out
end

local function riverView(spot, shots)
  if not spot then return shots end
  return { { pos = spot.pos, look = spot.look }, { pos = spot.pos, look = spot.look } }
end

-- ---- the meadow forest: rolling hills, a river, birches and fruit trees --------------

local MEADOW = "POLYGON_NatureBiomes_MeadowForest"

local function meadow()
  terrain.create{ size = SIZE, resolution = RES, height = 28, seed = 11, feature = 90, roughness = 0.45,
                  layers = { { name = "grass", color = Vec(0.24, 0.40, 0.12) }, { name = "rock", color = Vec(0.42, 0.40, 0.36) },
                             { name = "dirt", color = Vec(0.36, 0.27, 0.16) }, { name = "flowers", color = Vec(0.52, 0.40, 0.13) } } }
  terrain.erode{ droplets = 60000, seed = 11 }
  local river = onLand(terrain.river{ source = Vec(-90, 0, -80), width = 7, depth = 1.6, layer = "dirt" }, 6)
  local spot = riverSpot(river)
  terrain.biomes{ seed = 11, blend = 0.2,
                  { layer = "rock", slope = { 32, 90 } },
                  { layer = "flowers", moisture = { 0.0, 0.35 } },
                  { layer = "grass" } }
  -- The flight first: its low stretch keeps a glade free of trees (crowns up to
  -- 17 m tall and 11 m wide), so the camera doesn't fly through them.
  local shots = plan({ { -100, -100, 40, 0, 0, 0 }, { -60, -20, 22, 20, 20, 2 }, { -10, 30, 6, 40, 60, 3 },
                       { 40, 50, 4, 80, 40, 2, 50 }, { 90, 0, 18, 0, 0, 0 } })
  local glade = withSpot(corridor(shots, 22, 12), spot)
  local near = nearFlight(shots, FARNEAR)
  scatterAll(MEADOW, { "SM_Env_Tree_Birch_01", "SM_Env_Tree_Birch_02", "SM_Env_Tree_Birch_03", "SM_Env_Tree_Meadow_01", "SM_Env_Tree_Meadow_02" },
             { layer = "grass", density = 1.2, maxSlope = 22, scale = { 0.8, 1.3 }, sway = 0.25, solid = 0.3, seed = 1, clear = glade,
               near = near, far = { "birch", "birch", "birch", "oak", "tall oak" }, leaves = Vec(0.11, 0.13, 0.05), bark = Vec(0.20, 0.16, 0.11),
               haze = Vec(0.46, 0.42, 0.28) })
  scatterAll(MEADOW, { "SM_Env_Tree_Fruit_01", "SM_Env_Tree_Fruit_02", "SM_Env_Tree_Fruit_03" },
             { layer = "flowers", density = 0.4, maxSlope = 15, sway = 0.25, solid = 0.3, seed = 2, clear = glade,
               near = near, far = { "bushy", "oak", "bushy" }, leaves = Vec(0.12, 0.14, 0.05), bark = Vec(0.20, 0.16, 0.11),
               haze = Vec(0.46, 0.42, 0.28) })
  scatterAll(MEADOW, { "SM_Env_Bush_01", "SM_Env_Bush_02", "SM_Env_Bush_03" },
             { layer = "grass", density = 2, sway = 0.3, seed = 3, clear = withSpot(nil, spot) })
  scatterAll(MEADOW, { "SM_Env_Wildflowers_01", "SM_Env_Wildflowers_02", "SM_Env_Wildflowers_03", "SM_Env_Sunflower_01" },
             { layer = "flowers", density = 16, align = true, sway = 0.8, seed = 4, max = 20000 })
  -- The pack's flower patch is a flat card cluster 18 m across: on a ridge it hung out over the slope (floating
  -- flowers against the sky). It lies on the land only where the ground is about flat across it, so: 5-8 m patches
  -- on gentle ground, and 3-4.5 m ones, more of them, on the slopes up to 20 degrees, which keeps the carpet full.
  scatterAll(MEADOW, { "SM_Env_Wildflowers_Patch_01" },
             { layer = "flowers", density = 8, maxSlope = 8, scale = { 0.3, 0.45 }, align = true, sway = 0.8, seed = 7, max = 20000 })
  -- The carpet's colour itself is painted into the ground (the "flowers" layer, a warm orange-green), which costs
  -- nothing; these few small patches on the slopes only add depth to it (density 22 cost 3 ms of GPU, 6 about 1).
  scatterAll(MEADOW, { "SM_Env_Wildflowers_Patch_01" },
             { layer = "flowers", density = 6, maxSlope = 20, scale = { 0.15, 0.25 }, align = true, sway = 0.8, seed = 8, max = 20000 })
  -- Boulders keep out of the glade too: the camera skims 3 m over the ground there.
  scatterAll(MEADOW, { "SM_Env_Rock_01", "SM_Env_Rock_02", "SM_Env_Rock_03", "SM_Env_Rock_Pile_01", "SM_Env_Rock_Pile_04" },
             { layer = "rock", density = 3, align = true, scale = { 0.7, 1.6 }, seed = 5, clear = glade })
  scatterAll(MEADOW, { "SM_Prop_Mushroom_Group_02", "SM_Prop_Mushroom_Group_04", "SM_Env_Ground_Cover_01" },
             { layer = "grass", density = 1.5, align = true, seed = 6 })
  terrain.grass{ layer = "grass", pos = Vec(0, 0, 0), radius = 70, density = 160 * THIN.grass, height = 0.4, max = 30000 }
  -- the river's water: the engine's, rippling along the carved channel
  if #river >= 2 then waters[#waters + 1] = water.river{ path = river, width = 7, wind = 1.5, direction = 30, choppiness = 0.25 } end
  mood.set("golden_hour")
  if weather then weather.set("partly_cloudy", 0) end
  -- G398: the mood's sky picture ("Pure Sky") has no clouds of its own; partly cloudy draws the engine's clouds over it
  if sky and sky.cloudsOverPicture then sky.cloudsOverPicture(true) end
  flight(riverView(spot, shots), 26)
end

-- ---- the alpine valley: ridges, snow on the tops, pines, a lake ----------------------

local ALPINE = "POLYGON_NatureBiomes_AlpineMountain"

local function alpine()
  terrain.create{ size = SIZE, resolution = RES, height = 55, seed = 23, ridged = true, feature = 150, roughness = 0.45,
                  layers = { { name = "meadow", color = Vec(0.30, 0.42, 0.18) }, { name = "rock", color = Vec(0.45, 0.45, 0.47) },
                             { name = "scree", color = Vec(0.55, 0.53, 0.50) }, { name = "snow", color = Vec(0.93, 0.95, 0.98) } } }
  terrain.erode{ droplets = 50000, seed = 23, radius = 5 }
  -- a lake in the lowest hollow near the middle: a bowl filled with waving water
  local _, _, lake = heights(60)
  local lakeY = lake.y
  terrain.flatten(Vec(lake.x, lakeY - 3, lake.z), 26, lakeY - 3, 0.9)
  local river = onLand(terrain.river{ source = Vec(-80, 0, -90), width = 5, depth = 1.2, layer = "scree" }, 5)
  local spot = riverSpot(river)
  local lo, hi = heights()
  local snowLine, treeLine = lo + 0.75 * (hi - lo), lo + 0.55 * (hi - lo)
  terrain.biomes{ seed = 23, blend = 0.18,
                  { layer = "snow", height = { snowLine, 1e9 } },
                  { layer = "rock", slope = { 36, 90 } },
                  { layer = "scree", height = { treeLine, snowLine } },
                  { layer = "meadow" } }
  -- Pines up to 23 m tall, 4 m wide: a lane along the low part of the flight.
  local shots = plan({ { -110, 100, 60, lake.x, lake.z, 0 }, { -40, 80, 25, lake.x, lake.z, 0 }, { 0, 70, 6, lake.x, lake.z, 0 },
                       { 60, 60, 10, -60, -60, 30, 55 }, { 100, -40, 70, -60, -60, 40 } })
  scatterAll(ALPINE, { "SM_Env_Pine_01", "SM_Env_Pine_02", "SM_Env_Pine_03", "SM_Env_Pine_04", "SM_Env_Pine_05" },
             { layer = "meadow", density = 2.5, maxSlope = 30, maxHeight = treeLine, scale = { 0.7, 1.4 }, sway = 0.2, solid = 0.35, seed = 1,
               clear = withSpot(corridor(shots, 26, 7), spot), near = nearFlight(shots, FARNEAR), far = { "spruce", "pine" },
               leaves = Vec(0.06, 0.10, 0.06), bark = Vec(0.18, 0.13, 0.09), haze = Vec(0.48, 0.50, 0.52) })
  scatterAll(ALPINE, { "SM_Env_Pine_NoLeaves_01", "SM_Env_Pine_Stump_01" }, { layer = "scree", density = 0.3, maxHeight = treeLine + 6, seed = 2 })
  scatterAll(ALPINE, { "SM_Env_Rock_01", "SM_Env_Rock_03", "SM_Env_Rock_05", "SM_Env_Rock_07", "SM_Env_Rock_Rough_01" },
             { layer = "rock", density = 3, align = true, scale = { 0.8, 2.0 }, seed = 3 })
  scatterAll(ALPINE, { "SM_Env_Rock_Pebbles_01", "SM_Env_Rock_Pebbles_03", "SM_Env_Rock_Small_01" }, { layer = "scree", density = 6, align = true, seed = 4 })
  scatterAll(ALPINE, { "SM_Env_Bush_01", "SM_Env_Bush_02", "SM_Env_Bush_Flower_01", "SM_Env_Flowers_01" },
             { layer = "meadow", density = 4, maxHeight = treeLine, sway = 0.4, seed = 5, clear = withSpot({ { pos = lake, radius = 24 } }, spot) })
  waters[#waters + 1] = water.lake{ x = lake.x, z = lake.z, size = 64, level = lakeY - 1.2, wind = 3, direction = 40, choppiness = 0.3 }
  if #river >= 2 then waters[#waters + 1] = water.river{ path = river, width = 5, wind = 2, direction = 40, choppiness = 0.3 } end
  terrain.grass{ layer = "meadow", pos = lake, radius = 60, density = 120 * THIN.grass, height = 0.3, color = Vec(0.32, 0.45, 0.18), max = 25000 }
  mood.set("misty_morning")
  if weather then weather.set("clear", 0) end
  if sky and sky.cloudsOverPicture then sky.cloudsOverPicture(false) end -- the picture as it is (G398)
  flight(riverView(spot, shots), 28)
end

-- ---- the arid desert: canyons, cliffs, cacti, a sulphur spring -----------------------

local DESERT = "POLYGON_NatureBiomes_AridDesert"

local function desert()
  terrain.create{ size = SIZE, resolution = RES, height = 45, seed = 37, ridged = true, feature = 70, roughness = 0.6,
                  layers = { { name = "sand", color = Vec(0.78, 0.60, 0.38) }, { name = "rock", color = Vec(0.62, 0.36, 0.22) },
                             { name = "hardpan", color = Vec(0.70, 0.55, 0.40) }, { name = "sulphur", color = Vec(0.80, 0.74, 0.30) } } }
  terrain.erode{ droplets = 70000, seed = 37, radius = 5, erosion = 0.4, evaporation = 0.02 }
  local lowest = heights()
  terrain.biomes{ seed = 37, blend = 0.12, scale = 60,
                  { layer = "rock", slope = { 28, 90 } },
                  { layer = "sulphur", moisture = { 0.85, 1 }, height = { lowest, lowest + 8 } },
                  { layer = "hardpan", moisture = { 0.55, 1 } },
                  { layer = "sand" } }
  scatterAll(DESERT, { "SM_Env_Cactus_01", "SM_Env_Cactus_02", "SM_Env_Cactus_03" },
             { layer = "sand", density = 0.6, maxSlope = 18, scale = { 0.7, 1.3 }, solid = 0.3, seed = 1 })
  scatterAll(DESERT, { "SM_Env_Tree_Dead_01", "SM_Env_Tree_Dead_02" }, { layer = "hardpan", density = 0.25, maxSlope = 15, seed = 2 })
  scatterAll(DESERT, { "SM_Env_Bush_Bramble_01", "SM_Env_Bush_Bramble_02", "SM_Env_Grass_01" },
             { layer = "hardpan", density = 3, align = true, sway = 0.3, seed = 3 })
  scatterAll(DESERT, { "SM_Env_Rock_02", "SM_Env_Rock_06", "SM_Env_Rock_10", "SM_Env_Rocks_Spikey_01", "SM_Env_Rocks_Spikey_04" },
             { layer = "rock", density = 2.5, align = true, scale = { 0.8, 2.2 }, seed = 4 })
  scatterAll(DESERT, { "SM_Env_Rock_Pebbles_02", "SM_Env_Rock_Small_03", "SM_Env_GroundCover_01" }, { layer = "sand", density = 3, align = true, seed = 5 })
  scatterAll(DESERT, { "SM_Env_Sulphur_Ground_01" }, { layer = "sulphur", density = 0.8, align = true, seed = 6 })
  spawn(DESERT, "SM_Env_Rock_Arch_01", ground(-20, 10, -1), 40, 1.5)
  mood.set("noon")
  if weather then weather.set("heat", 0) end
  if sky and sky.cloudsOverPicture then sky.cloudsOverPicture(false) end -- the picture as it is (G398)
  flight(plan({ { 100, 100, 35, -20, 10, 4 }, { 40, 40, 8, -20, 10, 6 }, { -10, 25, 4, -40, -10, 4, 50 },
                { -60, -30, 12, 0, -80, 0 }, { -100, -100, 45, 0, 0, 0 } }), 26)
end

-- ---- the tour ------------------------------------------------------------------------

local biomes = { { "Meadow forest", meadow }, { "Alpine valley", alpine }, { "Arid desert", desert } }
local current = 0
local holding = false

-- ---- the comparison (OPTION above) ------------------------------------------------------

-- Every frame of the flight after its first second: the frame's own time and
-- the GPU's, and every two seconds the GPU passes (profile.*, docs/PROFILING.md).
local timing = nil

local function compareSetup()
  if OPTION.hour and clock then
    clock.start{ hour = OPTION.hour, dayLength = 1e6 } -- the sun or the moon where the hour puts it
    clock.pause()
  end
  if OPTION.weather and weather then weather.set(OPTION.weather, 0) end
  if OPTION.probes and probes then
    local lo, hi = heights()
    local ok, why = probes.bake{ min = Vec(-SIZE / 2, lo - 1, -SIZE / 2), max = Vec(SIZE / 2, hi + 24, SIZE / 2),
                                 spacing = 8, rays = 128, bounces = 2, live = true }
    if not ok then khy.log("biomes: no light probes (" .. tostring(why) .. ")") end
  end
  if OPTION.compare then timing = { frame = 0, cpu = {}, gpu = {}, passes = {}, modules = {}, windows = 0, waits = 0, waitMs = 0, probeMs = 0 } end
end

local function sorted(list)
  local c = {}
  for i, v in ipairs(list) do c[i] = v end
  table.sort(c)
  return c
end
local function at(c, q) return #c > 0 and c[math.max(1, math.ceil(#c * q))] or 0 end
local function mean(c)
  local t = 0
  for _, v in ipairs(c) do t = t + v end
  return #c > 0 and t / #c or 0
end

local function compareFrame()
  if not timing or timing.finished then return end
  timing.frame = timing.frame + 1
  if timing.frame <= 60 then return end -- the first second: pipelines and first uploads
  local _, _, cpu, gpu = profile.frame()
  timing.cpu[#timing.cpu + 1] = cpu
  if gpu then timing.gpu[#timing.gpu + 1] = gpu end
  local live = probes and probes.info()
  if live and live.live then -- the live probes' worker: how long frames wait for it to stop
    timing.waits, timing.waitMs = timing.waits + 1, timing.waitMs + (live.waitMs or 0)
    timing.probeMs = math.max(timing.probeMs, live.probeMs or 0)
  end
  if timing.frame % 120 == 0 then
    timing.windows = timing.windows + 1
    for _, p in ipairs(profile.gpu(16)) do timing.passes[p.name] = (timing.passes[p.name] or 0) + p.avg end
    for _, m in ipairs(profile.modules(16)) do timing.modules[m.name] = (timing.modules[m.name] or 0) + m.avg end
  end
end

local function compareReport()
  if not timing or timing.finished then return end
  timing.finished = true
  local cpu, gpu = sorted(timing.cpu), sorted(timing.gpu)
  local passes = {}
  for name, total in pairs(timing.passes) do passes[#passes + 1] = { name = name, ms = total / math.max(1, timing.windows) } end
  table.sort(passes, function(a, b) return a.ms > b.ms end)
  local parts = {}
  for i = 1, math.min(10, #passes) do parts[#parts + 1] = string.format("%q:%.3f", passes[i].name, passes[i].ms) end
  -- the main thread's side: which modules take the frame when the GPU waits
  local mods = {}
  for name, total in pairs(timing.modules) do mods[#mods + 1] = { name = name, ms = total / math.max(1, timing.windows) } end
  table.sort(mods, function(a, b) return a.ms > b.ms end)
  local mparts = {}
  for i = 1, math.min(8, #mods) do mparts[#mparts + 1] = string.format("%q:%.3f", mods[i].name, mods[i].ms) end
  local info = probes and probes.info()
  local ray = rays and rays.info() or {}
  khy.log(string.format('biomes compare: {"run":%q,"biome":%q,"frames":%d,"ray_query":%s,"software_rays":%s,' ..
    '"cpu_ms":{"median":%.3f,"p95":%.3f,"mean":%.3f,"max":%.3f},' ..
    '"gpu_ms":{"median":%.3f,"p95":%.3f,"mean":%.3f,"max":%.3f},"probes":%d,"probe_wait_ms":%.3f,"slowest_probe_ms":%.3f,"scattered":%d,"passes":{%s},"modules":{%s}}',
    OPTION.compare, biomes[current][1], #cpu, tostring(ray.rayQuery == true), tostring(ray.software == true), at(cpu, 0.5), at(cpu, 0.95), mean(cpu), cpu[#cpu] or 0,
    at(gpu, 0.5), at(gpu, 0.95), mean(gpu), gpu[#gpu] or 0, info and info.count or 0, timing.waitMs / math.max(1, timing.waits), timing.probeMs, terrain.scattered(), table.concat(parts, ","), table.concat(mparts, ",")))
end

local pickerRefresh -- the picker's redraw (set below, once the picker exists)
local function show(i)
  current = (i - 1) % #biomes + 1
  for _, inst in ipairs(spawned) do models.remove(inst) end
  spawned = {}
  -- The last biome's rivers and lake go too: left in, each flight again laid a second
  -- river on the first (flickering, twice the waves) until water.river's limit of 16.
  for _, id in ipairs(waters) do water.remove(id) end
  waters = {}
  if terrain.exists() then terrain.remove() end
  biomes[current][2]()
  compareSetup()
  if pickerRefresh then pickerRefresh() end
  khy.log(string.format("biomes: %s, %d things scattered", biomes[current][1], terrain.scattered()))
  if FARKIT then
    khy.log(string.format("biomes: far trees (G464): %d kit trees of at most %d triangles past %.0f m of the flight, %d pack trees near it",
      farLog.kit, FARTRIS, FARNEAR, farLog.near))
  end
  farLog.kit, farLog.near = 0, 0
end

-- The biome picker (G254): one button per biome, so nobody needs to know the 1-3 keys, and a Tour/Hold button.
-- A button is a biomes[] row: add one there and it gets a button. Touch and mouse both work.
local picker = ui.open([[
<rml><head><style>
  body { width: 100%; height: 100%; font-family: Noto Sans; color: #f4f2ee; }
  div { display: block; }
  #bar { position: absolute; left: 50%; bottom: 6%; margin-left: -300dp; width: 600dp; padding: 8dp 10dp; border-radius: 10dp;
         background-color: #141a26e6; text-align: center; }
  .btn { display: inline-block; width: 128dp; height: 36dp; line-height: 36dp; margin: 3dp; border-radius: 6dp;
         background-color: #ffffff1e; font-size: 15dp; cursor: pointer; text-align: center; }
  .btn:hover { background-color: #ffffff3c; }
  .btn.on { background-color: #3f9b4f; font-weight: bold; }
  #now { font-size: 13dp; color: #b8b4ac; margin-top: 4dp; }
</style></head><body><div id="bar"><div id="row"></div><div id="now"></div></div></body></rml>]])
pickerRefresh = function()
  if not picker then return end
  local rml = {}
  for i, b in ipairs(biomes) do
    rml[#rml + 1] = ('<div class="btn%s" id="biome_%d">%d  %s</div>'):format(i == current and " on" or "", i, i, b[1])
  end
  rml[#rml + 1] = ('<div class="btn%s" id="hold">%s</div>'):format(holding and " on" or "", holding and "Holding" or "Touring")
  ui.rml(picker, "row", table.concat(rml))
  for i = 1, #biomes do
    ui.onClick(picker, "biome_" .. i, function() holding = true; show(i) end) -- a picked biome stays until you tour again
  end
  ui.onClick(picker, "hold", function() holding = not holding; pickerRefresh() end)
  ui.text(picker, "now", ("%s%s"):format(biomes[current] and biomes[current][1] or "", holding and ("  (stays; %s Touring to go on)"):format(input.style and input.style() == "touch" and "tap" or "click") or "  (next one after the flight)"))
end

input.define("biomes.meadow", "Meadow forest", "1")
input.define("biomes.alpine", "Alpine valley", "2")
input.define("biomes.desert", "Arid desert", "3")
input.define("biomes.hold", "Hold this biome", "Space")

hook.Add("Init", "biomes.start", function()
  holding = OPTION.biome ~= nil
  show(OPTION.biome or 1)
end)

hook.Add("Think", "biomes.keys", function()
  compareFrame()
  for i, id in ipairs({ "biomes.meadow", "biomes.alpine", "biomes.desert" }) do
    if input.pressed(id) then show(i) end
  end
  if input.pressed("biomes.hold") then
    holding = not holding
    if pickerRefresh then pickerRefresh() end
    khy.log(holding and "biomes: holding this one" or "biomes: touring again")
  end
end)

hook.Add("CameraDone", "biomes.next", function()
  if timing then
    compareReport() -- and stay: the run quits at its last frame
  elseif holding then
    show(current) -- fly through it again
  else
    show(current + 1)
  end
end)

-- A flyover cutscene as data: tracks for the camera and the sun, events and markers. Nothing plays it;
-- it is here to open in the editor (View > Timeline) and edit (scripts/timelines/flyover.json).
local flyover = timeline.load("timelines/flyover.json")
if not flyover then print("biomes: timelines/flyover.json did not load") end

-- A small behaviour tree, only here to be opened in the editor (View > Behaviour): a ranger who rests when worn out
-- and otherwise patrols, so the nodes switch between running and failing as the stamina on the blackboard goes up and down.
local ranger = bt.create({ "reactive_selector",
  { "reactive_sequence", label = "rest when tired",
    { "check", "stamina", "<", 20 },
    { "action", function(bb, dt) bb.stamina = bb.stamina + 15 * dt; return "running" end } },
  { "sequence", label = "patrol",
    { "condition", function(bb) return bb.stamina > 5 end },
    { "action", function(bb, dt) bb.stamina = bb.stamina - 6 * dt; return "running" end } },
}, { seed = 1 })
bt.set(ranger, "stamina", 50)
hook.Add("Think", "biomes.ranger", function(dt) bt.tick(ranger, dt or 0.016) end)

-- A streamed world with nothing in its cells, only here to be opened in the editor (View > World): an 8 x 8 grid of 64 m tiles
-- that loads around the camera, and a "props" data layer of three extra cells you can switch off there or with world.layer.
world.stream {
  grid = { prefix = "tile", size = 64, x = { -4, 3 }, z = { -4, 3 } },
  cells = {
    { name = "props_a", min = { -64, -64 }, max = { 0, 0 }, layer = "props" },
    { name = "props_b", min = { 0, 0 }, max = { 64, 64 }, layer = "props" },
    { name = "props_c", min = { 64, -64 }, max = { 128, 0 }, layer = "props" },
  },
  loadRadius = 90, unloadRadius = 140, requiredRadius = 40,
  followCamera = true,
  load = function(_) return true end,
  unload = function(_) end,
}

-- What two of those cells hold, for the editor's World panel to bake into an HLOD stand-in (pick both cells, Bake HLOD):
-- a ring of blockout walls and pillars with a block on each corner. Nothing is spawned; it is only the list.
local function groundAt(x, z)
  local ok, y = pcall(terrain.height, x, z)
  return ok and tonumber(y) or 0
end
local contentsSet = false
hook.Add("Think", "biomes.cellcontents", function() -- a few frames in, when the land is there to stand on
  if contentsSet then return end
  contentsSet = true
  for _, cell in ipairs({ { "tile_0_0", 0, 0 }, { "tile_1_0", 64, 0 } }) do
    local items = {}
    for i = 0, 15 do
      local a = i / 16 * math.pi * 2
      local x1, z1 = cell[2] + 32 + math.cos(a) * 22, cell[3] + 32 + math.sin(a) * 22
      local x2, z2 = cell[2] + 32 + math.cos(a) * 26, cell[3] + 32 + math.sin(a) * 26
      items[#items + 1] = { asset = "assets/blockout/wall_4m.obj", pos = Vec(x1, groundAt(x1, z1), z1), yaw = -a * 180 / math.pi + 90 }
      items[#items + 1] = { asset = "assets/blockout/pillar_3m.obj", pos = Vec(x2, groundAt(x2, z2), z2) }
    end
    for _, c in ipairs({ { 8, 8 }, { 56, 8 }, { 8, 56 }, { 56, 56 } }) do
      local x, z = cell[2] + c[1], cell[3] + c[2]
      items[#items + 1] = { asset = "assets/blockout/block_1m.obj", pos = Vec(x, groundAt(x, z), z), scale = 3 }
    end
    world.contents(cell[1], items)
  end
end)

-- The far stand-in for those two cells: drawn while they are not all loaded and the camera is within 400 m. The file is
-- made by the editor's World panel (pick the two cells, Bake HLOD, name it hlod_a); until it exists the game says so once.
-- Only for that panel: the two cells hold nothing in the game (load spawns nothing), so the stand-in showed as a few big
-- white slabs of the blockout walls in the middle of the meadow forest. Start the game with KHY_OPTION_WORLD_DEMO=1 (editor
-- sessions on the World panel) to register it.
if khy.option and khy.option("world_demo") == "1" then
  world.hlod { name = "hlod_a", cells = { "tile_0_0", "tile_1_0" }, model = "scripts/hlod/hlod_a.obj", distance = 400 }
end

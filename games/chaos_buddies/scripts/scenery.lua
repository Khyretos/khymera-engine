-- scenery.lua: the world round the arena, sized to it (Kees: "the world is far too big for this small map").
--
--   * a level meadow 1 cm under the field's top (arena.lua hides the field box, so this ground shows)
--   * ridged mountains about 40 m high, rising from about 95 m out (the field is 120 x 80 m)
--   * Synty meadow trees, birches, pines, rocks, bushes and grass clumps (assets/synty/, only the files used)
-- The brick pavement is centre.lua's; the base grounds, roads, parking and props are bases_dressing.lua's;
-- what moves is life.lua's. The paved ground is made of textured tiles (models/ground_*.obj). The terrain's grass,
-- rock and dirt are the same CC0 pictures as Kreative Destruction's land (Kees 15 Dec 11:39: "the same texture ... for
-- chaos buddies as well"; they were the engine's drawn patterns): GROUND_TEX below. The trees were already the Nature
-- Biomes meadow ones (birch, meadow), no POLYGON town trees.
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)

local GROUND = -0.01                 -- the meadow, just under the field's top (0)
local FLOOR = -1.0                   -- the terrain's lowest point
local SIZE, HEIGHT, SEED = 380, 40, 11
local LEVEL_R = 125                  -- flatten radius: its inner 60 % (75 m) is exactly level, past the field's corners (72 m)
local CLEAR = 76                     -- no scattered trees or rocks this close to the middle (those are placed by hand)
local MEADOW, ALPINE = "POLYGON_NatureBiomes_MeadowForest/", "POLYGON_NatureBiomes_AlpineMountain/"

-- the level's layout (levels/arena.level.json); the blue base is the red one turned through the middle
shared.cb = shared.cb or {}
shared.cb.layout = {
  red  = { wall = { -40, -13, -20, 13 }, house = { -38, -10, -30, -2 }, gate = Vec(-20, 0, 7), door = Vec(-30, 0, -6), out = 1 },
  blue = { wall = { 20, -13, 40, 13 }, house = { 30, 2, 38, 10 }, gate = Vec(20, 0, -7), door = Vec(30, 0, 6), out = -1 },
  centre = { -7, -7, 7, 7 },
}
local L = shared.cb.layout

models.limit(6000)

local loaded = {}
local function load(name)
  if loaded[name] == nil then
    loaded[name] = models.load(name) or false
    if not loaded[name] then print("scenery: no " .. name .. " in assets/, left out") end
  end
  return loaded[name] or nil
end

local function scatter(names, rule)
  local placed, list = 0, {}
  for _, n in ipairs(names) do list[#list + 1] = load(n) end
  for i, id in ipairs(list) do
    local r = {}
    for k, v in pairs(rule) do r[k] = v end
    r.model = id
    r.density = (rule.density or 1) / #list
    r.max = math.floor((rule.max or 5000) / #list)
    r.seed = (rule.seed or 1) * 100 + i
    local _, n = terrain.scatter(r)
    placed = placed + (n or 0)
  end
  return placed
end

-- Paint a rectangle "dirt" under the paved tiles, so no grass clump grows through them.
local function bare(x0, z0, x1, z1)
  for x = x0 + 0.6, x1 - 0.6 + 1e-3, 0.9 do
    for z = z0 + 0.6, z1 - 0.6 + 1e-3, 0.9 do terrain.paint(Vec(x, GROUND, z), 1.2, "dirt", 1) end
  end
end

-- A tree placed by hand near the arena; inside the field it gets a solid (invisible) trunk.
local knockTree = shared.cb.makeKnocker and shared.cb.makeKnocker("scenery") or function() end
local nearTrees = 0
local function tree(name, x, z, scale, solid)
  local m = load(name)
  if not m then return end
  local y = terrain.height(x, z) or GROUND
  local yaw = (x * 37 + z * 11) % 360
  local inst = models.spawn(m, { pos = Vec(x, y, z), yaw = yaw, scale = scale, group = "Scenery/Trees by the field" })
  if solid then
    local body = physics.capsule { pos = Vec(x, y + 2, z), radius = 0.3 * scale, height = 4, static = true, visible = false }
    -- a vehicle fells it (Kees 16 Dec 00:33, _knock.lua)
    knockTree({ inst = inst, body = body, spawn = Vec(x, y, z), foot = Vec(x, y, z), yaw = yaw, scale = scale, kind = "tree", radius = 0.3 * scale })
  end
  nearTrees = nearTrees + 1
end

if not (terrain and terrain.create) then
  print("scenery: this build has no terrain table")
  return
end

-- the layers' pictures, repeated every `scale` m, as KD's B.look.terrain. Off: the engine's drawn patterns are CB's look
-- (Kees 15 Dec evening: take CB's ground over to KD, not KD's pictures to CB; the pictures named here since 11:39 were never
-- on the PC, so CB always drew the patterns). A file in the game's assets/ (Inspector > Game settings > Ground pictures)
-- with KHY_OPTION_GROUND_TEXTURE=1 draws it instead.
local GROUND_TEX = tune.table("groundTextures", {
  grass = "", grassScale = 4,
  rock = "", rockScale = 8,
  dirt = "", dirtScale = 4,
}, "Ground pictures")
local TEX = khy.option("ground_texture") == "1"
local function layer(name, color)
  local file = TEX and GROUND_TEX[name] ~= "" and GROUND_TEX[name] or nil
  return { name = name, color = color, texture = file, scale = file and GROUND_TEX[name .. "Scale"] or nil }
end
local ok, why = terrain.create { size = SIZE, resolution = 513, pos = Vec(0, FLOOR, 0), height = HEIGHT, seed = SEED,
  ridged = true, feature = 70, roughness = 0.55, plain = 0.5, plainHeight = GROUND - FLOOR, rim = 0.12,
  layers = { layer("grass", Vec(0.3, 0.46, 0.18)), layer("rock", Vec(0.46, 0.45, 0.43)),
    layer("dirt", Vec(0.42, 0.36, 0.28)), { name = "snow", color = Vec(0.93, 0.95, 0.98) } } }
print(string.format("scenery: terrain pictures %s", TEX and (GROUND_TEX.grass .. ", " .. GROUND_TEX.rock .. ", " .. GROUND_TEX.dirt) or "off (drawn patterns)"))
if not ok then
  print("scenery: no terrain (" .. tostring(why) .. ")")
  return
end
terrain.flatten(Vec(0, GROUND, 0), LEVEL_R, GROUND)
terrain.biomes { seed = SEED, blend = 0.05,
  { layer = "snow", height = { GROUND + 0.85 * HEIGHT, 1e9 } }, { layer = "rock", slope = { 30, 90 } }, { layer = "grass" } }

-- bare ground under the pavement, the base yards and the gate forecourts
local c = L.centre
bare(c[1], c[2], c[3], c[4])
for _, team in ipairs({ "red", "blue" }) do
  local b = L[team]
  bare(b.wall[1], b.wall[2], b.wall[3], b.wall[4])
  local gx, gz = b.gate.x, b.gate.z
  if b.out > 0 then bare(gx, gz - 7, gx + 8.2, gz + 3.5) else bare(gx - 8.2, gz - 3.5, gx, gz + 7) end
end

-- Trees by hand round the field's edge and in its corners, the same for both sides (turned through the middle).
local NEAR = {
  { MEADOW .. "SM_Env_Tree_Meadow_01", -50, 47, 0.55 }, { MEADOW .. "SM_Env_Tree_Birch_01", -34, 44, 1.0 },
  { MEADOW .. "SM_Env_Tree_Meadow_02", -16, 49, 0.6 }, { MEADOW .. "SM_Env_Tree_Birch_02", 2, 45, 1.1 },
  { MEADOW .. "SM_Env_Tree_Meadow_01", 20, 50, 0.5 }, { MEADOW .. "SM_Env_Tree_Birch_01", 38, 46, 0.9 },
  { MEADOW .. "SM_Env_Tree_Meadow_02", 56, 52, 0.6 },
  { MEADOW .. "SM_Env_Tree_Birch_02", -66, -22, 1.0 }, { MEADOW .. "SM_Env_Tree_Meadow_01", -70, 4, 0.55 },
  { MEADOW .. "SM_Env_Tree_Birch_01", -65, 26, 1.1 },
  { ALPINE .. "SM_Env_Pine_01", -76, -40, 0.7 }, { ALPINE .. "SM_Env_Pine_02", -60, 60, 0.75 },
}
for _, t in ipairs(NEAR) do
  tree(t[1], t[2], t[3], t[4])
  tree(t[1], -t[2], -t[3], t[4])
end
local CORNER = { { MEADOW .. "SM_Env_Tree_Birch_01", -54, -34, 0.9 }, { MEADOW .. "SM_Env_Tree_Birch_02", -54, 33, 0.8 },
  { MEADOW .. "SM_Env_Tree_Birch_02", -4, -33, 0.85 } }
for _, t in ipairs(CORNER) do
  tree(t[1], t[2], t[3], t[4], true)
  tree(t[1], -t[2], -t[3], t[4], true)
end
shared.cb.nearTrees = {}
for _, t in ipairs(NEAR) do
  shared.cb.nearTrees[#shared.cb.nearTrees + 1] = Vec(t[2], 0, t[3])
  shared.cb.nearTrees[#shared.cb.nearTrees + 1] = Vec(-t[2], 0, -t[3])
end

-- the meadow beyond the field and the mountain slopes
local clear = { { pos = Vec(0, 0, 0), radius = CLEAR } }
local n = scatter({ MEADOW .. "SM_Env_Tree_Meadow_01", MEADOW .. "SM_Env_Tree_Meadow_02", MEADOW .. "SM_Env_Tree_Birch_01",
  MEADOW .. "SM_Env_Tree_Birch_02" },
  { layer = "grass", density = 0.3, maxSlope = 24, maxHeight = GROUND + 8, scale = { 0.45, 0.75 }, sway = 0.25, seed = 1,
    clear = clear, max = 500 })
n = n + scatter({ ALPINE .. "SM_Env_Pine_01", ALPINE .. "SM_Env_Pine_02" },
  { layer = "grass", density = 0.5, maxSlope = 34, minHeight = GROUND + 4, maxHeight = GROUND + 30, scale = { 0.55, 0.9 },
    sway = 0.2, seed = 2, clear = clear, max = 700 })
n = n + scatter({ ALPINE .. "SM_Env_Rock_01", ALPINE .. "SM_Env_Rock_03" },
  { layer = "rock", density = 0.2, align = true, scale = { 0.6, 1.6 }, seed = 3, clear = clear, max = 300 })
-- grass clumps on the field and round it (only where the ground is grass: not on the pavement or the gravel). Scattered
-- once every script has loaded (Init), after the ground is painted bare under every base and what the map and the town
-- keep clear (Kees 9 Dec 21:48: "There's grass in the base ... should be some kind of mask"): each base's walls and
-- yard and the forecourt at its gate (any map: shared.cb.bases, turned with the base), and shared.cb.noGrass (the Ring's
-- streets, plaza and paths, _mapgen.lua; the town's houses, town.lua).
local function bareBases()
  local rects = 0
  if shared.cb.bases and shared.cb.baseAt then
    local red = L.red
    for team in pairs(shared.cb.bases) do
      local function rect(x0, z0, x1, z1)
        local ax, az = shared.cb.baseAt(team, x0, z0)
        local bx, bz = shared.cb.baseAt(team, x1, z1)
        if ax and bx then
          bare(math.min(ax, bx) - 0.4, math.min(az, bz) - 0.4, math.max(ax, bx) + 0.4, math.max(az, bz) + 0.4)
          rects = rects + 1
        end
      end
      rect(red.wall[1], red.wall[2], red.wall[3], red.wall[4])
      rect(red.gate.x, red.gate.z - 7, red.gate.x + 8.2, red.gate.z + 3.5)
    end
  end
  for _, r in ipairs(shared.cb.noGrass or {}) do bare(r[1], r[2], r[3], r[4]); rects = rects + 1 end
  return rects
end
hook.Add("Init", "scenery.grass", function()
  local rects = bareBases()
  local g = scatter({ MEADOW .. "SM_Env_Grass_Med_Clump_01", MEADOW .. "SM_Env_Grass_Short_Clump_01",
    MEADOW .. "SM_Env_Grass_Tall_Clump_01" },
    { layer = "grass", minWeight = 0.9, density = 5, maxSlope = 30, radius = 85, pos = Vec(0, 0, 0), scale = { 0.8, 1.4 },
      align = true, sway = 1, seed = 4, max = 3600 })
  g = g + scatter({ MEADOW .. "SM_Env_Grass_Bush_01" },
    { layer = "grass", minWeight = 0.9, density = 0.2, maxSlope = 25, radius = 110, pos = Vec(0, 0, 0), scale = { 0.6, 1.0 },
      sway = 0.4, seed = 5, max = 160, clear = { { pos = Vec(0, 0, 0), radius = 62 } } })
  print(string.format("scenery: %d grass clumps and bushes, kept off %d bare rects (bases, streets, houses)", g, rects))
end)
print(string.format("scenery: terrain %d m across, mountains up to %d m from %d m out; %d trees by the field, %d trees and rocks beyond",
  SIZE, HEIGHT, math.floor(SIZE * 0.25), nearTrees, n))

hook.Add("Init", "scenery.sky", function()
  -- the mountains are 95 to 190 m out: draw that far (the default is 100 m)
  if camera and camera.range then camera.range(400) end
  if weather and weather.set then weather.set("clear", 0) end
  -- A phone (touch) keeps the device profile's flat clouds and no cloud shadows: the volumetric clouds were 14.9 ms of
  -- the Xiaomi's frame (7 Dec capture). The engine default is already 1 (full 3D clouds) everywhere else.
  local phone = input and input.style and input.style() == "touch"
  -- G505: with the flat cloud layer (a phone, or Settings > cloud volume 0, the Phone-like preset) the "clear" weather's 5% cloud cover shows
  -- almost no clouds, so the see-through window in the field wall was a flat pale square. A clear sky with 40% flat clouds instead
  -- (the volumetric ones read about the same); nothing else of "clear" changes.
  local flatClouds = phone
  if not flatClouds and settings and settings.get then
    local okS, vol = pcall(settings.get, "graphics.cloudVolume")
    flatClouds = okS and (tonumber(vol) or 1) <= 0.01
  end
  if flatClouds and weather and weather.define and weather.set then
    weather.define({ name = "clear_flat_clouds", clouds = 0.4, wind = 2, gust = 0.2, temperature = 18, sunlight = 1.0, ambient = 1.0, saturation = 1.0 })
    weather.set("clear_flat_clouds", 0)
  end
  if not phone then
    if sky and sky.cloudVolume then sky.cloudVolume(1) end
    -- soft cloud shadows: at full strength one cloud over the small arena made the whole field dark
    if sky and sky.cloudShadows then sky.cloudShadows(0.3) end
  end
  if audio and audio.event then
    -- G983: the library's meadow loop, else the engine's own (assets/ambience/meadow_day.flac): _music.lua's helper
    local opts = { loop = true, volume = 0.5 }
    if shared.cb and shared.cb.ambience then
      local voice, how = shared.cb.ambience("ambience.meadow_day", opts)
      print("scenery: ambience " .. (voice and ("playing (" .. how .. ")") or how))
    else
      local okA, voice, err = pcall(audio.event, "ambience.meadow_day", opts)
      print("scenery: ambience " .. ((okA and voice) and "playing" or "not found (" .. tostring(okA and err or voice) .. ")"))
    end
  end
end)

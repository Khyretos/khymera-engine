-- walk.lua: the walking tour (demos/walk_demo/README.md, task 122).
--
-- A character from the Synty packs (or the engine's mannequin) on a walk that makes the body react
-- to the world, a walking simulator for procedural animation (task 122d, Kees's route): up and down
-- the sand dunes (it leans into the hill), up stone stairs (each foot on its own step), past a ruin
-- wall (a hand brushes the stone), reaching up to ring a hanging bell, along the top of a narrow wall
-- like a beam with a drop on both sides (arms out for balance), down the far stairs, into a cave lit
-- by torches, sideways through a gap too tight for the shoulders (they turn, the arms tuck in), on
-- hands and knees through a cave too low to crouch in (PlayerCrawl.h), a run and a jump over a
-- ditch, bending down to pick up a lantern, and holding it up to the brazier to light the main light
-- as night falls. None of it is a clip: the player's procedural layers (games/template/
-- PlayerGestures.h and PlayerCrawl.h, player.reach / pickUp / gestures) put it on top of the walk.
--
-- The level is plain stone boxes where the feet need exact ground (stairs, the wall top, the
-- hallway), dressed with Synty pieces (POLYGON_Dungeon ruins, NatureBiomes_AridDesert rocks and
-- plants); the dunes are the engine's terrain. Without the packs the boxes stay, and one log line
-- says what is missing.
--
-- Options for tests and videos (developer builds, KHY_OPTION_<NAME>):
--   TOUR=1        starts with Autoplay on (the whole tour, by itself) and the tour's camera shots;
--                 the mouse or the right stick takes the camera back at any time. Without it you
--                 walk the route yourself; T (or the pause menu's Autoplay) switches it on and off
--   CAMERA=follow with TOUR=1: the gameplay camera from the start, no shots
--   RESETAT=<s>   presses Reset once, that many seconds in (checks and videos of the reset)
--   AUTOPLAYAT=<s> switches Autoplay as T does, once, that many seconds in
--   SKIN=<name>   the character to wear (default SK_Character_Female_Druid, then a few others);
--                 SKIN=0 keeps the mannequin
--   GESTURES=0    the procedural layer off, to compare (the plain clips)
--   HOUR=<h>      the hour the tour starts at (default 16.5)
--   SPRINT=1      the tour sprints (as Shift held) instead of walking: stairs at a sprint
--   START=stairsdown with TOUR=1: from the top of the stone stairs down them (not on the route)
--   PROOFCAM=feet  the proofs' camera close on the feet from the side (stairs_proof.sh KHY_PROOF_CAM=feet)
--   CAMSMOOTH=0    the tour's shots follow the body's height at once, as before the height spring
--   CAMTRACE=1     logs the shot's look point every frame ("walk: cam t x y z")
--   AT=<x>,<y>,<z> start standing there instead of at the camp (pictures, checks: AT=1.1,1.9,-23.5
--                 is beside the vases on the wall top)
--   SEED=<n>      a procedural route (G266): the same stations in Kees's order, but the seed draws the dunes,
--                 the stone (step height, the wall, the terrace, the beam's length and width, the cave, gap and
--                 crawl, the ditch), where the ruins stand and the rocks heap. The same seed gives the same
--                 route, on every PC. Without it the route is the hand-made one.
--   CRAWL_ROOF=<m> the crawl's height (0.6: lain under flat on the belly, G120 part 2); CRAWL_SIDE=1 films the crawl
--                 from its side (its left wall still stops the body but isn't drawn)

local opt = khy.option or function() return nil end

-- ------------------------------------------------------------------ G266: the procedural route
-- A seed (SEED=<n>) draws the route's measures; without one every draw gives the hand-made value, so the tour and
-- its proofs are unchanged. Its own generator (a 32-bit LCG, Numerical Recipes' constants), not math.random: the
-- same numbers on every PC and Lua build.
local SEED = tonumber(opt("seed") or "")
local rngState = SEED and (math.floor(SEED) % 4294967296) or 0
local function lcg(s) return (1664525 * s + 1013904223) % 4294967296 end
local function rand01()
  rngState = lcg(rngState)
  return rngState / 4294967296
end
-- Seeds next to each other (7, 8) start an LCG next to each other: a few turns first spread them apart.
for _ = 1, 4 do rngState = lcg(rngState) end
-- A measure: `hand` without a seed, else a draw between lo and hi.
local function draw(hand, lo, hi)
  if not SEED then return hand end
  return lo + (hi - lo) * rand01()
end
-- A measure that doesn't take a turn of the generator (for things built only when an art pack is there: with
-- them or without, every other draw stays the same).
local function drawAt(key, hand, lo, hi)
  if not SEED then return hand end
  local h = (math.floor(SEED) % 4294967296 + key * 40503) % 4294967296
  for _ = 1, 4 do h = lcg(h) end
  return lo + (hi - lo) * (h / 4294967296)
end
-- The hand-made route runs toward -z. A seed lengthens or shortens it at these places (old z, metres added): every
-- z of the hand-made layout goes through Z(), so whatever lies past a place moves on by what was added there.
local STRETCH = {
  { at = -22.0, add = draw(0, -2.0, 3.0), what = "the ruin wall" },
  { at = -36.0, add = draw(0, -2.0, 4.0), what = "the terrace past the bell" },
  { at = -50.5, add = draw(0, -3.0, 5.0), what = "the beam" },
  { at = -67.5, add = draw(0, -1.5, 2.5), what = "the cave" },
  { at = -73.25, add = draw(0, -1.0, 1.5), what = "the gap" },
  { at = -78.5, add = draw(0, -1.5, 2.5), what = "the crawl" },
  { at = -90.9, add = draw(0, 0.0, 0.3), what = "the ditch" },
  { at = -97.0, add = draw(0, 0.0, 2.0), what = "the walk to the fire" },
}
local function Z(z)
  local out = z
  for _, s in ipairs(STRETCH) do
    if z < s.at then out = out - s.add end
  end
  return out
end
-- A box along the route from old z a to old z b: its middle and length after the stretch.
local function span(a, b) return (Z(a) + Z(b)) * 0.5, math.abs(Z(a) - Z(b)) end
local STRETCHED = 0
for _, s in ipairs(STRETCH) do STRETCHED = STRETCHED + s.add end
if SEED then
  local parts = {}
  for _, s in ipairs(STRETCH) do parts[#parts + 1] = string.format("%s %+.1f m", s.what, s.add) end
  khy.log(string.format("walk: procedural route, seed %d: %s (%+.1f m in all)", math.floor(SEED), table.concat(parts, ", "), STRETCHED))
end
if player then
  pcall(player.steer, nil)
  pcall(player.hold, nil)
  pcall(player.look, nil)
end
local M = audio and audio.materials() or {}
local DUNGEON, DESERT = "POLYGON_Dungeon", "POLYGON_NatureBiomes_AridDesert"

-- ------------------------------------------------------------------ pieces
local missing = {}
local function load(pack, names)
  if type(names) == "string" then names = { names } end
  for _, n in ipairs(names) do
    local id = models.load(pack .. "/" .. n)
    if id then return id end
  end
  missing[#missing + 1] = pack .. "/" .. names[1]
  return nil
end

-- A model fitted into a box: its bounds scaled to `size` (per axis; a 0 keeps that axis in
-- proportion to the others), its bottom at the box's bottom, turned by yaw degrees.
local function fit(id, centre, size, yaw)
  if not id then return nil end
  local lo, hi = models.bounds(id)
  local ext = hi - lo
  yaw = yaw or 0
  local turned = (math.abs(yaw) % 180) > 45 and (math.abs(yaw) % 180) < 135
  local ex, ez = turned and ext.z or ext.x, turned and ext.x or ext.z
  local sx = size.x > 0 and size.x / math.max(ex, 1e-3) or 0
  local sy = size.y > 0 and size.y / math.max(ext.y, 1e-3) or 0
  local sz = size.z > 0 and size.z / math.max(ez, 1e-3) or 0
  local any = math.max(sx, sy, sz)
  if sx == 0 then sx = any end
  if sy == 0 then sy = any end
  if sz == 0 then sz = any end
  local s = turned and Vec(sz, sy, sx) or Vec(sx, sy, sz)
  local cx, cz = (lo.x + hi.x) * 0.5 * s.x, (lo.z + hi.z) * 0.5 * s.z
  local r = math.rad(yaw)
  local ox, oz = cx * math.cos(r) + cz * math.sin(r), -cx * math.sin(r) + cz * math.cos(r)
  local bottom = centre.y - size.y * 0.5
  if size.y <= 0 then bottom = centre.y end
  return models.spawn(id, { pos = Vec(centre.x - ox, bottom - lo.y * s.y, centre.z - oz), yaw = yaw, scale = s })
end

-- A model standing on the ground at x, z (its own size times scale).
local function place(id, pos, yaw, scale)
  if not id then return nil end
  scale = scale or 1
  local lo, hi = models.bounds(id)
  local cx, cz = (lo.x + hi.x) * 0.5 * scale, (lo.z + hi.z) * 0.5 * scale
  local r = math.rad(yaw or 0)
  local ox, oz = cx * math.cos(r) + cz * math.sin(r), -cx * math.sin(r) + cz * math.cos(r)
  return models.spawn(id, { pos = Vec(pos.x - ox, pos.y - lo.y * scale, pos.z - oz), yaw = yaw or 0, scale = Vec(scale, scale, scale) })
end

local P = {
  pillar = load(DUNGEON, { "SM_Env_Pillar_Square_01", "SM_Env_Pillar_Round_01" }),
  pillarBroken = load(DUNGEON, { "SM_Env_Pillar_Broken_01", "SM_Env_Pillar_Broken_02" }),
  pillarPile = load(DUNGEON, "SM_Env_Pillar_Broken_Pile_01"),
  wall = load(DUNGEON, { "SM_Env_Wall_01_DoubleSided", "SM_Env_Wall_01" }),
  wallBroken = load(DUNGEON, { "SM_Env_Wall_Broken_Edge_01", "SM_Env_Wall_Half_01" }),
  arch = load(DUNGEON, { "SM_Env_Wall_Archway_01", "SM_Env_Ceiling_Arch_01" }),
  vase = load(DUNGEON, { "SM_Prop_Vase_01", "SM_Prop_Vase_02" }),
  stoneLantern = load(DUNGEON, "SM_Env_Stone_Lantern_01"),
  lantern = load(DUNGEON, { "SM_Prop_Lantern_01", "SM_Prop_Lantern_02" }),
  bell = load(DUNGEON, { "SM_Prop_Lantern_02", "SM_Prop_Lantern_01" }),
  tent = load(DESERT, "SM_Prop_Tent_01"),
  sconce = load(DUNGEON, { "SM_Prop_Torch_Ornate_01", "SM_Prop_Torch_Ornate_02", "SM_Prop_Torch_02" }),
  brazier = load(DUNGEON, "SM_Prop_Brazier_01"),
  candles = load(DUNGEON, { "SM_Prop_Candles_01", "SM_Prop_Candles_02" }),
  rocks = {}, plants = {}, cacti = {},
}
for _, n in ipairs({ "SM_Env_Rock_02", "SM_Env_Rock_06", "SM_Env_Rock_10", "SM_Env_Rocks_Spikey_01" }) do
  local id = models.load(DESERT .. "/" .. n)
  if id then table.insert(P.rocks, id) end
end
for _, n in ipairs({ "SM_Env_Bush_Bramble_01", "SM_Env_Bush_Bramble_02", "SM_Env_Grass_01", "SM_Env_Succulent_01" }) do
  local id = models.load(DESERT .. "/" .. n)
  if id then table.insert(P.plants, id) end
end
for _, n in ipairs({ "SM_Env_Cactus_01", "SM_Env_Cactus_02", "SM_Env_Cactus_03" }) do
  local id = models.load(DESERT .. "/" .. n)
  if id then table.insert(P.cacti, id) end
end
if #P.rocks == 0 then missing[#missing + 1] = DESERT .. " rocks" end
local ownLantern = models.load("lantern") -- models/lantern.obj: a plain one, without the pack

-- ------------------------------------------------------------------ the land: dunes
local SAND, STONE = Vec(0.80, 0.64, 0.42), Vec(0.66, 0.55, 0.42)
local LAND_GROW = math.max(0, STRETCHED) -- a longer route gets a longer land (the same metres per height sample)
terrain.create { size = 180 + LAND_GROW, resolution = 181 + math.floor(LAND_GROW), flat = true, pos = Vec(0, 0, -20 - LAND_GROW * 0.5), material = M.Dirt or 0, rock = true, rockSlope = 32,
                 layers = { { name = "sand", color = SAND }, { name = "rock", color = Vec(0.60, 0.42, 0.28) },
                            { name = "hardpan", color = Vec(0.70, 0.56, 0.40) }, { name = "dust", color = Vec(0.86, 0.72, 0.52) } } }
-- The dunes the path climbs over (path along x = 0 from z = 18 to z = -10), and bigger ones beside it.
local DUNES = { { 0.5, 9, 6, 1.6 }, { -0.5, 1, 7, 2.4 }, { 0.8, -6.5, 5.5, 1.5 },
                { -14, 4, 12, 6 }, { 16, -2, 14, 7 }, { -18, -30, 16, 5 }, { 20, -38, 15, 6 }, { 0, 40, 22, 5 } }
-- G266: a seed draws the three the path climbs (where, how wide, how high) and the big ones beside it.
for i, d in ipairs(DUNES) do
  if i <= 3 then
    DUNES[i] = { draw(d[1], -1.0, 1.0), draw(d[2], d[2] - 1.5, d[2] + 1.5), draw(d[3], 4.5, 7.5), draw(d[4], 1.0, 2.6) }
  elseif i <= 7 then
    local sd = d[1] < 0 and -1 or 1
    DUNES[i] = { draw(d[1], sd * 12, sd * 22), Z(draw(d[2], d[2] - 8, d[2] + 8)), draw(d[3], 10, 17), draw(d[4], 4, 8) }
  end
end
for _, d in ipairs(DUNES) do
  terrain.raise(Vec(d[1], 0, d[2]), d[3], d[4])
end
for _, d in ipairs(DUNES) do terrain.smooth(Vec(d[1], 0, d[2]), d[3] * 1.2, 0.5) end
-- Level under the ruins (z -12 .. -62) and the camp at the end.
local RUINS_MID, RUINS_LEN = span(-14, -62)
local CAVE_MID, CAVE_LEN = span(-62, -106)
terrain.flatten(Vec(0, 0, RUINS_MID), 30 + (RUINS_LEN - 48) * 0.5, 0)
terrain.flatten(Vec(0, 0, CAVE_MID), 26 + (CAVE_LEN - 44) * 0.5, 0) -- task 122d: the cave, the ditch and the brazier
terrain.flatten(Vec(-4.5, 0, -11.5), 4, 0) -- the everyday steps' foot (the run-up proof): level sand, no dune
terrain.paint(Vec(0, 0, RUINS_MID), 26 + (RUINS_LEN - 48) * 0.5, "hardpan", 0.7)

-- ------------------------------------------------------------------ stone (boxes the feet stand on)
local function solid(pos, size, show)
  return physics.box { pos = pos, size = size, static = true, material = M.Stone or 0, visible = show ~= false, color = STONE }
end

-- The terrace the ruins stand on: 1.8 m up, from z = -15.6 back to z = -46.
-- (G266: a seed draws the step height, so the terrace stands 1.53 to 1.89 m up.)
local STEP_H, STEP_D = draw(0.2, 0.17, 0.21), 0.4
local TOP = STEP_H * 9
if SEED then
  khy.log(string.format("walk: seed %d: steps %.3f m (terrace %.2f m up)", math.floor(SEED), STEP_H, TOP))
end
do
  local mid, len = span(-15.6, -46)
  solid(Vec(0, TOP * 0.5, mid), Vec(14, TOP, len))
end
-- Stairs up to it: nine steps of 0.2 m, 0.4 m deep, from z = -12 to -15.6.
for i = 1, 9 do
  local h = STEP_H * i
  solid(Vec(0, h * 0.5, -12 - STEP_D * (i - 0.5)), Vec(3, h, STEP_D))
end
-- A second flight on the left (Kees 2026-12-01, the run-up proof): everyday steps, 0.18 m up and 0.28 m deep
-- (two of them make 0.56 m, so a run takes them two at a time; the stone stairs' 0.4 m treads never are), ten up
-- to the terrace from z = -12.8 to -15.6, 2 m wide at x = -4.5.
local NORMAL_X, NORMAL_H, NORMAL_D = -4.5, TOP / 10, 0.28
for i = 1, 10 do
  local h = NORMAL_H * i
  solid(Vec(NORMAL_X, h * 0.5, -12.8 - NORMAL_D * (i - 0.5)), Vec(2, h, NORMAL_D))
end
-- The ruin wall along the left of the path (its face at x = -0.95), z -18 .. -26.
local WALL_H = 2.4
local WALL_MID, WALL_LEN = span(-18, -26)
solid(Vec(-1.2, TOP + WALL_H * 0.5, WALL_MID), Vec(0.5, WALL_H, WALL_LEN), P.wall == nil)
if P.wall then
  local n = math.max(1, math.floor(WALL_LEN / 4.2 + 0.5)) -- pieces of about 4.2 m (two in the hand-made 8 m)
  local piece = WALL_LEN / n
  for k = 0, n - 1 do fit(P.wall, Vec(-1.2, TOP + WALL_H * 0.5, Z(-18) - piece * (k + 0.5)), Vec(0.5, WALL_H, piece), 90) end
end
-- The bell arch at z = -30: two pillars and the bell hanging under its top, a little right of the path.
local ARCH_Z = Z(-30)
for _, x in ipairs({ -1.6, 1.6 }) do
  solid(Vec(x, TOP + 1.6, ARCH_Z), Vec(0.6, 3.2, 0.6), P.pillar == nil)
  fit(P.pillar, Vec(x, TOP + 1.6, ARCH_Z), Vec(0.6, 3.2, 0.6), 0)
end
solid(Vec(0, TOP + 3.35, ARCH_Z), Vec(3.8, 0.3, 0.6))
local bellHook = Vec(0.42, TOP + 3.2, ARCH_Z + 0.35)
local bellBody = physics.box { pos = bellHook - Vec(0, 1.1, 0), size = Vec(0.26, 0.34, 0.26), density = 300, color = Vec(0.72, 0.52, 0.22),
                               visible = P.bell == nil, material = M.Metal or 0 }
local bellJoint, why = physics.joint { type = "ball", a = bellBody, pos = bellHook }
if not bellJoint then khy.log("walk: the bell's rope: " .. tostring(why)) end
local bellInst = P.bell and place(P.bell, bellHook - Vec(0, 1.27, 0), 0, 1) or nil
-- (Task 122d: the tight hallway that stood here is the gap in the cave now, after the beam, the
-- order Kees asked for: hill, beam, cave, gap, crawl, run and jump, lantern, light.)
-- The narrow wall: a ramp up from the terrace (z -42 .. -45) to its top at TOP + 1, then
-- 0.34 m wide to z = -56, with a drop on both sides; stairs down to the sand from there.
local WALL_TOP, NARROW = TOP + 1.0, draw(0.34, 0.3, 0.42)
for i = 1, 6 do -- the ramp as low steps (0.167 m), as narrow as the wall
  local h = (WALL_TOP - TOP) * i / 6
  solid(Vec(0, TOP + h * 0.5, Z(-42) - 0.5 * (i - 0.5)), Vec(NARROW, h, 0.5))
end
do
  local mid, len = span(-45, -56)
  solid(Vec(0, WALL_TOP * 0.5, mid), Vec(NARROW, WALL_TOP, len))
end
local DOWN = 14
for i = 1, DOWN do -- 0.2 m steps down to the sand, z -56 .. -61.6
  local h = WALL_TOP - (WALL_TOP / DOWN) * i
  if h > 0.01 then solid(Vec(0, h * 0.5, Z(-56) - STEP_D * (i - 0.5)), Vec(1.6, h, STEP_D)) end
end

-- ------------------------------------------------------------------ task 122d: the cave, the gap, the crawl
-- One rock along the path, hollowed three ways: a cave you walk through (2.2 m wide, 2.7 m high),
-- then a gap too tight for the shoulders (0.74 m), then a cave so low you go on hands and knees
-- (0.85 m high, 1.1 m wide). Plain stone boxes the body feels, rocks from the desert pack over them.
local CAVE = { { z0 = Z(-64.0), z1 = Z(-71.0), w = draw(2.2, 2.0, 2.6), h = 2.7, name = "cave" },
               { z0 = Z(-71.0), z1 = Z(-75.5), w = draw(0.74, 0.68, 0.8), h = 2.4, name = "gap" },
               { z0 = Z(-75.5), z1 = Z(-81.5), w = draw(1.1, 1.0, 1.25), h = draw(0.85, 0.8, 0.92), name = "crawl" } }
-- G120 part 2 test runs: KHY_OPTION_CRAWL_ROOF=<m> sets the crawl's height (0.5 to 1.2; 0.6 is lain under flat on the
-- belly). Without it the route's own height, as before.
local crawlRoof = tonumber(opt("crawl_roof") or "")
if crawlRoof then CAVE[3].h = math.max(0.5, math.min(1.2, crawlRoof)) end
-- CRAWL_SIDE=1 (G120 part 2 films: from behind, inside the rock, the 20392d736 film showed only brown walls): the crawl's
-- left wall still stops the body but isn't drawn, no rocks are heaped on that side of it, and the tour's crawl shot is
-- from the side, low, through where that wall is, so the body on its belly shows whole.
local crawlSide = opt("crawl_side") == "1"
local CAVE_WALL, CAVE_TOP = 0.9, 3.3
for _, c in ipairs(CAVE) do
  local len, mid = c.z0 - c.z1, (c.z0 + c.z1) * 0.5
  for _, sd in ipairs({ -1, 1 }) do
    local drawn = not (crawlSide and c.name == "crawl" and sd < 0)
    solid(Vec(sd * (c.w * 0.5 + CAVE_WALL * 0.5), CAVE_TOP * 0.5, mid), Vec(CAVE_WALL, CAVE_TOP, len), drawn)
  end
  -- The roof: from the space's top up to the rock's top (a thick one over the crawl).
  local roof = CAVE_TOP - c.h
  solid(Vec(0, c.h + roof * 0.5, mid), Vec(c.w + 0.02, roof, len), true)
end
-- Where one part meets the next, the rock fills what the narrower one leaves (no open seams).
solid(Vec(0, 2.4 + 0.15, Z(-71.0)), Vec(CAVE[1].w + 0.2, 0.3, 0.02), true)
-- Rocks heaped over it so it reads as one rock, not boxes: beside the walls and on the roof, never
-- inside (they are only drawn, the boxes are what the body feels).
local function caveAt(z) return z > CAVE[1].z1 and CAVE[1] or (z > CAVE[2].z1 and CAVE[2] or CAVE[3]) end
if #P.rocks > 0 then
  local heap = { { -1, -65.5, 3.0 }, { 1, -67.5, 3.2 }, { -1, -70.0, 2.8 }, { 1, -73.0, 3.0 }, { -1, -76.5, 2.6 },
                 { 1, -79.0, 2.8 }, { -1, -80.6, 2.2 }, { 0, -67.5, 2.4 }, { 0, -73.0, 2.0 }, { 0, -78.5, 2.2 } }
  for i, r in ipairs(heap) do
    r = { r[1], Z(r[2]), drawAt(i, r[3], r[3] * 0.85, r[3] * 1.15) }
    local c, size = caveAt(r[2]), r[3]
    if not (crawlSide and c.name == "crawl" and r[1] < 0) then
      local x = r[1] * (c.w * 0.5 + CAVE_WALL + size * 0.5 - 0.35)
      local bottom = r[1] == 0 and CAVE_TOP - 0.3 or -0.15
      fit(P.rocks[(i - 1) % #P.rocks + 1], Vec(x, bottom + size * 0.4, r[2]), Vec(size, size * 0.8, size), i * 47)
    end
  end
end
-- The torches on the cave walls, their light in the flame: the flame burns in the middle of the
-- torch head's vertices (models.centreAt, the way dungeon_demo puts it there), not at the model's
-- box, so the light sits on the torch head, not beside it (task 122d; the old lights were off them).
local torches = {}
local function flameOn(id, _, pos, yaw)
  if not id then return pos + Vec(0, 0.35, 0) end
  local lo, hi = models.bounds(id)
  local head = models.centreAt and models.centreAt(id, 0.9, 1.0) or Vec((lo.x + hi.x) * 0.5, hi.y, (lo.z + hi.z) * 0.5)
  local r = math.rad(yaw or 0)
  local function turn(px, pz) return px * math.cos(r) + pz * math.sin(r), -px * math.sin(r) + pz * math.cos(r) end
  local ox, oz = turn((lo.x + hi.x) * 0.5, (lo.z + hi.z) * 0.5)
  local qx, qz = turn(head.x, head.z)
  return Vec(pos.x - ox + qx, pos.y - lo.y + head.y + 0.03, pos.z - oz + qz)
end
-- Torches on the walls of the cave and the gap; candles on the floor of the crawl (a torch would
-- not fit under its roof).
for _, t in ipairs({ { -1, -65.6, 1.7 }, { 1, -69.2, 1.7 }, { -1, -73.2, 1.6 }, { 1, -78.6, 0 } }) do
  t = { t[1], Z(t[2]), t[3] }
  local c = caveAt(t[2])
  local small = t[3] < 0.5
  local id = small and P.candles or P.sconce
  local x = t[1] * (c.w * 0.5 - (small and 0.12 or 0.06))
  local yaw = t[1] < 0 and 90 or -90 -- facing into the cave
  local pos = Vec(x, t[3], t[2])
  if id then place(id, pos, yaw, 1) end
  local flame = flameOn(id, nil, pos, yaw)
  -- Inverse-square fade, the dungeon's numbers (lesson lighting/lamps-fade-with-distance).
  local base = small and 3 or 8
  torches[#torches + 1] = { flame = flame, base = base,
    light = light.point { pos = flame + Vec(0, 0.05, 0), color = Vec(1.0, 0.6, 0.28), intensity = base, range = small and 4 or 7, shadows = true, inverseSquare = true },
    fx = fx.start("torch", flame, { scale = small and 0.25 or 0.35 }),
    sound = audio.event("fire.torch", { pos = flame, loop = true, volume = 0.35, near = 0.5, range = 6 }) }
end
-- Out of the rock: a run and a jump over a ditch. Two stone banks 0.4 m high with 1.2 m between
-- them (a missed jump steps out again: 0.4 m is what the controller climbs).
local BANK_H = 0.4
solid(Vec(0, BANK_H * 0.25, Z(-86.6)), Vec(1.8, BANK_H * 0.5, 0.4)) -- a step up
solid(Vec(0, BANK_H * 0.5, Z(-88.6)), Vec(1.8, BANK_H, 3.6))
solid(Vec(0, BANK_H * 0.5, Z(-93.0)), Vec(1.8, BANK_H, 3.2))
solid(Vec(0, BANK_H * 0.25, Z(-94.8)), Vec(1.8, BANK_H * 0.5, 0.4)) -- a step down
-- The main light at the end: a brazier on a stone plinth, lit from the lantern.
local PLINTH_H = 0.85
local brazierAt = Vec(0, 0, Z(-104.0))
solid(brazierAt + Vec(0, PLINTH_H * 0.5, 0), Vec(0.8, PLINTH_H, 0.8))
local bowlTop
if P.brazier then
  fit(P.brazier, brazierAt + Vec(0, PLINTH_H + 0.25, 0), Vec(0.7, 0.5, 0.7), 0)
  bowlTop = brazierAt + Vec(0, PLINTH_H + 0.5, 0)
else
  solid(brazierAt + Vec(0, PLINTH_H + 0.15, 0), Vec(0.6, 0.3, 0.6), true, Vec(0.25, 0.22, 0.2))
  bowlTop = brazierAt + Vec(0, PLINTH_H + 0.3, 0)
end

-- Ruins round about: pillars, broken walls, rubble, vases (they break when a stone hits them).
local RUINS = { { -4.5, -18, "pillar" }, { 4.0, -20, "pillarBroken" }, { 5.5, -26, "pillar" }, { -4.8, -27, "pillarBroken" },
                { 3.2, -33, "wallBroken", 90 }, { -3.5, -37, "pillarPile" }, { 4.5, -43, "pillarBroken" }, { -5.5, -44, "pillar" } }
local RUIN_KINDS = { "pillar", "pillarBroken", "pillarPile", "wallBroken" }
for i, r in ipairs(RUINS) do
  -- G266: a seed moves each one along its side of the path and picks what it is.
  local sd = r[1] < 0 and -1 or 1
  RUINS[i] = { draw(r[1], sd * 3.2, sd * 6.0), Z(math.max(-45, math.min(-16.5, draw(r[2], r[2] - 2.5, r[2] + 2.5)))),
               SEED and RUIN_KINDS[math.floor(rand01() * #RUIN_KINDS) + 1] or r[3], SEED and math.floor(rand01() * 4) * 90 or r[4] }
end
for _, r in ipairs(RUINS) do
  local id = P[r[3]]
  if id then
    place(id, Vec(r[1], TOP, r[2]), r[4] or 0, 1)
  else
    solid(Vec(r[1], TOP + 1.2, r[2]), Vec(0.6, 2.4, 0.6))
  end
end
local vases = {}
local vasesBroken = {}
-- Made again by Reset (task 122g): broken vases stand up whole.
local function makeVases()
  for _, id in ipairs(vases) do pcall(breakable.remove, id) end
  vases, vasesBroken = {}, {}
  for i, v in ipairs({ { 1.6, -24.5 }, { 2.2, -25.2 }, { 1.9, -26.0 } }) do
    local id = breakable.box { pos = Vec(v[1], TOP + 0.35, Z(v[2])), size = Vec(0.4, 0.7, 0.4), material = "stone", chunk = 0.14, strength = 1, arm = 1, seed = i, model = P.vase }
    vases[#vases + 1] = id
  end
end
makeVases()
-- The camp at the start and the fire at the end.
place(P.tent, Vec(5, terrain.height(5, 17) or 0, 17), -30, 1)
place(P.stoneLantern, Vec(-2.5, 0, Z(-102)), 0, 1)
-- Rocks, cacti and plants on the sand (they sway in the wind), clear of the path.
local path = { { pos = Vec(0, 0, 8), radius = 3 }, { pos = Vec(0, 0, -2), radius = 3 },
               { pos = Vec(0, 0, RUINS_MID), radius = 28 + (RUINS_LEN - 48) * 0.5 },
               { pos = Vec(0, 0, CAVE_MID), radius = 26 + (CAVE_LEN - 44) * 0.5 }, { pos = Vec(5, 0, 17), radius = 4 },
               -- the everyday steps and the run-up proof's shot from their left (a rock there hid the body: PC film 2026-12-01)
               { pos = Vec(NORMAL_X - 2.5, 0, -12), radius = 6.5 } }
local function scatterAll(list, rule)
  for i, id in ipairs(list) do
    local r = { model = id, density = rule.density / #list, seed = rule.seed * 10 + i, clear = path, maxSlope = rule.maxSlope or 25,
                scale = rule.scale, align = rule.align, sway = rule.sway, solid = rule.solid }
    terrain.scatter(r)
  end
end
if #P.cacti > 0 then scatterAll(P.cacti, { density = 0.35, seed = 1, scale = { 0.7, 1.3 }, solid = 0.3 }) end
if #P.rocks > 0 then scatterAll(P.rocks, { density = 0.8, seed = 2, scale = { 0.6, 1.8 }, align = true }) end
if #P.plants > 0 then scatterAll(P.plants, { density = 2.5, seed = 3, align = true, sway = 0.6 }) end
terrain.grass { density = 60, max = 12000, height = 0.25, color = Vec(0.62, 0.56, 0.32), sway = 1, clear = path }

if #missing > 0 then
  khy.log("walk: missing from the packs (plain stone stands in): " .. table.concat(missing, ", "))
end

-- ------------------------------------------------------------------ sky, light, sound
mood.set("golden_hour")
-- The clock and the clouds are the game.json "dayNight" block (G247; Inspector > The game > Time of day):
-- 16.5 h, a 900 s day (90 s of tour = 2.4 hours), clouds 0.45, shadows 0.6. HOUR=<h> moves the start.
if weather then weather.set("clear", 0) end
fx.wind(Vec(2.5, 0, -1.0))
mist.set { thickness = 0.4, density = 0.12, coverage = 0.35, drift = 0.4, base = 0 } -- dust lying in the hollows
mist.ground(true)
probes.bake { min = Vec(-7, 0.2, Z(-47)), max = Vec(7, 6, -14), spacing = 2.5, live = true }
-- The main light (the brazier) stays dark until the lantern lights it (lightBrazier below).
local fireLight, fireFx, fireSound = nil, nil, nil
local music = audio.event("music.desert", { loop = true, volume = 0.3, category = "music", fade = 4 })
if not music then khy.log("walk: no desert music in the sound library (tools/sounds/map_sounds.py)") end
audio.event("ambience.wind_soft", { loop = true, volume = 0.5, category = "ambience", fade = 3 })
-- The cave rings like a stone room.
do
  local mid, len = span(-64, -81.5)
  audio.reverbZone { pos = Vec(0, 1.4, mid), size = Vec(CAVE[1].w + 0.2, 2.8, len), preset = "hall", rt60 = 1.1, fade = 1 }
end

-- ------------------------------------------------------------------ settings (the pause menu)
settings.add { key = "walk.gestures", kind = "toggle", default = opt("gestures") ~= "0", label = "Body reacts to the world",
               hint = "Reaching, picking up, squeezing, balancing, leaning into hills, a hand on the walls. Off: the plain clips." }
settings.add { key = "walk.turn", kind = "slider", min = 0, max = 90, step = 5, default = 62, format = "%.0f deg", label = "Shoulder turn in tight spaces",
               hint = "How far the upper body turns sideways between close walls." }
settings.add { key = "walk.lean", kind = "slider", min = 0, max = 1.5, step = 0.1, default = 0.5, format = "%.1fx", label = "Lean into slopes",
               hint = "Degrees of lean per degree of hill." }
settings.add { key = "walk.balance", kind = "slider", min = 0, max = 1, step = 0.1, default = 1, format = "%.1f", label = "Arms out for balance",
               hint = "How far the arms go out on a narrow wall." }
settings.add { key = "walk.touch", kind = "toggle", default = true, label = "Hand on nearby walls", hint = "A hand brushes a wall you walk close to." }
settings.add { key = "walk.prints", kind = "toggle", default = true, label = "Footprints in the sand", hint = "Prints that fade after a while." }

local function applySettings()
  local on = settings.get("walk.gestures")
  player.gestures { reach = on, pickUp = on, squeeze = on, balance = on, slope = on, look = on, wallTouch = on and settings.get("walk.touch"),
                    squeezeTurn = settings.get("walk.turn"), slopeLean = settings.get("walk.lean"), balanceArms = settings.get("walk.balance") }
end

-- ------------------------------------------------------------------ the character
local SKINS = { "SK_Character_Female_Druid", "SK_Chr_Farmer_Male_01", "SK_Character_Dummy_Male_01" }
local skinName = opt("skin")
if skinName ~= "0" then
  local tried = skinName and { skinName } or SKINS
  local worn = false
  for _, n in ipairs(tried) do
    local id = models.load(n)
    if id and player.skin(id) then
      khy.log("walk: the character is " .. n)
      worn = true
      break
    end
  end
  if not worn then khy.log("walk: no Synty character found (" .. table.concat(tried, ", ") .. "): the mannequin walks") end
end

-- ------------------------------------------------------------------ things to do
local tour = nil -- the autoplay tour while it is on (below)
local lanternModel = P.lantern or ownLantern
local lantern = { pos = Vec(0.55, 0, Z(-99.0)), held = false, inst = nil, light = nil }
lantern.inst = lanternModel and place(lanternModel, lantern.pos, 20, 1) or nil
local function lanternGround() return lantern.pos + Vec(0, 0.12, 0) end

local rang = 0
-- The tour's counts in the game's store (bells rung, visits). G120 part 2 (BUILD 20392d736: walk.lua:1019 "attempt to
-- write a readonly database", the save file there can't be written): a count that can't be kept is logged once and the
-- run goes on, instead of an error out of the Init hook.
local storeWarned = false
local function count(key)
  local ok, err = pcall(store.add, key, 1)
  if not ok and not storeWarned then
    storeWarned = true
    khy.log("walk: the store can't be written (" .. tostring(err) .. "): the counts are not kept")
  end
end

local function ringBell(pos)
  local b = physics.position(bellBody)
  physics.impulse(bellBody, (b - pos):normalized() * 2.5 + Vec(0, 0.2, 0), b)
  audio.event("bell.ring", { pos = b, volume = 0.8, near = 2, range = 30 })
  input.rumble(0.3, 0.5, 0.25)
  rang = rang + 1
  count("walk.bells")
end

local function takeLantern()
  if lantern.held or not lantern.inst then return end
  local ok = player.pickUp(lanternGround(), { instance = lantern.inst, model = lanternModel, grip = 0.92, radius = 0.012, low = true })
  if ok then
    lantern.held = true
    lantern.taking = khy.time()
    audio.event("item.pickup", { pos = lantern.pos, volume = 0.8 })
  else
    -- No animated body: it simply comes along.
    models.remove(lantern.inst)
    lantern.held = true
    player.hold(lanternModel, { grip = 0.92, radius = 0.012, low = true })
  end
end

-- The main light: the brazier catches from the lantern's flame (task 122d: the end of the route).
local fireLit = 0
local function lightBrazier()
  if fireLight then return end
  fireLit = khy.time()
  fireLight = light.point { pos = bowlTop + Vec(0, 0.35, 0), color = Vec(1.0, 0.62, 0.3), intensity = 0.1, range = 18, shadows = true, inverseSquare = true }
  fireFx = fx.start("campfire", bowlTop - Vec(0, 0.05, 0), { scale = 0.7 })
  fireSound = audio.event("fire.torch", { pos = bowlTop, loop = true, volume = 0.8, near = 1, range = 16 })
  input.rumble(0.2, 0.3, 0.3)
  khy.log(string.format("walk: the main light is lit at %.1f s", khy.time() - (tour and tour.started or 0)))
end
-- The lantern goes up in front, toward the brazier (PlayerBody eases it up from the side).
local function raiseLantern()
  if not lantern.held then takeLantern() end
  player.hold(lanternModel, { grip = 0.92, radius = 0.012, low = false })
  lantern.raising = khy.time()
  player.look(bowlTop) -- an action with an intention brings its look (task 122d): eyes on the bowl
end
-- The lantern's flame sits in the middle of its glass, under the handle it hangs by: from the top
-- the body reports, down by most of the lantern's height (it is carried upright). Moved right after
-- the body has placed the lantern (player.onHeld), so it is never a frame behind (task 133k's rule).
local lanternDrop = 0.12
if lanternModel then
  local lo, hi = models.bounds(lanternModel)
  lanternDrop = (hi.y - lo.y) * 0.55
end
if player.onHeld then
  player.onHeld(function(top, head)
    if not lantern.held then return end
    local flame = Vec(head.x, top.y - lanternDrop, head.z)
    lantern.flame = flame
    if not lantern.light then
      lantern.light = light.point { pos = flame, color = Vec(1.0, 0.7, 0.38), intensity = 3, range = 7, shadows = true }
      lantern.fx = fx.start("torch", flame, { scale = 0.3 })
    end
    light.move(lantern.light, flame + Vec(0, 0.04, 0))
    fx.move(lantern.fx, flame)
  end)
end

-- "fire": throw a stone where you look (task 122g). A real one: a stone sits in the hand while the
-- arm draws back (UAL2's OverhandThrow on the arms, mirrored for the left hand while the right holds
-- the lantern), leaves the hand as the arm comes over, flies, bounces and rolls (a Jolt sphere, so
-- it knocks the vases over and breaks them), and stays where it lands until Reset. Without UAL2 the
-- arm reaches back over the shoulder and out (player.reach). The old pebble was breakable.ball, which
-- is FEMFX only: without FEMFX (the default build) nothing flew at all.
local ROCK_R = 0.075                      -- m: a stone you can see, as big as a fist
local ROCK_SPEED, ROCK_LIFT = 13, 2.6     -- m/s along the aim, and up
local ROCKS_KEPT = 12                     -- the oldest goes when there are more
local ROCK_COLOR = Vec(0.52, 0.45, 0.37)
local rockModel = P.rocks[1]
local rockFit = nil -- the model's scale and its middle (so it is drawn round the sphere's centre)
if rockModel then
  local lo, hi = models.bounds(rockModel)
  local size = math.max(hi.x - lo.x, hi.y - lo.y, hi.z - lo.z, 1e-3)
  local k = ROCK_R * 2.1 / size
  rockFit = { scale = k, mid = Vec((lo.x + hi.x) * 0.5, (lo.y + hi.y) * 0.5, (lo.z + hi.z) * 0.5) * k }
end
local thrown = {}   -- { body, inst, yaw, spin }
local throwing = nil -- the throw under way: { t, hand, dir, inst, last, released }

-- The rock model drawn with its middle at `at`, turned by yaw (degrees).
local function drawRock(inst, at, yaw)
  if not inst or not rockFit then return end
  local r = math.rad(yaw)
  local m = rockFit.mid
  local ox, oz = m.x * math.cos(r) + m.z * math.sin(r), -m.x * math.sin(r) + m.z * math.cos(r)
  models.move(inst, Vec(at.x - ox, at.y - m.y, at.z - oz), yaw, rockFit.scale)
end

local function startThrow(pos, facing)
  if throwing then return end
  local dir = Vec(facing.x, 0, facing.z)
  dir = dir:length() > 1e-3 and dir:normalized() or Vec(0, 0, -1)
  local hand = lantern.held and "left" or "right"
  local played = player.strike and player.strike("OverhandThrow", { rate = 1.15, mirror = hand == "left" }) or false
  if not played then
    -- No clip: the hand goes back over the shoulder first (the release comes after it, below).
    local side = Vec(-dir.z, 0, dir.x) * (hand == "left" and -0.22 or 0.22)
    player.reach(pos + Vec(0, 1.75, 0) - dir * 0.3 + side, { hand = hand, hold = 0.12 })
  end
  local inst = rockFit and models.spawn(rockModel, { pos = pos + Vec(0, 1, 0), scale = Vec(rockFit.scale, rockFit.scale, rockFit.scale) }) or nil
  throwing = { t = 0, hand = hand, dir = dir, inst = inst, clip = played, yaw = 0, turn = true } -- the body turns to the throw (the tour's too, task 122h)
  audio.event("cloth.rustle", { pos = pos + Vec(0, 1.4, 0), volume = 0.4 })
end

local function releaseRock(from, dir, aimAt)
  local v = dir * ROCK_SPEED + Vec(0, ROCK_LIFT, 0)
  if aimAt then -- the tour aims at something: a lob that lands on it (flat ground, no drag)
    local d = Vec(aimAt.x - from.x, 0, aimAt.z - from.z)
    local dist = d:length()
    local t = math.max(0.25, dist / ROCK_SPEED)
    v = d / math.max(dist, 1e-3) * (dist / t) + Vec(0, (aimAt.y - from.y) / t + 4.9 * t, 0)
  end
  khy.log(string.format("walk: stone thrown from %.2f %.2f %.2f at %.1f m/s", from.x, from.y, from.z, v:length()))
  local body = physics.sphere { pos = from, radius = ROCK_R, density = 2400, velocity = v, friction = 0.7, bounce = 0.25,
                                material = M.Stone or 0, color = ROCK_COLOR, visible = rockFit == nil }
  thrown[#thrown + 1] = { body = body, inst = throwing and throwing.inst or nil, yaw = 0, spin = 360 + math.random() * 360,
                          trace = opt("stonetrace") == "1" and 0 or nil }
  if #thrown > ROCKS_KEPT then
    local old = table.remove(thrown, 1)
    physics.remove(old.body)
    if old.inst then models.remove(old.inst) end
  end
  input.rumble(0.15, 0.25, 0.1)
end

-- Every frame: the stone stays in the hand until the arm comes over (the hand moving forward fast,
-- after the draw back), then flies; the thrown ones are drawn where their bodies are.
local function updateThrow(dt, pos)
  if throwing then
    throwing.t = throwing.t + dt
    local hand = player.hand and player.hand(throwing.hand) or nil
    local at = hand or (pos + Vec(0, 1.5, 0))
    -- The stone in the palm: a little past the wrist, along the forearm's way (the hand's motion).
    if throwing.last then
      local moved = (at - throwing.last)
      local speed = moved:length() / math.max(dt, 1e-4)
      local forward = moved:dot(throwing.dir) / math.max(dt, 1e-4)
      throwing.peak = math.max(throwing.peak or 0, at.y - pos.y)
      -- Release: the hand comes forward fast once it has been up by the head (or late, at the latest).
      local drawn = throwing.t > 0.2 and (throwing.peak or 0) > 1.55
      if (drawn and forward > 3.5 and speed > 4) or throwing.t > 1.1 then
        releaseRock(at + throwing.dir * 0.06, throwing.dir, throwing.aimAt)
        throwing.released = throwing.t
      elseif not throwing.clip and throwing.t > 0.24 and not throwing.forward then
        -- The stand-in: the arm comes over to the front now.
        throwing.forward = true
        player.reach(pos + Vec(0, 1.55, 0) + throwing.dir * 0.75, { hand = throwing.hand, hold = 0.05 })
      end
    end
    throwing.last = at
    -- Manual play: the body turns to where you aim while the arm draws back (the stick, when it is
    -- pushed, still has the walk: player.steer only acts while it is idle).
    if throwing.turn then player.steer(throwing.released and nil or throwing.dir * 0.12, { upTo = 0 }) end -- (a turn on the spot: nothing ahead to be free)
    if not throwing.released then
      drawRock(throwing.inst, at + throwing.dir * 0.05, throwing.yaw)
    else
      throwing = nil
    end
  end
  -- A vase a stone broke says so once (the videos' and checks' proof that the stone hit).
  for i, vaseId in ipairs(vases) do
    if not vasesBroken[i] and breakable.broken(vaseId) then
      vasesBroken[i] = true
      khy.log(string.format("walk: vase %d broken", i))
    end
  end
  for _, r in ipairs(thrown) do
    if r.trace and r.trace < 1.5 then -- where the stone goes, for the log (KHY_STONE_TRACE)
      r.trace = r.trace + dt
      local p = physics.position(r.body)
      khy.log(string.format("walk: stone at %.2f %.2f %.2f", p.x, p.y, p.z))
    end
    if r.inst then
      local v = physics.velocity(r.body)
      r.yaw = (r.yaw + r.spin * math.min(1, v:length() / 4) * dt) % 360 -- it turns while it flies and rolls
      drawRock(r.inst, physics.position(r.body), r.yaw)
    end
  end
end

local function clearRocks()
  for _, r in ipairs(thrown) do
    physics.remove(r.body)
    if r.inst then models.remove(r.inst) end
  end
  thrown = {}
  if throwing and throwing.inst then models.remove(throwing.inst) end
  throwing = nil
end

-- ------------------------------------------------------------------ the tour (Autoplay)
-- Task 122g (Kees: "I would actually like to control the character myself ... have the two
-- options"): you walk the route yourself, with the controls every demo has; Autoplay (T, or the
-- pause menu) walks it for you from the station you are at, and the camera stays yours.
-- The tour walks (a walk shows the feet best); RUN=1 jogs it. run() always runs (the jump).
local function walk(x, z) return { walk = Vec(x, 0, z), slow = opt("run") ~= "1" and opt("sprint") ~= "1", fast = opt("sprint") == "1" } end
local function run(x, z) return { walk = Vec(x, 0, z), slow = false } end
local function stand(s) return { wait = s } end
-- Stations (START=<name> begins the tour there, for checks): where the feet go first.
local STATIONS = { dunes = Vec(0, 0, 18), stairs = Vec(0, 0, -10.5), wall = Vec(-0.5, TOP, -17.5), bell = Vec(0, TOP, Z(-27.5)),
                   narrow = Vec(0, TOP, Z(-41.6)), cave = Vec(0, 0, Z(-62.4)), gap = Vec(0, 0, Z(-70.2)), crawl = Vec(0, 0, Z(-74.6)),
                   run = Vec(0, 0, Z(-82.6)), lantern = Vec(0, 0, Z(-96.4)), light = Vec(0, 0, Z(-100.8)),
                   stairsdown = Vec(0, TOP, -16.4), stairsproof = Vec(0, 0, -10.6), jumpproof = Vec(0, 0, -10.6),
                   runproof = Vec(0, 0, -10.6), balanceproof = Vec(0, 0, -10.6), runproof2 = Vec(NORMAL_X, 0, -10.6) }
-- START=stairsproof (Kees 2026-11-29, tools/anim_weight/stairs_proof.sh): the stone stairs walked and run up
-- and down, with stops, turns about at the top and the bottom, and quick turns on the flight while the pace
-- changes between a walk and a run. Each part logs "walk: proof <what>" as it starts, for the report.
local PROOF_BOTTOM, PROOF_TOP = -10.6, -16.3
local function proofWalk(z) return { walk = Vec(0, 0, z), slow = true } end
local function proofRun(z) return { walk = Vec(0, 0, z), slow = false } end
local function proofMark(what) return { mark = what } end
local function stairsProofSteps()
  return {
    { station = "stairsproof" }, stand(1.0),
    proofMark("walk up"), proofWalk(PROOF_TOP), proofMark("stand at the top"), stand(1.0),
    proofMark("walk down"), proofWalk(PROOF_BOTTOM), proofMark("stand at the bottom"), stand(1.0),
    proofMark("run up"), proofRun(PROOF_TOP), proofMark("stand at the top"), stand(1.0),
    proofMark("run down"), proofRun(PROOF_BOTTOM), proofMark("stand at the bottom"), stand(1.0),
    proofMark("walk up"), proofWalk(PROOF_TOP), proofMark("stand still"), stand(1.5),
    proofMark("turn about at the top"), { face = Vec(0, TOP, -10) }, stand(0.5),
    proofMark("walk down"), proofWalk(PROOF_BOTTOM),
    proofMark("turn about at the bottom"), { face = Vec(0, 0, -20) }, stand(0.5),
    proofMark("run up"), proofRun(PROOF_TOP),
    proofMark("turn about at the top"), { face = Vec(0, TOP, -10) }, stand(0.5),
    proofMark("run down"), proofRun(PROOF_BOTTOM),
    proofMark("turn about at the bottom"), { face = Vec(0, 0, -20) }, stand(0.5),
    proofMark("quick: run up halfway"), proofRun(-13.6),
    proofMark("quick: turn, walk down"), proofWalk(-12.0),
    proofMark("quick: turn, run up"), proofRun(-14.8),
    proofMark("quick: turn, walk down"), proofWalk(-13.2),
    proofMark("quick: turn, walk up"), proofWalk(PROOF_TOP),
    proofMark("quick: turn, run down"), proofRun(-13.0),
    proofMark("quick: turn, run up"), proofRun(-15.2),
    proofMark("quick: turn, walk down"), proofWalk(PROOF_BOTTOM),
    proofMark("stand at the bottom"), stand(1.5), proofMark("end"),
  }
end
-- START=runproof (Kees 2026-12-01: "The only thing I haven't seen is running up the stairs"; stairs_proof.sh with
-- KHY_PROOF_START=runproof KHY_PROOF_FRAMES=2600): jogging and sprinting up and back down, on the stone stairs (0.4 m
-- treads: a tread a step) and on the everyday flight beside them (0.28 m: two treads a step at a run), with a stop
-- at the top and the bottom of each.
local function proofGo(x, z, pace) return { walk = Vec(x, 0, z), slow = false, fast = pace == "sprint" } end
-- START=runproof2: the everyday flight's part alone (from its foot), for quick checks.
local function runProofSteps(everydayOnly)
  local steps = { { station = everydayOnly and "runproof2" or "runproof" }, stand(1.0) }
  local flights = { { x = 0, name = "stone stairs (0.4 m treads)" }, { x = NORMAL_X, name = "everyday steps (0.28 m treads)" } }
  if everydayOnly then
    flights = { flights[2] }
    steps[#steps + 1] = { face = Vec(NORMAL_X, 0, -20) }
  end
  for _, flight in ipairs(flights) do
    if flight.x ~= 0 and not everydayOnly then
      steps[#steps + 1] = proofMark("walk over to the " .. flight.name)
      steps[#steps + 1] = { walk = Vec(flight.x, 0, PROOF_BOTTOM), slow = true }
      steps[#steps + 1] = { face = Vec(flight.x, 0, -20) }
      steps[#steps + 1] = stand(0.8)
    end
    for _, pace in ipairs({ "jog", "sprint" }) do
      steps[#steps + 1] = proofMark(pace .. " up the " .. flight.name)
      steps[#steps + 1] = proofGo(flight.x, PROOF_TOP, pace)
      steps[#steps + 1] = proofMark("stand at the top")
      steps[#steps + 1] = stand(1.0)
      steps[#steps + 1] = proofMark(pace .. " down the " .. flight.name)
      steps[#steps + 1] = proofGo(flight.x, PROOF_BOTTOM, pace)
      steps[#steps + 1] = proofMark("stand at the bottom")
      steps[#steps + 1] = { face = Vec(flight.x, 0, -20) }
      steps[#steps + 1] = stand(1.0)
    end
  end
  steps[#steps + 1] = proofMark("end")
  return steps
end

-- START=balanceproof (Kees 2026-12-01, the run-up film: "never cross your legs"; a leg went through the other turning about
-- at the foot of the flight, and both legs swung to one side walking over to the everyday steps): the turns and the walk
-- over on their own, short, for the balance checks (stairs_proof.sh KHY_PROOF_START=balanceproof KHY_PROOF_FRAMES=1500).
local function balanceProofSteps()
  return {
    { station = "balanceproof" }, { face = Vec(0, 0, -20) }, stand(1.0),
    proofMark("turn about, standing"), { face = Vec(0, 0, 0) }, stand(1.0),
    proofMark("turn back, standing"), { face = Vec(0, 0, -20) }, stand(1.0),
    proofMark("walk over to the everyday steps"), { walk = Vec(NORMAL_X, 0, PROOF_BOTTOM), slow = true },
    proofMark("turn to the flight"), { face = Vec(NORMAL_X, 0, -20) }, stand(1.0),
    proofMark("turn about, standing"), { face = Vec(NORMAL_X, 0, 0) }, stand(1.0),
    proofMark("jog back to the stone stairs"), { walk = Vec(0, 0, PROOF_BOTTOM), slow = false },
    proofMark("turn to the flight"), { face = Vec(0, 0, -20) }, stand(1.0),
    proofMark("end"),
  }
end

-- START=jumpproof (Kees 2026-11-30: "the jumping is still bad"; tools/anim_weight/stairs_proof.sh with
-- KHY_PROOF_START=jumpproof): at the foot of the stone stairs, the three jumps (task 241: a tap skips, a standing hold
-- squats, a running hold braces for a long jump) standing, walking and sprinting, a sprint's long jump onto the stairs
-- and a jump down off them. A leap step presses jump (held `hold` seconds) `at` seconds after it starts, steering to
-- `walk` (if any) the whole time, and lasts `wait` seconds.
local function leap(hold, wait, to, at, pace)
  return { leap = hold, wait = wait, to = to, at = at or 0, slow = pace == "walk", fast = pace == "sprint" }
end
local function jumpProofSteps()
  return {
    { station = "jumpproof" }, { face = Vec(0, 0, 0) }, stand(1.0),
    proofMark("tap jump, standing"), leap(0, 1.6),
    proofMark("squat jump, standing (held)"), leap(0.7, 2.4),
    proofMark("walk, tap jump"), leap(0, 2.2, Vec(0, 0, -6.0), 0.8, "walk"),
    proofMark("turn about"), { face = Vec(0, 0, -20) }, stand(0.6),
    proofMark("sprint, long jump onto the stairs (held)"), leap(0.4, 2.2, Vec(0, 0, -12.4), 0.55, "sprint"),
    proofMark("stand on the stairs"), stand(1.0),
    proofMark("turn about on the stairs"), { face = Vec(0, 0, 0) }, stand(0.6),
    proofMark("walk, jump down off the stairs"), leap(0, 2.2, Vec(0, 0, -8.0), 0.3, "walk"),
    proofMark("run, tap jump"), leap(0, 2.0, Vec(0, 0, -3.0), 0.5, "run"),
    proofMark("stand"), stand(1.2), proofMark("end"),
  }
end
-- Task 122i: START=stairsdown is not on the route: from the top of the stone stairs, turn and go
-- down them (the stair gait going down, for checks and videos; RUN=1 runs down).
local function stairsDownSteps()
  return { { station = "stairsdown" }, stand(0.6), walk(0, -10.2), stand(1.5) }
end
local function tourSteps()
  return {
    { station = "dunes" }, stand(1.5),
    walk(0, 12), walk(0, 4), walk(0, -4), walk(0, -10.6),     -- up and down the dunes
    { station = "stairs" }, walk(0, -15.8),                   -- up the stairs
    { station = "wall" }, walk(-0.5, -18.5), walk(-0.55, Z(-25.5)), -- along the ruin wall, a hand on it
    { station = "bell" }, walk(0.1, Z(-29.2)), { face = bellHook }, { act = "reach" }, stand(1.4),
    { face = Vec(1.9, TOP + 0.35, Z(-26.0)) }, { act = "fire", face = Vec(1.9, TOP + 0.35, Z(-26.0)) }, stand(2.2), -- turn, a stone at the nearest vase
    walk(0, Z(-41.4)),
    { station = "narrow" }, walk(0, Z(-45.2)), walk(0, Z(-55.6)),   -- the narrow wall: the beam
    walk(0, Z(-61.8)),
    { station = "cave" }, walk(0, Z(-64.6)), walk(0, Z(-70.6)),     -- into the cave, past the torches
    { station = "gap" }, walk(0, Z(-75.0)),                         -- sideways through the gap
    { station = "crawl" }, walk(0, Z(-81.9)), walk(0, Z(-83.6)),    -- on hands and knees, and up again
    { station = "run" }, run(0, Z(-89.7)), { act = "jump" }, run(0, Z(-93.6)), walk(0, Z(-96.2)), -- a run and a jump over the ditch
    { station = "lantern" }, walk(0.3, Z(-98.1)), { act = "pick" }, stand(4.2),
    { station = "light" }, walk(0, Z(-103.25)), { face = Vec(0, 0, Z(-104)) }, { act = "light" }, stand(5),
  }
end
-- The station the route reaches next from `pos` (the last one at or behind you along the route,
-- which runs toward -z), so Autoplay carries on from where you are instead of walking you back.
local function stationAt(pos)
  local best, bestZ = "dunes", math.huge
  for name, at in pairs(STATIONS) do
    if name ~= "stairsdown" and name ~= "stairsproof" and name ~= "jumpproof" and name ~= "runproof" and name ~= "balanceproof" and name ~= "runproof2" and at.z >= pos.z - 0.3 and at.z < bestZ then best, bestZ = name, at.z end
  end
  return best
end
local function startTour(station, teleport)
  tour = { i = 1, t = 0, started = khy.time(), steps = station == "stairsdown" and stairsDownSteps() or station == "stairsproof" and stairsProofSteps()
             or station == "jumpproof" and jumpProofSteps() or station == "runproof" and runProofSteps()
             or station == "balanceproof" and balanceProofSteps() or station == "runproof2" and runProofSteps(true) or tourSteps() }
  for i, st in ipairs(tour.steps) do
    if st.station == station then
      tour.i = i
      break
    end
  end
  if teleport then tour.teleport = STATIONS[station] end
  khy.log(string.format("walk: autoplay on from %s", station))
end
local function stopTour()
  if not tour then return end
  tour = nil
  player.steer(nil)
  khy.log("walk: autoplay off, you walk")
end
if opt("tour") == "1" then
  local start = opt("start")
  startTour(start and STATIONS[start] and start or "dunes", start and STATIONS[start] ~= nil)
end

-- The tour's camera: a shot per station that shows what the body does there (a side view for the
-- lean and the steps, behind for the hand on the ruin wall, beside the wall top, inside the rock
-- behind the body for the cave, the gap and the crawl). CAMERA=follow keeps the gameplay camera.
-- Offsets from the feet: x across, y up, z along the path (+ behind).
local SHOTS = { dunes = Vec(5.5, 1.4, 0.8), stairs = Vec(4.2, 1.2, 0.6), wall = Vec(1.0, 1.8, 3.0), bell = Vec(0.6, 0.9, -3.0),
                narrow = Vec(2.6, 0.9, -3.4), cave = Vec(0.6, 1.5, 2.6), gap = Vec(0.0, 1.9, 2.0), crawl = Vec(0.25, 0.62, 1.7),
                run = Vec(4.5, 1.2, 0.4), lantern = Vec(1.8, 0.9, -2.0), light = Vec(2.6, 1.6, 2.2),
                stairsdown = Vec(4.2, 1.2, -0.6), stairsproof = Vec(4.6, 1.3, 0.0), jumpproof = Vec(4.6, 1.3, 0.0),
                runproof = Vec(4.6, 1.3, 0.0), balanceproof = Vec(4.6, 1.3, 0.0), runproof2 = Vec(4.6, 1.3, 0.0) }
-- Only the tour started with TOUR=1 (videos and checks) has them, and only until the player turns
-- the camera (task 122g, Kees: "The camera in auto mode when it's walking, I cannot move the
-- camera"): the first mouse or stick turn hands it back for good. Autoplay switched on in the game
-- keeps the gameplay camera.
local cam = { shot = nil, pos = nil, free = opt("tour") ~= "1" or opt("camera") == "follow" }
-- Task 122b: the dunes beside the path are higher than the shot's offset,
-- so the tour began (and was still at frame 240) with the camera inside a
-- dune: a brown screen. A shot stays 0.7 m over the sand where it is, and
-- comes in front of anything between it and the body (a dune's crest, a wall).
local CAMERA_CLEAR = 0.7
local function clearShot(look, at)
  local h = terrain.exists() and terrain.height(at.x, at.z) or nil
  if h and at.y < h + CAMERA_CLEAR then at = Vec(at.x, h + CAMERA_CLEAR, at.z) end
  local to = at - look
  local len = to:length()
  if len > 0.3 then
    local hit = physics.raycast(look, to / len, len)
    if hit and hit.distance > 0.4 then at = look + to / len * (hit.distance - 0.3) end
  end
  return at
end
-- The tour's shots follow the body's height on a critically damped spring (Game Programming Gems 4, 1.10, as the
-- engine's third person camera does: CameraRig verticalSmoothing): up a flight the capsule climbs in bursts, 5-8 cm
-- in a frame, and the shot bobbed once a step (Kees 2026-11-30: "smooth out the camera following the character").
local CAM_HEIGHT_TIME, CAM_HEIGHT_TRAIL = 0.25, 0.6
local function smoothHeight(y, dt)
  if opt("camsmooth") == "0" then return y end -- CAMSMOOTH=0: the shots as before (the camera proof's old run)
  if not cam.y or dt <= 0 then
    cam.y, cam.ySpeed = y, 0
    return y
  end
  local omega = 2 / CAM_HEIGHT_TIME
  local x = omega * dt
  local decay = 1 / (1 + x + 0.48 * x * x + 0.235 * x * x * x)
  local change = cam.y - y
  local temp = (cam.ySpeed + omega * change) * dt
  cam.ySpeed = (cam.ySpeed - omega * temp) * decay
  local trail = math.max(-CAM_HEIGHT_TRAIL, math.min(CAM_HEIGHT_TRAIL, (change + temp) * decay))
  cam.y = y + trail
  return cam.y
end

local function directCamera(pos, dt)
  pos = Vec(pos.x, smoothHeight(pos.y, dt), pos.z)
  if not cam.free and player.looking and player.looking() < 0.25 then
    cam.free = true
    khy.log("walk: the camera is yours (the tour's shots stop)")
  end
  -- A proof's film keeps its last shot to the end (the PC film of the run-up: the camera let go in the last second and
  -- came in close behind the body).
  local proofShot = { stairsproof = true, jumpproof = true, runproof = true, balanceproof = true, runproof2 = true }
  if tour and tour.done and not cam.free and cam.pos and proofShot[cam.shot] then
    camera.hold(cam.pos, pos + Vec(0, 1.0, 0), { fov = 50, blend = 0 })
    return
  end
  if not tour or tour.done or cam.free then
    if cam.shot then
      camera.release(cam.free and 0.4 or 2)
      cam.shot, cam.pos = nil, nil
    end
    return
  end
  if cam.behind and tour.station ~= "dunes" then cam.behind = nil end
  local look, want, off
  if cam.throw and khy.time() < cam.throw.untilT then
    -- Task 122h: the throw from over the thrower's shoulder, the vases in the frame (the bell's
    -- shot looked at the body from in front: the stone and the vases were behind it).
    -- (Not cleared along the ray from the look point: that ray goes through the thrower, and the
    -- camera came in right behind the head. The spot is chosen over the open wall top.)
    look, want = cam.throw.look, cam.throw.pos
  elseif cam.behind then
    -- Task 122h: after Reset, behind the player at the camp, level, until the route moves on.
    local f = player.facing()
    f = Vec(f.x, 0, f.z)
    f = f:length() > 1e-3 and f:normalized() or Vec(0, 0, -1)
    look = pos + Vec(0, 1.2, 0) + f * 1.5
    want = clearShot(pos + Vec(0, 1.4, 0), pos - f * 3.4 + Vec(0, 1.8, 0))
  else
    cam.throw = nil
    off = SHOTS[tour.station or "dunes"]
    if not off then return end
    -- The run-up proof's everyday steps are left of the stone stairs: filmed from their left, not through the stone.
    local fromLeft = (tour.station == "runproof" or tour.station == "balanceproof" or tour.station == "runproof2") and pos.x < -2
    if fromLeft then off = Vec(-off.x, off.y, off.z) end
    -- CRAWL_SIDE=1: the crawl from its side, low, through its undrawn left wall (not moved in front of that wall: the
    -- body feels it, the camera doesn't need to).
    if crawlSide and tour.station == "crawl" then
      look = pos + Vec(0, 0.3, 0)
      cam.pos, cam.shot = pos + Vec(-2.4, 0.5, 0.3), tour.station
      camera.hold(cam.pos, look, { fov = 45, blend = 0 })
      return
    end
    -- In the crawl the body is low and so is the roof: look at it from under the roof.
    look = pos + Vec(0, tour.station == "crawl" and 0.4 or 1.0, 0)
    want = clearShot(look, pos + off)
    -- PROOFCAM=feet (stairs_proof.sh KHY_PROOF_CAM=feet; Kees 2026-11-30, a heel through a stair's edge): close on the
    -- feet from the side, low, so a sole on an edge shows.
    if opt("proofcam") == "feet" then
      look = pos + Vec(0, 0.2, 0)
      want = pos + Vec(fromLeft and -1.3 or 1.3, 0.45, 0.15)
      cam.pos = want
      camera.hold(cam.pos, look, { fov = 40, blend = 0 })
      return
    end
  end
  if not cam.pos or cam.shot ~= tour.station then
    cam.pos = cam.pos or want
    cam.shot = tour.station
  end
  -- The run-up proof's shot goes to the other side for the everyday steps: a cut there. Eased, it went across through
  -- the runner and stayed high and close over it for a second (the PC film at 22 s).
  local side = off and off.x < 0
  if cam.side ~= nil and cam.side ~= side then cam.pos = want end
  cam.side = side
  -- Jogging (RUN=1) the body outruns the eased camera and passes it: the body filled the frame (jog film, bell/narrow shots). The further the
  -- camera lags its spot the faster it comes, and it never stays nearer than 1.6 m to what it looks at.
  local lag = (want - cam.pos):length()
  cam.pos = cam.pos + (want - cam.pos) * math.min(1, dt * ((cam.throw and 4 or 2.5) + 0.9 * lag))
  local toCam = cam.pos - look
  if toCam:length() < 1.6 and not cam.throw then
    local dir = toCam:length() > 0.05 and toCam:normalized() or (want - look):normalized()
    cam.pos = look + dir * 1.6
  end
  -- The eased camera too: never under the sand on its way (task 122b).
  if not cam.throw then cam.pos = clearShot(look, cam.pos) end
  camera.hold(cam.pos, look, { fov = 50, blend = 0 })
  -- CAMTRACE=1: the shot's look point every frame (the camera proof measures its bob up a flight).
  if opt("camtrace") == "1" then khy.log(string.format("walk: cam %.3f %.4f %.4f %.4f", khy.time(), look.x, look.y, look.z)) end
end

-- ------------------------------------------------------------------ every frame
local printsLeft, lastPrint, printSide = 0, nil, 1
local note = ""
-- Autoplay: a key (T; rebindable, under "Scripts") and a row in the pause menu's Game tab.
input.define("walk.autoplay", "Autoplay on / off", "T")
settings.add { key = "walk.autoplay", kind = "toggle", default = false, label = "Autoplay",
               hint = "The character walks the route by itself from where you are; the camera stays yours. Off: you walk it (T switches it too)." }
local function setAutoplay(on)
  if on and not tour then startTour(stationAt(player.position()), false)
  elseif not on and tour then stopTour() end
  if settings.get("walk.autoplay") ~= on then settings.set("walk.autoplay", on) end
end
hook.Add("Init", "walk.start", function()
  local at = tour and tour.teleport or Vec(0, 0, 18)
  local ax, ay, az = (opt("at") or ""):match("^(-?[%d.]+),(-?[%d.]+),(-?[%d.]+)$")
  if ax then at = Vec(tonumber(ax), tonumber(ay), tonumber(az)) end
  if at.y < 0.5 then at = Vec(at.x, terrain.height(at.x, at.z) or 0, at.z) end
  player.teleport(at + Vec(0, 0.1, 0))
  count("walk.visits")
  -- Every start is manual play (the saved switch is only what the menu shows), unless TOUR=1.
  if settings.get("walk.autoplay") ~= (tour ~= nil) then settings.set("walk.autoplay", tour ~= nil) end
  applySettings()
end)
hook.Add("Settings", "walk.settings", function()
  applySettings()
  setAutoplay(settings.get("walk.autoplay") == true)
end)

-- Reset (task 122g: "when I click to throw a rock and I reset it, the throw rock is not reset"):
-- the route as it was at the start: you at the camp, the stones gone, the vases whole, the lantern
-- back on the ground, the brazier out, the bell still. Autoplay, when on, starts over.
local function resetRoute()
  clearRocks()
  makeVases()
  physics.setVelocity(bellBody, Vec(0, 0, 0))
  if lantern.held or lantern.approach then
    pcall(player.hold, nil)
    lantern.held, lantern.approach, lantern.spot, lantern.raising = false, nil, nil, nil
    if lantern.light then light.remove(lantern.light) end
    if lantern.fx then fx.stop(lantern.fx) end
    lantern.light, lantern.fx, lantern.flame = nil, nil, nil
    if lantern.inst then pcall(models.remove, lantern.inst) end
    lantern.inst = lanternModel and place(lanternModel, lantern.pos, 20, 1) or nil
  end
  if fireLight then
    light.remove(fireLight)
    if fireFx then fx.stop(fireFx) end
    if fireSound then audio.stop(fireSound) end
    fireLight, fireFx, fireSound = nil, nil, nil
  end
  player.look(nil)
  player.steer(nil)
  -- Facing the route with the camera behind (task 122h: the camera stayed where it had looked
  -- at the vases from and swung back to the camp through a dune).
  player.teleport(Vec(0, (terrain.height(0, 18) or 0) + 0.1, 18), Vec(0, 0, -1))
  cam.pos, cam.shot, cam.throw = nil, nil, nil
  if tour then
    startTour("dunes", false)
    cam.behind = true -- the tour's dunes shot waits until you walk off: you see the reset from behind
  end
  khy.log("walk: reset (stones, vases, lantern, brazier)")
end

-- ------------------------------------------------------------------ what you can use (task 208)
-- The shared interaction system: walk up to the bell, the lantern or the brazier and it is outlined in
-- white, with "E Ring the bell" low in the middle of the screen; E (Y on a controller) does it.
local ringNow, takeNow, lightNow = false, false, false
local things = {}
if interact.add then
  things.bell = interact.add { pos = physics.position(bellBody), size = Vec(0.42, 0.5, 0.42), name = "bell", reach = 1.4, above = 2.6,
                               actions = { { id = "ring", label = "Ring the bell" } }, on = function() ringNow = true end }
  things.lantern = interact.add { inst = lantern.inst, pos = lantern.inst == nil and lanternGround() or nil, size = Vec(0.3, 0.4, 0.3),
                                  name = "lantern", reach = 1.6, actions = { { id = "pickup", label = "Pick up" } },
                                  on = function() takeNow = true end }
  things.brazier = interact.add { pos = bowlTop - Vec(0, 0.2, 0), size = Vec(0.9, 0.6, 0.9), name = "brazier", reach = 2.0, enabled = false,
                                  actions = { { id = "light", label = "Light the brazier" } }, on = function() lightNow = true end }
  -- The vases on the wall top: two things to do with each, so the prompt is a short list
  -- (the wheel or the d-pad up / down picks, E does it).
  things.vases = {}
  for i, _ in ipairs(vases) do
    local at = ({ Vec(1.6, TOP + 0.35, Z(-24.5)), Vec(2.2, TOP + 0.35, Z(-25.2)), Vec(1.9, TOP + 0.35, Z(-26.0)) })[i]
    things.vases[i] = interact.add { pos = at, size = Vec(0.4, 0.7, 0.4), name = "vase", reach = 1.3,
      actions = { { id = "break", label = "Break the vase" }, { id = "throw", label = "Throw a stone at it" } },
      on = function(_, action)
        local pos = player.position()
        if action == "break" then
          player.reach(at + Vec(0, 0.25, 0), { hold = 0.2 }) -- the hand goes to it, then it breaks
          timer.Simple(0.3, function() breakable.blast(at + Vec(0, 0.2, 0), 0.45, 260, 1.5) end)
        else
          startThrow(pos, (at - (pos + Vec(0, 1.5, 0))):normalized())
          if throwing then throwing.aimAt = at end -- a lob that lands on this vase (the tour's aim), not a flat throw over it
        end
      end }
  end
end

local nextLog = 0
local started = nil -- the first frame (RESETAT, AUTOPLAYAT count from it)
local pressedOnce = {} -- RESETAT / AUTOPLAYAT, once each
-- Losing balance falls (Kees 2026-12-01: "make the character lose balance... he just ragdolls", then he gets up and tries
-- again from a couple of steps back). player.balance() is the body as drawn: the feet crossed, or the centre of mass outside
-- the feet standing still, for FALL_AFTER s. The powered ragdoll takes the body (ragdoll.limp: loose at once, up by itself
-- after), as Chaos Buddies' knockout does; the tour waits, then does its step again. KHY_OPTION_FALL=0 turns it off.
-- (KHY_OPTION_FALLAFTER: the proofs set 0, any frame off balance falls, so every loss is filmed: Kees, any balance loss in a
-- test shows the fall)
local FALL_AFTER = tonumber(opt("fallafter") or "") or 0.25
local fall = { body = nil, down = nil, guard = 0 }
local function ragdollInfo(body)
  local ok, info = pcall(ragdoll.info, body)
  return ok and info or nil
end
local function updateFall(now)
  if fall.down then
    local info = ragdollInfo(fall.down.body)
    if info and info.physical and now - fall.down.at < 8 then
      player.teleport(info.feet) -- the feet (and the camera) stay with the body: it gets up where it lies
      return true
    elseif now - fall.down.at > 0.2 then
      player.down(false)
      khy.log(string.format("walk: up again after %.1f s", now - fall.down.at))
      fall.down, fall.guard = nil, now + 3
      if tour and tour.steps[tour.i] then tour.i, tour.t = math.max(1, tour.i - 1), 0 end -- back a step, and again
    end
    return fall.down ~= nil
  end
  if opt("fall") == "0" or not ragdoll or not player.balance or now < fall.guard then return false end
  local b = player.balance()
  if not b or b.bad <= 0 or b.bad < FALL_AFTER then return false end
  local body = player.body()
  if not body then return false end
  if fall.body ~= body or not ragdollInfo(body) then
    local ok, why = ragdoll.add(body, { mass = 75 })
    if not ok then
      khy.log("walk: no ragdoll to fall with (" .. tostring(why) .. ")")
      fall.guard = now + 1e9
      return false
    end
    fall.body = body
  end
  player.steer(nil)
  player.down(true)
  ragdoll.limp(body)
  fall.down = { at = now, body = body }
  khy.log(string.format("walk: lost balance and fell (%s, %.0f cm) at %.2f s", b.crossed and "feet crossed" or "centre of mass off the feet",
    100 * (b.crossed and -b.sep or b.off), tour and now - tour.started or now))
  return true
end

hook.Add("Think", "walk.frame", function(dt)
  local now = khy.time()
  local pos, facing = player.position(), player.facing()
  local bell = physics.position(bellBody)
  if bellInst then models.move(bellInst, bell - Vec(0, 0.17, 0), 0, 1) end

  -- The tour presses the buttons by itself.
  local act, actStep = nil, nil
  local fallen = updateFall(now)
  if fallen then
    -- (down: the tour waits)
  elseif tour and tour.steps[tour.i] then
    local s = tour.steps[tour.i]
    tour.t = tour.t + dt
    if s.station then
      tour.station = s.station
      tour.i, tour.t = tour.i + 1, 0
      khy.log(string.format("walk: station %s at %.1f s", s.station, now - tour.started))
    elseif s.mark then
      khy.log(string.format("walk: proof %s at %.2f s", s.mark, now - tour.started))
      tour.i, tour.t = tour.i + 1, 0
    elseif s.leap then
      if not s.pressed and tour.t >= s.at then
        s.pressed = true
        player.jump({ hold = s.leap })
        khy.log(string.format("walk: jump pressed (held %.2f s) at %.2f s", s.leap, now - tour.started))
      end
      local to = s.to and Vec(s.to.x - pos.x, 0, s.to.z - pos.z)
      if to and to:length() > 0.35 then player.steer(to:normalized(), { slow = s.slow, fast = s.fast, upTo = to:length() }) else player.steer(nil) end
      if tour.t >= s.wait then s.pressed = nil; tour.i, tour.t = tour.i + 1, 0 end
    elseif s.walk then
      local to = Vec(s.walk.x - pos.x, 0, s.walk.z - pos.z)
      if to:length() < 0.35 or tour.t > 25 then
        tour.i, tour.t = tour.i + 1, 0
      else
        -- Only the way to the next point must be free: the tour turns towards the ruin's wall to walk along it, a hand on
        -- it, and a test run's guard, which looks 8 m ahead without upTo, called that walking into it.
        player.steer(to:normalized(), { slow = s.slow, fast = s.fast, upTo = to:length() })
      end
    elseif s.wait then
      player.steer(nil)
      if tour.t >= s.wait then tour.i, tour.t = tour.i + 1, 0 end
    elseif s.face and not s.act then -- (a step with both is an act aimed there: the stone at the vases)
      player.steer(Vec(s.face.x - pos.x, 0, s.face.z - pos.z):normalized() * 0.12, { upTo = 0 }) -- (a turn on the spot)
      if tour.t >= 0.5 then
        player.steer(nil)
        tour.i, tour.t = tour.i + 1, 0
      end
    else
      player.steer(nil)
      act, actStep = s.act, s
      tour.i, tour.t = tour.i + 1, 0
      khy.log(string.format("walk: tour %s at %.1f s", act, now - tour.started))
    end
  elseif tour and not tour.done then
    player.steer(nil)
    tour.done = true
    khy.log(string.format("walk: tour done in %.1f s, bells %d, lantern %s", now - tour.started, rang, tostring(lantern.held)))
  end

  directCamera(pos, dt)

  -- What is in reach: the bell above, the lantern at your feet. With the shared interaction system
  -- (task 208) its press says which; without it (an older engine) the old reach tests.
  local nearBell = (Vec(bell.x - pos.x, 0, bell.z - pos.z)):length() < 1.4 and math.abs(bell.y - pos.y - 1.9) < 0.8
  local nearLantern = not lantern.held and (Vec(lantern.pos.x - pos.x, 0, lantern.pos.z - pos.z)):length() < 1.8
  local pressed = not things.bell and controls.pressed("interact")
  if things.bell then
    interact.set(things.bell, { pos = bell })
    interact.set(things.lantern, { enabled = not lantern.held and not lantern.approach })
    interact.set(things.brazier, { enabled = lantern.held and not fireLight and not lantern.raising })
    for i, t in ipairs(things.vases) do interact.set(t, { enabled = not breakable.broken(vases[i]) }) end
  end
  if ringNow or takeNow then pressed = true end
  if ringNow then nearBell, nearLantern = true, false end
  if takeNow then nearBell, nearLantern = false, true end
  ringNow, takeNow = false, false
  if pressed or act == "reach" or act == "pick" then
    if nearBell and act ~= "pick" then
      if player.reach(bell, { hold = 0.25 }) then
        timer.Simple(0.32, function() ringBell(player.position() + Vec(0, 1.5, 0)) end)
      else
        ringBell(pos + Vec(0, 1.5, 0))
      end
    elseif nearLantern then
      lantern.approach = 0 -- step up to it first (below), so the hand can get there
    end
  end
  -- Picking up: a step or two until it lies just ahead of the right foot, turn to it, then bend.
  if lantern.approach and not lantern.held then
    if not lantern.spot then
      -- Where to stand, fixed once from where you are: it lies just ahead of the right foot.
      local to = Vec(lantern.pos.x - pos.x, 0, lantern.pos.z - pos.z)
      local dir = to:length() > 0.05 and to:normalized() or facing
      local right = Vec(-dir.z, 0, dir.x)
      lantern.spot, lantern.dir = lantern.pos - dir * 0.36 - right * 0.18, dir
    end
    lantern.approach = lantern.approach + dt
    local away = Vec(lantern.spot.x - pos.x, 0, lantern.spot.z - pos.z)
    local there = away:length() < 0.2 or away:dot(lantern.dir) < 0 -- or just past it
    if not there and lantern.approach < 3 then
      player.steer(away:normalized() * math.max(0.2, math.min(1, away:length() * 2)), { slow = true })
    elseif lantern.approach < 3.6 and Vec(facing.x, 0, facing.z):dot(lantern.dir) < 0.97 then
      player.steer(lantern.dir * 0.12, { upTo = 0 }) -- turn on the spot
    else
      player.steer(nil)
      lantern.approach, lantern.spot = nil, nil
      takeLantern()
    end
  end
  if act == "jump" then player.jump() end
  local lightPressed = lightNow or (not things.brazier and controls.pressed("interact") and lantern.held and not fireLight and (bowlTop - pos):length() < 2.2)
  lightNow = false
  if act == "light" or lightPressed then raiseLantern() end
  if controls.pressed("fire") or act == "fire" then
    -- Where you look (the camera), the body turning to it; the tour aims at the vases.
    local dir = facing
    if not tour and camera.forward then
      local f = camera.forward()
      if Vec(f.x, 0, f.z):length() > 0.2 then dir = Vec(f.x, 0, f.z):normalized() end
    end
    if actStep and actStep.face then dir = (actStep.face - (pos + Vec(0, 1.5, 0))):normalized() end
    startThrow(pos, dir)
    if throwing and actStep and actStep.face then
      throwing.aimAt = actStep.face
      -- The tour's camera over the thrower's shoulder (the side away from the throwing hand),
      -- looking down the throw at the vases, for the throw and the hit (task 122h).
      local to = Vec(actStep.face.x - pos.x, 0, actStep.face.z - pos.z)
      local d = to:length() > 1e-3 and to:normalized() or Vec(0, 0, -1)
      -- Over the other shoulder (the throwing side has the bell's post next to it).
      local side = Vec(-d.z, 0, d.x) * (throwing.hand == "right" and -1 or 1)
      cam.throw = { pos = pos - d * 2.4 + side * 1.5 + Vec(0, 2.2, 0), look = pos + to * 0.7 + Vec(0, 0.5, 0), untilT = now + 3.4 }
    end
  end
  updateThrow(dt, pos)
  started = started or now
  local since = now - started
  local resetAt, autoAt = tonumber(opt("resetat") or ""), tonumber(opt("autoplayat") or "")
  if controls.pressed("reset") or (resetAt and not pressedOnce.reset and since >= resetAt) then
    pressedOnce.reset = true
    resetRoute()
  end
  if controls.pressed("walk.autoplay") or (autoAt and not pressedOnce.auto and since >= autoAt) then
    pressedOnce.auto = true
    setAutoplay(not tour)
  end

  -- The lantern's flame flickers (player.onHeld below keeps it in the lantern).
  if lantern.light then light.set(lantern.light, { intensity = 3 * (0.9 + 0.1 * math.sin(now * 13.0) * math.sin(now * 7.3)) }) end
  for _, t in ipairs(torches) do
    light.set(t.light, { intensity = (t.base or 3) * (0.86 + 0.14 * math.sin(now * 8.3 + t.flame.z) * math.sin(now * 5.1 + t.flame.x)) })
  end
  -- Holding the lantern up to the brazier lights it (the main light).
  if lantern.raising and not fireLight then
    local flame = lantern.flame
    if (flame and (flame - bowlTop):length() < 0.75) or now - lantern.raising > 2.5 then lightBrazier() end
  end
  if lantern.raising and fireLight and now - lantern.raising > 3.2 then
    lantern.raising = nil
    player.hold(lanternModel, { grip = 0.92, radius = 0.012, low = true }) -- back down at the side
    player.look(nil)
  end
  if fireLight then
    local k = math.min(1, (now - fireLit) / 1.5) -- it catches and grows
    light.set(fireLight, { intensity = 16 * k * (0.85 + 0.15 * math.sin(now * 9.1) * math.sin(now * 5.7)) })
  end

  -- Footprints and a puff of dust where the feet go in the sand (not on the stone).
  local onSand = terrain.exists() and math.abs(pos.y - (terrain.height(pos.x, pos.z) or -100)) < 0.15
  if onSand and settings.get("walk.prints") then
    if not lastPrint then lastPrint = pos end
    local moved = Vec(pos.x - lastPrint.x, 0, pos.z - lastPrint.z)
    if moved:length() > 0.62 then
      lastPrint = pos
      printSide = -printSide
      local side = Vec(-facing.z, 0, facing.x) * (0.11 * printSide)
      local at = pos + side + Vec(0, 0.02, 0)
      local n = terrain.normal(at.x, at.z) or Vec(0, 1, 0)
      local yaw = math.atan(facing.x, -facing.z)
      decal.place("footprint", at, { normal = n, size = 0.3, angle = yaw, opacity = 0.55, life = 40, fade = 6 })
      fx.play("dust", at, { scale = 0.25 })
      printsLeft = printsLeft + 1
    end
  else
    lastPrint = nil
  end

  -- You part the dust lying in the hollows.
  mist.push(pos + Vec(0, 0.3, 0), 0.6, facing * 1.0)

  -- What the body does now, on the controls bar and (with the tour) in the log every second.
  local g = player.gesture()
  if g then
    local doing = {}
    if g.posture == 2 then table.insert(doing, "crawling") elseif g.posture == 1 then table.insert(doing, "crouching") end
    if g.picking then table.insert(doing, "picking up") end
    if g.reach > 0.05 then table.insert(doing, "reaching") end
    if g.squeeze > 0.1 then table.insert(doing, string.format("squeezing %.0f%%", g.squeeze * 100)) end
    if g.balance > 0.1 then table.insert(doing, "balancing") end
    if math.abs(g.lean) > 1 then table.insert(doing, string.format("leaning %+.0f°", g.lean)) end
    if g.touchLeft > 0.1 or g.touchRight > 0.1 then table.insert(doing, "hand on the wall") end
    note = #doing > 0 and table.concat(doing, "  ·  ") or "walking"
    if tour and now >= nextLog then
      nextLog = now + 1
      khy.log(string.format("walk: z %.1f y %.2f squeeze %.2f balance %.2f slope %.1f lean %.1f touch %.2f/%.2f reach %.2f crouch %.2f posture %d crawl %.2f ceiling %.2f clearance %.3f gaze %.2f off %.1f",
        pos.z, pos.y, g.squeeze, g.balance, g.slope, g.lean, g.touchLeft, g.touchRight, g.reach, g.crouch, g.posture or 0, g.crawl or 0,
        math.min(g.ceiling or 99, 99), g.clearance or 1, g.gaze or 0, g.gazeOff or 180))
    end
  end
  local list = {}
  -- What you can use shows by itself where it is (the shared prompt, task 208); the bar keeps the rest.
  if not things.bell then
    if nearBell then table.insert(list, { "interact", "ring the bell" }) end
    if nearLantern then table.insert(list, { "interact", "pick up the lantern" }) end
    if lantern.held and not fireLight and (bowlTop - pos):length() < 2.2 then table.insert(list, { "interact", "light the brazier" }) end
  end
  table.insert(list, { "fire", "throw a stone" })
  table.insert(list, { "walk.autoplay", tour and "autoplay off (walk yourself)" or "autoplay" })
  table.insert(list, { "reset", "start again" })
  controls.prompts(list)
  controls.note(note)
end)

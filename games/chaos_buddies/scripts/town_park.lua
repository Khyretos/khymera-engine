-- town_park.lua: the park in the middle of the Ring map (Kees 9 Dec 20:09: "in the middle, you have a park ... from
-- Synty assets"; 20:47: "and I don't see the park, so you miss that"). _mapgen.lua ringmap lays the green, the plaza
-- where the centre crates drop and four paths in from the loop street; this script dresses the four pockets of green
-- between the paths, the same pocket turned a quarter each time (every base walks the same park):
--   a large tree (its trunk blocks), a playground piece or the fountain, two benches facing the plaza with a bin,
--   a hedge along the loop street, bushes and a ring of flowers. POLYGON_Town's, sized from assets/kits/POLYGON_Town.
-- What blocks has a box (trunks a post). Blasts and swings break what they reach (Kees: "everything needs to be
-- destroyable, depending on their material"): benches, bins, flowers, bushes and hedges go at once, the playground and
-- the fountain to a strong blast, a tree only to a blast right at it; each in a puff of its material.
-- A model whose pack is not installed is left out with a line in the log. Tunables: Inspector > Game settings > Park.
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet

local LEVEL = khy.option("level") or (shared.cb and shared.cb.setup and shared.cb.setup.map) or "arena"
if LEVEL ~= "ring" then return end

local K = tune.table("park", {
  ON = 1,
  TREE = 1,          -- the tree in each pocket (0: none)
  TREE_SCALE = 0.6,  -- the meadow tree (the field's own; about 9 m tall at 1)
  SAND_PIT = 5.4,    -- m: the sand square under each playground piece (0: none)
  FLOWERS = 8,       -- flower patches round each pocket's playground piece
  BREAK_BLAST = 0.6, -- a blast's share of its reach that still breaks the playground and the fountain
  BREAK_TREE = 0.3,  -- ... that fells a tree
}, "Park")
if K.ON == 0 then return end

-- (the names are written out whole, "POLYGON_Town/SM_...", so tools/project/gather_assets.py copies them from this pack
-- into the game's assets/: a bare SM_Env_Tree_Large_01 is in several packs. BUILD 9 Dec 23:12: the park showed as grass)
local loaded, missing = {}, 0
local function load(name)
  if loaded[name] == nil then
    loaded[name] = models.load(name) or false
    if not loaded[name] then
      missing = missing + 1
      print("town_park: " .. name .. " is not installed, left out (python3 tools/project/gather_assets.py games/chaos_buddies)")
    end
  end
  return loaded[name] or nil
end

local RING = shared.cb.RING or { park = 16, square = 12, gateOff = 7, path = 3 }
local turn = shared.cb.ringTurn or function(x, z, k) for _ = 1, k % 4 do x, z = -z, x end return x, z end
local knockTree = shared.cb.makeKnocker and shared.cb.makeKnocker("park") or function() end
local props = {} -- {inst, body, at, kind, hard (0 soft .. 2 tree), material}
local placed = 0

-- a prop at (x, z) in the frame of the base at +x, turned k; face: the way it looks in that frame (yaw degrees);
-- box: {hx, hy, hz} its blocking half-size (nil: none); post: a trunk's radius
-- The size each one has in the pack (assets/kits/POLYGON_Town.kit.json bounds, longest side in m). BUILD 9 Dec 23:51 bisected
-- the grey slabs over the park to the flower patches alone: some pack models import giantly (_fit.lua, Kees 2026-11-26:
-- "some of these assets are imported giantly", the same slabs over the bases then). Each one is fitted to its kit size.
local KIT = {
  SM_Env_Bush_01 = 1.62, SM_Env_Bush_02 = 1.56, SM_Env_Bush_03 = 1.49,
  SM_Env_FlowerPatch_01 = 0.58, SM_Env_FlowerPatch_02 = 0.53, SM_Env_FlowerPatch_03 = 0.44,
  SM_Env_Hedge_01 = 6.21, SM_Env_Hedge_02 = 2.23, SM_Prop_Fountain_01 = 1.60, SM_Prop_Fountain_Base_01 = 2.42,
  SM_Prop_ParkBench_01 = 2.08, SM_Prop_Playground_Fort_01 = 3.03, SM_Prop_Playground_Roundabout_01 = 3.19,
  SM_Prop_Playground_Slide_01 = 2.27, SM_Prop_Playground_Swing_01 = 3.14, SM_Prop_RubbishBin_01 = 0.90,
  SM_Env_Tree_Meadow_01 = 14, -- (a tree: only caught if it comes in many times too big)
}
local told = {}
local function put(name, x, z, k, face, scale, hard, box, post, material)
  local m = load(name)
  if not m then return end
  local wx, wz = turn(x, z, k)
  local yaw = (face or 0) - 90 * k -- (a quarter turn of the map is -90 of the engine's yaw: +x goes to -z for +90)
  -- one even scale (BUILD 10 Dec 00:00: every POLYGON_Town model here came in 100x, bench 208 m; _fit.lua's per-axis
  -- fit squashed them): the kit's longest side over the loaded longest side, when it is more than 25% over
  local most = KIT[name:match("[^/]+$")]
  local fit, lo = 1, nil
  if most and models.bounds then
    local l, h = models.bounds(m)
    if l then
      local size = h - l
      local long = math.max(size.x, size.y, size.z)
      if long > most * 1.25 then
        fit, lo = most / long, l
        if not told[name] then
          told[name] = true
          print(string.format("town_park: %s loads %.1f m long, the pack says %.2f m: drawn at %.4f", name, long, most, fit))
        end
      end
    end
  end
  local drawn = fit * (scale or 1)
  local lift = lo and -lo.y * drawn or 0 -- stood on the ground by its lowest point
  local at = Vec(wx, 0.06, wz)
  local p = { inst = models.spawn(m, { pos = at + Vec(0, lift, 0), yaw = yaw, scale = drawn, group = "Town/Park" }), at = at, kind = name,
              hard = hard or 0, material = material or "Wood" }
  if box then
    p.body = physics.box { pos = at + Vec(0, box[2], 0), size = Vec(box[1] * 2, box[2] * 2, box[3] * 2) * (scale or 1), yaw = yaw,
                           static = true, visible = false }
  elseif post then
    p.body = physics.capsule { pos = at + Vec(0, 2, 0), radius = post, height = 4, static = true, visible = false }
  end
  -- low things (benches, swings, hedges, flowers) never stand between the camera and you long enough to need fading:
  -- drawn solid, so the park reads at once (the tree keeps the fade)
  if (hard or 0) < 2 and p.inst and models.seeThrough then models.seeThrough(p.inst, false) end
  props[#props + 1] = p
  -- the park's tree: a vehicle fells it (Kees 16 Dec 00:33, _knock.lua)
  if (hard or 0) >= 2 and p.inst then
    knockTree({ inst = p.inst, body = p.body, spawn = at + Vec(0, lift, 0), foot = at, yaw = yaw, scale = drawn, kind = "tree", radius = post or 0.4,
      onDown = function() p.body = nil end })
  end
  placed = placed + 1
end

local FEATURES = { -- one per pocket, round the park
  { { "POLYGON_Town/SM_Prop_Playground_Swing_01", 0, 0, 90, { 1.57, 1.38, 1.5 } } },
  { { "POLYGON_Town/SM_Prop_Fountain_Base_01", 0, 0, 0, { 1.21, 0.1, 1.21 } }, { "POLYGON_Town/SM_Prop_Fountain_01", 0, 0, 0, { 0.8, 0.76, 0.8 } } },
  { { "POLYGON_Town/SM_Prop_Playground_Fort_01", -0.6, -1.1, 90, { 1.02, 0.99, 1.51 } }, { "POLYGON_Town/SM_Prop_Playground_Slide_01", -0.6, 1.4, 90, { 0.47, 0.6, 1.14 } } },
  { { "POLYGON_Town/SM_Prop_Playground_Roundabout_01", 0, 0, 0, { 1.59, 0.5, 1.59 } } },
}
local FLOWERS = { "POLYGON_Town/SM_Env_FlowerPatch_01", "POLYGON_Town/SM_Env_FlowerPatch_02", "POLYGON_Town/SM_Env_FlowerPatch_03" }
local BUSHES = { "POLYGON_Town/SM_Env_Bush_01", "POLYGON_Town/SM_Env_Bush_02", "POLYGON_Town/SM_Env_Bush_03" }

local edge = RING.park - 0.6 -- the hedge's line, inside the loop street's kerb
for k = 0, 3 do
  -- the pocket: x from the plaza's walk to the loop street, z from past the path to the street's end
  -- (BUILD 9 Dec 23:33, Ring park filmed low: grey see-through shards over the whole view [theory: POLYGON_Town's
  -- Tree_Large_01 leaf cards drawn without their leaf picture, 12 m wide round the camera, faded as items in the way];
  -- the meadow tree the field already shows well instead)
  if K.TREE ~= 0 then
    put("POLYGON_NatureBiomes_MeadowForest/SM_Env_Tree_Meadow_01", 12.4, 10.6, k, 30 + 70 * k, K.TREE_SCALE, 2, nil, 0.5 * K.TREE_SCALE)
  end
  local fx0, fz0 = 12.2, 1.6
  -- a sand pit under the playground pieces (Kees 10 Dec: steps on sand sound like sand): flat, its own step sound
  if k ~= 1 and K.SAND_PIT ~= 0 and physics and physics.box then
    local wx, wz = turn(fx0, fz0, k)
    local M = audio and audio.materials() or {}
    physics.box { pos = Vec(wx, 0.035, wz), size = Vec(K.SAND_PIT, 0.05, K.SAND_PIT), color = Vec(0.86, 0.76, 0.52), static = true,
                  material = M.Sand or M.Dirt or 0 }
    if shared.cb.noGrassRect then
      local h = K.SAND_PIT / 2 + 0.3
      shared.cb.noGrassRect(wx - h, wz - h, wx + h, wz + h)
    end
  end
  for _, f in ipairs(FEATURES[k + 1]) do
    put(f[1], fx0 + f[2], fz0 + f[3], k, f[4], 1, 1, f[5], nil, f[1]:find("Fountain") and "Stone" or "Metal")
  end
  for i = 1, math.floor(K.FLOWERS) do
    local a = (i / K.FLOWERS) * 2 * math.pi
    put(FLOWERS[(i % #FLOWERS) + 1], fx0 + math.cos(a) * 2.7, fz0 + math.sin(a) * 2.7, k, i * 47, 1, 0, nil, nil, "Grass")
  end
  -- benches facing the plaza (-x), a bin between them
  local sx = RING.square / 2 + 3.2
  put("POLYGON_Town/SM_Prop_ParkBench_01", sx, -2.6, k, -90, 1, 0, { 1.0, 0.45, 0.32 })
  put("POLYGON_Town/SM_Prop_ParkBench_01", sx, 4.4, k, -90, 1, 0, { 1.0, 0.45, 0.32 })
  put("POLYGON_Town/SM_Prop_RubbishBin_01", sx, 0.9, k, -90, 1, 0, { 0.29, 0.45, 0.29 }, nil, "Metal")
  -- the hedge along the loop street with a gap at the tree, a short one past it, bushes on the plaza side
  put("POLYGON_Town/SM_Env_Hedge_01", edge, -1.4, k, 90, 1, 0, { 3.1, 1.1, 0.6 }, nil, "Grass")
  put("POLYGON_Town/SM_Env_Hedge_02", edge, 14.2, k, 90, 1, 0, { 1.1, 1.1, 0.6 }, nil, "Grass")
  for i, z in ipairs({ 9.0, 12.0, 14.8 }) do put(BUSHES[i], RING.square / 2 + 3.4, z, k, i * 60, 1, 0, nil, nil, "Grass") end
end
print(string.format("town_park: %d props placed in the park (trees, playground, fountain, benches, hedges, bushes, flowers), %d models missing", placed, missing))

-- Breaking: what a blast or a swing reaches goes in a puff of its material (hard 0: anything; 1: a strong blast near;
-- 2: a blast right at it)
local function breakProp(p)
  if p.gone then return end
  p.gone = true
  if p.inst then models.remove(p.inst) end
  if p.body then physics.remove(p.body) end
  if fx then fx.play(p.hard >= 2 and "demolition" or "dust", p.at + Vec(0, 0.6, 0), { normal = Vec(0, 1, 0), scale = p.hard >= 1 and 1.2 or 0.7 }) end
  if shared.cb.sfx then shared.cb.sfx(p.material == "Metal" and "metal_hit" or "wood_break", p.at, p.hard >= 1 and 1 or 0.6, p.material) end
end
local function reachOut(at, reach, strength)
  for _, p in ipairs(props) do
    if not p.gone then
      local d = Vec(p.at.x - at.x, 0, p.at.z - at.z):length()
      local need = p.hard == 0 and 1 or (p.hard == 1 and K.BREAK_BLAST or K.BREAK_TREE)
      if strength >= p.hard and d <= reach * need + (p.hard >= 2 and 0.6 or 0.4) then breakProp(p) end
    end
  end
end
hook.Add("CbBlast", "cb.park.break", function(at, reach) if at then reachOut(at, reach or 2, 2) end end)
hook.Add("CbMelee", "cb.park.break", function(from, dir, reach)
  if from and dir then reachOut(from + dir * ((reach or 2) * 0.6), (reach or 2) * 0.5, 0) end
end)
hook.Add("CbWallBurst", "cb.park.break", function(at) if at then reachOut(at, 1.2, 0) end end)

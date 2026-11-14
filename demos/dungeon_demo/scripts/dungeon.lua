-- dungeon.lua: the dungeon by torchlight (demos/dungeon_demo/README.md, task 133c).
--
-- A cellar corridor and a cave hall built from Synty's POLYGON_Dungeon pieces on a grid, in
-- near-total darkness (moods/dungeon.yaml). One torch burns on the wall at the start: take it
-- (interact), carry it through, light the wall torches and the brazier on the way. The torch's
-- light casts ray-traced shadows on a GPU with ray queries (light.point{rays = true}), shadow-map
-- shadows otherwise; the light it throws on the walls bounces (instant light probes); a little
-- haze glows round the flames and a ground mist lies in the hall.
--
-- Every piece is measured as it loads (models.bounds), so the grid fits the pack's own sizes.
-- Without the pack, plain blocks stand in and one line in the log says what is missing.
--
-- Options for tests and videos (developer builds, KKE_OPTION_<NAME>):
--   TOUR=1           walks the tour by itself: takes the torch, lights the lamps, crosses the hall
--   SHADOWS=rays|maps|off   the torch's shadows to start with (the scene buttons change them)
--   WALL_TURN=180    turns every wall piece round (if the pack's walls face the other way)
--   SCONCE_TURN=180  the same for the wall torches

local opt = kke.option or function() return nil end
mood.set("dungeon") -- moods/dungeon.yaml: no sky, no sun, a breath of fill
-- Saved while it runs, the script loads again: let go of what the last copy left on the C++ side
-- (the tour's walk, the torch in the hand; the bar is set again every frame).
if player then pcall(player.steer, nil) pcall(player.hold, nil) end
local M = audio and audio.materials() or {}
local PACK = "POLYGON_Dungeon"

-- The map, north (-z) at the top. # rock, . floor, S start, T the torch on the wall,
-- L a wall torch to light, F the brazier, P a pillar, R rocks (stalagmites, a stalactite over them),
-- G a glowing gem, O a second, smaller gem, K a skeleton against the wall, B bones, C a chest,
-- X crates that break, W a puddle.
local MAP = {
  "###########",
  "#RR.L.L.RR#",
  "#O.P.G.P.R#",
  "#....F...K#",
  "#R.P...P.B#",
  "##RX...WR##",
  "#####L#####",
  "#####.#####",
  "#####L#####",
  "###XC.#####",
  "#####L#####",
  "#####S#####",
  "#####T#####",
  "###########",
}
local ROWS, COLS = #MAP, #MAP[1]
local function at(c, r)
  if r < 1 or r > ROWS or c < 1 or c > COLS then return "#" end
  return MAP[r]:sub(c, c)
end
local function open(c, r) return at(c, r) ~= "#" end

-- ------------------------------------------------------------------ pieces
local missing = {}
local function load(name)
  local id = models.load(PACK .. "/" .. name)
  if not id then missing[#missing + 1] = name end
  return id
end
local function loadAny(names)
  for _, n in ipairs(names) do
    local id = models.load(PACK .. "/" .. n)
    if id then return id end
  end
  missing[#missing + 1] = names[1]
  return nil
end
local function size(id)
  local lo, hi = models.bounds(id)
  return hi - lo, lo, hi
end

local P = {
  tile = load("SM_Env_Tiles_01"),
  wall = loadAny({ "SM_Env_Wall_01_DoubleSided", "SM_Env_Wall_01" }),
  ceiling = load("SM_Env_Ceiling_Stone_Flat_01"),
  pillar = load("SM_Env_Pillar_Square_01"),
  sconce = load("SM_Prop_Torch_Ornate_01"),
  torch = load("SM_Prop_TorchStick_01"),
  brazier = load("SM_Prop_Brazier_01"),
  gem = load("SM_Env_Gem_Large_01"),
  skeleton = load("SM_Prop_Skeleton_Slave_Wall_Sitting_01"),
  bones = load("SM_Env_BonePile_01"),
  chest = load("SM_Prop_Chest_01"),
  stalagmites = {},
  stalactite = load("SM_Env_Stalactite_01"),
  chain = load("SM_Prop_Chain_01"),
}
for i = 1, 4 do P.stalagmites[#P.stalagmites + 1] = load("SM_Env_Stalagmite_0" .. i) end
local plain = P.tile == nil or P.wall == nil
local ownTorch = P.torch or models.load("torch") -- models/torch.obj: a plain one

-- The grid: one floor tile per cell, the walls' height for the ceiling.
local C, H = 4.0, 4.0
if P.tile then
  local s = size(P.tile)
  C = math.max(2.0, math.min(6.0, math.max(s.x, s.z)))
end
if P.wall then H = math.max(2.5, math.min(6.0, size(P.wall).y)) end
local WALL_TURN = tonumber(opt("wall_turn") or "") or 0
local SCONCE_TURN = tonumber(opt("sconce_turn") or "") or 0

local function centre(c, r) return Vec((c - (COLS + 1) / 2) * C, 0, (r - (ROWS + 1) / 2) * C) end

-- Places a model so its box's middle is at x, z and its bottom at y (whatever the piece's own
-- pivot), turned by yaw degrees and scaled per axis.
local function put(id, x, y, z, yaw, scale)
  if not id then return nil end
  scale = scale or Vec(1, 1, 1)
  local lo, hi = models.bounds(id)
  local cx, cz = (lo.x + hi.x) * 0.5 * scale.x, (lo.z + hi.z) * 0.5 * scale.z
  local r = math.rad(yaw or 0)
  local ox, oz = cx * math.cos(r) + cz * math.sin(r), -cx * math.sin(r) + cz * math.cos(r)
  return models.spawn(id, { pos = Vec(x - ox, y - lo.y * scale.y, z - oz), yaw = yaw or 0, scale = scale })
end

-- An invisible wall for the character, or a plain stone block when the pack is missing.
local stone = Vec(0.30, 0.28, 0.26)
local function solid(pos, sz, show, color)
  return physics.box { pos = pos, size = sz, static = true, material = M.Stone or 0, visible = show, color = color or stone }
end

-- The four sides: direction on the grid, the yaw that turns a wall along x to face it.
local SIDES = {
  { dc = 0, dr = -1, yaw = 0 },   -- north
  { dc = 0, dr = 1, yaw = 180 },  -- south
  { dc = -1, dr = 0, yaw = 90 },  -- west
  { dc = 1, dr = 0, yaw = 270 },  -- east
}

-- ------------------------------------------------------------------ the level
local W, D = COLS * C, ROWS * C
solid(Vec(0, -0.25, 0), Vec(W, 0.5, D), plain, Vec(0.22, 0.21, 0.2))
if plain then solid(Vec(0, H + 0.25, 0), Vec(W, 0.5, D), true) end

local wallSize = P.wall and size(P.wall) or nil
local wallAlongX = wallSize and wallSize.x >= wallSize.z
local wallLength = wallSize and math.max(wallSize.x, wallSize.z) or C
local wallThick = wallSize and math.min(wallSize.x, wallSize.z) or 0.3

local spots = {} -- by letter: list of {c, r, pos}
for r = 1, ROWS do
  for c = 1, COLS do
    local ch = at(c, r)
    local p = centre(c, r)
    if ch == "#" then
      -- Rock next to the floor gets a collider (the pieces themselves are only drawn).
      local near = false
      for dr = -1, 1 do for dc = -1, 1 do if open(c + dc, r + dr) then near = true end end end
      if near then solid(Vec(p.x, H / 2, p.z), Vec(C, H, C), plain) end
    else
      spots[ch] = spots[ch] or {}
      table.insert(spots[ch], { c = c, r = r, pos = p })
      if P.tile then
        local s = size(P.tile)
        put(P.tile, p.x, 0, p.z, 0, Vec(C / s.x, 1, C / s.z))
      end
      if P.ceiling then
        local s = size(P.ceiling)
        put(P.ceiling, p.x, H, p.z, 0, Vec(C / s.x, 1, C / s.z))
      end
      if P.wall then
        for _, side in ipairs(SIDES) do
          if not open(c + side.dc, r + side.dr) then
            -- On the cell's edge, its inner face on the line.
            local x = p.x + side.dc * (C / 2 + wallThick / 2)
            local z = p.z + side.dr * (C / 2 + wallThick / 2)
            local yaw = side.yaw + (wallAlongX and 0 or 90) + WALL_TURN
            local stretch = C / wallLength
            put(P.wall, x, 0, z, yaw, wallAlongX and Vec(stretch, H / wallSize.y, 1) or Vec(1, H / wallSize.y, stretch))
          end
        end
      end
    end
  end
end

-- The side of a cell its wall-mounted thing hangs on: the first wall in `order`.
local function wallSide(s, order)
  for _, i in ipairs(order) do
    local side = SIDES[i]
    if not open(s.c + side.dc, s.r + side.dr) then return side end
  end
  return SIDES[1]
end

-- ------------------------------------------------------------------ lights
-- Each light is made now and switched off, in this order: the torch first, then the brazier,
-- then the wall torches (the engine gives shadow maps to the first lit ones; pickShadows() below
-- moves the shadows to the lamps nearest you).
local TORCH_COLOUR = Vec(1.0, 0.55, 0.24)
-- At the flame; a half of it 1 m away, a tenth at 3 m, 3% at 6 m (inverse square).
local TORCH_BRIGHT, LAMP_BRIGHT, BRAZIER_BRIGHT = 12, 8, 16
-- The torch on the wall at the start burns low (a third of it, reach 6 m) until you take it: the
-- start is the darkest picture of the demo (task 133g: the PC's darkness score was 21.6 with the
-- full torch a hand's width from the wall, the goal is 10 or less).
local TORCH_WALL_BRIGHT, TORCH_WALL_REACH = 4, 6
-- Every flame here fades with the square of the distance (inverseSquare), as real light does: it
-- lights what is near it and leaves the far end of the hall black.
local function lamp(pos, color, intensity, range, shadows, on)
  local h, why = light.point { pos = pos, color = color, intensity = intensity, range = range, shadows = shadows, inverseSquare = true }
  if not h then kke.log("dungeon: light: " .. tostring(why)) return nil end
  if not on then light.set(h, { on = false }) end
  return h
end

-- Settings of the demo's own (Game tab), saved with the player's others.
settings.add { key = "dungeon.torch", kind = "slider", min = 0.25, max = 2.5, step = 0.25, default = 1, format = "%.2fx",
               label = "Torch brightness", hint = "How bright the torch you carry is." }
settings.add { key = "dungeon.reach", kind = "slider", min = 5, max = 16, step = 1, default = 10, format = "%.0f m",
               label = "Torch reach", hint = "How far the torch's light goes." }
settings.add { key = "dungeon.flicker", kind = "slider", min = 0, max = 2, step = 0.25, default = 1, format = "%.2fx",
               label = "Flame flicker", hint = "How much the flames flicker (0: a steady light)." }
settings.add { key = "dungeon.mist", kind = "toggle", default = true,
               label = "Mist in the hall", hint = "A low mist on the hall's floor that parts round you." }
settings.add { key = "dungeon.lampShadows", kind = "slider", min = 0, max = 3, step = 1, default = 2, format = "%.0f",
               label = "Wall torch shadows", hint = "How many of the lit wall torches nearest you cast shadows." }

local torch = {
  light = lamp(Vec(0, 1.5, 0), TORCH_COLOUR, TORCH_BRIGHT, 12, true),
  held = false, out = true, fx = nil, sound = nil, wallInst = nil, pos = nil,
}

local things = {} -- what interact can reach: {pos, kind, lit, light, fx, ...}

-- The torch on the wall at T: lit, the only light at the start.
do
  local s = spots.T[1]
  local side = wallSide(s, { 2, 3, 4, 1 })
  local p = s.pos + Vec(side.dc * (C / 2 - 0.25), 0, side.dr * (C / 2 - 0.25))
  torch.wallPos = Vec(p.x, 1.1, p.z)
  if ownTorch then torch.wallInst = put(ownTorch, p.x, 1.1, p.z, 0, nil) end
  local th = 0.62
  if ownTorch then th = size(ownTorch).y end
  torch.pos = Vec(p.x, 1.1 + th + 0.08, p.z)
  -- Reached from a step in front of it.
  table.insert(things, { pos = Vec(p.x - side.dc * 0.9, 0, p.z - side.dr * 0.9), kind = "torch" })
end

local brazier
do
  local s = spots.F[1]
  if P.brazier then put(P.brazier, s.pos.x, 0, s.pos.z, 0) else solid(Vec(s.pos.x, 0.4, s.pos.z), Vec(0.8, 0.8, 0.8), true, Vec(0.15, 0.13, 0.12)) end
  local top = P.brazier and size(P.brazier).y or 0.8
  -- The brazier is solid (its own collider; the model is only drawn).
  if P.brazier then local sz = size(P.brazier) solid(Vec(s.pos.x, sz.y / 2, s.pos.z), Vec(sz.x * 0.8, sz.y, sz.z * 0.8), false) end
  brazier = { pos = Vec(s.pos.x, 0, s.pos.z), flame = Vec(s.pos.x, top + 0.1, s.pos.z), kind = "brazier", lit = false }
  brazier.light = lamp(Vec(s.pos.x, top + 0.6, s.pos.z), Vec(1.0, 0.5, 0.2), BRAZIER_BRIGHT, 14, true)
  table.insert(things, brazier)
end

-- Wall torches: alternate sides along the corridor, the wall behind them in the hall.
for i, s in ipairs(spots.L) do
  local side = wallSide(s, (s.r % 2 == 0) and { 4, 3, 1, 2 } or { 3, 4, 1, 2 })
  local wx, wz = s.pos.x + side.dc * (C / 2 - 0.12), s.pos.z + side.dr * (C / 2 - 0.12)
  local yaw = side.yaw + SCONCE_TURN
  local h = 2.0
  if P.sconce then put(P.sconce, wx, h, wz, yaw) end
  local top = h + (P.sconce and size(P.sconce).y or 0.4)
  -- The flame just off the wall, a little in from the bracket.
  local flame = Vec(wx - side.dc * 0.18, top + 0.05, wz - side.dr * 0.18)
  local t = { pos = Vec(wx - side.dc * 0.6, 0, wz - side.dr * 0.6), flame = flame, kind = "lamp", lit = false, phase = i * 1.7 }
  t.light = lamp(flame + Vec(0, 0.15, 0) - Vec(side.dc, 0, side.dr) * 0.15, Vec(1.0, 0.58, 0.26), LAMP_BRIGHT, 10, false)
  -- Soot above every wall torch: centuries of it.
  decal.place("scorch", Vec(wx, top + 0.5, wz), { normal = Vec(-side.dc, 0, -side.dr), size = 1.1, opacity = 0.7 })
  table.insert(things, t)
end

-- ------------------------------------------------------------------ props
local function each(ch, fn) for _, s in ipairs(spots[ch] or {}) do fn(s) end end
local seed = 7
local function rnd() seed = (seed * 1103515245 + 12345) % 2147483648 return seed / 2147483648 end

each("P", function(s)
  if P.pillar then
    local sz = size(P.pillar)
    put(P.pillar, s.pos.x, 0, s.pos.z, 0, Vec(1, H / sz.y, 1))
    solid(Vec(s.pos.x, H / 2, s.pos.z), Vec(sz.x, H, sz.z), false)
  else
    solid(Vec(s.pos.x, H / 2, s.pos.z), Vec(0.9, H, 0.9), true)
  end
end)
each("R", function(s)
  local n = #P.stalagmites
  for k = 1, 3 do
    local id = n > 0 and P.stalagmites[1 + math.floor(rnd() * n)] or nil
    local x, z = s.pos.x + (rnd() - 0.5) * C * 0.6, s.pos.z + (rnd() - 0.5) * C * 0.6
    if id then
      put(id, x, 0, z, rnd() * 360)
      local sz = size(id)
      solid(Vec(x, sz.y / 2, z), Vec(sz.x * 0.6, sz.y, sz.z * 0.6), false)
    else
      solid(Vec(x, 0.6, z), Vec(0.6, 1.2, 0.6), true)
    end
    if k == 1 and P.stalactite then put(P.stalactite, x, H - size(P.stalactite).y, z, rnd() * 360) end
  end
end)
local glows = {}
each("G", function(s)
  local inst = put(P.gem, s.pos.x, 0, s.pos.z, 30)
  if inst then models.glow(inst, "", Vec(0.1, 0.7, 0.8)) end
  -- A faint glow round it, not a lamp: a metre or two of blue on the floor.
  table.insert(glows, lamp(s.pos + Vec(0, 0.6, 0), Vec(0.3, 0.9, 1.0), 0.8, 3, false, true))
end)
-- Round 3 (task 133g): this was Synty's glowing orb. Its glow lit the whole model, a wispy shell
-- round the ball too, which showed as a flat pale purple blob at the hall's edge. A second, smaller
-- gem stands there now, the same faint blue as the first.
each("O", function(s)
  local inst = put(P.gem, s.pos.x, 0, s.pos.z, 110, Vec(0.6, 0.6, 0.6))
  if inst then models.glow(inst, "", Vec(0.1, 0.7, 0.8)) end
  table.insert(glows, lamp(s.pos + Vec(0, 0.4, 0), Vec(0.3, 0.9, 1.0), 0.5, 3, false, true))
end)
each("K", function(s)
  local side = wallSide(s, { 4, 3, 1, 2 })
  put(P.skeleton, s.pos.x + side.dc * (C / 2 - 0.5), 0, s.pos.z + side.dr * (C / 2 - 0.5), side.yaw + 180)
  if P.chain then put(P.chain, s.pos.x + side.dc * (C / 2 - 0.2), H - size(P.chain).y, s.pos.z + side.dr * (C / 2 - 0.2), side.yaw) end
end)
each("B", function(s) put(P.bones, s.pos.x, 0, s.pos.z, 40) end)
each("C", function(s)
  put(P.chest, s.pos.x, 0, s.pos.z, 90)
  if P.chest then local sz = size(P.chest) solid(Vec(s.pos.x, sz.y / 2, s.pos.z), Vec(sz.x, sz.y, sz.z), false) end
end)
-- Crates that break when you strike them (fire), splinters and all.
local crates = {}
each("X", function(s)
  for k = 0, 2 do
    local id = breakable.box { pos = Vec(s.pos.x + (k - 1) * 0.85, 0.4 + (k == 1 and 0.8 or 0), s.pos.z), size = Vec(0.8, 0.8, 0.8),
                               material = "wood", arm = 1.5, seed = k + s.c * 10 + s.r }
    if id then table.insert(crates, id) end
  end
end)
each("W", function(s)
  decal.place("puddle", s.pos + Vec(0, 0.02, 0), { normal = Vec(0, 1, 0), size = C * 0.6, roughness = 0.05 })
end)

if #missing > 0 then
  kke.log(string.format("dungeon: %d %s pieces missing (%s), plain blocks stand in: %s", #missing, PACK,
    plain and "pack not installed?" or "some", table.concat(missing, ", ")))
end
kke.log(string.format("dungeon: built %d x %d cells of %.2f m, walls %.2f m high%s", COLS, ROWS, C, H, plain and " (plain blocks)" or ""))

-- ------------------------------------------------------------------ sound, air and bounce light
local hallMin, hallMax = Vec(math.huge, 0, math.huge), Vec(-math.huge, H, -math.huge)
for r = 1, 6 do for c = 1, COLS do if open(c, r) then
  local p = centre(c, r)
  hallMin = Vec(math.min(hallMin.x, p.x - C / 2), 0, math.min(hallMin.z, p.z - C / 2))
  hallMax = Vec(math.max(hallMax.x, p.x + C / 2), H, math.max(hallMax.z, p.z + C / 2))
end end end
audio.reverbZone { pos = Vec(0, H / 2, 0), size = Vec(W, H, D), preset = "cave", fade = 2 }
audio.reverbZone { pos = (hallMin + hallMax) * 0.5, size = hallMax - hallMin, preset = "cathedral", fade = 3, priority = 1 }
local ambience = audio.event("ambience.cave_drips", { loop = true, volume = 0.6, category = "ambience", fade = 2 })
local music = audio.event("music.dungeon", { loop = true, volume = 0.35, category = "music", fade = 4 })
if not ambience then kke.log("dungeon: no cave sound in the sound library (tools/sounds/map_sounds.py)") end
if not music then kke.log("dungeon: no dungeon music in the sound library (tools/sounds/map_sounds.py)") end

-- Light probes over the whole dungeon, relit every frame from what they saw once (instant
-- bounce): the torch's light bounces off the walls as you walk.
probes.visibility(true)
local ok, why = probes.bake { min = Vec(-W / 2 + 0.3, 0.3, -D / 2 + 0.3), max = Vec(W / 2 - 0.3, H - 0.3, D / 2 - 0.3),
                              spacing = math.max(1.5, C / 2), rays = 128, bounces = 2, live = true, instant = true }
if not ok then kke.log("dungeon: bounce light: " .. tostring(why)) end

local function applyMist()
  if settings.get("dungeon.mist") then
    mist.set { thickness = 0.3, density = 0.35, coverage = 0.5, drift = 0.05, base = 0 }
  else
    mist.off()
  end
end
applyMist()

-- ------------------------------------------------------------------ shadows
-- rays: the torch's shadows traced (a GPU with ray queries); maps: its shadow map; off: none.
local MODES = { "rays", "maps", "off" }
local LABEL = { rays = "shadows: ray-traced", maps = "shadows: shadow map", off = "shadows: off" }
local info = rays.info()
local hasRays = info.rayQuery and not info.software -- the torch's rays need ray query
local mode = opt("shadows") or (hasRays and "rays" or "maps")
if not LABEL[mode] then mode = "rays" end
local function applyShadows()
  if mode == "rays" and rays.shadows() == "off" then rays.shadows("kke") end
  if torch.light then light.set(torch.light, { shadows = mode ~= "off", rays = mode == "rays" }) end
  if brazier.light then light.set(brazier.light, { shadows = mode ~= "off" }) end
end
applyShadows()

-- ------------------------------------------------------------------ the torch and the flames
local function flicker(t, phase)
  local f = settings.get("dungeon.flicker")
  local n = math.sin(t * 7.3 + phase) * 0.5 + math.sin(t * 13.1 + phase * 2.1) * 0.3 + math.sin(t * 23.7 + phase * 0.7) * 0.2
  return 1 + 0.14 * f * n
end

local function takeTorch()
  if torch.held or not ownTorch then return end
  local held, reason = player.hold(ownTorch, { grip = 0.3 })
  if not held then
    kke.log("dungeon: the torch: " .. tostring(reason) .. "; it follows you instead")
  end
  if torch.wallInst then models.remove(torch.wallInst) torch.wallInst = nil end
  torch.held, torch.out = true, true
  for i, t in ipairs(things) do if t.kind == "torch" then table.remove(things, i) break end end
  audio.event("cloth.rustle", { pos = torch.pos, volume = 0.6 })
  input.rumble(0.2, 0.1, 0.15)
end

local function stow(out)
  if not torch.held then return end
  torch.out = out
  player.hold(out and ownTorch or nil, { grip = 0.3 })
  audio.event(out and "fire.ignite" or "cloth.rustle", { pos = torch.pos, volume = 0.7 })
end

local function lightUp(t)
  if t.lit then return end
  t.lit = true
  t.fx = fx.start(t.kind == "brazier" and "campfire" or "torch", t.flame)
  if t.light then light.set(t.light, { on = true }) end
  if not audio.event("fire.ignite", { pos = t.flame, volume = 0.9 }) then
    audio.event("fire.torch", { pos = t.flame, volume = 0.9 }) -- no ignite recording: a burst of the crackle
  end
  t.sound = audio.event("fire.torch", { pos = t.flame, loop = true, volume = t.kind == "brazier" and 0.8 or 0.45, near = 1, range = 14 })
  input.rumble(0.35, 0.2, 0.2)
  store.add("dungeon.lit", 1)
end

local started = kke.time()
local best = store.load("dungeon.best", 0)
local function litCount()
  local n, all = 0, 0
  for _, t in ipairs(things) do if t.kind ~= "torch" then all = all + 1 if t.lit then n = n + 1 end end end
  return n, all
end

-- Strike with the torch: what is in front of you breaks (the crates), sparks fly.
local function strike(pos, facing)
  local hit = pos + facing * 0.9 + Vec(0, 0.9, 0)
  fx.play("sparks", hit, { normal = facing * -1 })
  local broken = breakable.blast(hit, 1.2, 800, 3)
  if broken > 0 then
    audio.event("break.wood", { pos = hit, intensity = 0.7 })
    input.rumble(0.6, 0.4, 0.25)
    camera.shake(0.15, 0.2)
  else
    audio.event("impact.stone", { pos = hit, volume = 0.5 })
  end
end

local function reset()
  for _, t in ipairs(things) do
    if t.lit then
      t.lit = false
      if t.fx then fx.stop(t.fx) t.fx = nil end
      if t.sound then audio.stop(t.sound, 0.5) t.sound = nil end
      if t.light then light.set(t.light, { on = false }) end
    end
  end
  started = kke.time()
  player.teleport(spots.S[1].pos + Vec(0, 0.1, 0))
end

-- ------------------------------------------------------------------ the tour (TOUR=1)
-- The tour walks along the map's cells, never straight through rock (round 2 walked at the side
-- room's crates through the corridor wall and stared at it for 20 s). Cells with something solid
-- in the middle (brazier, pillar, chest, crates, rocks, gem) are walked round, or passed at the
-- side when there is no other way (the chest in front of the side room).
local BUSY = { F = true, P = true, C = true, X = true, R = true, G = true, O = true }
local function cellOf(p)
  return math.floor(p.x / C + (COLS + 1) / 2 + 0.5), math.floor(p.z / C + (ROWS + 1) / 2 + 0.5)
end
local function route(from, to)
  local fc, fr = cellOf(from)
  local tc, tr = cellOf(to)
  local key = function(c, r) return r * 100 + c end
  local cost, prev, done = { [key(fc, fr)] = 0 }, {}, {}
  while true do -- Dijkstra over at most 154 cells: a busy cell costs 20 to cross, a free one 1
    local low, bc, br = math.huge, nil, nil
    for k, v in pairs(cost) do
      if not done[k] and v < low then low, bc, br = v, k % 100, k // 100 end
    end
    if not bc or (bc == tc and br == tr) then break end
    done[key(bc, br)] = true
    for _, side in ipairs(SIDES) do
      local nc, nr = bc + side.dc, br + side.dr
      if open(nc, nr) then
        local step = (BUSY[at(nc, nr)] and not (nc == tc and nr == tr)) and 20 or 1
        local k = key(nc, nr)
        if not cost[k] or low + step < cost[k] then cost[k], prev[k] = low + step, key(bc, br) end
      end
    end
  end
  local cells = {}
  local k = key(tc, tr)
  if not cost[k] then return { to } end -- no way there: straight at it (the stuck check moves on)
  while k ~= key(fc, fr) do table.insert(cells, 1, k) k = prev[k] end
  local points = {}
  for i = 1, #cells - 1 do -- the cells between, through their middles, a busy one at its side
    local c, r = cells[i] % 100, cells[i] // 100
    local p = centre(c, r)
    if BUSY[at(c, r)] then
      local alongX = cells[i + 1] // 100 == r -- passing along x: step aside in z, toward where it goes
      local toward = alongX and (to.z - p.z) or (to.x - p.x)
      local off = (toward > 0 and 1 or -1) * C * 0.35
      p = alongX and (p + Vec(0, 0, off)) or (p + Vec(off, 0, 0))
    end
    table.insert(points, p)
  end
  table.insert(points, to)
  return points
end
local tour = nil
if opt("tour") == "1" then
  local function walk(p) return { walk = p } end
  local function stand(s) return { wait = s } end
  tour = { i = 1, t = 0 }
  local steps = { stand(1.5) }
  for _, t in ipairs(things) do
    if t.kind == "torch" then table.insert(steps, walk(t.pos)) end
  end
  table.insert(steps, { act = "interact" })
  table.insert(steps, stand(1.5))
  local lamps = {}
  for _, t in ipairs(things) do if t.kind == "lamp" then table.insert(lamps, t) end end
  table.sort(lamps, function(a, b) return a.pos.z > b.pos.z end) -- the corridor first, southern end to north
  for _, t in ipairs(lamps) do
    if t.pos.z > hallMax.z then
      table.insert(steps, walk(t.pos))
      table.insert(steps, { act = "interact" })
      table.insert(steps, stand(0.8))
    end
  end
  local mid = (hallMin + hallMax) * 0.5
  table.insert(steps, walk(Vec(mid.x, 0, hallMax.z - C * 0.5)))
  table.insert(steps, walk(brazier.pos + Vec(0, 0, 1.4)))
  table.insert(steps, { act = "interact" })
  table.insert(steps, stand(2))
  table.insert(steps, { act = "fire" })
  for _, t in ipairs(lamps) do
    if t.pos.z <= hallMax.z then
      table.insert(steps, walk(t.pos))
      table.insert(steps, { act = "interact" })
      table.insert(steps, stand(0.8))
    end
  end
  for _, s in ipairs(spots.R or {}) do
    if s.r <= 6 and s.c > COLS / 2 then table.insert(steps, walk(s.pos + Vec(-C * 0.6, 0, 0))) break end
  end
  each("X", function(s)
    table.insert(steps, walk(s.pos + Vec(0, 0, -1.4)))
    table.insert(steps, { face = s.pos }) -- turn to the crates, then strike
    table.insert(steps, { act = "fire" })
    table.insert(steps, stand(1.5))
  end)
  table.insert(steps, walk(Vec(mid.x, 0, mid.z + C)))
  table.insert(steps, stand(3))
  tour.steps = steps
end

-- ------------------------------------------------------------------ every frame
local nearestThing = nil
local nextShadowPick = 0

local function prompts()
  local list = {}
  if nearestThing then
    local what = nearestThing.kind == "torch" and "take the torch" or (nearestThing.kind == "brazier" and "light the brazier" or "light the torch")
    if nearestThing.kind == "torch" or (torch.held and torch.out) then table.insert(list, { "interact", what }) end
  end
  if torch.held then
    table.insert(list, { "use", torch.out and "put the torch away" or "take the torch out" })
    table.insert(list, { "fire", "strike" })
  end
  table.insert(list, { "scene.next", LABEL[mode] })
  table.insert(list, { "reset", "start again" })
  controls.prompts(list)
  local n, all = litCount()
  local note = string.format("Lights lit: %d of %d", n, all)
  if best > 0 then note = note .. string.format("  ·  best: all in %.0f s", best) end
  if not torch.held then note = "Find the torch on the wall behind you.  ·  " .. note end
  controls.note(note)
end

-- The wall torches nearest you cast shadows (as many as the setting says).
local function pickShadows(pos)
  local lit = {}
  for _, t in ipairs(things) do
    if t.kind == "lamp" and t.lit and t.light then table.insert(lit, t) end
  end
  table.sort(lit, function(a, b) return (a.flame - pos):length() < (b.flame - pos):length() end)
  local n = mode == "off" and 0 or settings.get("dungeon.lampShadows")
  for i, t in ipairs(lit) do light.set(t.light, { shadows = i <= n }) end
end

hook.Add("Init", "dungeon.start", function()
  player.teleport(spots.S[1].pos + Vec(0, 0.1, 0))
  store.add("dungeon.visits", 1)
end)

hook.Add("Settings", "dungeon.settings", function(key)
  if key == "" or key == "dungeon.mist" then applyMist() end
  if key == "" or key == "dungeon.lampShadows" then nextShadowPick = 0 end
end)

hook.Add("Think", "dungeon.frame", function(dt)
  local now = kke.time()
  local pos = player.position()
  local facing = player.facing()

  -- What you can reach.
  nearestThing = nil
  local bestD = 2.5
  for _, t in ipairs(things) do
    local d = (Vec(t.pos.x, 0, t.pos.z) - Vec(pos.x, 0, pos.z)):length()
    if d < bestD and not t.lit then bestD, nearestThing = d, t end
  end

  -- The tour presses the buttons by itself.
  local act = nil
  if tour and tour.steps[tour.i] then
    local s = tour.steps[tour.i]
    tour.t = tour.t + dt
    if s.walk then
      if not tour.route then
        tour.route, tour.leg = route(pos, s.walk), 1
        tour.still, tour.from = 0, pos
      end
      local goal = tour.route[tour.leg]
      local last = tour.leg == #tour.route
      local to = Vec(goal.x - pos.x, 0, goal.z - pos.z)
      -- Stuck (something in the way): on after 1.5 s, not 20 s facing a wall.
      tour.still = tour.still + dt
      if (Vec(pos.x, 0, pos.z) - Vec(tour.from.x, 0, tour.from.z)):length() > 0.3 then tour.still, tour.from = 0, pos end
      local stuck = tour.still > 1.5
      if stuck then kke.log(string.format("dungeon: tour stuck at %.1f, %.1f (%.1f s), on to the next step", pos.x, pos.z, now)) end
      if to:length() < (last and 0.7 or 1.2) and not last then
        tour.leg = tour.leg + 1
      elseif (last and to:length() < 0.7) or stuck then
        player.steer(nil)
        tour.i, tour.t, tour.route = tour.i + 1, 0, nil
      else
        player.steer(to:normalized())
      end
    elseif s.wait then
      if tour.t >= s.wait then tour.i, tour.t = tour.i + 1, 0 end
    elseif s.face then
      -- A slow step towards it turns the character round.
      player.steer(Vec(s.face.x - pos.x, 0, s.face.z - pos.z):normalized() * 0.15)
      if tour.t >= 0.6 then
        player.steer(nil)
        tour.i, tour.t = tour.i + 1, 0
      end
    else
      act = s.act
      tour.i, tour.t = tour.i + 1, 0
      kke.log(string.format("dungeon: tour %s at %.1f s", act, now))
    end
  elseif tour then
    player.steer(nil)
    if not tour.finished then
      tour.finished = true
      kke.log(string.format("dungeon: tour done at %.1f s", now))
    end
  end

  if controls.pressed("interact") or act == "interact" then
    if nearestThing and nearestThing.kind == "torch" then
      takeTorch()
    elseif nearestThing and torch.held and torch.out then
      lightUp(nearestThing)
      local n, all = litCount()
      if n == all then
        local took = now - started
        if best == 0 or took < best then best = took store.save("dungeon.best", took) end
      end
    end
  end
  if controls.pressed("use") and torch.held then stow(not torch.out) end
  if (controls.pressed("fire") or act == "fire") and torch.held and torch.out then strike(pos, facing) end
  if controls.pressed("scene.next") or controls.pressed("scene.prev") then
    local i = 1
    for k, m in ipairs(MODES) do if m == mode then i = k end end
    local back = controls.pressed("scene.prev")
    repeat -- without ray query "rays" is skipped, either way round
      i = back and (i + #MODES - 2) % #MODES + 1 or i % #MODES + 1
    until MODES[i] ~= "rays" or hasRays
    mode = MODES[i]
    applyShadows()
    nextShadowPick = 0
  end
  if controls.pressed("reset") then reset() end

  -- The torch: in the hand, on the wall, or put away.
  local reach, bright = settings.get("dungeon.reach"), settings.get("dungeon.torch")
  if torch.held then
    -- The flame on the held torch, or (no animated body to hold it) at shoulder height beside you.
    local top = player.held() or (pos + Vec(0, 1.7, 0) + facing * 0.3)
    if torch.out then torch.pos = top + Vec(0, 0.08, 0) end
  end
  local burning = not torch.held or torch.out
  if torch.light then
    local f = flicker(now, 0)
    local jitter = Vec(math.sin(now * 11.0), math.sin(now * 9.0) * 0.5, math.cos(now * 12.7)) * (0.015 * settings.get("dungeon.flicker"))
    if torch.held then
      light.set(torch.light, { on = burning, intensity = TORCH_BRIGHT * bright * f, range = reach })
    else
      light.set(torch.light, { on = true, intensity = TORCH_WALL_BRIGHT * f, range = TORCH_WALL_REACH })
    end
    if burning then light.move(torch.light, torch.pos + Vec(0, 0.12, 0) + jitter) end
  end
  if burning then
    if not torch.fx then torch.fx = fx.start("torch", torch.pos) end
    if torch.fx then fx.move(torch.fx, torch.pos) end
    if not torch.sound then torch.sound = audio.event("fire.torch", { pos = torch.pos, loop = true, volume = 0.5, near = 1, range = 12 }) end
    if torch.sound then audio.move(torch.sound, torch.pos) end
  else
    if torch.fx then fx.stop(torch.fx) torch.fx = nil end
    if torch.sound then audio.stop(torch.sound, 0.3) torch.sound = nil end
  end

  -- The other flames flicker on their own beat.
  for _, t in ipairs(things) do
    if t.lit and t.light then
      local base = t.kind == "brazier" and BRAZIER_BRIGHT or LAMP_BRIGHT
      light.set(t.light, { intensity = base * flicker(now, t.phase or 3.1) })
    end
  end
  if now >= nextShadowPick then
    nextShadowPick = now + 0.5
    pickShadows(pos)
  end

  -- You part the mist as you walk through it.
  if settings.get("dungeon.mist") then mist.push(pos + Vec(0, 0.4, 0), 0.5, facing * 1.2) end

  prompts()
end)

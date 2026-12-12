-- voxels.lua: the voxel demo (demos/voxel_demo/README.md, task 164).
--
-- A heightfield land (terrain.*) with five voxel worlds (voxel.*, docs/VOXELS.md) in it:
--   hill     a hill with caves, ledges and a cave room with a campfire, in a round hole cut in the
--            terrain: the voxels follow the terrain's own heights, so the two meet. Marching cubes
--            (smooth). You can dig and build anywhere on it (the whole hill is marked deformable).
--   ruin     cut stone walls, pillars and a doorway: dual contouring (sharp) keeps the corners.
--            NOT marked deformable: it stays as built (a dig there says so).
--   blocks   a block plot: the same field drawn as greedy-meshed cubes.
--   compare  the same small hill twice, 0.5 m cells and 0.25 m cells, side by side. A dig on one
--            is made on the other too, so you see the same hole at both sizes; the panel shows
--            what each costs (fill and mesh ms, MB, triangles, the last dig).
-- Every world is generated at the start on worker threads; after that only edits change it.
--
-- Controls (the shared demo layout): fire digs where you look (hold to keep digging), use builds
-- with the picked material, item.next / item.prev pick the material, 1 dig ball, 2 dig cube,
-- 3 smooth, 4 paint; interact swaps the mesher of the world you look at; scene.next / prev go to
-- the next place; reset makes every world again without the digs.
--
-- Options for tests and videos (developer builds, KHY_OPTION_<NAME>):
--   TOUR=1         by itself: a camera tour with digs, mesher swaps and the comparison (videos)
--   STATION=<name> start at hill, cave, ruin, blocks or compare
--   CELL=<m>       the hill's cell size (default 0.5)
--   MESHER=<name>  the hill's mesher: smooth, sharp, nets, blocks
--   DIGBENCH=<n>   once ready: n digs on the hill, then log what a dig costs (main thread, re-mesh)
--   NOTREES=1      no scattered trees and rocks (a cheaper test run)
--   VIEW=<name>    hold the camera on one shot: overview, hill, top, cave, tunnel, ruin, blocks, compare (stills)
--   FAR=<m>        far ground: smooth chunks past m metres meshed coarser (voxel.farGround; editor Voxels panel)

local opt = khy.option or function() return nil end
if player then pcall(player.steer, nil) end
local M = audio and audio.materials() or {}
local TOUR = opt("tour") == "1"
local DIGBENCH = tonumber(opt("digbench") or "") or 0
local FAR = tonumber(opt("far") or "")
if FAR and voxel.farGround then voxel.farGround(FAR, 2) end

-- ------------------------------------------------------------------ Synty pieces (fallbacks without)
local missing = {}
local function load(pack, name)
  local id = models.load(pack .. "/" .. name)
  if not id then missing[#missing + 1] = pack .. "/" .. name end
  return id
end
local NATURE, MEADOW, DUNGEON = "POLYGON_Nature", "POLYGON_NatureBiomes_MeadowForest", "POLYGON_Dungeon"
local P = {
  trees = { load(NATURE, "SM_Tree_01"), load(NATURE, "SM_Tree_02"), load(NATURE, "SM_Tree_Pine_01") },
  rocks = { load(NATURE, "SM_Rock_01"), load(NATURE, "SM_Rock_02"), load(NATURE, "SM_Rock_Small_01") },
  bush = load(MEADOW, "SM_Env_Bush_01"),
  brazier = load(DUNGEON, "SM_Prop_Brazier_01"),
  torch = load(DUNGEON, "SM_Prop_Torch_Ornate_01"),
  chest = load(DUNGEON, "SM_Prop_Chest_01"),
  crate = load(DUNGEON, "SM_Prop_Crate_Metal_01"), -- POLYGON_Dungeon has only the metal crates (TD-4)
}
local function some(list)
  local out = {}
  for _, id in ipairs(list) do if id then out[#out + 1] = id end end
  return out
end
P.trees, P.rocks = some(P.trees), some(P.rocks)
if #missing > 0 then khy.log("voxels: Synty pieces not found (plain shapes stand in): " .. table.concat(missing, ", ")) end

-- ------------------------------------------------------------------ the land
mood.set("clear_day")
-- The clock and the clouds are the game.json "dayNight" block (G247; Inspector > The game > Time of day):
-- 10.5 h, a 1500 s day, clouds 0.5, shadows 0.5. KHY_OPTION_HOUR=<h> moves the start.
if weather then weather.set("clear", 0) end

terrain.create { size = 220, resolution = 221, pos = Vec(0, 0, 0), height = 5, seed = 164, feature = 70, roughness = 0.45,
  material = M.Grass or M.Dirt or 0,
  layers = { { name = "grass", color = Vec(0.33, 0.52, 0.2) }, { name = "rock", color = Vec(0.5, 0.49, 0.47) },
             { name = "dirt", color = Vec(0.45, 0.34, 0.22) } } }
-- The hill rises out of the land; the voxels take it over inside a round hole.
local HILL = Vec(0, 0, 0)
local HILL_R = 24
terrain.raise(HILL, 36, 9)
local function h(x, z) return terrain.height(x, z) end

-- One material table for every world (the same ids, names and sounds).
local MATERIALS = {
  { name = "grass", color = Vec(0.33, 0.52, 0.2), sound = "impact.dirt", physics = M.Grass or M.Dirt or 0, steep = "dirt" },
  { name = "dirt", color = Vec(0.47, 0.35, 0.23), sound = "impact.dirt", physics = M.Dirt or 0 },
  { name = "stone", color = Vec(0.52, 0.51, 0.5), sharp = true, sound = "break.stone", physics = M.Stone or 0 },
  { name = "brick", color = Vec(0.62, 0.5, 0.42), sharp = true, sound = "break.stone", physics = M.Stone or 0 },
  { name = "sand", color = Vec(0.8, 0.7, 0.5), sound = "impact.dirt", physics = M.Dirt or 0 },
}
local BUILDABLE = { "dirt", "stone", "brick", "sand", "grass" }
-- The hill stands on the terrain, so its materials look like the terrain's layers (the shared material table):
-- its grass is the terrain's grass texture, triplanar on the cave walls. A chunk is drawn that way when every
-- material in it has a layer, so the built ones borrow one too.
local LAYER = { grass = "grass", dirt = "dirt", stone = "rock", brick = "rock", sand = "dirt" }
local HILL_MATERIALS = {}
for i, m in ipairs(MATERIALS) do
  local c = {}
  for k, v in pairs(m) do c[k] = v end
  c.layer = LAYER[m.name]
  HILL_MATERIALS[i] = c
end

-- The lowest and highest ground over a box (to size a world round it).
local function span(x0, z0, x1, z1)
  local lo, hi = 1e9, -1e9
  for x = x0, x1, 2 do
    for z = z0, z1, 2 do
      local y = h(x, z)
      lo, hi = math.min(lo, y), math.max(hi, y)
    end
  end
  return lo, hi
end

local worlds, order = {}, {}
local function add(key, spec)
  spec.materials = spec.materials or MATERIALS
  spec.name = spec.name or key
  local id = voxel.create(spec)
  worlds[key] = { id = id, spec = spec, key = key }
  order[#order + 1] = key
  return id
end

-- The hill: ground = the terrain's heights, caves under it, ledges on its sides, a ramp down into a
-- tunnel and a room carved in from the south. holes = true: the terrain gives way halfway into the
-- edge fade once the hill is drawn, and the voxel ground sinks a little in its last metres (sink), so
-- the terrain's cut edge always lies over the voxels: one owner per spot, no gap to see through.
local lo, hi = span(-HILL_R, -HILL_R, HILL_R, HILL_R)
local hillCell = tonumber(opt("cell") or "") or 0.5
local ROOF = 2.2 -- metres of ground kept over the tunnel and the room (ledges dip about 1.5 m)
local carve = {}
-- The ramp: a box a metre long at a time, each no higher than the last, at most 0.55 m lower (walkable),
-- and low enough for the roof wherever the ground above allows.
local floorAt = {}
local f = h(0, HILL_R + 1) - 0.3
for z = HILL_R + 1, 6, -1 do
  f = math.max(f - 0.55, math.min(f, h(0, z) - 2.5 - ROOF))
  floorAt[z] = f
  carve[#carve + 1] = { min = Vec(-1.5, f - 0.3, z - 1), max = Vec(1.5, f + 2.5, z + 0.05), carve = true }
end
-- The room under the hill's top: as high as the ramp's end, lower if the ground over it needs that.
local roomFloor = floorAt[6]
for x = -4, 4, 2 do for z = -2, 6, 2 do roomFloor = math.min(roomFloor, h(x, z) - 3.4 - ROOF) end end
carve[#carve + 1] = { min = Vec(-4.5, roomFloor - 0.3, -2.5), max = Vec(4.5, roomFloor + 3.4, 6.0), carve = true }
for z = 6, 8 do -- the last steps down into the room
  if floorAt[z] > roomFloor then carve[#carve + 1] = { min = Vec(-1.5, roomFloor - 0.3, z - 1), max = Vec(1.5, floorAt[z] + 2.5, z + 0.05), carve = true } end
end
local floorY = roomFloor
local cave = { room = Vec(0, roomFloor, 2) }
add("hill", {
  name = "hill (caves, marching cubes)", seed = 164, cell = hillCell, mesher = opt("mesher") or "smooth",
  pos = Vec(-HILL_R - 2, math.min(lo, roomFloor) - 8, -HILL_R - 2), size = Vec(2 * HILL_R + 4, hi - math.min(lo, roomFloor) + 14, 2 * HILL_R + 4),
  ground = "terrain", holes = true, round = HILL_R, edge = 5, sink = 0.05, materials = HILL_MATERIALS,
  caves = 0.55, caveScale = 16, caveRadius = 1.7, caveDepth = 3,
  overhang = 0.45, overhangScale = 8, topDepth = 0.35, soilDepth = 2.5,
  blocks = carve,
  deformable = true,
})

-- The ruin: cut stone on the land, sharp. Not deformable.
local RUIN = Vec(44, 0, -8)
local rlo = span(RUIN.x - 8, RUIN.z - 8, RUIN.x + 8, RUIN.z + 8)
local b = rlo - 0.6 -- its floor sinks into the land a little
local function box(x0, y0, z0, x1, y1, z1, material, carve)
  return { min = Vec(RUIN.x + x0, b + y0, RUIN.z + z0), max = Vec(RUIN.x + x1, b + y1, RUIN.z + z1), material = material, carve = carve }
end
add("ruin", {
  name = "ruin (cut stone, dual contouring)", seed = 3, cell = 0.5, mesher = "sharp", hasGround = false,
  pos = Vec(RUIN.x - 9, b - 1, RUIN.z - 9), size = Vec(18, 9, 18), edge = 0,
  blocks = {
    box(-6.5, 0, -6.5, 6.5, 0.9, 6.5, "stone"),          -- the floor slab
    box(-6.5, 0.9, -6.5, 6.5, 4.6, -5.6, "brick"),       -- back wall
    box(-6.5, 0.9, -5.6, -5.6, 4.1, 6.5, "brick"),       -- left wall
    box(5.6, 0.9, -5.6, 6.5, 2.9, 3.5, "brick"),         -- right wall, broken low
    box(-1.3, 0.9, -6.7, 1.3, 3.3, -5.4, nil, true),     -- the doorway
    box(-6.7, 2.0, -2.5, -5.4, 3.0, -0.5, nil, true),    -- a window
    box(-3.9, 0.9, 3.0, -2.9, 5.2, 4.0, "stone"),        -- pillars
    box(2.9, 0.9, 3.0, 3.9, 3.6, 4.0, "stone"),
    box(-3.9, 5.2, 3.0, 0.4, 5.9, 4.0, "stone"),         -- a lintel, half fallen
    box(1.0, 0.9, -1.0, 2.6, 1.7, 0.6, "stone"),         -- a fallen block
  },
})

-- The block plot: noise hills drawn as cubes; its edges sink under the land.
local BLOCKS = Vec(-46, 0, 2)
local blo = span(BLOCKS.x - 9, BLOCKS.z - 9, BLOCKS.x + 9, BLOCKS.z + 9)
add("blocks", {
  name = "block plot (greedy blocks)", seed = 11, cell = 0.5, mesher = "blocks",
  pos = Vec(BLOCKS.x - 9, blo - 6, BLOCKS.z - 9), size = Vec(18, 16, 18),
  groundY = 7.5, hills = 2.5, hillScale = 10, edge = 3, sink = 6, caves = 0.4, caveScale = 10, caveRadius = 1.2, caveDepth = 1.5,
  overhang = 0.3, deformable = true,
})

-- The comparison: the same hill at 0.5 m and 0.25 m.
local CMP = { Vec(-9, 0, 46), Vec(9, 0, 46) }
local clo = math.min(span(CMP[1].x - 7, CMP[1].z - 7, CMP[1].x + 7, CMP[1].z + 7), span(CMP[2].x - 7, CMP[2].z - 7, CMP[2].x + 7, CMP[2].z + 7))
for i, cell in ipairs({ 0.5, 0.25 }) do
  local c = CMP[i]
  add(i == 1 and "half" or "quarter", {
    name = string.format("compare %.2f m", cell), seed = 46, cell = cell, mesher = "smooth",
    pos = Vec(c.x - 7, clo - 4, c.z - 7), size = Vec(14, 13, 14),
    groundY = 7, hills = 2, hillScale = 7, edge = 2.5, sink = 5, caves = 0.5, caveScale = 7, caveRadius = 0.9, caveDepth = 1.2,
    overhang = 0.8, overhangScale = 4, deformable = true,
  })
end

-- Trees and rocks on the land round them (sway in the wind), none where the worlds are.
local clear = { { pos = HILL, radius = HILL_R + 3 }, { pos = RUIN, radius = 12 }, { pos = BLOCKS, radius = 12 },
                { pos = CMP[1], radius = 10 }, { pos = CMP[2], radius = 10 } }
if opt("notrees") ~= "1" then
  for k, id in ipairs(P.trees) do
    terrain.scatter { model = id, density = 0.35, maxSlope = 24, scale = { 0.8, 1.25 }, clear = clear, solid = 0.3, sway = 0.6, seed = 164 + k, max = 400 }
  end
  for k, id in ipairs(P.rocks) do
    terrain.scatter { model = id, density = 0.2, scale = { 0.6, 1.4 }, align = true, clear = clear, solid = 0.5, seed = 264 + k, max = 200 }
  end
end

-- The cave room: a brazier with a fire, its light and its sound.
local fireAt = cave.room + Vec(0, 0.05, 0)
local made = { models = {}, lights = {}, sounds = {}, fx = {} }
local function keep(list, x) if x then list[#list + 1] = x end return x end
keep(made.lights, light.point({ pos = fireAt + Vec(0, 1.0, 0), color = Vec(1.0, 0.6, 0.28), intensity = 10, range = 11, inverseSquare = true, shadows = true }))
keep(made.fx, fx.start("campfire", fireAt))
keep(made.sounds, audio.event("fire.torch", { pos = fireAt, loop = true, volume = 0.7, near = 1, range = 14 }))
if P.brazier then keep(made.models, models.spawn(P.brazier, { pos = fireAt - Vec(0, 0.05, 0) })) end
if P.chest then keep(made.models, models.spawn(P.chest, { pos = cave.room + Vec(3.2, 0, -1.5), yaw = -70 })) end
if P.crate then keep(made.models, models.spawn(P.crate, { pos = cave.room + Vec(-3.3, 0, -1.2), yaw = 20 })) end
-- Torches along the tunnel.
for _, z in ipairs({ 10, 16 }) do
  local at = Vec(1.35, floorAt[z] + 1.7, z)
  if P.torch then keep(made.models, models.spawn(P.torch, { pos = at, yaw = -90 })) end
  keep(made.lights, light.point({ pos = at + Vec(-0.3, 0.3, 0), color = Vec(1.0, 0.58, 0.26), intensity = 4, range = 7, inverseSquare = true }))
  keep(made.fx, fx.start("torch", at + Vec(-0.15, 0.35, 0)))
end

-- The sounds of the place (Kees's own recordings, through the sound library) and a low morning mist.
local ambience = audio.event("ambience.meadow_day", { loop = true, volume = 0.5, category = "ambience", fade = 3 })
local caveDrips = nil
audio.event("music.desert", { loop = true, volume = 0.25, category = "music", fade = 4 })
mist.set({ thickness = 0.6, density = 0.25, coverage = 0.45, drift = 0.2, base = lo })

-- ------------------------------------------------------------------ places to go
local STATIONS = {
  { name = "hill", at = Vec(0, 0, HILL_R + 10), look = Vec(0, 6, 0), say = "A hill with caves and ledges: the terrain gives way to the voxels, which wear its layers" },
  { name = "cave", at = Vec(0, 0, 8), look = Vec(0, 0, 0), say = "The cave room: carved into the field, lit by the brazier" },
  { name = "ruin", at = RUIN + Vec(0, 0, 12), look = RUIN, say = "Cut stone with dual contouring: sharp corners. Not marked deformable" },
  { name = "blocks", at = BLOCKS + Vec(0, 0, 12), look = BLOCKS, say = "The same kind of field as blocks (greedy meshing)" },
  { name = "compare", at = Vec(0, 0, CMP[1].z + 15), look = Vec(0, 0, CMP[1].z), say = "0.5 m (left) and 0.25 m (right): dig one, both get the hole" },
}
-- The place you were last is kept (store); STATION= wins.
local station = math.max(1, math.min(#STATIONS, tonumber(store.load("voxels.station", 1)) or 1))
for i, s in ipairs(STATIONS) do if s.name == opt("station") then station = i end end
local function spawnAt(s) return Vec(s.at.x, h(s.at.x, s.at.z) + 0.3, s.at.z) end
local function goTo(i)
  station = (i - 1) % #STATIONS + 1
  local s = STATIONS[station]
  local at = spawnAt(s)
  if s.name == "cave" then at = Vec(s.at.x, floorAt[8] + 0.3, s.at.z) end
  player.teleport(at)
  store.save("voxels.station", station)
end

-- ------------------------------------------------------------------ tools
local TOOLS = { { name = "dig ball", op = "dig" }, { name = "dig cube", op = "dig", shape = "cube" }, { name = "smooth", op = "smooth" }, { name = "paint", op = "paint" } }
local tool = store.load("voxels.tool", 1)
local material = store.load("voxels.material", 2)
local RADIUS = 1.1
local debris = {}

-- The world (and the point) the camera looks at, within reach.
local function aim(reach)
  local from, dir = camera.position(), camera.forward()
  local best, bestKey, bestN, bestM, bestD
  for _, key in ipairs(order) do
    local p, n, m, d = voxel.ray(worlds[key].id, from, dir, reach or 9)
    if p and (not bestD or d < bestD) then best, bestKey, bestN, bestM, bestD = p, key, n, m, d end
  end
  return best, bestKey, bestN, bestM
end

-- A dig on one comparison hill is made on the other at the same spot.
local function twin(key, p)
  if key == "half" then return "quarter", p + (CMP[2] - CMP[1]) end
  if key == "quarter" then return "half", p - (CMP[2] - CMP[1]) end
  return nil
end

local lastFx = 0
local function crumbs(p, n, mat, count)
  local col = Vec(0.45, 0.35, 0.24)
  for _, m in ipairs(MATERIALS) do if m.name == mat then col = m.color end end
  for _ = 1, count do
    local v = (n or Vec(0, 1, 0)) * (1.5 + math.random() * 2) + Vec(math.random() - 0.5, math.random(), math.random() - 0.5) * 2
    local id = physics.sphere { pos = p + (n or Vec(0, 1, 0)) * 0.3, radius = 0.06 + math.random() * 0.06, velocity = v, density = 1600, color = col,
                                material = (mat == "stone" or mat == "brick") and (M.Stone or 0) or (M.Dirt or 0) }
    if id then debris[#debris + 1] = { id = id, t = khy.time() + 3 + math.random() * 2 } end
  end
end

local function apply(key, op, p, _)
  local w = worlds[key]
  local T = TOOLS[tool]
  local ok, why
  if op == "build" then ok, why = voxel.build(w.id, p, RADIUS * 0.8, BUILDABLE[material], { shape = "cube" })
  elseif T.op == "smooth" then ok, why = voxel.smooth(w.id, p, RADIUS * 1.4, 0.6)
  elseif T.op == "paint" then ok, why = voxel.paint(w.id, p, RADIUS * 1.2, BUILDABLE[material])
  else ok, why = voxel.dig(w.id, p, RADIUS, { shape = T.shape }) end
  return ok, why
end

local note, noteUntil = nil, 0
local function say(text, seconds)
  note, noteUntil = text, khy.time() + (seconds or 3)
end

local function act(op)
  local p, key, n, mat = aim()
  if not p then return end
  local at = op == "build" and p + n * (RADIUS * 0.6) or p
  local ok, why = apply(key, op, at, mat)
  if not ok then
    if why == "not in a deformable zone" then say("This " .. key .. " is not marked deformable: it stays as it was made", 2.5) end
    return
  end
  local other, at2 = twin(key, at)
  if other then apply(other, op, at2, mat) end
  local snd = mat and voxel.sound(worlds[key].id, mat) or "impact.dirt"
  if op == "build" then snd = voxel.sound(worlds[key].id, BUILDABLE[material]) end
  if snd ~= "" then audio.event(snd, { pos = p, volume = 0.6, category = "effects" }) end
  input.rumble(0.15, 0.1, 0.06)
  if khy.time() - lastFx > 0.15 then
    fx.play("dust", p, { scale = 0.5 })
    lastFx = khy.time()
  end
  if op == "dig" and TOOLS[tool].op == "dig" and #debris < 60 then crumbs(p, n, mat, 4) end
end

-- ------------------------------------------------------------------ the panel: what each world costs
local hud = ui.open([[
<rml>
<head>
  <style>
    body { font-family: Noto Sans; font-size: 15dp; color: #eef1f6; }
    div { display: block; }
    #card { position: absolute; left: 20dp; top: 20dp; width: 560dp; padding: 12dp 16dp; background-color: #10141ed0; border-radius: 10dp; }
    #title { font-size: 20dp; font-weight: bold; color: #ffd27a; margin-bottom: 4dp; }
    #place { margin-bottom: 8dp; color: #cfd6e4; }
    #tool { margin-bottom: 8dp; }
    #stats { font-size: 13dp; color: #d8dde8; }
    .dim { color: #9aa3b8; font-size: 12dp; margin-top: 6dp; }
  </style>
</head>
<body>
  <div id="card">
    <div id="title">Voxels</div>
    <div id="place"></div>
    <div id="tool"></div>
    <div id="stats"></div>
    ]] .. (khy.exported() and "" or [[<div class="dim">Every setting: the editor's Voxels view (F1 tools, View, Voxels)</div>]]) .. [[
  </div>
</body>
</rml>]])

local function mb(bytes) return string.format("%.1f", (bytes or 0) / 1048576) end
local function statsText()
  local rows = {}
  for _, key in ipairs(order) do
    local i = voxel.info(worlds[key].id)
    if i.state ~= "ready" then
      local _, f = voxel.ready(worlds[key].id)
      rows[#rows + 1] = string.format("<b>%s</b>: %s %d%%", i.name, i.state, math.floor(f * 100))
    else
      rows[#rows + 1] = string.format("<b>%s</b> %s, %.2f m: %d tris, field %s MB, mesh %s MB, fill %.0f ms, mesh %.0f ms%s",
        i.name, i.mesher, i.cell, i.triangles, mb(i.fieldBytes), mb(i.meshBytes), i.fillMs, i.meshMs,
        i.edits > 0 and string.format(", dig %.2f ms + re-mesh %.0f ms", i.editMs, i.remeshMs) or "")
    end
  end
  return table.concat(rows, "<br/>")
end
local hudTimer = 0
local function updateHud(dt)
  hudTimer = hudTimer - dt
  if hudTimer > 0 then return end
  hudTimer = 0.5
  local s = STATIONS[station]
  ui.text(hud, "place", (note and khy.time() < noteUntil) and note or s.say)
  ui.rml(hud, "tool", string.format("Tool: <b>%s</b>  ·  build with <b>%s</b>", TOOLS[tool].name, BUILDABLE[material]))
  ui.rml(hud, "stats", statsText())
end

local function prompts()
  controls.prompts {
    { "fire", TOOLS[tool].name },
    { "use", "build " .. BUILDABLE[material] },
    { "item.next", "material" },
    { "interact", "swap mesher" },
    { "scene.next", "next place" },
    { "reset", "make again" },
  }
end

-- ------------------------------------------------------------------ the tour (TOUR=1, for videos)
local tour = {}
local function shot(t, pos, look, blend) tour[#tour + 1] = { t = t, f = function() camera.hold(pos, look, { blend = blend or 1.2 }) end } end
local function step(t, f) tour[#tour + 1] = { t = t, f = f } end
local function digAt(key, p, r)
  local ok = voxel.dig(worlds[key].id, p, r or 1.3)
  local other, p2 = twin(key, p)
  if other then voxel.dig(worlds[other].id, p2, r or 1.3) end
  if ok then
    fx.play("dust", p, { scale = 0.7 })
    audio.event("impact.dirt", { pos = p, volume = 0.6 })
    crumbs(p, Vec(0, 1, 0), "dirt", 5)
  end
end
local function topAt(key, x, z)
  local p = voxel.ray(worlds[key].id, Vec(x, hi + 20, z), Vec(0, -1, 0), 60)
  return p
end
local function buildTour()
  local t = 0
  local function at(d) t = t + d return t end
  step(at(0), function() khy.log("voxels tour: overview") end)
  shot(t, Vec(-38, hi + 22, 62), Vec(0, lo + 2, 6), 0.1)
  shot(at(5), Vec(18, hi + 6, 34), Vec(0, hi - 3, 0))
  step(at(0.1), function() khy.log("voxels tour: hill dig") end)
  for k = 0, 7 do
    step(at(0.5), function()
      local p = topAt("hill", -3 + k * 1.1, 10 - k * 0.5)
      if p then digAt("hill", p, 1.4) end
    end)
  end
  for _, m in ipairs({ "sharp", "nets", "blocks", "smooth" }) do
    step(at(2.2), function() voxel.mesher(worlds.hill.id, m) khy.log("voxels tour: hill mesher " .. m) end)
  end
  step(at(2.0), function() khy.log("voxels tour: cave") end)
  shot(t, Vec(0, floorAt[20] + 1.6, 20), Vec(0, floorY + 1.0, 2))
  shot(at(3), Vec(2.8, floorY + 1.7, 5.2), Vec(-1, floorY + 0.6, -1))
  step(at(4), function() khy.log("voxels tour: ruin") end)
  shot(t, RUIN + Vec(10, b + 4, 13), RUIN + Vec(0, b + 2, 0))
  shot(at(3.5), RUIN + Vec(-3, b + 2.5, 8), RUIN + Vec(-4, b + 2, -6))
  step(at(3.5), function() khy.log("voxels tour: blocks") end)
  shot(t, BLOCKS + Vec(9, blo + 9, 14), BLOCKS + Vec(0, blo + 3, 0))
  for k = 0, 3 do
    step(at(0.6), function()
      local p = topAt("blocks", BLOCKS.x - 2 + k * 1.5, BLOCKS.z + 1)
      if p then digAt("blocks", p, 1.2) end
    end)
  end
  step(at(2.0), function() khy.log("voxels tour: compare") end)
  shot(t, Vec(0, clo + 10, CMP[1].z + 15), Vec(0, clo + 3, CMP[1].z))
  for k = 0, 4 do
    step(at(0.6), function()
      local p = topAt("half", CMP[1].x - 2 + k, CMP[1].z + 1.5)
      if p then digAt("half", p, 1.0) end
    end)
  end
  shot(at(2.0), Vec(0, clo + 7, CMP[1].z + 7), Vec(0, clo + 3, CMP[1].z))
  step(at(4.0), function() khy.log("voxels tour: done") camera.release(1) end)
end
local tourStart, tourNext = nil, 1

-- VIEW=<name>: one fixed shot (stills for the look check).
local VIEWS = {
  overview = { Vec(-38, hi + 22, 62), Vec(0, lo + 2, 6) },
  hill = { Vec(18, hi + 6, 34), Vec(0, hi - 3, 0) },
  top = { Vec(0.1, hi + 45, 0), Vec(0, lo, 0) },
  cave = { Vec(2.8, floorY + 1.7, 5.2), Vec(-1, floorY + 0.6, -1) },
  tunnel = { Vec(0, floorAt[20] + 1.6, 20), Vec(0, floorY + 1.0, 2) },
  ruin = { RUIN + Vec(10, b + 4, 13), RUIN + Vec(0, b + 2, 0) },
  blocks = { BLOCKS + Vec(9, blo + 9, 14), BLOCKS + Vec(0, blo + 3, 0) },
  compare = { Vec(0, clo + 9, CMP[1].z + 13), Vec(0, clo + 3, CMP[1].z) },
}

-- ------------------------------------------------------------------ the frame
local readyLogged = false
local benchLeft = DIGBENCH
local benchEdit, benchRemesh, benchN = 0, 0, 0
local inCave = false
local digHeld = 0

hook.Add("Init", "voxels.start", function()
  goTo(station)
  if TOUR then buildTour() end
  local v = VIEWS[opt("view") or ""]
  if v then camera.hold(v[1], v[2], { blend = 0 }) end
  prompts()
end)

hook.Add("Think", "voxels.frame", function(dt)
  -- Ready: things on the hill go where its surface is.
  local all = true
  for _, key in ipairs(order) do if not voxel.ready(worlds[key].id) then all = false end end
  if all and not readyLogged then
    readyLogged = true
    for _, key in ipairs(order) do
      local i = voxel.info(worlds[key].id)
      khy.log(string.format("voxels ready: %s cell %.2f %s chunks %d tris %d field %.1f MB mesh %.1f MB fill %.1f ms mesh %.1f ms ready %.1f ms",
        key, i.cell, i.mesher, i.chunks, i.triangles, i.fieldBytes / 1048576, i.meshBytes / 1048576, i.fillMs, i.meshMs, i.readyMs))
    end
    -- Bushes and rocks on the hill's top (models; they stay where they were put if dug under).
    math.randomseed(164)
    for _ = 1, 14 do
      local a, r = math.random() * math.pi * 2, math.random() * (HILL_R - 6)
      local p, n = voxel.ray(worlds.hill.id, Vec(math.cos(a) * r, hi + 20, math.sin(a) * r), Vec(0, -1, 0), 60)
      local id = (math.random() < 0.5 and P.bush) or P.rocks[math.random(1, math.max(1, #P.rocks))]
      if p and n.y > 0.8 and id then keep(made.models, models.spawn(id, { pos = p - Vec(0, 0.05, 0), yaw = math.random() * 360, scale = 0.6 + math.random() * 0.5 })) end
    end
    if TOUR then tourStart = khy.time() end
  end
  -- DIGBENCH: what a dig costs, measured on the hill's top.
  if all and benchLeft > 0 then
    local i = voxel.info(worlds.hill.id)
    if i.edits > 0 and i.remeshMs > 0 and benchN < DIGBENCH - benchLeft + 1 then
      benchEdit, benchRemesh, benchN = benchEdit + i.editMs, benchRemesh + i.remeshMs, benchN + 1
    end
    local k = DIGBENCH - benchLeft
    local p = topAt("hill", -10 + (k % 10) * 2.2, -10 + (k // 10) * 2.2)
    if p then voxel.dig(worlds.hill.id, p, 1.1) end
    benchLeft = benchLeft - 1
    if benchLeft == 0 then
      khy.log(string.format("voxels digbench: %d digs (%d measured), main thread %.3f ms a dig, re-meshed and drawn after %.1f ms", DIGBENCH, benchN, benchEdit / math.max(1, benchN), benchRemesh / math.max(1, benchN)))
    end
  end
  -- The tour.
  if tourStart then
    local t = khy.time() - tourStart
    while tour[tourNext] and tour[tourNext].t <= t do
      tour[tourNext].f()
      tourNext = tourNext + 1
    end
  end
  -- Debris crumbs go after a few seconds.
  for i = #debris, 1, -1 do
    if khy.time() > debris[i].t then
      pcall(physics.remove, debris[i].id)
      table.remove(debris, i)
    end
  end
  -- In the cave: drips instead of the meadow.
  local pos = player.position()
  local hitUp = voxel.ray(worlds.hill.id, pos + Vec(0, 1.8, 0), Vec(0, 1, 0), 8)
  local nowCave = hitUp ~= nil
  if nowCave ~= inCave then
    inCave = nowCave
    if inCave then
      caveDrips = audio.event("ambience.cave_drips", { loop = true, volume = 0.6, category = "ambience", fade = 1.5 })
      if ambience then audio.stop(ambience, 1.5) ambience = nil end
    else
      ambience = audio.event("ambience.meadow_day", { loop = true, volume = 0.5, category = "ambience", fade = 1.5 })
      if caveDrips then audio.stop(caveDrips, 1.5) caveDrips = nil end
    end
  end
  -- Controls.
  if not TOUR then
    if controls.pressed("fire") then act("dig") digHeld = 0 end
    if input.held("fire") then
      digHeld = digHeld + dt
      if digHeld > 0.25 then act("dig") digHeld = 0.1 end
    end
    if controls.pressed("use") then act("build") end
    if controls.pressed("item.next") or controls.pressed("item.prev") then
      material = (material + (controls.pressed("item.next") and 0 or -2)) % #BUILDABLE + 1
      store.save("voxels.material", material)
      audio.event("ui.tick", { category = "ui" })
      prompts()
    end
    for k = 1, #TOOLS do
      if controls.pressed("item." .. k) then
        tool = k
        store.save("voxels.tool", tool)
        audio.event("ui.toggle_on", { category = "ui" })
        prompts()
      end
    end
    if controls.pressed("interact") then
      local _, key = aim(60)
      if key then
        local names = { "smooth", "sharp", "nets", "blocks" }
        local now = voxel.mesher(worlds[key].id)
        local nextName = names[1]
        for k, n in ipairs(names) do if n == now then nextName = names[k % #names + 1] end end
        voxel.mesher(worlds[key].id, nextName)
        say(worlds[key].spec.name .. ": now " .. nextName, 2.5)
        audio.event("ui.activate", { category = "ui" })
      end
    end
    if controls.pressed("scene.next") then goTo(station + 1) end
    if controls.pressed("scene.prev") then goTo(station - 1) end
    if controls.pressed("reset") then
      for _, key in ipairs(order) do voxel.regenerate(worlds[key].id, { keepEdits = false }) end
      say("Every world made again from its recipe", 2.5)
    end
  end
  updateHud(dt)
end)

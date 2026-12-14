-- farm.lua: the farm's land (G259). A flat field the size of the scene's ground (assets/scenes/farm.scene.json),
-- painted in layers: grass everywhere, dirt paths worn between the farmhouse, the well, the barn and the three
-- gates, mud in the pig pen and where the animals crowd (troughs, gates), and grass blades on the grass layer.
--
-- Change any number below in the editor (Code view) and save: the running farm builds the land again.
-- The animals walk on the navmesh made from the scene (y = 0), so the land stays flat (flat = true).

local FARM = {
  size = 170,          -- metres, the scene's ground
  resolution = 257,    -- height and paint samples per side (0.66 m apart)
  layers = {
    -- 1 grass, 2 rock (only on steep slopes; none here), 3 dirt, 4 mud. No picture: the engine draws a ground
    -- pattern from the colour and the name.
    { name = "grass", color = Vec(0.34, 0.50, 0.24), scale = 4 },
    { name = "rock", color = Vec(0.45, 0.43, 0.40), scale = 8 },
    { name = "dirt", color = Vec(0.47, 0.38, 0.27), scale = 3 },
    -- G259 (BUILD 1bad4bd02: the pen read as a flat, dark, glossy slab): mid brown, a finer pattern, matte with a little
    -- wet (roughness 0 wet and shiny .. 1 dry and dull).
    { name = "mud", color = Vec(0.33, 0.24, 0.15), scale = 1.2, roughness = 0.72 },
  },
  path = { layer = 3, width = 1.4, step = 0.8 },
  mud = { layer = 4 },
  -- Grass blade by blade on the grass layer (engine terrain.blades). false: bare painted ground.
  blades = { layer = "grass", density = 60, height = 0.22, heightSpread = 0.5, width = 0.05, bend = 0.5, tilt = 0.4,
    clumpSize = 1.6, clumpPull = 0.5, clumpHeight = 0.45, dry = 0.25, translucency = 0.4, wind = 1,
    radius = 35, near = 10, rootColor = Vec(0.12, 0.20, 0.05), tipColor = Vec(0.40, 0.55, 0.18),
    dryColor = Vec(0.62, 0.55, 0.28), pushRadius = 0.5 },
}

-- The places the paths join (x, z in metres), from the scene: the spawn yard, the gates and the buildings' doors.
local P = {
  yard = { 0, 4 },
  meadowGate = { -27.5, -1 },   -- sheep meadow, gap in the fence at z = 0
  pastureGate = { 25, -1 },     -- cow pasture, gap in the wire fence at z = 0
  penGate = { 0, -21 },         -- pig pen, gap at z = -22
  barn = { -20, -19 },
  well = { 8, -12 },
  farmhouse = { 22, -22 },
  orchard = { 14, -42 },
}

-- The paths: each a line through these points.
local PATHS = {
  { P.yard, P.meadowGate },
  { P.yard, P.pastureGate },
  { P.yard, { 2, -8 }, P.well, P.farmhouse },
  { { 2, -8 }, P.penGate },
  { { 2, -8 }, { -8, -14 }, P.barn },
  { P.farmhouse, { 18, -34 }, P.orchard },
}

-- Mud: a patch (centre x, z, half sizes hx, hz) filled, or a puddle (x, z, radius).
local MUD_PATCHES = {
  { 0, -27, 4.6, 4.6 },         -- the pig pen, wall to wall
}
local MUD_PUDDLES = {
  { 2.5, -29, 1.8 },            -- the pigs' trough
  { -25, 22, 1.6 },             -- the sheep's trough
  { 30, 28, 1.8 },              -- the cows' trough
  { -27.5, 1.5, 1.4 },          -- trampled meadow gate
  { 25, 1.5, 1.6 },             -- trampled pasture gate
  { 0, -20, 1.5 },              -- outside the pen gate: the pigs' mud trailed out
  { 8, -14, 1.2 },              -- round the well
}

local function paintLine(a, b, radius, layer, step)
  local dx, dz = b[1] - a[1], b[2] - a[2]
  local length = math.sqrt(dx * dx + dz * dz)
  local n = math.max(1, math.ceil(length / step))
  for i = 0, n do
    local t = i / n
    terrain.paint(Vec(a[1] + dx * t, 0, a[2] + dz * t), radius, layer, 1)
  end
end

local function build()
  if not (terrain and terrain.create) then return end
  pcall(terrain.remove)
  local ok, why = terrain.create { size = FARM.size, resolution = FARM.resolution, pos = Vec(0, 0, 0), flat = true,
    rock = false, layers = FARM.layers }
  if not ok then
    print("farm.lua: no painted land, the plain green stays: " .. tostring(why))
    return
  end
  for _, path in ipairs(PATHS) do
    for i = 1, #path - 1 do paintLine(path[i], path[i + 1], FARM.path.width, FARM.path.layer, FARM.path.step) end
  end
  for _, m in ipairs(MUD_PATCHES) do
    for x = m[1] - m[3] + 0.5, m[1] + m[3], 0.8 do
      for z = m[2] - m[4] + 0.5, m[2] + m[4], 0.8 do terrain.paint(Vec(x, 0, z), 0.9, FARM.mud.layer, 1) end
    end
  end
  for _, m in ipairs(MUD_PUDDLES) do terrain.paint(Vec(m[1], 0, m[2]), m[3], FARM.mud.layer, 1) end
  if FARM.blades and terrain.blades then
    local okB, whyB = pcall(terrain.blades, FARM.blades)
    if not okB then print("farm.lua: no grass blades: " .. tostring(whyB)) end
  end
end

build()

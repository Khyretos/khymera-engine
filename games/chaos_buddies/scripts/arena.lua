-- luacheck: read globals cb (the game's own table, src/ChaosData.cpp)
-- arena.lua: the MVP field (docs/SPEC.md section 3, rows 1, 2, 7, 8).
-- An 80 x 40 m field with a base at each end. Each base is a 26 x 20 m ring
-- of 3 m walls (steel columns, a steel top beam, brick panels) round the
-- house, the build pad and the computer, with a steel gate in the front wall
-- that faces the centre (D35). Walls and house are engine breakable
-- structures, so they carry their weight and fall when their supports go
-- (docs/DECISIONS.md D5). The materials come from data/match.json
-- (base_material), so a match of wood or adamantium bases is a settings
-- change, not a code change.
--
-- What it leaves for the other scripts, in shared.cb.bases[team]:
--   structure  the breakable id of the house (what the meter counts, 95%)
--   parts      every house part {pos, size, material, kind}: footing, column, panel, beam
--              (rules.lua probes them; footings are the foundation and don't count)
--   wall       {structure, parts} of the outer wall (5%; its gate parts are kind "gate")
--   centre     the middle of the base (on the ground); part.pos is from here
--   house      the middle of the house
--   pad        {min, max, centre, stand}: the snap zone (crates.lua), and where a carrier stands
--   computer   where the computer stands (items.lua puts its button there)
--   spawn      where that team's bodies start
--   gate       the middle of the gate gap, and `out`: which way is out

local match = assert(cb.data("match"))
local frameMat = match.base_material.frame
local wallMat = match.base_material.wall

local M = audio and audio.materials() or {}
local function block(pos, size, color, material)
  return physics.box { pos = pos, size = size, color = color, material = material or M.Stone or 0, static = true }
end

-- The field: grass, and a darker strip down the middle where crates fall.
local FIELD_X, FIELD_Z = 80, 40
block(Vec(0, -0.25, 0), Vec(FIELD_X + 40, 0.5, FIELD_Z + 40), Vec(0.34, 0.5, 0.3))
block(Vec(0, 0.005, 0), Vec(14, 0.01, 14), Vec(0.42, 0.38, 0.3))

-- Sizes of a base (metres). Change them here; everything below follows.
-- Kees's drawing (2026-11-23, D35): the outer wall encloses everything; inside
-- are the house (right, toward the back), the build pad (back left) and the
-- computer (back, middle). The gate is in the front wall, left of the middle:
-- a wide steel gate (vehicles, later sliding) with a small person door in it,
-- so you leave your base without showing the inside.
local WIDTH = 26       -- along the front (gate) wall, outside of the columns
local DEPTH = 20       -- from the front wall to the back wall
local HEIGHT = 3.0     -- wall height under the top beam
local THICK = 0.3      -- wall and column thickness
local BEAM = 0.25      -- top beam height
local GATE = 6.0       -- gate gap width (column centre to column centre): a vehicle fits later
local GATE_AT = -7     -- the gate's middle along the front wall (minus = left, seen from inside)
local DOOR_W = 1.6     -- the person door in the middle of the gate (1.2 was too tight for the rival, PC batch 26)
local DOOR_H = 2.2
local LEAF = 0.12      -- gate leaf thickness
local SPACING = 4      -- columns every 4 m on the plain sides
local FOOT = 0.3       -- the footing under each column: held by the ground, not part of the 90%

-- Where things stand inside a base, in its own frame: x across (minus = left
-- seen from inside), z toward the front wall (plus = the gate side).
local HOUSE_AT = Vec(6, 0, -4)
local PAD_AT = Vec(-8, 0, -5.5)
local COMPUTER_AT = Vec(-1.5, 0, -7.5)

-- Column positions along a side `len` m long.
local function plainColumns(len, spacing)
  local t = {}
  local n = math.max(1, math.floor(len / spacing + 0.5))
  for i = 0, n do t[#t + 1] = -len / 2 + len * i / n end
  return t
end
-- The same with the gap's two columns at gapAt +- gap/2 (and none inside it).
local function gateColumns(len, spacing, gap, gapAt)
  local lo, hi = gapAt - gap / 2, gapAt + gap / 2
  local t = { lo, hi }
  for _, c in ipairs(plainColumns(len, spacing)) do
    if c < lo - 1.0 or c > hi + 1.0 then t[#t + 1] = c end
  end
  table.sort(t)
  return t
end

-- The house inside the walls: what a team has to bring down (D30).
local HOUSE = 8          -- square, outside of the columns
local HOUSE_HEIGHT = 3.6 -- a little over the outer wall, so it shows from outside
local DOOR = 2.4         -- door gap, facing the gate
local ROOF = 0.2         -- roof slab thickness (roof = true; off: 8 m brick slabs fell under their own weight)

-- A base's own frame to the world: +z (the front) points along gateDir.
local function turn(p, gateDir)
  if gateDir > 0 then return Vec(p.z, p.y, -p.x) end
  return Vec(-p.z, p.y, p.x)
end

local function turnSize(sz) return Vec(sz.z, sz.y, sz.x) end

-- A rectangle of steel columns, brick panels and a top beam, gap in the +z
-- side, in its own frame (x across, z toward the gap), then turned so +z
-- points along gateDir. o: width, depth, height, gap, gapAt, spacing,
-- leaves (true: steel gate leaves with a person door in the gap), offset
-- (where its middle sits in the base's frame), roof (true: a slab of 2 m
-- strips on the side beams).
local function rectParts(gateDir, o)
  local parts = {}
  local W, D, HEIGHT = o.width, o.depth, o.height
  local off = o.offset or Vec(0, 0, 0)
  local function add(kind, pos, size, material)
    parts[#parts + 1] = { kind = kind, pos = pos + off, size = size, material = material }
  end
  -- alongX: the side runs along x at z = fixed; else along z at x = fixed
  local function side(columns, alongX, fixed, len, gateAt)
    for i, c in ipairs(columns) do
      -- corners are shared by two sides: the x sides add them, the z sides skip them
      local corner = (i == 1 or i == #columns)
      if alongX or not corner then
        -- a short footing held by the ground (the only anchored parts), the column on it
        local f = alongX and Vec(c, FOOT / 2, fixed) or Vec(fixed, FOOT / 2, c)
        add("footing", f, Vec(THICK, FOOT, THICK), frameMat)
        local p = alongX and Vec(c, FOOT + (HEIGHT - FOOT) / 2, fixed) or Vec(fixed, FOOT + (HEIGHT - FOOT) / 2, c)
        add("column", p, Vec(THICK, HEIGHT - FOOT, THICK), frameMat)
      end
    end
    for i = 1, #columns - 1 do
      local a, b = columns[i], columns[i + 1]
      local mid, len2 = (a + b) / 2, (b - a) - THICK
      local isGate = gateAt and math.abs(mid - gateAt) < 0.01
      if not isGate then
        local p = alongX and Vec(mid, HEIGHT / 2, fixed) or Vec(fixed, HEIGHT / 2, mid)
        local s = alongX and Vec(len2, HEIGHT, THICK) or Vec(THICK, HEIGHT, len2)
        add("panel", p, s, wallMat)
      elseif o.leaves then
        -- two steel leaves from the columns in, a door between them, a strip over the door
        local leaf = (len2 - DOOR_W) / 2
        add("gate", Vec(a + THICK / 2 + leaf / 2, HEIGHT / 2, fixed), Vec(leaf, HEIGHT, LEAF), frameMat)
        add("gate", Vec(b - THICK / 2 - leaf / 2, HEIGHT / 2, fixed), Vec(leaf, HEIGHT, LEAF), frameMat)
        add("gate", Vec(mid, (DOOR_H + HEIGHT) / 2, fixed), Vec(DOOR_W, HEIGHT - DOOR_H, LEAF), frameMat)
      end
    end
    -- the top beam along the whole side (over the gap too: a lintel)
    local p = alongX and Vec(0, HEIGHT + BEAM / 2, fixed) or Vec(fixed, HEIGHT + BEAM / 2, 0)
    local s = alongX and Vec(len + THICK, BEAM, THICK) or Vec(THICK, BEAM, len - THICK)
    add("beam", p, s, frameMat)
  end
  local gapAt = o.gapAt or 0
  side(plainColumns(W, o.spacing), true, -D / 2, W, nil)                       -- back
  side(gateColumns(W, o.spacing, o.gap, gapAt), true, D / 2, W, gapAt)          -- the gap side
  side(plainColumns(D, o.spacing), false, -W / 2, D, nil)                       -- left
  side(plainColumns(D, o.spacing), false, W / 2, D, nil)                        -- right
  if o.roof then
    -- strips across, resting on the left and right top beams
    local n = math.max(1, math.floor(D / 2 + 0.5))
    for i = 1, n do
      local z = -D / 2 + (i - 0.5) * D / n
      add("roof", Vec(0, HEIGHT + BEAM + ROOF / 2, z), Vec(W + THICK, ROOF, D / n - 0.02), wallMat)
    end
  end
  for _, part in ipairs(parts) do
    local sz = part.size
    part.pos = turn(part.pos, gateDir)
    part.size = Vec(sz.z, sz.y, sz.x)
  end
  return parts
end

-- Panels break into ~0.45 m pieces, columns into 3 lengths, beams into 2 m
-- lengths, roof strips into 1 m pieces.
local CHUNK = { panel = 0.45, column = 0.9, beam = 2.0, roof = 1.0, gate = 1.0, footing = 0 }
local function build(centre, parts)
  local list = {}
  for _, p in ipairs(parts) do
    list[#list + 1] = { pos = p.pos, size = p.size, material = p.material, chunk = CHUNK[p.kind], anchor = p.kind == "footing" }
  end
  -- ground = false: only the footings are held by the world. The panels hang
  -- in the steel frame (as in the collapse recipe), so a wall can come down
  -- all the way; with the whole bottom row held, 15% would always stand.
  return assert(breakable.structure { pos = centre, parts = list, ground = false })
end

local TEAMS = {
  { id = "red", x = -30, gateDir = 1, color = Vec(0.85, 0.22, 0.2) },
  { id = "blue", x = 30, gateDir = -1, color = Vec(0.2, 0.4, 0.9) },
}

local cratesData = cb.data("crates") or {}

local function tryModel(name)
  if not models then return nil end
  local m = models.load(name)
  return m
end

shared.cb = shared.cb or {}
shared.cb.bases = {}
local signs = {}

for _, team in ipairs(TEAMS) do
  local centre = Vec(team.x, 0, 0)
  local function at(p) return centre + turn(p, team.gateDir) end
  -- The outer wall: a protective ring round everything, 5% of the meter (D30),
  -- with the steel gate and its person door in the front (D35).
  local wallParts = rectParts(team.gateDir, { width = WIDTH, depth = DEPTH, height = HEIGHT, gap = GATE, gapAt = GATE_AT,
    spacing = SPACING, leaves = true })
  local wallId = build(centre, wallParts)
  -- The house inside, right and toward the back: you spawn in it, and it is
  -- what has to come down. Its door faces the front wall.
  local houseParts = rectParts(team.gateDir, { width = HOUSE, depth = HOUSE, height = HOUSE_HEIGHT, gap = DOOR,
    spacing = 4, offset = HOUSE_AT })
  local houseId = build(centre, houseParts)

  -- The build pad, back left inside the wall (D35): 3 x 3 m with a team
  -- coloured edge.
  local padCentre = at(PAD_AT)
  block(padCentre + Vec(0, 0.05, 0), Vec(3.2, 0.1, 3.2), team.color * 0.6)
  block(padCentre + Vec(0, 0.06, 0), Vec(3.0, 0.1, 3.0), Vec(0.62, 0.62, 0.6))
  local padModel = tryModel("POLYGON_BattleRoyale/SM_Env_Concrete_Base_01")
  -- The pad zone: where a crate snaps into the stack. As big as the slab you
  -- see (the concrete model when it is there, else the 3 m block) plus
  -- pad_snap_m, so a crate let go on the slab's edge still counts (PC match
  -- 2026-11-23: one came to rest 3 m from the stack and stayed there).
  local padHalf = 1.5
  if padModel then
    models.spawn(padModel, { pos = padCentre })
    local lo, hi = models.bounds(padModel)
    padHalf = math.max(padHalf, math.min(3.0, math.max(hi.x - lo.x, hi.z - lo.z) * 0.5))
  end
  local zoneHalf = padHalf + (cratesData.pad_snap_m or 1.0)

  -- The computer at the back, between the pad and the house (POLYGON_Office
  -- SM_Prop_Computer_Setup_01 on a desk-high block; the block stands in when
  -- the pack isn't installed). It faces the front.
  local out = turn(Vec(0, 0, 1), team.gateDir)
  local compPos = at(COMPUTER_AT)
  local compYaw = math.deg(math.atan(out.x, out.z))
  block(compPos + Vec(0, 0.45, 0), Vec(1.0, 0.9, 0.6), Vec(0.3, 0.3, 0.32))
  local comp = tryModel("POLYGON_Office/SM_Prop_Computer_Setup_01")
  if comp then
    models.spawn(comp, { pos = compPos + Vec(0, 0.9, 0), yaw = compYaw })
  else
    block(compPos + Vec(0, 1.15, 0), Vec(0.6, 0.45, 0.08), Vec(0.1, 0.12, 0.14))
  end

  shared.cb.bases[team.id] = {
    team = team.id,
    color = team.color,
    structure = houseId,  -- the house: the meter and the rival's C4 aim at it
    parts = houseParts,
    wall = { structure = wallId, parts = wallParts },
    centre = centre,
    house = at(HOUSE_AT),  -- the house's middle
    pad = { min = padCentre + Vec(-zoneHalf, 0, -zoneHalf), max = padCentre + Vec(zoneHalf, 3.5, zoneHalf), centre = padCentre,
            stand = at(PAD_AT + Vec(0, 0, 2.6)) }, -- where a carrier stands to put a crate on it (the open side)
    computer = compPos,
    spawn = at(HOUSE_AT + Vec(-1.5, 0.1, -1.5)), -- inside the house
    gate = { pos = at(Vec(GATE_AT, 0, DEPTH / 2)), out = out },
    -- the person door in the gate (door.lua opens and closes it): its middle
    -- when shut, its size in the world, and which way it slides open
    door = { pos = at(Vec(GATE_AT, DOOR_H / 2, DEPTH / 2)), size = turnSize(Vec(DOOR_W - 0.04, DOOR_H, LEAF)),
             slide = turn(Vec(1, 0, 0), team.gateDir), width = DOOR_W },
  }
  if sign then
    signs[#signs + 1] = sign.add { pos = at(HOUSE_AT) + Vec(0, HOUSE_HEIGHT + 1.6, 0), title = team.id == "red" and "Red base" or "Blue base",
      text = string.format("%s frame, %s walls", frameMat, wallMat), reach = 60 }
  end
end

-- ---------------------------------------------------------------- a ray at the walls
-- shared.cb.rayParts(from, dir, maxDist) -> {pos, normal, part, team} or nil:
-- the first standing house or wall part a ray meets, from the parts' boxes.
-- The C4 aim and flight use it with physics.raycast (PC batch 27: a thrown
-- C4 aimed at the house went through to the far outer wall). A part counts as
-- gone once a ray across its middle finds nothing there (checked every 2 s).
local standing = {} -- {lo, hi, part, team}
local TALL = { panel = true, column = true, beam = true, gate = true }
for team, b in pairs(shared.cb.bases) do
  for _, list in ipairs({ b.parts, b.wall.parts }) do
    for _, part in ipairs(list) do
      if TALL[part.kind] then
        local at, h = b.centre + part.pos, part.size * 0.5
        standing[#standing + 1] = { lo = at - h, hi = at + h, at = at, size = part.size, part = part, team = team }
      end
    end
  end
end
timer.Create("cb.arena.gone", 2, 0, function()
  for _, s in ipairs(standing) do
    if not s.gone then
      local sz = s.size
      local across = sz.x < sz.z and Vec(1, 0, 0) or Vec(0, 0, 1)
      local half = (sz.x < sz.z and sz.x or sz.z) * 0.5 + 0.3
      local y = math.min(s.hi.y - 0.1, math.max(s.lo.y + 0.1, 1.0))
      if not physics.raycast(Vec(s.at.x, y, s.at.z) - across * half, across, half * 2) then s.gone = true end
    end
  end
end)
shared.cb.partGone = function(part)
  for _, s in ipairs(standing) do if s.part == part then return s.gone == true end end
  return false
end
shared.cb.rayParts = function(from, dir, maxDist)
  local best, bestT, bestN, bestS = nil, maxDist or 1e9, nil, nil
  for _, s in ipairs(standing) do
    if not s.gone then
      -- slab test against the box
      local tmin, tmax, n = 0, bestT, nil
      local ok = true
      for _, ax in ipairs({ "x", "y", "z" }) do
        local o, d, lo, hi = from[ax], dir[ax], s.lo[ax], s.hi[ax]
        if math.abs(d) < 1e-8 then
          if o < lo or o > hi then ok = false break end
        else
          local t1, t2 = (lo - o) / d, (hi - o) / d
          local sign = -1
          if t1 > t2 then t1, t2, sign = t2, t1, 1 end
          if t1 > tmin then
            tmin = t1
            n = Vec(ax == "x" and sign or 0, ax == "y" and sign or 0, ax == "z" and sign or 0)
          end
          if t2 < tmax then tmax = t2 end
          if tmin > tmax then ok = false break end
        end
      end
      if ok and n and tmin < bestT then best, bestT, bestN, bestS = true, tmin, n, s end
    end
  end
  if not best then return nil end
  return { pos = from + dir * bestT, normal = bestN, part = bestS.part, team = bestS.team, distance = bestT }
end

-- The player is on the red team for the MVP (the rival AI is blue, D15).
if player and player.teleport then player.teleport(shared.cb.bases.red.spawn, shared.cb.bases.red.gate.out) end -- facing the gate

print(string.format("arena: two bases (%s frame, %s walls), %d wall parts each", frameMat, wallMat, #shared.cb.bases.red.parts))

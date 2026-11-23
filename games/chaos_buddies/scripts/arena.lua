-- luacheck: read globals cb (the game's own table, src/ChaosData.cpp)
-- arena.lua: the MVP field (docs/SPEC.md section 3, rows 1, 2, 7, 8).
-- An 80 x 40 m field with a base at each end. Each base is a 16 x 16 m
-- square of 3 m walls: steel columns and a steel top beam, brick panels
-- between them, one gate gap facing the centre. The walls are one engine
-- breakable structure per base, so they carry their weight and fall when
-- their supports go (docs/DECISIONS.md D5). The materials come from
-- data/match.json (base_material), so a match of wood or adamantium bases
-- is a settings change, not a code change.
--
-- What it leaves for the other scripts, in shared.cb.bases[team]:
--   structure  the breakable id of the walls
--   parts      every wall part {pos, size, material, kind}: footing, column, panel, beam
--              (rules.lua probes them; footings are the foundation and don't count)
--   centre     the middle of the base (on the ground)
--   pad        {min, max}: the build pad's box (crates.lua counts crates in it)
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
local SIDE = 16        -- square, outside of the columns
local HEIGHT = 3.0     -- wall height under the top beam
local THICK = 0.3      -- wall and column thickness
local BEAM = 0.25      -- top beam height
local GATE = 3.2       -- gate gap width (column centre to column centre)
local SPACING = 4      -- columns every 4 m on the plain sides
local FOOT = 0.3       -- the footing under each column: held by the ground, not part of the 90%

-- Column positions along one side, from -SIDE/2 to SIDE/2.
local function plainColumns()
  local t = {}
  for x = -SIDE / 2, SIDE / 2 + 0.01, SPACING do t[#t + 1] = x end
  return t
end
local function gateColumns()
  -- two panels each side of the gate: -8, -4.8, -1.6 | gate | 1.6, 4.8, 8
  local h = GATE / 2
  return { -SIDE / 2, -(SIDE / 2 + h) / 2, -h, h, (SIDE / 2 + h) / 2, SIDE / 2 }
end

-- One base: its wall parts in the base's own frame (x along the gate side
-- axis, z towards the gate), then turned to face the centre.
local function baseParts(gateDir)
  local parts = {}
  local function add(kind, pos, size, material)
    parts[#parts + 1] = { kind = kind, pos = pos, size = size, material = material }
  end
  -- side: "s" (z = -SIDE/2, the back), "n" (z = +SIDE/2, the gate side), "w", "e"
  local function side(columns, alongX, fixed, gateAt)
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
      local mid, len = (a + b) / 2, (b - a) - THICK
      local isGate = gateAt and math.abs(mid) < 0.01
      if not isGate then
        local p = alongX and Vec(mid, HEIGHT / 2, fixed) or Vec(fixed, HEIGHT / 2, mid)
        local s = alongX and Vec(len, HEIGHT, THICK) or Vec(THICK, HEIGHT, len)
        add("panel", p, s, wallMat)
      end
    end
    -- the top beam along the whole side (over the gate too: a lintel)
    local p = alongX and Vec(0, HEIGHT + BEAM / 2, fixed) or Vec(fixed, HEIGHT + BEAM / 2, 0)
    local s = alongX and Vec(SIDE + THICK, BEAM, THICK) or Vec(THICK, BEAM, SIDE - THICK)
    add("beam", p, s, frameMat)
  end
  side(plainColumns(), true, -SIDE / 2, false)  -- back
  side(gateColumns(), true, SIDE / 2, true)     -- gate side
  side(plainColumns(), false, -SIDE / 2, false) -- left
  side(plainColumns(), false, SIDE / 2, false)  -- right
  -- turn: the base frame's +z (gate side) points along gateDir (+x or -x in the world)
  for _, part in ipairs(parts) do
    local p, s = part.pos, part.size
    if gateDir > 0 then
      part.pos = Vec(p.z, p.y, -p.x); part.size = Vec(s.z, s.y, s.x)
    else
      part.pos = Vec(-p.z, p.y, p.x); part.size = Vec(s.z, s.y, s.x)
    end
  end
  return parts
end

local TEAMS = {
  { id = "red", x = -30, gateDir = 1, color = Vec(0.85, 0.22, 0.2) },
  { id = "blue", x = 30, gateDir = -1, color = Vec(0.2, 0.4, 0.9) },
}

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
  local parts = baseParts(team.gateDir)
  local list = {}
  for _, p in ipairs(parts) do
    -- Panels break into ~0.45 m pieces, columns into 3 lengths, beams into 2 m lengths.
    local chunk = ({ panel = 0.45, column = 0.9, beam = 2.0, footing = 0 })[p.kind]
    list[#list + 1] = { pos = p.pos, size = p.size, material = p.material, chunk = chunk, anchor = p.kind == "footing" }
  end
  -- ground = false: only the footings are held by the world. The panels hang
  -- in the steel frame (as in the collapse recipe), so a wall can come down
  -- all the way; with the whole bottom row held, 15% would always stand.
  local id = assert(breakable.structure { pos = centre, parts = list, ground = false })

  -- The build pad: 2 x 2 m, at the back of the base, team coloured edge.
  local back = Vec(-team.gateDir * 4.5, 0, 0)
  local padCentre = centre + back
  block(padCentre + Vec(0, 0.05, 0), Vec(2.2, 0.1, 2.2), team.color * 0.6)
  block(padCentre + Vec(0, 0.06, 0), Vec(2.0, 0.1, 2.0), Vec(0.62, 0.62, 0.6))
  local padModel = tryModel("SM_Env_Concrete_Base_01")
  if padModel then models.spawn(padModel, { pos = padCentre }) end

  -- The computer beside the pad (POLYGON_Office SM_Prop_Computer_Setup_01 on a
  -- desk-high block; the block stands in when the pack isn't installed).
  local compPos = padCentre + Vec(0, 0, 2.2)
  block(compPos + Vec(0, 0.45, 0), Vec(1.0, 0.9, 0.6), Vec(0.3, 0.3, 0.32))
  local comp = tryModel("SM_Prop_Computer_Setup_01")
  if comp then
    models.spawn(comp, { pos = compPos + Vec(0, 0.9, 0), yaw = team.gateDir > 0 and 90 or -90 })
  else
    block(compPos + Vec(0, 1.15, 0), Vec(0.6, 0.45, 0.08), Vec(0.1, 0.12, 0.14))
  end

  shared.cb.bases[team.id] = {
    team = team.id,
    color = team.color,
    structure = id,
    parts = parts,
    centre = centre,
    pad = { min = padCentre + Vec(-1, 0, -1), max = padCentre + Vec(1, 2.2, 1), centre = padCentre },
    computer = compPos,
    spawn = centre + Vec(-team.gateDir * 1.5, 0.1, -4),
    gate = { pos = centre + Vec(team.gateDir * SIDE / 2, 0, 0), out = Vec(team.gateDir, 0, 0) },
  }
  if sign then
    signs[#signs + 1] = sign.add { pos = centre + Vec(0, HEIGHT + 1.2, 0), title = team.id == "red" and "Red base" or "Blue base",
      text = string.format("%s frame, %s walls", frameMat, wallMat), reach = 60 }
  end
end

-- The player is on the red team for the MVP (the rival AI is blue, D15).
if player and player.teleport then player.teleport(shared.cb.bases.red.spawn, shared.cb.bases.red.gate.out) end -- facing the gate

print(string.format("arena: two bases (%s frame, %s walls), %d wall parts each", frameMat, wallMat, #shared.cb.bases.red.parts))

-- game.lua: the job site of the first day (docs/SPEC.md M1, docs/DECISIONS.md D-21).
--
-- You start on the pavement, looking at the plot. From there:
--   straight ahead  the wooden hut's plot (the hut itself is scripts/hut.lua, step M2)
--   on your left    the base: the portable office, with the ute parked beside it
--   on your right   the container (the skip): drop pieces in, get paid (step M5)
--   in between      the foreman's spot (step M8)
-- The street runs behind you. Axes: -Z is "ahead" from the start, -X is "left".
--
-- Every model comes from shared.assets (scripts/00_assets.lua, docs/ASSETS.md). On a machine
-- without the Synty packs (the cloud), a plain box of the same size stands in, so the site
-- still works and the log says which model was missing.
-- Edit and save while the game runs: it reloads and rebuilds the site.

local A = shared.assets
local M = audio and audio.materials() or {}

-- Where things stand. Change a number here to move it; everything else follows.
local SITE = {
  start = Vec(0, 0, 11),         -- on the pavement at the gate, facing -Z
  plot = { min = Vec(-15, 0, -13), max = Vec(15, 0, 6) }, -- inside the fence
  gate = 6,                      -- metres of open fence in the middle of the front
  hut = Vec(0, 0, -5),           -- the middle of the hut's floor (scripts/hut.lua builds there)
  hutSize = Vec(4, 0, 3),        -- its footprint, for the slab it stands on
  base = Vec(-10, 0, -2),        -- the portable office
  ute = Vec(-13, 0, 2.6),        -- the ute beside it, nose to the street (6.4 m long: clear of the fence)
  skip = Vec(9, 0, -1),          -- the container
  foreman = Vec(-2.5, 0, 1.5),   -- where the foreman waits
}
shared.site = SITE -- the other scripts (hut, foreman, skip) read the layout from here

local missing = {}

-- A static box: part of the level. `size` is the full size in metres.
local function block(pos, size, color, material, visible)
  return physics.box { pos = pos, size = size, color = color, material = material or M.Stone or 0, static = true,
    visible = visible ~= false }
end

-- Places a Synty model by its name in docs/ASSETS.md, standing on the ground at `pos`, turned
-- `yaw` degrees (0, 90, 180 or 270: the collision box turns with it). `solid`: you can't walk
-- through it (a box round its bounds). Without the pack: a box of `stand` size in `color`.
local function place(name, pos, yaw, opts)
  opts = opts or {}
  yaw = yaw or 0
  local path = A.path(name, opts.pack)
  local model = path and models.load(path)
  local lo, hi
  if model then
    lo, hi = models.bounds(model)
  end
  local quarter = math.floor((yaw % 360) / 90 + 0.5) % 4
  if model and lo and hi then
    local size = hi - lo
    local mid = (lo + hi) * 0.5
    -- the model's middle after the yaw turn (quarter turns only)
    local mx, mz = mid.x, mid.z
    if quarter == 1 then mx, mz = mid.z, -mid.x
    elseif quarter == 2 then mx, mz = -mid.x, -mid.z
    elseif quarter == 3 then mx, mz = -mid.z, mid.x end
    local at = Vec(pos.x, pos.y - lo.y, pos.z) -- stand it on the ground
    local inst = models.spawn(model, { pos = at, yaw = yaw, group = opts.group or "site" })
    -- Parts Unity's prefab puts on but the model file leaves out (the wheelbarrow's wheel): each
    -- {name, offset} at that offset in the model's own space, turned with it.
    for _, extra in ipairs(opts.extras or {}) do
      local epath = A.path(extra[1], opts.pack)
      local em = epath and models.load(epath)
      if em then
        local o = extra[2]
        local ox, oz = o.x, o.z
        if quarter == 1 then ox, oz = o.z, -o.x
        elseif quarter == 2 then ox, oz = -o.x, -o.z
        elseif quarter == 3 then ox, oz = -o.z, o.x end
        models.spawn(em, { pos = Vec(at.x + ox, at.y + o.y, at.z + oz), yaw = yaw, group = opts.group or "site" })
      end
    end
    if opts.solid ~= false then
      local sx, sz = size.x, size.z
      if quarter % 2 == 1 then sx, sz = sz, sx end
      block(Vec(at.x + mx, at.y + mid.y, at.z + mz), Vec(sx, size.y, sz), nil, opts.material, false)
    end
    return inst, size
  end
  -- stand-in: the pack isn't on this machine
  if not missing[name] then
    missing[name] = true
    missing[#missing + 1] = name
  end
  local s = opts.stand or Vec(1, 1, 1)
  local sx, sz = s.x, s.z
  if quarter % 2 == 1 then sx, sz = sz, sx end
  block(Vec(pos.x, pos.y + s.y / 2, pos.z), Vec(sx, s.y, sz), opts.color or Vec(0.6, 0.6, 0.6), opts.material,
    true)
  return nil, s
end

-- The ground: a street, the pavement, the packed earth of the plot, grass round it. All level
-- (Kees 2026-11-23: no step between pavement and grass unless a kerb is meant; a 5 cm step showed
-- foot IK bug 218-34): each surface sits 4 mm over the one under it, only so they don't flicker.
local function ground(centre, size, top, color, material)
  block(Vec(centre.x, top - 0.25, centre.z), Vec(size.x, 0.5, size.z), color, material)
end
ground(Vec(0, 0, 0), Vec(120, 0, 120), 0.000, Vec(0.36, 0.45, 0.30), M.Grass or M.Stone)            -- grass
ground(Vec(0, 0, 16.5), Vec(120, 0, 7), 0.004, Vec(0.22, 0.22, 0.24), M.Stone)                       -- street
ground(Vec(0, 0, 11), Vec(120, 0, 3), 0.004, Vec(0.62, 0.61, 0.58), M.Stone)                         -- pavement
ground(Vec(0, 0, 12.75), Vec(120, 0, 0.5), 0.004, Vec(0.72, 0.72, 0.70), M.Stone)                    -- kerb stones, flush
local p = SITE.plot
ground(Vec((p.min.x + p.max.x) / 2, 0, (p.min.z + p.max.z) / 2), Vec(p.max.x - p.min.x, 0, p.max.z - p.min.z), 0.004,
  Vec(0.45, 0.38, 0.30), M.Dirt or M.Stone)                                                          -- the plot's earth
-- the concrete slab the hut stands on, flush with the ground too (M2 builds the hut on it)
ground(Vec(SITE.hut.x, 0, SITE.hut.z), Vec(SITE.hutSize.x + 0.6, 0, SITE.hutSize.z + 0.6), 0.008,
  Vec(0.58, 0.57, 0.55), M.Concrete or M.Stone)

-- The wire fence round the plot, open at the front for the gate. Panels are placed every
-- `step` metres along each side (the Synty panel's own width when the pack is there).
local fencePath = A.path("SM_Prop_Fence_Wire_01")
local fenceModel = fencePath and models.load(fencePath)
local step = 3
if fenceModel then
  local lo, hi = models.bounds(fenceModel)
  if lo and hi and hi.x - lo.x > 0.5 then step = hi.x - lo.x end
end
local function fenceLine(from, to, gapMid, gapWidth)
  local d = to - from
  local len = d:length()
  local dir = d / len
  local yaw = (math.abs(dir.x) > 0.5) and 0 or 90
  local n = math.floor(len / step + 0.5)
  for i = 0, n - 1 do
    local c = from + dir * ((i + 0.5) * len / n)
    local skipThis = gapMid and (c - gapMid):length() < gapWidth / 2
    if not skipThis then
      place("SM_Prop_Fence_Wire_01", c, yaw, { stand = Vec(step, 2, 0.1), color = Vec(0.55, 0.57, 0.6) })
    end
  end
end
local y = 0
fenceLine(Vec(p.min.x, y, p.min.z), Vec(p.max.x, y, p.min.z))                                       -- back
fenceLine(Vec(p.min.x, y, p.min.z), Vec(p.min.x, y, p.max.z))                                       -- left side
fenceLine(Vec(p.max.x, y, p.min.z), Vec(p.max.x, y, p.max.z))                                       -- right side
fenceLine(Vec(p.min.x, y, p.max.z), Vec(p.max.x, y, p.max.z), Vec(0, y, p.max.z), SITE.gate)        -- front, gate open

-- The base on the left, its door toward the hut; the ute beside it.
place("SM_Bld_Portable_Office_01", SITE.base, 90, { stand = Vec(6, 2.8, 2.6), color = Vec(0.85, 0.85, 0.8) })
-- The pickup's length runs along its +x (the PC, batch 25): 270 turns its nose to the street (+z).
place("SK_Veh_Pickup_01", SITE.ute, 270, { stand = Vec(5.2, 1.8, 2), color = Vec(0.8, 0.2, 0.15), material = M.Metal })

-- The container on the right.
-- SM_Prop_Skip_01 is a small wheelie bin (the PC, batch 25); the big one is the skip.
place("SM_Prop_Skip_Large_01", SITE.skip, 90, { stand = Vec(3.6, 1.4, 1.8), color = Vec(0.95, 0.65, 0.1), material = M.Metal })

-- Site dressing: cones at the gate, a sign, pallets and planks by the base, floodlights, the
-- wheelbarrow (a cart you push from P2), the portaloo in the far corner.
place("SM_Prop_Cone_01", Vec(-SITE.gate / 2 - 0.6, 0, p.max.z + 0.8), 0, { stand = Vec(0.4, 0.7, 0.4), color = Vec(1, 0.45, 0.1), solid = false })
place("SM_Prop_Cone_01", Vec(SITE.gate / 2 + 0.6, 0, p.max.z + 0.8), 0, { stand = Vec(0.4, 0.7, 0.4), color = Vec(1, 0.45, 0.1), solid = false })
place("SM_Prop_Sign_01", Vec(SITE.gate / 2 + 2, 0, p.max.z + 0.3), 180, { stand = Vec(0.8, 1.6, 0.1), color = Vec(0.95, 0.85, 0.2) })
place("SM_Prop_Pallet_01", Vec(-6.5, 0, -7), 0, { stand = Vec(1.2, 0.15, 1.0), color = Vec(0.6, 0.45, 0.3), material = M.Wood })
place("SM_Prop_Plank_Stack_01", Vec(-6.5, 0, -9.5), 0, { stand = Vec(3, 0.5, 1), color = Vec(0.7, 0.55, 0.35), material = M.Wood })
place("SM_Prop_Floodlights_01", Vec(-13, 0, -11), 0, { stand = Vec(0.8, 3, 0.8), color = Vec(0.3, 0.3, 0.3) })
place("SM_Prop_Floodlights_01", Vec(13, 0, -11), 0, { stand = Vec(0.8, 3, 0.8), color = Vec(0.3, 0.3, 0.3) })
-- The wheel is its own model in the pack (SM_Prop_Wheelbarrow_Wheel_01, Kees 2026-11-23: "no wheel").
place("SM_Prop_Wheelbarrow_01", Vec(6, 0, 2.5), 270, { stand = Vec(0.7, 0.8, 1.5), color = Vec(0.2, 0.5, 0.25), material = M.Metal,
  extras = { { "SM_Prop_Wheelbarrow_Wheel_01", Vec(0, 0.19, -0.03) } } })
place("SM_Prop_Portaloo_01", Vec(12.5, 0, -10.5), 270, { stand = Vec(1.2, 2.4, 1.2), color = Vec(0.2, 0.45, 0.8) })

-- The foreman's spot (step M8 puts him there); a clipboard-sized marker until then.
place("SM_Item_Clipboard_01", SITE.foreman, 0, { stand = Vec(0.3, 0.02, 0.4), color = Vec(0.9, 0.9, 0.9), solid = false })

if #missing > 0 then
  print(("game.lua: %d Synty model(s) not on this machine, boxes stand in: %s"):format(#missing,
    table.concat(missing, ", ")))
end

hook.Add("Init", "game.start", function()
  if player and player.teleport then player.teleport(SITE.start, Vec(0, 0, -1)) end
  print("Kreative Destruction: the wooden hut is ahead, the base on your left, the container on your right.")
end)

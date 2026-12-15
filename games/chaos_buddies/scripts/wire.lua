-- luacheck: read globals cb (the game's own table, src/ChaosData.cpp)
-- wire.lua: the barbed wire on the outer walls' tops (Kees 2026-11-24).
--
-- Walls can't be run up (PlayerModule turns the engine's wall climb off), but a crate stack or a jump off a wall run can still get your hands
-- on top. Holding on next to the wire (hanging, climbing up, vaulting over,
-- running up the wall) hurts: data/match.json barbed_wire.damage per touch,
-- at most one touch a second, and the hurt hand lets go, so you fall back.
-- Breaching with C4 is the way in; a wire piece is gone when its wall is.
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)

local okWalls, WIRE_LAYER = pcall(physics.layer, "Walls") -- the camera fade fades only this layer (G117)
if not okWalls or WIRE_LAYER == 0 then WIRE_LAYER = nil end
local match = assert(shared.cb.file("match"))
local WIRE = match.barbed_wire or {}
local DAMAGE = WIRE.damage or 2
local K = tune.table("wire", { -- Inspector > Game settings > Barbed wire (Kees 2026-12-06 editor-first)
  REACH = 0.9, -- m from the coil, sideways, that the hands can be
  BELOW = 2.7, -- m the feet can be under the coil's bottom (hanging: about 2.05 + the beam)
  COOLDOWN = 1.0, -- s between two touches
  EDGE = 0.4, -- m: an edge held this far under the wire's bottom is the wall's top
}, "Barbed wire")

shared.cb = shared.cb or {}
local wires = shared.cb.wires
if not (wires and shared.cb.each) then
  print("wire.lua: no wire (arena.lua or _people.lua failed?)")
  return
end
if shared.cb.perfOff and shared.cb.perfOff("wire") then return end -- (KHY_OPTION_PERFOFF=wire: _mapgen.lua)
local last = {}
-- (G849, phone 97edafbf0: every fixed step went through every wire piece for every person, 0.46 ms) the lowest wire's
-- bottom: a person whose feet are further under it than the hands or the feet can reach skips the pieces
local lowest = math.huge
for _, w in ipairs(wires) do lowest = math.min(lowest, w.lo.y) end

-- The hands hold an edge at `edge` (world y): at the wall's top (just under
-- the wire) or higher, and the body is next to a piece still standing. A
-- crate step against the wall is lower: climbing it is fine.
local function touching(pos, edge)
  if pos.y <= lowest - K.BELOW or edge <= lowest - K.EDGE then return nil end
  for _, w in ipairs(wires) do
    if not w.gone and edge > w.lo.y - K.EDGE and pos.y > w.lo.y - K.BELOW and pos.y < w.hi.y + 0.5 then
      local dx = math.max(w.lo.x - pos.x, 0, pos.x - w.hi.x)
      local dz = math.max(w.lo.z - pos.z, 0, pos.z - w.hi.z)
      if dx * dx + dz * dz < K.REACH * K.REACH then return w end
    end
  end
end

-- Feet up in the coils (got on top some other way: rubble, a blast, a
-- crate stack against a broken bit): that hurts too, once a second.
local function standing(pos)
  if pos.y <= lowest - 0.6 then return nil end
  for _, w in ipairs(wires) do
    if not w.gone and pos.y > w.lo.y - 0.6 and pos.y < w.hi.y + 0.3 then
      local dx = math.max(w.lo.x - pos.x, 0, pos.x - w.hi.x)
      local dz = math.max(w.lo.z - pos.z, 0, pos.z - w.hi.z)
      if dx * dx + dz * dz < 0.5 * 0.5 then return w end
    end
  end
end

hook.Add("Tick", "cb.wire", function()
  shared.cb.each(function(person)
    local g, edge = nil, 0
    if person.grip then g, edge = person.grip() end
    local w
    if g then
      w = touching(person.pos(), edge or 0)
    else
      w = standing(person.pos())
      g = "standing in it"
    end
    if not w then return end
    if person.loseGrip then person.loseGrip() end
    local now = khy.time()
    if now - (last[person.id] or -10) < K.COOLDOWN then return end
    last[person.id] = now
    if shared.cb.hurt then shared.cb.hurt(person.id, DAMAGE, "barbed wire") end
    print(string.format("wire: %s touched the %s wire while %s; lost grip, %d damage", person.id, w.team, g, DAMAGE))
  end)
end)

-- What you see (Kees 2026-11-25: "I'm missing the barbed wire"): coils of
-- wire with barbs on every wall top, models/barbed_wire_coil.obj (our own
-- mesh, tools/make_wire_coil.py), 1 m each, laid end to end along each
-- wire piece's top strand. A coil goes when its piece is gone (arena.lua
-- checks every 2 s), so a breach has no wire floating over it.
local coilModel = models and models.load("models/barbed_wire_coil.obj") or nil
local coils = {} -- {w, insts}
if coilModel then
  -- the pieces' centres in 0.1 cells: "is another long strand right above this one" looks at 9 cells, not at every piece
  -- (with 8 bases the all-against-all pass went past the script's 20 million instruction limit)
  local cell = {}
  local function cellKey(ix, iz) return ix * 100003 + iz end
  for _, o in ipairs(wires) do
    local os = o.hi - o.lo
    if math.max(os.x, os.z) > 0.5 then
      local ix, iz = math.floor((o.lo.x + o.hi.x) * 10 + 0.5), math.floor((o.lo.z + o.hi.z) * 10 + 0.5)
      local k = cellKey(ix, iz)
      cell[k] = cell[k] or {}
      cell[k][#cell[k] + 1] = o
    end
  end
  for _, w in ipairs(wires) do
    local size = w.hi - w.lo
    local along = math.max(size.x, size.z)
    -- the long strands only, the upper one of each pair (one row of coils)
    if along > 0.5 and math.min(size.x, size.z) < 0.1 and w.hi.y > w.lo.y + 0.01 then
      local top = true
      local wx, wz = math.floor((w.lo.x + w.hi.x) * 10 + 0.5), math.floor((w.lo.z + w.hi.z) * 10 + 0.5)
      for dx = -1, 1 do
        for dz = -1, 1 do
          for _, o in ipairs(cell[cellKey(wx + dx, wz + dz)] or {}) do
            if o ~= w and o.lo.y > w.lo.y + 0.05
              and math.abs((o.lo.x + o.hi.x) - (w.lo.x + w.hi.x)) < 0.05
              and math.abs((o.lo.z + o.hi.z) - (w.lo.z + w.hi.z)) < 0.05 then top = false end
          end
        end
      end
      if top then
        local alongX = size.x >= size.z
        local n = math.max(1, math.floor(along + 0.5))
        local scaleLen = along / n
        local c = { w = w, insts = {} }
        local floor = w.lo.y - (WIRE.height_m or 0.35) + 0.02 -- the wall's top, under the strands
        for k = 1, n do
          local t = (k - 0.5) / n
          local pos = alongX and Vec(w.lo.x + size.x * t, floor, (w.lo.z + w.hi.z) / 2)
            or Vec((w.lo.x + w.hi.x) / 2, floor, w.lo.z + size.z * t)
          -- the coil model runs along x; turned 90 degrees for a wall along z
          -- on the Walls layer: the wire is part of the wall, so it fades with it when the camera looks through
          -- (cloud n106 film 7 Dec: the camera behind the wall looked through a solid coil)
          local inst = models.spawn(coilModel, { pos = pos, yaw = alongX and 0 or 90, scale = scaleLen, layers = WIRE_LAYER })
          if inst then c.insts[#c.insts + 1] = inst end
        end
        coils[#coils + 1] = c
      end
    end
  end
  timer.Create("cb.wire.coils", 2, 0, function()
    for _, c in ipairs(coils) do
      if c.w.gone and #c.insts > 0 then
        for _, inst in ipairs(c.insts) do models.remove(inst) end
        c.insts = {}
      end
    end
  end)
else
  print("wire.lua: models/barbed_wire_coil.obj did not load; the wire shows as posts and strands only")
end

print(string.format("wire: %d pieces on the outer walls (%d rows of coils), %g damage a touch", #wires, #coils, DAMAGE))

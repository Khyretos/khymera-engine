-- luacheck: read globals cb (the game's own table, src/ChaosData.cpp)
-- wire.lua: the barbed wire on the outer walls' tops (Kees 2026-11-24).
--
-- Walls are just too tall to run up (4.5 m; the engine's wall climb reaches
-- 4.3 m), but a crate stack or a jump off a wall run can still get your hands
-- on top. Holding on next to the wire (hanging, climbing up, vaulting over,
-- running up the wall) hurts: data/match.json barbed_wire.damage per touch,
-- at most one touch a second, and the hurt hand lets go, so you fall back.
-- Breaching with C4 is the way in; a wire piece is gone when its wall is.

local match = assert(cb.data("match"))
local WIRE = match.barbed_wire or {}
local DAMAGE = WIRE.damage or 2
local REACH = 0.9     -- m from the coil, sideways, that the hands can be
local BELOW = 2.7     -- m the feet can be under the coil's bottom (hanging: about 2.05 + the beam)
local COOLDOWN = 1.0  -- s between two touches
local EDGE = 0.4      -- m: an edge held this far under the wire's bottom is the wall's top

shared.cb = shared.cb or {}
local wires = shared.cb.wires
if not (wires and shared.cb.each) then
  print("wire.lua: no wire (arena.lua or _people.lua failed?)")
  return
end
local last = {}

-- The hands hold an edge at `edge` (world y): at the wall's top (just under
-- the wire) or higher, and the body is next to a piece still standing. A
-- crate step against the wall is lower: climbing it is fine.
local function touching(pos, edge)
  for _, w in ipairs(wires) do
    if not w.gone and edge > w.lo.y - EDGE and pos.y > w.lo.y - BELOW and pos.y < w.hi.y + 0.5 then
      local dx = math.max(w.lo.x - pos.x, 0, pos.x - w.hi.x)
      local dz = math.max(w.lo.z - pos.z, 0, pos.z - w.hi.z)
      if dx * dx + dz * dz < REACH * REACH then return w end
    end
  end
end

hook.Add("Tick", "cb.wire", function()
  shared.cb.each(function(person)
    local g, edge = nil, 0
    if person.grip then g, edge = person.grip() end
    if not g then return end
    local w = touching(person.pos(), edge or 0)
    if not w then return end
    person.loseGrip()
    local now = kke.time()
    if now - (last[person.id] or -10) < COOLDOWN then return end
    last[person.id] = now
    if shared.cb.hurt then shared.cb.hurt(person.id, DAMAGE, "barbed wire") end
    print(string.format("wire: %s touched the %s wire while %s; lost grip, %d damage", person.id, w.team, g, DAMAGE))
  end)
end)

print(string.format("wire: %d pieces on the outer walls, %g damage a touch", #wires, DAMAGE))

-- hut.lua: the wooden hut of the first day (docs/SPEC.md M2, docs/DECISIONS.md D-26, D-34).
--
-- One breakable structure of wooden boxes standing on the slab game.lua laid: four plank walls
-- (a door in the front, a window in each side), corner posts, roof beams and a plank roof, plus
-- one steel ridge beam you can't break with a hammer (D-34). It carries its own weight: knock out
-- the walls under the roof and the roof comes down. Wood splits along its grain (the walls'
-- planks stand upright, grain "y"; the roof planks run across, grain "x"), with real fracture on:
-- a hammer blow cuts long splinters out round the hit, not the same pieces every time.
--
-- Everything is measured from the middle of the hut's floor. Change HUT and save: it rebuilds.

if not breakable or not breakable.structure then
  print("hut.lua: no breakable.structure in this build")
  return
end

local site = shared.site or { hut = Vec(0, 0, -5) }

local HUT = {
  width = 4.0,      -- x, metres
  depth = 3.0,      -- z
  height = 2.4,     -- walls
  wall = 0.1,       -- plank wall thickness
  post = 0.12,      -- corner posts
  plank = 0.3,      -- the size the planks break into (metres): smaller = more, smaller pieces
  door = { width = 0.9, height = 2.0 },
  window = { width = 0.9, height = 0.8, sill = 1.0 },
  roof = { overhang = 0.25, thick = 0.06, beam = 0.12 },
  floor = 0.008,    -- the slab's top (game.lua): flush with the ground, no step at the door
}

local parts = {}
local function part(pos, size, material, chunk, grain, extra)
  local p = { pos = pos, size = size, material = material, chunk = chunk or 0, grain = grain or "y" }
  if extra then for k, v in pairs(extra) do p[k] = v end end
  parts[#parts + 1] = p
end

local W, D, H, t = HUT.width, HUT.depth, HUT.height, HUT.wall
local y0 = HUT.floor
local hx, hz = W / 2, D / 2

-- A wall along x at z, from x0 to x1, with an optional hole {x0, x1, y0, y1}: the wall is cut
-- into the boxes round the hole (left, right, under, over).
local function wallX(z, x0, x1, hole)
  local function box(ax, bx, ay, by)
    if bx - ax > 0.05 and by - ay > 0.05 then
      part(Vec((ax + bx) / 2, y0 + (ay + by) / 2, z), Vec(bx - ax, by - ay, t), "wood", HUT.plank, "y")
    end
  end
  if not hole then return box(x0, x1, 0, H) end
  box(x0, hole[1], 0, H)
  box(hole[2], x1, 0, H)
  box(hole[1], hole[2], 0, hole[3])
  box(hole[1], hole[2], hole[4], H)
end
local function wallZ(x, z0, z1, hole)
  local function box(az, bz, ay, by)
    if bz - az > 0.05 and by - ay > 0.05 then
      part(Vec(x, y0 + (ay + by) / 2, (az + bz) / 2), Vec(t, by - ay, bz - az), "wood", HUT.plank, "y")
    end
  end
  if not hole then return box(z0, z1, 0, H) end
  box(z0, hole[1], 0, H)
  box(hole[2], z1, 0, H)
  box(hole[1], hole[2], 0, hole[3])
  box(hole[1], hole[2], hole[4], H)
end

-- Corner posts, full height.
for _, c in ipairs({ { -1, -1 }, { 1, -1 }, { -1, 1 }, { 1, 1 } }) do
  part(Vec(c[1] * (hx - HUT.post / 2), y0 + H / 2, c[2] * (hz - HUT.post / 2)), Vec(HUT.post, H, HUT.post), "wood", 0.6, "y")
end

-- Walls between the posts. The front (+z, toward the gate) has the door, off centre; each side a window.
local inX0, inX1 = -hx + HUT.post, hx - HUT.post
local inZ0, inZ1 = -hz + HUT.post, hz - HUT.post
local dw, ww = HUT.door.width, HUT.window.width
wallX(hz - t / 2, inX0, inX1, { 0.4 - dw / 2, 0.4 + dw / 2, 0, HUT.door.height })             -- front, door
wallX(-hz + t / 2, inX0, inX1)                                                                -- back
local wy0, wy1 = HUT.window.sill, HUT.window.sill + HUT.window.height
wallZ(-hx + t / 2, inZ0, inZ1, { -ww / 2, ww / 2, wy0, wy1 })                                 -- left, window
wallZ(hx - t / 2, inZ0, inZ1, { -ww / 2, ww / 2, wy0, wy1 })                                  -- right, window

-- Roof: beams across the width on top of the front and back walls, a steel ridge beam along
-- the middle (D-34), and a flat plank roof on them.
local rb = HUT.roof.beam
local top = y0 + H
part(Vec(0, top + rb / 2, hz - rb / 2), Vec(W, rb, rb), "wood", 0.8, "x")                   -- front beam
part(Vec(0, top + rb / 2, -hz + rb / 2), Vec(W, rb, rb), "wood", 0.8, "x")                  -- back beam
part(Vec(-hx + rb / 2, top + rb / 2, 0), Vec(rb, rb, D - 2 * rb), "wood", 0.8, "z")         -- left beam
part(Vec(hx - rb / 2, top + rb / 2, 0), Vec(rb, rb, D - 2 * rb), "wood", 0.8, "z")          -- right beam
part(Vec(0, top + rb / 2, 0), Vec(W - 2 * rb, rb, 0.1), "steel", 0, "x")                    -- the steel ridge beam, whole
local o = HUT.roof.overhang
part(Vec(0, top + rb + HUT.roof.thick / 2, 0), Vec(W + 2 * o, HUT.roof.thick, D + 2 * o), "wood", 0.4, "x")

local hutId, why = breakable.structure {
  pos = site.hut,
  parts = parts,
  exact = true,    -- pieces with flat crack faces; wood's come out long along the grain
  fracture = true, -- a hit cuts splinters round it (D-26)
  cell = 0.05,
}
if not hutId then
  print("hut.lua: the hut could not be built: " .. tostring(why))
  return
end
shared.hut = { id = hutId, parts = #parts, size = Vec(W, H, D) }
print(("hut.lua: the wooden hut stands (%d parts, %d pieces)"):format(#parts, breakable.pieces(hutId)))

hook.Add("Break", "hut.broke", function(id)
  if id == hutId then hook.Run("HutBroke", breakable.pieces(id)) end
end)

-- A test key until the tools are in (M3): F9 hits the front wall next to the door the way a
-- sledgehammer would. Off in play (debug toggle, docs/DECISIONS.md D-35).
input.define("hut.testhit", "Test: hit the hut (debug)", "F9")
hook.Add("Think", "hut.testkey", function()
  if input.pressed("hut.testhit") then
    local p = site.hut + Vec(-0.8, y0 + 1.1, hz)
    local n = breakable.blast(p, 0.5, 3e4, 6) -- about a sledgehammer blow (cloud test 2026-11-23: 135 bonds, long splinters)
    print(("hut.lua: test hit at the front wall broke %d bonds, the hut is in %d pieces"):format(n, breakable.pieces(hutId)))
  end
end)

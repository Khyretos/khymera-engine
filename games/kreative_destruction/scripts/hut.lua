-- hut.lua: the wooden hut of the first day (docs/SPEC.md M2, docs/DECISIONS.md D-26, D-34).
--
-- One breakable structure of wooden boxes standing on the slab game.lua laid: four plank walls
-- (a door in the front, a window in each side), corner posts, roof beams and a plank roof, plus
-- one steel ridge beam you can't break with a hammer (D-34). It carries its own weight: knock out
-- the walls under the roof and the roof comes down. Wood splits along its grain (the walls'
-- planks stand upright, grain "y"; the roof planks run across, grain "x"), with real fracture on:
-- a hammer blow cuts long splinters out round the hit, not the same pieces every time.
--
-- Everything is measured from the middle of the hut's floor. The sizes are the level's `wood_hut`
-- entity (B8: levels/site.level.json, the editor's Level panel: pick the hut, change a number in its
-- props, Save). More boxes go in as `structure_box` entities (structure = hut). The numbers below are
-- only used when the level has no wood_hut.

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
  doorX = 0.4,      -- the door's middle, from the front wall's middle (+ = right, seen from outside)
  windows = "left right",
  ridge = "steel",  -- the ridge beam's material ("none": no ridge beam)
  lamp = true,
}

-- The level's wood_hut entity (its props are text: a missing or wrong one keeps the default above).
local level = shared.level or { entities = {} }
local extraBoxes = {}
for _, e in ipairs(level.entities or {}) do
  local pr = e.props or {}
  if e.class == "wood_hut" then
    local function n(key, default) return tonumber(pr[key]) or default end
    HUT.width, HUT.depth, HUT.height = n("width", HUT.width), n("depth", HUT.depth), n("height", HUT.height)
    HUT.wall, HUT.post, HUT.plank = n("wall", HUT.wall), n("post", HUT.post), n("plank", HUT.plank)
    HUT.door = { width = n("door_width", HUT.door.width), height = n("door_height", HUT.door.height) }
    HUT.doorX = n("door_x", HUT.doorX)
    HUT.window = { width = n("window_width", HUT.window.width), height = n("window_height", HUT.window.height), sill = n("window_sill", HUT.window.sill) }
    HUT.roof = { overhang = n("roof_overhang", HUT.roof.overhang), thick = n("roof_thick", HUT.roof.thick), beam = n("roof_beam", HUT.roof.beam) }
    if pr.windows then HUT.windows = pr.windows end
    if pr.ridge and pr.ridge ~= "" then HUT.ridge = pr.ridge end
    if pr.lamp then HUT.lamp = pr.lamp ~= "false" end
    if (e.yaw or 0) % 360 ~= 0 then print("hut.lua: the hut can't be turned yet (its Turn is left at 0)") end
  elseif e.class == "structure_box" and (pr.structure or "hut") == "hut" then
    extraBoxes[#extraBoxes + 1] = e
  end
end

local parts = {}
local function part(pos, size, material, chunk, grain, extra)
  local p = { pos = pos, size = size, material = material, chunk = chunk or 0, grain = grain or "y" }
  if extra then for k, v in pairs(extra) do p[k] = v end end
  parts[#parts + 1] = p
end

-- The concrete slab the hut stands on (Kees 2026-11-25: "the wooden houses should stand on a concrete slab
-- that can be broken as well for some money"; the overhead swing, alt fire, breaks it into chunks). It is
-- the level's `concrete_slab` entity: its place is the middle of its underside, on the ground; props `size` "x y z" (metres; y is the thickness), `chunk` (the size it breaks into), `material`, `smallest` / `growth` (a hit's pieces: m at the hit, m bigger per m away; B20). Its own
-- breakable structure, so it can go after the hut is down (or before: the hut keeps standing on the ground).
local slab
for _, e in ipairs(level.entities or {}) do
  if e.class == "concrete_slab" then
    local pr = e.props or {}
    slab = { pos = e.pos, size = (shared.vecOf and shared.vecOf(pr.size, nil)) or Vec(4.6, 0.15, 3.6),
      chunk = tonumber(pr.chunk) or 0.35, material = pr.material or "concrete", name = pr.name or "hut",
      smallest = tonumber(pr.smallest) or 0.12, growth = tonumber(pr.growth) or 0.6 }
  end
end
if slab and (slab.name == "hut") then
  local part = { pos = Vec(0, slab.size.y / 2, 0), size = slab.size, material = slab.material, chunk = slab.chunk, grain = "y" }
  local slabId, whyNot = breakable.structure { pos = slab.pos, parts = { part }, exact = true, fracture = true, cell = 0.08,
    smallest = slab.smallest, growth = slab.growth } -- B20: chunks, not gravel
  if slabId then
    shared.structures = shared.structures or {}
    shared.structures.slab = { id = slabId, origin = slab.pos, parts = { part } }
    HUT.floor = slab.pos.y + slab.size.y - site.hut.y -- the hut stands on its top
    print(("hut.lua: the concrete slab is down (%.1f x %.1f m, %.2f m thick)"):format(slab.size.x, slab.size.z, slab.size.y))
  else
    print("hut.lua: the slab could not be built: " .. tostring(whyNot))
  end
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
wallX(hz - t / 2, inX0, inX1, { HUT.doorX - dw / 2, HUT.doorX + dw / 2, 0, HUT.door.height })   -- front, door
wallX(-hz + t / 2, inX0, inX1)                                                                -- back
local wy0, wy1 = HUT.window.sill, HUT.window.sill + HUT.window.height
local function hasWindow(side) return tostring(HUT.windows):find(side, 1, true) ~= nil end
wallZ(-hx + t / 2, inZ0, inZ1, hasWindow("left") and { -ww / 2, ww / 2, wy0, wy1 } or nil)     -- left, window
wallZ(hx - t / 2, inZ0, inZ1, hasWindow("right") and { -ww / 2, ww / 2, wy0, wy1 } or nil)     -- right, window

-- Roof: beams across the width on top of the front and back walls, a steel ridge beam along
-- the middle (D-34), and a flat plank roof on them.
local rb = HUT.roof.beam
local top = y0 + H
part(Vec(0, top + rb / 2, hz - rb / 2), Vec(W, rb, rb), "wood", 0.8, "x")                   -- front beam
part(Vec(0, top + rb / 2, -hz + rb / 2), Vec(W, rb, rb), "wood", 0.8, "x")                  -- back beam
part(Vec(-hx + rb / 2, top + rb / 2, 0), Vec(rb, rb, D - 2 * rb), "wood", 0.8, "z")         -- left beam
part(Vec(hx - rb / 2, top + rb / 2, 0), Vec(rb, rb, D - 2 * rb), "wood", 0.8, "z")          -- right beam
if HUT.ridge ~= "none" then
  part(Vec(0, top + rb / 2, 0), Vec(W - 2 * rb, rb, 0.1), HUT.ridge, 0, "x")                -- the (steel) ridge beam, whole
end
local o = HUT.roof.overhang
part(Vec(0, top + rb + HUT.roof.thick / 2, 0), Vec(W + 2 * o, HUT.roof.thick, D + 2 * o), "wood", 0.4, "x")

-- The level's extra boxes (structure_box): world place -> the hut's own (from the middle of its floor).
for _, e in ipairs(extraBoxes) do
  local pr = e.props or {}
  local size = (shared.vecOf and shared.vecOf(pr.size, nil)) or Vec(0.5, 0.5, 0.5)
  local g = pr.grain or "y"
  if g ~= "x" and g ~= "y" and g ~= "z" then g = "y" end
  part(e.pos - site.hut, size, pr.material or "wood", tonumber(pr.chunk) or HUT.plank, g, { anchor = pr.anchor == "true" })
end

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
-- A work lamp under the roof: without it the inside is dark (PC, batch 26), and you look in there for the steel ridge.
if HUT.lamp and light and light.point then
  light.point { pos = site.hut + Vec(0, HUT.height - 0.3, 0), color = Vec(1.0, 0.85, 0.65), intensity = 3, range = 6 }
end
shared.hut = { id = hutId, parts = #parts, size = Vec(W, H, D) }
-- The same hut again elsewhere (town.lua builds the town's huts from these parts).
shared.hutParts = parts
-- What each part is made of and where it stood, so a hit knows wood from steel (tools.lua; the
-- engine doesn't say yet which material a breakable's piece is: request E4 in TASKS.md).
shared.structures = shared.structures or {}
shared.structures.hut = { id = hutId, origin = site.hut, parts = parts }
print(("hut.lua: the wooden hut stands (%d parts, %d pieces)"):format(#parts, breakable.pieces(hutId)))

hook.Add("Break", "hut.broke", function(id)
  if id == hutId then hook.Run("HutBroke", breakable.pieces(id)) end
end)

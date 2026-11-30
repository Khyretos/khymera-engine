-- wreck.lua: the house next to the shed that a meteorite came down on (Kees 2026-11-29, the tutorial: "the shed that
-- survived miraculously and the destroyed house that looks like a meteorite impacted it"; memory kd-tutorial-plan).
--
-- One breakable structure: brick outer walls (a door at the front, a window each side), a timber stud wall inside with
-- drywall both sides (it breaks with the sledge: the tutorial's "not load-bearing"), ceiling joists, an attic floor and
-- a pitched roof of boards. At the start a meteorite comes down through one corner of it (breakable.blast from above):
-- that corner and half the roof are rubble round a crater, a dark rock smoking in it, a scorch on the ground. The rest
-- stands, cracked. Every number is in B.wreck (00_balance.lua); the level's `wreck_house` entity places it (pos, props
-- width, depth, height, meteor_x / meteor_z: where the meteorite hit as a share of the width and depth from the middle,
-- meteor "false": the house whole).

if not breakable or not breakable.structure then return end
local B = shared.balance or {}
local W = B.wreck or {}
local level = shared.level or { entities = {} }
local spot
for _, e in ipairs(level.entities or {}) do
  if e.class == "wreck_house" then spot = e end
end
if not spot then return end
local pr = spot.props or {}
local function n(key, default) return tonumber(pr[key]) or default end
local width, depth, height = n("width", W.width or 6.0), n("depth", W.depth or 5.0), n("height", W.height or 2.7)
local wall, stud = W.wall or 0.22, W.stud or { 0.05, 0.1 }
local hx, hz = width / 2, depth / 2
local origin = spot.pos

-- The drywall: plasterboard, light and brittle (B.wreck.drywall; "like" concrete so it crumbles, not splinters).
if materials and materials.define and W.drywall then
  local ok, why = materials.define { drywall = W.drywall }
  if not ok then print("wreck.lua: drywall: " .. tostring(why)) end
end
shared.materialFamily = shared.materialFamily or {}
shared.materialFamily.drywall = shared.materialFamily.drywall or "stone"

local parts = {}
local function part(pos, size, material, chunk, grain, extra)
  local p = { pos = pos, size = size, material = material, chunk = chunk or 0.3, grain = grain or "y" }
  if extra then for k, v in pairs(extra) do p[k] = v end end
  parts[#parts + 1] = p
  return #parts
end

-- A brick wall along x (front, back) or z (sides) with holes {a0, a1, y0, y1}: boxes round each hole.
local function brickWall(axis, at, a0, a1, holes)
  local cuts = { a0 }
  table.sort(holes, function(p, q) return p[1] < q[1] end)
  local function box(b0, b1, y0, y1)
    if b1 - b0 < 0.05 or y1 - y0 < 0.05 then return end
    local mid, len, my = (b0 + b1) / 2, b1 - b0, (y0 + y1) / 2
    if axis == "x" then part(Vec(mid, my, at), Vec(len, y1 - y0, wall), "brick", W.brickChunk or 0.3, "x")
    else part(Vec(at, my, mid), Vec(wall, y1 - y0, len), "brick", W.brickChunk or 0.3, "z") end
  end
  local from = a0
  for _, h in ipairs(holes) do
    box(from, h[1], 0, height)
    box(h[1], h[2], 0, h[3])
    box(h[1], h[2], h[4], height)
    from = h[2]
  end
  box(from, a1, 0, height)
  return cuts
end

local door = W.door or { 1.0, 2.1 }
local win = W.window or { 1.2, 1.1, 0.9 } -- width, height, sill
brickWall("x", hz - wall / 2, -hx, hx, { { -0.6 - door[1] / 2, -0.6 + door[1] / 2, 0, door[2] },
  { 1.4 - win[1] / 2, 1.4 + win[1] / 2, win[3], win[3] + win[2] } })
brickWall("x", -hz + wall / 2, -hx, hx, { { -win[1] / 2, win[1] / 2, win[3], win[3] + win[2] } })
brickWall("z", -hx + wall / 2, -hz + wall, hz - wall, { { -win[1] / 2, win[1] / 2, win[3], win[3] + win[2] } })
brickWall("z", hx - wall / 2, -hz + wall, hz - wall, { { -win[1] / 2, win[1] / 2, win[3], win[3] + win[2] } })

-- The stud wall across the middle (x = 0.6): studs every 0.6 m, drywall both sides with a doorway.
local sx, inner0, inner1 = W.innerX or 0.6, -hz + wall, hz - wall
local dw = 0.9
local doorZ = { inner1 - 0.3 - dw, inner1 - 0.3 }
local z = inner0 + stud[1] / 2
while z < inner1 do
  if z < doorZ[1] - 0.02 or z > doorZ[2] + 0.02 then part(Vec(sx, height / 2, z), Vec(stud[2], height, stud[1]), "wood", 0.6, "y") end
  z = z + (W.studEvery or 0.6)
end
part(Vec(sx, height - 0.03, (inner0 + inner1) / 2), Vec(stud[2], 0.06, inner1 - inner0), "wood", 0.6, "z") -- head plate
local board = W.board or 0.0125
for _, side in ipairs({ -1, 1 }) do
  local x = sx + side * (stud[2] / 2 + board / 2)
  local function sheet(z0, z1, y0, y1)
    if z1 - z0 > 0.05 and y1 - y0 > 0.05 then part(Vec(x, (y0 + y1) / 2, (z0 + z1) / 2), Vec(board * 4, y1 - y0, z1 - z0), "drywall", W.drywallChunk or 0.35, "z") end
  end
  sheet(inner0, doorZ[1], 0, height - 0.06)
  sheet(doorZ[2], inner1, 0, height - 0.06)
  sheet(doorZ[1], doorZ[2], 2.1, height - 0.06)
end

-- Ceiling joists across the width, an attic floor of boards on them, and the roof: two pitched slopes of boards.
local jo = W.joist or { 0.05, 0.15 }
local top = height
local rise = W.roofRise or 1.4
local over = W.overhang or 0.25
local slope = math.sqrt(hz * hz + rise * rise) + over
local base = top + jo[2] + 0.025
for x = -hx + wall + 0.3, hx - wall - 0.2, W.joistEvery or 0.6 do
  part(Vec(x, top + jo[2] / 2, 0), Vec(jo[1], jo[2], depth - 2 * wall), "wood", 0.7, "z")
end
-- the brick course round the top, level with the joists, so the gables and the roof stand on the walls
local band = base - top
part(Vec(0, top + band / 2, hz - wall / 2), Vec(width, band, wall), "brick", W.brickChunk or 0.3, "x")
part(Vec(0, top + band / 2, -hz + wall / 2), Vec(width, band, wall), "brick", W.brickChunk or 0.3, "x")
part(Vec(-hx + wall / 2, top + band / 2, 0), Vec(wall, band, depth - 2 * wall), "brick", W.brickChunk or 0.3, "z")
part(Vec(hx - wall / 2, top + band / 2, 0), Vec(wall, band, depth - 2 * wall), "brick", W.brickChunk or 0.3, "z")
local attic = part(Vec(0, top + jo[2] + 0.0125, 0), Vec(width - 2 * wall, 0.025, depth - 2 * wall), "wood", 0.4, "x") -- attic floor
local slopes = {}
for _, side in ipairs({ -1, 1 }) do
  -- each slope boards along x, turned about x: right = x, up = the slope's normal (up and out); held on the attic floor's
  -- edge and on the other slope at the ridge (joins)
  local up = Vec(0, hz, side * rise):normalized()
  slopes[#slopes + 1] = part(Vec(0, base + rise / 2, side * (hz / 2 + over * 0.25)), Vec(width + 2 * over, W.roofThick or 0.06, slope),
    "wood", 0.5, "x", { right = Vec(1, 0, 0), up = up, joins = { attic } })
end
table.insert(parts[slopes[2]].joins, slopes[1])
-- the gables: brick triangles stacked as rows under the slopes (from the attic floor up), joined to the slopes
local rows = 6
for side = -1, 1, 2 do
  for r = 0, rows - 1 do
    local y0 = r * rise / rows
    local halfW = hz * (1 - (r + 0.5) / rows)
    part(Vec(side * (hx - wall / 2), base + y0 + rise / rows / 2, 0), Vec(wall, rise / rows, 2 * halfW), "brick", W.brickChunk or 0.3, "z",
      { joins = slopes })
  end
end

local id, why = breakable.structure { pos = origin, parts = parts, exact = true, fracture = true, cell = 0.05 }
if not id then
  print("wreck.lua: the house could not be built: " .. tostring(why))
  return
end
shared.structures = shared.structures or {}
shared.structures.wreck = { id = id, origin = origin, parts = parts }
shared.wreck = { id = id, pos = origin, parts = #parts, size = Vec(width, height + rise, depth) }
print(("wreck.lua: the house stands (%d parts, %d pieces)"):format(#parts, breakable.pieces(id)))

-- The meteorite: down through one corner after the world has settled (a few frames: the pieces need the ground).
if pr.meteor == "false" or W.meteor == false then return end
local M = W.meteorHit or {}
local hitAt = origin + Vec(n("meteor_x", M.x or 0.28) * width, M.top or (height + 1.9), n("meteor_z", M.z or 0.22) * depth)
local ground = Vec(hitAt.x + (M.offset or 0.6), origin.y, hitAt.z + (M.offset or 0.6) * 0.5)
local frames = 0
hook.Add("Think", "wreck.meteor", function()
  frames = frames + 1
  if frames < (M.after or 3) then return end
  hook.Remove("Think", "wreck.meteor")
  -- down through the roof and the corner wall under it, then into the ground beside it
  local broken = 0
  for k = 0, (M.steps or 4) - 1 do
    local p = hitAt + (ground - hitAt) * (k / ((M.steps or 4) - 1))
    broken = broken + breakable.blast(p, M.radius or 1.7, M.power or 120000, M.push or 6)
  end
  -- the crater, the rock in it, the scorch and the smoke
  if decal and decal.place then
    decal.place("scorch", ground + Vec(0, 0.02, 0), { size = M.scorch or 5.5, color = Vec(0.35, 0.3, 0.28) })
    decal.place("crack", ground + Vec(0, 0.02, 0), { size = (M.scorch or 5.5) * 0.7, angle = 0.7 })
  end
  -- the rock: a few lumps run together, dark and scorched, half sunk in the crater
  local rockR = M.rock or 0.55
  local lumps = { { Vec(0, 0.45, 0), 1.0 }, { Vec(0.35, 0.35, 0.15), 0.7 }, { Vec(-0.25, 0.3, -0.2), 0.75 }, { Vec(0.05, 0.75, -0.1), 0.6 } }
  shared.meteorite = {}
  for _, l in ipairs(lumps) do
    local b = physics.sphere and physics.sphere { pos = ground + l[1] * rockR, radius = rockR * l[2], color = Vec(0.16, 0.13, 0.12), static = true }
    if b then table.insert(shared.meteorite, b) end
  end
  -- earth thrown up round it: clods of dirt, tipped, in a rough ring (seeded, the same each game)
  local seed = 7
  local function rnd() seed = (seed * 1103515245 + 12345) % 2147483648; return seed / 2147483648 end
  for k = 0, 17 do
    local a = k / 18 * math.pi * 2 + rnd() * 0.3
    local r = rockR + 0.7 + rnd() * 0.9
    local sz = 0.2 + rnd() * 0.25
    physics.box { pos = ground + Vec(math.cos(a) * r, sz * 0.25, math.sin(a) * r), size = Vec(sz * 1.6, sz, sz),
      color = Vec(0.36 + rnd() * 0.08, 0.25, 0.16), static = true, rot = Vec(-20 - rnd() * 25, -math.deg(a), rnd() * 30) }
  end
  if fx then
    if fx.start then shared.meteorSmoke = fx.start("smoke_column", ground + Vec(0, rockR, 0)) end
    if fx.play then fx.play("impact_dirt", ground, { scale = 2.5 }) end
  end
  if light and light.point then -- the rock still glows
    light.point { pos = ground + Vec(0, rockR + 0.2, 0), color = Vec(1.0, 0.45, 0.15), intensity = M.glow or 4, range = 4 }
  end
  print(("wreck.lua: the meteorite came down at (%.1f, %.1f): %d bonds broken, %d pieces"):format(ground.x, ground.z, broken, breakable.pieces(id)))
  hook.Run("MeteorDown", id, ground)
end)

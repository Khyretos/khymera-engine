-- houses.lua: the engine's house kit (house.plan, khy/HouseKit.h, G433) built beside the walking tour and walked
-- through: a row of three rijtjeshuizen, a twee-onder-een-kap and a villa (Kees 2026-12-08: "a character can actually
-- walk in ... you should be able to reach every room"). Only with HOUSES set, so the tour and its proofs are unchanged:
--
--   HOUSES=row|semi|villa|all   builds them (all: the three side by side) and starts on the street in front;
--   HOUSETOUR=1                 the character walks the house by itself: in at the front door, every room of the ground
--                               floor, out to the garden (shed, brandgang, terrace, pool), back in, up the stairs, every
--                               room upstairs, down and out to the street, along the routes the livable check found;
--   HOUSEUNIT=<n>               which home of a row or a semi it walks (default: the middle one of a row, the first);
--   HOUSESEED=<n>               the kit's seed (sizes, which way the first home faces);
--   HOUSEROOF=loft|attic|flat   what is under the roof (G482): a closed loft (default), an attic room with a sloped ceiling
--                               (the tour goes on up its stair from the landing and walks it), or a flat roof;
--   HOUSECAMSCALE=<n>           the camera outside this many times as far (default 1; 3 shows the whole row's roof).
--
-- The camera looks down at the house from the street side; whatever of the house is between the camera and the walker
-- (walls, the storeys above, the roof, a shed's roof) fades with the engine's camera fade (player.cameraFade, eased in
-- and out, on the "Walls" layer), so nothing switches in one frame (PC n125: the cutaway popped, and walls hid the walker
-- indoors). Each piece is a static box: brick, insulation, inner leaf and plaster are separate boxes, as KD builds them
-- (G326 layers and joints).
local opt = khy.option or function() return nil end
local which = opt("houses")
if not which or which == "" or which == "0" then return end

-- Tunables (shown with their meaning; the walk demo has no settings page for these, they are options).
local T = {
  origin = Vec(70, 0, 30),   -- where the first house's street front starts (x along the street, z away from it)
  gap = 8,                   -- m between two houses' plots when all three are built
  seed = tonumber(opt("houseseed") or "") or 3,
  camUp = 9.0, camBack = 4.5, camSide = tonumber(opt("housecamside") or "") or 2.5, -- the camera outside: up, toward the street
                             -- (or the garden), to the side (m; KHY_OPTION_HOUSECAMSIDE, negative: from the other side)
  camBackIn = 2.0, camSideIn = 1.0,          -- inside: steeper, so the walls of the walker's storey hide less
  camFov = 55,
  camScale = tonumber(opt("housecamscale") or "") or 1, -- the outside offsets times this (pictures of the whole roof)
  camEase = 2.0,             -- 1/s: how fast the camera follows the walker
  camTurnEase = 0.8,         -- 1/s: how fast it swings round the walker to the other side of the house (no whip pans)
  sideHysteresis = 1.0,      -- m: the walker goes this far past the line before the camera changes side (back again)
  insideMargin = 0.3,        -- m: the walker counts as inside a home this far within its footprint
  -- The camera fade (player.cameraFade): what of the house is between the camera and the walker turns fadeAmount
  -- see-through in a cone fadeWidth m wide, fadeEdge at the circle's rim, fadeOutside for the rest in the way, eased in
  -- and out over fadeEase s. Kees 2026-12-08 (G433c, the Chaos Buddies rule): what covers the view stays 75-80%
  -- see-through, never gone, so you still know a wall is there; nothing vanishes in part at a walking pace. Each storey
  -- of a house (its floors, walls and fixtures) and the roof fade as one (fadeGroups): one piece met, all of it fades, so
  -- an upstairs bed never shows solid through a faded roof.
  fadeAmount = 0.8, fadeEdge = 0.78, fadeOutside = 0.75, fadeWidth = 2.4, fadeEase = 0.35, fadeGroups = true,
  fadeShadows = false,       -- faded storeys stop casting their shadow, so the rooms under a faded roof are lit
  fadeAbove = true,          -- the storeys above the walker and the roof fade while the walker is in the house
  fadeAboveMargin = 0.6,     -- m: counts as in the house this far out of its footprint too (at the front door)
  carHeight = 1.45, carColour = Vec(0.20, 0.32, 0.62), -- the car in a parking spot or garage (KHY_OPTION_HOUSEGARAGE)
  fadeLayer = "Walls",       -- game.json collisionLayers: the house's pieces go on it, the ground cover does not
}
-- KHY_OPTION_HOUSEFADE=old: the fade before G433c (KD's values, no easing, piece by piece), for a same-build before film.
if opt("housefade") == "old" then
  T.fadeAmount, T.fadeEdge, T.fadeOutside, T.fadeEase, T.fadeGroups, T.fadeShadows, T.fadeAbove = 0.99, 0.8, 0.5, 0, false, true, false
elseif opt("housefade") == "nogroups" then -- the new amounts, piece by piece (to tell what the groups change)
  T.fadeGroups = false
elseif opt("housefade") == "shadows" then -- the new fade, faded storeys still casting (G433c as first delivered)
  T.fadeShadows = true
elseif opt("housefade") == "n134" then -- the fade as on the PC in n134: casting, and only what the rays meet
  T.fadeShadows, T.fadeAbove = true, false
end

local COLOURS = {
  brick = Vec(0.55, 0.26, 0.18), calcium_silicate = Vec(0.82, 0.80, 0.76), insulation = Vec(0.93, 0.83, 0.35),
  plaster = Vec(0.94, 0.92, 0.88), gypsum_block = Vec(0.90, 0.90, 0.90), concrete = Vec(0.62, 0.62, 0.60),
  screed = Vec(0.70, 0.68, 0.64), timber = Vec(0.60, 0.43, 0.26), roof_tile = Vec(0.28, 0.22, 0.20),
  frame = Vec(0.95, 0.95, 0.95), bitumen = Vec(0.16, 0.16, 0.17), glass = Vec(0.6, 0.8, 0.9), hedge = Vec(0.20, 0.42, 0.18), water = Vec(0.25, 0.55, 0.85),
}
local AREA_COLOURS = {
  garden = Vec(0.33, 0.55, 0.25), front_garden = Vec(0.38, 0.58, 0.28), street = Vec(0.32, 0.32, 0.34),
  path = Vec(0.62, 0.58, 0.52), brandgang = Vec(0.58, 0.55, 0.50), drive = Vec(0.55, 0.52, 0.48),
  terrace = Vec(0.70, 0.66, 0.58), shed = Vec(0.50, 0.45, 0.40), pool = Vec(0.25, 0.55, 0.85),
  parking = Vec(0.48, 0.47, 0.46), garage = Vec(0.60, 0.60, 0.58),
}
-- Which ground cover lies on which: each layer 1 cm higher, so two that overlap (a terrace on the garden, the pool's
-- water in the terrace) never share a face. The pool's own water piece lies under the ground here (the demo digs no hole).
local AREA_LAYER = { street = 0, garden = 0, front_garden = 0, path = 1, brandgang = 1, drive = 1, terrace = 1, shed = 1, pool = 2, parking = 2, garage = 2 }
local FIXTURE_COLOURS = {
  bed = Vec(0.35, 0.45, 0.70), sofa = Vec(0.55, 0.30, 0.30), wc = Vec(0.97, 0.97, 0.97), shower = Vec(0.75, 0.85, 0.90),
  sink = Vec(0.95, 0.95, 0.95), bath = Vec(0.95, 0.95, 0.95), cooker = Vec(0.20, 0.20, 0.22), fridge = Vec(0.85, 0.85, 0.88),
  desk = Vec(0.50, 0.38, 0.25), washer = Vec(0.92, 0.92, 0.92),
}

local types = which == "all" and { "row", "semi", "villa" } or { which }
local built = {}   -- per house: {plan, at (Vec), pieces = {ids by storey}}
local level = 0    -- the ground's height under the plots

local wallMask = physics.layer and physics.layer(T.fadeLayer) or 0
local function box(pos, size, colour, quat, glass, fades, group)
  return physics.box { pos = pos, size = size, static = true, color = colour, quat = quat, glass = glass or nil, material = 0,
                       layers = (fades and wallMask ~= 0) and wallMask or nil, fadeGroup = T.fadeGroups and group or nil }
end
-- The fade group of a storey of a house, all its homes together: a party wall or a fence is shared (unit 0), and a group
-- per home left those standing solid in the middle of a faded facade. The roof is the storey `storeys`.
local function fadeGroup(houseIndex, storey) return houseIndex * 16 + storey + 1 end
-- What stands on the plot is not part of a storey: met, a shed or a garage fades as one (its own group), a fence piece on
-- its own (0: none); a storey met no longer fades the garage beside it (G483).
local PLOT_GROUP = { shed = 14, shed_roof = 14, garage = 15, garage_roof = 15, fence = 0, pool = 0, water = 0 }
local function plotGroup(houseIndex, role)
  local g = PLOT_GROUP[role or ""]
  if g == nil then return nil end
  return g == 0 and 0 or houseIndex * 16 + g
end

-- The plans first (their plots set where they go), then one flat ground for all of them over the terrain's highest point.
local x = T.origin.x
for _, t in ipairs(types) do
  -- KHY_OPTION_HOUSEBRANDGANG=<m>: the brandgang's width (left out: the kit's 2.4 m), for a same-build before picture.
  local plan = house.plan { type = t, units = 3, seed = T.seed, roof = opt("houseroof") or "loft", brandgang = tonumber(opt("housebrandgang") or ""),
                          garage = opt("housegarage") or "none" }
  local at = Vec(x - plan.plot.min.x, 0, T.origin.z - plan.plot.min.z)
  built[#built + 1] = { plan = plan, at = at, ids = {} }
  x = x + (plan.plot.max.x - plan.plot.min.x) + T.gap
  khy.log(string.format("houses: %s (%s roof%s) %.2f x %.2f m a home, %d storeys, %d pieces, %.1f t, livable %s (%d of %d reached)",
    t, plan.roof, plan.attic and ", attic room" or "", plan.width, plan.depth, plan.storeys, #plan.pieces, plan.mass / 1000, tostring(plan.report.ok),
    plan.report.targets - plan.report.unreached, plan.report.targets))
  for _, line in ipairs(plan.report.lines) do khy.log("houses:   " .. line) end
end
local minX, maxX = T.origin.x, x - T.gap
local minZ, maxZ = T.origin.z, T.origin.z
for _, b in ipairs(built) do maxZ = math.max(maxZ, b.at.z + b.plan.plot.max.z) end
if terrain.exists and terrain.exists() then
  for gx = minX, maxX, 2 do
    for gz = minZ, maxZ, 2 do level = math.max(level, terrain.height(gx, gz) or 0) end
  end
end
level = level + 0.3 -- the houses' floors (0 m in the plan) stand 0.3 m over the highest sand; the ground 0.25 m under them (the ground slab)
box(Vec((minX + maxX) / 2, level - 0.75, (minZ + maxZ) / 2), Vec(maxX - minX + 2, 1, maxZ - minZ + 2), Vec(0.45, 0.50, 0.35))

local function lift(v) return Vec(v.x, v.y + level, v.z) end

for bi, b in ipairs(built) do
  local plan, at = b.plan, b.at
  -- Ground cover: street, gardens, paths, the brandgang, drives (thin boxes on the ground).
  for _, a in ipairs(plan.plotAreas) do
    local c = AREA_COLOURS[a.kind]
    if c then
      local mn, mx = a.rect.min, a.rect.max
      -- From the ground (0.25 m under the floor) up to 2-4 cm under the floor (by layer): a step up at the front door.
      local top = -0.04 + 0.01 * (AREA_LAYER[a.kind] or 0)
      box(lift(at + Vec((mn.x + mx.x) / 2, (top - 0.25) / 2, (mn.z + mx.z) / 2)), Vec(mx.x - mn.x, top + 0.25, mx.z - mn.z), c)
    end
  end
  -- A car in each place for one (house.plan garage =): a plain box where the plan stands it, never faded (an item).
  for _, bay in ipairs(plan.bays or {}) do
    local mn, mx = bay.car.min, bay.car.max
    box(lift(at + Vec((mn.x + mx.x) / 2, T.carHeight / 2, (mn.z + mx.z) / 2)), Vec(mx.x - mn.x, T.carHeight, mx.z - mn.z), T.carColour)
  end
  -- What stands in the house, per storey: every piece (outer doors left out: the doorway stays open so the walker goes
  -- in; a game builds them as it likes) and the fixtures as plain boxes of their height.
  b.items = {}
  for _, p in ipairs(plan.pieces) do
    if p.role ~= "door" and p.role ~= "water" then
      b.items[#b.items + 1] = { storey = p.storey, unit = p.unit, role = p.role, pos = p.pos, size = p.size, quat = p.quat, colour = COLOURS[p.material] or Vec(0.8, 0.8, 0.8),
                                glass = p.material == "glass" or p.material == "water" }
    end
  end
  for _, f in ipairs(plan.fixtures) do
    local mn, mx = f.box.min, f.box.max
    b.items[#b.items + 1] = { storey = f.storey, unit = f.unit, pos = Vec((mn.x + mx.x) / 2, f.storey * plan.storeyHeight + f.height / 2, (mn.z + mx.z) / 2),
                              size = Vec(mx.x - mn.x, f.height, mx.z - mn.z), colour = FIXTURE_COLOURS[f.kind] or Vec(0.7, 0.7, 0.7) }
  end
  b.top = 0
  for _, it in ipairs(b.items) do
    b.top = math.max(b.top, it.storey)
    b.ids[#b.ids + 1] = box(lift(at + it.pos), it.size, it.colour, it.quat, it.glass, true, plotGroup(bi, it.role) or fadeGroup(bi, it.storey))
  end
end
if player.cameraFade then player.cameraFade(true, T.fadeAmount, T.fadeWidth, T.fadeEdge, wallMask, T.fadeOutside, T.fadeEase) end
if player.cameraFadeShadows then player.cameraFadeShadows(T.fadeShadows) end

-- The fade groups above the walker (T.fadeAbove): in a house (its footprint and fadeAboveMargin round it), every storey
-- over the one it stands on and the roof. They fill the top of the view from close by without being between the camera
-- and the walker, so the rays never meet them (PC n134: a dark slab over the top half of the view at the front door).
local fadingAbove = {}
local function fadeAbove(pos)
  if not (T.fadeAbove and T.fadeGroups and player.cameraFadeGroups) then return end
  local groups = {}
  for bi, b in ipairs(built) do
    local q, f, m = pos - b.at - Vec(0, level, 0), b.plan.footprint, T.fadeAboveMargin
    if q.x > f.min.x - m and q.x < f.max.x + m and q.z > f.min.z - m and q.z < f.max.z + m then
      for s = math.max(0, math.floor((q.y + 0.2) / b.plan.storeyHeight)) + 1, b.top do groups[#groups + 1] = fadeGroup(bi, s) end
    end
  end
  local same = #groups == #fadingAbove
  for i = 1, #groups do same = same and groups[i] == fadingAbove[i] end
  if not same then
    fadingAbove = groups
    player.cameraFadeGroups(groups)
  end
end

local function homeOf(b, p)
  local q = p - b.at - Vec(0, level, 0)
  local f, m = b.plan.footprint, T.insideMargin
  return q.x > f.min.x + m and q.x < f.max.x - m and q.z > f.min.z + m and q.z < f.max.z - m, q
end

-- The walk-through: in at the front door, the ground floor, outside, up, upstairs, down and out to the street.
local tourOn = opt("housetour") == "1"
local steps, si, st = {}, 1, 0
local b0 = built[1]
local unit = tonumber(opt("houseunit") or "") or (b0.plan.type == "row" and 2 or 1)
local function world(v) return lift(b0.at + Vec(v.x, 0, v.z)) end
local function routeOf(u, storey, toStairs)
  for _, r in ipairs(b0.plan.routes) do
    if r.unit == u and r.storey == storey and (r.toStairs or false) == (toStairs or false) then return r end
  end
end
local function stairOf(u, from)
  for _, s in ipairs(b0.plan.stairs) do
    if s.unit == u and s.fromStorey == (from or 0) then return s end
  end
end
-- Steps up a flight: to its foot, then just past its top. Returns the way up (flat).
local function upFlight(stair, mark)
  local flat = Vec(stair.top.x - stair.bottom.x, 0, stair.top.z - stair.bottom.z):normalized()
  steps[#steps + 1] = { walk = world(stair.bottom - flat * 0.3), mark = mark .. " up" }
  steps[#steps + 1] = { walk = world(stair.top + flat * 0.45), climb = true }
  return flat
end
do
  local ground, upper, stair = routeOf(unit, 0), routeOf(unit, 1), stairOf(unit)
  if ground then
    for i, p in ipairs(ground.path) do steps[#steps + 1] = { walk = world(p), mark = i == 1 and "street" or nil } end
  end
  if stair and upper then
    local flat = Vec(stair.top.x - stair.bottom.x, 0, stair.top.z - stair.bottom.z):normalized()
    steps[#steps + 1] = { walk = world(stair.bottom - flat * 0.3), mark = "stairs up" }
    steps[#steps + 1] = { walk = world(stair.top + flat * 0.45), climb = true }
    for i, p in ipairs(upper.path) do steps[#steps + 1] = { walk = world(p), mark = i == 1 and "upstairs" or nil } end
    -- An attic (G482): along the landing to the foot of its stair, up, every place under the slopes where a person
    -- stands upright, down, and back along the landing to the top of the main stairs.
    local toAttic, atticWalk, atticStair = routeOf(unit, 1, true), routeOf(unit, b0.plan.storeys), stairOf(unit, 1)
    if b0.plan.attic and toAttic and atticWalk and atticStair then
      for i, p in ipairs(toAttic.path) do steps[#steps + 1] = { walk = world(p), mark = i == #toAttic.path and "attic stairs" or nil } end
      local up = upFlight(atticStair, "attic stairs")
      for i, p in ipairs(atticWalk.path) do steps[#steps + 1] = { walk = world(p), mark = i == 1 and "attic" or nil } end
      steps[#steps + 1] = { walk = world(atticStair.top + up * 0.1), mark = "attic stairs down" }
      steps[#steps + 1] = { walk = world(atticStair.bottom - up * 0.6), climb = true }
      for i = #toAttic.path, 1, -1 do steps[#steps + 1] = { walk = world(toAttic.path[i]) } end
    end
    steps[#steps + 1] = { walk = world(stair.top + flat * 0.1), mark = "stairs down" }
    steps[#steps + 1] = { walk = world(stair.bottom - flat * 0.6), climb = true }
    -- And out the front door to the street.
    local door = b0.plan.frontDoors[unit]
    steps[#steps + 1] = { walk = world(door + Vec(0, 0, 0.9)), mark = "out" }
    steps[#steps + 1] = { walk = world(door - Vec(0, 0, 2.0)) }
  end
  steps[#steps + 1] = { wait = 2, mark = "done" }
end
khy.log(string.format("houses: walk-through of %s home %d: %d steps", b0.plan.type, unit, #steps))

local started, teleported = nil, false
local cam = nil -- the camera's place, eased
local camA, camR, camU = nil, nil, nil -- its offset from the walker round the walker (angle, distance, up), eased on its own
local behind = false -- the camera is on the garden side
hook.Add("Think", "houses.frame", function(dt)
  local now = khy.time()
  if not teleported then
    -- On the street in front of the first house (after walk.lua's own start).
    teleported = true
    local door = b0.plan.frontDoors[unit] or Vec(0, 0, 0)
    player.teleport(world(Vec(door.x, 0, b0.plan.plot.min.z + 1.5)) + Vec(0, 0.1, 0), Vec(0, 0, 1))
    started = now
    return
  end
  local pos = player.position()
  fadeAbove(pos)
  -- Camera: down at the walker; steep from the street side while inside (what is in the way fades), from the street
  -- side in front, from the garden side once out at the back (else it would sit in the roof). It eases between them.
  -- The side changes with a margin each way round the house's back line, so walking along it does not swing it to and fro.
  local inAny, back, front = false, false, false
  for _, b in ipairs(built) do
    local inside, q = homeOf(b, pos)
    inAny = inAny or inside
    if not inside and q.x > b.plan.plot.min.x and q.x < b.plan.plot.max.x then
      local line = b.plan.footprint.max.z - 0.5
      if q.z > line + T.sideHysteresis / 2 then back = true end
      if q.z < line - T.sideHysteresis / 2 then front = true end
    end
  end
  if inAny or front then behind = false elseif back then behind = true end
  local off = inAny and Vec(-T.camSideIn, T.camUp, -T.camBackIn) or Vec(-T.camSide, T.camUp, behind and T.camBack or -T.camBack) * T.camScale
  -- The swing goes round the walker at its distance (eased as an angle): moved as a straight line it passed close over
  -- the walker's head, where the view turned half round in a few frames.
  local a, r = math.atan(off.z, off.x), math.sqrt(off.x * off.x + off.z * off.z)
  if not camA then camA, camR, camU = a, r, off.y end
  local k = 1 - math.exp(-dt * T.camTurnEase)
  local da = (a - camA + math.pi) % (2 * math.pi) - math.pi
  camA, camR, camU = camA + da * k, camR + (r - camR) * k, camU + (off.y - camU) * k
  local want = pos + Vec(math.cos(camA) * camR, camU, math.sin(camA) * camR)
  local look = pos + Vec(0, 1.0, 0)
  cam = cam and (cam + (want - cam) * (1 - math.exp(-dt * T.camEase))) or want
  camera.hold(cam, look, { fov = T.camFov, blend = 0 })
  if not tourOn then return end
  local s = steps[si]
  if not s then return end
  st = st + dt
  if s.mark and not s.logged then
    s.logged = true
    khy.log(string.format("houses: tour %s at %.1f s (%.2f, %.2f, %.2f)", s.mark, now - started, pos.x, pos.y, pos.z))
  end
  if s.walk then
    local to = Vec(s.walk.x - pos.x, 0, s.walk.z - pos.z)
    if to:length() < 0.3 or st > 20 then
      if st > 20 then khy.log(string.format("houses: tour step %d not reached (stuck at %.2f, %.2f, %.2f)", si, pos.x, pos.y, pos.z)) end
      si, st = si + 1, 0
    else
      -- Only the way to the next point must be free (the spawn guard's run check, G649: without upTo a test run
      -- wants 8 m free ahead, and every walk to a door or along a landing failed it). Up or down a flight nothing is
      -- checked: the level look ahead meets the flight's own upper steps, or the stairwell's far wall.
      player.steer(to:normalized(), { slow = true, upTo = s.climb and 0 or to:length() })
    end
  elseif s.wait then
    player.steer(nil)
    if st >= s.wait then
      si, st = si + 1, 0
      if not steps[si] then khy.log(string.format("houses: tour done in %.1f s", now - started)) end
    end
  end
end)

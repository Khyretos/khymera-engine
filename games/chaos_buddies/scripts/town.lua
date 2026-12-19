-- town.lua: the Ring map's town (Kees 2026-12-08: "a destructible town in the middle", on the engine's house kit, G433).
-- Eight houses from house.plan (9 Dec 20:47 layout): both sides of each of the four streets from the loop round the
-- park out to a base's gate, the far side mirrored, the same plan turned a quarter each time (every base sees the same
-- town). Stairs up the outside to the roof, and a flight inside from the top storey through a hatch to it. Each house is one breakable structure (arena.lua's kind: bonded
-- where boxes touch, carried down to the ground), so slaps, guns and C4 take it apart as they do the bases.
-- What is built of the plan: every layer of the walls, the inner walls and the floors, the lintels, a flat concrete roof
-- (the plan's pieces kept are square to the house, so the pitched roof and gables are left out; town.TURN turns a whole house) and the stairs as
-- steps. Left out: window frames and panes, doors (open doorways), fences, sheds and pools.
-- Tunables: Inspector > Game settings > Town.
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)
local STEEL_SOUND = (audio and audio.materials() or {}).Metal or 0
local okWalls, WALLS = pcall(physics.layer, "Walls")
if not okWalls or WALLS == 0 then WALLS = nil end

local LEVEL = khy.option("level") or (shared.cb and shared.cb.setup and shared.cb.setup.map) or "arena"
if LEVEL ~= "ring" or not (house and house.plan) or not breakable then return end

-- a hit lamp post bends over (Kees 16 Dec 00:33, _knock.lua)
local knockLamp = shared.cb.makeKnocker and shared.cb.makeKnocker("town") or function() end
local K = tune.table("town", { -- Inspector > Game settings > Town (editor-first)
  KIND = 2, -- 1 row, 2 semi (twee-onder-een-kap), 3 villa
  SEED = 3, -- the plan's seed (sizes, which way the first home faces)
  -- lights at night (Kees 10 Dec 17:01: "lamp posts with actual lighting in them, and also lamps inside of the houses"):
  POSTS = 1,           -- 1: lamp posts along every street, on the pavements
  POST_EVERY_M = 12,   -- m between two posts along a street, sides taking turns (G593, Kees 10 Dec 22:54: "more street
                       -- lights ... light poles along every road"; was one at each end)
  -- G593 r3 (BUILD 5d4b9a34d from above: the roads one evenly lit cross, no pool per pole): posts stand about 14 m from
  -- their nearest neighbour (12 m along, sides taking turns) and 4.15 m tall; a 16 m range lit the road 15 m round each,
  -- so every pool lay over the next two. 7.5 m reaches the road about 6 m round the pole: pools that touch, dark between.
  -- Brighter to keep the light under the pole (9 at 16 m before; KHY_OPTION_G593=before).
  -- G593 r4 (Windows a8252948f at 21:00: the near road one flat bright area with a hard rim, no pool per post): a light
  -- 4 m up fades only 2x from under the pole to 4 m out (1 / (1 + h^2 + x^2)), so the range's rim made the edge. With
  -- the light 2.6 m up it fades 3x by 4 m and 6x by 6 m (halfway to the next post), and range 11 puts the rim past it:
  -- a soft pool round each pole, dark between, the near house fronts lit (2 m off: about as bright as under the pole).
  POST_LIGHT = 5,      -- its light's brightness (under the pole about what r3's 14 at 4 m gave)
  POST_RANGE = 11,     -- m
  POST_LIGHT_Y = 2.6,  -- m above the pavement for the light (the lamp head is about 4.15 m; 0: at the head)
  -- G593 (BUILD 15ad44dee: the street at 21:00 blown out white, from above one lit patch, no pools): 1 = the light fades
  -- with the square of the distance, bright under the lamp and dim between two, so each lamp has its own pool [theory]
  POST_FALLOFF = 1,
  ROOM_LIGHTS = 1,     -- 1: a ceiling light in every room of every house
  -- G593 (be78b53e6 night film, one lit patch over the houses): 144 room lights without shadows each lit a flat 6.5 m
  -- disk, through their walls, onto the street round every house. ROOM_FALLOFF 1 = inverse square: the floor 2.4 m under
  -- the light gets about what it had (18 / (1 + 2.4^2) = 2.7 against 2.6), the street 6 m off a fifth of it. 2.6 with 0.
  -- G593 r5: until 97edafbf0 the engine dropped inverse square for lights past its 14 key slots (ScriptLights many
  -- lights), so nearly every room light still lit a flat disk (18 x 0.3 = 5.4 to the walls and the street). With it
  -- working, 40 x 0.3 (daynight LAMP_SCALE) gives the floor 2.4 m under it 12 / 6.8 = 1.8 and the street 6 m off almost
  -- none: rooms stay lit, the street is the posts'.
  ROOM_LIGHT = 40,     -- its brightness
  ROOM_RANGE = 6.5,    -- m
  ROOM_FALLOFF = 1,
  ROOM_MIN_M2 = 4,     -- rooms smaller than this get none
  ROAD = 6.5, -- m from the middle of a road to the front of a house
  SQUARE = 9, -- m from the middle to a house's near side
  CHUNK = 1.2, -- m: brick and block chip into pieces this big (0: whole boxes)
  TURN = 0, -- degrees each house is turned on its plot, about its own middle (G499: turned parts bond like square-on ones)
  -- (Kees 9 Dec 20:09: "a little bit more dense ... a street that fits at least 8 houses ... almost like a mini town",
  -- roofs you reach by stairs from outside, crates dropping on the roofs)
  PER_SIDE = 1,    -- houses on each side of each street (1: 8 houses, both sides of the 4 streets). Load time grows with it.
  GAP = 3.5,       -- m between the houses along a side (an alley; the outside stairs run in it)
  SETBACK = 2.0,   -- m from a street's kerb to a house's front (the pavement)
  FROM = 2.5,      -- m past the loop street round the park where a street's first house starts
  STAGGER = 3.0,   -- m the houses on the far side of a street start further out (a street, not a mirror)
  STAIRS_IN = 1,   -- 1: a flight inside each house from the top storey up through a hatch to the roof (Kees 9 Dec 20:09)
  STAIRS_OUT = 2,  -- 2: a steel fire escape on the outside wall up to the roof (Kees 10 Dec); 1: the old solid concrete flight; 0: none
  STAIR_W = 1.0,   -- m wide
  ROOF_DROPS = 1,  -- 1: crates also come down on the roofs
}, "Town")
-- KHY_OPTION_G593=before: the posts and room lights before G593 (with daynight.lua's floods, moon and exposure: the be78b53e6 night)
if khy.option("g593") == "before" then K.POST_LIGHT, K.POST_RANGE, K.POST_LIGHT_Y, K.ROOM_LIGHT, K.ROOM_FALLOFF = 9, 16, 0, 2.6, 0 end
-- where a post's light sits: POST_LIGHT_Y above its foot, or at its head (0), 0.7 m out over the street
local function postLight(foot, toStreet, headY)
  local y = (K.POST_LIGHT_Y or 0) > 0 and math.min(K.POST_LIGHT_Y, headY) or headY
  return foot + Vec(0, y, 0) + toStreet * 0.7
end
local TURN = tonumber(khy.option("townturn")) or K.TURN -- (developer builds: KHY_OPTION_TOWNTURN for a film)
local KIND = ({ "row", "semi", "villa" })[math.floor(K.KIND + 0.5)] or "semi"

local KEEP = { wall = true, party = true, inner = true, floor = true, lintel = true }
-- every layer is built (BUILD n133, G500: with plaster, insulation and screed left out, walls stood 1 to 5 cm off what
-- holds them, so they never bonded: breakable.standing read 16% held up, the rest loose blocks stacked by gravity)
local MATERIAL = { brick = "town_brick", calcium_silicate = "town_block", gypsum_block = "town_block", plaster = "town_block",
                   concrete = "concrete", screed = "concrete", insulation = "wood" }
local CHIPS = { town_brick = true, town_block = true } -- (the thin layers stay whole boxes)

local plan = house.plan { type = KIND, units = 2, seed = math.floor(K.SEED) }
-- a piece square to the world: its box from above (a wall along z has its run turned a quarter)
local function square(p)
  local q = p.quat or { x = 0, y = 0, z = 0, w = 1 }
  if math.abs(q.x) > 0.01 or math.abs(q.z) > 0.01 then return nil end -- pitched
  local turned = math.abs(math.abs(q.y) - 0.7071) < 0.02
  if not turned and math.abs(q.y) > 0.02 then return nil end
  return turned and Vec(p.size.z, p.size.y, p.size.x) or p.size
end

-- Each wall's (and floor's) layers become one box the whole thickness, in its thickest layer's material: the layers
-- touch face to face, so the box ends exactly where the wall or floor beside it starts and the two bond (BUILD n133,
-- G500: with the thin layers left out, walls stood 1 to 5 cm off what holds them and never bonded, 16% held up; with
-- every layer kept, 2660 boxes took 34 s to load in the cloud).
local groups, order = {}, {}
for _, p in ipairs(plan.pieces) do
  local mat = MATERIAL[p.material]
  if KEEP[p.role] and mat then
    local size = square(p)
    if size then
      local lo, hi = p.pos - size * 0.5, p.pos + size * 0.5
      local thin = (size.x <= size.y and size.x <= size.z) and "x" or ((size.z <= size.y) and "z" or "y")
      local function r(v) return math.floor(v * 100 + 0.5) end
      local key
      if thin == "x" then key = string.format("%s|x|%d|%d|%d|%d", p.owner or "", r(lo.y), r(hi.y), r(lo.z), r(hi.z))
      elseif thin == "z" then key = string.format("%s|z|%d|%d|%d|%d", p.owner or "", r(lo.x), r(hi.x), r(lo.y), r(hi.y))
      else key = string.format("%s|y|%d|%d|%d|%d", p.owner or "", r(lo.x), r(hi.x), r(lo.z), r(hi.z)) end
      local g = groups[key]
      if not g then
        g = { lo = lo, hi = hi, mat = mat, thick = 0 }
        groups[key] = g
        order[#order + 1] = key
      else
        g.lo = Vec(math.min(g.lo.x, lo.x), math.min(g.lo.y, lo.y), math.min(g.lo.z, lo.z))
        g.hi = Vec(math.max(g.hi.x, hi.x), math.max(g.hi.y, hi.y), math.max(g.hi.z, hi.z))
      end
      local t = math.min(size.x, size.y, size.z)
      if t > g.thick and p.material ~= "insulation" then g.thick, g.mat = t, mat end
    end
  end
end
local parts, lowest, top = {}, 1e9, -1e9
for _, key in ipairs(order) do
  local g = groups[key]
  local size = g.hi - g.lo
  parts[#parts + 1] = { pos = (g.lo + g.hi) * 0.5, size = size, material = g.mat,
                        chunk = (CHIPS[g.mat] and K.CHUNK > 0) and K.CHUNK or nil }
  lowest = math.min(lowest, g.lo.y)
  top = math.max(top, g.hi.y)
end

-- the flat roof over the footprint, on the top storey's walls; with STAIRS_IN a hatch over the inside flight to it
local f = plan.footprint
local roofY = top -- on the top storey's walls (their tops: the highest box kept)
local hatch = nil -- {lo, hi}: the hole in the roof over the inside flight (x, z)
if K.STAIRS_IN ~= 0 then
  -- the top storey's floor: the highest floor top under the roof
  local floorTop = lowest
  for _, p in ipairs(parts) do
    local h = p.pos.y + p.size.y / 2
    if p.size.y < 0.6 and h < roofY - 1.5 and h > floorTop then floorTop = h end
  end
  local rise = roofY + 0.2 - floorTop
  local n = math.max(6, math.ceil(rise / 0.2))
  local tread, wide = 0.27, 0.95
  local run = tread * n
  -- along the inside of each outer wall in turn, the first flight whose room is clear of every wall, floor and stair
  -- kept (the plan's inner walls cross some), from the top storey's floor up to the roof
  local inset = 0.35 -- (the outer walls' thickness and a little)
  local tries = {
    { lo = Vec(f.max.x - inset - wide, 0, f.max.z - inset - run), dir = Vec(0, 0, 1) },
    { lo = Vec(f.min.x + inset, 0, f.max.z - inset - run), dir = Vec(0, 0, 1) },
    { lo = Vec(f.max.x - inset - run, 0, f.max.z - inset - wide), dir = Vec(1, 0, 0) },
    { lo = Vec(f.min.x + inset, 0, f.max.z - inset - wide), dir = Vec(-1, 0, 0) },
    { lo = Vec(f.max.x - inset - wide, 0, f.min.z + inset), dir = Vec(0, 0, -1) },
    { lo = Vec(f.min.x + inset, 0, f.min.z + inset), dir = Vec(0, 0, -1) },
  }
  for _, t in ipairs(tries) do
    local along = t.dir.z ~= 0
    local hi = t.lo + (along and Vec(wide, 0, run) or Vec(run, 0, wide))
    local clear = true
    for _, p in ipairs(parts) do
      local plo, phi = p.pos - p.size * 0.5, p.pos + p.size * 0.5
      if phi.y > floorTop + 0.05 and plo.y < roofY - 0.05 and phi.x > t.lo.x + 0.02 and plo.x < hi.x - 0.02
        and phi.z > t.lo.z + 0.02 and plo.z < hi.z - 0.02 then clear = false; break end
    end
    for _, st in ipairs(plan.stairs) do -- (not over the stairwell's hole in the floor)
      if clear and st.rect.max.x > t.lo.x and st.rect.min.x < hi.x and st.rect.max.z > t.lo.z and st.rect.min.z < hi.z then clear = false end
    end
    if clear then
      -- steps from the low end (the far end from where dir points) up toward dir
      local start = (t.dir.x + t.dir.z) > 0 and 0 or 1
      -- the side open to the room (Kees 10 Dec: guardrails on the stairs): a low wall along it, each step's piece
      -- PANEL thick and 0.9 m over its step, touching the step and its neighbours face to face so it bonds and breaks
      -- with the house (a house is square boxes only, so it steps with the flight; under the roof it stops at the roof)
      local PANEL = 0.08
      local mid = along and (t.lo.x + wide / 2) or (t.lo.z + wide / 2)
      local centreSide = along and ((f.min.x + f.max.x) / 2) or ((f.min.z + f.max.z) / 2)
      local openLo = centreSide < mid -- the room is toward the low side (the wall is on the high side)
      local stepW = wide - PANEL
      local stepMid = mid + (openLo and PANEL / 2 or -PANEL / 2)
      local panelMid = openLo and (mid - wide / 2 + PANEL / 2) or (mid + wide / 2 - PANEL / 2)
      for i = 1, n do
        local hh = rise * i / n
        local k = start == 0 and (i - 0.5) or (n - i + 0.5)
        local along1 = along and (t.lo.z + tread * k) or (t.lo.x + tread * k)
        local c = along and Vec(stepMid, 0, along1) or Vec(along1, 0, stepMid)
        parts[#parts + 1] = { pos = Vec(c.x, floorTop + hh / 2, c.z), size = along and Vec(stepW, hh, tread) or Vec(tread, hh, stepW),
                              material = "concrete" }
        -- (the lower third is under the roof slab: the panel stops at its underside; the rest rises through the hatch)
        local underRoof = (i - 0.5) < n / 3
        local ph = math.min(hh + 0.9, underRoof and (roofY - floorTop) or math.huge)
        local pc = along and Vec(panelMid, 0, along1) or Vec(along1, 0, panelMid)
        parts[#parts + 1] = { pos = Vec(pc.x, floorTop + ph / 2, pc.z), size = along and Vec(PANEL, ph, tread) or Vec(tread, ph, PANEL),
                              material = "concrete" }
      end
      -- the hatch: over the flight's upper two thirds (headroom on the way up)
      local third = run / 3
      if along then
        hatch = start == 0 and { lo = Vec(t.lo.x, 0, t.lo.z + third), hi = Vec(hi.x, 0, hi.z) } or { lo = Vec(t.lo.x, 0, t.lo.z), hi = Vec(hi.x, 0, hi.z - third) }
      else
        hatch = start == 0 and { lo = Vec(t.lo.x + third, 0, t.lo.z), hi = Vec(hi.x, 0, hi.z) } or { lo = Vec(t.lo.x, 0, t.lo.z), hi = Vec(hi.x - third, 0, hi.z) }
      end
      break
    end
  end
  if not hatch then print("town.lua: no clear wall inside the top storey for the flight to the roof; the outside stairs only") end
end
local function roofSlab(x0, z0, x1, z1)
  if x1 - x0 < 0.05 or z1 - z0 < 0.05 then return end
  parts[#parts + 1] = { pos = Vec((x0 + x1) / 2, roofY + 0.1, (z0 + z1) / 2), size = Vec(x1 - x0, 0.2, z1 - z0), material = "concrete" }
end
if hatch then -- four slabs round the hole, touching face to face (they bond)
  roofSlab(f.min.x, f.min.z, hatch.lo.x, f.max.z)
  roofSlab(hatch.hi.x, f.min.z, f.max.x, f.max.z)
  roofSlab(hatch.lo.x, f.min.z, hatch.hi.x, hatch.lo.z)
  roofSlab(hatch.lo.x, hatch.hi.z, hatch.hi.x, f.max.z)
else
  roofSlab(f.min.x, f.min.z, f.max.x, f.max.z)
end
-- the stairs: a step per riser, the stairwell's width
for _, s in ipairs(plan.stairs) do
  local d = s.top - s.bottom
  local run = Vec(d.x, 0, d.z)
  local len = run:length()
  local dir = run * (1 / math.max(len, 0.01))
  local wide = math.abs(dir.x) > 0.5 and (s.rect.max.z - s.rect.min.z) or (s.rect.max.x - s.rect.min.x)
  local n = s.risers or 15
  local rise, tread = (s.top.y - s.bottom.y) / n, len / n
  -- guardrails (Kees 10 Dec: "both stairs should have the guardrails"; the PC check found no inside flight to the roof
  -- in the town houses, so the second kind is this one, between the storeys): a side of the flight with no wall along
  -- it gets a low wall, a PANEL-thick piece per step 0.9 m over it, touching the step face to face (it bonds and breaks
  -- with the house, as the roof flight's)
  local alongX = math.abs(dir.x) > 0.5
  local PANEL = 0.08
  local open = {}
  for _, side in ipairs({ -1, 1 }) do
    local edge = alongX and (side < 0 and s.rect.min.z or s.rect.max.z) or (side < 0 and s.rect.min.x or s.rect.max.x)
    local a0, a1 = alongX and s.rect.min.x or s.rect.min.z, alongX and s.rect.max.x or s.rect.max.z
    local walled = false
    for _, p in ipairs(parts) do
      local plo, phi = p.pos - p.size * 0.5, p.pos + p.size * 0.5
      local c0, c1 = alongX and plo.z or plo.x, alongX and phi.z or phi.x -- across the flight
      local b0, b1 = alongX and plo.x or plo.z, alongX and phi.x or phi.z -- along it
      if phi.y > s.bottom.y + 0.5 and plo.y < s.top.y - 0.5 and c1 > edge + side * 0.02 - 0.12 and c0 < edge + side * 0.02 + 0.12
        and math.min(b1, a1) - math.max(b0, a0) > (a1 - a0) * 0.5 then walled = true; break end
    end
    if not walled then open[#open + 1] = side end
  end
  local stepW = wide - PANEL * #open
  local across0 = alongX and (s.rect.min.z + s.rect.max.z) / 2 or (s.rect.min.x + s.rect.max.x) / 2
  local shift = 0
  for _, side in ipairs(open) do shift = shift - side * PANEL / 2 end
  for i = 1, n - 1 do
    local mid = s.bottom + dir * (tread * (i - 0.5))
    local h = rise * i
    local size = alongX and Vec(tread, h, stepW) or Vec(stepW, h, tread)
    local c = alongX and Vec(mid.x, 0, across0 + shift) or Vec(across0 + shift, 0, mid.z)
    parts[#parts + 1] = { pos = Vec(c.x, s.bottom.y + h / 2, c.z), size = size, material = "concrete" }
    for _, side in ipairs(open) do
      local pa = across0 + side * (wide / 2 - PANEL / 2)
      local ph = h + 0.9
      local pc = alongX and Vec(mid.x, 0, pa) or Vec(pa, 0, mid.z)
      parts[#parts + 1] = { pos = Vec(pc.x, s.bottom.y + ph / 2, pc.z), size = alongX and Vec(tread, ph, PANEL) or Vec(PANEL, ph, tread),
                            material = "concrete" }
    end
  end
  print(string.format("town.lua: stairs between storeys, %d riser(s), guardrail wall on %d open side(s)", n, #open))
end

-- the outside stairs (Kees 9 Dec 20:09): a flight up the house's far side (+x of the footprint), from the street end
-- (-z) to the back, its top step at the roof; part of the house, so it bonds to the wall and breaks with it
-- the outer wall's outside face (the footprint runs along the outer walls' centre lines, HouseKit.h): the fire escape
-- stands against this, not against the centre line (PC check 10 Dec: lane A by the wall had the wall's outer half
-- and its window heads over it, so the low-room rays read a roof and the body dropped into a crawl 9 times a climb)
local wallX = f.max.x
for _, p in ipairs(parts) do wallX = math.max(wallX, p.pos.x + p.size.x / 2) end
local escape = {} -- the fire escape's steel pieces in the plan's frame: static, not part of the breakable house
if K.STAIRS_OUT == 2 then
  -- Kees 10 Dec: "the stairs outside of those buildings should be like escape stairs ... fixed to the wall, not like a
  -- literal triangle with the jagged edges". Switchback flights of open treads in two lanes along the house's +x wall
  -- (lane A by the wall goes up toward +z, lane B outside it comes back), a landing across both lanes at each turn,
  -- the last one at the roof's edge; posts down to the ground at the landings, a rail round each landing's outside.
  local depth = f.max.z - f.min.z
  local h = roofY + 0.2 - lowest
  local LAND, TREAD, WD = 1.1, 0.28, K.STAIR_W
  local maxRisers = math.max(4, math.floor((depth - 2 * LAND - 0.4) / TREAD) + 1)
  local nf = math.max(2, math.ceil(h / ((maxRisers) * 0.21)))
  local r = math.max(3, math.ceil(h / nf / 0.2))
  local rise = h / nf / r
  local L = (r - 1) * TREAD -- the treads between two landings (the r-th riser steps onto the landing)
  local zS0 = f.min.z + 0.2 -- the south landing's near edge; the flights run from zS0 + LAND
  local zA = zS0 + LAND
  local zN0 = zA + L -- the north landing's near edge
  local xA, xB, xOut = wallX + WD / 2, wallX + WD * 1.5, wallX + 2 * WD
  local function piece(cx, cy, cz, sx, sy, sz) escape[#escape + 1] = { pos = Vec(cx, cy, cz), size = Vec(sx, sy, sz) } end
  -- a sloped bar from a to b (plan frame), 5 cm square: the handrails along the flights (Kees 10 Dec: guardrails)
  local function bar(a, b) escape[#escape + 1] = { from = a, to = b, thick = 0.05 } end
  for i = 1, nf do
    local y0 = lowest + (i - 1) * h / nf
    local up = (i % 2 == 1) -- odd flights in lane A toward +z, even ones in lane B toward -z
    for j = 1, r - 1 do
      local zc = up and (zA + TREAD * (j - 0.5)) or (zN0 - TREAD * (j - 0.5))
      -- each step a closed steel box one riser tall (tread plate + riser), not a thin open tread: the player's low-room
      -- rays looked up from under the open treads ahead, read the next tread's underside as a roof 0.15 m over the step
      -- and crawled (PC check 10 Dec: on hands and knees, stuck at 2.7 m). Closed risers block the low ray, so no roof.
      piece(up and xA or xB, y0 + rise * (j - 0.5), zc, WD - 0.04, rise, TREAD + 0.004)
    end
    -- the landing at its top, across both lanes
    local yl = y0 + h / nf
    local zl = up and (zN0 + LAND / 2) or (zS0 + LAND / 2)
    piece(wallX + WD, yl - 0.04, zl, 2 * WD, 0.08, LAND)
    -- its rail: the outside and the far end, a top bar 1 m up and a middle bar (PC check 10 Dec: 1 m solid panels
    -- looked like boxes, not railings); the posts below hold them
    local zEnd = up and (zl + LAND / 2 - 0.03) or (zl - LAND / 2 + 0.03)
    for _, ry in ipairs({ 1.0, 0.5 }) do
      piece(xOut - 0.03, yl + ry, zl, 0.05, 0.05, LAND)
      piece(wallX + WD, yl + ry, zEnd, 2 * WD, 0.05, 0.05)
    end
    piece(wallX + 0.05, yl + 0.5, zEnd, 0.05, 1.0, 0.05) -- the far end's wall-side post
    piece(xOut - 0.03, yl + 0.5, zEnd, 0.05, 1.0, 0.05)   -- its outer corner post
    -- posts down to the ground under its outer corners
    for _, dz in ipairs({ -LAND / 2 + 0.05, LAND / 2 - 0.05 }) do
      piece(xOut - 0.05, lowest + (yl - lowest) / 2, zl + dz, 0.08, yl - lowest, 0.08)
    end
    -- the flight's handrails (Kees 10 Dec: "guardrails on the stairs"): along its open sides, a top rail 0.9 m over the
    -- step noses and a middle one at 0.45, sloped with the flight, on posts every third step. Lane A (by the wall) has
    -- its open side toward lane B; lane B has both (toward lane A and the outside). The rails run between the two
    -- landings only, so the way on and off each landing stays open.
    local zLo, zHi = up and zA or zN0, up and zN0 or zA -- the flight's bottom and top ends (z)
    local yLo, yHi = y0 + rise, yl -- the first step's nose and the landing
    local sides = up and { wallX + WD - 0.04 } or { wallX + WD + 0.04, xOut - 0.03 }
    for _, x in ipairs(sides) do
      for _, ry in ipairs({ 0.9, 0.45 }) do bar(Vec(x, yLo + ry, zLo), Vec(x, yHi + ry, zHi)) end
      for j = 1, r - 1, 3 do
        local zc = up and (zA + TREAD * (j - 0.5)) or (zN0 - TREAD * (j - 0.5))
        local hp = 0.9 + rise * 0.5 -- (to the rail over the step's middle)
        piece(x, y0 + rise * j + hp / 2, zc, 0.04, hp, 0.04)
      end
    end
  end
elseif K.STAIRS_OUT ~= 0 then
  local depth = f.max.z - f.min.z
  local h = roofY + 0.2 - lowest
  local n = math.max(6, math.ceil(h / 0.21))
  local rise, tread = h / n, math.min(0.3, (depth - 0.4) / n)
  for i = 1, n do
    local hh = rise * i
    parts[#parts + 1] = { pos = Vec(wallX + K.STAIR_W / 2, lowest + hh / 2, f.min.z + 0.2 + tread * (i - 0.5)),
                          size = Vec(K.STAIR_W, hh, tread), material = "concrete" }
  end
end

-- where the houses go (Kees 9 Dec 20:47: "it doesn't really look like a town ... houses inside of the base"): along both
-- sides of each street from the loop round the park out toward the base's gate (_mapgen.lua ringmap, shared.cb.RING),
-- fronts to the street behind a pavement; the far side mirrored (its front to the street too) and staggered. Worked out
-- for the street to the base at +x (it runs along x at z = -gateOff) and turned a quarter for the other three.
local RING = shared.cb.RING or { radius = 58, park = 16, loop = 6, road = 6, gateOff = 7 }
local lift = 0.05 - lowest -- the lowest floor on the field's top
local W = wallX - f.min.x + (K.STAIRS_OUT == 2 and 2 * K.STAIR_W or K.STAIRS_OUT ~= 0 and K.STAIR_W or 0)
local kerbN, kerbS = -RING.gateOff + RING.road / 2, -RING.gateOff - RING.road / 2
local x0 = RING.park + RING.loop + K.FROM
local plots = {} -- {base = Vec (the plan's origin), mirror = bool}
for j = 0, math.max(1, math.floor(K.PER_SIDE + 0.5)) - 1 do
  local along = j * (W + K.GAP)
  -- the near side (+z of the street): the plan as made, its street side (min z) at the kerb + setback
  plots[#plots + 1] = { base = Vec(x0 + along - f.min.x, lift, kerbN + K.SETBACK - f.min.z), mirror = false }
  -- the far side: mirrored in z (z -> -z), its street side (then -min z) at the far kerb - setback
  plots[#plots + 1] = { base = Vec(x0 + K.STAGGER + along - f.min.x, lift, kerbS - K.SETBACK + f.min.z), mirror = true }
end
do -- every house must stay clear of the bases (their walls start RING.radius - 10 out) and the next street
  local reach = x0 + K.STAGGER + (math.max(1, math.floor(K.PER_SIDE + 0.5))) * (W + K.GAP) - K.GAP
  if reach > RING.radius - 11 then
    print(string.format("town.lua: the houses reach %.1f m out, into the bases' walls at %.1f m: fewer PER_SIDE or a smaller GAP", reach, RING.radius - 10))
  end
  local deep = kerbN + K.SETBACK + (f.max.z - f.min.z)
  if deep > x0 - 0.5 then print(string.format("town.lua: the near-side houses reach %.1f m across, over the next street at %.1f m", deep, x0)) end
end
local function turn(v, k) -- a quarter turn k times about y (x, z) -> (-z, x)
  for _ = 1, k do v = Vec(-v.z, v.y, v.x) end
  return v
end
shared.cb.town = {}
-- the houses from above for the lobby's map picture (map_preview.lua): the footprint's corners about the middle
shared.cb.townLayout = { square = x0, road = kerbN + K.SETBACK, min = Vec(f.min.x, 0, f.min.z), max = Vec(f.max.x, 0, f.max.z), houses = {} }
shared.cb.townTurn = TURN -- (zz_proof.lua ring: the blast spot turns with the house)
local count, roofs = 0, {}
local posts, roomLights = 0, 0
-- a house in the way of a diagonal base's street (G506: the Ring with 5 to 8 bases, _mapgen.lua RING.diagonals) is left
-- out: its footprint (square to the map) against points along the street every metre, the street's half width round each
local function onDiagonal(centre, w, d)
  local hw, hd = w / 2 + 1.0, d / 2 + 1.0 -- (a pavement's worth clear)
  for _, st in ipairs(RING.diagonals or {}) do
    local len = (st.b - st.a):length()
    local n = math.max(1, math.floor(len))
    for i = 0, n do
      local q = st.a + (st.b - st.a) * (i / n)
      if math.abs(q.x - centre.x) < hw + st.half and math.abs(q.z - centre.z) < hd + st.half then return true end
    end
  end
  return false
end
local skipped = 0
local OUTDOOR = { garden = true, terrace = true, pool = true, shed = true, brandgang = true, stair = true, drive = true, parking = true }
for k = 0, 3 do
  for j, plot in ipairs(plots) do
    local base, m = plot.base, plot.mirror and -1 or 1
    local list = {}
    for _, p in ipairs(parts) do
      local size = (k % 2 == 1) and Vec(p.size.z, p.size.y, p.size.x) or p.size
      list[#list + 1] = { pos = turn(Vec(p.pos.x, p.pos.y, p.pos.z * m) + base, k), size = size, material = p.material, chunk = p.chunk }
    end
    -- the structure's middle: the footprint's
    local centre = turn(Vec((f.min.x + f.max.x) / 2, 0, m * (f.min.z + f.max.z) / 2) + base, k)
    do
      local fw, fd = f.max.x - f.min.x, f.max.z - f.min.z
      if k % 2 == 1 then fw, fd = fd, fw end
      if onDiagonal(centre, fw, fd) then
        skipped = skipped + 1
        print(string.format("town.lua: house %d.%d left out: a diagonal base's street runs through it", k + 1, j))
        goto nextPlot
      end
    end
    for _, p in ipairs(list) do p.pos = p.pos - centre end
    if TURN ~= 0 then -- every part turned the same about the house's middle: bonded in that frame (the engine's square-on path)
      local a = math.rad(TURN)
      local c, sn = math.cos(a), math.sin(a)
      for _, p in ipairs(list) do
        p.pos = Vec(p.pos.x * c + p.pos.z * sn, p.pos.y, -p.pos.x * sn + p.pos.z * c)
        p.rotation = Vec(0, TURN, 0)
      end
    end
    -- the fire escape: static steel boxes beside the house (axis-aligned with the house: square-on or a quarter turn)
    local function place(v) -- a point of the plan's frame into the world, as the house's parts
      local w = turn(Vec(v.x, v.y, v.z * m) + base, k)
      if TURN ~= 0 then
        local a = math.rad(TURN)
        local d = w - centre
        w = centre + Vec(d.x * math.cos(a) + d.z * math.sin(a), d.y, -d.x * math.sin(a) + d.z * math.cos(a))
      end
      return w
    end
    for _, e in ipairs(escape) do
      if e.from then
        -- a sloped bar: a box long in its own z, turned so that z runs from one end to the other (the turn that takes
        -- +z onto the way, about the axis square to both)
        local a, b = place(e.from), place(e.to)
        local d = b - a
        local len = d:length()
        if len > 0.01 then
          local u = d * (1 / len)
          local ax = Vec(-u.y, u.x, 0) -- (+z) x u
          local sn = ax:length()
          local q
          if sn < 1e-4 then q = { x = 0, y = (u.z < 0) and 1 or 0, z = 0, w = (u.z < 0) and 0 or 1 }
          else
            local ang = math.atan(sn, u.z)
            local h = math.sin(ang / 2) / sn
            q = { x = ax.x * h, y = ax.y * h, z = 0, w = math.cos(ang / 2) }
          end
          physics.box { pos = (a + b) * 0.5, size = Vec(e.thick, e.thick, len), quat = q, color = Vec(0.3, 0.32, 0.35),
                        static = true, material = STEEL_SOUND }
        end
      else
        local size = (k % 2 == 1) and Vec(e.size.z, e.size.y, e.size.x) or e.size
        physics.box { pos = place(e.pos), size = size, yaw = TURN, color = Vec(0.3, 0.32, 0.35), static = true, material = STEEL_SOUND }
      end
    end
    -- on the walls' layer, as the bases' walls (arena.lua): the camera's see-through clears a house's walls, floors and
    -- roof between you and the camera, so hiding inside one is useful (Kees 9 Dec 19:44: "the houses do not become
    -- transparent"). Without it they were on the first layer, which the fade leaves solid.
    local id, why = breakable.structure { pos = centre, parts = list, ground = true, sturdiness = 4, layers = WALLS }
    local name = string.format("house %d.%d%s", k + 1, j, plot.mirror and " (far side)" or "")
    if id then
      shared.cb.town[#shared.cb.town + 1] = { structure = id, centre = centre }
      -- hammer and C4 count its walls as the base's (arena.lua shared.cb.addStanding; Kees 15 Dec)
      local walls = shared.cb.addStanding and shared.cb.addStanding(centre, list, TURN) or 0
      if j == 1 and k == 0 then print(string.format("town.lua: %s: %d wall parts the sledgehammer counts hits on", name, walls)) end
      local st, tot = breakable.standing(id)
      print(string.format("town.lua: %s: %d boxes, %.0f%% held up", name, #list, tot > 0 and 100 * st / tot or 0))
      count = count + #list
      roofs[#roofs + 1] = Vec(centre.x, roofY + 0.2 + lift, centre.z)
      local w, d = f.max.x - f.min.x, f.max.z - f.min.z
      shared.cb.townLayout.houses[#shared.cb.townLayout.houses + 1] = { x = centre.x, z = centre.z, w = (k % 2 == 1) and d or w, d = (k % 2 == 1) and w or d }
      if shared.cb.noGrassRect then -- (the house and its outside stairs: no grass through the floors)
        local sw = (K.STAIRS_OUT == 2 and 2 or 1) * K.STAIR_W
        local hw, hd = ((k % 2 == 1) and d or w) / 2 + sw + 0.3, ((k % 2 == 1) and w or d) / 2 + sw + 0.3
        shared.cb.noGrassRect(centre.x - hw, centre.z - hd, centre.x + hw, centre.z + hd)
      end
      -- a ceiling light in each room (the plan's rooms: x along the street, z away from it, per storey)
      if K.ROOM_LIGHTS ~= 0 and shared.cb.addLamp then
        local SH = plan.storeyHeight or 2.9
        for _, room in ipairs(plan.rooms or {}) do
          if not OUTDOOR[room.kind or ""] and (room.area or 0) >= K.ROOM_MIN_M2 and room.rects and room.rects[1] then
            local big, bigA = nil, -1
            for _, r in ipairs(room.rects) do
              local a = (r.max.x - r.min.x) * (r.max.z - r.min.z)
              if a > bigA then big, bigA = r, a end
            end
            local y = (room.storey or 0) * SH + SH - 0.5
            if y < roofY - 0.1 then
              shared.cb.addLamp(place(Vec((big.min.x + big.max.x) / 2, y, (big.min.z + big.max.z) / 2)),
                { intensity = K.ROOM_LIGHT, range = K.ROOM_RANGE, color = Vec(1, 0.86, 0.62),
                  inverseSquare = K.ROOM_FALLOFF == 1 })
              roomLights = roomLights + 1
            end
          end
        end
      end
    else
      print("town.lua: " .. name .. " not built: " .. tostring(why))
    end
    ::nextPlot::
  end
end
if skipped > 0 then print(string.format("town.lua: %d houses left out for the diagonal bases' streets", skipped)) end
-- the street lamps: one at the near end of each street on its near pavement, one at the far end on the other side
if K.POSTS ~= 0 and shared.cb.addLamp then
  local POST = "POLYGON_Office/SM_Prop_LampPost_01"
  local pm = models.load(POST)
  -- (BUILD 16 Dec: a PC without that pack in CB's assets had no lamp posts at all, so none to knock over): our own
  -- plain stand-in then (models/lamp_post_standin.obj, 4.2 m, its arm along +Z: toward the street)
  if not pm then
    pm = models.load("models/lamp_post_standin.obj")
    print("town.lua: " .. POST .. " is not installed; the lamp posts are the stand-in models/lamp_post_standin.obj")
  end
  local lo, hi = Vec(0, 0, 0), Vec(0, 4.5, 0)
  if pm then lo, hi = models.bounds(pm) end
  local far = x0 + K.STAGGER + (math.max(1, math.floor(K.PER_SIDE + 0.5))) * (W + K.GAP) - K.GAP - 1.0
  local midZ = (kerbN + kerbS) / 2
  -- the spots along a street: from its near end to its far end every POST_EVERY_M, the sides taking turns (the ends
  -- as before: the near end on the north pavement, the far end on the south one)
  local spots = {}
  local len = far - (x0 + 1.0)
  local n = math.max(1, math.floor(len / math.max(4, K.POST_EVERY_M) + 0.5))
  for i = 0, n do
    local x = x0 + 1.0 + len * i / n
    spots[#spots + 1] = { x, (i % 2 == 0) and (kerbN + 0.6) or (kerbS - 0.6) }
  end
  if #spots % 2 == 1 then spots[#spots][2] = kerbS - 0.6 end -- (the far end on the south side, as it was)
  for k = 0, 3 do
    for _, p in ipairs(spots) do
      local foot = turn(Vec(p[1], 0.05, p[2]), k)
      local toStreet = turn(Vec(0, 0, midZ - p[2]), k):normalized()
      local lampYaw = math.deg(math.atan(toStreet.x, toStreet.z))
      local lampInst = pm and models.spawn(pm, { pos = foot - Vec(0, lo.y, 0), yaw = lampYaw, group = "Town/Lamp posts" }) or nil
      local lampBody = physics.box { pos = foot + Vec(0, 2, 0), size = Vec(0.2, 4, 0.2), static = true, visible = false }
      knockLamp({ inst = lampInst, body = lampBody, spawn = foot - Vec(0, lo.y, 0), foot = foot, yaw = lampYaw, kind = "lamp", radius = 0.25 })
      shared.cb.addLamp(postLight(foot, toStreet, (hi.y - lo.y) - 0.35),
        { intensity = K.POST_LIGHT, range = K.POST_RANGE, kind = "street", inverseSquare = K.POST_FALLOFF == 1 })
      posts = posts + 1
    end
  end
  -- the loop street round the park too (G593: "along every road"): on its park side, every POST_EVERY_M
  local P = RING.park or 16
  local nLoop = math.max(1, math.floor((2 * P) / math.max(4, K.POST_EVERY_M) + 0.5))
  for k = 0, 3 do
    for i = 0, nLoop - 1 do -- (the corner after the last is the next side's first)
      local foot = turn(Vec(-P + 2 * P * i / nLoop, 0.05, P - 0.6), k)
      local toStreet = turn(Vec(0, 0, 1), k)
      local lampYaw = math.deg(math.atan(toStreet.x, toStreet.z))
      local lampInst = pm and models.spawn(pm, { pos = foot - Vec(0, lo.y, 0), yaw = lampYaw, group = "Town/Lamp posts" }) or nil
      local lampBody = physics.box { pos = foot + Vec(0, 2, 0), size = Vec(0.2, 4, 0.2), static = true, visible = false }
      knockLamp({ inst = lampInst, body = lampBody, spawn = foot - Vec(0, lo.y, 0), foot = foot, yaw = lampYaw, kind = "lamp", radius = 0.25 })
      shared.cb.addLamp(postLight(foot, toStreet, (hi.y - lo.y) - 0.35), { intensity = K.POST_LIGHT, range = K.POST_RANGE, kind = "street", inverseSquare = K.POST_FALLOFF == 1 })
      posts = posts + 1
    end
  end
end
print(string.format("town.lua: %d street lamps, %d room lights", posts, roomLights))
-- crates come down on the roofs too (Kees 9 Dec 20:09; crates.lua's zones, a small one on each roof)
if K.ROOF_DROPS ~= 0 and shared.cb.addDropZone then
  for i, r in ipairs(roofs) do shared.cb.addDropZone({ name = "roof " .. i, pos = r, radius = 1.5, kind = "side", cap = 1 }) end
end
print(string.format("town.lua: %d %s houses (%d homes each, %d storeys, %.1f x %.1f m), %d boxes in all, top %.1f m%s",
  #shared.cb.town, KIND, 2, plan.storeys, f.max.x - f.min.x, f.max.z - f.min.z, count, roofY + 0.2 + lift,
  K.STAIRS_OUT ~= 0 and ", stairs up the outside to the roofs" or ""))

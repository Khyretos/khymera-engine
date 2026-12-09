-- town.lua: the Ring map's town (Kees 2026-12-08: "a destructible town in the middle", on the engine's house kit, G433).
-- Four houses from house.plan, one in each corner between the roads from the gates to the square, the same plan turned a
-- quarter each time (every base sees the same town). Each house is one breakable structure (arena.lua's kind: bonded
-- where boxes touch, carried down to the ground), so slaps, guns and C4 take it apart as they do the bases.
-- What is built of the plan: every layer of the walls, the inner walls and the floors, the lintels, a flat concrete roof
-- (the plan's pieces kept are square to the house, so the pitched roof and gables are left out; town.TURN turns a whole house) and the stairs as
-- steps. Left out: window frames and panes, doors (open doorways), fences, sheds and pools.
-- Tunables: Inspector > Game settings > Town.
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)
local okWalls, WALLS = pcall(physics.layer, "Walls")
if not okWalls or WALLS == 0 then WALLS = nil end

local LEVEL = khy.option("level") or (shared.cb and shared.cb.setup and shared.cb.setup.map) or "arena"
if LEVEL ~= "ring" or not (house and house.plan) or not breakable then return end

local K = tune.table("town", { -- Inspector > Game settings > Town (editor-first)
  KIND = 2, -- 1 row, 2 semi (twee-onder-een-kap), 3 villa
  SEED = 3, -- the plan's seed (sizes, which way the first home faces)
  ROAD = 6.5, -- m from the middle of a road to the front of a house
  SQUARE = 9, -- m from the middle to a house's near side
  CHUNK = 1.2, -- m: brick and block chip into pieces this big (0: whole boxes)
  TURN = 0, -- degrees each house is turned on its plot, about its own middle (G499: turned parts bond like square-on ones)
}, "Town")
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

-- the flat roof over the footprint, on the top storey's walls
local f = plan.footprint
local roofY = top -- on the top storey's walls (their tops: the highest box kept)
parts[#parts + 1] = { pos = Vec((f.min.x + f.max.x) / 2, roofY + 0.1, (f.min.z + f.max.z) / 2),
                      size = Vec(f.max.x - f.min.x, 0.2, f.max.z - f.min.z), material = "concrete" }
-- the stairs: a step per riser, the stairwell's width
for _, s in ipairs(plan.stairs) do
  local d = s.top - s.bottom
  local run = Vec(d.x, 0, d.z)
  local len = run:length()
  local dir = run * (1 / math.max(len, 0.01))
  local wide = math.abs(dir.x) > 0.5 and (s.rect.max.z - s.rect.min.z) or (s.rect.max.x - s.rect.min.x)
  local n = s.risers or 15
  local rise, tread = (s.top.y - s.bottom.y) / n, len / n
  for i = 1, n - 1 do
    local mid = s.bottom + dir * (tread * (i - 0.5))
    local h = rise * i
    local size = math.abs(dir.x) > 0.5 and Vec(tread, h, wide) or Vec(wide, h, tread)
    parts[#parts + 1] = { pos = Vec(mid.x, s.bottom.y + h / 2, mid.z), size = size, material = "concrete" }
  end
end

-- where the house goes: its footprint's front-left corner at (SQUARE, ROAD) in the +x +z corner, the street side (-z
-- in the plan) to the road along x; the other three turned a quarter each about the middle
local lift = 0.05 - lowest -- the lowest floor on the field's top
local base = Vec(K.SQUARE - f.min.x, lift, K.ROAD - f.min.z)
local function turn(v, k) -- a quarter turn k times about y (x, z) -> (-z, x)
  for _ = 1, k do v = Vec(-v.z, v.y, v.x) end
  return v
end
shared.cb.town = {}
-- the houses from above for the lobby's map picture (map_preview.lua): the footprint's corners about the middle
shared.cb.townLayout = { square = K.SQUARE, road = K.ROAD, min = Vec(f.min.x, 0, f.min.z), max = Vec(f.max.x, 0, f.max.z) }
shared.cb.townTurn = TURN -- (zz_proof.lua ring: the blast spot turns with the house)
local count = 0
for k = 0, 3 do
  local list = {}
  for _, p in ipairs(parts) do
    local size = (k % 2 == 1) and Vec(p.size.z, p.size.y, p.size.x) or p.size
    list[#list + 1] = { pos = turn(p.pos + base, k), size = size, material = p.material, chunk = p.chunk }
  end
  -- the structure's middle: the footprint's
  local centre = turn(Vec((f.min.x + f.max.x) / 2, 0, (f.min.z + f.max.z) / 2) + base, k)
  for _, p in ipairs(list) do p.pos = p.pos - centre end
  if TURN ~= 0 then -- every part turned the same about the house's middle: bonded in that frame (the engine's square-on path)
    local a = math.rad(TURN)
    local c, s = math.cos(a), math.sin(a)
    for _, p in ipairs(list) do
      p.pos = Vec(p.pos.x * c + p.pos.z * s, p.pos.y, -p.pos.x * s + p.pos.z * c)
      p.rotation = Vec(0, TURN, 0)
    end
  end
  -- on the walls' layer, as the bases' walls (arena.lua): the camera's see-through clears a house's walls, floors and
  -- roof between you and the camera, so hiding inside one is useful (Kees 9 Dec 19:44: "the houses do not become
  -- transparent"). Without it they were on the first layer, which the fade leaves solid.
  local id, why = breakable.structure { pos = centre, parts = list, ground = true, sturdiness = 4, layers = WALLS }
  if id then
    shared.cb.town[#shared.cb.town + 1] = { structure = id, centre = centre }
    local st, tot = breakable.standing(id)
    print(string.format("town.lua: house %d: %d boxes, %.0f%% held up", k + 1, #list, tot > 0 and 100 * st / tot or 0))
    count = count + #list
  else
    print("town.lua: house " .. (k + 1) .. " not built: " .. tostring(why))
  end
end
print(string.format("town.lua: %d %s houses (%d homes each, %d storeys, %.1f x %.1f m), %d boxes in all, top %.1f m",
  #shared.cb.town, KIND, 2, plan.storeys, f.max.x - f.min.x, f.max.z - f.min.z, count, roofY + 0.2 + lift))

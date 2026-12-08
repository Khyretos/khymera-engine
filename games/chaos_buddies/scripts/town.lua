-- town.lua: the Ring map's town (Kees 2026-12-08: "a destructible town in the middle", on the engine's house kit, G433).
-- Four houses from house.plan, one in each corner between the roads from the gates to the square, the same plan turned a
-- quarter each time (every base sees the same town). Each house is one breakable structure (arena.lua's kind: bonded
-- where boxes touch, carried down to the ground), so slaps, guns and C4 take it apart as they do the bases.
-- What is built of the plan: the walls' brick and block layers, the inner walls, the concrete floors, the lintels and a
-- flat concrete roof (breakable.structure takes boxes square to the world, so the pitched roof and gables are left out),
-- and the stairs as steps. Left out: plaster, cavity insulation and screed (thin layers: more pieces for nothing a
-- player sees), window frames and panes, doors (open doorways), fences, sheds and pools.
-- Tunables: Inspector > Game settings > Town.

local LEVEL = khy.option("level") or (shared.cb and shared.cb.setup and shared.cb.setup.map) or "arena"
if LEVEL ~= "ring" or not (house and house.plan) or not breakable then return end

local K = tune.table("town", { -- Inspector > Game settings > Town (editor-first)
  KIND = 2, -- 1 row, 2 semi (twee-onder-een-kap), 3 villa
  SEED = 3, -- the plan's seed (sizes, which way the first home faces)
  ROAD = 6.5, -- m from the middle of a road to the front of a house
  SQUARE = 9, -- m from the middle to a house's near side
  CHUNK = 1.2, -- m: brick and block chip into pieces this big (0: whole boxes)
}, "Town")
local KIND = ({ "row", "semi", "villa" })[math.floor(K.KIND + 0.5)] or "semi"

local KEEP = { wall = true, party = true, inner = true, floor = true, lintel = true }
local MATERIAL = { brick = "town_brick", calcium_silicate = "town_block", gypsum_block = "town_block", concrete = "concrete" }

local plan = house.plan { type = KIND, units = 2, seed = math.floor(K.SEED) }
-- a piece square to the world: its box from above (a wall along z has its run turned a quarter)
local function square(p)
  local q = p.quat or { x = 0, y = 0, z = 0, w = 1 }
  if math.abs(q.x) > 0.01 or math.abs(q.z) > 0.01 then return nil end -- pitched
  local turned = math.abs(math.abs(q.y) - 0.7071) < 0.02
  if not turned and math.abs(q.y) > 0.02 then return nil end
  return turned and Vec(p.size.z, p.size.y, p.size.x) or p.size
end

local parts, lowest, top = {}, 1e9, -1e9
for _, p in ipairs(plan.pieces) do
  local mat = MATERIAL[p.material]
  if KEEP[p.role] and mat then
    local size = square(p)
    if size then
      parts[#parts + 1] = { pos = p.pos, size = size, material = mat, chunk = (mat ~= "concrete" and K.CHUNK > 0) and K.CHUNK or nil }
      lowest = math.min(lowest, p.pos.y - size.y / 2)
      top = math.max(top, p.pos.y + size.y / 2)
    end
  end
end
-- the flat roof over the footprint, on the top storey's walls
local f = plan.footprint
local roofY = plan.storeys * plan.storeyHeight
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
  local id, why = breakable.structure { pos = centre, parts = list, ground = true, sturdiness = 4 }
  if id then
    shared.cb.town[#shared.cb.town + 1] = { structure = id, centre = centre }
    count = count + #list
  else
    print("town.lua: house " .. (k + 1) .. " not built: " .. tostring(why))
  end
end
print(string.format("town.lua: %d %s houses (%d homes each, %d storeys, %.1f x %.1f m), %d boxes in all, top %.1f m",
  #shared.cb.town, KIND, 2, plan.storeys, f.max.x - f.min.x, f.max.z - f.min.z, count, roofY + 0.2 + lift))

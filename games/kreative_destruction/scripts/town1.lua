-- town1.lua: town 1, the beginner town (G645, G422 layout v8: Kees approved 8 Dec 11:43, docs/design/town1-layout.md).
-- Built from levels/town1.layout.json (its Lua copy 00_town1_layout.lua, made by tools/town1_layout_lua.py): the ring
-- road, the house streets and the yard avenue with the Synty road tiles, the car-free park with its lake and
-- speeltuin, the drempels, and 18 homes from the engine's house kit (house.plan, G433): 12 rijtjeshuizen in rows of 3,
-- 4 twee-onder-een-kap homes in 2 buildings and 2 villas facing each other. Each building is one breakable structure:
-- every wall and floor one box its whole thickness (the layers merged, as Chaos Buddies' town: they bond face to face),
-- the pitched roof's slopes turned parts.
--
-- town.lua calls shared.town1.build() / .start() in place of its old placeholder town (KHY_OPTION_TOWN_LAYOUT=old: the
-- old one, the before). What you can edit: the layout JSON (where everything is), T below (how it is built).
local L = shared.town1Layout
if not L or not (house and house.plan) or not (breakable and breakable.structure) then return end

-- Tunables (editor-first: Inspector > Game settings > Town 1).
local T = (tune and tune.table) and tune.table("town1", {
  CHUNK = 1.2,        -- m: brick and block chip into pieces this big (0: whole boxes)
  GROUND_MARGIN = 40, -- m of grass round the town's box
  FLOOR_Y = -0.25,    -- the road floor boxes' middle (0.5 m thick, top at 0)
  ROAD_LIFT = 0.02,   -- the road boxes' tops this far over the grass (G628: two tops at one height fight in stripes)
  TILE_LIFT = 0.03,   -- the Synty road tiles' tops over their road box
  LAKE_DEPTH = 1.6,   -- m
  BUMP_HEIGHT = 0.08, -- m: a drempel's top over the road
  BUMP_LENGTH = 2.4,  -- m along the road
  ROOF_JOIN = 0.2,    -- m: a roof slope is joined to the walls its box comes this near
  ROOF_THICK = 0.16,  -- m: a pitched roof slope (tiles, battens, insulation, boarding as one part)
}, "Town 1") or {}
local O = Vec(L.origin[1], L.origin[2], L.origin[3])
local function at(p, y) return O + Vec(p[1], y or 0, p[2]) end -- the layout's (x, z) in the world

local MATERIAL = { brick = "brick", calcium_silicate = "brick", gypsum_block = "drywall", plaster = "drywall", concrete = "concrete",
                   screed = "concrete", insulation = "drywall", timber = "wood", wood = "wood", pantile = "roofing",
                   tile = "roofing", roof_tile = "roofing", roofing = "roofing", glass = "glass", frame = "frame", steel = "steel" }
local CHIPS = { brick = true }
-- What of a plan is built: walls, floors, lintels, the roof and the stairs. Window frames, panes, doors, rails, fences
-- and hedges are left out for now (loose in their openings they fell and knocked the villas' fronts down, cloud t1e).
local KEEP = { wall = true, party = true, inner = true, floor = true, lintel = true, roof = true, stair = true }

local function quatRotate(q, v) -- v turned by q {x, y, z, w}
  local qx, qy, qz, qw = q.x, q.y, q.z, q.w
  local tx = 2 * (qy * v.z - qz * v.y)
  local ty = 2 * (qz * v.x - qx * v.z)
  local tz = 2 * (qx * v.y - qy * v.x)
  return Vec(v.x + qw * tx + (qy * tz - qz * ty), v.y + qw * ty + (qz * tx - qx * tz), v.z + qw * tz + (qx * ty - qy * tx))
end

-- One building's parts from its house plan, in the plan's own space (x along the street, z away from it).
local function partsOf(plan)
  local groups, order, parts = {}, {}, {}
  for _, p in ipairs(plan.pieces or {}) do
    if not KEEP[p.role] then goto skip end
    local mat = MATERIAL[p.material] or "stone"
    local q = p.quat or { x = 0, y = 0, z = 0, w = 1 }
    local flat = math.abs(q.x) < 0.01 and math.abs(q.z) < 0.01
    local turned = flat and math.abs(math.abs(q.y) - 0.7071) < 0.02
    if flat and (turned or math.abs(q.y) < 0.02) then
      -- square to the house: merge a wall's (or floor's) layers into one box the whole thickness
      local size = turned and Vec(p.size.z, p.size.y, p.size.x) or p.size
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
    elseif p.material == "roof_tile" or p.role ~= "roof" then
      -- a roof slope (pitched): one turned part along its own axes, the tiles' layer as thick as all its layers (the
      -- timber, insulation and boarding under it left out: four thin parts a slope cost load time for nothing seen)
      local up = quatRotate(q, Vec(0, 1, 0))
      local thick = p.role == "roof" and (T.ROOF_THICK or 0.16) or p.size.y
      parts[#parts + 1] = { pos = p.pos - up * ((thick - p.size.y) / 2), size = Vec(p.size.x, thick, p.size.z), material = mat,
                            right = quatRotate(q, Vec(1, 0, 0)), up = up }
    end
    ::skip::
  end
  local roofs = #parts -- the roof slopes so far; the walls and floors come after them
  for _, key in ipairs(order) do
    local g = groups[key]
    parts[#parts + 1] = { pos = (g.lo + g.hi) * 0.5, size = g.hi - g.lo, material = g.mat,
                          chunk = (CHIPS[g.mat] and (T.CHUNK or 0) > 0) and T.CHUNK or nil }
  end
  -- A slope only touches the walls along an edge, so it held by nothing and slid off (the semis and villas, cloud run
  -- t1c): each one is joined to the walls and gables its box meets (breakable.structure joins, as a roof sheet on a
  -- wall's top edge).
  local reach = T.ROOF_JOIN or 0.2
  for i = 1, roofs do
    local r = parts[i]
    local fwd = r.right:cross(r.up)
    local h = Vec(0, 0, 0)
    for _, axis in ipairs({ { r.right, r.size.x }, { r.up, r.size.y }, { fwd, r.size.z } }) do
      local v, len = axis[1], axis[2] / 2
      h = h + Vec(math.abs(v.x), math.abs(v.y), math.abs(v.z)) * len
    end
    local rlo, rhi = r.pos - h - Vec(reach, reach, reach), r.pos + h + Vec(reach, reach, reach)
    local joins = {}
    for k = roofs + 1, #parts do
      local w = parts[k]
      local wlo, whi = w.pos - w.size * 0.5, w.pos + w.size * 0.5
      if wlo.x < rhi.x and whi.x > rlo.x and wlo.y < rhi.y and whi.y > rlo.y and wlo.z < rhi.z and whi.z > rlo.z
        and whi.y > r.pos.y - h.y - reach then
        joins[#joins + 1] = k
      end
    end
    r.joins = joins
  end
  return parts
end

-- Turned by the lot's yaw (0: the front faces -z, as the plan; 180: +z), about the plan's origin.
local function onLot(parts, yaw)
  if math.floor((yaw or 0) + 0.5) % 360 ~= 180 then return parts end
  local out = {}
  for i, p in ipairs(parts) do
    local q = { pos = Vec(-p.pos.x, p.pos.y, -p.pos.z), size = p.size, material = p.material, chunk = p.chunk, joins = p.joins }
    if p.right then q.right, q.up = Vec(-p.right.x, p.right.y, -p.right.z), Vec(-p.up.x, p.up.y, -p.up.z) end
    out[i] = q
  end
  return out
end

local built, ids = false, {}
local M = audio and audio.materials and audio.materials() or {}

local function road(a, b, width)
  local d = b - a
  local len = d:length()
  if len < 0.1 then return 0 end
  local mid = (a + b) * 0.5
  local yaw = math.deg(math.atan(d.x, d.z))
  physics.box { pos = Vec(mid.x, (T.FLOOR_Y or -0.25) + (T.ROAD_LIFT or 0.02), mid.z), size = Vec(width, 0.5, len + width * 0.5), yaw = yaw,
                color = Vec(0.62, 0.62, 0.64), material = M.Stone or 0, static = true }
  -- the Synty road tiles down straight, square runs (the arcs keep the plain box)
  local axisX, axisZ = math.abs(d.z) < 0.01, math.abs(d.x) < 0.01
  local R = (shared.balance.yard or {}).roadTiles or { model = "SM_Env_Road_01", width = 5 }
  if shared.tileRow and len > 10 and (axisX or axisZ) then
    local hw = (R.width or 5) / 2
    local lo = Vec(math.min(a.x, b.x), (T.ROAD_LIFT or 0.02), math.min(a.z, b.z))
    local hi = Vec(math.max(a.x, b.x), 0, math.max(a.z, b.z))
    if axisX then lo, hi = Vec(lo.x, lo.y, lo.z - hw), Vec(hi.x, 0, hi.z + hw) else lo, hi = Vec(lo.x - hw, lo.y, lo.z), Vec(hi.x + hw, 0, hi.z) end
    return shared.tileRow(R.model, lo, hi, axisX and 90 or 0, T.TILE_LIFT or 0.03)
  end
  return 0
end

local function build()
  if built then return ids end
  built = true
  shared.structures = shared.structures or {}
  -- the ground: flat grass over the whole town (the land is 400 m; most of town 1 lies past it)
  local W, H, mg = L.size[1], L.size[2], T.GROUND_MARGIN or 40
  local lo, hi = O + Vec(-mg, 0, -mg), O + Vec(W + mg, 0, H + 260)
  physics.box { pos = Vec((lo.x + hi.x) / 2, -0.25, (lo.z + hi.z) / 2), size = Vec(hi.x - lo.x, 0.5, hi.z - lo.z),
                color = Vec(0.48, 0.62, 0.28), material = M.Grass or M.Stone or 0, static = true }
  shared.bladesKeepOutExtra = shared.bladesKeepOutExtra or {}
  table.insert(shared.bladesKeepOutExtra, { lo = lo - Vec(0, 1, 0), hi = hi + Vec(0, 1, 0) })
  hook.Run("SinkLand", lo, hi, O.y, 0.6)
  -- the streets
  local tiles = 0
  for _, s in ipairs(L.streets or {}) do
    for i = 1, #s.points - 1 do tiles = tiles + road(at(s.points[i]), at(s.points[i + 1]), s.width or 6) end
  end
  -- drempels: a low hump across the road (loose load bounces; G439)
  for _, b in ipairs(L.drempels or {}) do
    physics.box { pos = at(b, (T.BUMP_HEIGHT or 0.08) / 2), size = Vec(T.BUMP_LENGTH or 2.4, T.BUMP_HEIGHT or 0.08, T.BUMP_LENGTH or 2.4),
                  color = Vec(0.95, 0.78, 0.3), material = M.Stone or 0, static = true }
  end
  -- the park: its lake (the yard pond's water) and the speeltuin's sand
  local P = L.park
  if P and P.lake and water and water.lake then
    local c = at(P.lake.centre)
    water.lake { x = c.x, z = c.z, size = math.min(P.lake.radius[1], P.lake.radius[2]) * 2, depth = T.LAKE_DEPTH or 1.6 }
  end
  if P and P.speeltuin then
    local c = at(P.speeltuin.centre, 0.01)
    physics.box { pos = c, size = Vec(P.speeltuin.radius * 1.6, 0.04, P.speeltuin.radius * 1.6), color = Vec(0.86, 0.78, 0.55),
                  material = M.Sand or M.Stone or 0, static = true }
  end
  -- the homes
  local homes = 0
  for i, lot in ipairs(L.lots or {}) do
    local plan = house.plan { type = lot.building, units = lot.units, seed = lot.seed }
    if plan and plan.pieces then
      local parts = onLot(partsOf(plan), lot.yaw)
      local pos = at(lot.pos)
      local id, why = breakable.structure { pos = pos, parts = parts, ground = true, exact = true, fracture = true, cell = 0.08 }
      if id then
        ids[#ids + 1] = id
        if shared.onWallLayers then shared.onWallLayers(id) end -- the camera fade may fade it
        local name = ("town1_%s_%d"):format(lot.building, i)
        shared.structures[name] = { id = id, origin = pos, parts = parts, lot = lot, plan = plan }
        homes = homes + (lot.units or 1)
        if plan.report and not plan.report.ok then print(("town1.lua: %s is not livable: %s"):format(name, table.concat(plan.report.lines or {}, "; "))) end
      else
        print(("town1.lua: lot %d (%s) could not be built: %s"):format(i, lot.building, tostring(why)))
      end
    end
  end
  if shared.bladesKeepOutRefresh then shared.bladesKeepOutRefresh() end
  print(("town1.lua: town 1 stands (layout v%s): %d homes in %d buildings, %d road tiles"):format(tostring(L.version), homes, #ids, tiles))
  return ids
end

-- Where you arrive: on the yard avenue, just inside the town, facing in.
local function start()
  for _, s in ipairs(L.streets or {}) do
    if s.id == "yard_avenue" then
      local a, b = at(s.points[1]), at(s.points[2])
      local d = (a - b); d = d / d:length()
      return a - d * 30 + Vec(2.5, 0, 0), d
    end
  end
  return at({ L.size[1] / 2, L.size[2] }), Vec(0, 0, -1)
end

shared.town1 = { build = build, start = start, ids = function() return ids end, layout = L }

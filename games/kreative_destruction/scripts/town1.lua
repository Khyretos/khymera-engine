-- town1.lua: town 1, the beginner town (G645, G422 layout v8: Kees approved 8 Dec 11:43, docs/design/town1-layout.md).
-- Built from levels/town1.layout.json, read with the engine's house.layout (StreetPlan, G485): the ring
-- road, the house streets and the yard avenue with the Synty road tiles, the car-free park with its lake and
-- speeltuin, the drempels, and 18 homes from the engine's house kit (house.plan, G433): 12 rijtjeshuizen in rows of 3,
-- 4 twee-onder-een-kap homes in 2 buildings and 2 villas facing each other. Each building is one breakable structure:
-- every wall and floor one box its whole thickness (the layers merged, as Chaos Buddies' town: they bond face to face),
-- the pitched roof's slopes turned parts.
--
-- town.lua calls shared.town1.build() / .start() in place of its old placeholder town (KHY_OPTION_TOWN_LAYOUT=old: the
-- old one, the before). What you can edit: the layout JSON (where everything is), T below (how it is built).
if not (house and house.plan and house.layout) or not (breakable and breakable.structure) then return end
-- The layout: house.layout reads the file and checks every lot's house (livable, lots overlapping); `data` is the file as
-- written (the streets, the park, the drempels: the game's own keys). Read when the town is first wanted, not at load:
-- it makes every house to check it (185 ms in a cloud run), and most levels never go to town 1.
local L, O
local function ensure()
  if L then return L end
  local town = house.layout { file = "town1" }
  L = town and town.data
  if not (L and L.lots and L.streets) then print("town1.lua: no town 1 layout (levels/town1.layout.json)") L = nil return nil end
  for i, lot in ipairs(town.lots or {}) do
    if not lot.livable then print(("town1.lua: lot %d (%s) is not livable: %s"):format(i, lot.building, tostring((lot.problems or {})[1]))) end
  end
  if (town.overlaps or 0) > 0 then print(("town1.lua: WARNING: %d pairs of lots overlap (levels/town1.layout.json)"):format(town.overlaps)) end
  O = Vec(L.origin[1], L.origin[2], L.origin[3])
  if shared.town1 then shared.town1.layout = L end
  return L
end

-- Tunables (editor-first: Inspector > Game settings > Town 1).
local T = (tune and tune.table) and tune.table("town1", {
  CHUNK = 1.2,        -- m: brick and block chip into pieces this big (0: whole boxes)
  GROUND_MARGIN = 40, -- m of grass round the town's box
  FLOOR_Y = -0.25,    -- the road floor boxes' middle (0.5 m thick, top at 0)
  ROAD_LIFT = 0.02,   -- the road boxes' tops this far over the grass (G628: two tops at one height fight in stripes)
  TILE_LIFT = 0.03,   -- the Synty road tiles' tops over their road box
  LAKE_LEVEL = 0.03,  -- m: the lake's surface over the grass
  LAKE_SIDES = 48,    -- the shore's sides
  LAKE_WOBBLE = 0.24, -- the shore's bays: up to this share of the radius in from the page's oval (0: the plain oval; G685,
                      -- BUILD on 2059f887c "a plain round lake", 0bcb45b9a at 0.12 "still reads as a circle")
  LAKE_OUT = 0.4,     -- its points out, a share of the bays' depth (kept small: the fietspad passes 3 m off the north shore)
  BUMP_HEIGHT = 0.08, -- m: a drempel's top over the road
  BUMP_LENGTH = 2.4,  -- m along the road (the bar spans the road's width, yellow, as a Dutch verkeersdrempel)
  PICKUP_AHEAD = 14,  -- m: your pickup is parked this far down the street from where you arrive, on your side of it
                      -- (its aanhanger behind it, 6.5 m with the drawbar, stays clear of where you stand)
  TREE_STEP = 16,     -- m between street trees along the house streets, the yard avenue and the cross road
  TREE_SET = 1.4,     -- m from the pavement's outer edge to a street tree
  PARK_TREES = 36,    -- trees round the park's lake and speeltuin
  LAWN_PATCHES = 0.05, -- Synty grass patches per m2 of garden (the lawns were flat and bare, BUILD r2 film)
  LAWN_FLOWERS = 0.012, -- flower patches per m2 of garden
  GARDEN_BUSHES = 4,  -- bushes along each garden's back fence
  PARK_PATCHES = 260, -- grass patches over the park
  PARK_FLOWERS = 50,  -- flower patches in the park
  SHORE = 2.4,        -- m: the lake's shore band (sand), half in the water
  MODEL_LIMIT = 4000, -- models this script may own (models.limit; 2000 by default): road tiles ~1200, trees ~430, grass and
                      -- flowers ~600 (copies of one model draw instanced: cheap to draw, the spawn call is the cost)
  TREE_SCALE_MIN = 0.85, TREE_SCALE_MAX = 1.25,
  PAVEMENT = 1.5,     -- m of pavement either side of a road (no plot may cover it)
  KERB = 0.12,        -- m: the pavement's top over the grass
  ROOF_JOIN = 0.2,    -- m: a roof slope is joined to the walls its box comes this near
  ROOF_BEARING = 0.05, -- m: how wide a strip of a slope's long edge rests on each wall it joins (its join's area: that
                      -- times the edge). G677, BUILD a00c71acb KHY_BLAST_LOG: the villas' 8.39 m^3 slopes broke off
                      -- under their own weight on 2 joins of the engine's default 0.004 m^2 each, nobody near.
  STURDINESS = 3,     -- x the materials' weight limits of a house (breakable.structure sturdiness; hits break it as
                      -- before): at 1 the engine's stress solver, spread over the frames, found houses overloaded
                      -- under their own weight and broke them with nobody near (BUILD on ce0370951: row_1 f925, semi_6
                      -- f1012, semi_5 f1020, row_3 f1117, row_4 f1356, no tool hit). KHY_OPTION_TOWN1_STURDY=0: 1 (before)
  DORMANT_HOUSES = 0, -- 1: a house is built only while a player is near (G430: dormancy.*); far ones are one static model. 0: every house always built
  FAR_RATIO = 0.25,   -- G487: a sleeping house far away is its static model simplified to this share of the triangles
  FAR_SWAP = 70,      -- m from its edge: the simplified stand-in is shown (the full static model nearer; 10 m of slack both ways)
  FAR_CARD = 1,       -- G487: 1: the far stand-in also gets an impostor card (one picture under FAR_CARD_AT of the view's height); 0: mesh only. KHY_OPTION_FAR_CARDS=0: 0
  FAR_CARD_AT = 0.12, -- share of the view's height under which a far house is drawn as its card (0 to 0.2)
  ROOF_THICK = 0.16,  -- m: a pitched roof slope (tiles, battens, insulation, boarding as one part)
}, "Town 1") or {}
local function at(p, y) return O + Vec(p[1], y or 0, p[2]) end -- the layout's (x, z) in the world
-- The lake's shore at angle a (radians round its centre): a share of the page's oval radius, in and out in a few slow
-- bays and points (fixed: the same lake every time), 1 - LAKE_WOBBLE .. 1 + LAKE_WOBBLE * LAKE_OUT.
local function lakeShape(a)
  local w = T.LAKE_WOBBLE or 0.24
  local v = 0.55 * math.sin(2 * a + 0.7) + 0.3 * math.sin(3 * a + 2.1) + 0.15 * math.sin(5 * a + 4.0)
  if v > 0 then v = v * (T.LAKE_OUT or 0.4) end
  return 1 + w * v
end

local MATERIAL = { brick = "brick", calcium_silicate = "brick", gypsum_block = "drywall", plaster = "drywall", concrete = "concrete",
                   screed = "concrete", insulation = "drywall", timber = "wood", wood = "wood", pantile = "roofing",
                   tile = "roofing", roof_tile = "roofing", roofing = "roofing", glass = "glass", frame = "frame", steel = "steel" }
local CHIPS = { brick = true }
-- What of a plan is built: walls, floors, lintels, the roof, the stairs, and (OPENING below) doors, window frames and
-- panes joined to their walls. Rails, pools and water are left out.
-- What of a plan's garden is drawn round the house (breakable through town1_props.lua, G677), and its colour by material.
-- (wood browns raised: at 0.45/0.5 the fences and sheds read nearly black on the PC, BUILD on ea95a8fbd; town1_props.lua's
-- garden materials carry the same colours)
local GARDEN = { fence = { hedge = Vec(0.24, 0.42, 0.18), default = Vec(0.66, 0.48, 0.30) },
                 shed = { default = Vec(0.70, 0.53, 0.35) }, shed_roof = { default = Vec(0.38, 0.38, 0.40) } }
local skipped = {} -- roles left out, counted (the build line names them)
local KEEP = { wall = true, party = true, inner = true, floor = true, lintel = true, roof = true, stair = true, gable = true }
-- Doors, window frames and panes (G676): their own parts, each joined to the walls and lintels round its opening (loose,
-- they fell and knocked the villas' fronts down, cloud t1e), the pane to its frame.
local OPENING = { frame = 1, pane = 2, door = 3 } -- the order they are added (a pane joins the frames before it)
local OPENING_JOIN = 0.06 -- m: an opening's part is joined to what its box comes this near

local function quatRotate(q, v) -- v turned by q {x, y, z, w}
  local qx, qy, qz, qw = q.x, q.y, q.z, q.w
  local tx = 2 * (qy * v.z - qz * v.y)
  local ty = 2 * (qz * v.x - qx * v.z)
  local tz = 2 * (qx * v.y - qy * v.x)
  return Vec(v.x + qw * tx + (qy * tz - qz * ty), v.y + qw * ty + (qz * tx - qx * tz), v.z + qw * tz + (qx * ty - qy * tx))
end

-- One building's parts from its house plan, in the plan's own space (x along the street, z away from it).
local function partsOf(plan)
  local groups, order, parts, openings = {}, {}, {}, {}
  for _, p in ipairs(plan.pieces or {}) do
    if OPENING[p.role] then openings[#openings + 1] = p; goto skip end
    if not KEEP[p.role] then skipped[p.role] = (skipped[p.role] or 0) + 1; goto skip end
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
  local walls = #parts -- the roof slopes, then the walls and floors (the roofs join only those)
  table.sort(openings, function(a, b) return OPENING[a.role] < OPENING[b.role] end)
  -- the walls' boxes as plain numbers, once (the joins below test every opening against every wall: Vec maths per test
  -- ran the town's build past the engine's per-call instruction limit, cloud t8a/t8c)
  local wb = {}
  for k = roofs + 1, walls do
    local w = parts[k]
    local hx, hy, hz = w.size.x / 2, w.size.y / 2, w.size.z / 2
    wb[#wb + 1] = { k, w.pos.x - hx, w.pos.x + hx, w.pos.y - hy, w.pos.y + hy, w.pos.z - hz, w.pos.z + hz }
  end
  local J = OPENING_JOIN
  local ob = {} -- the openings added so far, as wb
  local rb = {} -- the roof slopes' world boxes (turned parts: the box round them), as wb
  for k = 1, roofs do
    local r = parts[k]
    local rx, ry, rz = 0, 0, 0
    if r.right and r.up then
      local fwd = r.right:cross(r.up)
      for _, a in ipairs({ { r.right, r.size.x }, { r.up, r.size.y }, { fwd, r.size.z } }) do
        rx, ry, rz = rx + math.abs(a[1].x) * a[2] / 2, ry + math.abs(a[1].y) * a[2] / 2, rz + math.abs(a[1].z) * a[2] / 2
      end
    else rx, ry, rz = r.size.x / 2, r.size.y / 2, r.size.z / 2 end
    rb[#rb + 1] = { k, r.pos.x - rx, r.pos.x + rx, r.pos.y - ry, r.pos.y + ry, r.pos.z - rz, r.pos.z + rz }
  end
  for _, p in ipairs(openings) do
    local q = p.quat
    local turned = q and math.abs(math.abs(q.y) - 0.7071) < 0.02
    local sx, sy, sz = p.size.x, p.size.y, p.size.z
    if turned then sx, sz = sz, sx end
    local px, py, pz = p.pos.x, p.pos.y, p.pos.z
    local x0, x1, y0, y1, z0, z1 = px - sx / 2 - J, px + sx / 2 + J, py - sy / 2 - J, py + sy / 2 + J, pz - sz / 2 - J, pz + sz / 2 + J
    local joins = {}
    for i = 1, #wb do
      local b = wb[i]
      if b[2] < x1 and b[3] > x0 and b[4] < y1 and b[5] > y0 and b[6] < z1 and b[7] > z0 then joins[#joins + 1] = b[1] end
    end
    -- G676 (BUILD e9955afe5: "pane (touches nothing) 3"): a pane set in its frame, clear of the wall's cut, touches only
    -- the frame: the openings already added (frames come before panes) count too, then the roof slopes' boxes (a roof
    -- window)
    if #joins == 0 then
      for i = 1, #ob do
        local b = ob[i]
        if b[2] < x1 and b[3] > x0 and b[4] < y1 and b[5] > y0 and b[6] < z1 and b[7] > z0 then joins[#joins + 1] = b[1] end
      end
    end
    if #joins == 0 then
      for i = 1, #rb do
        local b = rb[i]
        if b[2] < x1 and b[3] > x0 and b[4] < y1 and b[5] > y0 and b[6] < z1 and b[7] > z0 then joins[#joins + 1] = b[1] end
      end
    end
    if #joins > 0 then
      parts[#parts + 1] = { pos = p.pos, size = turned and Vec(sx, sy, sz) or p.size, joins = joins,
                            material = MATERIAL[p.material] or (p.role == "door" and "wood") or "frame" }
      ob[#ob + 1] = { #parts, px - sx / 2, px + sx / 2, py - sy / 2, py + sy / 2, pz - sz / 2, pz + sz / 2 }
    else
      local why = p.role .. " (touches nothing)"
      skipped[why] = (skipped[why] or 0) + 1
      print(("town1.lua: %s at (%.2f, %.2f, %.2f) size (%.2f, %.2f, %.2f) touches nothing: left out"):format(p.role, px, py, pz, sx, sy, sz))
    end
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
    for k = roofs + 1, walls do
      local w = parts[k]
      local wlo, whi = w.pos - w.size * 0.5, w.pos + w.size * 0.5
      if wlo.x < rhi.x and whi.x > rlo.x and wlo.y < rhi.y and whi.y > rlo.y and wlo.z < rhi.z and whi.z > rlo.z
        and whi.y > r.pos.y - h.y - reach then
        joins[#joins + 1] = k
      end
    end
    r.joins = joins
    r.joinArea = math.min(10, math.max(0.004, math.max(r.size.x, r.size.z) * (T.ROOF_BEARING or 0.05)))
  end
  return parts
end

-- Turned by the lot's yaw (0: the front faces -z, as the plan; 180: +z), about the plan's origin.
local function onLot(parts, yaw)
  if math.floor((yaw or 0) + 0.5) % 360 ~= 180 then return parts end
  local out = {}
  for i, p in ipairs(parts) do
    local q = { pos = Vec(-p.pos.x, p.pos.y, -p.pos.z), size = p.size, material = p.material, chunk = p.chunk, joins = p.joins,
                joinArea = p.joinArea }
    if p.right then q.right, q.up = Vec(-p.right.x, p.right.y, -p.right.z), Vec(-p.up.x, p.up.y, -p.up.z) end
    out[i] = q
  end
  return out
end

local built, ids = false, {}
local drempels = {} -- the drempels as built: { pos, fwd (along the street), width, length } (speedbumps.lua)
local pond -- G711: the pond by the yard avenue as built: { lo, hi (world, on the ground), level, floor }
local NAMES = { row = "Rijtjeshuizen", semi = "Twee-onder-een-kap", villa = "Villa" } -- the sign over each building
local M = audio and audio.materials and audio.materials() or {}

local function road(a, b, width)
  local d = b - a
  local len = d:length()
  if len < 0.1 then return 0 end
  local mid = (a + b) * 0.5
  local yaw = math.deg(math.atan(d.x, d.z))
  physics.box { pos = Vec(mid.x, (T.FLOOR_Y or -0.25) + (T.ROAD_LIFT or 0.02), mid.z), size = Vec(width, 0.5, len + width * 0.5), yaw = yaw,
                -- G353 before (KHY_OPTION_ROAD_TILES=0): our own black road, as the old yard road had (pickup.lua); a light
                -- grey box alone read about 90% the same as the tiles (BUILD on 2059f887c: invalid as proof)
                color = khy.option("road_tiles") == "0" and Vec(0.22, 0.22, 0.24) or Vec(0.62, 0.62, 0.64), material = M.Stone or 0, static = true }
  -- a pavement either side, a kerb's height up (G645: the town was brick boxes on flat grass)
  local pw, kerb = T.PAVEMENT or 1.5, T.KERB or 0.12
  local side = Vec(d.z, 0, -d.x) / len
  for _, sgn in ipairs({ -1, 1 }) do
    local c = mid + side * (sgn * (width / 2 + pw / 2))
    physics.box { pos = Vec(c.x, kerb - 0.25, c.z), size = Vec(pw, 0.5, len), yaw = yaw, color = Vec(0.74, 0.72, 0.68),
                  material = M.Stone or 0, static = true }
  end
  -- the Synty road tiles down straight, square runs (the arcs keep the plain box). G353: KHY_OPTION_ROAD_TILES=0 leaves
  -- them out (the before: the plain grey road box), as on the old yard road (pickup.lua)
  local axisX, axisZ = math.abs(d.z) < 0.01, math.abs(d.x) < 0.01
  local R = (shared.balance.yard or {}).roadTiles or { model = "SM_Env_Road_01", width = 5 }
  if shared.tileRow and len > 10 and (axisX or axisZ) and khy.option("road_tiles") ~= "0" then
    local hw = (R.width or 5) / 2
    local lo = Vec(math.min(a.x, b.x), (T.ROAD_LIFT or 0.02), math.min(a.z, b.z))
    local hi = Vec(math.max(a.x, b.x), 0, math.max(a.z, b.z))
    if axisX then lo, hi = Vec(lo.x, lo.y, lo.z - hw), Vec(hi.x, 0, hi.z + hw) else lo, hi = Vec(lo.x - hw, lo.y, lo.z), Vec(hi.x + hw, 0, hi.z) end
    return shared.tileRow(R.model, lo, hi, axisX and 90 or 0, T.TILE_LIFT or 0.03)
  end
  return 0
end

-- G645: no lot on a street. A plot (house.plan's plot: the house, its front and back gardens) turned onto its lot must
-- stay clear of every street's road box (width + the pavement either side). Returns the problems, one line each.
local function plotRect(plan, lot, rect) -- a plot (or `rect`) turned onto its lot: x0, x1, z0, z1 in the layout's metres
  local pl = rect or plan.plot or plan.footprint
  local lo, hi = pl.min, pl.max
  local flip = math.floor((lot.yaw or 0) + 0.5) % 360 == 180
  local x0, x1 = flip and -hi.x or lo.x, flip and -lo.x or hi.x
  local z0, z1 = flip and -hi.z or lo.z, flip and -lo.z or hi.z
  local px, pz = lot.pos[1], lot.pos[2]
  return px + x0, px + x1, pz + z0, pz + z1
end

local function lotsOffStreets(built)
  local bad = {}
  local pave = T.PAVEMENT or 1.5
  for _, b in ipairs(built) do
    local x0, x1, z0, z1 = plotRect(b.plan, b.lot)
    for _, s in ipairs(L.streets or {}) do
      local half = (s.width or 6) / 2 + pave
      for i = 1, #s.points - 1 do
        local a, c = s.points[i], s.points[i + 1]
        local sx0, sx1 = math.min(a[1], c[1]) - half, math.max(a[1], c[1]) + half
        local sz0, sz1 = math.min(a[2], c[2]) - half, math.max(a[2], c[2]) + half
        if x0 < sx1 and x1 > sx0 and z0 < sz1 and z1 > sz0 then
          bad[#bad + 1] = ("%s's plot (x %.1f..%.1f, z %.1f..%.1f) is on %s"):format(b.name, x0, x1, z0, z1, s.id)
        end
      end
    end
  end
  return bad
end

-- Trees (see build). Returns how many stand.
local TREE_STREETS = { row_north = true, row_south = true, semi_street = true, villa_lane = true, yard_avenue = true, cross = true,
                       west_local = true, east_local = true }
local function treesFor(builtLots)
  local S = (shared.balance.scenery or {}).trees or {}
  local names = S.models or { "SM_Env_Tree_01" }
  local trunk = S.trunk or Vec(0.35, 3.0, 0.35)
  local A = shared.assets
  local loaded = {}
  local seed = 645
  local function rnd() seed = (seed * 1103515245 + 12345) % 2147483648; return seed / 2147483648 end
  local pave = T.PAVEMENT or 1.5
  local function free(x, z)
    for _, b in ipairs(builtLots) do
      local x0, x1, z0, z1 = plotRect(b.plan, b.lot)
      if x > x0 - 1 and x < x1 + 1 and z > z0 - 1 and z < z1 + 1 then return false end
    end
    for _, s in ipairs(L.streets or {}) do
      local half = (s.width or 6) / 2 + pave + 0.6
      for i = 1, #s.points - 1 do
        local a, c = s.points[i], s.points[i + 1]
        if x > math.min(a[1], c[1]) - half and x < math.max(a[1], c[1]) + half and z > math.min(a[2], c[2]) - half and z < math.max(a[2], c[2]) + half then
          return false
        end
      end
    end
    local P = L.park
    for _, key in ipairs({ "footpath", "fietspad" }) do
      local line = P and P[key] or {}
      for i = 1, #line - 1 do
        local a, c = line[i], line[i + 1]
        local dx, dz = c[1] - a[1], c[2] - a[2]
        local l2 = dx * dx + dz * dz
        local t = l2 > 0 and math.max(0, math.min(1, ((x - a[1]) * dx + (z - a[2]) * dz) / l2)) or 0
        if (a[1] + dx * t - x) ^ 2 + (a[2] + dz * t - z) ^ 2 < 3.0 ^ 2 then return false end
      end
    end
    if P and P.lake then
      local dx, dz = x - P.lake.centre[1], z - P.lake.centre[2]
      local sh = lakeShape(math.atan(dz / P.lake.radius[2], dx / P.lake.radius[1]))
      local ex, ez = dx / (P.lake.radius[1] * sh + 4), dz / (P.lake.radius[2] * sh + 4)
      if ex * ex + ez * ez < 1 then return false end
    end
    if P and P.speeltuin then
      local r = P.speeltuin.radius + 2
      if (x - P.speeltuin.centre[1]) ^ 2 + (z - P.speeltuin.centre[2]) ^ 2 < r * r then return false end
    end
    return true
  end
  local n = 0
  local function tree(x, z)
    local name = names[1 + math.floor(rnd() * #names) % #names]
    local scale = (T.TREE_SCALE_MIN or 0.85) + rnd() * ((T.TREE_SCALE_MAX or 1.25) - (T.TREE_SCALE_MIN or 0.85))
    local yaw = rnd() * 360
    if loaded[name] == nil then
      local path = A and A.path and A.path(name) or (name:find("/", 1, true) and name) -- a "Pack/Name" 00_assets.lua does not list
      loaded[name] = (path and models and models.load(path)) or false
    end
    local w = at({ x, z })
    local m = loaded[name]
    local lo, hi
    if m then lo, hi = models.bounds(m) end
    -- (Kees 16 Dec 00:22: "the trees float: plant them": on the land's height there, its roots 0.15 m in it;
    -- KHY_OPTION_TREE_PLANT=0: at y 0, before)
    local ground, sink = 0, 0
    if khy.option("tree_plant") ~= "0" then
      sink = 0.15
      local ok, h = pcall(function() return terrain and terrain.height and terrain.height(w.x, w.z) end)
      if ok and type(h) == "number" then ground = h end
    end
    local origin = Vec(w.x, ground - sink + (lo and -lo.y * scale or 0), w.z)
    -- G677: town1_props.lua keeps it static until a player is near, then makes it a breakable tree
    if m and lo and hi and shared.town1Props and shared.town1Props.tree { model = m, lo = lo, hi = hi, origin = origin, base = Vec(w.x, 0, w.z),
                                                                       yaw = yaw, scale = scale, trunk = trunk } then
      -- taken
    elseif m then
      models.spawn(m, { pos = origin, yaw = yaw, scale = scale, group = "Town1/Trees" })
      physics.box { pos = Vec(w.x, trunk.y / 2, w.z), size = trunk, static = true, visible = false }
    else -- no pack: the same size as boxes
      physics.box { pos = Vec(w.x, 1.6 * scale, w.z), size = Vec(0.35, 3.2, 0.35) * scale, static = true, color = Vec(0.4, 0.29, 0.18),
                    material = M.Wood or 0 }
      physics.box { pos = Vec(w.x, 4.4 * scale, w.z), size = Vec(3.2, 3.0, 3.2) * scale, yaw = yaw, static = true,
                    color = Vec(0.25, 0.45, 0.2), material = M.Wood or 0 }
    end
    n = n + 1
  end
  -- a small Synty model on the grass (no collision: grass, flowers, bushes); nothing where the pack is missing
  local small = 0
  local function onStreet(x, z)
    for _, st in ipairs(L.streets or {}) do
      local half = (st.width or 6) / 2 + pave
      for i = 1, #st.points - 1 do
        local a, c = st.points[i], st.points[i + 1]
        if x > math.min(a[1], c[1]) - half and x < math.max(a[1], c[1]) + half and z > math.min(a[2], c[2]) - half and z < math.max(a[2], c[2]) + half then
          return st.id
        end
      end
    end
  end
  local onRoad = 0
  local function put(list, x, z, lo, hi)
    local road = onStreet(x, z)
    if road then onRoad = onRoad + 1; if onRoad <= 3 then print(("town1.lua: a garden model at (%.1f, %.1f) would be on %s: left out"):format(x, z, road)) end return end
    local name = list[1 + math.floor(rnd() * #list) % #list]
    if loaded[name] == nil then
      local path = A and A.path and A.path(name)
      loaded[name] = (path and models and models.load(path)) or false
    end
    local m = loaded[name]
    if not m then return end
    local scale = lo + rnd() * (hi - lo)
    local b, t = models.bounds(m)
    local w = at({ x, z })
    -- centred on the spot: some patches' meshes sit metres from their pivot (they lay on the villa lane, cloud t11b).
    -- Turned 0 or 180 degrees only, so the pivot's offset turns with it whichever way yaw runs.
    local flip = rnd() < 0.5
    local cx, cz = 0, 0
    if b and t then cx, cz = (b.x + t.x) / 2 * scale, (b.z + t.z) / 2 * scale end
    if flip then cx, cz = -cx, -cz end
    models.spawn(m, { pos = Vec(w.x - cx, (b and -b.y * scale or 0) + 0.03, w.z - cz), yaw = flip and 180 or 0, scale = scale, group = "Town1/Garden" })
    small = small + 1
  end
  local SC = shared.balance.scenery or {}
  local GRASS = (SC.grass or {}).models or { "SM_Env_Grass_Patch_01", "SM_Env_Grass_Patch_02", "SM_Env_Grass_Patch_03", "SM_Env_Grass_Patch_04" }
  local FLOWERS = { "SM_Env_FlowerPatch_01", "SM_Env_FlowerPatch_02", "SM_Env_FlowerPatch_03" }
  local BUSHES = (SC.bushes or {}).models or { "SM_Env_Bush_01", "SM_Env_Bush_02", "SM_Env_Bush_03", "SM_Env_Bush_04" }
  -- the gardens: a lawn front and back of each house, grass and flower patches on it, bushes along the back fence
  local lawnSlab = khy.option("town1_lawn_slab") == "on" or not (shared.look and shared.look.town1Land)
  for _, b in ipairs(builtLots) do
    local px0, px1, pz0, pz1 = plotRect(b.plan, b.lot)
    local fx0, fx1, fz0, fz1 = plotRect(b.plan, b.lot, b.plan.footprint)
    local strips = { { px0, px1, pz0, fz0 }, { px0, px1, fz1, pz1 } } -- the gardens either side of the house (along z)
    for k, r in ipairs(strips) do
      local x0, x1, z0, z1 = r[1] + 0.4, r[2] - 0.4, r[3] + 0.4, r[4] - 0.4
      if x1 - x0 > 1 and z1 - z0 > 1 then
        -- G873 r3 (phone 149e44c85: "lawns are flat light-green slabs"): the garden is the land's own textured grass
        -- with the patches and flowers on it, no flat box over it. KHY_OPTION_TOWN1_LAWN_SLAB=on: the green box (before).
        if lawnSlab then
          local c = at({ (x0 + x1) / 2, (z0 + z1) / 2 })
          physics.box { pos = Vec(c.x, 0.025 - 0.25, c.z), size = Vec(x1 - x0, 0.5, z1 - z0), static = true,
                        color = Vec(0.42, 0.6, 0.24), material = M.Grass or M.Stone or 0 }
        end
        local area = (x1 - x0) * (z1 - z0)
        for _ = 1, math.floor(area * (T.LAWN_PATCHES or 0.05) + 0.5) do put(GRASS, x0 + rnd() * (x1 - x0), z0 + rnd() * (z1 - z0), 0.7, 1.3) end
        for _ = 1, math.floor(area * (T.LAWN_FLOWERS or 0.012) + 0.5) do put(FLOWERS, x0 + rnd() * (x1 - x0), z0 + rnd() * (z1 - z0), 0.7, 1.1) end
        -- bushes in the garden further from the street (z farther from the lot's street side)
        local far = (math.floor((b.lot.yaw or 0) + 0.5) % 360 == 180) and 1 or 2
        if k == far then
          local edge = (k == 1) and z0 + 0.6 or z1 - 0.6
          for j = 1, math.floor(T.GARDEN_BUSHES or 4) do
            put(BUSHES, x0 + (j - 0.5) / (T.GARDEN_BUSHES or 4) * (x1 - x0), edge, 0.8, 1.2)
          end
        end
      end
    end
  end
  -- the park: grass and flower patches where nothing else is
  local P0 = L.park
  if P0 then
    local function scatter(list, count, lo, hi)
      local done = 0
      for _ = 1, count * 4 do
        if done >= count then break end
        local x = P0.min[1] + 2 + rnd() * (P0.max[1] - P0.min[1] - 4)
        local z = P0.min[2] + 2 + rnd() * (P0.max[2] - P0.min[2] - 4)
        if free(x, z) then put(list, x, z, lo, hi); done = done + 1 end
      end
    end
    scatter(GRASS, math.floor(T.PARK_PATCHES or 260), 0.8, 1.5)
    scatter(FLOWERS, math.floor(T.PARK_FLOWERS or 50), 0.8, 1.2)
  end
  print(("town1.lua: %d grass, flower and bush models on the lawns and in the park"):format(small))
  local step, set = T.TREE_STEP or 16, T.TREE_SET or 1.4
  for _, s in ipairs(L.streets or {}) do
    if TREE_STREETS[s.id] then
      local off = (s.width or 6) / 2 + pave + set
      for i = 1, #s.points - 1 do
        local a, c = s.points[i], s.points[i + 1]
        local dx, dz = c[1] - a[1], c[2] - a[2]
        local len = math.sqrt(dx * dx + dz * dz)
        if len > 1 then
          local ux, uz = dx / len, dz / len
          for d = step / 2, len - step / 2, step do
            for _, sg in ipairs({ -1, 1 }) do
              local x, z = a[1] + ux * d + uz * off * sg, a[2] + uz * d - ux * off * sg
              if free(x, z) then tree(x, z) end -- (its own street's box ends 0.8 m short of it)
            end
          end
        end
      end
    end
  end
  local P = L.park
  if P and P.lake then
    local k = 0
    for i = 1, (T.PARK_TREES or 36) * 4 do
      if k >= (T.PARK_TREES or 36) then break end
      local a = rnd() * 2 * math.pi
      local rr = (1.25 + rnd() * 0.9) * lakeShape(a)
      local x = P.lake.centre[1] + math.cos(a) * P.lake.radius[1] * rr
      local z = P.lake.centre[2] + math.sin(a) * P.lake.radius[2] * rr
      if x > P.min[1] + 3 and x < P.max[1] - 3 and z > P.min[2] + 3 and z < P.max[2] - 3 and free(x, z) then tree(x, z); k = k + 1 end
    end
  end
  return n
end

-- G430: the house of lot i as one breakable structure (what the loop in build() made inline). `houseOf[i]` is kept by build().
local houseOf = {}
local function spawnHouse(i)
  local h = houseOf[i]
  local sturdy = khy.option("town1_sturdy") == "0" and 1 or (T.STURDINESS or 3)
  local id, why = breakable.structure { pos = h.pos, parts = h.parts, ground = true, exact = true, fracture = true, cell = 0.08,
                                        sturdiness = sturdy }
  if id and shared.onWallLayers then shared.onWallLayers(id) end -- the camera fade may fade it
  return id, why
end

-- G430: the circle round a house's parts, in the world: centre and radius (a turned part counts by its half diagonal).
local function circleOf(parts, pos)
  local lo, hi
  for _, p in ipairs(parts) do
    local r = p.size:length() * 0.5
    local a, b = Vec(p.pos.x - r, 0, p.pos.z - r), Vec(p.pos.x + r, 0, p.pos.z + r)
    lo = lo and Vec(math.min(lo.x, a.x), 0, math.min(lo.z, a.z)) or a
    hi = hi and Vec(math.max(hi.x, b.x), 0, math.max(hi.z, b.z)) or b
  end
  local mid = (lo + hi) * 0.5
  return pos + Vec(mid.x, 0, mid.z), math.max(hi.x - lo.x, hi.z - lo.z) * 0.5
end

-- G430: a dormant house is one static model and a box for a collider; waking builds the pieces and takes both away, sleeping
-- an untouched one puts them back. A house that has broken, or lost a piece, or has a loose piece, stays built (no state is
-- baked: a touched house is not many, and what it does matters to the job).
-- The house as built, baked as drawn (same parts, same colours) and loaded: h.model, and for when it is far h.farModel
-- (G487). False when it has not been drawn yet (bakeStatic needs one frame) or a model did not load.
-- G487: how the far stand-in is baked: simplified, and with its impostor card beside it unless cards are off.
local function farBake()
  if (T.FAR_CARD or 0) < 1 or khy.option("far_cards") == "0" then return T.FAR_RATIO end
  return { ratio = T.FAR_RATIO, card = true, cardAt = math.min(math.max(T.FAR_CARD_AT or 0.12, 0), 0.2) }
end
local function bakeHouse(h, name)
  local tris = breakable.bakeStatic({ h.id }, "hlod/" .. name)
  if not tris then return false end
  h.model = models.load("hlod/" .. name .. ".obj")
  if not h.model then return false end
  if (T.FAR_RATIO or 1) < 1 then -- G487: the same house with fewer triangles, for when it is far
    local far, _, card, why = breakable.bakeStatic({ h.id }, "hlod/" .. name .. "_far", farBake())
    h.farModel = far and models.load("hlod/" .. name .. "_far.obj") or nil
    print(("town1.lua: %s static model %s triangles, far stand-in %s, card %s"):format(name, tostring(tris), tostring(far),
      card and "made" or (why and ("not made (" .. tostring(why) .. ")") or "off")))
  end
  return true
end
-- G430 phone9 (HARD: a first sleep took 56-68 ms, one frame 298 ms with both bakes, the loads and the swap): every dormant
-- house is baked as soon as it has been drawn, the frames right after the town is built (where you arrive), so a sleep
-- in play only swaps it for its model. KHY_OPTION_TOWN1_PREBAKE=off: baked at its first sleep (before).
local prebake, prebakeFrames = {}, 0
-- G430b r4 (HARD, phone 521b9f99a: the 2 wrecks never slept, awake 2): a wreck sleeps too, once no piece of it moves
-- (breakable.atRest): saved as it lies (breakable.save) and baked as drawn (bakeStatic) under a new name each time it
-- changed, its pieces taken away and the bake shown; waking it is breakable.load of that save (every piece asleep where it
-- lay). Its crumbs stay in the world (they are breakables of their own): the crumbs a load brings back are removed, so
-- none is doubled. Asleep, a wreck has no collider box (the house's box would stand where it fell). KHY_OPTION_WRECK_SLEEP=off:
-- a touched house stays built (before).
local wreckSleep = khy.option("wreck_sleep") ~= "off" and breakable.atRest and breakable.save and breakable.load and true or false
local function makeDormant(i, name, lot, plan)
  local h = houseOf[i]
  local st = shared.structures[name]
  if khy.option("town1_prebake") ~= "off" then prebake[#prebake + 1] = { h = h, name = name } end
  local centre, radius = circleOf(h.parts, h.pos)
  h.centre, h.radius = centre, radius
  h.box = nil
  local function showStatic()
    if h.model and not h.inst then h.inst = models.spawn(h.model, { pos = Vec(0, 0, 0), group = "Town 1/Dormant" }) end
    if h.farModel and not h.farInst then h.farInst = models.spawn(h.farModel, { pos = Vec(0, 0, 0), group = "Town 1/Dormant far" }) models.visible(h.farInst, false) end
    h.farShown = false
    if not h.box and not h.wreck then
      local lo, hi
      for _, p in ipairs(h.parts) do
        local c, r = h.pos + p.pos, p.size:length() * 0.5
        lo = lo and Vec(math.min(lo.x, c.x - r), math.min(lo.y, c.y - r), math.min(lo.z, c.z - r)) or Vec(c.x - r, c.y - r, c.z - r)
        hi = hi and Vec(math.max(hi.x, c.x + r), math.max(hi.y, c.y + r), math.max(hi.z, c.z + r)) or Vec(c.x + r, c.y + r, c.z + r)
      end
      h.box = physics.box { pos = (lo + hi) * 0.5, size = hi - lo, static = true, material = M.Stone or 0, color = Vec(0.5, 0.5, 0.5), visible = false }
    end
    st.id, st.sleeping = nil, true
  end
  h.dorm = dormancy.add {
    pos = centre, radius = radius, awake = true, -- built at first; the first sleep bakes what is built (bakeStatic) so asleep looks as awake
    wake = function()
      local id, why
      if h.wreck then -- G430b r4: the wreck as it slept, its crumbs left out (the old ones still lie there)
        local got, ms = breakable.load(h.wreck)
        id, why = got and got[1], ms
        for k = 2, #(got or {}) do breakable.remove(got[k]) end
      else
        id, why = spawnHouse(i)
      end
      if not id then print(("town1.lua: house %s could not wake: %s"):format(name, tostring(why))) return end
      h.dirty = false
      if h.inst then models.remove(h.inst) h.inst = nil end
      if h.farInst then models.remove(h.farInst) h.farInst = nil end
      if h.box then physics.remove(h.box) h.box = nil end
      h.id, h.pieces0 = id, breakable.pieces(id)
      st.id, st.sleeping = id, nil
      ids[#ids + 1] = id
    end,
    sleep = function()
      if not h.id then return end
      local touched = h.dirty or breakable.pieces(h.id) ~= h.pieces0 or (not h.wreck and breakable.broken(h.id))
      if touched and not wreckSleep then print(("town1.lua: %s stays built (pieces %d of %d, broken %s)"):format(name, breakable.pieces(h.id), h.pieces0, tostring(breakable.broken(h.id)))) return end -- touched: stays built
      if touched then -- G430b r4: a wreck at rest is saved and baked again, under a new name (the last bake may be shown)
        if not breakable.atRest(h.id) then return end -- still moving: asked again at the next sleep
        local gen = (h.wreckGen or 0) + 1
        local base = ("hlod/%s_wreck%d"):format(name, gen)
        local saved, err = breakable.save({ h.id }, base .. ".json")
        if not saved then print(("town1.lua: %s wreck not saved (%s): stays built"):format(name, tostring(err))) return end
        local tris = breakable.bakeStatic({ h.id }, base)
        local model = tris and models.load(base .. ".obj")
        if not model then return end -- not drawn yet: stays built, asked again at the next sleep
        local far = (T.FAR_RATIO or 1) < 1 and breakable.bakeStatic({ h.id }, base .. "_far", farBake())
        h.wreckGen, h.wreck, h.model = gen, base .. ".json", model
        h.farModel = far and models.load(base .. "_far.obj") or nil
        if h.box then physics.remove(h.box) h.box = nil end
        print(("town1.lua: %s wreck asleep (%s, %d breakables saved, %s triangles)"):format(name, h.wreck, saved, tostring(tris)))
      end
      -- the first sleep (unless baked after the town was built): the static model is the house as built, written once
      if not h.model and not bakeHouse(h, name) then return end -- not drawn yet: stays built, asked again at the next sleep
      breakable.remove(h.id)
      for k = #ids, 1, -1 do if ids[k] == h.id then table.remove(ids, k) end end
      h.id = nil
      showStatic()
    end,
  }
  h.id, h.pieces0 = shared.structures[name].id, shared.structures[name].id and breakable.pieces(shared.structures[name].id)
  hook.Add("BreakableHandover", "town1.dormant." .. name, function(from, to) -- G906: moved into the scene (00_handover.lua)
    if h.id and from and to and from[1] == h.id and to[1] then h.id = to[1] end
  end)
  hook.Add("Break", "town1.dormant." .. name, function(id)
    if h.id and id == h.id then h.dirty = true h.restless = true dormancy.changed(h.dorm) dormancy.rest(h.dorm, false) end
  end)
end

-- G430 phone9: the bakes of every dormant house, in the frames after the town is built (bakeStatic needs it drawn once:
-- from the 2nd frame; one not drawn by the 30th is left to its first sleep)
hook.Add("Think", "town1.prebake", function()
  if #prebake == 0 then prebakeFrames = 0 return end
  prebakeFrames = prebakeFrames + 1
  if prebakeFrames < 2 then return end
  local done, left = 0, {}
  for _, q in ipairs(prebake) do
    local h = q.h
    if h.id and not h.model and not h.dirty then
      if bakeHouse(h, q.name) then done = done + 1 else left[#left + 1] = q end
    end
  end
  print(("town1.lua: %d houses baked after the town was built (frame %d after it), %d not drawn yet"):format(done, prebakeFrames, #left))
  prebake = prebakeFrames < 30 and left or {}
end)

-- G430b r4: a broken house may sleep again once nothing of it moves (dormancy.rest; checked twice a second)
local restFrame = 0
hook.Add("Think", "town1.wreckRest", function()
  restFrame = restFrame + 1
  if not wreckSleep or restFrame % 30 ~= 0 then return end
  for _, h in pairs(houseOf) do
    if h.restless and h.id and h.dorm and breakable.atRest(h.id) then
      h.restless = nil
      dormancy.rest(h.dorm, true)
    end
  end
end)

-- G487: sleeping houses show the simplified stand-in when far, the full static model when near (hysteresis 10 m).
local function swapFar()
  local me = player.position and player.position()
  if not me then return end
  for _, h in pairs(houseOf) do
    if h.farInst and h.inst and h.centre then
      local d = Vec(me.x - h.centre.x, 0, me.z - h.centre.z):length() - h.radius
      local want = h.farShown and d > (T.FAR_SWAP or 70) - 10 or d > (T.FAR_SWAP or 70) + 10
      if want ~= h.farShown then
        h.farShown = want
        models.visible(h.inst, not want)
        models.visible(h.farInst, want)
      end
    end
  end
end
local swapFrame = 0
hook.Add("Think", "town1.far", function() swapFrame = swapFrame + 1 if swapFrame % 15 == 0 then swapFar() end end)

local function build()
  if built then return ids end
  if not ensure() then return ids end
  if models and models.limit and models.limit() < (T.MODEL_LIMIT or 4000) then models.limit(math.floor(T.MODEL_LIMIT or 4000)) end
  built = true
  shared.structures = shared.structures or {}
  -- the ground: flat grass over the whole town (the land is 400 m; most of town 1 lies past it)
  local W, H, mg = L.size[1], L.size[2], T.GROUND_MARGIN or 40
  local lo, hi = O + Vec(-mg, 0, -mg), O + Vec(W + mg, 0, H + 260)
  local grass = { color = Vec(0.48, 0.62, 0.28), material = M.Grass or M.Stone or 0, static = true }
  -- (Kees 15 Dec: "just a green colour") the land (look.lua, B.look.terrain.town1) draws town 1's grass, textured: the
  -- ground box stays to walk and drive on, unseen. The pond's walls keep their colour (wall), below the land's top.
  local land = shared.look and shared.look.town1Land
  local wall = { color = grass.color, material = grass.material, static = true }
  if land then grass.visible = false end
  -- Kees 19 Dec ("I could not remove part of the terrain"): the unseen grass box under the land filled every hole cut in
  -- it. Once the land carries the editor's saved work (look.landEdited), the land itself is the ground (it collides):
  -- no grass box. KHY_OPTION_TOWN1_GROUND=box keeps the box (before).
  local landIsGround = land and shared.look.landEdited and khy.option("town1_ground") ~= "box"
  local function slab(a, b, top, thick, look) -- a box from corner a to b on the ground, its top at `top`
    if b.x - a.x < 0.01 or b.z - a.z < 0.01 then return end
    if look == nil and landIsGround then return end -- the grass ground: the edited land is it
    local o = { pos = Vec((a.x + b.x) / 2, top - thick / 2, (a.z + b.z) / 2), size = Vec(b.x - a.x, thick, b.z - a.z) }
    for k, v in pairs(look or grass) do o[k] = v end
    physics.box(o)
  end
  -- G711 (G438's pond, Kees 8 Dec: "drive into the lake ... you restore it at the yard"): the old road's pond lay under
  -- town 1's ground; now a pond by the yard avenue (B.yard.town1Pond, in town 1's own space): the ground round a hole
  -- (thick there, so the hole's sides are walls), its floor, a ramp down into it from its -z side, its water
  local PD = (shared.balance.yard or {}).town1Pond
  local plo = PD and at(PD.lo)
  local phi = PD and at(PD.hi)
  if plo and plo.x > lo.x and phi.x < hi.x and plo.z > lo.z and phi.z < hi.z then
    local depth = PD.depth or 1.8
    local deep = depth + 0.5
    slab(lo, Vec(plo.x, 0, hi.z), 0, 0.5)
    slab(Vec(phi.x, 0, lo.z), hi, 0, 0.5)
    slab(Vec(plo.x, 0, lo.z), Vec(phi.x, 0, plo.z), 0, 0.5)
    slab(Vec(plo.x, 0, phi.z), Vec(phi.x, 0, hi.z), 0, 0.5)
    -- the hole's four walls (the ground round it is only 0.5 m thick)
    local m = 1.0
    slab(Vec(plo.x - m, 0, plo.z - m), Vec(plo.x, 0, phi.z + m), -0.5, deep - 0.5, wall)
    slab(Vec(phi.x, 0, plo.z - m), Vec(phi.x + m, 0, phi.z + m), -0.5, deep - 0.5, wall)
    slab(Vec(plo.x, 0, plo.z - m), Vec(phi.x, 0, plo.z), -0.5, deep - 0.5, wall)
    slab(Vec(plo.x, 0, phi.z), Vec(phi.x, 0, phi.z + m), -0.5, deep - 0.5, wall)
    if land then
      -- the land over the pond: a hole in it (round, its cells several metres: it takes more than the pond), and
      -- round the pond's edge, where the hole took the land away, a green collar just under the land's top
      local c = (plo + phi) * 0.5
      local r = (phi - plo):length() / 2 + 1
      hook.Run("HoleLand", Vec(c.x, 0, c.z), r)
      -- the water takes its depth from the land under it when made: the land there lowered to the pond floor first (else grey)
      hook.Run("SinkLand", plo, phi, 0, depth)
      local reach = r + 5
      local cLo, cHi = Vec(c.x - reach, 0, c.z - reach), Vec(c.x + reach, 0, c.z + reach)
      slab(cLo, Vec(plo.x, 0, cHi.z), -0.03, 0.4, wall)
      slab(Vec(phi.x, 0, cLo.z), cHi, -0.03, 0.4, wall)
      slab(Vec(plo.x, 0, cLo.z), Vec(phi.x, 0, plo.z), -0.03, 0.4, wall)
      slab(Vec(plo.x, 0, phi.z), Vec(phi.x, 0, cHi.z), -0.03, 0.4, wall)
    end
    local dirt = { color = Vec(0.36, 0.3, 0.22), material = M.Dirt or M.Stone or 0, static = true }
    slab(plo, phi, -depth, 0.5, dirt)
    local run = PD.ramp or 6
    local len = math.sqrt(run * run + depth * depth)
    local o = { pos = Vec((plo.x + phi.x) / 2, -depth / 2 - 0.25, plo.z + run / 2), size = Vec(phi.x - plo.x - 0.1, 0.5, len),
                rot = Vec(math.deg(math.atan(depth, run)), 0, 0) }
    for k, v in pairs(dirt) do o[k] = v end
    physics.box(o)
    local level = -(PD.below or 0.3)
    if water and water.lake then
      water.lake { x = (plo.x + phi.x) / 2, z = (plo.z + phi.z) / 2, size = math.min(phi.x - plo.x, phi.z - plo.z), level = level, wind = 1 }
    end
    pond = { lo = plo, hi = phi, level = level, floor = -depth }
    print(("town1.lua: a pond by the yard avenue at (%.0f, %.0f), %.1f m deep, its ramp from the -z side"):format((plo.x + phi.x) / 2, (plo.z + phi.z) / 2, depth))
  else
    slab(lo, hi, 0, 0.5)
    if PD then print("town1.lua: WARNING: B.yard.town1Pond lies off town 1's ground: no pond") end
  end
  shared.bladesKeepOutExtra = shared.bladesKeepOutExtra or {}
  table.insert(shared.bladesKeepOutExtra, { lo = lo - Vec(0, 1, 0), hi = hi + Vec(0, 1, 0) })
  if not land then hook.Run("SinkLand", lo, hi, O.y, 0.6) end -- (the land is town 1's own ground now: flat at its top)
  -- the streets
  local tiles = 0
  for _, s in ipairs(L.streets or {}) do
    for i = 1, #s.points - 1 do tiles = tiles + road(at(s.points[i]), at(s.points[i + 1]), s.width or 6) end
  end
  -- drempels: a yellow hump across the whole road, turned to the street it sits on (loose load bounces; G439)
  local bumps = 0
  for _, b in ipairs(L.drempels or {}) do
    local best, bw, by = math.huge, 6, 0
    for _, s in ipairs(L.streets or {}) do
      for i = 1, #s.points - 1 do
        local a, c = s.points[i], s.points[i + 1]
        local dx, dz = c[1] - a[1], c[2] - a[2]
        local l2 = dx * dx + dz * dz
        if l2 > 0.01 then
          local t = math.max(0, math.min(1, ((b[1] - a[1]) * dx + (b[2] - a[2]) * dz) / l2))
          local ex, ez = a[1] + dx * t - b[1], a[2] + dz * t - b[2]
          local d2 = ex * ex + ez * ez
          if d2 < best then best, bw, by = d2, s.width or 6, math.deg(math.atan(dx, dz)) end
        end
      end
    end
    local h = T.BUMP_HEIGHT or 0.08
    physics.box { pos = at(b, h / 2), size = Vec(bw, h, T.BUMP_LENGTH or 2.4), yaw = by,
                  color = Vec(0.95, 0.78, 0.3), material = M.Stone or 0, static = true }
    -- for speedbumps.lua (G439: a load shaken loose over it): where it is, along its street, how wide and long
    local r = math.rad(by)
    drempels[#drempels + 1] = { pos = at(b), fwd = Vec(math.sin(r), 0, math.cos(r)), width = bw, length = T.BUMP_LENGTH or 2.4 }
    bumps = bumps + 1
  end
  -- the park: its lake (the yard pond's water) and the speeltuin's sand
  local P = L.park
  if P and P.lake and water and water.lake then
    -- water.lake is square: a square over the whole oval, and a ring of grass round the oval over its corners, so the
    -- lake reads as the page's oval (its shore an N-sided polygon)
    local c = at(P.lake.centre)
    local rx, rz = P.lake.radius[1], P.lake.radius[2]
    local size = 2 * math.max(rx, rz) * (1 + (T.LAKE_WOBBLE or 0.24) * (T.LAKE_OUT or 0.4)) + 2
    local level = T.LAKE_LEVEL or 0.03
    local lo2, hi2 = Vec(c.x - size / 2 - 1, 0, c.z - size / 2 - 1), Vec(c.x + size / 2 + 1, 0, c.z + size / 2 + 1)
    if land then
      -- (Kees 15 Dec 19:24, the lake had gone grey) the water gets its depth from the land's height under it when it is made
      -- (0.03 over a flat land: all shallows, grey): sink the land under the lake first, the way the town's ground was
      -- sunk, and the old green ground back over it, its top 1 cm over the land
      hook.Run("SinkLand", lo2, hi2, 0, 0.6)
    end
    water.lake { x = c.x, z = c.z, size = size, level = level, wind = 1 }
    -- G873 r3 (phone 149e44c85: "pale wedge patches" round the park): the ring's pieces ended past the water's square
    -- (each as long as the square's corner is far), so they lay over the land's textured grass in pale wedges. Now each
    -- ends at the square (its far corners too), the square's corners get a box each, and the ring's grass is the land's
    -- shade (measured on the phone picture), not the old box green. KHY_OPTION_TOWN1_PARK_RING=old: as before.
    local oldRing = khy.option("town1_park_ring") == "old"
    local ringColour = oldRing and Vec(0.48, 0.62, 0.28) or Vec(0.35, 0.49, 0.23)
    local ringGrass = { color = ringColour, material = M.Grass or M.Stone or 0, static = true }
    if land then
      slab(lo2, hi2, 0.01, 0.5, ringGrass)
    end
    local edge = size / 2 + 0.5 -- m from c: where the ring stops (the water's square, size / 2, and a little over)
    -- how far a piece from `from` along `out`, `half` m wide either side (along `side`), reaches before a corner of it
    -- leaves the square
    local function toSquare(from, out, side, half)
      local t = math.huge
      for _, k in ipairs({ "x", "z" }) do
        local o = out[k]
        if math.abs(o) > 0.02 then
          local room = edge - (o > 0 and 1 or -1) * (from[k] - c[k]) - math.abs(side[k]) * half
          t = math.min(t, room / math.abs(o))
        end
      end
      return math.max(t, 0)
    end
    if not oldRing then
      local q = T.LAKE_CORNER or 5 -- m: the square's corners, past the reach of the pieces turned 45 degrees
      for _, sx in ipairs({ -1, 1 }) do
        for _, sz in ipairs({ -1, 1 }) do
          local k = Vec(c.x + sx * (edge - q / 2), 0, c.z + sz * (edge - q / 2))
          physics.box { pos = Vec(k.x, level + 0.02 - 0.25, k.z), size = Vec(q, 0.5, q), color = ringColour,
                        material = ringGrass.material, static = true }
        end
      end
    end
    -- each piece of grass wide enough to reach the square's edge from its own bit of shore, no further (it would lie over
    -- the land's grass, or the roads by the park)
    local n = math.floor(T.LAKE_SIDES or 48)
    for k = 0, n - 1 do
      local a0, a1 = 2 * math.pi * k / n, 2 * math.pi * (k + 1) / n
      local s0, s1 = lakeShape(a0), lakeShape(a1)
      local p0 = Vec(c.x + rx * s0 * math.cos(a0), 0, c.z + rz * s0 * math.sin(a0))
      local p1 = Vec(c.x + rx * s1 * math.cos(a1), 0, c.z + rz * s1 * math.sin(a1))
      local wide = size / 2 * math.sqrt(2) - math.min(rx, rz) * math.min(s0, s1) + 4
      local mid, d = (p0 + p1) * 0.5, p1 - p0
      local out = Vec(d.z, 0, -d.x); out = out / out:length()
      if out:dot(mid - c) < 0 then out = out * -1 end
      -- the shore: a sand band over the water's edge, so the lake has a beach and not a hard green rim
      local sh = T.SHORE or 2.4
      local band = mid + out * (sh / 2 - sh * 0.45)
      physics.box { pos = Vec(band.x, level + 0.035 - 0.25, band.z), size = Vec(d:length() * 1.5, 0.5, sh), yaw = math.deg(math.atan(d.x, d.z)) + 90,
                    color = Vec(0.74, 0.68, 0.52), material = M.Sand or M.Stone or 0, static = true }
      if not oldRing then wide = toSquare(mid, out, d / d:length(), d:length() * 0.75) end
      local box = mid + out * (wide / 2)
      if wide > 0.05 then
        physics.box { pos = Vec(box.x, level + 0.02 - 0.25, box.z), size = Vec(d:length() * 1.5, 0.5, wide), yaw = math.deg(math.atan(d.x, d.z)) + 90,
                      color = ringColour, material = ringGrass.material, static = true }
      end
    end
  end
  if P and P.speeltuin then
    local c = at(P.speeltuin.centre, 0.06) -- over the lake's grass ring (top 0.05)
    physics.box { pos = c, size = Vec(P.speeltuin.radius * 1.6, 0.04, P.speeltuin.radius * 1.6), color = Vec(0.86, 0.78, 0.55),
                  material = M.Sand or M.Stone or 0, static = true }
  end
  -- the park's footpath (light paving) and fietspad (red asphalt, as Dutch cycle paths), over the lake's grass ring
  -- (its top 0.05; two tops at one height fight in stripes)
  -- G873 r3 (phone 149e44c85: "a red lot outline on the ground"): that line is the park's fietspad (layout v8). Its
  -- red was the bright paint of a new one; now the dull red-brown of a worn one, so it reads as a path, not a line drawn
  -- round the park. KHY_OPTION_TOWN1_FIETSPAD=old: the bright red (before).
  local fietsRed = khy.option("town1_fietspad") == "old" and Vec(0.62, 0.3, 0.26) or Vec(0.46, 0.31, 0.28)
  for key, look in pairs({ footpath = { 2.0, Vec(0.78, 0.74, 0.66) }, fietspad = { 2.5, fietsRed } }) do
    local line = P and P[key]
    for i = 1, #(line or {}) - 1 do
      local a, b = at(line[i]), at(line[i + 1])
      local d = b - a
      if d:length() > 0.1 then
        local mid = (a + b) * 0.5
        physics.box { pos = Vec(mid.x, 0.06 - 0.25, mid.z), size = Vec(look[1], 0.5, d:length() + look[1]), yaw = math.deg(math.atan(d.x, d.z)),
                      color = look[2], material = M.Stone or 0, static = true }
      end
    end
  end
  -- the homes
  local homes, count, builtLots = 0, {}, {}
  for i, lot in ipairs(L.lots or {}) do
    local dormant = ((T.DORMANT_HOUSES or 0) > 0 or khy.option("dormant") == "1") and dormancy and dormancy.add and models and models.load
    local name = ("town1_%s_%d"):format(lot.building, i)
    local plan = house.plan { type = lot.building, units = lot.units, seed = lot.seed }
    if plan and plan.pieces then
      local parts = onLot(partsOf(plan), lot.yaw)
      local pos = at(lot.pos)
      houseOf[i] = { lot = lot, plan = plan, parts = parts, pos = pos }
      local id, why
      id, why = spawnHouse(i) -- dormant or not, built at first (a dormant one is baked and removed at its first sleep)
      -- the garden round it: the plan's fences and hedges, its garden shed (static boxes for now: the house is the job)
      local flip = math.floor((lot.yaw or 0) + 0.5) % 360 == 180
      local garden = {}
      for _, pc in ipairs(plan.pieces) do
        if GARDEN[pc.role] then
          local pp = flip and Vec(-pc.pos.x, pc.pos.y, -pc.pos.z) or pc.pos
          local q = pc.quat or { x = 0, y = 0, z = 0, w = 1 }
          if flip then q = { x = q.z, y = q.w, z = -q.x, w = -q.y } end -- turned 180 degrees about y: (0,1,0,0) * q
          garden[#garden + 1] = { role = pc.role, material = pc.material, pos = pp, size = pc.size, quat = q, physMaterial = M.Wood or 0,
                                  color = GARDEN[pc.role][pc.material] or GARDEN[pc.role].default }
        end
      end
      -- G677: town1_props.lua keeps the garden static until a player is near, then makes it one breakable structure
      if not (shared.town1Props and shared.town1Props.garden { pos = pos, pieces = garden }) then
        for _, g in ipairs(garden) do
          physics.box { pos = pos + g.pos, size = g.size, quat = g.quat, static = true, material = g.physMaterial, color = g.color }
        end
      end
      if id or dormant then
        if id then ids[#ids + 1] = id end
        shared.structures[name] = { id = id, origin = pos, parts = parts, lot = lot, plan = plan }
        if dormant then makeDormant(i, name, lot, plan) end
        builtLots[#builtLots + 1] = { name = name, lot = lot, plan = plan }
        homes = homes + (lot.units or 1)
        -- on the medal list (job.lua G431: its % over it, bronze/silver/gold) and the town map (G432, by its kind)
        local HL = shared.balance.houses and shared.balance.houses.list
        if HL then
          count[lot.building] = (count[lot.building] or 0) + 1
          local title = (NAMES[lot.building] or lot.building) .. " " .. count[lot.building]
          HL[#HL + 1] = { key = name, name = title, signUp = (plan.storeys or 2) * 2.9 + 3.5, kind = lot.building }
        end
        if plan.report and not plan.report.ok then print(("town1.lua: %s is not livable: %s"):format(name, table.concat(plan.report.lines or {}, "; "))) end
      else
        print(("town1.lua: lot %d (%s) could not be built: %s"):format(i, lot.building, tostring(why)))
      end
    end
  end
  -- trees: street trees down the house streets, the yard avenue and the cross road (not on a plot, a street or the
  -- park), and a ring of them round the park's lake. Synty trees (B.scenery.trees.models); a pack missing -> a trunk and
  -- a crown as boxes of the same size (cloud runs). The trunk is a box you bump into.
  -- (a frame later: the houses, roads and dressing in one call ran past the engine's 20M-instruction limit for one
  -- script call, cloud t8a, and the script was stopped)
  local function dress()
    print(("town1.lua: %d trees"):format(treesFor(builtLots)))
    if shared.town1Props then
      local r = shared.town1Props.report()
      print(("town1.lua: G677 props static until near: %d trees, %d gardens (KHY_OPTION_TOWN_PROPS=static: all static, the before)"):format(r.trees, r.gardens))
    end
  end
  if timer and timer.Simple then timer.Simple(0, dress) else dress() end
  if shared.bladesKeepOutRefresh then shared.bladesKeepOutRefresh() end
  for _, line in ipairs(lotsOffStreets(builtLots)) do print("town1.lua: WARNING: " .. line) end
  local left = {}
  for role, n in pairs(skipped) do left[#left + 1] = role .. " " .. n end
  table.sort(left)
  print(("town1.lua: town 1 stands (layout v%s): %d homes in %d buildings, %d road tiles, %d drempels; left out: %s"):format(tostring(L.version), homes, #ids,
    tiles, bumps, table.concat(left, ", ")))
  return ids
end

-- Where you arrive (G645 r2, BUILD 13 Dec: from the old entry on the yard avenue you saw no houses): on the first row
-- street, west of the first row (the lot marked first), looking down the street along both rows.
local function start()
  if not ensure() then return nil end
  local first
  for _, lot in ipairs(L.lots or {}) do if lot.first then first = lot break end end
  first = first or (L.lots or {})[1]
  if first then
    for _, s in ipairs(L.streets or {}) do
      if s.id == first.street then
        local a, b = s.points[1], s.points[#s.points]
        local dx, dz = b[1] - a[1], b[2] - a[2]
        local len = math.sqrt(dx * dx + dz * dz)
        local ux, uz = dx / len, dz / len
        -- back along the street from the lot, 22 m, on the street's right half
        local t = (first.pos[1] - a[1]) * ux + (first.pos[2] - a[2]) * uz - 22
        local px, pz = a[1] + ux * t - uz * 1.5, a[2] + uz * t + ux * 1.5
        return at({ px, pz }), Vec(ux, 0, uz)
      end
    end
  end
  return at({ L.size[1] / 2, L.size[2] }), Vec(0, 0, -1)
end

-- Where your pickup is parked in town 1 (the old town's spot, B.yard.pickup, lies under town 1's far corner, off its
-- streets): PICKUP_AHEAD m down the street from where you arrive, on the same side, facing along it. Returns pos, yaw.
local function parking()
  local p, f = start()
  if not p then return nil end
  return p + f * (T.PICKUP_AHEAD or 14), math.deg(math.atan(f.x, f.z))
end

-- G711: the way along town 1's streets from `from` to `to` (world points; `to` left out: the yard avenue's yard end,
-- the gate), down the middle of each street: a list of world points, the first where `from` meets its nearest street,
-- the last where `to` does. Shortest by street length (the street points and every place one street meets another are
-- the corners). nil without the layout or when no street joins the two. Tests drive it as they drove the old town's
-- road (B.yard.road); a route line for the player can use it too.
local function nearestOn(sx, sz)
  local best
  for si, st in ipairs(L.streets) do
    local run = 0
    for i = 1, #st.points - 1 do
      local a, b = st.points[i], st.points[i + 1]
      local dx, dz = b[1] - a[1], b[2] - a[2]
      local len2 = dx * dx + dz * dz
      local seg = math.sqrt(len2)
      local t = len2 > 0 and math.max(0, math.min(1, ((sx - a[1]) * dx + (sz - a[2]) * dz) / len2)) or 0
      local px, pz = a[1] + dx * t, a[2] + dz * t
      local d = (px - sx) ^ 2 + (pz - sz) ^ 2
      if not best or d < best.d then best = { d = d, street = si, along = run + seg * t, x = px, z = pz } end
      run = run + seg
    end
  end
  return best
end
local function route(from, to)
  if not (ensure() and from) then return nil end
  local ya = nil
  for _, st in ipairs(L.streets) do if st.id == "yard_avenue" then ya = st.points[#st.points] end end
  local tx, tz
  if to then tx, tz = to.x - O.x, to.z - O.z elseif ya then tx, tz = ya[1], ya[2] else return nil end
  local a, b = nearestOn(from.x - O.x, from.z - O.z), nearestOn(tx, tz)
  if not (a and b) then return nil end
  -- the stops on each street: its points, where other streets' ends touch it, and the two ends of the way
  local stops = {}
  for si = 1, #L.streets do stops[si] = {} end
  local function add(si, along, x, z) table.insert(stops[si], { along = along, x = x, z = z }) end
  for si, st in ipairs(L.streets) do
    local run = 0
    for i, pt in ipairs(st.points) do
      add(si, run, pt[1], pt[2])
      if st.points[i + 1] then run = run + math.sqrt((st.points[i + 1][1] - pt[1]) ^ 2 + (st.points[i + 1][2] - pt[2]) ^ 2) end
    end
    for _, e in ipairs({ st.points[1], st.points[#st.points] }) do
      -- every other street this end lies on (within 1 m) gets a stop there
      for oi, ot in ipairs(L.streets) do
        if oi ~= si then
          local run2 = 0
          for k = 1, #ot.points - 1 do
            local p, q = ot.points[k], ot.points[k + 1]
            local dx, dz = q[1] - p[1], q[2] - p[2]
            local len2 = dx * dx + dz * dz
            local seg = math.sqrt(len2)
            local t = len2 > 0 and math.max(0, math.min(1, ((e[1] - p[1]) * dx + (e[2] - p[2]) * dz) / len2)) or 0
            if (p[1] + dx * t - e[1]) ^ 2 + (p[2] + dz * t - e[2]) ^ 2 < 1.0 then add(oi, run2 + seg * t, e[1], e[2]) end
            run2 = run2 + seg
          end
        end
      end
    end
  end
  add(a.street, a.along, a.x, a.z)
  add(b.street, b.along, b.x, b.z)
  -- nodes by place (0.5 m grid), edges along each street between its stops in order
  local id, nodes, edges = {}, {}, {}
  local function node(x, z)
    local k = math.floor(x * 2 + 0.5) .. ":" .. math.floor(z * 2 + 0.5)
    if not id[k] then nodes[#nodes + 1] = { x = x, z = z }; id[k] = #nodes; edges[#nodes] = {} end
    return id[k]
  end
  for si = 1, #L.streets do
    table.sort(stops[si], function(p, q) return p.along < q.along end)
    for i = 1, #stops[si] - 1 do
      local p, q = stops[si][i], stops[si][i + 1]
      local u, v = node(p.x, p.z), node(q.x, q.z)
      if u ~= v then
        local w = q.along - p.along
        table.insert(edges[u], { v, w }); table.insert(edges[v], { u, w })
      end
    end
  end
  local s, g = node(a.x, a.z), node(b.x, b.z)
  local dist, prev, done = { [s] = 0 }, {}, {}
  while true do
    local u
    for n, d in pairs(dist) do if not done[n] and (not u or d < dist[u]) then u = n end end
    if not u or u == g then break end
    done[u] = true
    for _, e in ipairs(edges[u]) do
      local nd = dist[u] + e[2]
      if not dist[e[1]] or nd < dist[e[1]] then dist[e[1]] = nd; prev[e[1]] = u end
    end
  end
  if not dist[g] then return nil end
  local way, n = {}, g
  while n do table.insert(way, 1, at({ nodes[n].x, nodes[n].z })); n = prev[n] end
  return way, dist[g]
end

shared.town1 = { build = build, start = start, parking = parking, drempels = function() return drempels end,
                 route = route,
                 pond = function() return pond end, -- G711: { lo, hi, level, floor } once built (care.lua's drowning)
                 built = function() return built end, -- its ground and streets are there
                 ids = function() return ids end, layout = nil } -- layout: the file, once built

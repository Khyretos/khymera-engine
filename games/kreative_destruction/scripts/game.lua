-- game.lua: the job site of the first day (docs/SPEC.md M1, docs/DECISIONS.md D-21).
--
-- You start on the pavement, looking at the plot. From there:
--   straight ahead  the wooden hut's plot (the hut itself is scripts/hut.lua, step M2)
--   on your left    the base: the portable office, with the ute parked beside it
--   on your right   the container (the skip): drop pieces in, get paid (step M5)
--   in between      the foreman's spot (step M8)
-- The street runs behind you. Axes: -Z is "ahead" from the start, -X is "left".
--
-- The site is a level you make in the editor (B8, Kees: everything editable in the editor):
-- levels/site.level.json. Open it in the editor's Level panel (Scene view, bottom tab "Level"; type
-- site in the name box, press Open). What each thing in it is:
--   a box (brush)        the ground: its Material says which (grass, asphalt, paving, kerb, dirt,
--                        concrete); the one named "plot" is the earth inside the fence
--   Player start         where you start, facing its Turn
--   site_spot            a place the other scripts use, by its `name` prop: base, ute, skip, foreman
--   wood_hut             the breakable wooden hut (scripts/hut.lua): its place is the middle of its
--                        floor; its props are its sizes in metres (width, depth, height, door_width...)
--   concrete_slab        the breakable concrete slab under the hut (scripts/hut.lua): `size` "x y z" (y the
--                        thickness), `chunk` (the size it breaks into), `material`; its place is the middle
--                        of its underside
--   structure_box        one more breakable box in a structure (scripts/hut.lua): `structure` (hut),
--                        `size` "x y z", `material` (wood, steel, brick...), `grain` (x, y or z)
--   prop                 a Synty model: `model` (its name in docs/ASSETS.md), the Turn (0, 90, 180,
--                        270), `stand` "x y z" and `color` "r g b" for the box that stands in without
--                        the pack, `material` (Wood, Metal...), `solid` false to walk through,
--                        `extras` "Model x y z" (a part the model file leaves out)
--   fence_line           wire fence panels from it to `to` "x y z", with a `gap` (metres) in the middle
--   shop_computer        the base's computer (scripts/shop.lua): `range` (metres you stand within to
--                        use it), `desk` "x y z" (the desk's size)
-- Change a thing in the panel, Save, and the game reloads the site.
--
-- Every model comes from shared.assets (scripts/00_assets.lua, docs/ASSETS.md). On a machine
-- without the Synty packs (the cloud), a plain box of the same size stands in, so the site
-- still works and the log says which model was missing.

local A = shared.assets
local M = audio and audio.materials() or {}

local LEVEL = (khy and khy.option and khy.option("level")) or "site"
local ok, lv = pcall(blockout.read, LEVEL)
if not ok then
  print("game.lua: no level '" .. LEVEL .. "' (" .. tostring(lv) .. "); make it in the editor's Level panel")
  -- A flat dirt yard so the player doesn't fall forever (a test that copies only scripts/ has no levels/).
  lv = { brushes = { { shape = "box", material = "dirt", pos = Vec(0, -0.25, 0), size = Vec(80, 0.5, 80) } }, entities = {} }
end
local function vecOf(text, default)
  local x, y, z = tostring(text or ""):match("^%s*(%-?[%d%.]+)[%s,]+(%-?[%d%.]+)[%s,]+(%-?[%d%.]+)%s*$")
  if not x then return default end
  return Vec(tonumber(x), tonumber(y), tonumber(z))
end

-- Where things stand, read from the level (the defaults only if a spot is missing from it).
local SITE = {
  start = Vec(0, 0, 11), startFacing = Vec(0, 0, -1),
  plot = { min = Vec(-20, 0, -16), max = Vec(20, 0, 6) }, -- inside the fence: the "plot" box
  gate = 6,                      -- metres of open fence in the front (the front fence_line's gap)
  hut = Vec(0, 0, -5),           -- the middle of the hut's floor (scripts/hut.lua builds there)
  hutSize = Vec(4, 0, 3),        -- its footprint
  base = Vec(-10, 0, -2), ute = Vec(-13, 0, 2.6), skip = Vec(9, 0, -1), foreman = Vec(-2.5, 0, 1.5),
}
for _, e in ipairs(lv.entities) do
  if e.class == "info_player_start" then
    SITE.start = e.pos
    local r = math.rad(e.yaw or 0)
    SITE.startFacing = Vec(math.sin(r), 0, -math.cos(r))
  elseif e.class == "site_spot" and e.props.name then
    SITE[e.props.name] = e.pos
    if e.props.name == "hut" then SITE.hutSize = vecOf(e.props.size, SITE.hutSize) end
  elseif e.class == "wood_hut" then
    SITE.hut = e.pos
    SITE.hutSize = Vec(tonumber(e.props.width) or SITE.hutSize.x, 0, tonumber(e.props.depth) or SITE.hutSize.z)
  elseif e.class == "fence_line" and tonumber(e.props.gap) then
    SITE.gate = tonumber(e.props.gap)
  end
end
for _, b in ipairs(lv.brushes) do
  if b.name == "plot" then
    SITE.plot = { min = Vec(b.pos.x - b.size.x / 2, 0, b.pos.z - b.size.z / 2), max = Vec(b.pos.x + b.size.x / 2, 0, b.pos.z + b.size.z / 2) }
  end
end
shared.site = SITE -- the other scripts (hut, foreman, skip) read the layout from here
shared.level = lv  -- the level as read (hut.lua takes the hut's sizes and extra boxes from it)
shared.vecOf = vecOf

local missing = {}

-- A static box: part of the level. `size` is the full size in metres.
local function block(pos, size, color, material, visible)
  return physics.box { pos = pos, size = size, color = color, material = material or M.Stone or 0, static = true,
    visible = visible ~= false }
end

-- G155 (Kees 2026-11-28: "the container should be ... hollow", "you can even climb on top of the container"):
-- a hollow thing (a skip, a bin) is a floor and four walls `t` thick round its bounds, open at the top, instead
-- of one solid box: pieces thrown in fall inside, and nobody stands on a lid it hasn't got. Returns the bodies
-- (a list). Prop "hollow" in the level: the walls' thickness in metres.
local function shell(pos, size, t, color, material, visible)
  local hx, hz = size.x / 2, size.z / 2
  local y0 = pos.y - size.y / 2
  local floor = math.min(t * 1.5, size.y / 4)
  local wallY, wallH = y0 + size.y / 2, size.y
  return {
    block(Vec(pos.x, y0 + floor / 2, pos.z), Vec(size.x, floor, size.z), color, material, visible),
    block(Vec(pos.x - hx + t / 2, wallY, pos.z), Vec(t, wallH, size.z), color, material, visible),
    block(Vec(pos.x + hx - t / 2, wallY, pos.z), Vec(t, wallH, size.z), color, material, visible),
    block(Vec(pos.x, wallY, pos.z - hz + t / 2), Vec(size.x - 2 * t, wallH, t), color, material, visible),
    block(Vec(pos.x, wallY, pos.z + hz - t / 2), Vec(size.x - 2 * t, wallH, t), color, material, visible),
  }
end
-- Takes out what place() made solid: one body or a hollow thing's list.
local function removeBodies(body)
  if type(body) == "table" then
    for _, b in ipairs(body) do physics.remove(b) end
  elseif body then
    physics.remove(body)
  end
end
shared.removeBodies = removeBodies

-- Where a placed model stands, as place() puts it: its middle and full size in the world (quarter turns
-- swap x and z), its bottom on pos.y. Without the pack: the `stand` box. The skip pays for what lies inside
-- this (skip.lua), so it is the model's real size, not a guess.
local function footprint(name, pos, yaw, opts)
  opts = opts or {}
  yaw = yaw or 0
  local quarter = math.floor((yaw % 360) / 90 + 0.5) % 4
  local path = A.path(name, opts.pack)
  local model = path and models.load(path)
  local lo, hi
  if model then lo, hi = models.bounds(model) end
  if lo and hi then
    local size, mid = hi - lo, (lo + hi) * 0.5
    local mx, mz = mid.x, mid.z
    if quarter == 1 then mx, mz = mid.z, -mid.x
    elseif quarter == 2 then mx, mz = -mid.x, -mid.z
    elseif quarter == 3 then mx, mz = -mid.z, mid.x end
    local sx, sz = size.x, size.z
    if quarter % 2 == 1 then sx, sz = sz, sx end
    return Vec(pos.x + mx, pos.y + size.y / 2, pos.z + mz), Vec(sx, size.y, sz)
  end
  local st = opts.stand or Vec(1, 1, 1)
  local sx, sz = st.x, st.z
  if quarter % 2 == 1 then sx, sz = sz, sx end
  return Vec(pos.x, pos.y + st.y / 2, pos.z), Vec(sx, st.y, sz)
end
shared.footprint = footprint

-- Places a Synty model by its name in docs/ASSETS.md, standing on the ground at `pos`, turned
-- `yaw` degrees (0, 90, 180 or 270: the collision box turns with it). `solid`: you can't walk
-- through it (a box round its bounds; `hollow` = t: a floor and four walls t thick, open at the top).
-- Without the pack: a box of `stand` size in `color`.
local function place(name, pos, yaw, opts)
  opts = opts or {}
  yaw = yaw or 0
  local path = A.path(name, opts.pack)
  local model = path and models.load(path)
  local lo, hi, body
  if model then
    lo, hi = models.bounds(model)
  end
  local quarter = math.floor((yaw % 360) / 90 + 0.5) % 4
  if model and lo and hi then
    local size = hi - lo
    local mid = (lo + hi) * 0.5
    -- the model's middle after the yaw turn (quarter turns only)
    local mx, mz = mid.x, mid.z
    if quarter == 1 then mx, mz = mid.z, -mid.x
    elseif quarter == 2 then mx, mz = -mid.x, -mid.z
    elseif quarter == 3 then mx, mz = -mid.z, mid.x end
    local at = Vec(pos.x, pos.y - lo.y, pos.z) -- stand it on the ground
    local inst = models.spawn(model, { pos = at, yaw = yaw, group = opts.group or "site" })
    -- Parts Unity's prefab puts on but the model file leaves out (the wheelbarrow's wheel): each
    -- {name, offset} at that offset in the model's own space, turned with it.
    for _, extra in ipairs(opts.extras or {}) do
      local epath = A.path(extra[1], opts.pack)
      local em = epath and models.load(epath)
      if em then
        local o = extra[2]
        local ox, oz = o.x, o.z
        if quarter == 1 then ox, oz = o.z, -o.x
        elseif quarter == 2 then ox, oz = -o.x, -o.z
        elseif quarter == 3 then ox, oz = -o.z, o.x end
        models.spawn(em, { pos = Vec(at.x + ox, at.y + o.y, at.z + oz), yaw = yaw, group = opts.group or "site" })
      end
    end
    if opts.solid ~= false then
      local sx, sz = size.x, size.z
      if quarter % 2 == 1 then sx, sz = sz, sx end
      if opts.hollow then
        body = shell(Vec(at.x + mx, at.y + mid.y, at.z + mz), Vec(sx, size.y, sz), opts.hollow, nil, opts.material, false)
      else
        body = block(Vec(at.x + mx, at.y + mid.y, at.z + mz), Vec(sx, size.y, sz), nil, opts.material, false)
      end
    end
    return inst, size, body
  end
  -- stand-in: the pack isn't on this machine
  if not missing[name] then
    missing[name] = true
    missing[#missing + 1] = name
  end
  local s = opts.stand or Vec(1, 1, 1)
  local sx, sz = s.x, s.z
  if quarter % 2 == 1 then sx, sz = sz, sx end
  local body
  if opts.hollow then
    body = shell(Vec(pos.x, pos.y + s.y / 2, pos.z), Vec(sx, s.y, sz), opts.hollow, opts.color or Vec(0.6, 0.6, 0.6), opts.material, true)
  else
    body = block(Vec(pos.x, pos.y + s.y / 2, pos.z), Vec(sx, s.y, sz), opts.color or Vec(0.6, 0.6, 0.6), opts.material, true)
  end
  return nil, s, body
end
shared.place = place -- yard_kit.lua puts the skip down again where you want it

-- The ground: each box of the level, in its material's colour (Kees 2026-11-23: all level, no step
-- between pavement and grass unless a kerb is meant; each surface sits 4 mm over the one under it,
-- only so they don't flicker; the level's boxes are made so).
local GROUND = {
  grass = { Vec(0.36, 0.45, 0.30), M.Grass or M.Stone }, asphalt = { Vec(0.22, 0.22, 0.24), M.Stone },
  paving = { Vec(0.62, 0.61, 0.58), M.Stone }, kerb = { Vec(0.72, 0.72, 0.70), M.Stone },
  dirt = { Vec(0.45, 0.38, 0.30), M.Dirt or M.Stone }, concrete = { Vec(0.58, 0.57, 0.55), M.Concrete or M.Stone },
  wood = { Vec(0.55, 0.4, 0.25), M.Wood or M.Stone }, steel = { Vec(0.36, 0.4, 0.45), M.Metal or M.Stone },
}
for _, b in ipairs(lv.brushes) do
  if b.shape == "box" and not b.cut then
    local g = GROUND[b.material] or { Vec(0.5, 0.5, 0.5), M.Stone }
    -- A box the textured terrain draws instead (B.look.terrain.paint, look.lua) stays for walking on, unseen.
    local L = shared.balance.look
    local underTerrain = L and L.terrain and L.terrain.paint and L.terrain.paint[b.material] and terrain and terrain.create
    physics.box { pos = b.pos, size = b.size, yaw = b.yaw or 0, color = g[1], material = g[2] or 0, static = true,
      visible = not underTerrain }
  end
end

-- The wire fence: panels every `step` metres along each fence_line (the Synty panel's own width
-- when the pack is there), leaving its `gap` open in the middle.
local function fenceLine(model, from, to, gapWidth)
  local path = A.path(model)
  local fm = path and models.load(path)
  local step = 3
  if fm then
    local lo, hi = models.bounds(fm)
    if lo and hi and hi.x - lo.x > 0.5 then step = hi.x - lo.x end
  end
  local d = to - from
  local len = d:length()
  if len < 0.1 then return end
  local dir = d / len
  local yaw = (math.abs(dir.x) > 0.5) and 0 or 90
  local n = math.max(1, math.floor(len / step + 0.5))
  local gapMid = (from + to) * 0.5
  for i = 0, n - 1 do
    local c = from + dir * ((i + 0.5) * len / n)
    if not (gapWidth and (c - gapMid):length() < gapWidth / 2) then
      place(model, c, yaw, { stand = Vec(len / n, 2, 0.1), color = Vec(0.55, 0.57, 0.6) })
    end
  end
end

-- A row of Synty ground tiles (Kees 2026-12-06 23:05: "we have road elements from Synty, why a black pavement out of our
-- own textures?"): level entity class "tile_row", from its pos to props `to` ("x y z"), tiles of props `model` (the Town
-- pack's SM_Env_Road_01 / SM_Env_Sidewalk_Straight_01, 5 x 5 m) side by side, each turned `yaw` (0/90/180/270) and filling
-- its own cell, the row's pos being the cells' low corner (smallest x and z). `lift` m up (default 0.012: above the ground
-- box under it, which stays as the walkable floor). No collider of their own. Grass blades keep off them (look.lua reads
-- shared.bladesKeepOutExtra). What you can edit: the entity in the editor's Level panel (pos, to, model, yaw, lift,
-- texture). A tile whose pack picture isn't its model's own (the Town pack's road: its FBX falls back to the sign atlas,
-- flags and "FOR SALE" all over the street on PC n109) is drawn with props `texture`, else B.tileTextures[model], and
-- lit brighter by B.tileTints[model] (a colour multiplied in) when its picture is darker than the game's look.
local function tileRow(model, from, to, yaw, lift, texture)
  texture = texture or (shared.balance.tileTextures or {})[model]
  local tint = (shared.balance.tileTints or {})[model]
  local path = A.path(model)
  local m = path and models.load(path)
  if not m then missing[#missing + 1] = model; return 0 end
  local lo, hi = models.bounds(m)
  local q = math.floor(((yaw or 0) % 360) / 90 + 0.5) % 4
  -- the model's box turned by the yaw (quarter turns), its low corner and size on the ground
  local function turn(x, z)
    if q == 1 then return z, -x elseif q == 2 then return -x, -z elseif q == 3 then return -z, x end
    return x, z
  end
  local ax, az = turn(lo.x, lo.z)
  local bx, bz = turn(hi.x, hi.z)
  local minX, minZ = math.min(ax, bx), math.min(az, bz)
  local sx, sz = math.abs(bx - ax), math.abs(bz - az)
  if sx < 0.5 or sz < 0.5 then return 0 end
  local x0, z0 = math.min(from.x, to.x), math.min(from.z, to.z)
  local nx = math.max(1, math.floor((math.abs(to.x - from.x)) / sx + 0.5))
  local nz = math.max(1, math.floor((math.abs(to.z - from.z)) / sz + 0.5))
  local y = from.y + (lift or 0.012) - hi.y -- the tile's top surface at ground + lift
  local n = 0
  for i = 0, nx - 1 do
    for k = 0, nz - 1 do
      local cx, cz = x0 + i * sx, z0 + k * sz
      local inst = models.spawn(m, { pos = Vec(cx - minX, y, cz - minZ), yaw = yaw or 0, group = "Ground tiles", tint = tint })
      if inst and texture then
        local ok, why = models.texture(inst, texture)
        if n == 0 then print("game.lua: " .. model .. (ok and (" drawn with " .. texture) or (" keeps its own picture: " .. tostring(why)))) end
      end
      n = n + 1
    end
  end
  shared.bladesKeepOutExtra = shared.bladesKeepOutExtra or {}
  table.insert(shared.bladesKeepOutExtra, { lo = Vec(x0, -1, z0), hi = Vec(x0 + nx * sx, 1, z0 + nz * sz) })
  return n
end

shared.tileRow = tileRow -- town.lua lays its road with the same tiles

-- A loose prop (B.props.loose): a real physics object of the model's own shape, weight and material, that topples,
-- breaks and can be carried. nil when it can't be (no pack, no breakables, a turned prop): place() it instead.
local PROPS = (shared.balance.props or {}).loose or {}
local propMaterials = {}
local looseProps = {}
shared.looseProps = looseProps -- tests
local function looseProp(name, pos, yaw)
  local spec = PROPS[name]
  if not spec or not (breakable and breakable.box and materials and materials.define) then return nil end
  local quarter = math.floor(((yaw or 0) % 360) / 90 + 0.5) % 4
  if quarter % 2 == 1 then return nil end -- no turn on breakable.box yet
  local path = A.path(name)
  local model = path and models.load(path)
  if not model then return nil end
  local id = "prop_" .. name:lower()
  if not propMaterials[id] then
    local base = materials.get(spec.like) or {}
    local def = { like = spec.like, density = spec.density or base.density, shell = spec.shell }
    local ok, why = materials.define { [id] = def }
    if not ok then print("game.lua: prop material " .. id .. ": " .. tostring(why)); return nil end
    shared.materialFamily = shared.materialFamily or {}
    shared.materialFamily[id] = ({ plastic = "stone", cardboard = "wood", concrete = "stone" })[spec.like] or spec.like
    propMaterials[id] = true
  end
  local lo, hi = models.bounds(model)
  local size = hi - lo
  local mid = (lo + hi) * 0.5
  local b, why = breakable.box { pos = Vec(pos.x + mid.x, pos.y + size.y * 0.5 + 0.01, pos.z + mid.z), size = size, model = model,
    material = id, chunk = spec.chunk or math.max(0.08, math.min(size.x, size.y, size.z) * 0.8), arm = 3, seed = #looseProps + 1 }
  if not b then print("game.lua: " .. name .. " stays put: " .. tostring(why)); return nil end
  looseProps[#looseProps + 1] = { id = b, name = name, material = id }
  return b
end

-- The props and fences of the level.
for _, e in ipairs(lv.entities) do
  local pr = e.props or {}
  if e.class == "prop" and pr.model then
    local extras
    if pr.extras then
      local name, x, y, z = pr.extras:match("^%s*(%S+)%s+(%-?[%d%.]+)%s+(%-?[%d%.]+)%s+(%-?[%d%.]+)")
      if name then extras = { { name, Vec(tonumber(x), tonumber(y), tonumber(z)) } } end
    end
    local opts = { stand = vecOf(pr.stand, Vec(1, 1, 1)), color = vecOf(pr.color, Vec(0.6, 0.6, 0.6)),
      material = pr.material and M[pr.material] or nil, solid = pr.solid ~= "false", extras = extras,
      hollow = tonumber(pr.hollow) }
    local inst, size, body
    do -- where it stands, for what is placed later round it (meteor_house.lua keeps its furniture off these)
      local mid, sz = footprint(pr.model, e.pos, e.yaw or 0, opts)
      shared.levelFootprints = shared.levelFootprints or {}
      table.insert(shared.levelFootprints, { name = pr.model, min = mid - sz * 0.5, max = mid + sz * 0.5 })
    end
    if pr.enterable == "true" and A and A.path(pr.model) and models.load(A.path(pr.model)) then
      -- a building you walk into (the base office): site_base.lua builds it, open, from its model
      shared.enterableSpots = shared.enterableSpots or {}
      table.insert(shared.enterableSpots, { pos = e.pos, yaw = e.yaw or 0, model = pr.model })
    elseif pr.driver == "foreman" and (shared.state and not shared.state.foremanGone) then
      -- the foreman's truck (Kees 2026-12-06 13:04: he drives off in it when the tutorial is done): foreman.lua places
      -- and drives it; once he has gone it is not there
      local route -- props "route": "x y z; x y z; ..." the way he drives out (foreman.lua), edited in the Level panel
      for p in (pr.route or ""):gmatch("[^;]+") do
        local v = vecOf(p)
        if v then route = route or {}; route[#route + 1] = v end
      end
      shared.uteSpot = { pos = e.pos, yaw = e.yaw or 0, model = pr.model, stand = opts.stand, color = opts.color, route = route }
    elseif pr.driver == "foreman" then -- (gone)
    elseif pr.cart == "true" then -- a cart you push: wheelbarrow.lua builds it here
      shared.cartSpots = shared.cartSpots or {}
      table.insert(shared.cartSpots, { pos = e.pos, yaw = e.yaw or 0, model = pr.model, extras = extras, color = opts.color })
    elseif not looseProp(pr.model, e.pos, e.yaw or 0) then inst, size, body = place(pr.model, e.pos, e.yaw or 0, opts) end
    local _ = size
    -- The skip can be picked up and put down elsewhere (yard_kit.lua): it keeps how it was placed.
    if SITE.skip and (e.pos - SITE.skip):length() < 0.5 then
      shared.skipProp = { inst = inst, body = body, model = pr.model, yaw = e.yaw or 0, opts = opts }
    end
  elseif e.class == "tile_row" then
    local to = vecOf(pr.to)
    if to and pr.model then tileRow(pr.model, e.pos, to, tonumber(pr.yaw) or e.yaw or 0, tonumber(pr.lift), pr.texture) end
  elseif e.class == "fence_line" then
    local to = vecOf(pr.to)
    if to then fenceLine(pr.model or "SM_Prop_Fence_Wire_01", e.pos, to, tonumber(pr.gap)) end
  end
end

if #looseProps > 0 then print(("game.lua: %d props are loose physics objects (B.props.loose)"):format(#looseProps)) end
if #missing > 0 then
  print(("game.lua: %d Synty model(s) not on this machine, boxes stand in: %s"):format(#missing,
    table.concat(missing, ", ")))
end

hook.Add("Init", "game.start", function()
  if player and player.teleport then player.teleport(SITE.start, SITE.startFacing) end
  print("Kreative Destruction: the wooden hut is ahead, the base on your left, the container on your right.")
end)

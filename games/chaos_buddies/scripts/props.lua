-- (KHY_OPTION_PERFOFF=props leaves them out: _mapgen.lua)
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)
if shared.cb and shared.cb.perfOff and shared.cb.perfOff("props") then shared.cb.breakProp = function() end; return end
-- props.lua: the things lying around in each base, one real prop each (2026-11-29: "make the props be
-- their actual individual prop instead of the setpiece ... boxes just floating ... colisionboxes defined
-- instead of just squares ... the material so players can see them bending or breaking").
--
--   * LOOSE  boxes, pallets, barrels, paint cans, cones, planks: the textured Synty model on a body in its own
--            shape (a box for a box, a cylinder for a barrel, a cone for a cone, a long board for a plank).
--            The model turns with the body every frame. Slaps, swings, shots and blasts push them; walking
--            into them nudges them. Everything starts just above where it rests and settles: nothing floats.
--   * BREAKS cardboard boxes and pallets have a few hit points. A blast, a hammer swing, shots, a charged
--            slap or a hard crash takes them; at 0 the prop turns into a breakable copy of itself
--            (breakable.box with its model, wood) right where it is, and that bursts into pieces of the box.
--   * STATIC shelves and racks are their posts and boards (things lie ON them, you see through them); the
--            generator, container, barriers and the like get a shape fitted to the mesh (shapes.fit), a plain
--            box only when the mesh can't be fitted.
-- Laid out in the arena's red base; every other base is that one moved and turned (shared.cb.baseAt).

local C, BR = "POLYGON_Construction/", "POLYGON_BattleRoyale/"
local K = tune.table("baseScene", {
  SCENE_CHECK_S = 1, -- s: with the editor open, how often levels/base.level.json is read again for edits (G552)
  -- (G849, phone 97edafbf0: following every loose prop's body each frame cost 1.5 ms of a 19 ms frame) a prop still for
  -- REST_FRAMES frames is looked at every REST_EVERY-th frame only, until something moves it (a shove wakes it at once)
  REST_FRAMES = 30,
  REST_EVERY = 4,
}, "Base scene")
local RED_MIDDLE_X = -30 -- x of the arena's red base's middle (arena.lua RED_MIDDLE): the base scene's 0
local GROUP = setmetatable({}, { __index = function(_, team) return tostring(team):gsub("^%l", string.upper) .. " base" end })
local M = audio and audio.materials() or {}
local SND = { metal = M.Metal or M.Steel or 0, wood = M.Wood or 0, plastic = M.Plastic or M.Rubber or M.Wood or 0 }
models.limit(4000)

-- a spot given in the arena's red base, in `team`'s base of whatever map (arena.lua shared.cb.baseAt: every base is that
-- one moved and turned; the Ring's four, Map 1's, the arena's blue turned half round)
local function at(team, x, z) return shared.cb.baseAt(team, x, z) end
local function turn(team, yaw) return shared.cb.baseTurn(team, yaw or 0) end
-- every base the map has (arena.lua: the Ring has four)
local TEAMS = {}
for _, id in ipairs(shared.cb.teams or { "red", "blue" }) do if shared.cb.bases[id] then TEAMS[#TEAMS + 1] = id end end
-- a model-space offset turned by yaw degrees (the engine's turn, as items.lua's itemBox)
local function yawed(v, yaw)
  local r = math.rad(yaw)
  local cs, sn = math.cos(r), math.sin(r)
  return Vec(v.x * cs + v.z * sn, v.y, -v.x * sn + v.z * cs)
end
-- v turned by the quaternion q {x, y, z, w}
local function qrot(q, v)
  local tx = 2 * (q.y * v.z - q.z * v.y)
  local ty = 2 * (q.z * v.x - q.x * v.z)
  local tz = 2 * (q.x * v.y - q.y * v.x)
  return Vec(v.x + q.w * tx + (q.y * tz - q.z * ty), v.y + q.w * ty + (q.z * tx - q.x * tz),
    v.z + q.w * tz + (q.x * ty - q.y * tx))
end

local cache = {}
local function load(name)
  if cache[name] == nil then
    cache[name] = models.load(name) or false
    if not cache[name] then print("props: no " .. name .. ", left out") end
  end
  return cache[name] or nil
end

local loose = {}  -- {body, inst, model, size, c (model centre), r, h, hp, brk}
local byBody = {} -- body -> its prop (for Contact)
local counts = { loose = 0, breaks = 0, static = 0, broken = 0 }

-- ------------------------------------------------------------------ shapes
local function cylinder(r, h, n)
  local pts = {}
  for k = 0, (n or 12) - 1 do
    local a = k / (n or 12) * math.pi * 2
    pts[#pts + 1] = Vec(math.cos(a) * r, -h / 2, math.sin(a) * r)
    pts[#pts + 1] = Vec(math.cos(a) * r, h / 2, math.sin(a) * r)
  end
  return pts
end
local function cone(r, h, foot)
  local pts = { Vec(-foot, -h / 2, -foot), Vec(foot, -h / 2, -foot), Vec(-foot, -h / 2, foot), Vec(foot, -h / 2, foot),
    Vec(-foot, -h / 2 + 0.05, -foot), Vec(foot, -h / 2 + 0.05, -foot), Vec(-foot, -h / 2 + 0.05, foot), Vec(foot, -h / 2 + 0.05, foot) }
  for k = 0, 5 do
    local a = k / 6 * math.pi * 2
    pts[#pts + 1] = Vec(math.cos(a) * r, h / 2, math.sin(a) * r)
  end
  return pts
end

-- ------------------------------------------------------------------ LOOSE
-- While the base scene is placed: everything made for it (models, bodies, loose props), so an edit of the scene in the
-- editor can take it all away and place it again (G552 EDITOR part)
local fromScene = nil
local function made(rec) if fromScene then fromScene[#fromScene + 1] = rec end end
-- A loose prop, its bottom at y (red's coordinates). shape: "box", "cyl" or "cone".
-- brk: {hp, strength, chunk} for the ones that break. Returns its height.
local function loosen(team, name, x, z, y, yaw, shape, density, sound, brk)
  local m = load(name:find("/") and name or C .. name)
  if not m then return 0 end
  local lo, hi = models.bounds(m)
  local s, c = hi - lo, (lo + hi) * 0.5
  local X, Z = at(team, x, z)
  local Y = turn(team, yaw)
  local pos = Vec(X, y + s.y / 2 + 0.01, Z)
  local o = { pos = pos, yaw = Y, density = density, material = sound, friction = 0.7, bounce = 0.1, visible = false }
  local body
  if shape == "box" then
    o.size = s
    body = physics.box(o)
  else
    o.points = shape == "cone" and cone(math.max(0.03, s.x * 0.08), s.y, s.x / 2) or cylinder(math.min(s.x, s.z) / 2, s.y)
    body = physics.hull(o)
  end
  local inst = models.spawn(m, { pos = pos - yawed(c, Y), yaw = Y, group = GROUP[team] .. "/Props" })
  local p = { body = body, inst = inst, model = m, size = s, c = c, r = math.max(s.x, s.z) / 2, h = s.y,
              brk = brk, hp = brk and brk.hp or nil }
  loose[#loose + 1] = p
  byBody[body] = p
  made({ loose = p })
  counts.loose = counts.loose + 1
  if brk then counts.breaks = counts.breaks + 1 end
  return s.y
end

local CARDBOARD = { hp = 1, strength = 120, chunk = 0.12 }
local PALLET = { hp = 3, chunk = 0.22 }

-- ------------------------------------------------------------------ breaking
-- The prop becomes a breakable copy of itself where it is (breakable boxes don't turn: it squares up
-- as it bursts) and is blown apart; the pieces lie about for a while.
local live = {} -- breakable ids, oldest first (a script may own 64)
local function breakIt(p, from, push)
  if p.broken or not p.brk then return end
  p.broken = true
  local pos = physics.position(p.body)
  local v = physics.velocity(p.body)
  byBody[p.body] = nil
  physics.remove(p.body)
  models.remove(p.inst)
  while #live >= 40 do pcall(breakable.remove, table.remove(live, 1)) end
  local id = breakable.box { pos = pos, size = p.size, model = p.model, material = "wood", strength = p.brk.strength,
    chunk = p.brk.chunk, arm = 0, velocity = v, seed = counts.broken + 7 }
  if not id then return end
  counts.broken = counts.broken + 1
  live[#live + 1] = id
  local dir = from and (pos - from) or nil
  timer.Simple(0.05, function()
    breakable.blast(pos, math.max(p.size.x, p.size.y, p.size.z) * 0.9, 5e4, push or 3, dir)
  end)
  shared.cb.sfx("wood_break", pos, 0.9, SND.wood)
  timer.Simple(30, function()
    for i, x in ipairs(live) do if x == id then table.remove(live, i); pcall(breakable.remove, id) break end end
  end)
end
local function damage(p, n, from, push)
  if not p.brk or p.broken then return end
  p.hp = p.hp - n
  if p.hp <= 0 then breakIt(p, from, push) end
end

-- ------------------------------------------------------------------ STATIC
local function staticBox(pos, size, yaw)
  made({ body = physics.box { pos = pos, size = size, yaw = yaw, static = true, visible = false } })
end

-- A shelf: four posts and the boards at the given heights (fractions of its height).
local function frame(X, y, Z, Y, s, c, boards)
  local post = 0.07
  for _, sx in ipairs({ -1, 1 }) do
    for _, sz in ipairs({ -1, 1 }) do
      local o = yawed(Vec(c.x + sx * (s.x / 2 - post / 2), 0, c.z + sz * (s.z / 2 - post / 2)), Y)
      staticBox(Vec(X + o.x, y + s.y / 2, Z + o.z), Vec(post, s.y, post), Y)
    end
  end
  local o = yawed(Vec(c.x, 0, c.z), Y)
  for _, f in ipairs(boards) do
    local by = math.max(0.03, math.min(s.y - 0.03, f * s.y))
    staticBox(Vec(X + o.x, y + by - 0.025, Z + o.z), Vec(s.x, 0.05, s.z), Y)
  end
end

-- A standing model with a shape that fits it: posts and boards for shelves (boards = {...}),
-- hulls from shapes.fit when that covers the mesh well, else its box.
local fitted = {}
local function solid(team, name, x, z, yaw, y, boards)
  local m = load(name)
  if not m then return end
  y = y or 0
  local lo, hi = models.bounds(m)
  local s, c = hi - lo, (lo + hi) * 0.5
  local X, Z = at(team, x, z)
  local Y = turn(team, yaw)
  made({ inst = models.spawn(m, { pos = Vec(X, y - lo.y, Z), yaw = Y, group = GROUP[team] .. "/Props" }) })
  counts.static = counts.static + 1
  if boards then return frame(X, y, Z, Y, s, c, boards) end
  if fitted[name] == nil then
    local ok, r = pcall(shapes.fit, m, { parts = 6 })
    fitted[name] = (ok and r and #r.parts > 0 and r.coverage >= 0.6) and r.parts or false
  end
  if fitted[name] then
    for _, part in ipairs(fitted[name]) do
      if part.points and #part.points >= 4 then
        made({ body = physics.hull { points = part.points, pos = Vec(X, y - lo.y, Z), yaw = Y, static = true, visible = false } })
      end
    end
  else
    local o = yawed(Vec(c.x, 0, c.z), Y)
    staticBox(Vec(X + o.x, y + s.y / 2, Z + o.z), s, Y)
  end
end

-- ------------------------------------------------------------------ the bases
-- What stands in a base comes from the base's own scene (G552, Kees 10 Dec 23:10: "one base scene ... its elements
-- movable freely in the editor, instead of ... defined in code"): every `prop` entity of levels/base.level.json (the
-- editor's Level panel: drag a model from Assets onto the base, move and turn it there). Its props say what it is:
--   kind   box (cardboard, breaks), pallet (breaks), barrel, loose (shape box / cyl / cone, density, sound),
--          solid (stands where it is with a fitted shape; boards "0.06 0.5 1.0" makes it a shelf), light (no collision)
--   stack  pallets under it (it starts that many pallet heights up)
-- The scene's middle is the base's middle; each base of the map is that scene moved and turned (shared.cb.baseAt).
local BASE_SCENE = "base"
-- the scene's prop entities, and a line that changes when any of them is moved, turned, added, removed or changed
local function sceneProps()
  local ok, scene = pcall(blockout.read, BASE_SCENE)
  local list, sig = {}, {}
  if ok and scene then
    for _, e in ipairs(scene.entities or {}) do
      if e.class == "prop" and e.props and e.props.model then
        list[#list + 1] = e
        local pr = {}
        for k, v in pairs(e.props) do pr[#pr + 1] = k .. "=" .. tostring(v) end
        table.sort(pr)
        sig[#sig + 1] = string.format("%.3f,%.3f,%.3f,%.2f,%s", e.pos.x, e.pos.y, e.pos.z, e.yaw or 0, table.concat(pr, ";"))
      end
    end
  end
  return list, table.concat(sig, "|")
end
local placed, placedSig = sceneProps()
if #placed == 0 then print("props: the base scene '" .. BASE_SCENE .. "' has no prop entities; the bases stand empty")
else print(string.format("props: %d from the base scene '%s', in each of %d bases", #placed, BASE_SCENE, #TEAMS)) end
local SOUND_OF = { metal = SND.metal, wood = SND.wood, plastic = SND.plastic }
local palletH
local function palletHeight()
  if palletH == nil then
    local m = load(C .. "SM_Prop_Pallet_01")
    local lo, hi
    if m then lo, hi = models.bounds(m) end
    palletH = (lo and hi) and (hi.y - lo.y) or 0.14
  end
  return palletH
end
local function place(team, e)
  local pr = e.props
  local x, z = e.pos.x + RED_MIDDLE_X, e.pos.z -- the scene's middle is the red base's middle (arena.lua RED_MIDDLE)
  local y = e.pos.y + (tonumber(pr.stack) or 0) * (palletHeight() + 0.01)
  local yaw = e.yaw or 0
  local kind, name = pr.kind or "solid", pr.model
  if kind == "box" then return loosen(team, name, x, z, y, yaw, "box", 60, SND.wood, CARDBOARD) end
  if kind == "pallet" then return loosen(team, name, x, z, y, yaw, "box", 300, SND.wood, PALLET) end
  if kind == "barrel" then return loosen(team, name, x, z, y, yaw, "cyl", 70, SND.metal) end
  if kind == "loose" then
    return loosen(team, name, x, z, y, yaw, pr.shape or "box", tonumber(pr.density) or 200, SOUND_OF[pr.sound or "wood"] or SND.wood)
  end
  if kind == "light" then
    local m = load(name)
    if not m then return end
    local lo = models.bounds(m)
    local X, Z = at(team, x, z)
    made({ inst = models.spawn(m, { pos = Vec(X, y - lo.y, Z), yaw = turn(team, yaw), group = GROUP[team] .. "/Props" }) })
    counts.static = counts.static + 1
    return
  end
  local boards
  if pr.boards then
    boards = {}
    for f in tostring(pr.boards):gmatch("[%d%.]+") do boards[#boards + 1] = tonumber(f) end
  end
  solid(team, name, x, z, yaw, y, boards)
end
-- the scene's standing props fitted side by side before they are placed (shapes.prefit keeps them for solid()'s shapes.fit):
-- a start with an empty cache folder fitted them one after another in ~1.8 s (G376)
local function prefitScene()
  if not shapes.prefit then return end
  local list, seen = {}, {}
  for _, e in ipairs(placed) do
    local pr = e.props
    if (pr.kind or "solid") == "solid" and not pr.boards and not seen[pr.model] then
      seen[pr.model] = true
      local m = load(pr.model)
      if m then list[#list + 1] = m end
    end
  end
  if #list > 0 then pcall(shapes.prefit, list, { parts = 6 }) end
end
local sceneMade = {}
local function placeScene()
  prefitScene()
  fromScene = sceneMade
  for _, team in ipairs(TEAMS) do
    for _, e in ipairs(placed) do place(team, e) end
  end
  fromScene = nil
end
placeScene()
-- the base scene edited in the editor's Level panel and saved (G552 EDITOR part: "its elements movable freely in the
-- editor"): while the editor is open, the file is read again every K.SCENE_CHECK_S and, when a prop changed, the bases'
-- props are taken away and placed again from it, in every base
local function unplaceScene()
  for _, r in ipairs(sceneMade) do
    local p = r.loose
    if p then
      byBody[p.body] = nil
      if not p.broken then pcall(physics.remove, p.body); pcall(models.remove, p.inst) end
      for i, q in ipairs(loose) do if q == p then table.remove(loose, i) break end end
    end
    if r.body then pcall(physics.remove, r.body) end
    if r.inst then pcall(models.remove, r.inst) end
  end
  sceneMade = {}
end
local sceneClock = 0
hook.Add("Think", "cb.props.scene", function()
  if not (editor and editor.open and editor.open()) then return end
  local now = khy.time()
  if now < sceneClock then return end
  sceneClock = now + K.SCENE_CHECK_S
  local list, sig = sceneProps()
  if sig == placedSig then return end
  unplaceScene()
  placed, placedSig = list, sig
  placeScene()
  print(string.format("props: the base scene '%s' changed: %d props placed again in each of %d bases", BASE_SCENE, #placed, #TEAMS))
end)

-- ------------------------------------------------------------------ things on the walls
-- Textured Synty pieces on the outside of the team-coloured warehouse and the outer wall: air
-- conditioners, caution signs. Each is put where a ray from outside meets the wall, facing out; when
-- the wall behind it is blown away it comes off and falls (a loose body, as above).
local atan2 = math.atan
local onWalls = {} -- {inst, m, scale, pos (origin), n (out of the wall), yaw, probe}
-- on the Walls layer, so they fade with the wall behind them (the camera fades only that layer: G117)
local okWalls, WALLS = pcall(physics.layer, "Walls")
if not okWalls or WALLS == 0 then WALLS = nil end
local function onWall(team, name, x, y, z, dx, dz, opts)
  opts = opts or {}
  local m = load(name)
  if not m then return end
  local X, Z = at(team, x, z)
  local X1, Z1 = at(team, x + dx, z + dz) -- the direction turns with the base
  local DX, DZ = X1 - X, Z1 - Z
  local hit = physics.raycast(Vec(X, y, Z), Vec(DX, 0, DZ), 6)
  if not hit or math.abs(hit.normal.y) > 0.3 then return end -- a window or a gap: nothing to hang it on
  local n = Vec(hit.normal.x, 0, hit.normal.z):normalized()
  local scale = opts.scale or 1
  local lo, hi = models.bounds(m)
  local yaw = math.deg(atan2(n.x, n.z)) -- the model's +z out of the wall
  local depth = (opts.centred and (hi.z - lo.z) / 2 or 0) * scale + 0.015
  local origin = Vec(hit.pos.x, opts.ground and -lo.y * scale or hit.pos.y, hit.pos.z) + n * depth
  local inst = models.spawn(m, { pos = origin, yaw = yaw, scale = scale, group = GROUP[team] .. "/Wall things",
                                layers = WALLS })
  onWalls[#onWalls + 1] = { inst = inst, m = m, scale = scale, pos = origin, n = n, yaw = yaw,
                            probe = Vec(hit.pos.x, hit.pos.y, hit.pos.z) }
  counts.static = counts.static + 1
end
-- It comes off the wall: a loose body in its own box, the model following.
local function comeOff(w)
  w.off = true
  local lo, hi = models.bounds(w.m)
  local s, c = (hi - lo) * w.scale, (lo + hi) * (0.5 * w.scale)
  local centre = w.pos + yawed(c, w.yaw)
  local body = physics.box { pos = centre + w.n * 0.03, size = Vec(math.max(s.x, 0.04), math.max(s.y, 0.04), math.max(s.z, 0.04)),
    yaw = w.yaw, density = 200, material = SND.metal, visible = false, velocity = w.n * 1.5 }
  local p = { body = body, inst = w.inst, model = w.m, size = s, c = c, r = math.max(s.x, s.z) / 2, h = s.y, scale = w.scale }
  loose[#loose + 1] = p
  byBody[body] = p
end

-- The air conditioner: POLYGON_Shops' FBX (2026-11-30: the SciFi City one is an OBJ with no material, so it was
-- plain white; the Shops FBX finds its atlas in Shops/Textures). Scaled to AC_WIDTH m wide from its own bounds.
local AC, SIGN = "POLYGON_Shops/SM_Prop_Airconditioner_01", "POLYGON_Construction/SM_Prop_Sign_"
local AC_WIDTH = 1.0
local acScale = 1
do
  local m = load(AC)
  if m then
    local lo, hi = models.bounds(m)
    local wide = math.max(hi.x - lo.x, hi.z - lo.z)
    if wide > 0.001 then acScale = AC_WIDTH / wide end
  end
end
for _, team in ipairs(TEAMS) do
  -- the warehouse's yard side (x -29.85; the door is at z -6)
  onWall(team, AC, -27, 0.4, -3.2, -1, 0, { scale = acScale, ground = true })
  onWall(team, SIGN .. "01", -27, 1.3, -8.4, -1, 0, { centred = true })
  onWall(team, SIGN .. "04", -27, 2.4, -4.3, -1, 0, { centred = true })
  -- the gate side (z -1.85): an air conditioner up on the wall, a sign
  onWall(team, AC, -33.2, 2.5, 1, 0, -1, { scale = acScale })
  onWall(team, SIGN .. "02", -36.4, 1.1, 1, 0, -1, { centred = true })
  -- the back (z -10.15): one standing on the ground
  onWall(team, AC, -36.5, 0.4, -12.5, 0, 1, { scale = acScale, ground = true })
  -- the outer wall's face to the field, either side of the gate
  onWall(team, SIGN .. "02", -14, 1.2, -3.0, -1, 0, { centred = true })
  onWall(team, SIGN .. "01", -14, 1.3, 11.5, -1, 0, { centred = true })
end
-- twice a second: the wall behind each thing still there? If not, it falls
timer.Create("cb.props.walls", 0.5, 0, function()
  for _, w in ipairs(onWalls) do
    if not w.off and not physics.raycast(w.probe + w.n * 0.25, w.n * -1, 0.5) then comeOff(w) end
  end
end)

-- ------------------------------------------------------------------ loose props follow their bodies
local function each(fn)
  for _, p in ipairs(loose) do
    if not p.broken and physics.valid(p.body) then fn(p, physics.position(p.body)) end
  end
end
local followFrame = 0
hook.Add("Think", "cb.props.follow", function()
  followFrame = followFrame + 1
  local every = math.max(1, math.floor(K.REST_EVERY))
  for i, p in ipairs(loose) do
    -- a resting prop: every `every`-th frame, each on its own frame (i), so the work is spread
    if not p.broken and ((p.still or 0) < K.REST_FRAMES or (i + followFrame) % every == 0) and physics.valid(p.body) then
      local pos = physics.position(p.body)
      local _, q = physics.rotation(p.body)
      local l = p.last
      if not l or (pos - l.pos):length() > 0.002 or math.abs(q.w - l.w) + math.abs(q.x - l.x) + math.abs(q.y - l.y) + math.abs(q.z - l.z) > 0.001 then
        p.last = { pos = pos, w = q.w, x = q.x, y = q.y, z = q.z }
        p.still = 0
        models.aim(p.inst, pos - qrot(q, p.c), qrot(q, Vec(0, 0, 1)), qrot(q, Vec(0, 1, 0)), p.scale or 1)
      else
        p.still = (p.still or 0) + 1
      end
    end
  end
end)

-- ------------------------------------------------------------------ hits push and break them
local function shove(p, v)
  p.still = 0 -- (followed every frame again: cb.props.follow)
  pcall(physics.setVelocity, p.body, physics.velocity(p.body) + v)
end

-- explosions: away from the blast, harder near it; the breakable ones inside it break
hook.Add("CbBlast", "cb.props.blast", function(pos, radius, push)
  radius, push = radius or 3, push or 6
  each(function(p, at)
    local d = at - pos
    local dist = d:length()
    if dist < radius + p.r then
      local k = 1 - math.min(1, dist / (radius + p.r))
      local dir = dist > 0.01 and d * (1 / dist) or Vec(0, 1, 0)
      if p.brk and k > 0.25 then return breakIt(p, pos, push) end
      shove(p, (dir + Vec(0, 0.5, 0)) * (push * (0.4 + k)))
    end
  end)
end)
-- slaps and swings: what is in front of you within reach flies along the swing (and takes hits)
local function swing(from, dir, reach, push, hits)
  local flat = Vec(dir.x, 0, dir.z)
  if flat:length() < 0.01 then return end
  flat = flat:normalized()
  each(function(p, at)
    local d = at - from
    local along = d:dot(flat)
    local side = d - flat * along
    if along > -0.2 and along < (reach or 1.5) + p.r and Vec(side.x, 0, side.z):length() < 0.6 + p.r and math.abs(d.y) < 1.6 then
      shove(p, flat * (push or 5) + Vec(0, 1.5, 0))
      if hits > 0 then damage(p, hits, from, push) end
    end
  end)
end
hook.Add("CbSlap", "cb.props.slap", function(from, dir, push, dmg, reach)
  swing(from, dir, reach, (push or 5) * 0.8, (dmg or 0) >= 8 and 1 or 0) -- a charged slap breaks cardboard
end)
hook.Add("CbMelee", "cb.props.melee", function(from, dir, reach, _, push) swing(from, dir, reach, push or 6, 2) end)
-- shots: what the shot hit is knocked along it and takes a hit
hook.Add("CbShot", "cb.props.shot", function(pos, dir, _, _, _, knock)
  if not (pos and dir) then return end
  each(function(p, at)
    if (at - pos):length() < p.r + 0.35 then
      shove(p, dir:normalized() * (knock or 3) + Vec(0, 0.8, 0))
      damage(p, 1, pos - dir, 2)
    end
  end)
end)
-- a hard crash (thrown by a blast, hit by flying rubble, a fall from upstairs) cracks it
hook.Add("Contact", "cb.props.crash", function(c)
  if (c.speed or 0) < 7 then return end
  local p = byBody[c.a] or byBody[c.b]
  if p then damage(p, c.speed > 12 and 3 or 1, nil, 2) end
end)

-- walking into a loose prop nudges it out of the way (people are not physics bodies)
-- Only a person who moves bumps (BUILD, PC 2026-12-01: someone standing still beside a slept rubble heap
-- shoved it 0.6 m/s every tick and it never slept; skipping under 5 mm a tick it sleeps ~1 s after he stops)
local was = {}
hook.Add("Tick", "cb.props.bump", function()
  if not (shared.cb and shared.cb.each) then return end
  shared.cb.each(function(person)
    local me = person.pos()
    local before = was[person.id]
    was[person.id] = me
    if before and Vec(me.x - before.x, 0, me.z - before.z):length() < 0.005 then return end
    each(function(p, at)
      local d = Vec(at.x - me.x, 0, at.z - me.z)
      local dist = d:length()
      if dist < p.r + 0.35 and at.y - me.y < 1.6 and at.y - me.y > -0.6 and dist > 0.01 then
        local out = d * (1 / dist)
        if physics.velocity(p.body):dot(out) < 1.5 then shove(p, out * 0.6) end
      end
    end)
  end)
end)

shared.cb = shared.cb or {}
shared.cb.looseProps = loose -- (for checks from the editor)
shared.cb.breakProp = breakIt
print(string.format("props: %d loose props (%d of them break), %d standing props with fitted shapes",
  counts.loose, counts.breaks, counts.static))
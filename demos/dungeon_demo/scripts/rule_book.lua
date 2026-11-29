-- rule_book.lua: plays the rule book's dungeon (task 210, docs/DUNGEON_RULES.md), with LAYOUT=gen.
--
-- dungeon.lua builds the rock, the floor and the torches of `gen.run("dungeon", ...)`; this script
-- builds and plays what the rule book put on top, on the same cells:
--   doors you hold and push or pull (khy/Door.h): hold interact near one, the hand goes to the
--     handle, the move stick pushes it away (forward) or pulls it (back). A locked door (a digit)
--     only budges and the bubble says "Locked. We need a key."; a rusty one says it could be forced:
--     run into it and it bursts open, loudly. A window door (w) is barred from the inside.
--   keys (K), the seal's halves (h) and the seal (&), bombs (b, and the bomb flower f by the
--     entrance) for cracked walls (=) and hidden walls ($): interact by a wall with a bomb places it;
--   bars (!) that open when their room is done: every foe down (slay), every puzzle torch lit
--     (torches), the crate on the plate (button), the guard lured out (lure);
--   noise through the sound engine's paths (khy/Hearing.h): footsteps, knocks, creaks, a bash, a
--     bomb; foes and the guard hear only what comes round through open ways, closed doors damp it.
--     Knock on the guard's window door (interact) and he comes to look; slip past while he does.
--   chests (coins), the boss (a stand-in: strike it with fire) or the treasure: the end.
-- Foes, the guard and the boss are stand-ins (models/stand_in.obj) until real enemies come (185).
--
-- Options (developer builds, KHY_OPTION_<NAME>), on top of dungeon.lua's LAYOUT=gen, TIER, SEED, PLAYERS:
--   RULES_SHOW=doors    plays by itself: a plain door pushed open, a locked one tried (the bubble),
--                       then opened with its key, a rusty one tried and bashed in (the foes hear it)
--   RULES_SHOW=stealth  plays by itself: a knock on the guard's window door, he comes and opens it,
--                       steps out, gives up and goes back; the log says each level heard
--   RUSTY=<0..1>        the share of side doors that are rusty (the generator's `rusty`, default 0.3)

local rawOpt = khy.option or function() return nil end
local function opt(k)
  if online and (k == "layout" or k == "seed" or k == "tier" or k == "players" or k == "rusty") then
    local has, v = online.option(k)
    if has then return v end
  end
  return rawOpt(k)
end
if opt("layout") ~= "gen" then return end

local function say(s) khy.log("rule book: " .. s) end
local SHOW = opt("rules_show")

-- The same dungeon as dungeon.lua's (the same parameters).
local r = gen.run("dungeon", { seed = tonumber(opt("seed") or "") or 42, tier = opt("tier") or "easy",
  players = tonumber(opt("players") or "") or 1, style = "cave", theme = "none", rusty = tonumber(opt("rusty") or "") })
if not r.ok then say("no dungeon: " .. tostring(r.error)) return end
local W, Hc = r.width, r.height

-- The cell size dungeon.lua uses (its floor tile's, 2..6 m).
local C = 4.0
do
  local tile = models.load("POLYGON_Dungeon/SM_Env_Tiles_01")
  if tile then
    local lo, hi = models.bounds(tile)
    local s = hi - lo
    C = math.max(2.0, math.min(6.0, math.max(s.x, s.z)))
  end
end
local K = C / r.cell -- the layout's metres to the demo's

-- Cells are 0-based (x, y), as the layout's.
local function glyph(x, y)
  local row = r.map[y + 1]
  if not row or x < 0 or x >= W then return "#" end
  return row:sub(x + 1, x + 1)
end
local function cellPos(x, y) return Vec((x - (W - 1) / 2) * C, 0, (y - (Hc - 1) / 2) * C) end
local function cellOf(p)
  return math.floor(p.x / C + W / 2), math.floor(p.z / C + Hc / 2)
end
local function key(x, y) return y * W + x end
local function flat(v) return Vec(v.x, 0, v.z) end
local function dist(a, b) return (flat(a) - flat(b)):length() end
local function dot(a, b) return a.x * b.x + a.z * b.z end
local function markerCell(m) return cellOf(m.pos * K) end

local STONE, IRON, WOOD, RUST, BRONZE = Vec(0.33, 0.31, 0.29), Vec(0.12, 0.12, 0.13), Vec(0.42, 0.27, 0.15), Vec(0.45, 0.22, 0.1), Vec(0.55, 0.42, 0.18)
local leafModel = models.load("door_leaf")
local standIn = models.load("stand_in")

-- What stands in the way (for the foes' and the guard's walking): closed doors, bars, walls.
local blocked = {}
local function passable(x, y) return glyph(x, y) ~= "#" and not blocked[key(x, y)] end

-- A thin box across a cell: `along` the axis it spans (unit x or z), `len` long, `t` thick.
local function across(pos, along, len, t, h, color, show)
  local sz = Vec(math.abs(along.x) * len + math.abs(along.z) * t, h, math.abs(along.z) * len + math.abs(along.x) * t)
  return physics.box { pos = pos + Vec(0, h / 2, 0), size = sz, static = true, color = color, visible = show ~= false }
end

-- ------------------------------------------------------------------ bubbles and the HUD
local hud = ui and ui.open([[
<rml>
<head>
  <style>
    body { font-family: Noto Sans; color: #f2efe6; pointer-events: none; width: 100%; height: 100%; }
    div { display: block; }
    #bubble { position: absolute; display: none; width: 260dp; margin-left: -130dp; margin-top: -60dp; padding: 8dp 12dp;
              background-color: #f4efe2f0; color: #22201c; border-radius: 10dp; font-size: 15dp; text-align: center; }
    #bag { position: absolute; right: 20dp; top: 18dp; font-size: 14dp; color: #e6dcc4; text-align: right; }
    #hint { position: absolute; left: 50%; margin-left: -220dp; width: 440dp; bottom: 92dp; font-size: 14dp; text-align: center; color: #e9e2cf; }
  </style>
</head>
<body><div id="bubble"></div><div id="bag"></div><div id="hint"></div></body>
</rml>]]) or nil
local bubble = { text = nil, at = nil, untilT = 0 }
local function speak(text, who)
  bubble.text, bubble.who, bubble.untilT = text, who, khy.time() + 2.8
  if hud then ui.text(hud, "bubble", text) end
  say("bubble \"" .. text .. "\"")
end

-- ------------------------------------------------------------------ hearing (khy/Hearing.h)
local zones, portals = hearing.grid(r.map, C, { open = "!", closed = "+123456789&", window = "w", sealed = "$=" })
say(string.format("hearing: %d zones, %d portals (doors damp a sound, windows let it through, walls stop it)", zones, portals))
local noises = {}
local function noise(pos, db, what) noises[#noises + 1] = { pos = pos, db = db, what = what } end

-- ------------------------------------------------------------------ doors (khy/Door.h)
local doors = {}
local rustyAt = {}
for _, m in ipairs(r.markers) do
  if m.kind == "door-rusty" or m.kind == "door-swing" or m.kind == "window-door" then
    local x, y = markerCell(m)
    rustyAt[key(x, y)] = { rusty = m.kind == "door-rusty", yaw = m.yaw }
  end
end
local startX, startY = 0, 0
for y = 0, Hc - 1 do for x = 0, W - 1 do if glyph(x, y) == "S" then startX, startY = x, y end end end

local DOOR_W, DOOR_H = 1.4, 2.6
local function addDoor(x, y, lock, level)
  local c = cellPos(x, y)
  local alongX = glyph(x - 1, y) ~= "#" and glyph(x + 1, y) ~= "#" -- the way through runs along x
  local m = rustyAt[key(x, y)]
  local yaw
  if m then yaw = m.yaw
  elseif alongX then yaw = (x >= startX) and 90 or 270
  else yaw = (y >= startY) and 0 or 180 end
  if m and m.rusty and lock == "none" then lock = "rusty" end
  local rad = math.rad(yaw)
  local push = Vec(math.sin(rad), 0, math.cos(rad))
  local along = Vec(math.cos(rad), 0, -math.sin(rad))
  local hinge = c - along * (DOOR_W / 2)
  local d = { x = x, y = y, centre = c, push = push, along = along, lock = lock, level = level, yaw = yaw }
  d.id = door.add { hinge = hinge, yaw = yaw, width = DOOR_W, handle = 1.0, lock = lock, level = level or 0 }
  d.hinge = hinge
  d.scale = Vec(DOOR_W, DOOR_H, 0.1)
  local tint = lock == "rusty" and RUST or (lock == "key" and IRON or WOOD)
  if leafModel then d.inst = models.spawn(leafModel, { pos = hinge, yaw = yaw, scale = d.scale, tint = tint }) end
  d.body = across(c, along, DOOR_W, 0.12, DOOR_H, tint, leafModel == nil)
  -- The wall round the doorway: the rest of the cell's width and the lintel.
  local side = (C - DOOR_W) / 2
  d.walls = {
    across(c + along * (DOOR_W / 2 + side / 2), along, side, 0.5, 4.0, STONE),
    across(c - along * (DOOR_W / 2 + side / 2), along, side, 0.5, 4.0, STONE),
    physics.box { pos = c + Vec(0, DOOR_H + (4.0 - DOOR_H) / 2, 0), size = Vec(math.abs(along.x) * DOOR_W + math.abs(along.z) * 0.5, 4.0 - DOOR_H, math.abs(along.z) * DOOR_W + math.abs(along.x) * 0.5), static = true, color = STONE },
  }
  blocked[key(x, y)] = true
  doors[#doors + 1] = d
  return d
end
local windowDoor
for y = 0, Hc - 1 do
  for x = 0, W - 1 do
    local g = glyph(x, y)
    if g == "+" then addDoor(x, y, "none")
    elseif g:match("%d") then addDoor(x, y, "key", tonumber(g))
    elseif g == "w" then windowDoor = addDoor(x, y, "barred") windowDoor.window = true end
  end
end
local nRusty, nKey = 0, 0
for _, d in ipairs(doors) do
  if d.lock == "rusty" then nRusty = nRusty + 1 elseif d.lock == "key" then nKey = nKey + 1 end
end
say(string.format("%d doors (%d locked, %d rusty%s)", #doors, nKey, nRusty, windowDoor and ", 1 window door" or ""))

local function openFully(d, why)
  if d.open then return end
  d.open = true
  door.open(d.id)
  if d.body then physics.remove(d.body) d.body = nil end
  blocked[key(d.x, d.y)] = nil
  hearing.set(d.centre, "open")
  say(string.format("door at %d,%d open (%s)", d.x, d.y, why))
end

-- ------------------------------------------------------------------ gates: bars, the seal, walls
local gates = {} -- {cells, bodies, kind, node}
local function gateAt(x, y, kind, node, color, full)
  local c = cellPos(x, y)
  local alongX = glyph(x, y - 1) ~= "#" or glyph(x, y + 1) ~= "#"
  local along = alongX and Vec(1, 0, 0) or Vec(0, 0, 1)
  if glyph(x - 1, y) ~= "#" and glyph(x + 1, y) ~= "#" then along = Vec(0, 0, 1) end
  local body = full and physics.box { pos = c + Vec(0, 2, 0), size = Vec(C, 4, C), static = true, color = color }
    or across(c, along, C, kind == "bars" and 0.08 or 0.4, 4.0, color)
  blocked[key(x, y)] = true
  gates[#gates + 1] = { x = x, y = y, pos = c, body = body, kind = kind, node = node }
end
local barsNode = {}
for _, m in ipairs(r.markers) do
  if m.kind == "bars" then local x, y = markerCell(m) barsNode[key(x, y)] = m.node end
end
local function nearestBars(x, y)
  local best, bn = 1e9, 0
  for k, n in pairs(barsNode) do
    local bx, by = k % W, k // W
    local d = math.abs(bx - x) + math.abs(by - y)
    if d < best then best, bn = d, n end
  end
  return bn
end
for y = 0, Hc - 1 do
  for x = 0, W - 1 do
    local g = glyph(x, y)
    if g == "!" then gateAt(x, y, "bars", barsNode[key(x, y)] or nearestBars(x, y), IRON)
    elseif g == "&" then gateAt(x, y, "seal", 0, BRONZE)
    elseif g == "=" then gateAt(x, y, "cracked", 0, Vec(0.45, 0.42, 0.38), true)
    elseif g == "$" then gateAt(x, y, "hidden", 0, STONE, true) end
  end
end
local function openGate(g, why)
  if g.gone then return end
  g.gone = true
  physics.remove(g.body)
  blocked[key(g.x, g.y)] = nil
  hearing.set(g.pos, "open")
  say(string.format("%s at %d,%d open (%s)", g.kind, g.x, g.y, why))
end

-- ------------------------------------------------------------------ things to take
local bag = { keys = {}, halves = 0, bombs = 0, coins = 0 }
local halvesNeeded = 0
local items = {}
local function item(m, kind, color, size, y)
  local pos = m.pos * K + Vec(0, y or 0.7, 0)
  local it = { kind = kind, pos = pos, level = m.level, node = m.node }
  if standIn then it.inst = models.spawn(standIn, { pos = pos, scale = size, tint = color }) end
  items[#items + 1] = it
  return it
end
for _, m in ipairs(r.markers) do
  if m.kind == "key" then item(m, "key", Vec(1.0, 0.8, 0.25), Vec(0.18, 0.3, 0.06))
  elseif m.kind == "seal-half" then item(m, "half", BRONZE, Vec(0.35, 0.35, 0.08)) halvesNeeded = halvesNeeded + 1
  elseif m.kind == "bombs" then item(m, "bombs", Vec(0.15, 0.15, 0.18), Vec(0.35, 0.35, 0.35), 0)
  elseif m.kind == "bomb-flower" then item(m, "flower", Vec(0.8, 0.25, 0.2), Vec(0.4, 0.5, 0.4), 0)
  elseif m.kind == "chest" or m.kind == "reward" or m.kind == "prize" or m.kind == "coop-chest" then
    item(m, m.kind, Vec(0.5, 0.33, 0.16), Vec(0.9, 0.6, 0.6), 0)
  elseif m.kind == "treasure" then item(m, "treasure", Vec(1.0, 0.82, 0.3), Vec(1.1, 0.8, 0.8), 0) end
end

-- ------------------------------------------------------------------ rooms: what clears each
local rooms = {} -- node -> {kind, done, foes, torches, plate, crate}
local function room(n) rooms[n] = rooms[n] or { node = n, foes = {}, torches = {} } return rooms[n] end
local foes, nextListener = {}, 100
local function addFoe(m, kind)
  local pos = m.pos * K
  local f = { pos = pos, home = pos, kind = kind, node = m.node, hp = kind == "boss" and 6 or 2, id = nextListener, state = "calm" }
  nextListener = nextListener + 1
  local size = kind == "boss" and Vec(1.1, 2.6, 0.8) or (kind == "guard" and Vec(0.55, 1.85, 0.4) or Vec(0.5, 1.75, 0.38))
  local tint = kind == "boss" and Vec(0.45, 0.1, 0.1) or (kind == "guard" and Vec(0.25, 0.3, 0.45) or Vec(0.5, 0.15, 0.12))
  f.size = size
  if standIn then f.inst = models.spawn(standIn, { pos = pos, yaw = m.yaw, scale = size, tint = tint }) end
  hearing.listen(f.id, pos + Vec(0, 1.6, 0), { radius = kind == "guard" and 14 or 12 })
  foes[#foes + 1] = f
  return f
end
local guard
for _, m in ipairs(r.markers) do
  if m.kind == "slay-room" then room(m.node).kind = "slay" room(m.node).count = m.level
  elseif m.kind == "enemy" then table.insert(room(m.node).foes, addFoe(m, "foe"))
  elseif m.kind == "boss-spawn" then addFoe(m, "boss")
  elseif m.kind == "guard" then guard = addFoe(m, "guard") room(m.node).kind = "lure" room(m.node).guard = guard
  elseif m.kind == "puzzle-torch" then
    local rm = room(m.node)
    rm.kind = "torches"
    local pos = m.pos * K
    local t = { pos = pos, lit = false }
    if standIn then t.inst = models.spawn(standIn, { pos = pos, scale = Vec(0.18, 1.3, 0.18), tint = Vec(0.25, 0.2, 0.15) }) end
    table.insert(rm.torches, t)
  elseif m.kind == "plate" then room(m.node).kind = "button" room(m.node).plate = m.pos * K
    if standIn then models.spawn(standIn, { pos = m.pos * K, scale = Vec(1.2, 0.06, 1.2), tint = Vec(0.4, 0.38, 0.32) }) end
  elseif m.kind == "crate" then room(m.node).crate = physics.box { pos = m.pos * K + Vec(0, 0.45, 0), size = Vec(0.9, 0.9, 0.9), density = 250, color = WOOD }
  elseif m.kind == "coop-plate" then room(m.node).coopPlates = room(m.node).coopPlates or {} table.insert(room(m.node).coopPlates, m.pos * K) end
end
-- The guard carries a lantern: you see him coming (and he is what lights his room).
if guard then
  guard.lantern = light.point { pos = guard.pos + Vec(0, 1.3, 0), color = Vec(1.0, 0.75, 0.45), intensity = 2.5, range = 8, inverseSquare = true }
end
if guard and windowDoor then
  -- His room's side of the window door: the neighbour cell nearer him.
  local best = 1e9
  for _, d in ipairs({ { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } }) do
    local nx, ny = windowDoor.x + d[1], windowDoor.y + d[2]
    if glyph(nx, ny) ~= "#" then
      local p = cellPos(nx, ny)
      if dist(p, guard.home) < best then best, guard.inside = dist(p, guard.home), p end
    end
  end
  guard.outside = windowDoor.centre + (windowDoor.centre - guard.inside)
end
local function roomDone(rm, why)
  if rm.done then return end
  rm.done = true
  say(string.format("room %d done (%s)", rm.node, why))
  for _, g in ipairs(gates) do if g.kind == "bars" and g.node == rm.node then openGate(g, "its room is done") end end
  if not audio.event("door.open", { pos = player.position(), volume = 0.8 }) then audio.event("impact.metal", { pos = player.position(), volume = 0.6 }) end
end

-- ------------------------------------------------------------------ walking (foes, the guard)
-- A breadth-first way over the cells (open doors only): foes don't walk through walls or doors.
local function nextCell(from, to)
  local fx, fy = cellOf(from)
  local tx, ty = cellOf(to)
  if fx == tx and fy == ty then return to end
  local prev, q, head = { [key(fx, fy)] = -1 }, { { fx, fy } }, 1
  while head <= #q do
    local cx, cy = q[head][1], q[head][2]
    head = head + 1
    if cx == tx and cy == ty then break end
    for _, d in ipairs({ { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } }) do
      local nx, ny = cx + d[1], cy + d[2]
      local k = key(nx, ny)
      if not prev[k] and (passable(nx, ny) or (nx == tx and ny == ty)) then prev[k] = key(cx, cy) q[#q + 1] = { nx, ny } end
    end
  end
  local k = key(tx, ty)
  if not prev[k] then return nil end
  while prev[k] ~= key(fx, fy) and prev[k] ~= -1 do k = prev[k] end
  if k == key(tx, ty) then return to end
  return cellPos(k % W, k // W)
end
local function walk(f, to, speed, dt)
  local step = nextCell(f.pos, to)
  if not step then return true end
  local d = flat(step) - flat(f.pos)
  local len = d:length()
  if len < 0.05 then return dist(f.pos, to) < 0.3 end
  f.pos = f.pos + d * (math.min(len, speed * dt) / len)
  f.yaw = math.deg(math.atan(d.x, d.z))
  if f.inst then models.move(f.inst, f.pos, f.yaw, f.size) end
  if f.lantern then light.move(f.lantern, f.pos + Vec(0, 1.3, 0) + Vec(math.sin(math.rad(f.yaw)), 0, math.cos(math.rad(f.yaw))) * 0.4) end
  hearing.listen(f.id, f.pos + Vec(0, 1.6, 0))
  return dist(f.pos, to) < 0.3
end

-- ------------------------------------------------------------------ the show (videos)
local show = nil
local function plainDoorNear(px, py, lock, skip)
  local best, bd = nil, 1e9
  for _, d in ipairs(doors) do
    if d.lock == lock and d ~= skip and not d.window then
      local dd = math.abs(d.x - px) + math.abs(d.y - py)
      if dd < bd then best, bd = d, dd end
    end
  end
  return best
end
local function standBefore(d, back)
  local at = d.centre - d.push * back + Vec(0, 0.1, 0)
  player.teleport(at)
  return at
end
if SHOW == "doors" then
  local plain = plainDoorNear(startX, startY, "none")
  local locked = plainDoorNear(startX, startY, "key")
  -- The rusty door to bash wants a straight run-up on its push side.
  local function runUp(d)
    local n = 0
    local dx, dy = -math.floor(d.push.x + 0.5), -math.floor(d.push.z + 0.5)
    for i = 1, 3 do
      if not passable(d.x + dx * i, d.y + dy * i) then break end
      n = i
    end
    return n
  end
  local rusty, best = nil, 1
  for _, d in ipairs(doors) do
    if d.lock == "rusty" and runUp(d) > best then rusty, best = d, runUp(d) end
  end
  if not rusty then
    -- None this seed with room to run: the show makes the side door with the longest run-up rusty.
    for _, d in ipairs(doors) do
      if d.lock == "none" and d ~= plain and runUp(d) > best then rusty, best = d, runUp(d) end
    end
    if rusty then
      door.remove(rusty.id)
      rusty.lock = "rusty"
      rusty.id = door.add { hinge = rusty.hinge, yaw = rusty.yaw, width = DOOR_W, handle = 1.0, lock = "rusty" }
      if rusty.inst then models.tint(rusty.inst, RUST) end
      say(string.format("the show makes the door at %d,%d rusty (none on this seed)", rusty.x, rusty.y))
    end
  end
  show = { t = 0, i = 1, steps = {} }
  local function add(s) show.steps[#show.steps + 1] = s end
  if plain then
    add({ say = "a plain door: hold interact, push the stick", door = plain, at = 1.6, hold = 2.6, stick = 1.0, walk = 0.35 })
  end
  if locked then
    add({ say = "a locked door: it only budges", door = locked, at = 1.4, hold = 2.0, stick = 1.0 })
    add({ say = "the key from its room", give = locked.level, dur = 0.8 })
    add({ say = "the key fits", door = locked, at = 1.4, hold = 2.4, stick = 1.0, walk = 0.35 })
  end
  if rusty then
    add({ say = "a rusty door: stuck", door = rusty, at = 1.4, hold = 1.8, stick = 1.0 })
    local back = runUp(rusty) * C - 0.6
    add({ say = "a run at it", door = rusty, at = back, run = back / 3.2 + 1.5 }) -- long enough to get there at a run
  end
  add({ say = "end", dur = 3.0 })
elseif SHOW == "stealth" and windowDoor and guard then
  show = { t = 0, i = 1, steps = {
    { say = "outside the guard's window door", door = windowDoor, at = 1.4, dur = 1.5 },
    { say = "the door is barred from inside", door = windowDoor, at = 1.4, hold = 1.4, stick = 1.0 },
    { say = "a knock", knock = windowDoor, dur = 0.6 },
    { say = "back into the shadow", back = windowDoor, dur = 1.6, cam = windowDoor },
    { say = "wait", dur = 11.0 },
    { say = "end", dur = 2.0 },
  } }
elseif SHOW then
  say("RULES_SHOW=" .. SHOW .. ": nothing to show on this dungeon (doors | stealth)")
end

-- The shows carry a lantern's light (the torch on the wall stays there): something to see by.
local showLight = show and light.point { pos = Vec(0, 2, 0), color = Vec(1.0, 0.7, 0.42), intensity = 3.5, range = 12, inverseSquare = true }
local fastest = 0

-- ------------------------------------------------------------------ every frame
local lastPos, stepT, flowerAt = nil, 0, -1e9
local done = false
local bombs = {}

local function knock(d)
  noise(d.centre - d.push * 0.3 + Vec(0, 1.2, 0), 80, "a knock")
  if not audio.event("impact.wood", { pos = d.centre + Vec(0, 1.2, 0), volume = 1.0, intensity = 1 }) then audio.event("impact", { pos = d.centre, volume = 1.0 }) end
end

hook.Add("Think", "rulebook.frame", function(dt)
  if done and not show then return end
  local now = khy.time()
  local pos = player.position()
  local vel = lastPos and (flat(pos) - flat(lastPos)) * (1 / math.max(dt, 1e-3)) or Vec(0, 0, 0)
  lastPos = pos
  local speed = vel:length()
  if speed > 12 then vel, speed = Vec(0, 0, 0), 0 end -- a teleport, not a run
  if showLight then light.move(showLight, pos + Vec(0, 2.3, 0)) end
  fastest = math.max(fastest, speed)

  -- What the player does this frame: the hands or the show's.
  local hold = input.held("interact")
  local mx, my = input.axis("move")
  local pressedInteract = controls.pressed("interact")
  local pressedFire = controls.pressed("fire")
  local fwd = camera.forward()
  fwd = flat(fwd):length() > 1e-3 and flat(fwd):normalized() or Vec(0, 0, -1)
  local right = Vec(-fwd.z, 0, fwd.x)
  local wish = right * mx + fwd * my
  local showDoor = nil
  if show then
    hold, wish, pressedInteract, pressedFire = false, Vec(0, 0, 0), false, false
    local s = show.steps[show.i]
    if s then
      if show.t == 0 then
        say("show: " .. s.say)
        if s.door and s.at then standBefore(s.door, s.at) end
        if s.give then table.insert(bag.keys, s.give) audio.event("item.pickup", { pos = pos, volume = 0.8 }) end
        if s.knock then knock(s.knock) end
        if s.cam then
          -- One shot on the door from the dark beside it, so the guard is in view when he comes out.
          -- Back along the corridor as far as it runs straight (two cells at most), over his head.
          local n, dx, dy = 0, -math.floor(s.cam.push.x + 0.5), -math.floor(s.cam.push.z + 0.5)
          for i = 1, 2 do if glyph(s.cam.x + dx * i, s.cam.y + dy * i) == "#" then break end n = i end
          camera.hold(s.cam.centre - s.cam.push * math.max(2.5, n * C - 0.6) + Vec(0, 2.6, 0), s.cam.centre + s.cam.push * 1.5 + Vec(0, 1.0, 0), { blend = 1.0 })
        end
      end
      show.t = show.t + dt
      local len = s.dur or s.hold or s.run or 1
      if s.door then
        local to = flat(s.door.centre - pos)
        if to:length() > 0.01 then to = to:normalized() end
        showDoor = s.door
        if s.hold then
          hold = show.t > 0.3
          if show.t > 0.6 then wish = to * s.stick end
          player.steer(show.t < 0.3 and to * 0.05 or (s.walk and show.t > 1.2 and to * s.walk or nil))
        elseif s.run then
          player.steer(show.t > 0.3 and to or to * 0.05)
        else
          player.steer(to * 0.05)
        end
      elseif s.back then
        local away = flat(pos - s.back.centre)
        local side = Vec(-s.back.push.z, 0, s.back.push.x)
        player.steer((away:normalized() + side * 0.3):normalized() * 0.4)
      else
        player.steer(nil)
      end
      if show.t >= len then
        if s.run then say(string.format("show: the run-up reached %.1f m/s", fastest)) end
        fastest = 0
        player.steer(nil)
        show.i, show.t = show.i + 1, 0
        if not show.steps[show.i] then say("show: done") show = nil camera.release(0.8) end
      end
    end
  end

  -- Footsteps make noise (a run more than a walk).
  stepT = stepT + dt
  if speed > 0.6 and stepT > (speed > 3.0 and 0.32 or 0.5) then
    stepT = 0
    noise(pos + Vec(0, 0.1, 0), speed > 3.0 and 62 or 46, speed > 3.0 and "running" or "footsteps")
  end

  -- Doors.
  local hint = nil
  for _, d in ipairs(doors) do
    if dist(pos, d.centre) < 3.0 or d == showDoor then
      local stick = 0
      local toDoor = flat(d.centre - pos)
      if toDoor:length() > 0.01 then stick = dot(wish, toDoor:normalized()) end
      local fb = door.step(d.id, { hold = hold, stick = stick, player = pos, velocity = vel, keys = bag.keys }, dt)
      if fb.reach then player.reach(fb.hand, { hand = "left", hold = 0.15 }) end
      if fb.say ~= "" then speak(fb.say, "me") end
      if fb.noise > 0 then noise(fb.hand or d.centre, fb.noise, fb.bashed and "a door bashed in" or "a door") end
      if fb.budge and math.random() < dt * 4 then audio.event("impact.metal", { pos = d.centre + Vec(0, 1, 0), volume = 0.35, intensity = 0.2 }) end
      if fb.unlockedNow then audio.event("item.pickup", { pos = d.centre, volume = 0.6 }) end
      if fb.bashed then
        say(string.format("bashed in at %.1f m/s", speed))
        camera.shake(0.35, 0.35)
        if not audio.event("break.wood", { pos = d.centre + Vec(0, 1, 0), intensity = 1.0 }) then audio.event("impact.wood", { pos = d.centre, volume = 1.0 }) end
      end
      if d.inst then models.move(d.inst, d.hinge, d.yaw - fb.angle, d.scale) end
      if fb.passable then openFully(d, fb.bashed and "bashed in" or "pushed") end
      d.drawn = fb.angle
      if not d.open and dist(pos, d.centre) < 2.2 then
        hint = d.window and "Barred inside. Knock (interact) to bring someone." or "Hold interact, push or pull with the stick"
        if d.window and pressedInteract then knock(d) end
      end
    end
  end

  -- Doors something else swung (the guard from inside) turn too, near the player or not.
  for _, d in ipairs(doors) do
    if d.open and d.inst and d.drawn ~= (d.target or -1) then
      local g = door.get(d.id)
      if g and g.angle ~= d.drawn then models.move(d.inst, d.hinge, d.yaw - g.angle, d.scale) d.drawn = g.angle end
      d.target = d.drawn
    end
  end

  -- Things to take, chests, walls to bomb, the seal.
  for _, it in ipairs(items) do
    if not it.taken and dist(pos, it.pos) < 1.6 then
      local kinds = { key = "take the key", half = "take the seal's half", bombs = "take the bombs", flower = "pick a bomb",
                      chest = "open the chest", reward = "take it", prize = "open the chest", ["coop-chest"] = "open the chest", treasure = "take the treasure" }
      hint = "Interact: " .. (kinds[it.kind] or "take")
      if pressedInteract then
        local ok, why = true, nil
        if it.kind == "prize" and not (rooms[it.node] and rooms[it.node].done) then ok, why = false, "It won't open. Something in this room comes first." end
        if it.kind == "coop-chest" and not (rooms[it.node] and rooms[it.node].coopDone) then ok, why = false, "Two plates. It needs two of us." end
        if it.kind == "flower" and now - flowerAt < 8 then ok, why = false, "The flower is growing a new bomb." end
        if ok then
          audio.event("item.pickup", { pos = it.pos, volume = 0.8 })
          if it.kind == "key" then table.insert(bag.keys, it.level) speak("A key.", "me")
          elseif it.kind == "half" then bag.halves = bag.halves + 1 speak(string.format("Half of a seal (%d of %d).", bag.halves, halvesNeeded), "me")
          elseif it.kind == "bombs" then bag.bombs = bag.bombs + 3
          elseif it.kind == "flower" then bag.bombs = bag.bombs + 1 flowerAt = now
          elseif it.kind == "treasure" then done = true speak("The treasure. The dungeon is done.", "me")
          else bag.coins = bag.coins + (it.kind == "reward" and 5 or 20) end
          if it.kind ~= "flower" then
            it.taken = true
            if it.inst then models.remove(it.inst) it.inst = nil end
          end
          say(string.format("took %s: keys %d, halves %d, bombs %d, coins %d", it.kind, #bag.keys, bag.halves, bag.bombs, bag.coins))
        else
          speak(why, "me")
        end
        pressedInteract = false
      end
    end
  end
  for _, g in ipairs(gates) do
    if not g.gone and dist(pos, g.pos) < C * 0.5 + 1.4 then
      if g.kind == "seal" then
        hint = string.format("A seal: %d of %d halves", bag.halves, halvesNeeded)
        if pressedInteract then
          if bag.halves >= halvesNeeded then speak("The halves fit. The seal opens.", "me") openGate(g, "both halves")
            for _, o in ipairs(gates) do if o.kind == "seal" then openGate(o, "both halves") end end
          else speak("Sealed. It needs every half of the seal.", "me") end
          pressedInteract = false
        end
      elseif g.kind == "cracked" or g.kind == "hidden" then
        if bag.bombs > 0 then
          hint = g.kind == "cracked" and "A cracked wall. Interact: place a bomb" or "Interact: place a bomb"
          if pressedInteract then
            bag.bombs = bag.bombs - 1
            local at = pos + flat(g.pos - pos):normalized() * 0.6
            bombs[#bombs + 1] = { pos = at, t = 2.0, inst = standIn and models.spawn(standIn, { pos = at, scale = Vec(0.3, 0.3, 0.3), tint = Vec(0.1, 0.1, 0.1) }) }
            audio.event("fire.ignite", { pos = at, volume = 0.6 })
            say("a bomb, two seconds")
            pressedInteract = false
          end
        elseif g.kind == "cracked" then
          hint = "A cracked wall. A bomb would open it."
        end
      end
    end
  end
  for i = #bombs, 1, -1 do
    local b = bombs[i]
    b.t = b.t - dt
    if b.t <= 0 then
      if b.inst then models.remove(b.inst) end
      audio.event("explosion", { pos = b.pos, volume = 1.0 })
      camera.shake(0.6, 0.5)
      noise(b.pos + Vec(0, 0.5, 0), 110, "a bomb")
      for _, g in ipairs(gates) do
        if (g.kind == "cracked" or g.kind == "hidden") and dist(g.pos, b.pos) < C then openGate(g, "bombed") end
      end
      table.remove(bombs, i)
    end
  end

  -- Rooms: the puzzles and the plates.
  for _, rm in pairs(rooms) do
    if rm.kind == "torches" and not rm.done then
      local lit = 0
      for _, t in ipairs(rm.torches) do
        if not t.lit and dist(pos, t.pos) < 1.8 then
          hint = "Interact: light the torch"
          if pressedInteract then
            t.lit = true
            t.light = light.point { pos = t.pos + Vec(0, 1.5, 0), color = Vec(1.0, 0.62, 0.3), intensity = 3, range = 9, inverseSquare = true }
            audio.event("fire.ignite", { pos = t.pos, volume = 0.8 })
            t.sound = audio.event("fire.torch", { pos = t.pos + Vec(0, 1.4, 0), loop = true, volume = 0.4, near = 1, range = 12 })
            pressedInteract = false
          end
        end
        if t.lit then lit = lit + 1 end
      end
      if lit == #rm.torches and lit > 0 then roomDone(rm, "every torch lit") end
    elseif rm.kind == "button" and not rm.done and rm.plate and rm.crate then
      local cp = physics.position(rm.crate)
      if cp and dist(cp, rm.plate) < 0.9 then roomDone(rm, "the crate on the plate") end
    elseif rm.kind == "slay" and not rm.done then
      local left = 0
      for _, f in ipairs(rm.foes) do if f.hp > 0 then left = left + 1 end end
      if left == 0 then roomDone(rm, "every foe down") end
    end
    if rm.coopPlates and not rm.coopDone then
      local on = 0
      local others = { pos }
      if coop and coop.players() > 1 then others[2] = coop.position() end
      for _, p in ipairs(rm.coopPlates) do
        for _, q in ipairs(others) do if dist(p, q) < 0.9 then on = on + 1 break end end
      end
      if on >= #rm.coopPlates then rm.coopDone = true say("both co-op plates held: the co-op chest opens") end
    end
  end

  -- Strikes (fire) on foes in front.
  if pressedFire then
    local facing = player.facing()
    for _, f in ipairs(foes) do
      if f.hp > 0 and f.kind ~= "guard" and dist(f.pos, pos) < 2.3 and dot(flat(f.pos - pos):normalized(), facing) > 0.5 then
        f.hp = f.hp - 1
        noise(f.pos + Vec(0, 1, 0), 75, "a blow")
        audio.event("impact.wood", { pos = f.pos + Vec(0, 1.2, 0), volume = 0.8 })
        if f.hp <= 0 then
          if f.inst then models.remove(f.inst) f.inst = nil end
          hearing.forget(f.id)
          say(f.kind == "boss" and "the boss is down: the dungeon is done" or "a foe down")
          if f.kind == "boss" then done = true speak("The boss is down. The dungeon is done.", "me") end
        end
        break
      end
    end
  end

  -- Noise: what each listener hears, through the open ways only.
  local heard = {}
  for _, n in ipairs(noises) do
    for _, h in ipairs(hearing.noise(n.pos, n.db)) do
      if not heard[h.id] or h.over > heard[h.id].over then heard[h.id] = h end
      if n.db >= 75 then say(string.format("%s (%.0f dB): listener %d hears %.0f dB, %.0f over its threshold%s", n.what, n.db, h.id, h.level, h.over,
        h.portals > 0 and string.format(", through %d doorway(s)", h.portals) or "")) end
    end
  end
  noises = {}
  for _, f in ipairs(foes) do
    if f.hp > 0 then
      local state, level, from = hearing.alert(f.id, heard[f.id], dt)
      if state ~= f.state then say(string.format("%s %d is %s (%.2f)", f.kind, f.id, state, level)) f.state = state end
      if f == guard then
        -- The lure: he comes to the window door, opens it, steps out, looks, goes back.
        guard.mode = guard.mode or "post"
        if guard.mode == "post" and state ~= "calm" and guard.inside then guard.mode = "to door" end
        if guard.mode == "to door" and walk(guard, guard.inside, 1.6, dt) then
          openFully(windowDoor, "the guard opens it from inside")
          speak("Hm? Who's there?", "guard")
          guard.mode, guard.t = "out", 0
          for _, rm in pairs(rooms) do if rm.guard == guard then roomDone(rm, "the guard was lured out") end end
        elseif guard.mode == "out" then
          guard.t = guard.t + dt
          if guard.t < 5.0 then walk(guard, guard.outside, 1.6, dt)
          elseif guard.t < 5.5 then if not guard.gaveUp then guard.gaveUp = true speak("Must have been rats.", "guard") end
          elseif walk(guard, guard.home, 1.3, dt) then guard.mode = "post" guard.gaveUp = false end
        end
      elseif f.kind == "foe" and state == "alerted" then
        walk(f, dist(f.pos, pos) < 8 and pos or from, 2.6, dt)
      elseif f.kind == "foe" and state == "curious" then
        walk(f, from, 1.2, dt)
      end
    end
  end

  -- The bubble, over the speaker's head; the bag; the hint.
  if hud then
    if ui.menuOpen() then ui.show(hud, false) return end
    ui.show(hud, true)
    if bubble.text and now < bubble.untilT then
      local over = bubble.who == "guard" and guard and guard.pos or pos
      local x, y = camera.toScreen(over + Vec(0, 2.2, 0))
      if x then
        ui.property(hud, "bubble", "left", string.format("%.1f%%", x * 100))
        ui.property(hud, "bubble", "top", string.format("%.1f%%", y * 100))
        ui.property(hud, "bubble", "display", "block")
      else
        ui.property(hud, "bubble", "display", "none")
      end
    else
      ui.property(hud, "bubble", "display", "none")
    end
    ui.text(hud, "bag", string.format("Keys %d   Seal %d/%d   Bombs %d   Coins %d", #bag.keys, bag.halves, halvesNeeded, bag.bombs, bag.coins))
    ui.text(hud, "hint", hint or "")
  end
end)

say(string.format("%s, seed %d: %d rooms, %d foes, %d items; %s", opt("tier") or "easy", r.seed, #r.nodes, #foes, #items,
  (r.rulesReport or ""):match("dep %(task 211%)[^\n]*") or "no dep line"))

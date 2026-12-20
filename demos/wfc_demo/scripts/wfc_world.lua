-- wfc_world.lua: the world builder (demos/wfc_demo/README.md, task 162).
--
-- Wave Function Collapse (wfc.*, docs/WFC.md) builds two places from Synty kit pieces:
--   dungeon  POLYGON_Dungeon: corridors, bends, forks, dead ends and rooms on a grid of 3 x 3
--            blocks; every room and corridor is reachable (a path constraint through the exits),
--            the entrance is fixed at the bottom; torches, a brazier, pillars, crates, a chest
--            and bones are put where the layout has room for them.
--   town     POLYGON_City: roads, crossings, offices, parks and squares; the roads form one
--            network, there are 1 to 3 parks.
-- The solver runs on a worker thread (wfc.start): the frame never waits for it. The pieces then
-- appear in the order the solver decided them, from high above, so you watch the grid collapse;
-- then you walk through it. A new seed builds a new one; the same seed always the same one.
--
-- Without the packs, plain blocks stand in and the log says what is missing.
--
-- Options for tests and videos (developer builds, KHY_OPTION_<NAME>):
--   SCENE=dungeon|town   which one to build first (default dungeon)
--   SEED=<n>             the first seed (default 162)
--   WATCH=0              no filling: everything at once
--   FILL=<seconds>       how long the filling takes (default 6)
--   SIZE=<w>x<h>         the grid in blocks (dungeon default 9x7, town 8x8)
--   BLOCKTILES=<n>       a town block's side in the pack's road tiles (default 6: 30 m with POLYGON_City's 5 m tiles)
--   ROADFLIP=0           turn the town road's tiles the other way round (default on: POLYGON_City draws the dashes
--                        on the tile's +x edge only, so they meet in the road's middle only this way round)
--   ROADTURN=<degrees>   the town road tile's own turn so its lane dashes run along the road (default 90:
--                        POLYGON_City's SM_Env_Road_01 draws them along its z; 0 = as loaded)
--   WALK=0               stay up in the overview after it filled (videos of the layout)
--   AUTO=<seconds>       by itself: a new seed that long after each one stands, the other scene
--                        every second time (the benchmark suite's run)
--   HITCHES=1            log every frame over 33 ms with the engine parts that took longest
--                        (run it without KHY_FIXED_DT: a test run bakes the bounce light in one go)
--   MAP=1                log each dungeon's map as characters
--   BENCH=<n>            at the start, solve n seeds of both scenes and log how long they take

local opt = khy.option or function() return nil end
-- The walking character. The engine sets the global after this file loads, so look it up on each use
-- (a plain `local player = player` would keep the nil it had at load time).
local player = setmetatable({}, {
  __index = function(_, key)
    local current = _G.player
    return current and current[key]
  end,
})
if player then pcall(player.steer, nil) end
local M = audio and audio.materials() or {}

local scene = opt("scene") == "town" and "town" or "dungeon"
-- The seed you looked at last is kept (store), so the demo opens on it again; SEED= wins.
local seed = tonumber(opt("seed") or "") or store.load("wfc.seed", 162)
local WATCH = opt("watch") ~= "0"
local FILL = tonumber(opt("fill") or "") or 6
local WALK = opt("walk") ~= "0"
local BENCH = tonumber(opt("bench") or "") or 0
local AUTO = tonumber(opt("auto") or "") or 0
local HITCHES = opt("hitches") == "1"
-- The rule book (task 195, docs/RULE_BOOKS.md): every dungeon has a start (S) and an end (the far
-- room), a traced way between them, staged keys with a locked door each, a cracked wall a bomb
-- opens (with a bomb flower as the fallback), and is made again when it breaks the book.
--   RULES=static|zelda|diggable|none   the book (default static)
--   KEYS=<n> CRACKED=<n> SHORTCUTS=<n> FALLBACK=refill|spares|crawl   what it adds
--   ROUTE=0                              no footprints along the traced way in the top view
local RULES = opt("rules") or "static"
local ROUTE = opt("route") ~= "0"
--   PLAY=1                               walks the traced way by itself (keys, doors, a bomb at the cracked wall) for videos
local PLAY = opt("play") == "1"
local KEY_COLOURS = { Vec(1.0, 0.8, 0.2), Vec(0.3, 0.6, 1.0), Vec(1.0, 0.3, 0.25), Vec(0.4, 1.0, 0.45), Vec(0.9, 0.4, 1.0) }
local function keyColour(level) return KEY_COLOURS[((level or 1) - 1) % #KEY_COLOURS + 1] end
local doneAt, autoCount = 0, 0

-- ------------------------------------------------------------------ pieces
local missing = {}
local function load(pack, name)
  local id = models.load(pack .. "/" .. name)
  if not id then missing[#missing + 1] = pack .. "/" .. name end
  return id
end
local function size(id)
  local lo, hi = models.bounds(id)
  return hi - lo, lo, hi
end

local DUNGEON = "POLYGON_Dungeon"
local P = {
  tile = load(DUNGEON, "SM_Env_Tiles_01"),
  wall = load(DUNGEON, "SM_Env_Wall_01_DoubleSided") or load(DUNGEON, "SM_Env_Wall_01"),
  ceiling = load(DUNGEON, "SM_Env_Ceiling_Stone_Flat_01"),
  pillar = load(DUNGEON, "SM_Env_Pillar_Square_01"),
  sconce = load(DUNGEON, "SM_Prop_Torch_Ornate_01"),
  brazier = load(DUNGEON, "SM_Prop_Brazier_01"),
  chest = load(DUNGEON, "SM_Prop_Chest_01"),
  bones = load(DUNGEON, "SM_Env_BonePile_01"),
  gem = load(DUNGEON, "SM_Env_Gem_Large_01"),
  stalagmite = load(DUNGEON, "SM_Env_Stalagmite_01"),
  -- The rule book's pieces (task 195): barred doors with a key, a cracked rock a bomb opens.
  door = load(DUNGEON, "SM_Env_Door_Bars_01"),
  cracked = load(DUNGEON, "SM_Env_CrackedRock_01"),
  gate = load(DUNGEON, "SM_Env_Door_Large_Stone_01"),
  bombs = load(DUNGEON, "SM_Item_Chr_Bags_01"),
  flower = load(DUNGEON, "SM_Env_Flowers_01"),
  rubble = load(DUNGEON, "SM_Env_Rubble_01"),
}
local CITY = "POLYGON_City"
local T = {
  road = load(CITY, "SM_Env_Road_01"),
  crossing = load(CITY, "SM_Env_Road_Crossing_01"),
  pavement = load(CITY, "SM_Env_Sidewalk_01"),
  -- Each office file is a quarter of its tower (two walls meeting at a corner, the pivot at the tower's
  -- middle): four turned copies and their roof quarters make it (task 156h).
  offices = { load(CITY, "SM_Bld_OfficeSquare_01"), load(CITY, "SM_Bld_OfficeOld_Large_01") },
  officeRoofs = { load(CITY, "SM_Bld_OfficeSquare_Roof_01"), load(CITY, "SM_Bld_OfficeOld_Large_Roof_01") },
  tree = load(CITY, "SM_Env_Tree_01"),
  bench = load(CITY, "SM_Prop_ParkBench_01"),
  lamp = load(CITY, "SM_Prop_LightPole_Base_01"),
  hydrant = load(CITY, "SM_Prop_Hydrant_01"),
  bin = load(CITY, "SM_Prop_Trashbin_01"),
  busstop = load(CITY, "SM_Prop_BusStop_01"),
}

-- What the pieces use the first time is made now, while the demo loads: the decal textures (the
-- torches' soot) and the effects (their flames). Made on first use, both waited for the GPU inside
-- the first fill's frame: 53 ms in 'wfc place' on the PC (task 162f).
if decal and decal.prepare then decal.prepare("scorch", "crack", "footprint") end
if fx and fx.prepare then fx.prepare("torch", "campfire") end

-- Places a model so its box's middle is at x, z and its bottom at y (whatever its pivot), turned by
-- yaw degrees and scaled per axis (the same as the dungeon demo's).
local function put(id, x, y, z, yaw, scale)
  if not id then return nil end
  scale = scale or Vec(1, 1, 1)
  local lo, hi = models.bounds(id)
  local cx, cz = (lo.x + hi.x) * 0.5 * scale.x, (lo.z + hi.z) * 0.5 * scale.z
  local r = math.rad(yaw or 0)
  local ox, oz = cx * math.cos(r) + cz * math.sin(r), -cx * math.sin(r) + cz * math.cos(r)
  return models.spawn(id, { pos = Vec(x - ox, y - lo.y * scale.y, z - oz), yaw = yaw or 0, scale = scale })
end

-- ------------------------------------------------------------------ what is built, to take away
local made = { models = {}, bodies = {}, lights = {}, sounds = {}, fx = {}, breakables = {}, decals = {}, ceilings = {} }
-- Models and bodies taken away one by one (a key picked up, a door opened, a bomb gone off) are still in made.*; the
-- list removes refuse a whole list with one stale id in it ("is not a model spawned by a script") and remove nothing,
-- so the next place was built on top of the last one's pieces (row 162 proof, c53eef97d). gone[] marks them.
local gone = {}
local function live(list)
  local out = {}
  for _, h in ipairs(list) do if not gone[h] then out[#out + 1] = h end end
  return out
end
local failed, firstFailure = 0, nil -- pieces whose placing raised an error, for the summary line
local queue, queued, shown = {}, 0, 0 -- the pieces still to appear: {at = order position, fn}
-- What the rule book put in the dungeon, to play with: keys, gates (doors, cracked walls) and bombs.
local things, carried, fuses = {}, { keys = {}, bombs = 0 }, {} -- fuses: bombs thrown {pos, at}
local gateAt, cellCentre, auto = {}, nil, nil -- gates by cell (r * 1000 + c); cell -> metres; PLAY=1's progress
local baked = false -- the bounce light baked for what stands now
-- Costly things (a breakable works out its pieces when made): one a frame, after the filling placed them.
local later1 = {}
-- zone(name, fn, ...): fn timed as "lua: wfc <name>" in the frame profile, so a long frame says
-- which part of a new layout it was (HITCHES=1 prints them; the editor's Performance panel lists them).
local function zone(name, fn, ...)
  profile.push("wfc " .. name)
  local ok, err = pcall(fn, ...)
  profile.pop()
  if not ok then error(err, 2) end
end
local function clear()
  things, carried, fuses = {}, { keys = {}, bombs = 0 }, {}
  gateAt, auto = {}, nil
  if player then pcall(player.steer, nil) end
  zone("clear probes", function() if probes then probes.clear() end end)
  baked = false
  -- Hundreds of models and bodies: removed as lists, one pass each (one call per piece took a
  -- whole frame of 30 to 150 ms on the PC).
  local function clearList(what, fn, list)
    local ok, err = pcall(fn, live(list))
    if not ok then khy.log("wfc: clearing " .. what .. " failed: " .. tostring(err)) end
  end
  zone("clear models", clearList, "models", models.remove, made.models)
  zone("clear bodies", clearList, "bodies", physics.remove, made.bodies)
  zone("clear lights", function() for _, l in ipairs(made.lights) do pcall(light.remove, l) end end)
  zone("clear sounds", function() for _, s in ipairs(made.sounds) do pcall(audio.stop, s, 0.5) end end)
  zone("clear fx", function() for _, f in ipairs(made.fx) do pcall(fx.stop, f) end end)
  zone("clear crates", function() for _, b in ipairs(made.breakables) do pcall(breakable.remove, b) end end)
  zone("clear decals", function() for _, d in ipairs(made.decals) do pcall(decal.remove, d) end end)
  made = { models = {}, bodies = {}, lights = {}, sounds = {}, fx = {}, breakables = {}, decals = {}, ceilings = {} }
  gone = {}
  queue, queued, shown = {}, 0, 0
  failed, firstFailure = 0, nil
  later1 = {}
end
local function keep(list, h) if h then list[#list + 1] = h end return h end
local function model(id, x, y, z, yaw, scale) return keep(made.models, put(id, x, y, z, yaw, scale)) end
local function body(spec) return keep(made.bodies, physics.box(spec)) end
local function solid(pos, sz, show, color)
  return body { pos = pos, size = sz, static = true, material = M.Stone or 0, visible = show, color = color or Vec(0.3, 0.28, 0.26) }
end
-- Laying out a new place (the queue of pieces) runs as a coroutine a few rows a frame, so even that
-- never costs a frame; pause() gives the frame back every BUILD_ROWS rows.
local BUILD_ROWS = 4
local PER_FRAME = 16 -- most pieces placed in one frame while it fills
local inBuild = false
local function pause(row)
  if inBuild and row % BUILD_ROWS == 0 then coroutine.yield() end
end
local function soon(fn) later1[#later1 + 1] = fn end
-- `fn` builds the piece of grid cell `cell` when the filling reaches it.
local orderOf = {}
local function later(cell, fn)
  queued = queued + 1
  queue[#queue + 1] = { at = orderOf[cell] or 0, n = queued, fn = fn }
end

-- ------------------------------------------------------------------ the dungeon's tiles
-- Sides go round each piece: +x, +y, -x, -y (y is the grid's row, south in the world). "f" is an
-- open corridor side, "w" a closed one; rooms are closed to corridors except through a door.
local DUNGEON_TILES = {
  { name = "rock", glyph = "#", weight = 3.0, sides = "w" },
  { name = "hall", glyph = "-", weight = 2.0, symmetry = "I", sides = { "f", "w", "f", "w" } },
  { name = "bend", glyph = "+", weight = 1.0, symmetry = "L", sides = { "f", "f", "w", "w" } },
  { name = "fork", glyph = "T", weight = 0.6, symmetry = "T", sides = { "f", "f", "f", "w" } },
  { name = "cross", glyph = "x", weight = 0.25, sides = "f" },
  { name = "dead", glyph = "d", weight = 0.35, symmetry = "L", sides = { "f", "w", "w", "w" } },
  { name = "room", glyph = "r", weight = 1.6, sides = "w" },
  { name = "door", glyph = "D", weight = 0.5, symmetry = "L", sides = { "f", "w", "w", "w" } },
}
-- Which ways each piece lets you walk out (copy 0, before it is turned): the path constraint
-- follows these, so a corridor running past a room's wall doesn't count as a way in.
local EXITS = {
  hall = { "+x", "-x" }, bend = { "+x", "+y" }, fork = { "+x", "+y", "-x" }, cross = { "+x", "-x", "+y", "-y" },
  dead = { "+x" }, room = { "+x", "-x", "+y", "-y" }, door = { "+x", "-x", "+y", "-y" },
}
-- Each piece as 3 x 3 map cells (copy 0), rows from -y to +y: # rock, . floor.
local BLOCKS = {
  rock = { "###", "###", "###" }, hall = { "###", "...", "###" }, bend = { "###", "#..", "#.#" },
  fork = { "###", "...", "#.#" }, cross = { "#.#", "...", "#.#" }, dead = { "###", "#..", "###" },
  room = { "...", "...", "..." }, door = { "...", "...", "..." },
}
-- A block turned `turns` quarter turns (+x towards +y, as the solver turns its copies).
local function turned(block, turns)
  local out = { {}, {}, {} }
  for y = 0, 2 do for x = 0, 2 do out[y + 1][x + 1] = block[y + 1]:sub(x + 1, x + 1) end end
  for _ = 1, turns % 4 do
    local nxt = { {}, {}, {} }
    for y = -1, 1 do for x = -1, 1 do nxt[1 + 1 + x][1 + 1 - y] = out[1 + 1 + y][1 + 1 + x] end end
    out = nxt
  end
  return out
end

local function dungeonSpec(w, h, s)
  -- A ring of rock round the grid, so no corridor runs into the edge; the entrance at the bottom.
  local W, H = w + 2, h + 2
  local mid = math.floor(W / 2) + 1
  return {
    name = "dungeon", tiles = DUNGEON_TILES, size = { W, H }, seed = s, border = "rock",
    fixed = { { x = mid, y = H - 1, tile = "dead@3" }, { x = mid, y = 2, tile = "room" } }, -- the entrance opens north; a room at the far end
    path = { tiles = { "hall", "bend", "fork", "cross", "dead", "room", "door" }, ends = { { mid, H - 1 }, { mid, 2 } }, exits = EXITS },
    counts = { { tiles = { "room", "door" }, min = 8 }, { tiles = { "cross" }, max = 2 } },
  }
end

-- The solver's grid of blocks to a map of cells (3 per block), with S at the entrance, T on the
-- wall behind it, and where the props go.
local function dungeonMap(r)
  local W, H = r.width, r.height
  local grid = {}
  for y = 1, H * 3 do grid[y] = {} for x = 1, W * 3 do grid[y][x] = "#" end end
  local blockOf = {}
  for by = 1, H do
    for bx = 1, W do
      local i = bx + (by - 1) * W
      local piece = r.pieces[i] or "rock"
      local b = turned(BLOCKS[piece] or BLOCKS.rock, (r.yaw[i] or 0) // 90)
      for y = 1, 3 do for x = 1, 3 do
        grid[(by - 1) * 3 + y][(bx - 1) * 3 + x] = b[y][x]
        blockOf[((by - 1) * 3 + y) * 1000 + (bx - 1) * 3 + x] = i
      end end
    end
  end
  local function at(x, y) return (grid[y] and grid[y][x]) or "#" end
  local function wallNear(x, y) return at(x + 1, y) == "#" or at(x - 1, y) == "#" or at(x, y + 1) == "#" or at(x, y - 1) == "#" end
  -- The entrance: the middle of the bottom-most dead end the setup fixed.
  local mid = math.floor(W / 2) + 1
  local sx, sy = (mid - 1) * 3 + 2, (H - 2) * 3 + 2
  grid[sy][sx] = "S"
  grid[sy - 1][sx] = "T" -- a torch just ahead, so you start in its light
  -- Props, spread out with a small generator of their own (the same seed, the same dungeon).
  local s = r.seedUsed or 7
  local function rnd() s = (s * 1103515245 + 12345) % 2147483648 return s / 2147483648 end
  local placed = {}
  local function free(x, y) return at(x, y) == "." and not placed[y * 1000 + x] end
  local function mark(x, y, ch) grid[y][x] = ch placed[y * 1000 + x] = true end
  local rooms, corridors, ends = {}, {}, {}
  for by = 2, H - 1 do for bx = 2, W - 1 do
    local i = bx + (by - 1) * W
    local cx, cy = (bx - 1) * 3 + 2, (by - 1) * 3 + 2
    local p = r.pieces[i]
    if p == "room" or p == "door" then rooms[#rooms + 1] = { x = cx, y = cy, i = i, bx = bx, by = by }
    elseif p == "dead" and not (cx == sx and cy == sy) then ends[#ends + 1] = { x = cx, y = cy }
    elseif p and p ~= "rock" then corridors[#corridors + 1] = { x = cx, y = cy } end
  end end
  local function roomAt(bx, by) local p = r.pieces[bx + (by - 1) * W] return p == "room" or p == "door" end
  -- The brazier in the room with the most room round it; pillars in rooms walled in by rooms.
  local best, bestN = nil, -1
  for _, rm in ipairs(rooms) do
    local n = 0
    for _, d in ipairs({ { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } }) do if roomAt(rm.bx + d[1], rm.by + d[2]) then n = n + 1 end end
    rm.n = n
    if n > bestN then best, bestN = rm, n end
  end
  if best then mark(best.x, best.y, "F") end
  local pillars = 0
  for _, rm in ipairs(rooms) do
    if rm ~= best and rm.n == 4 and pillars < 6 and rnd() < 0.7 then mark(rm.x, rm.y, "P") pillars = pillars + 1 end
  end
  -- Wall torches along the corridors and on the rooms' walls, about one in three.
  local lamps = 0
  for _, c in ipairs(corridors) do
    if lamps < 10 and rnd() < 0.4 and free(c.x, c.y) and wallNear(c.x, c.y) then mark(c.x, c.y, "L") lamps = lamps + 1 end
  end
  for _, rm in ipairs(rooms) do
    for _, d in ipairs({ { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } }) do
      local x, y = rm.x + d[1], rm.y + d[2]
      if lamps < 16 and free(x, y) and wallNear(x, y) and rnd() < 0.3 then mark(x, y, "L") lamps = lamps + 1 end
    end
  end
  -- The far room (fixed at the top) gets the chest; dead ends get crates and bones.
  local far = (mid - 1) * 3 + 2
  if free(far, 5) then mark(far, 5, "C") elseif free(far, 6) then mark(far, 6, "C") end
  for k, e in ipairs(ends) do mark(e.x, e.y, k % 2 == 1 and "X" or "B") end
  for _, rm in ipairs(rooms) do
    local cx, cy = rm.x + (rnd() < 0.5 and -1 or 1), rm.y + (rnd() < 0.5 and -1 or 1)
    if free(cx, cy) then
      local u = rnd()
      mark(cx, cy, u < 0.25 and "G" or (u < 0.55 and "R" or (u < 0.75 and "B" or ".")))
    end
  end
  local rows = {}
  for y = 1, H * 3 do rows[y] = table.concat(grid[y]) end
  return rows, blockOf
end

-- The rule book over the map: keys, doors, cracked walls and bombs as glyphs, the traced way, and
-- whether it keeps the book. nil plan with RULES=none.
local function applyRules(rows, W, H, s)
  if RULES == "none" or not rulebook then return { ok = true, rows = rows, keys = {}, gates = {}, items = {}, route = {} } end
  local mid = math.floor(W / 2) + 1
  local sx, sy = (mid - 1) * 3 + 2, (H - 2) * 3 + 2
  local far = (mid - 1) * 3 + 2
  return rulebook.plan(rows, {
    start = { sx, sy }, finish = { far, 5 }, book = RULES, seed = s, free = ".",
    keys = tonumber(opt("keys") or ""), cracked = tonumber(opt("cracked") or ""), shortcuts = tonumber(opt("shortcuts") or ""),
    fallback = opt("fallback"),
  })
end

-- ------------------------------------------------------------------ building the dungeon
local C, WALL_H = 4.0, 4.0
-- Without the pack, a key, bombs or a bomb flower is a plain box. Boxes are solid, so they float over
-- the character's head: you walk under one to take it instead of bumping into it (the pack's
-- models have no collider and sit on the floor).
local LIFT = 2.1
if P.tile then local s = size(P.tile) C = math.max(2.0, math.min(6.0, math.max(s.x, s.z))) end
if P.wall then WALL_H = math.max(2.5, math.min(6.0, size(P.wall).y)) end
local SIDES = { { dc = 0, dr = -1, yaw = 0 }, { dc = 0, dr = 1, yaw = 180 }, { dc = -1, dr = 0, yaw = 90 }, { dc = 1, dr = 0, yaw = 270 } }
local spawnAt, overview = Vec(0, 0.1, 0), { pos = Vec(0, 60, 1), look = Vec(0, 0, 0) }

local dungeonBox -- the dungeon's inside, for the bounce light's probes

local plan -- the rule book's result for the dungeon being built
local function buildDungeon(rows, blockOf)
  local R, Cn = #rows, #rows[1]
  local function at(c, r) if r < 1 or r > R or c < 1 or c > Cn then return "#" end return rows[r]:sub(c, c) end
  local function open(c, r) return at(c, r) ~= "#" end
  local function centre(c, r) return Vec((c - (Cn + 1) / 2) * C, 0, (r - (R + 1) / 2) * C) end
  cellCentre = centre
  local plain = P.tile == nil or P.wall == nil
  local tileSink = 0
  if P.tile then local lo = models.bounds(P.tile) tileSink = models.walkTop(P.tile) - lo.y end
  local wallSize = P.wall and size(P.wall) or nil
  local alongX = wallSize and wallSize.x >= wallSize.z
  local wallLen = wallSize and math.max(wallSize.x, wallSize.z) or C
  local wallThick = wallSize and math.min(wallSize.x, wallSize.z) or 0.3
  solid(Vec(0, -0.25, 0), Vec(Cn * C, 0.5, R * C), plain, Vec(0.22, 0.21, 0.2))
  -- The entrance is known now: the player stands there at once, also while you look from above
  -- (it stood where the last place left it: in the middle, walled in, in Kees's seed 162 picture).
  -- One cell in from it where that is open: the camera behind you then looks along the corridor, not into the
  -- entrance's wall (in a browser, with plain blocks, the first picture was black).
  for r = 1, R do
    local c = rows[r]:find("S", 1, true)
    if c then spawnAt = centre(c, (r > 1 and rows[r - 1]:sub(c, c) ~= "#") and r - 1 or r) + Vec(0, 0.1, 0) end
  end
  if player then pcall(player.teleport, spawnAt) end
  for r = 1, R do
    for c = 1, Cn do
      local ch, p = at(c, r), centre(c, r)
      local cell = blockOf[r * 1000 + c]
      if ch == "#" then
        local near = false
        for dr = -1, 1 do for dc = -1, 1 do if open(c + dc, r + dr) then near = true end end end
        if near then
          later(cell, function() solid(Vec(p.x, WALL_H / 2, p.z), Vec(C, WALL_H, C), plain) end)
        end
      else
        later(cell, function()
          if P.tile then local s = size(P.tile) model(P.tile, p.x, -tileSink, p.z, 0, Vec(C / s.x, 1, C / s.z)) end
          -- The ceiling only shows once you walk in: from above it would hide the whole dungeon
          -- (and keep the light from above out of it).
          if P.ceiling then
            local s = size(P.ceiling)
            local inst = keep(made.ceilings, model(P.ceiling, p.x, WALL_H, p.z, 0, Vec(C / s.x, 1, C / s.z)))
            if inst then models.visible(inst, false) end
          end
          if P.wall then
            for _, side in ipairs(SIDES) do
              if not open(c + side.dc, r + side.dr) then
                local x, z = p.x + side.dc * (C / 2 + wallThick / 2), p.z + side.dr * (C / 2 + wallThick / 2)
                local yaw = side.yaw + (alongX and 0 or 90)
                local k = C / wallLen
                model(P.wall, x, 0, z, yaw, alongX and Vec(k, WALL_H / wallSize.y, 1) or Vec(1, WALL_H / wallSize.y, k))
              end
            end
          end
          -- What stands here.
          if ch:match("%d") or ch == "=" or ch == "%" then
            -- A gate across the corridor: a barred door (its key's colour), a cracked rock (a
            -- bomb opens it, the crack decal tells it apart from the walls) or the outside item's door.
            local acrossX = open(c - 1, r) and open(c + 1, r)
            local yaw = acrossX and 90 or 0
            local g = { kind = ch == "=" and "cracked" or (ch == "%" and "outside" or "door"), level = tonumber(ch), pos = p, models = {} }
            local colour = ch == "=" and Vec(0.55, 0.42, 0.3) or (ch == "%" and Vec(0.35, 0.35, 0.4) or keyColour(g.level))
            local id = ch == "=" and P.cracked or (ch == "%" and P.gate or P.door)
            if id then
              local s = size(id)
              local k = C / math.max(0.5, math.max(s.x, s.z))
              local inst = model(id, p.x, 0, p.z, yaw, Vec(k, WALL_H / math.max(0.5, s.y), k))
              if inst then g.models[#g.models + 1] = inst end
              if inst and g.kind == "door" then models.glow(inst, "", colour * 0.35, true) end
            end
            g.body = solid(Vec(p.x, WALL_H / 2, p.z), acrossX and Vec(0.6, WALL_H, C) or Vec(C, WALL_H, 0.6), id == nil, colour)
            if g.kind == "cracked" then
              for _, sgn in ipairs({ -1, 1 }) do
                local n = acrossX and Vec(sgn, 0, 0) or Vec(0, 0, sgn)
                keep(made.decals, decal.place("crack", p + n * 0.32 + Vec(0, 1.6, 0), { normal = n, size = 2.6, opacity = 0.9 }))
              end
            end
            things[#things + 1] = g
            gateAt[r * 1000 + c] = g
          elseif ch == "K" or ch == "b" or ch == "f" then
            local t = { kind = ch == "K" and "key" or (ch == "b" and "bombs" or "flower"), pos = p, models = {} }
            if ch == "K" then
              t.level = 1
              for _, k in ipairs(plan and plan.keys or {}) do if k.x == c and k.y == r then t.level = k.level end end
              local inst = model(P.gem, p.x, 0.3, p.z, 30, Vec(0.6, 0.6, 0.6))
              if inst then models.glow(inst, "", keyColour(t.level), true) t.models[1] = inst
              else t.body = solid(Vec(p.x, LIFT + 0.3, p.z), Vec(0.4, 0.6, 0.4), true, keyColour(t.level)) end
              t.light = keep(made.lights, light.point({ pos = p + Vec(0, 1.0, 0), color = keyColour(t.level), intensity = 2, range = 4, inverseSquare = true }))
            elseif ch == "b" then
              local inst = model(P.bombs, p.x, 0, p.z, 0)
              if inst then t.models[1] = inst else t.body = solid(Vec(p.x, LIFT + 0.25, p.z), Vec(0.5, 0.5, 0.5), true, Vec(0.12, 0.12, 0.14)) end
            else
              local inst = model(P.flower, p.x, 0, p.z, 0)
              if inst then models.glow(inst, "", Vec(0.9, 0.25, 0.15), true) t.models[1] = inst
              else t.body = solid(Vec(p.x, LIFT + 0.3, p.z), Vec(0.6, 0.6, 0.6), true, Vec(0.9, 0.25, 0.15)) end
            end
            things[#things + 1] = t
          elseif ch == "o" then
            model(P.rubble, p.x, 0, p.z, 0)
          end
          local function wallSide()
            -- The entrance torch goes on a side wall (lighting the way in), the others on any wall.
            if ch == "T" then for k = 3, 4 do local side = SIDES[k] if not open(c + side.dc, r + side.dr) then return side end end end
            for _, side in ipairs(SIDES) do if not open(c + side.dc, r + side.dr) then return side end end
            return SIDES[1]
          end
          if ch == "L" or ch == "T" then
            local side = wallSide()
            local wx, wz = p.x + side.dc * (C / 2 - 0.12), p.z + side.dr * (C / 2 - 0.12)
            model(P.sconce, wx, 2.0, wz, side.yaw)
            local flame = Vec(wx - side.dc * 0.1, 2.0 + (P.sconce and size(P.sconce).y or 0.4) + 0.1, wz - side.dr * 0.1)
            keep(made.lights, light.point({ pos = flame, color = Vec(1.0, 0.58, 0.26), intensity = ch == "T" and 12 or 8, range = 10, inverseSquare = true, shadows = ch == "T" }))
            -- Soot on the wall above the flame.
            keep(made.decals, decal.place("scorch", Vec(side.dc ~= 0 and wx or flame.x, flame.y + 0.45, side.dr ~= 0 and wz or flame.z),
              { normal = Vec(-side.dc, 0, -side.dr), size = 1.1, opacity = 0.7 }))
            keep(made.fx, fx.start("torch", flame))
            if #made.sounds < 6 then keep(made.sounds, audio.event("fire.torch", { pos = flame, loop = true, volume = 0.35, near = 1, range = 10 })) end
          elseif ch == "F" then
            if P.brazier then model(P.brazier, p.x, 0, p.z, 0) end
            local top = P.brazier and size(P.brazier).y or 0.8
            if not P.brazier then solid(Vec(p.x, 0.4, p.z), Vec(0.8, 0.8, 0.8), true, Vec(0.15, 0.13, 0.12)) end
            keep(made.lights, light.point({ pos = Vec(p.x, top + 0.6, p.z), color = Vec(1.0, 0.5, 0.2), intensity = 16, range = 14, inverseSquare = true, shadows = true }))
            keep(made.fx, fx.start("campfire", Vec(p.x, top + 0.1, p.z)))
            keep(made.sounds, audio.event("fire.torch", { pos = Vec(p.x, top, p.z), loop = true, volume = 0.7, near = 1, range = 14 }))
          elseif ch == "P" then
            if P.pillar then local sz = size(P.pillar) model(P.pillar, p.x, 0, p.z, 0, Vec(1, WALL_H / sz.y, 1)) end
            solid(Vec(p.x, WALL_H / 2, p.z), Vec(0.9, WALL_H, 0.9), P.pillar == nil)
          elseif ch == "C" then
            model(P.chest, p.x, 0, p.z, 90)
            solid(Vec(p.x, 0.4, p.z), Vec(1.0, 0.8, 0.7), P.chest == nil, Vec(0.4, 0.25, 0.1))
          elseif ch == "X" then
            -- A breakable works out its pieces when it is made (a few ms each): one a frame.
            for k = 0, 2 do
              soon(function()
                local id = breakable.box({ pos = Vec(p.x + (k - 1) * 0.85, 0.4 + (k == 1 and 0.8 or 0), p.z), size = Vec(0.8, 0.8, 0.8), material = "wood", arm = 1.5, seed = k + c * 10 + r })
                keep(made.breakables, id)
              end)
            end
          elseif ch == "B" then
            model(P.bones, p.x, 0, p.z, 40)
          elseif ch == "G" then
            local inst = model(P.gem, p.x, 0, p.z, 30)
            if inst then models.glow(inst, "", Vec(0.25, 0.4, 0.45), true) end
            keep(made.lights, light.point({ pos = p + Vec(0, 1.2, 0), color = Vec(0.3, 0.9, 1.0), intensity = 0.8, range = 3, inverseSquare = true }))
          elseif ch == "R" then
            if P.stalagmite then model(P.stalagmite, p.x, 0, p.z, (c * 37 + r * 11) % 360) end
            solid(Vec(p.x, 0.6, p.z), Vec(0.6, 1.2, 0.6), P.stalagmite == nil)
          end
        end)
      end
    end
    pause(r)
  end
  -- The traced way from the entrance to the far room, as footprints on the floor (seen from above):
  -- the proof that this dungeon can be finished, through every key, door and wall in order.
  if ROUTE and plan and plan.route then
    local route = plan.route
    for k = 1, #route - 1, 1 do
      local a, b = route[k], route[k + 1]
      local pa, pb = centre(a[1], a[2]), centre(b[1], b[2])
      local dir = pb - pa
      later(blockOf[a[2] * 1000 + a[1]], function()
        keep(made.decals, decal.place("footprint", pa + Vec(0, 0.05, 0), { size = 1.4, angle = math.atan(dir.x, dir.z), color = Vec(1.0, 0.75, 0.3), opacity = 0.85 }))
      end)
    end
  end
  dungeonBox = { min = Vec(-Cn * C / 2 + 0.3, 0.3, -R * C / 2 + 0.3), max = Vec(Cn * C / 2 - 0.3, WALL_H - 0.3, R * C / 2 - 0.3) }
  local span = math.max(Cn, R) * C
  overview = { pos = Vec(0, span * 0.72, span * 0.3), look = Vec(0, 0, span * 0.12), span = span }
  if plain then khy.log("wfc: POLYGON_Dungeon not found: plain blocks stand in") end
end

-- ------------------------------------------------------------------ the town block
-- "r" is a road's side, "s" a pavement's: a road runs on into a road or a crossing, buildings and
-- parks stand side by side. The roads are one network (a path through the crossings).
local TOWN_TILES = {
  { name = "road", glyph = "=", weight = 1.4, symmetry = "I", sides = { "r", "s", "r", "s" } },
  { name = "crossing", glyph = "+", weight = 0.4, sides = "r" },
  { name = "office", glyph = "O", weight = 2.5, sides = "s" },
  { name = "park", glyph = "*", weight = 0.6, sides = "s" },
  { name = "square", glyph = "_", weight = 0.6, sides = "s" },
}
local function townSpec(w, h, s)
  return {
    name = "town block", tiles = TOWN_TILES, size = { w, h }, seed = s,
    path = { tiles = { "road", "crossing" }, exits = { road = { "+x", "-x" }, crossing = { "+x", "-x", "+y", "-y" } } },
    counts = { { tiles = { "park" }, min = 1, max = 3 }, { tiles = { "road", "crossing" }, min = math.max(w, h) } },
  }
end

local function buildTown(r)
  local W, H = r.width, r.height
  -- Row 162 fix 3 (BUILD 328f7912b): a block was one 5 m road tile stretched to 6 m, so an office (its quarter file
  -- 0.15 m, life size at scale 100) was squeezed to a 4.6 m doll's tower and the town read as roads only. A block is
  -- now BLOCK_TILES x BLOCK_TILES of the pack's own tiles at their own size (6 x 5 m = 30 m): a road two tiles wide
  -- with pavement either side, crossings where the roads meet, offices at three quarters of life size.
  local TILE = 5.0
  if T.road then local s = size(T.road) TILE = math.max(2.0, math.min(12.0, math.max(s.x, s.z))) end
  local N = math.max(4, math.floor(tonumber(opt("blocktiles") or "") or 6))
  if N % 2 == 1 then N = N + 1 end -- the road's two rows sit either side of the middle
  local B = T.road and N * TILE or 12.0
  local plain = T.road == nil
  if models.limit and models.limit() < 6000 then models.limit(6000) end -- 36 tiles a block: about 2,400 copies, instanced
  -- What the pieces measure as loaded (row 162 proof: from above only the roads stood): one line, to tell a missing or
  -- odd-sized piece from a placing error.
  local function measured(name, id)
    if not id then return name .. " missing" end
    local s = size(id)
    return string.format("%s %.2fx%.2fx%.2f", name, s.x, s.y, s.z)
  end
  khy.log("wfc: town pieces: " .. table.concat({ measured("road", T.road), measured("crossing", T.crossing), measured("pavement", T.pavement),
    measured("office 1", T.offices[1]), measured("office 2", T.offices[2]), measured("tree", T.tree) }, ", ") .. string.format("; block %.1f m", B))
  -- The grass goes a little under the tiles (physics.ground, khy/Ground.h): at the same height the
  -- road and pavement tiles flicker against it, the more the farther away. The overview sees it
  -- from up to about 1.8 blocks' width away. You walk on an invisible floor at the tiles' height.
  local span = math.max(W, H) * B
  body { pos = Vec(0, -0.25, 0), size = Vec(W * B + 40, 0.5, H * B + 40), static = true, material = M.Stone or 0, visible = false }
  keep(made.bodies, physics.ground({ width = W * B + 40, depth = H * B + 40, viewDistance = span * 1.8, color = Vec(0.25, 0.3, 0.2) }))
  local first
  -- Row 162 proof (c53eef97d): every piece ran without an error, yet only the roads showed. Each kind's first piece
  -- says what it spawned (model, scale, instance) and the end line counts the kinds, so a rerun names the cause.
  local kinds, told = {}, {}
  for i = 1, W * H do local k = tostring(r.pieces[i]) kinds[k] = (kinds[k] or 0) + 1 end
  local parts = {}
  for k, n in pairs(kinds) do parts[#parts + 1] = k .. " " .. n end
  table.sort(parts)
  khy.log("wfc: town kinds: " .. table.concat(parts, ", "))
  local function tell(kind, what, id, scale, inst)
    if told[kind .. what] then return end
    told[kind .. what] = true
    khy.log(string.format("wfc: town first %s %s: model %s, scale (%.3f, %.3f, %.3f), instance %s", kind, what, tostring(id),
      scale and scale.x or 0, scale and scale.y or 0, scale and scale.z or 0, tostring(inst)))
  end
  for y = 1, H do
    for x = 1, W do
      local i = x + (y - 1) * W
      local p = Vec((x - (W + 1) / 2) * B, 0, (y - (H + 1) / 2) * B)
      local piece, yaw = r.pieces[i], r.yaw[i] or 0
      local hash = (x * 73 + y * 151 + (r.seedUsed or 0)) % 997
      later(i, function()
        -- One tile at (a, b) of the block's N x N (a along the block's own x, b along its z), turned with the block.
        local turnBlock = (piece == "road" or piece == "crossing") and yaw or 0
        local function tile(id, a, b, tileYaw)
          if not id then return end
          local s = size(id)
          if s.x <= 0.01 or s.z <= 0.01 then return end
          local ox, oz = (a - (N - 1) / 2) * TILE, (b - (N - 1) / 2) * TILE
          local rad = math.rad(turnBlock)
          local wx, wz = ox * math.cos(rad) + oz * math.sin(rad), -ox * math.sin(rad) + oz * math.cos(rad)
          local sc = Vec(TILE / s.x, 1, TILE / s.z)
          tell(tostring(piece), "tile", id, sc, model(id, p.x + wx, 0, p.z + wz, (turnBlock + tileYaw) % 360, sc))
        end
        -- The road's rows (b) or columns (a) are the two either side of the middle; the far row is turned round so the
        -- two tiles' edge lines meet in the road's middle (ROADFLIP=1 turns the other one, should a pack draw its line
        -- on the other edge).
        local mid0, mid1 = N / 2 - 1, N / 2
        -- Row 162 fix 5 (BUILD 45d549a92: SM_Env_Road_01 alone has its dashes on the +x edge only, a darker gutter on the
        -- other; the street with ROADFLIP=1 drew one dashed centre line): on by default, ROADFLIP=0 the old way round.
        local flip = opt("roadflip") ~= "0"
        -- Row 162 street film (94e57b298, 40 s): with the tile as loaded its dashes ran across the road, at each
        -- tile's edge; the pack's road runs along its own z, so it gets a quarter turn first (ROADTURN).
        local turnRoad = tonumber(opt("roadturn") or "") or 90
        local function roadYaw(k, base)
          if (k == mid1) ~= flip then return base + turnRoad + 180 end
          return base + turnRoad
        end
        local function ground(id, color, height)
          if plain or not T.pavement then
            body { pos = p + Vec(0, (height or 0.05) / 2, 0), size = Vec(B, height or 0.05, B), static = true, color = color }
            return
          end
          for b = 0, N - 1 do
            for a = 0, N - 1 do
              local row, col = b == mid0 or b == mid1, a == mid0 or a == mid1
              if piece == "road" and row then tile(T.road, a, b, roadYaw(b, 0))
              elseif piece == "crossing" and row and col then
                tile(T.crossing or T.road, a, b, (a == mid0 and 0 or 90) + (b == mid0 and 0 or 180))
              elseif piece == "crossing" and row then tile(T.road, a, b, roadYaw(b, 0))
              elseif piece == "crossing" and col then tile(T.road, a, b, roadYaw(a, 90))
              else tile(T.pavement, a, b, 0) end
            end
          end
        end
        if piece == "road" then
          -- The road tile runs along its long side; turned so it runs the way the copy does.
          ground(T.road, Vec(0.12, 0.12, 0.13))
          if not first then first = p end
        elseif piece == "crossing" then
          ground(T.crossing or T.road, Vec(0.16, 0.16, 0.17))
          if not first then first = p end
        else
          ground(T.pavement, Vec(0.55, 0.54, 0.5), 0.15)
          if piece == "office" then
            local which = T.offices[1 + hash % 2] and 1 + hash % 2 or 1
            local id = T.offices[which]
            if id then
              local s, lo, hi = size(id)
              -- The tower is twice the quarter's reach from its pivot each way; scaled to fill the lot
              -- (80%): the files are in centimetres (1/100 size as they load).
              local reach = math.max(0.005, math.abs(lo.x), math.abs(hi.x), math.abs(lo.z), math.abs(hi.z))
              local k = (B * 0.8) / (2 * reach)
              local sc = Vec(k, k, k)
              local roof = T.officeRoofs[which]
              for q = 0, 3 do
                local turn = (hash % 4) * 90 + q * 90
                -- By its pivot (not its bounds): the four turn round the tower's middle.
                tell("office", "quarter", id, sc, keep(made.models, models.spawn(id, { pos = Vec(p.x, 0.15 - lo.y * k, p.z), yaw = turn, scale = sc })))
                if roof then
                  local _, rlo = size(roof)
                  keep(made.models, models.spawn(roof, { pos = Vec(p.x, 0.15 + (hi.y - lo.y) * k - rlo.y * k, p.z), yaw = turn, scale = sc }))
                end
              end
              local side = 2 * reach * k
              body { pos = p + Vec(0, s.y * k / 2, 0), size = Vec(side * 0.9, s.y * k, side * 0.9), static = true, visible = false }
            else
              local hgt = 8 + hash % 20
              body { pos = p + Vec(0, hgt / 2, 0), size = Vec(B * 0.75, hgt, B * 0.75), static = true, color = Vec(0.5 + (hash % 5) * 0.06, 0.45, 0.42) }
            end
          elseif piece == "park" then
            if not T.pavement then body { pos = p + Vec(0, 0.17, 0), size = Vec(B * 0.85, 0.05, B * 0.85), static = true, color = Vec(0.2, 0.45, 0.18) } end
            for k = 0, 2 do
              local a = (hash + k * 120) % 360
              local tx, tz = p.x + math.cos(math.rad(a)) * B * 0.28, p.z + math.sin(math.rad(a)) * B * 0.28
              if T.tree then model(T.tree, tx, 0.15, tz, a) else body { pos = Vec(tx, 2.5, tz), size = Vec(1.2, 5, 1.2), static = true, color = Vec(0.15, 0.4, 0.15) } end
            end
            model(T.bench, p.x, 0.15, p.z, yaw)
          elseif piece == "square" then
            model(T.lamp, p.x - B * 0.3, 0.15, p.z - B * 0.3, 0)
            model(T.hydrant, p.x + B * 0.3, 0.15, p.z - B * 0.3, 0)
            model(T.bin, p.x - B * 0.3, 0.15, p.z + B * 0.3, 0)
            model(T.busstop, p.x, 0.15, p.z + B * 0.25, 180)
          end
        end
      end)
    end
    pause(y)
  end
  spawnAt = Vec(0, 0.3, 0)
  for i = 1, W * H do
    if r.pieces[i] == "road" or r.pieces[i] == "crossing" then
      local x, y = (i - 1) % W + 1, (i - 1) // W + 1
      spawnAt = Vec((x - (W + 1) / 2) * B, 0.3, (y - (H + 1) / 2) * B)
      break
    end
  end
  overview = { span = span, pos = Vec(span * 0.15, span * 0.9, span * 0.55), look = Vec(0, 0, 0) }
  if plain then khy.log("wfc: POLYGON_City not found: plain blocks stand in") end
end

-- ------------------------------------------------------------------ making one
local state = "idle" -- generating, filling, walking
local builder -- the coroutine laying out the next place
local job, startedAt, fillStart, lastResult = nil, 0, 0, nil
local ambience, music
local function sizeFor(which)
  local w, h = (opt("size") or ""):match("(%d+)x(%d+)")
  if w then return tonumber(w), tonumber(h) end
  if which == "town" then return 8, 8 end
  return 9, 7
end

local lookOf -- the scene whose ambience and music play now
local function setLook(which)
  if which == "town" then
    mood.set("wfc_town") -- a painted sky: switching to a picture sky loaded it in the frame (60 ms)
    if sky and sky.cloudVolume then sky.cloudVolume(0.5) end
    if weather then weather.set("clear", 0) end
  else
    mood.set("wfc_dungeon_above")
    if sky and sky.cloudVolume then sky.cloudVolume(0) end
  end
  -- The same place again (a new seed): its ambience and music play on. Starting them again each
  -- time picked another recording to decode.
  local playing = lookOf == which and ambience and audio.playing(ambience) and (not music or audio.playing(music))
  if not playing then
    if ambience then audio.stop(ambience, 1) end
    if music then audio.stop(music, 1) end
    ambience = audio.event(which == "town" and "ambience.town_day" or "ambience.cave_drips", { loop = true, volume = 0.6, category = "ambience", fade = 2 })
    local tune = { loop = true, volume = 0.3, category = "music", fade = 3 }
    if which == "town" then music = audio.event("music.town", tune) else music = audio.event("music.dungeon", tune) end
    lookOf = which
  end
  -- A low mist on the dungeon's floors that parts round you (MIST=0: none); none in town.
  if which ~= "town" and opt("mist") ~= "0" then mist.set({ thickness = 0.3, density = 0.35, coverage = 0.5, drift = 0.05, base = 0 }) else mist.off() end
  if not music and not playing then khy.log("wfc: no " .. which .. " music in the sound library") end
end

-- The camera draws 100 m by default; from above, the far corner of a big dungeon is further
-- than that (with POLYGON_Dungeon's 5 m tiles the whole dungeon was cut away: a black screen).
local normalRange = camera.range()
local function holdOverview()
  local reach = (overview.pos - overview.look):length() + overview.span * 0.75
  camera.range(math.max(normalRange, reach * 1.2))
  camera.hold(overview.pos, overview.look, { blend = 1.0 })
end

local function build(r)
  lastResult = r
  orderOf = {}
  for k, cell in ipairs(r.order or {}) do orderOf[cell] = k end
  if scene == "town" then
    buildTown(r)
  else
    profile.push("wfc map")
    local rows, blockOf = r.plan and r.plan.rows or r.rows, r.blockOf
    if not rows then rows, blockOf = dungeonMap(r) end -- no pause() inside: a zone never stays open over a yield
    plan = r.plan
    profile.pop()
    if opt("map") == "1" then for _, row in ipairs(rows) do khy.log("wfc: " .. row) end end
    buildDungeon(rows, blockOf)
  end
  zone("sort", table.sort, queue, function(a, b) if a.at ~= b.at then return a.at < b.at end return a.n < b.n end)
  khy.log(string.format("wfc: %s seed %d: %dx%d blocks in %.2f ms on a worker (%d choices, %d backtracks, %d tries), %d pieces to place",
    scene, seed, r.width, r.height, r.ms, r.decisions, r.backtracks, r.tries, #queue))
  zone("overview", holdOverview)
  state, fillStart, shown = "filling", khy.time(), 0
  if not WATCH then
    for _, q in ipairs(queue) do q.fn() end
    shown = #queue
  end
end

local function generate()
  builder, inBuild = nil, false -- a layout still being laid out is dropped
  clear()
  if job then wfc.cancel(job) job = nil end
  zone("look", setLook, scene)
  local w, h = sizeFor(scene)
  local spec = scene == "town" and townSpec(w, h, seed) or dungeonSpec(w, h, seed)
  state, startedAt = "generating", khy.time()
  job = wfc.start(spec, function(r)
    job = nil
    r.seedUsed = seed
    if not r.ok then
      khy.log(string.format("wfc: %s seed %d failed (%s) - trying the next seed", scene, seed, tostring(r.failure)))
      seed = seed + 1
      generate()
      return
    end
    if scene ~= "town" then
      -- The rule book: a dungeon you can't finish is never shown; the next seed is made instead.
      r.rows, r.blockOf = dungeonMap(r)
      r.plan = applyRules(r.rows, r.width, r.height, seed)
      if not r.plan.ok then
        khy.log(string.format("wfc: dungeon seed %d breaks the rule book (%s) - trying the next seed", seed, tostring(r.plan.why)))
        seed = seed + 1
        generate()
        return
      end
      khy.log(string.format("wfc: dungeon seed %d keeps the '%s' rule book: %d keys, %d gates, %d things, a %d-cell traced way (%d states checked)",
        seed, RULES, #(r.plan.keys or {}), #(r.plan.gates or {}), #(r.plan.items or {}), #(r.plan.route or {}), r.plan.states or 0))
      for _, n in ipairs(r.plan.notes or {}) do khy.log("wfc: rule book: " .. n) end
    end
    -- Laid out a few rows a frame (pause), then the filling starts.
    builder = coroutine.create(function()
      inBuild = true
      build(r)
      inBuild = false
    end)
  end)
end

-- ------------------------------------------------------------------ keys, doors and bombs
local BOMB_CARRY, FLOWER_BOMBS, FUSE = 9, 3, 1.6
local function takeAway(t)
  if #t.models > 0 then
    pcall(models.remove, t.models)
    for _, h in ipairs(t.models) do gone[h] = true end
    t.models = {}
  end
  if t.body then pcall(physics.remove, { t.body }) gone[t.body] = true t.body = nil end
  if t.light then pcall(light.remove, t.light) t.light = nil end
end
local function flat(a, b) local d = a - b return math.sqrt(d.x * d.x + d.z * d.z) end
local function throwBomb(pos, dir, now)
  if carried.bombs <= 0 then return end
  carried.bombs = carried.bombs - 1
  local d = dir:length() > 0.01 and dir:normalized() or Vec(0, 0, -1)
  local at = Vec(pos.x + d.x * 1.2, 0.3, pos.z + d.z * 1.2)
  fuses[#fuses + 1] = { pos = at, at = now, body = solid(at, Vec(0.35, 0.35, 0.35), true, Vec(0.08, 0.08, 0.1)) }
end
local function openGate(g, why)
  if g.opened then return end
  g.opened = true
  takeAway(g)
  if g.kind == "cracked" then
    model(P.rubble, g.pos.x, 0, g.pos.z, 0)
    fx.play("dust", g.pos + Vec(0, 1, 0))
  end
  audio.event(g.kind == "cracked" and "impact.stone" or "ui.activate", { pos = g.pos, volume = 0.8 })
  khy.log("wfc: " .. g.kind .. (g.level and (" " .. g.level) or "") .. " opened (" .. why .. ")")
end
-- Walking: pick up what you reach, open a door whose key you carry, throw bombs (fire) at a
-- cracked wall. A bomb flower gives bombs again each time you come back with fewer than three.
local function playRules(now)
  local pos = player and player.position and player.position()
  if not pos then return end
  for _, t in ipairs(things) do
    if t.kind == "key" and not t.taken and flat(pos, t.pos) < 1.6 then
      t.taken = true
      carried.keys[t.level] = true
      takeAway(t)
      audio.event("item.pickup", { volume = 0.8 })
      khy.log("wfc: key " .. t.level .. " picked up")
    elseif t.kind == "bombs" and not t.taken and flat(pos, t.pos) < 1.6 then
      t.taken = true
      carried.bombs = math.min(BOMB_CARRY, carried.bombs + 2)
      takeAway(t)
      audio.event("item.pickup", { volume = 0.8 })
    elseif t.kind == "flower" and carried.bombs < FLOWER_BOMBS and flat(pos, t.pos) < 1.8 and now - (t.at or -10) > 1 then
      t.at = now
      carried.bombs = FLOWER_BOMBS
      audio.event("item.pickup", { volume = 0.6 })
    elseif t.kind == "door" and not t.opened and carried.keys[t.level] and flat(pos, t.pos) < C * 1.15 then
      openGate(t, "key " .. t.level)
    end
  end
  if controls.pressed("fire") and carried.bombs > 0 then
    local fwd = camera and camera.forward and camera.forward() or Vec(0, 0, -1)
    throwBomb(pos, Vec(fwd.x, 0, fwd.z), now)
  end
  for k = #fuses, 1, -1 do
    local f = fuses[k]
    if now - f.at > FUSE then
      table.remove(fuses, k)
      pcall(physics.remove, { f.body })
      gone[f.body] = true
      fx.play("explosion", f.pos)
      audio.event("explosion", { pos = f.pos, volume = 1.0 })
      breakable.blast(f.pos, 3, 400, 6)
      input.rumble(0.6, 0.5, 0.3)
      for _, g in ipairs(things) do
        if g.kind == "cracked" and not g.opened and flat(f.pos, g.pos) < C * 0.9 then openGate(g, "a bomb") end
      end
    end
  end
end

-- PLAY=1: the character walks the traced way by itself, through every key, bomb and gate in the
-- order the rule book found (a video of the proof that this dungeon can be finished).
local function autoplay(now, dt)
  if not plan or not plan.route or #plan.route == 0 or not cellCentre then return end
  local pos = player.position()
  if not pos then return end
  auto = auto or { k = 1, wait = 0, still = 0, from = pos, started = now }
  if auto.k > #plan.route then
    if not auto.done then
      auto.done = true
      player.steer(nil)
      khy.log(string.format("wfc: play reached the end of the traced way in %.1f s (keys picked: %d, bombs left %d)", now - auto.started,
        (function() local n = 0 for _ in pairs(carried.keys) do n = n + 1 end return n end)(), carried.bombs))
    end
    return
  end
  local cell = plan.route[auto.k]
  local gate = gateAt[cell[2] * 1000 + cell[1]]
  if gate and not gate.opened then
    -- Stand still in front of it: a door opens with its key; a cracked wall gets a bomb.
    if gate.kind == "cracked" and #fuses == 0 then throwBomb(pos, gate.pos - pos, now) end
    player.steer(Vec(gate.pos.x - pos.x, 0, gate.pos.z - pos.z):normalized() * 0.1)
    auto.wait = auto.wait + dt
    if auto.wait > 10 then khy.log("wfc: play waited 10 s at a closed " .. gate.kind) auto.wait = 0 auto.k = auto.k + 1 end
    return
  end
  auto.wait = 0
  local goal = cellCentre(cell[1], cell[2])
  local to = Vec(goal.x - pos.x, 0, goal.z - pos.z)
  auto.still = auto.still + dt
  if flat(pos, auto.from) > 0.3 then auto.still, auto.from = 0, pos end
  if to:length() < 1.0 or auto.still > 2.0 then
    if auto.still > 2.0 then khy.log(string.format("wfc: play stuck at cell %d,%d, on to the next", cell[1], cell[2])) end
    auto.k, auto.still = auto.k + 1, 0
  else
    player.steer(to:normalized())
  end
end

local function carriedText()
  local keys = {}
  for level in pairs(carried.keys) do keys[#keys + 1] = tostring(level) end
  table.sort(keys)
  if #things == 0 then return "" end
  return string.format(" - keys %s, bombs %d", #keys > 0 and table.concat(keys, " ") or "none", carried.bombs)
end

-- ------------------------------------------------------------------ controls
local function prompts()
  local list = {
    { "interact", "a new seed" },
    { "scene.next", scene == "town" and "build the dungeon" or "build the town block" },
    { "reset", "the same seed again" },
  }
  if state == "walking" then list[#list + 1] = { "use", "look from above" } end
  if state == "overview" then list[#list + 1] = { "use", "walk in it" } end
  if state == "walking" and carried.bombs > 0 then list[#list + 1] = { "fire", "throw a bomb" } end
  controls.prompts(list)
  local what = state == "generating" and "solving on a worker..." or (state == "filling" and string.format("placing %d / %d", shown, #queue) or "")
  controls.note(string.format("Wave Function Collapse: %s, seed %d %s%s", scene, seed, what, scene == "town" and "" or carriedText()))
end

local function showCeilings(on)
  for _, inst in ipairs(made.ceilings) do pcall(models.visible, inst, on) end
end

-- Bounce light: probes over the dungeon, relit every frame from what they saw once, so the
-- torches' light bounces off the walls. Baked once the ceilings are in (they hold the light in).
-- The bake is spread over frames (about 4 ms each); a test run with KHY_FIXED_DT bakes it in one
-- go, which shows as one very long frame.
local function bakeBounce()
  if baked then return end
  baked = true
  if scene ~= "town" and dungeonBox then
    local ok, why = probes.bake({ min = dungeonBox.min, max = dungeonBox.max, spacing = 2, rays = 128, bounces = 2, live = true, instant = true })
    if not ok then khy.log("wfc: bounce light: " .. tostring(why)) end
  else
    probes.clear()
  end
end

local function walk()
  camera.range(normalRange)
  if scene ~= "town" then mood.set("wfc_dungeon") end
  showCeilings(true)
  bakeBounce()
  camera.release(1.0)
  player.teleport(spawnAt)
  state = "walking"
end

-- BENCH=<n>: how long each scene takes to solve, over n seeds (the numbers in docs/WFC.md).
local function bench(n)
  for _, which in ipairs({ "dungeon", "town" }) do
    local w, h = sizeFor(which)
    local times, backs, failed = {}, 0, 0
    for k = 1, n do
      local r = wfc.solve(which == "town" and townSpec(w, h, k) or dungeonSpec(w, h, k))
      if r.ok then times[#times + 1] = r.ms backs = backs + r.backtracks else failed = failed + 1 end
    end
    table.sort(times)
    local sum = 0
    for _, t in ipairs(times) do sum = sum + t end
    if #times > 0 then
      khy.log(string.format("wfc bench: %s %dx%d, %d seeds: median %.2f ms, mean %.2f, 95%% %.2f, max %.2f; %.1f backtracks a seed; %d failed after their tries",
        which, w, h, n, times[(#times + 1) // 2], sum / #times, times[math.max(1, math.ceil(#times * 0.95))], times[#times], backs / #times, failed))
    end
  end
end

hook.Add("Init", "wfc.start", function()
  if BENCH > 0 then bench(BENCH) end
  generate()
end)

hook.Add("Think", "wfc.frame", function(dt)
  if #later1 > 0 then zone("crate", table.remove(later1, 1)) end
  if builder then
    profile.push("wfc lay out")
    local ok, err = coroutine.resume(builder)
    profile.pop()
    if not ok then
      khy.log("wfc: laying out failed: " .. tostring(err))
      builder, inBuild = nil, false
    elseif coroutine.status(builder) == "dead" then
      builder = nil
    end
  end
  if state == "filling" then
    local total = #queue
    local t = (khy.time() - fillStart) / math.max(0.1, FILL)
    local want = math.min(total, math.floor(t * total + 0.5))
    local before = shown
    -- At most PER_FRAME pieces a frame: the filling follows the clock, but a slow frame must not
    -- make the next one place twice as many (and be slow in turn).
    want = math.min(want, shown + PER_FRAME)
    if shown < want then
      profile.push("wfc place")
      while shown < want do
        shown = shown + 1
        local ok, err = pcall(queue[shown].fn)
        if not ok then
          khy.log("wfc: a piece failed: " .. tostring(err))
          failed = failed + 1
          firstFailure = firstFailure or tostring(err)
        end
      end
      profile.pop()
    end
    -- A soft knock as pieces land (Kees's own recordings, through the sound library).
    if shown > before and (shown // 12) ~= (before // 12) then
      audio.event(scene == "town" and "impact.wood" or "impact.stone", { volume = 0.25, category = "effects" })
      input.rumble(0.08, 0.04, 0.05)
    end
    if shown >= total then
      doneAt = khy.time()
      local cap = models.limit and models.limit() or 2000
      khy.log(string.format("wfc: %s placed: %d pieces, %d failed%s; %d models of %d this script may have", scene, total, failed,
        firstFailure and (" (first: " .. firstFailure .. ")") or "", #live(made.models), cap))
      if not WALK then zone("bake", bakeBounce) end -- staying above: bake now, without the ceilings
      if WALK then zone("walk", walk) else state = "overview" end
    end
  end
  if AUTO > 0 and (state == "overview" or state == "walking") and khy.time() - doneAt > AUTO then
    autoCount = autoCount + 1
    if autoCount % 2 == 0 then scene = scene == "town" and "dungeon" or "town" end
    seed = seed + 1
    zone("generate", generate)
  end
  if controls.pressed("interact") then
    seed = seed + 1
    store.save("wfc.seed", seed)
    zone("generate", generate)
  end
  if controls.pressed("reset") then zone("generate", generate) end
  if controls.pressed("scene.next") or controls.pressed("scene.prev") then
    scene = scene == "town" and "dungeon" or "town"
    zone("generate", generate)
  end
  if controls.pressed("use") then
    if state == "walking" then
      if scene ~= "town" then mood.set("wfc_dungeon_above") end
      showCeilings(false)
      holdOverview()
      state = "overview"
    elseif state == "overview" then walk() end
  end
  if state == "walking" and scene ~= "town" then
    if PLAY then autoplay(khy.time(), dt) end
    playRules(khy.time())
  end
  prompts()
  if HITCHES then
    -- The frame just ended, its slowest parts by that frame's own time (by the average, a part
    -- that is slow only now was missing from the list: the "no zone" frames of 162d), the
    -- script's own wfc zones among them, and the GPU's frame.
    local avg, _, last, gpu = profile.frame()
    if last and avg and last > 33 and last > avg * 2 then
      local parts = {}
      for _, m in ipairs(profile.modules(8, "last")) do
        if m.last >= 0.5 then parts[#parts + 1] = string.format("%s %.1f", m.name, m.last) end
      end
      local passes = {}
      for _, g in ipairs(profile.gpu(3)) do passes[#passes + 1] = string.format("%s %.1f", g.name, g.last) end
      khy.log(string.format("wfc hitch: %.1f ms (average %.1f) while %s: %s | gpu frame %s: %s", last, avg, state,
        #parts > 0 and table.concat(parts, ", ") or "no part over 0.5 ms", gpu and string.format("%.1f", gpu) or "?", table.concat(passes, ", ")))
    end
  end
end)

if #missing > 0 then
  khy.log(string.format("wfc: %d pieces not found (packs not installed?), plain blocks stand in: %s", #missing, table.concat(missing, ", ")))
end

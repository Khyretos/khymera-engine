-- dungeon.lua: the dungeon by torchlight (demos/dungeon_demo/README.md, task 133c).
--
-- A cellar corridor and a cave hall built from Synty's POLYGON_Dungeon pieces on a grid, in
-- near-total darkness (moods/dungeon.yaml). One torch burns on the wall at the start: take it
-- (interact), carry it through, light the wall torches and the brazier on the way. The torch's
-- light casts ray-traced shadows on a GPU with ray queries (light.point{rays = true}), shadow-map
-- shadows otherwise; the light it throws on the walls bounces (instant light probes); a little
-- haze glows round the flames and a ground mist lies in the hall.
--
-- Every piece is measured as it loads (models.bounds), so the grid fits the pack's own sizes.
-- Without the pack, plain blocks stand in and one line in the log says what is missing.
--
-- Options for tests and videos (developer builds, KHY_OPTION_<NAME>):
--   TOUR=1           walks the tour by itself: takes the torch, lights the lamps, crosses the hall
--   SHADOWS=rays|maps|off   the torch's shadows to start with (the scene buttons change them)
--   WALL_TURN=180    turns every wall piece round (if the pack's walls face the other way)
--   SCONCE_TURN=180  the same for the wall torches
--   HELD_TORCH=<piece>  carry another POLYGON_Dungeon piece as the torch (default: the wall torches' own)
--   FLAME=top        the flames on the torch heads' rims, 8 cm up, as before task 133k (default: in the head)
--   MIST=0           no mist in the hall (to weigh what it costs)
--   MIST=on          the mist although the setting is off (it is off by default since 14 Dec)
--   MIST=old         the mist before G178 (thin, lit once per ray: it carried the torches' light across the hall)
--   AT=hall          start in the hall with the torch and every light lit (one fixed view for costs)
--   LIT=1            the torch in hand and every light lit where you start, any LAYOUT (pictures of dark rooms)
--   CAM=<shot>       the camera follows one close shot all the time, with the tour too (task 133j):
--                    feet, hand (the held torch), side (him from the side at 3.5 m: a run's flame),
--                    gem, walltorch, walltorch_side, props
--   LAYOUT=wfc       the layout made by Wave Function Collapse instead of the drawn map (task 162);
--                    SEED=<n> for another one
--   LAYOUT=gen       the rule book's dungeon (task 210, `./khy gen dungeon`): TIER=easy|medium|hard|epic,
--                    PLAYERS=<n>, SEED=<n>; scripts/rule_book.lua plays its doors, bars, keys, seal,
--                    hidden walls, guard and noise
--   SPAR=1|auto      a sparring partner in the hall, swords drawn (scripts/sparring.lua, task 175):
--                    starts in the hall with every light lit and leaves the torch on the wall
--   CLOSE=1          AT=hall, then every close shot for 3 s, one after another; the log says the
--                    frames of each ("dungeon: close shot ..."), for KHY_SHOTS stills
--   COOP=2           a second player from the start (task 179; else a second controller pressing A
--                    joins during the game), SPLIT=stacked one view above the other (Coop.h)
--   NETLOG=1         online (task 181): each friend's body against where the network has them, once a
--                    second; the world's checksum every 5 s either way ("dungeon: online world ...")
--
-- Online (task 181, Online.h): Play > Host online on the title menu, or KHY_NET=host; a friend joins
-- from their title menu ("Join <name>") or with KHY_NET=join:ADDRESS. The host's world is the truth:
-- a joiner builds the host's layout and seed, sees the host's lamps, door, gems and torch, and asks
-- the host before lighting, opening, picking up or striking; the host's answer goes to everyone.

local rawOpt = khy.option or function() return nil end
-- Task 181: joined online, the host's world options win (WORLD_KEYS), so this screen builds the
-- host's dungeon: the same layout, seed and fight. Every other option stays this screen's own.
local WORLD_KEYS = { layout = true, seed = true, spar = true, foe = true, foe_build = true, tier = true, players = true, style = true, rusty = true }
local function opt(k)
  if WORLD_KEYS[k] and online then
    local has, v = online.option(k)
    if has then return v end
  end
  return rawOpt(k)
end
local spar = opt("spar") ~= nil and opt("spar") ~= "0" -- scripts/sparring.lua runs the fight (task 175)
mood.set("dungeon") -- moods/dungeon.yaml: no sky, no sun, a breath of fill
-- Saved while it runs, the script loads again: let go of what the last copy left on the C++ side
-- (the tour's walk, the torch in the hand; the bar is set again every frame).
if player then pcall(player.steer, nil) pcall(player.hold, nil) end
if coop then pcall(coop.onHeld, nil) pcall(coop.hold, nil) end -- task 179: the partner's torch
-- Task 207: walk up to a wall and the free hands go flat on it (both, or the left one while the torch is out).
if player and player.gestures then pcall(player.gestures, { wallPush = true }) end
if online and online.onHeld then pcall(online.onHeld, nil) end -- task 181b: the friends' torches
local M = audio and audio.materials() or {}
local PACK = "POLYGON_Dungeon"

-- The map, north (-z) at the top. # rock, . floor, S start, T the torch on the wall,
-- L a wall torch to light, F the brazier, P a pillar, R rocks (stalagmites, a stalactite over them),
-- G a glowing gem, O a second, smaller gem, K a skeleton against the wall, B bones, C a chest,
-- X crates that break, W a puddle, D a barred door across the corridor (task 181: opened by whoever
-- gets there first; online the host says who).
local MAP = {
  "###########",
  "#RR.L.L.RR#",
  "#O.P.G.P.R#",
  "#....F...K#",
  "#R.P...P.B#",
  "##RX...WR##",
  "#####L#####",
  "#####D#####",
  "#####L#####",
  "###XC.#####",
  "#####L#####",
  "#####S#####",
  "#####T#####",
  "###########",
}

-- LAYOUT=wfc (task 162): the same dungeon's letters, but the layout made by Wave Function
-- Collapse (wfc.*, docs/WFC.md) from corridor and room pieces, as the world builder demo
-- (demos/wfc_demo) does: every corridor and room reachable from the entrance at the bottom.
-- SEED=<n> picks another one; the same seed gives the same dungeon. Solved here at load, a few
-- milliseconds (a bigger one would go to wfc.start, on a worker).
if opt("layout") == "wfc" then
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
    grid[sy + 1][sx] = "T"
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
  local wseed = tonumber(opt("seed") or "") or 162
  for _ = 1, 8 do
    local r = wfc.solve(dungeonSpec(9, 6, wseed))
    if r.ok then
      r.seedUsed = wseed
      MAP = dungeonMap(r)
      khy.log(string.format("dungeon: layout by Wave Function Collapse, seed %d, %d x %d cells, %.2f ms, %d backtracks",
        wseed, #MAP[1], #MAP, r.ms, r.backtracks))
      break
    end
    wseed = wseed + 1
  end
end
-- LAYOUT=gen (task 210): the dungeon the rule book made (gen.run("dungeon", ...), the same as
-- `./khy gen dungeon --seed 42 --tier easy`), its letters turned into this map's: walls and floor,
-- S the entrance (the torch on the wall beside it), t wall torches, C chests, B the boss's brazier.
-- Everything the rule book adds (doors, bars, keys, the seal, hidden walls, the guard) is floor here;
-- scripts/rule_book.lua builds and plays those on the same cells.
if opt("layout") == "gen" then
  local r = gen.run("dungeon", { seed = tonumber(opt("seed") or "") or 42, tier = opt("tier") or "easy",
    players = tonumber(opt("players") or "") or 1, style = "cave", theme = "none", rusty = tonumber(opt("rusty") or "") })
  if r.ok then
    local rows = {}
    for y, row in ipairs(r.map) do
      local out = {}
      for x = 1, #row do
        local ch = row:sub(x, x)
        out[x] = (ch == "#" and "#") or (ch == "S" and "S") or (ch == "t" and "L") or (ch == "B" and "F") or "."
      end
      rows[y] = out
    end
    -- The torch to take: on a floor cell next to the entrance.
    for y, row in ipairs(rows) do
      for x = 1, #row do
        if row[x] == "S" then
          for _, d in ipairs({ { 0, 1 }, { 0, -1 }, { 1, 0 }, { -1, 0 } }) do
            local ry = rows[y + d[2]]
            if ry and ry[x + d[1]] == "." then ry[x + d[1]] = "T" break end
          end
        end
      end
    end
    MAP = {}
    for y, row in ipairs(rows) do MAP[y] = table.concat(row) end
    khy.log(string.format("dungeon: the rule book's dungeon, %s, seed %d, %d rooms, %d x %d cells, made in %.2f ms",
      opt("tier") or "easy", r.seed, #r.nodes, r.width, r.height, r.ms))
  else
    khy.log("dungeon: the rule book's dungeon failed: " .. tostring(r.error))
  end
end
local ROWS, COLS = #MAP, #MAP[1]
local function at(c, r)
  if r < 1 or r > ROWS or c < 1 or c > COLS then return "#" end
  return MAP[r]:sub(c, c)
end
local function open(c, r) return at(c, r) ~= "#" end

-- ------------------------------------------------------------------ pieces
local missing = {}
local function load(name)
  local id = models.load(PACK .. "/" .. name)
  if not id then missing[#missing + 1] = name end
  return id
end
local function loadAny(names)
  for _, n in ipairs(names) do
    local id = models.load(PACK .. "/" .. n)
    if id then return id end
  end
  missing[#missing + 1] = names[1]
  return nil
end
local function size(id)
  local lo, hi = models.bounds(id)
  return hi - lo, lo, hi
end

local P = {
  tile = load("SM_Env_Tiles_01"),
  wall = loadAny({ "SM_Env_Wall_01_DoubleSided", "SM_Env_Wall_01" }),
  ceiling = load("SM_Env_Ceiling_Stone_Flat_01"),
  pillar = load("SM_Env_Pillar_Square_01"),
  sconce = load("SM_Prop_Torch_Ornate_01"),
  torch = load("SM_Prop_TorchStick_01"),
  brazier = load("SM_Prop_Brazier_01"),
  gem = load("SM_Env_Gem_Large_01"),
  skeleton = load("SM_Prop_Skeleton_Slave_Wall_Sitting_01"),
  bones = load("SM_Env_BonePile_01"),
  chest = load("SM_Prop_Chest_01"),
  door = load("SM_Env_Door_Bars_01"), -- task 181
  stalagmites = {},
  stalactite = load("SM_Env_Stalactite_01"),
  chain = load("SM_Prop_Chain_01"),
}
for i = 1, 4 do P.stalagmites[#P.stalagmites + 1] = load("SM_Env_Stalagmite_0" .. i) end
local plain = P.tile == nil or P.wall == nil
-- The torch you take is the same model as the wall torches you light (round 4, task 133h: the
-- stick torch looked like a pole next to them). HELD_TORCH=<piece> tries another for a look check.
local heldName = opt("held_torch")
local ownTorch = (heldName and models.load(PACK .. "/" .. heldName)) or P.sconce or P.torch or models.load("torch") -- models/torch.obj: a plain one

-- The grid: one floor tile per cell, the walls' height for the ceiling.
local C, H = 4.0, 4.0
if P.tile then
  local s = size(P.tile)
  C = math.max(2.0, math.min(6.0, math.max(s.x, s.z)))
end
if P.wall then H = math.max(2.5, math.min(6.0, size(P.wall).y)) end
local WALL_TURN = tonumber(opt("wall_turn") or "") or 0
local SCONCE_TURN = tonumber(opt("sconce_turn") or "") or 0

local function centre(c, r) return Vec((c - (COLS + 1) / 2) * C, 0, (r - (ROWS + 1) / 2) * C) end

-- Places a model so its box's middle is at x, z and its bottom at y (whatever the piece's own
-- pivot), turned by yaw degrees and scaled per axis.
local function put(id, x, y, z, yaw, scale)
  if not id then return nil end
  scale = scale or Vec(1, 1, 1)
  local lo, hi = models.bounds(id)
  local cx, cz = (lo.x + hi.x) * 0.5 * scale.x, (lo.z + hi.z) * 0.5 * scale.z
  local r = math.rad(yaw or 0)
  local ox, oz = cx * math.cos(r) + cz * math.sin(r), -cx * math.sin(r) + cz * math.cos(r)
  return models.spawn(id, { pos = Vec(x - ox, y - lo.y * scale.y, z - oz), yaw = yaw or 0, scale = scale })
end

-- Where a point of the model (model space, e.g. models.centreAt) ends up once put() has placed it
-- with the same numbers.
local function placedAt(id, x, y, z, yaw, scale, q)
  scale = scale or Vec(1, 1, 1)
  local lo, hi = models.bounds(id)
  local r = math.rad(yaw or 0)
  local function turn(px, pz) return px * math.cos(r) + pz * math.sin(r), -px * math.sin(r) + pz * math.cos(r) end
  local ox, oz = turn((lo.x + hi.x) * 0.5 * scale.x, (lo.z + hi.z) * 0.5 * scale.z)
  local qx, qz = turn(q.x * scale.x, q.z * scale.z)
  return Vec(x - ox + qx, y - lo.y * scale.y + q.y * scale.y, z - oz + qz)
end

-- A torch's flame: in its head, the middle of the head's vertices (its top tenth), on the wall and in
-- the hand alike. Round 4 (task 133h) put it over the head's middle, not the box's (the bracket pulled
-- the box's middle off the torch); task 133k moved it down into the basket: on the rim and 8 cm up it
-- floated a head's width above the held torch. FLAME=top puts it back on the rim for a comparison.
local FLAME_ON_TOP = opt("flame") == "top"
local FLAME_LIFT = FLAME_ON_TOP and 0.08 or 0.03
local function flameOn(id, x, y, z, yaw)
  if not id then return Vec(x, y + 0.4, z) end
  local head = models.centreAt(id, 0.9, 1.0)
  local _, hi = models.bounds(id)
  local q = FLAME_ON_TOP and Vec(head.x, hi.y, head.z) or head
  return placedAt(id, x, y, z, yaw, nil, q) + Vec(0, FLAME_LIFT, 0)
end
-- The same for the torch in the hand, from player.held()/player.onHeld (top, head).
local function heldFlame(top, head) return (FLAME_ON_TOP and top or head) + Vec(0, FLAME_LIFT, 0) end

-- An invisible wall for the character, or a plain stone block when the pack is missing.
local stone = Vec(0.30, 0.28, 0.26)
local function solid(pos, sz, show, color)
  return physics.box { pos = pos, size = sz, static = true, material = M.Stone or 0, visible = show, color = color or stone }
end

-- The four sides: direction on the grid, the yaw that turns a wall along x to face it.
local SIDES = {
  { dc = 0, dr = -1, yaw = 0 },   -- north
  { dc = 0, dr = 1, yaw = 180 },  -- south
  { dc = -1, dr = 0, yaw = 90 },  -- west
  { dc = 1, dr = 0, yaw = 270 },  -- east
}

-- ------------------------------------------------------------------ the level
local W, D = COLS * C, ROWS * C
solid(Vec(0, -0.25, 0), Vec(W, 0.5, D), plain, Vec(0.22, 0.21, 0.2))
if plain then solid(Vec(0, H + 0.25, 0), Vec(W, 0.5, D), true) end

local wallSize = P.wall and size(P.wall) or nil
local wallAlongX = wallSize and wallSize.x >= wallSize.z
local wallLength = wallSize and math.max(wallSize.x, wallSize.z) or C
local wallThick = wallSize and math.min(wallSize.x, wallSize.z) or 0.3

-- The floor tiles are sunk so the face you walk on is at y = 0, where the collider's top is and where
-- every piece below stands (round 4, task 133h: the tiles stood on y = 0, their top a tile's thickness
-- higher, so feet, crates, the chest and the bones sank into them). walkTop is the middle height of
-- the tile's upward faces, so a pebble on it doesn't lift the floor.
local tileSink = 0
if P.tile then
  local lo = models.bounds(P.tile)
  tileSink = models.walkTop(P.tile) - lo.y
end

local spots = {} -- by letter: list of {c, r, pos}
for r = 1, ROWS do
  for c = 1, COLS do
    local ch = at(c, r)
    local p = centre(c, r)
    if ch == "#" then
      -- Rock next to the floor gets a collider (the pieces themselves are only drawn).
      local near = false
      for dr = -1, 1 do for dc = -1, 1 do if open(c + dc, r + dr) then near = true end end end
      if near then solid(Vec(p.x, H / 2, p.z), Vec(C, H, C), plain) end
    else
      spots[ch] = spots[ch] or {}
      table.insert(spots[ch], { c = c, r = r, pos = p })
      if P.tile then
        local s = size(P.tile)
        put(P.tile, p.x, -tileSink, p.z, 0, Vec(C / s.x, 1, C / s.z))
      end
      if P.ceiling then
        local s = size(P.ceiling)
        put(P.ceiling, p.x, H, p.z, 0, Vec(C / s.x, 1, C / s.z))
      end
      if P.wall then
        for _, side in ipairs(SIDES) do
          if not open(c + side.dc, r + side.dr) then
            -- On the cell's edge, its inner face on the line.
            local x = p.x + side.dc * (C / 2 + wallThick / 2)
            local z = p.z + side.dr * (C / 2 + wallThick / 2)
            local yaw = side.yaw + (wallAlongX and 0 or 90) + WALL_TURN
            local stretch = C / wallLength
            put(P.wall, x, 0, z, yaw, wallAlongX and Vec(stretch, H / wallSize.y, 1) or Vec(1, H / wallSize.y, stretch))
          end
        end
      end
    end
  end
end

-- The side of a cell its wall-mounted thing hangs on: the first wall in `order`.
local function wallSide(s, order)
  for _, i in ipairs(order) do
    local side = SIDES[i]
    if not open(s.c + side.dc, s.r + side.dr) then return side end
  end
  return SIDES[1]
end

-- ------------------------------------------------------------------ lights
-- Each light is made now and switched off, in this order: the torch first, then the brazier,
-- then the wall torches (the engine gives shadow maps to the first lit ones; pickShadows() below
-- moves the shadows to the lamps nearest you).
local TORCH_COLOUR = Vec(1.0, 0.55, 0.24)
-- At the flame; a half of it 1 m away, a tenth at 3 m, 3% at 6 m (inverse square).
local TORCH_BRIGHT, LAMP_BRIGHT, BRAZIER_BRIGHT = 12, 8, 16
local LAMP_REACH = 10
-- The torch burns the same on the wall and in your hand (round 4, task 133h: round 3 burned it at a
-- third on the wall, so taking it made everything brighter at once, which no torch does). The start
-- stays dark because you face away from it, into the dark (the darkness score's goal is 10 or less).
-- Every flame here fades with the square of the distance (inverseSquare), as real light does: it
-- lights what is near it and leaves the far end of the hall black.
local function lamp(pos, color, intensity, range, shadows, on, quiet)
  local h, why = light.point { pos = pos, color = color, intensity = intensity, range = range, shadows = shadows, inverseSquare = true }
  if not h then
    if not quiet then khy.log("dungeon: light: " .. tostring(why)) end
    return nil
  end
  if not on then light.set(h, { on = false }) end
  return h
end

-- Settings of the demo's own (Game tab), saved with the player's others.
settings.add { key = "dungeon.torch", kind = "slider", min = 0.25, max = 2.5, step = 0.25, default = 1, format = "%.2fx",
               label = "Torch brightness", hint = "How bright the torch you carry is." }
settings.add { key = "dungeon.reach", kind = "slider", min = 5, max = 16, step = 1, default = 10, format = "%.0f m",
               label = "Torch reach", hint = "How far the torch's light goes." }
settings.add { key = "dungeon.flicker", kind = "slider", min = 0, max = 2, step = 0.25, default = 1, format = "%.2fx",
               label = "Flame flicker", hint = "How much the flames flicker (0: a steady light)." }
-- Off by default (Kees 14 Dec 13:34 NL: of none / old / new mist, the dungeon looks best with none; mist belongs to a later cave
-- and dungeon ambience row). The mist code, MIST=old and the setting stay for that row.
settings.add { key = "dungeon.mist", kind = "toggle", default = false,
               label = "Mist in the hall", hint = "A low mist on the hall's floor that parts round you." }
settings.add { key = "dungeon.lampShadows", kind = "slider", min = 0, max = 3, step = 1, default = 2, format = "%.0f",
               label = "Wall torch shadows", hint = "How many of the lit wall torches nearest you cast shadows." }

local torch = {
  light = lamp(Vec(0, 1.5, 0), TORCH_COLOUR, TORCH_BRIGHT, 12, true),
  held = false, out = true, fx = nil, sound = nil, wallInst = nil, pos = nil,
}

local things = {} -- what interact can reach: {pos, kind, lit, light, fx, ...}

-- A wall torch's place on the wall of cell s: where the piece goes, its turn and its flame.
local SCONCE_HEIGHT, TAKE_HEIGHT = 2.0, 1.4 -- the one you take hangs within reach
-- How far out from the wall a wall torch's light hangs (m). At 5 cm the wall behind lay in grazing light and showed
-- as a dark square round the flame (203b); further out it gets a warm pool. 25 cm: Kees 7 Dec (G383), "like a real
-- torch". Editable in dungeon.lua's Inspector.
local function lightFromWall()
  return (tune and tune.number) and tune.number("dungeon.torchLight.fromWall", 0.25, 0, 1, "Wall torch light from the wall",
                                                 "How far out from the wall (m) a wall torch's light hangs: further lights the wall behind it.") or 0.25
end

local function onWall(id, s, side, h)
  local wx, wz = s.pos.x + side.dc * (C / 2 - 0.12), s.pos.z + side.dr * (C / 2 - 0.12)
  local yaw = side.yaw + SCONCE_TURN
  return wx, wz, yaw, flameOn(id, wx, h, wz, yaw)
end

-- The torch on the wall at T, behind you at the start: lit, the only light. The same piece as the
-- wall torches you light later.
do
  local s = spots.T[1]
  local side = wallSide(s, { 2, 3, 4, 1 })
  local wx, wz, yaw, flame = onWall(ownTorch, s, side, TAKE_HEIGHT)
  if ownTorch then torch.wallInst = put(ownTorch, wx, TAKE_HEIGHT, wz, yaw) end
  torch.pos = flame
  torch.wallOut = Vec(-side.dc, 0, -side.dr) -- out from its wall, for its light while it hangs there
  -- Reached from a step in front of it.
  table.insert(things, { pos = Vec(wx - side.dc * 0.9, 0, wz - side.dr * 0.9), kind = "torch" })
end

local brazier
do
  local s = spots.F[1]
  if P.brazier then put(P.brazier, s.pos.x, 0, s.pos.z, 0) else
    -- Without the pack (Windows list E, 49e3e11e1: "a black box behind the torch"): a 0.8 m cube of
    -- near-black stone, its sides edge-on to the fire's light 0.6 m over it. Now a brazier's shape: a
    -- foot, a slim column and an iron bowl whose sides lean out and up, toward the fire's light.
    local x, z = s.pos.x, s.pos.z
    solid(Vec(x, 0.04, z), Vec(0.5, 0.08, 0.5), true, Vec(0.36, 0.33, 0.30))
    solid(Vec(x, 0.32, z), Vec(0.2, 0.5, 0.2), true, Vec(0.36, 0.33, 0.30))
    local bowl = {}
    for i = 0, 7 do
      local a = math.rad(i * 45 + 22.5)
      bowl[#bowl + 1] = Vec(math.cos(a) * 0.17, 0, math.sin(a) * 0.17)
      bowl[#bowl + 1] = Vec(math.cos(a) * 0.4, 0.23, math.sin(a) * 0.4)
    end
    physics.hull { pos = Vec(x, 0.57, z), points = bowl, static = true, material = M.Stone or 0, color = Vec(0.26, 0.22, 0.19) }
  end
  local top = P.brazier and size(P.brazier).y or 0.8
  -- The brazier is solid (its own collider; the model is only drawn).
  if P.brazier then local sz = size(P.brazier) solid(Vec(s.pos.x, sz.y / 2, s.pos.z), Vec(sz.x * 0.8, sz.y, sz.z * 0.8), false) end
  brazier = { pos = Vec(s.pos.x, 0, s.pos.z), flame = Vec(s.pos.x, top + 0.1, s.pos.z), kind = "brazier", lit = false }
  brazier.light = lamp(Vec(s.pos.x, top + 0.6, s.pos.z), Vec(1.0, 0.5, 0.2), BRAZIER_BRIGHT, 14, true)
  table.insert(things, brazier)
end

-- Wall torches: alternate sides along the corridor, the wall behind them in the hall.
for i, s in ipairs(spots.L) do
  local side = wallSide(s, (s.r % 2 == 0) and { 4, 3, 1, 2 } or { 3, 4, 1, 2 })
  local wx, wz, yaw, flame = onWall(P.sconce, s, side, SCONCE_HEIGHT)
  if P.sconce then put(P.sconce, wx, SCONCE_HEIGHT, wz, yaw) end
  local t = { pos = Vec(wx - side.dc * 0.6, 0, wz - side.dr * 0.6), flame = flame, kind = "lamp", lit = false, phase = i * 1.7 }
  -- The light a little above the flame and out from the wall, as the carried torch's.
  t.wallOut = Vec(-side.dc, 0, -side.dr)
  t.lampAt = flame + Vec(0, 0.12, 0) + t.wallOut * lightFromWall() -- kept: a friend's torch may borrow its light until it is lit (friendLamp)
  t.light = lamp(t.lampAt, Vec(1.0, 0.58, 0.26), LAMP_BRIGHT, LAMP_REACH, false)
  -- Soot above every wall torch: centuries of it.
  decal.place("scorch", Vec(side.dc ~= 0 and wx or flame.x, flame.y + 0.45, side.dr ~= 0 and wz or flame.z),
              { normal = Vec(-side.dc, 0, -side.dr), size = 1.1, opacity = 0.7 })
  table.insert(things, t)
end

-- ------------------------------------------------------------------ props
local function each(ch, fn) for _, s in ipairs(spots[ch] or {}) do fn(s) end end
local seed = 7
local function rnd() seed = (seed * 1103515245 + 12345) % 2147483648 return seed / 2147483648 end

each("P", function(s)
  if P.pillar then
    local sz = size(P.pillar)
    put(P.pillar, s.pos.x, 0, s.pos.z, 0, Vec(1, H / sz.y, 1))
    solid(Vec(s.pos.x, H / 2, s.pos.z), Vec(sz.x, H, sz.z), false)
  else
    solid(Vec(s.pos.x, H / 2, s.pos.z), Vec(0.9, H, 0.9), true)
  end
end)
each("R", function(s)
  local n = #P.stalagmites
  for k = 1, 3 do
    local id = n > 0 and P.stalagmites[1 + math.floor(rnd() * n)] or nil
    local x, z = s.pos.x + (rnd() - 0.5) * C * 0.6, s.pos.z + (rnd() - 0.5) * C * 0.6
    if id then
      put(id, x, 0, z, rnd() * 360)
      local sz = size(id)
      solid(Vec(x, sz.y / 2, z), Vec(sz.x * 0.6, sz.y, sz.z * 0.6), false)
    else
      solid(Vec(x, 0.6, z), Vec(0.6, 1.2, 0.6), true)
    end
    if k == 1 and P.stalactite then put(P.stalactite, x, H - size(P.stalactite).y, z, rnd() * 360) end
  end
end)
-- The gems (round 4, task 133h: the gem glowed one flat colour all over, so in the dark only its
-- outline showed). Now it glows faintly through its own texture, in its own colours, and a small
-- blue light beside it, not inside it, lights its facets from one side so its shape reads.
local glows = {}
local GEM_GLOW = Vec(0.25, 0.4, 0.45)
local function gem(s, yaw, scale, bright)
  local inst = put(P.gem, s.pos.x, 0, s.pos.z, yaw, Vec(scale, scale, scale))
  if inst then models.glow(inst, "", GEM_GLOW, true) end
  local hgt = P.gem and size(P.gem).y * scale or 0.6
  -- Toward the hall's middle (where you look at it from), above its top.
  local toMid = Vec(-s.pos.x, 0, -s.pos.z)
  toMid = toMid:length() > 0.01 and toMid:normalized() or Vec(0, 0, 1)
  table.insert(glows, lamp(s.pos + Vec(0, hgt * 1.1 + 0.2, 0) + toMid * 0.6, Vec(0.3, 0.9, 1.0), bright, 3, false, true))
end
each("G", function(s) gem(s, 30, 1, 0.8) end)
-- Round 3 (task 133g): this was Synty's glowing orb. Its glow lit the whole model, a wispy shell
-- round the ball too, which showed as a flat pale purple blob at the hall's edge. A second, smaller
-- gem stands there now, the same faint blue as the first.
each("O", function(s) gem(s, 110, 0.6, 0.5) end)
each("K", function(s)
  local side = wallSide(s, { 4, 3, 1, 2 })
  put(P.skeleton, s.pos.x + side.dc * (C / 2 - 0.5), 0, s.pos.z + side.dr * (C / 2 - 0.5), side.yaw + 180)
  if P.chain then put(P.chain, s.pos.x + side.dc * (C / 2 - 0.2), H - size(P.chain).y, s.pos.z + side.dr * (C / 2 - 0.2), side.yaw) end
end)
each("B", function(s) put(P.bones, s.pos.x, 0, s.pos.z, 40) end)
each("C", function(s)
  put(P.chest, s.pos.x, 0, s.pos.z, 90)
  if P.chest then local sz = size(P.chest) solid(Vec(s.pos.x, sz.y / 2, s.pos.z), Vec(sz.x, sz.y, sz.z), false) end
end)
-- Crates that break when you strike them (fire), splinters and all.
local crates = {}
each("X", function(s)
  for k = 0, 2 do
    local id = breakable.box { pos = Vec(s.pos.x + (k - 1) * 0.85, 0.4 + (k == 1 and 0.8 or 0), s.pos.z), size = Vec(0.8, 0.8, 0.8),
                               material = "wood", arm = 1.5, seed = k + s.c * 10 + s.r }
    if id then table.insert(crates, id) end
  end
end)
each("W", function(s)
  decal.place("puddle", s.pos + Vec(0, 0.02, 0), { normal = Vec(0, 1, 0), size = C * 0.6, roughness = 0.05 })
end)

-- Task 181: something for friends to share. A barred door across the corridor (interact opens it;
-- it slides up into the ceiling) and two small gems to find, one on the chest, one among the bones
-- (walk over one to pick it up). Online the host decides who got there first; nothing here needs two.
local doors, shards = {}, {}
each("D", function(s)
  local acrossX = open(s.c - 1, s.r) and open(s.c + 1, s.r) -- the corridor runs along x: the door spans z
  local yaw = acrossX and 90 or 0
  local d = { key = "door" .. (#doors + 1), pos = s.pos, opened = false, rise = 0 }
  if P.door then
    local sz = size(P.door)
    local k = C / math.max(0.5, math.max(sz.x, sz.z))
    d.inst = put(P.door, s.pos.x, 0, s.pos.z, yaw, Vec(k, H / math.max(0.5, sz.y), k))
    if d.inst then d.base, d.yaw, d.scale = models.position(d.inst), yaw, Vec(k, H / math.max(0.5, sz.y), k) end
  end
  d.body = solid(Vec(s.pos.x, H / 2, s.pos.z), acrossX and Vec(0.4, H, C) or Vec(C, H, 0.4), P.door == nil, Vec(0.22, 0.2, 0.18))
  table.insert(doors, d)
end)
local SHARD_GLOW = Vec(0.35, 0.75, 0.9)
local function shard(pos)
  local g = { key = "gem" .. (#shards + 1), pos = pos, by = nil }
  g.inst = put(P.gem, pos.x, pos.y, pos.z, 20 + #shards * 70, Vec(0.16, 0.16, 0.16))
  if g.inst then models.glow(g.inst, "", SHARD_GLOW, true) end
  g.light = lamp(pos + Vec(0, 0.35, 0), Vec(0.3, 0.8, 1.0), 0.6, 2.5, false, true)
  table.insert(shards, g)
end
each("C", function(s) shard(Vec(s.pos.x, (P.chest and size(P.chest).y or 0.6) + 0.02, s.pos.z)) end)
each("B", function(s) shard(Vec(s.pos.x - C * 0.3, 0.02, s.pos.z + C * 0.25)) end)

if #missing > 0 then
  khy.log(string.format("dungeon: %d %s pieces missing (%s), plain blocks stand in: %s", #missing, PACK,
    plain and "pack not installed?" or "some", table.concat(missing, ", ")))
end
if P.tile then
  khy.log(string.format("dungeon: floor: tiles sunk %.3f m, their walking face at 0 (the box's top %.3f m above it)",
    tileSink, size(P.tile).y - tileSink))
end
if ownTorch then
  local lo, hi = models.bounds(ownTorch)
  local head = models.centreAt(ownTorch, 0.9, 1.0)
  khy.log(string.format("dungeon: torch: %.2f m tall, head %.3f, %.3f m off the box's middle",
    hi.y - lo.y, head.x - (lo.x + hi.x) * 0.5, head.z - (lo.z + hi.z) * 0.5))
end
khy.log(string.format("dungeon: built %d x %d cells of %.2f m, walls %.2f m high%s", COLS, ROWS, C, H, plain and " (plain blocks)" or ""))

-- ------------------------------------------------------------------ sound, air and bounce light
local hallMin, hallMax = Vec(math.huge, 0, math.huge), Vec(-math.huge, H, -math.huge)
for r = 1, 6 do for c = 1, COLS do if open(c, r) then
  local p = centre(c, r)
  hallMin = Vec(math.min(hallMin.x, p.x - C / 2), 0, math.min(hallMin.z, p.z - C / 2))
  hallMax = Vec(math.max(hallMax.x, p.x + C / 2), H, math.max(hallMax.z, p.z + C / 2))
end end end
audio.reverbZone { pos = Vec(0, H / 2, 0), size = Vec(W, H, D), preset = "cave", fade = 2 }
audio.reverbZone { pos = (hallMin + hallMax) * 0.5, size = hallMax - hallMin, preset = "cathedral", fade = 3, priority = 1 }
local ambience = audio.event("ambience.cave_drips", { loop = true, volume = 0.6, category = "ambience", fade = 2 })
local music = audio.event("music.dungeon", { loop = true, volume = 0.35, category = "music", fade = 4 })
if not ambience then khy.log("dungeon: no cave sound in the sound library (tools/sounds/map_sounds.py)") end
if not music then khy.log("dungeon: no dungeon music in the sound library (tools/sounds/map_sounds.py)") end

-- Light probes over the whole dungeon, relit every frame from what they saw once (instant
-- bounce): the torch's light bounces off the walls as you walk.
probes.visibility(true)
local ok, why = probes.bake { min = Vec(-W / 2 + 0.3, 0.3, -D / 2 + 0.3), max = Vec(W / 2 - 0.3, H - 0.3, D / 2 - 0.3),
                              spacing = math.max(1.5, C / 2), rays = 128, bounces = 2, live = true, instant = true }
if not ok then khy.log("dungeon: bounce light: " .. tostring(why)) end

-- MIST=0 leaves it off whatever the setting says (to weigh its GPU cost, task 133h).
local mistOff = opt("mist") == "0"
-- MIST=on (the r2 mist) or MIST=old: mist whatever the setting says, now that it is off by default (pictures for the later row)
local mistForced = opt("mist") == "on" or opt("mist") == "old"
local function mistWanted() return (mistForced or settings.get("dungeon.mist")) and not mistOff end
local function applyMist()
  if mistWanted() then
    if opt("mist") == "old" then
      mist.set { thickness = 0.3, density = 0.35, coverage = 0.5, drift = 0.05, base = 0, lampsAlong = false, lampGlow = 1 }
    else
      -- G178 (Kees 14 Dec: the mist made the light reach farther, the room looked less mysterious than without it): a thick
      -- knee-high bank (0.55 m, 1.4 per metre: about three quarters gone in one metre of it) that swallows the far floor
      -- and the feet of the far walls, lit by the torches only where it is (lampsAlong): a tight glow round each flame.
      -- r2 (PC 5d4b9a34d: brighter than no mist, a tan haze): lampsAlong also means the mist has no light of its own, it only
      -- hides; a flame lights the mist within 1.5 m of it. room_air.lua sets each room's height and density.
      mist.set { thickness = 0.55, density = 1.2, coverage = 0.8, drift = 0.05, base = 0, lampsAlong = true, lampGlow = 0.6, lampReach = 1.5 }
    end
  else
    mist.off()
  end
end
applyMist()

-- ------------------------------------------------------------------ shadows
-- rays: the torch's shadows traced (a GPU with ray queries); maps: its shadow map; off: none.
local MODES = { "rays", "maps", "off" }
local LABEL = { rays = "shadows: ray-traced", maps = "shadows: shadow map", off = "shadows: off" }
local info = rays.info()
local hasRays = info.rayQuery and not info.software -- the torch's rays need ray query
local mode = opt("shadows") or (hasRays and "rays" or "maps")
if not LABEL[mode] then mode = "rays" end
local function applyShadows()
  if mode == "rays" and rays.shadows() == "off" then rays.shadows("khy") end
  if torch.light then light.set(torch.light, { shadows = mode ~= "off", rays = mode == "rays" }) end
  if brazier.light then light.set(brazier.light, { shadows = mode ~= "off" }) end
end
applyShadows()

-- ------------------------------------------------------------------ the torch and the flames
local function flicker(t, phase)
  local f = settings.get("dungeon.flicker")
  local n = math.sin(t * 7.3 + phase) * 0.5 + math.sin(t * 13.1 + phase * 2.1) * 0.3 + math.sin(t * 23.7 + phase * 0.7) * 0.2
  return 1 + 0.14 * f * n
end

local function takeTorch()
  if torch.held or not ownTorch then return end
  local held, reason = player.hold(ownTorch, { grip = 0.3 })
  if not held then
    khy.log("dungeon: the torch: " .. tostring(reason) .. "; it follows you instead")
  end
  if torch.wallInst then models.remove(torch.wallInst) torch.wallInst = nil end
  torch.held, torch.out = true, true
  for i, t in ipairs(things) do if t.kind == "torch" then table.remove(things, i) break end end
  audio.event("cloth.rustle", { pos = torch.pos, volume = 0.6 })
  input.rumble(0.2, 0.1, 0.15)
end

local function stow(out)
  if not torch.held then return end
  torch.out = out
  player.hold(out and ownTorch or nil, { grip = 0.3 })
  audio.event(out and "fire.ignite" or "cloth.rustle", { pos = torch.pos, volume = 0.7 })
end

local function lightUp(t)
  if t.lit then return end
  t.lit = true
  -- Its light lent to a friend's torch (friendLamp, task 181b): made again now it burns.
  if t.wallOut and t.flame then
    t.lampAt = t.flame + Vec(0, 0.12, 0) + t.wallOut * lightFromWall()
    if t.light then light.move(t.light, t.lampAt) end
  end
  if not t.light and t.lampAt then t.light = lamp(t.lampAt, Vec(1.0, 0.58, 0.26), LAMP_BRIGHT, LAMP_REACH, false) end
  t.fx = fx.start(t.kind == "brazier" and "campfire" or "torch", t.flame)
  if t.light then light.set(t.light, { on = true }) end
  if not audio.event("fire.ignite", { pos = t.flame, volume = 0.9 }) then
    audio.event("fire.torch", { pos = t.flame, volume = 0.9 }) -- no ignite recording: a burst of the crackle
  end
  t.sound = audio.event("fire.torch", { pos = t.flame, loop = true, volume = t.kind == "brazier" and 0.8 or 0.45, near = 1, range = 14 })
  input.rumble(0.35, 0.2, 0.2)
  store.add("dungeon.lit", 1)
end

local started = khy.time()
local best = store.load("dungeon.best", 0)
local function litCount()
  local n, all = 0, 0
  for _, t in ipairs(things) do if t.kind ~= "torch" then all = all + 1 if t.lit then n = n + 1 end end end
  return n, all
end

-- Strike with the torch: what is in front of you breaks (the crates), sparks fly.
local function strike(pos, facing)
  local hit = pos + facing * 0.9 + Vec(0, 0.9, 0)
  fx.play("sparks", hit, { normal = facing * -1 })
  local broken = breakable.blast(hit, 1.2, 800, 3)
  if broken > 0 then
    audio.event("break.wood", { pos = hit, intensity = 0.7 })
    input.rumble(0.6, 0.4, 0.25)
    camera.shake(0.15, 0.2)
  else
    audio.event("impact.stone", { pos = hit, volume = 0.5 })
  end
  return broken
end

local function reset()
  for _, t in ipairs(things) do
    if t.lit then
      t.lit = false
      if t.fx then fx.stop(t.fx) t.fx = nil end
      if t.sound then audio.stop(t.sound, 0.5) t.sound = nil end
      if t.light then light.set(t.light, { on = false }) end
    end
  end
  started = khy.time()
  player.teleport(spots.S[1].pos + Vec(0, 0.1, 0))
end

-- ------------------------------------------------------------------ the tour (TOUR=1)
-- The tour walks along the map's cells, never straight through rock (round 2 walked at the side
-- room's crates through the corridor wall and stared at it for 20 s). Cells with something solid
-- in the middle (brazier, pillar, chest, crates, rocks, gem) are walked round, or passed at the
-- side when there is no other way (the chest in front of the side room).
local BUSY = { F = true, P = true, C = true, X = true, R = true, G = true, O = true }
local function cellOf(p)
  return math.floor(p.x / C + (COLS + 1) / 2 + 0.5), math.floor(p.z / C + (ROWS + 1) / 2 + 0.5)
end
local function route(from, to)
  local fc, fr = cellOf(from)
  local tc, tr = cellOf(to)
  local key = function(c, r) return r * 100 + c end
  local cost, prev, done = { [key(fc, fr)] = 0 }, {}, {}
  while true do -- Dijkstra over at most 154 cells: a busy cell costs 20 to cross, a free one 1
    local low, bc, br = math.huge, nil, nil
    for k, v in pairs(cost) do
      if not done[k] and v < low then low, bc, br = v, k % 100, k // 100 end
    end
    if not bc or (bc == tc and br == tr) then break end
    done[key(bc, br)] = true
    for _, side in ipairs(SIDES) do
      local nc, nr = bc + side.dc, br + side.dr
      if open(nc, nr) then
        local step = (BUSY[at(nc, nr)] and not (nc == tc and nr == tr)) and 20 or 1
        local k = key(nc, nr)
        if not cost[k] or low + step < cost[k] then cost[k], prev[k] = low + step, key(bc, br) end
      end
    end
  end
  local cells = {}
  local k = key(tc, tr)
  if not cost[k] then return { to } end -- no way there: straight at it (the stuck check moves on)
  while k ~= key(fc, fr) do table.insert(cells, 1, k) k = prev[k] end
  local points = {}
  for i = 1, #cells - 1 do -- the cells between, through their middles, a busy one at its side
    local c, r = cells[i] % 100, cells[i] // 100
    local p = centre(c, r)
    if BUSY[at(c, r)] then
      local alongX = cells[i + 1] // 100 == r -- passing along x: step aside in z, toward where it goes
      local toward = alongX and (to.z - p.z) or (to.x - p.x)
      local off = (toward > 0 and 1 or -1) * C * 0.35
      p = alongX and (p + Vec(0, 0, off)) or (p + Vec(off, 0, 0))
    end
    table.insert(points, p)
  end
  table.insert(points, to)
  return points
end
local tour = nil
if opt("tour") == "1" then
  local function walk(p) return { walk = p } end
  local function stand(s) return { wait = s } end
  tour = { i = 1, t = 0 }
  -- The opening (round 4, Kees): he stands looking into the dark, the torch on the wall behind him;
  -- turns round, takes it, turns back and walks in, lighting the torches on the way.
  local steps = { stand(3) }
  for _, t in ipairs(things) do
    if t.kind == "torch" then
      table.insert(steps, { face = t.pos + (t.pos - spots.S[1].pos), time = 1.4 })
      table.insert(steps, walk(t.pos))
    end
  end
  table.insert(steps, { act = "interact" })
  table.insert(steps, stand(1.2))
  table.insert(steps, { face = spots.S[1].pos + Vec(0, 0, -C), time = 1.4 })
  local lamps = {}
  for _, t in ipairs(things) do if t.kind == "lamp" then table.insert(lamps, t) end end
  table.sort(lamps, function(a, b) return a.pos.z > b.pos.z end) -- the corridor first, southern end to north
  for _, t in ipairs(lamps) do
    if t.pos.z > hallMax.z then
      table.insert(steps, walk(t.pos))
      table.insert(steps, { act = "interact" })
      table.insert(steps, stand(0.8))
    end
  end
  local mid = (hallMin + hallMax) * 0.5
  table.insert(steps, walk(Vec(mid.x, 0, hallMax.z - C * 0.5)))
  table.insert(steps, walk(brazier.pos + Vec(0, 0, 1.4)))
  table.insert(steps, { act = "interact" })
  table.insert(steps, stand(2))
  table.insert(steps, { act = "fire" })
  for _, t in ipairs(lamps) do
    if t.pos.z <= hallMax.z then
      table.insert(steps, walk(t.pos))
      table.insert(steps, { act = "interact" })
      table.insert(steps, stand(0.8))
    end
  end
  for _, s in ipairs(spots.R or {}) do
    if s.r <= 6 and s.c > COLS / 2 then table.insert(steps, walk(s.pos + Vec(-C * 0.6, 0, 0))) break end
  end
  each("X", function(s)
    table.insert(steps, walk(s.pos + Vec(0, 0, -1.4)))
    table.insert(steps, { face = s.pos }) -- turn to the crates, then strike
    table.insert(steps, { act = "fire" })
    table.insert(steps, stand(1.5))
  end)
  table.insert(steps, walk(Vec(mid.x, 0, mid.z + C)))
  table.insert(steps, stand(3))
  tour.steps = steps
end

-- ------------------------------------------------------------------ close shots (CAM, CLOSE)
-- Task 133j: the close-ups of feet, props, gem and torches could only be taken with the free
-- camera by hand. Each shot here is where the camera stands and what it looks at, worked out every
-- frame (so feet, hand and side follow him while he walks).
local function across(facing) return Vec(-facing.z, 0, facing.x) end -- his right
local firstLamp = nil
for _, t in ipairs(things) do
  if t.kind == "lamp" and t.pos.z <= hallMax.z and not firstLamp then firstLamp = t end
end
local propsSaid = false
local shotLamp = nil -- the props shot's fill light (closeShot)
local function lampShot(t, side)
  if not t then return nil end
  local out = Vec(t.pos.x - t.flame.x, 0, t.pos.z - t.flame.z) -- from the wall into the room
  out = out:length() > 0.01 and out:normalized() or Vec(0, 0, 1)
  local look = t.flame - Vec(0, 0.15, 0)
  if side then return look + out * 0.35 + across(out) * 1.1 + Vec(0, 0.05, 0), look end
  return look + out * 1.2 + Vec(0, 0.1, 0), look
end
local function spotShot(ch, dist, height)
  local s = spots[ch] and spots[ch][1]
  if not s then return nil end
  local toMid = Vec(-s.pos.x, 0, -s.pos.z)
  toMid = toMid:length() > 0.01 and toMid:normalized() or Vec(0, 0, 1)
  return s.pos + toMid * dist + Vec(0, height, 0), s.pos + Vec(0, height * 0.5, 0)
end
local SHOTS = {
  feet = function(pos, facing) return pos + across(facing) * 1.4 + facing * 0.2 + Vec(0, 0.12, 0), pos + Vec(0, 0.08, 0) end,
  hand = function(pos, facing)
    local top = player.held() or (pos + Vec(0, 1.5, 0))
    return top + across(facing) * 0.75 + facing * 0.55 + Vec(0, 0.05, 0), top - Vec(0, 0.22, 0)
  end,
  side = function(pos, facing) return pos + across(facing) * 3.5 + Vec(0, 1.3, 0), pos + Vec(0, 1.1, 0) end,
  gem = function() return spotShot("G", 2.0, 0.9) end,
  walltorch = function() return lampShot(firstLamp, false) end,
  walltorch_side = function() return lampShot(firstLamp, true) end,
  -- Task 133k: the props nearest the torch, from the torch's side. The bones (B) lie in the hall's
  -- far corner, 16 m from every flame: with light falling off as the square of the distance their
  -- close shot was fully black.
  props = function()
    local best, bestD = nil, math.huge
    for _, ch in ipairs({ "B", "X", "K", "C" }) do
      for _, s in ipairs(spots[ch] or {}) do
        local d = (s.pos - torch.pos):length()
        if d < bestD then best, bestD = s, d end
      end
    end
    if not best then return nil end
    local toLight = Vec(torch.pos.x - best.pos.x, 0, torch.pos.z - best.pos.z)
    toLight = toLight:length() > 0.01 and toLight:normalized() or Vec(0, 0, 1)
    if not propsSaid then
      propsSaid = true
      khy.log(string.format("dungeon: props shot: the %s at %.1f m from the torch's flame", at(best.c, best.r), bestD))
    end
    -- Out of the pile (crates stand up to a metre round their spot; at 1.5 m the camera was inside
    -- one), a little above, looking down at where they meet the floor.
    local back = math.max(2.2, math.min(3.0, bestD * 0.6))
    return best.pos + toLight * back + across(toLight) * 0.4 + Vec(0, 0.9, 0), best.pos + Vec(0, 0.2, 0)
  end,
}
local CLOSE_ORDER = { "feet", "props", "gem", "walltorch", "walltorch_side", "hand" }
local CLOSE_SECONDS = 3
local camShot = opt("cam")
if camShot and not SHOTS[camShot] then
  khy.log("dungeon: CAM=" .. camShot .. " is not a close shot (feet, hand, side, gem, walltorch, walltorch_side, props)")
  camShot = nil
end
local closeRun = opt("close") == "1" and { frame = 0, i = 0 } or nil
local function closeShot(pos, facing)
  local name = camShot
  if closeRun then
    closeRun.frame = closeRun.frame + 1
    -- The first second settles (bounce light, mist); then a shot every CLOSE_SECONDS.
    local f0 = 60
    local i = closeRun.frame > f0 and math.floor((closeRun.frame - f0 - 1) / (CLOSE_SECONDS * 60)) + 1 or 0
    if i ~= closeRun.i then
      closeRun.i = i
      if CLOSE_ORDER[i] then
        local from = f0 + (i - 1) * CLOSE_SECONDS * 60 + 1
        khy.log(string.format("dungeon: close shot %s: script frames %d-%d, still at %d", CLOSE_ORDER[i], from,
          from + CLOSE_SECONDS * 60 - 1, from + CLOSE_SECONDS * 60 - 30))
      elseif i > #CLOSE_ORDER then
        khy.log("dungeon: close shots done")
      end
    end
    name = CLOSE_ORDER[i]
  end
  -- Task 133k: the props shot carries its own small lamp (a photographer's fill, no shadows): no
  -- prop stands near a flame (the nearest crates are 8 m from the torch), and with light falling off
  -- as the square of the distance they were black. Only while that shot is on.
  local wantLamp = name == "props"
  if shotLamp and not wantLamp then light.set(shotLamp, { on = false }) end
  if not name then
    if closeRun and closeRun.held then camera.release(0) closeRun.held = false end
    return
  end
  local eye, look = SHOTS[name](pos, facing)
  if eye then
    camera.hold(eye, look, { fov = 50, blend = 0 })
    if closeRun then closeRun.held = true end
    if wantLamp then
      shotLamp = shotLamp or lamp(eye, Vec(1.0, 0.75, 0.5), 6, 7, false, true)
      if shotLamp then
        light.set(shotLamp, { on = true })
        light.move(shotLamp, eye + Vec(0, 0.4, 0))
      end
    end
  end
end

-- ------------------------------------------------------------------ online (task 181)
-- Online.h carries the players; this is the world. The host's word is the truth: a joiner builds
-- the host's dungeon (online.adopt: layout, seed, the fight), is sent what has happened so far
-- (dg.world), asks the host before lighting a lamp, opening the door, picking up a gem or striking
-- (dg.ask), and does it when the host says so (dg.ev, to everyone, in order). The crates break
-- along the host's cuts (online.replicateCrates). Every 5 s, and when the world changes, both
-- screens log the same checksum of it.
for i, t in ipairs(things) do t.key = t.kind .. i end -- stable names, before anything is taken
local byKey = {}
for _, t in ipairs(things) do byKey[t.key] = t end
for _, d in ipairs(doors) do byKey[d.key] = d end
for _, g in ipairs(shards) do byKey[g.key] = g end
local net_ = net -- nil in a build without networking
local NW = { v = 0, torchBy = nil, joined = false, helloAt = -10, logAt = 0, lastSum = nil, wallFlame = nil }
local function role()
  if not online then return "offline", false end
  return online.state()
end
local function isClient() return (role()) == "client" end
local function isHost() return (role()) == "host" end
local function myId(slot) return online and online.playerId(slot or 0) or 0 end
local function v3(p) return { p.x, p.y, p.z } end
local function fromV3(t) return type(t) == "table" and Vec(tonumber(t[1]) or 0, tonumber(t[2]) or 0, tonumber(t[3]) or 0) or nil end
local function send(name, data) if net_ and net_.send then net_.send(name, data) end end
if online then
  online.setWorld { layout = opt("layout") or "", seed = opt("seed") or "", spar = opt("spar") or "", foe = opt("foe") or "", foe_build = opt("foe_build") or "", tier = opt("tier") or "", players = opt("players") or "", style = opt("style") or "" }
  if #crates > 0 then online.replicateCrates(crates) end
end

local function openDoor(d)
  if d.opened then return end
  d.opened = true
  if d.body then pcall(physics.remove, { d.body }) d.body = nil end
  if not audio.event("door.open", { pos = d.pos, volume = 0.9 }) then audio.event("impact.metal", { pos = d.pos + Vec(0, 1, 0), volume = 0.7 }) end
  input.rumble(0.3, 0.2, 0.2)
end
local function takeShard(g, by)
  if g.by then return end
  g.by = by
  if g.inst then models.remove(g.inst) g.inst = nil end
  if g.light then light.set(g.light, { on = false }) end
  audio.event("item.pickup", { pos = g.pos, volume = 0.8 })
end
local function shardsFound()
  local n = 0
  for _, g in ipairs(shards) do if g.by then n = n + 1 end end
  return n
end
-- The wall's torch is gone (someone took it): the model, and on a joiner's screen the flame that
-- stood in for the host's.
local function wallTorchGone()
  if torch.wallInst then models.remove(torch.wallInst) torch.wallInst = nil end
  for i, t in ipairs(things) do if t.kind == "torch" then table.remove(things, i) break end end
  if NW.wallFlame then
    if NW.wallFlame.light then light.set(NW.wallFlame.light, { on = false }) end
    if NW.wallFlame.fx then fx.stop(NW.wallFlame.fx) end
    NW.wallFlame = nil
  end
end

-- What a world event does, the same on every screen. `by` is the player who did it.
local function apply(what, key, by, data)
  local t = key and byKey[key]
  if what == "light" and t and not t.lit then lightUp(t)
  elseif what == "door" and t and not t.opened then openDoor(t)
  elseif what == "gem" and t and not t.by then takeShard(t, by)
  elseif what == "torch" then
    NW.torchBy = by
    if by == myId() and not torch.held then takeTorch() else wallTorchGone() end
  elseif what == "smash" and data then
    local spot = fromV3(data.at)
    if spot then
      audio.event("break.wood", { pos = spot, intensity = 0.7 })
      fx.play("sparks", spot, { normal = Vec(0, 1, 0) })
    end
  elseif what == "reset" then
    for _, x in ipairs(things) do
      if x.lit then
        x.lit = false
        if x.fx then fx.stop(x.fx) x.fx = nil end
        if x.sound then audio.stop(x.sound, 0.5) x.sound = nil end
        if x.light then light.set(x.light, { on = false }) end
      end
    end
    started = khy.time()
  else
    return false
  end
  return true
end

-- Where a player is (this screen's, or a friend's as drawn here), for the host's reach checks.
local function wherePlayer(id)
  if id == myId() then return player.position() end
  if coop and coop.players() > 1 and id == myId(1) then return coop.position() end
  for _, r in ipairs(online and online.remotes() or {}) do if r.id == id then return r.pos end end
  return nil
end
local REACH = { light = 3.2, door = C * 1.4, gem = 2.2, torch = 3.2 }
local function allowed(what, key, by)
  if what == "strike" then return true end
  local t = key and byKey[key]
  if what ~= "torch" and not t then return false end
  if what == "light" and t.lit then return false end
  if what == "door" and t.opened then return false end
  if what == "gem" and t.by then return false end
  if what == "torch" and NW.torchBy then return false end
  local where = wherePlayer(by)
  local thing = what == "torch" and spots.T[1].pos or t.pos
  if not where then return false end
  return (Vec(where.x, 0, where.z) - Vec(thing.x, 0, thing.z)):length() <= (REACH[what] or 3)
end

-- This screen wants something done (a player here, slot 0 or 1). Alone or hosting: done now (and
-- told to everyone). Joined: asked of the host.
local function want(what, key, slot, data)
  local by = myId(slot)
  if isClient() then
    local d = data or {}
    d.what, d.key, d.by = what, key, by
    send("dg.ask", d)
    -- Sparks at once on your own screen; what breaks is the host's answer.
    if what == "strike" then fx.play("sparks", fromV3(d.pos) + fromV3(d.facing) * 0.9 + Vec(0, 0.9, 0), { normal = fromV3(d.facing) * -1 }) end
    return false
  end
  if what == "strike" then
    local hit = strike(fromV3(data.pos), fromV3(data.facing))
    data.hitAt = data.hitAt or v3(fromV3(data.pos) + fromV3(data.facing) * 0.9 + Vec(0, 0.9, 0))
    if hit > 0 and isHost() then NW.v = NW.v + 1 send("dg.ev", { what = "smash", by = by, v = NW.v, at = data.hitAt }) end
    return true
  end
  if not allowed(what, key, by) then return false end
  apply(what, key, by, data)
  if isHost() then
    NW.v = NW.v + 1
    send("dg.ev", { what = what, key = key, by = by, v = NW.v })
  end
  return true
end

-- The world so far, for a joiner (and the options to build it from).
local function worldNow()
  local lit, open_, gems = {}, {}, {}
  for _, t in ipairs(things) do if t.lit then lit[#lit + 1] = t.key end end
  for _, d in ipairs(doors) do if d.opened then open_[#open_ + 1] = d.key end end
  for _, g in ipairs(shards) do if g.by then gems[g.key] = g.by end end
  return { opts = { layout = opt("layout") or "", seed = opt("seed") or "", spar = opt("spar") or "", foe = opt("foe") or "", foe_build = opt("foe_build") or "", tier = opt("tier") or "", players = opt("players") or "", style = opt("style") or "" },
           lit = lit, doors = open_, gems = gems, torch = NW.torchBy or -1, v = NW.v }
end

-- The checksum both screens log: the layout, which lamps burn, the door, who has which gem, who
-- took the wall's torch, which crates are broken.
local function worldSum()
  local parts = { tostring(opt("layout") or "drawn"), tostring(opt("seed") or "") }
  for _, t in ipairs(things) do if t.kind ~= "torch" then parts[#parts + 1] = t.key .. (t.lit and "+" or "-") end end
  for _, d in ipairs(doors) do parts[#parts + 1] = d.key .. (d.opened and "+" or "-") end
  for _, g in ipairs(shards) do parts[#parts + 1] = g.key .. ":" .. tostring(g.by or "-") end
  parts[#parts + 1] = "torch:" .. tostring(NW.torchBy or "-")
  for i, id in ipairs(crates) do parts[#parts + 1] = "crate" .. i .. (breakable.broken(id) and "+" or "-") end
  local text = table.concat(parts, " ")
  local h = 2166136261
  for i = 1, #text do h = ((h ~ text:byte(i)) * 16777619) & 0xffffffff end
  return h, text
end

hook.Add("NetMessage", "dungeon.online", function(name, data, from)
  if type(data) ~= "table" then return end
  if name == "dg.hello" and isHost() then
    send("dg.world", worldNow())
  elseif name == "dg.world" and isClient() then
    if online.adopt(data.opts or {}, spar or (data.opts and data.opts.spar or "") ~= "") then
      khy.log("dungeon: online: the host's dungeon differs from this one: building theirs")
      return -- the scripts load again; they say hello again then
    end
    local first = not NW.joined
    NW.joined = true
    -- Sparring: in the hall beside the host's fight (the host started there; you'd be behind the door).
    if spar and first then
      local mid = (hallMin + hallMax) * 0.5
      player.teleport(Vec(mid.x + 1.6, 0.1, hallMax.z - C * 0.5))
      online.stepAside(0)
    elseif first then
      -- Task 181b: at the start of the host's dungeon. A joiner that built the host's layout (wfc,
      -- another seed) still stood where its own start was (Init runs once, not on the reload),
      -- 12 m off in the wfc run, perhaps inside the rock. Beside anyone already standing there.
      player.teleport(spots.S[1].pos + Vec(0, 0.1, 0))
      online.stepAside(0)
      if coop and coop.players() > 1 then
        coop.teleport(spots.S[1].pos + Vec(0, 0.1, 1.2))
        online.stepAside(1)
      end
    end
    for _, k in ipairs(data.lit or {}) do apply("light", k) end
    for _, k in ipairs(data.doors or {}) do apply("door", k) end
    for k, by in pairs(data.gems or {}) do apply("gem", k, by) end
    if (data.torch or -1) >= 0 then apply("torch", nil, data.torch) end
    NW.v = math.max(NW.v, tonumber(data.v) or 0)
    if first then khy.log(string.format("dungeon: online: joined the host's world v%d (checksum %08x)", NW.v, (worldSum()))) end
  elseif name == "dg.ask" and isHost() then
    local by = tonumber(data.by) or from
    if data.what == "strike" then
      -- Their strike lands where their body is on the host's screen (no further than 2 m from it).
      local body, pos = wherePlayer(by), fromV3(data.pos)
      local f = fromV3(data.facing)
      if body and pos and f and (pos - body):length() < 2 and f:length() > 0.5 then
        data.pos = v3(body)
        data.hitAt = v3(body + f * 0.9 + Vec(0, 0.9, 0))
        want("strike", nil, nil, data)
      end
      return
    end
    -- Not the host's own slot numbers: the asker's id was checked against where they stand.
    if allowed(data.what, data.key, by) then
      apply(data.what, data.key, by, data)
      NW.v = NW.v + 1
      send("dg.ev", { what = data.what, key = data.key, by = by, v = NW.v })
    end
  elseif name == "dg.ev" and isClient() then
    apply(data.what, data.key, data.by, data)
    NW.v = math.max(NW.v, tonumber(data.v) or 0)
  end
end)

-- Every frame online: say hello until the host's world came, tell Online.h what you hold, draw the
-- friends' torches, log the checksum.
local remoteFlames = {} -- id -> {light, fx, sound, spot, handFrame}
-- Task 181b: a friend's torch always gets its light. The engine has 14 lights with shadows for the
-- scripts and the dungeon fills them with its lamps (the wfc layout has more lamps than that), so the
-- friend's light could not be made at all: "light MISSING", their torch burned but lit nothing. It
-- borrows the light of the unlit wall torch farthest from it (that lamp makes its light again when
-- it is lit); with none to borrow, a light without shadows (those are many).
local function friendLamp(spot)
  local h = lamp(spot, TORCH_COLOUR, TORCH_BRIGHT, 12, mode ~= "off", true, true)
  if h then return h, true end
  local far, farD = nil, -1
  for _, t in ipairs(things) do
    if t.kind == "lamp" and t.light and not t.lit and t.lampAt then
      local d = (t.lampAt - spot):length()
      if d > farD then far, farD = t, d end
    end
  end
  if far then
    light.remove(far.light)
    far.light = nil
    h = lamp(spot, TORCH_COLOUR, TORCH_BRIGHT, 12, mode ~= "off", true, true)
    if h then khy.log(string.format("dungeon: online: a friend's torch borrows the light of the unlit wall torch %.0f m away (every light with shadows is in use)", farD)) return h, true end
  end
  khy.log("dungeon: online: every light with shadows is in use: a friend's torch lights without shadows")
  return lamp(spot, TORCH_COLOUR, TORCH_BRIGHT, 12, false, true), false
end
-- A friend's flame goes out: its light is given back (not just switched off: it holds one of the 14).
local function dropRemoteFlame(f)
  if f.light then light.remove(f.light) f.light = nil end
  if f.fx then fx.stop(f.fx) f.fx = nil end
  if f.sound then audio.stop(f.sound, 0.3) f.sound = nil end
end
local onlineFrames = 0 -- onlineFrame calls: a flame the hand placed last frame is on the hand (frames, not seconds: slow PCs)
-- Task 181b: a friend's flame goes onto their torch right after their body put the torch in the hand
-- this frame (online.onHeld, as player.onHeld does for yours). Placed from the Think hook it sat where
-- the hand was a frame before (or above the head, before the body held anything): on the host's
-- screen the friend's torch burned beside the torch, or not on it at all.
local function placeRemoteFlame(f, spot)
  f.spot = spot
  if f.light then light.move(f.light, spot + Vec(0, 0.12, 0)) end
  if f.fx then fx.move(f.fx, spot) end
  if f.sound then audio.move(f.sound, spot) end
end
if online and online.onHeld then
  online.onHeld(function(id, top, head)
    local f = remoteFlames[id]
    if not f then return end
    f.handFrame = onlineFrames
    placeRemoteFlame(f, heldFlame(top, head))
  end)
end
local function onlineFrame(_, now)
  onlineFrames = onlineFrames + 1
  local r, on = role()
  if not on then
    if NW.joined then NW.joined = false end
    for id, f in pairs(remoteFlames) do
      dropRemoteFlame(f)
      remoteFlames[id] = nil
    end
    return
  end
  if r == "client" and not NW.joined and now - NW.helloAt > 2 and myId() ~= 0 then
    NW.helloAt = now
    send("dg.hello", {})
  end
  -- A joiner's own torch, from the start (the wall's is the host's to take), and a flame on the
  -- wall's torch for as long as the host hasn't taken it.
  if r == "client" and NW.joined and not torch.held and not spar and ownTorch then
    local wallAt = torch.pos
    player.hold(ownTorch, { grip = 0.3 }) -- the wall's model stays until the host takes it (dg.ev "torch")
    torch.held, torch.out = true, true
    for i, t in ipairs(things) do if t.kind == "torch" then table.remove(things, i) break end end
    khy.log("dungeon: online: a torch of your own (the wall's is the host's)")
    if not NW.torchBy then
      NW.wallFlame = { light = lamp(wallAt + Vec(0, 0.12, 0), TORCH_COLOUR, TORCH_BRIGHT, 12, false, true), fx = fx.start("torch", wallAt) }
    end
  end
  if not spar then online.setHeld(torch.held and 1 or 0, (torch.held and torch.out) and 1 or 0) end
  if coop and coop.players() > 1 then online.setHeld(1, 1, 1) end
  -- Friends' torches: in their body's hand here, lit like yours (shadow maps: their rays would cost).
  local seen = {}
  for _, p in ipairs(online.remotes()) do
    if p.character == "dungeon" then
      seen[p.id] = true
      local f = remoteFlames[p.id]
      local burning = p.held == 1 and (p.flags & 1) == 1
      if p.held == 1 and ownTorch then online.hold(p.id, burning and ownTorch or nil, { grip = 0.3 }) end
      if burning then
        -- In the hand (online.onHeld puts it there each frame); without a hand to hold it (no
        -- animated body), at the shoulder like yours.
        local spot = (p.top and p.head) and heldFlame(p.top, p.head) or (p.pos + Vec(0, 1.7, 0) + p.facing * 0.3)
        if not f then
          local h, shadowed = friendLamp(spot)
          f = { light = h, shadowed = shadowed, fx = fx.start("torch", spot),
                sound = audio.event("fire.torch", { pos = spot, loop = true, volume = 0.5, near = 1, range = 12 }) }
          remoteFlames[p.id] = f
          khy.log(string.format("dungeon: online: %s carries a torch (flame %s, light %s)", p.name, f.fx and "on" or "MISSING", f.light and "on" or "MISSING"))
        end
        if f.light then
          light.set(f.light, { on = true, intensity = TORCH_BRIGHT * settings.get("dungeon.torch") * flicker(now, 2.1 + p.id), range = settings.get("dungeon.reach"), shadows = f.shadowed and mode ~= "off", rays = false })
        end
        if not f.fx and now >= (f.fxAgain or 0) then f.fxAgain = now + 1 f.fx = fx.start("torch", spot) end -- not lit (the pool was full): try again
        local onHand = f.handFrame and onlineFrames - f.handFrame <= 2
        if not onHand then placeRemoteFlame(f, spot) end
        if opt("netlog") == "1" and now >= (f.logAt or 0) then
          f.logAt = now + 1
          local o = f.spot - p.pos
          khy.log(string.format("dungeon: online: %s's torch flame %.2f m up, %.2f m in front of their feet (%s)", p.name,
            o.y, o:dot(p.facing), onHand and "on their torch, placed by the hand" or "no hand: at the shoulder"))
        end
      elseif f then
        dropRemoteFlame(f)
        remoteFlames[p.id] = nil
      end
      if mistWanted() then mist.push(p.pos + Vec(0, 0.4, 0), 0.5, p.facing * 1.2) end
    end
  end
  for id, f in pairs(remoteFlames) do
    if not seen[id] then
      dropRemoteFlame(f)
      remoteFlames[id] = nil
    end
  end
  if now >= NW.logAt then
    NW.logAt = now + 5
    local h, text = worldSum()
    if h ~= NW.lastSum or opt("netlog") == "1" then
      NW.lastSum = h
      khy.log(string.format("dungeon: online world v%d checksum %08x (%s, %s): %s", NW.v, h, r, (r == "host" or NW.joined) and "in sync" or "joining", text))
    end
  end
end

-- The door rising and the gems underfoot: every screen, every frame (a gem goes to whoever the host
-- says reached it first).
local function doorsAndGems(dt, pos, slot)
  for _, d in ipairs(doors) do
    if d.opened and d.inst and d.base and d.rise < H then
      d.rise = math.min(H - 0.3, d.rise + dt * 1.6)
      models.move(d.inst, d.base + Vec(0, d.rise, 0), d.yaw, d.scale)
      if d.rise >= H - 0.3 then d.rise = H end
    end
  end
  for _, g in ipairs(shards) do
    if not g.by and not g.asked and (Vec(pos.x, 0, pos.z) - Vec(g.pos.x, 0, g.pos.z)):length() < 1.0 then
      if not want("gem", g.key, slot) then g.asked = khy.time() end
    end
    if g.asked and khy.time() - g.asked > 2 then g.asked = nil end -- the host didn't give it: ask again when back on it
  end
end
-- The door nearest you, within reach and still shut.
local function doorNear(pos)
  for _, d in ipairs(doors) do
    if not d.opened and (Vec(pos.x, 0, pos.z) - Vec(d.pos.x, 0, d.pos.z)):length() < C * 1.2 then return d end
  end
  return nil
end

-- ------------------------------------------------------------------ every frame
local nearestThing = nil
local nextShadowPick = 0
-- Task 207: an action that looks real: the hand goes out to the thing first, and the deed is done when it gets there
-- (the torch taken off the wall in the hand, a lamp lit flame to flame).
local pendingAct = nil -- { at, latest, what, key, target, closest, dist, why }
local REACH_SECONDS = 0.45
-- 207 round 2 (Windows fe29952fc: the torch went from the wall into the hand in one frame while the hand was still ~40 cm
-- under the stick): the deed waits for the hand as drawn (player.hand), not for the clock. Done when the hand is within
-- REACH_NEAR of the spot, or once it starts back after getting as near as it gets (within REACH_CLOSE), or at
-- REACH_GIVE_UP; the log says which, and how far the hand was.
local REACH_NEAR = 0.08 -- m
local REACH_CLOSE = 0.25 -- m
local REACH_GIVE_UP = 1.2 -- s after the reach starts
local HELD_FLAME_ABOVE_HAND = 0.42 -- m from the hand on the held torch to its flame (grip 0.3 of the wall torch piece)
local function reachThen(what, key, handAt, now)
  if player.reach then player.reach(handAt, { hand = "right", hold = 0.35, ease = REACH_SECONDS }) end
  pendingAct = { at = now + REACH_SECONDS, latest = now + REACH_GIVE_UP, started = now, what = what, key = key, target = handAt,
    closest = math.huge }
end
-- Whether the hand has got to the spot of a pending take or light (see REACH_NEAR).
local function handThere(p, now)
  local h = player.hand and player.hand("right") or nil
  if not h then -- no drawn body: the old timing
    p.why = "no hand drawn"
    return now >= p.at
  end
  local d = (h - p.target):length()
  p.dist = d
  if d <= REACH_NEAR then p.why = "the hand is there" return true end
  if now >= p.at and p.closest <= REACH_CLOSE and d > p.closest + 0.02 then p.why = "as near as the hand gets" return true end
  p.closest = math.min(p.closest, d)
  if now >= p.latest then p.why = "gave up waiting for the hand" return true end
  return false
end
local reported = false

-- Task 207: what you can do here is shown on the thing itself ("E TAKE" on the torch: the pickup callout,
-- docs/CALLOUT.md), not in the help bar; the bar keeps it only when the game has no callout module.
local function worldPrompt(key, at, name, label)
  if not (callout and callout.show) then return false end
  return callout.show(key, { pos = at, name = name, label = label, input = "interact" }) and true or false
end

local function prompts(pos)
  local list = {}
  local door = pos and doorNear(pos)
  if door then
    if not worldPrompt("dungeon.door", door.pos + Vec(0, 1.2, 0), "Barred door", "Open") then table.insert(list, { "interact", "open the door" }) end
  elseif nearestThing then
    local what = nearestThing.kind == "torch" and "take the torch" or (nearestThing.kind == "brazier" and "light the brazier" or "light the torch")
    if nearestThing.kind == "torch" or (torch.held and torch.out) then
      local name = nearestThing.kind == "torch" and "Torch" or (nearestThing.kind == "brazier" and "Brazier" or "Wall torch")
      local at = nearestThing.kind == "torch" and torch.pos or (nearestThing.flame or nearestThing.pos)
      if not worldPrompt("dungeon.thing", at, name, nearestThing.kind == "torch" and "Take" or "Light") then table.insert(list, { "interact", what }) end
    end
  end
  if torch.held then
    table.insert(list, { "use", torch.out and "put the torch away" or "take the torch out" })
    table.insert(list, { "fire", "strike" })
  end
  table.insert(list, { "scene.next", LABEL[mode] })
  table.insert(list, { "reset", "start again" })
  controls.prompts(list)
  local n, all = litCount()
  local note = string.format("Lights lit: %d of %d", n, all)
  if #shards > 0 then note = note .. string.format("  ·  gems: %d of %d", shardsFound(), #shards) end
  if best > 0 then note = note .. string.format("  ·  best: all in %.0f s", best) end
  local r, on = role()
  if on then
    local others = 0
    for _, p in ipairs(online.remotes()) do if p.character == "dungeon" then others = others + 1 end end
    note = note .. string.format("  ·  online (%s): %d with you", r == "host" and "hosting" or "joined", others)
  end
  if not torch.held then note = "Find the torch on the wall behind you.  ·  " .. note end
  controls.note(note)
end

-- The wall torches nearest you cast shadows (as many as the setting says).
local function pickShadows(pos)
  local lit = {}
  for _, t in ipairs(things) do
    if t.kind == "lamp" and t.lit and t.light then table.insert(lit, t) end
  end
  table.sort(lit, function(a, b) return (a.flame - pos):length() < (b.flame - pos):length() end)
  local n = mode == "off" and 0 or settings.get("dungeon.lampShadows")
  for i, t in ipairs(lit) do light.set(t.light, { shadows = i <= n }) end
end

-- Task 133k: the flame, its light and its crackle go onto the held torch right after the body has
-- put the torch in the hand this frame. Set from the Think hook they lagged a frame behind it (a
-- run's step, the rise when taken out).
if player.onHeld then
  player.onHeld(function(top, head)
    if not (torch.held and torch.out) then return end
    torch.pos = heldFlame(top, head)
    if torch.fx then fx.move(torch.fx, torch.pos) end
    if torch.light then light.move(torch.light, torch.pos + Vec(0, 0.12, 0) + (torch.jitter or Vec(0, 0, 0))) end
    if torch.sound then audio.move(torch.sound, torch.pos) end
  end)
end

hook.Add("Init", "dungeon.start", function()
  player.teleport(spots.S[1].pos + Vec(0, 0.1, 0))
  store.add("dungeon.visits", 1)
  -- AT=hall: start in the hall, the torch in hand and every light lit, looking north: one fixed
  -- view to weigh costs against each other (task 133h); not with the tour.
  if (opt("at") == "hall" or closeRun or spar) and not tour then
    local mid = (hallMin + hallMax) * 0.5
    -- (Sparring too: the partner stands 1.7 m north of you, the brazier 6 m beyond it.)
    player.teleport(Vec(mid.x, 0.1, hallMax.z - C * 0.5))
    if not spar then takeTorch() NW.torchBy = myId() end -- sparring: the weapon goes in the hand instead
    for _, t in ipairs(things) do if t.kind ~= "torch" then lightUp(t) end end
  end
  -- LIT=1: the torch in hand and every light lit, where you start, with any layout (row 178's AIR_SHOW room tour of the
  -- rule book's dungeon: its rooms are dark until someone lights them, so the mist could not be seen, PC 322e12fe7).
  if opt("lit") == "1" and opt("at") ~= "hall" and not closeRun and not spar and not tour then
    takeTorch() NW.torchBy = myId()
    for _, t in ipairs(things) do if t.kind ~= "torch" then lightUp(t) end end
  end
end)

-- The camera fade (G117, 203b): the corridors are a cell wide, so turning round at the start swung the camera into
-- the rock and the picture went black. What is between the camera and you turns see-through instead (a blend, no
-- pattern); the camera only stops at the ground. Editable in dungeon.lua's Inspector; KHY_OPTION_CAMERA_FADE=0: off.
local FADE = rawOpt("camera_fade") ~= "0"
local fadeSet = nil
local function applyCameraFade()
  if not (FADE and player and player.cameraFade and tune and tune.number) then return end
  local amount = tune.number("dungeon.cameraFade.amount", 0.8, 0, 1, "Camera fade amount",
                             "How see-through the rock between the camera and you gets: 0 solid .. 1 gone.")
  local width = tune.number("dungeon.cameraFade.width", 2.4, 0.3, 6, "Camera fade width",
                            "How wide (m, at you) the area between the camera and you is that fades.")
  local key = string.format("%.3f %.3f", amount, width)
  if key ~= fadeSet then
    fadeSet = key
    player.cameraFade(true, amount, width)
  end
end
applyCameraFade()
hook.Add("Think", "dungeon.cameraFade", applyCameraFade)

hook.Add("Settings", "dungeon.settings", function(key)
  if key == "" or key == "dungeon.mist" then applyMist() end
  if key == "" or key == "dungeon.lampShadows" then nextShadowPick = 0 end
end)

hook.Add("Think", "dungeon.frame", function(dt)
  local now = khy.time()
  local pos = player.position()
  local facing = player.facing()

  -- What you can reach.
  nearestThing = nil
  local bestD = 2.5
  for _, t in ipairs(things) do
    local d = (Vec(t.pos.x, 0, t.pos.z) - Vec(pos.x, 0, pos.z)):length()
    if d < bestD and not t.lit then bestD, nearestThing = d, t end
  end

  -- The tour presses the buttons by itself.
  local act = nil
  if tour and tour.steps[tour.i] then
    local s = tour.steps[tour.i]
    tour.t = tour.t + dt
    if s.walk then
      if not tour.route then
        tour.route, tour.leg = route(pos, s.walk), 1
        tour.still, tour.from = 0, pos
      end
      local goal = tour.route[tour.leg]
      local last = tour.leg == #tour.route
      local to = Vec(goal.x - pos.x, 0, goal.z - pos.z)
      -- Stuck (something in the way): on after 1.5 s, not 20 s facing a wall.
      tour.still = tour.still + dt
      if (Vec(pos.x, 0, pos.z) - Vec(tour.from.x, 0, tour.from.z)):length() > 0.3 then tour.still, tour.from = 0, pos end
      local stuck = tour.still > 1.5
      if stuck then khy.log(string.format("dungeon: tour stuck at %.1f, %.1f (%.1f s), on to the next step", pos.x, pos.z, now)) end
      if to:length() < (last and 0.7 or 1.2) and not last then
        tour.leg = tour.leg + 1
      elseif (last and to:length() < 0.7) or stuck then
        player.steer(nil)
        tour.i, tour.t, tour.route = tour.i + 1, 0, nil
      else
        -- upTo: the leg ends at its point, so the test-run spawn guard looks only that far (a corner short of a wall is no
        -- fault: Windows exit 3, "faces a wall 5.7 m ahead", 13 Dec).
        player.steer(to:normalized(), { upTo = to:length() })
      end
    elseif s.wait then
      if tour.t >= s.wait then tour.i, tour.t = tour.i + 1, 0 end
    elseif s.face then
      -- A slow step towards it turns the character round.
      player.steer(Vec(s.face.x - pos.x, 0, s.face.z - pos.z):normalized() * 0.15, { upTo = 0 }) -- a turn on the spot, no run
      if tour.t >= (s.time or 0.6) then
        player.steer(nil)
        tour.i, tour.t = tour.i + 1, 0
      end
    else
      act = s.act
      tour.i, tour.t = tour.i + 1, 0
      khy.log(string.format("dungeon: tour %s at %.1f s", act, now))
    end
  elseif tour then
    player.steer(nil)
    if not tour.finished then
      tour.finished = true
      khy.log(string.format("dungeon: tour done at %.1f s", now))
    end
  end

  -- Task 207: a take or a light waiting for the hand to get there.
  if pendingAct and handThere(pendingAct, now) then
    local p = pendingAct
    pendingAct = nil
    khy.log(string.format("dungeon: %s done %.2f s after the reach, the hand %s (%s)", p.what, now - p.started,
      p.dist and string.format("%.0f cm from the spot", p.dist * 100) or "not drawn", p.why or "?"))
    want(p.what, p.key, 0)
    if p.what == "light" then
      local n, all = litCount()
      if n == all then
        local took = now - started
        if best == 0 or took < best then best = took store.save("dungeon.best", took) end
      end
    end
  end

  -- Task 181: the door, when it is nearer than the lamp you could light (or there is none); the
  -- tour opens it on its way through.
  local door = doorNear(pos)
  if door and tour and act == nil then act = "interact" end
  local doorFirst = door and (not nearestThing or (Vec(door.pos.x, 0, door.pos.z) - Vec(pos.x, 0, pos.z)):length() <
    (Vec(nearestThing.pos.x, 0, nearestThing.pos.z) - Vec(pos.x, 0, pos.z)):length())
  if (controls.pressed("interact") or act == "interact") and doorFirst then
    -- Task 207: a palm on the door as it gives.
    local toDoor = Vec(door.pos.x - pos.x, 0, door.pos.z - pos.z)
    if player.reach and toDoor:length() > 0.05 then player.reach(door.pos + Vec(0, 1.25, 0), { hand = "left", hold = 0.4, palm = toDoor:normalized() }) end
    want("door", door.key, 0)
  elseif (controls.pressed("interact") or act == "interact") and not pendingAct then
    if nearestThing and nearestThing.kind == "torch" then
      -- Task 207: the hand goes to the torch's stick on the wall, and takes it there.
      reachThen("torch", nil, torch.pos - Vec(0, 0.35, 0), now)
    elseif nearestThing and torch.held and torch.out then
      -- Task 207: flame to flame: the torch in your hand is held to the wall torch's head (or the brazier's bowl),
      -- and it catches when they meet. The hand goes under the flame by about the torch's length above the grip.
      local flame = nearestThing.flame or nearestThing.pos
      local back = Vec(pos.x - flame.x, 0, pos.z - flame.z)
      back = back:length() > 0.01 and back:normalized() or Vec(0, 0, 0)
      reachThen("light", nearestThing.key, flame - Vec(0, HELD_FLAME_ABOVE_HAND, 0) + back * 0.12, now)
    end
  end
  if controls.pressed("use") and torch.held then stow(not torch.out) end
  if (controls.pressed("fire") or act == "fire") and torch.held and torch.out and not spar then want("strike", nil, 0, { pos = v3(pos), facing = v3(facing) }) end
  if controls.pressed("scene.next") or controls.pressed("scene.prev") then
    local i = 1
    for k, m in ipairs(MODES) do if m == mode then i = k end end
    local back = controls.pressed("scene.prev")
    repeat -- without ray query "rays" is skipped, either way round
      i = back and (i + #MODES - 2) % #MODES + 1 or i % #MODES + 1
    until MODES[i] ~= "rays" or hasRays
    mode = MODES[i]
    applyShadows()
    nextShadowPick = 0
  end
  if controls.pressed("reset") and not spar then
    -- Online only the host puts the lamps out (for everyone); a joiner goes back to the start.
    if isClient() then player.teleport(spots.S[1].pos + Vec(0, 0.1, 0))
    else
      reset()
      if isHost() then NW.v = NW.v + 1 send("dg.ev", { what = "reset", v = NW.v }) end
    end
  end
  doorsAndGems(dt, pos, 0)
  onlineFrame(dt, now)

  -- The torch: in the hand, on the wall, or put away.
  local reach, bright = settings.get("dungeon.reach"), settings.get("dungeon.torch")
  if torch.held then
    -- The flame on the held torch: player.onHeld (below) puts it there each frame, after the body
    -- has moved the torch. Without an animated body to hold it, at shoulder height beside you.
    local top, head, raise = player.held()
    if torch.out and not top then torch.pos = pos + Vec(0, 1.7, 0) + facing * 0.3 end
    -- Task 133j/133k: say once where the torch ended up, once it is carried up (raise 1). The first
    -- report came while it was still rising from the side (TorchStick_01: "0.83 m in front").
    if not torch.said then
      torch.since = (torch.since or 0) + dt
      if top and raise >= 1 then
        torch.said = true
        local off, h = top - pos, heldFlame(top, head) - pos
        khy.log(string.format("dungeon: torch in hand: its top %.2f m up, %.2f m in front, %.2f m to the right; "
          .. "the flame %.2f m up, %.2f m in front", off.y, off:dot(facing), off:dot(across(facing)), h.y, h:dot(facing)))
      elseif torch.since > 3 then
        torch.said = true
        khy.log("dungeon: the torch is not up in his hand 3 s after taking it (the flame burns at his shoulder)")
      end
    end
  end
  local burning = not torch.held or torch.out
  if torch.light then
    local f = flicker(now, 0)
    local jitter = Vec(math.sin(now * 11.0), math.sin(now * 9.0) * 0.5, math.cos(now * 12.7)) * (0.015 * settings.get("dungeon.flicker"))
    -- The same light on the wall and in the hand: taking it moves it, it doesn't brighten it.
    light.set(torch.light, { on = burning, intensity = TORCH_BRIGHT * bright * f, range = reach })
    torch.jitter = jitter
    local out = (not torch.held and torch.wallOut) and torch.wallOut * lightFromWall() or Vec(0, 0, 0)
    if burning then light.move(torch.light, torch.pos + Vec(0, 0.12, 0) + out + jitter) end
  end
  if burning then
    if not torch.fx then torch.fx = fx.start("torch", torch.pos) end
    if torch.fx then fx.move(torch.fx, torch.pos) end
    if not torch.sound then torch.sound = audio.event("fire.torch", { pos = torch.pos, loop = true, volume = 0.5, near = 1, range = 12 }) end
    if torch.sound then audio.move(torch.sound, torch.pos) end
  else
    if torch.fx then fx.stop(torch.fx) torch.fx = nil end
    if torch.sound then audio.stop(torch.sound, 0.3) torch.sound = nil end
  end

  -- The other flames flicker on their own beat.
  for _, t in ipairs(things) do
    if t.lit and t.light then
      local base = t.kind == "brazier" and BRAZIER_BRIGHT or LAMP_BRIGHT
      light.set(t.light, { intensity = base * flicker(now, t.phase or 3.1) })
    end
  end
  if now >= nextShadowPick then
    nextShadowPick = now + 0.5
    pickShadows(pos)
  end

  -- You part the mist as you walk through it.
  if mistWanted() then mist.push(pos + Vec(0, 0.4, 0), 0.5, facing * 1.2) end

  -- Task 133j: one line that says what is on after 4 s, so a run can show MIST=0 leaves the
  -- torch's shadow rays on (the PC measured no-mist 2.52 ms against no-rays 2.49).
  if not reported and now - started >= 4 then
    reported = true
    local i = rays.info()
    khy.log(string.format("dungeon: at 4 s: mist %s, shadow rays %s, torch shadows %s, ray pass %.2f ms%s",
      (mistWanted()) and "on" or "off", tostring(rays.shadows()), mode, i.ms or 0,
      (i.ms or 0) > 0 and "" or " (KHY_SHADOW_RAY_TIMING=1 times it)"))
  end

  closeShot(pos, facing)
  if not spar then prompts(pos) end -- sparring.lua shows the fight's controls
end)

-- ------------------------------------------------------------------ the second player (task 179)
-- A friend's controller pressing A brings a second player in beside you, on half the window
-- (Coop.h). They carry a torch of their own from the start (two people, one torch, in the dark:
-- the one without it sees nothing), light the lamps and break the crates as you do, with their
-- own buttons. Their torch casts shadow-map shadows: a split screen has no shadow rays.
local partner = { light = nil, fx = nil, sound = nil, pos = nil, said = false }
if coop then
  coop.onHeld(function(top, head)
    partner.pos = heldFlame(top, head)
    if partner.fx then fx.move(partner.fx, partner.pos) end
    if partner.light then light.move(partner.light, partner.pos + Vec(0, 0.12, 0)) end
    if partner.sound then audio.move(partner.sound, partner.pos) end
  end)
end

hook.Add("Think", "dungeon.partner", function()
  if not coop or coop.players() < 2 then return end
  local now = khy.time()
  local pos, facing = coop.position(), coop.facing()
  if not partner.light then
    if ownTorch then coop.hold(ownTorch, { grip = 0.3 }) end
    partner.pos = pos + Vec(0, 1.7, 0) + facing * 0.3
    partner.light = friendLamp(partner.pos) -- task 181b: a light even when the lamps hold every one with shadows
    partner.fx = fx.start("torch", partner.pos)
    partner.sound = audio.event("fire.torch", { pos = partner.pos, loop = true, volume = 0.5, near = 1, range = 12 })
    khy.log("dungeon: player 2 is in, with a torch of their own")
  end
  if not coop.held() then partner.pos = pos + Vec(0, 1.7, 0) + facing * 0.3 end -- no animated body to hold it
  if partner.light then
    local reach, bright = settings.get("dungeon.reach"), settings.get("dungeon.torch")
    light.set(partner.light, { intensity = TORCH_BRIGHT * bright * flicker(now, 1.3), range = reach, shadows = mode ~= "off", rays = false })
    light.move(partner.light, partner.pos + Vec(0, 0.12, 0))
  end
  if partner.fx then fx.move(partner.fx, partner.pos) end

  -- Their own buttons: interact lights the lamp nearest them, fire strikes in front of them.
  if coop.pressed("interact") then
    local near, bestD = nil, 2.5
    for _, t in ipairs(things) do
      local d = (Vec(t.pos.x, 0, t.pos.z) - Vec(pos.x, 0, pos.z)):length()
      if d < bestD and not t.lit and t.kind ~= "torch" then bestD, near = d, t end
    end
    local door = doorNear(pos)
    if door and (not near or (door.pos - pos):length() < (near.pos - pos):length()) then
      want("door", door.key, 1)
    elseif near and want("light", near.key, 1) then
      local n, all = litCount()
      if n == all then
        local took = now - started
        if best == 0 or took < best then best = took store.save("dungeon.best", took) end
      end
    end
  end
  if coop.pressed("fire") and not spar then
    khy.log("dungeon: player 2 strikes")
    want("strike", nil, 1, { pos = v3(pos), facing = v3(facing) })
  end
  doorsAndGems(0, pos, 1)
  if controls.pressed("reset") and not spar then coop.teleport(spots.S[1].pos + Vec(0, 0.1, 1.2)) end
  if mistWanted() then mist.push(pos + Vec(0, 0.4, 0), 0.5, facing * 1.2) end
end)

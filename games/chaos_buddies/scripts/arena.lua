-- luacheck: read globals cb (the game's own table, src/ChaosData.cpp)
-- arena.lua: the field and the bases, read from the level you make in the
-- editor (Kees 2026-11-24: the whole game is made and changed in the editor).
--
-- The level is levels/arena.level.json. Open it in the editor's Level panel
-- (Scene view, bottom tab "Level"; type arena in the name box, press Open).
-- Each shape's name says what it is:
--   "red wall ..."      a stretch of red's outer wall (5% of the meter)
--   "red house ..."     a wall of red's house (95% of the meter)
--   "red house roof"    the house roof (any name with roof in it)
--   a Cut               a gap in the walls it touches (the gate, the house door)
--   "red gate"          the steel gate that fills the gate gap
--   "red door"          the person door in the gate (door.lua opens it)
--   "red pad"           the build pad (crates.lua stacks crates on it)
--   "red computer"      the desk the computer stands on; its Turn turns it
--   "drop ..."          a crate drop zone, also a floor patch ("drop centre";
--                       with a team word, "drop red side", it is a small side zone)
--   a Player start      where the team nearest to it starts
--   anything else       a plain solid block (the field, a ramp)
-- Change a shape in the panel, Save, and press Play again: the game follows.
--
-- How a wall becomes breakable (D44): each wall box is cut into steel
-- columns (at its ends, beside every gap and every 4 m), a footing under each
-- column (held by the ground), panels of the box's Material between the
-- columns and a steel beam along the top. Walls and house are engine
-- breakable structures, so they carry their weight and fall when their
-- supports go (D5). The frame material is data/match.json base_material.frame.
--
-- Every outer wall gets barbed wire coils on its top (data/match.json
-- barbed_wire; a wall shape named with "no wire" gets none): shared.cb.wires.
-- It leaves shared.cb.drops: {name, pos (top of the patch), radius, kind
-- "centre" or "side"} for every "drop ..." shape, and in shared.cb.bases[team]:
--   structure  the breakable id of the house (what the meter counts, 95%)
--   parts      every house part {pos, size, material, kind}: footing, column, panel, beam, roof
--              (pos is from `centre`; rules.lua probes them; footings don't count)
--   wall       {structure, parts} of the outer wall (its gate parts are kind "gate")
--   centre     the middle of the base (on the ground)
--   house      the middle of the house
--   pad        {min, max, centre, stand}: the snap zone (crates.lua), and where a carrier stands
--   computer   where the computer stands (items.lua puts its button there)
--   spawn      where that team's bodies start
--   gate       the middle of the gate gap, and `out`: which way is out
--   door       {pos, size, slide, width}: the person door
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)

local match = assert(shared.cb.file("match"))
local frameMat = match.base_material.frame

local LEVEL = khy.option("level") or (shared.cb and shared.cb.setup and shared.cb.setup.map) or "arena" -- the lobby's Map row (setup.lua)
-- "random": the lobby's Random map, made by _mapgen.lua from the seed the lobby rolled (shared.cb.setup.seed), kept in
-- memory under that name for this script, lobby_room.lua's board and the editor (blockout.define; nothing on disk)
if LEVEL == "random" and shared.cb.mapgen then
  local st = shared.cb.setup or {}
  blockout.define("random", shared.cb.mapgen(st.seed or tonumber(khy.option("seed")) or 1, st.bases or 2))
end
-- "ring": the Ring map (_mapgen.lua shared.cb.ringmap: bases round a town, town.lua builds the town)
if LEVEL == "ring" and shared.cb.ringmap then
  local st = shared.cb.setup or {}
  -- four bases unless KHY_OPTION_BASES says otherwise (BUILD n133: KHY_OPTION_LEVEL=ring took the setup's default 2)
  blockout.define("ring", shared.cb.ringmap(tonumber(khy.option("bases")) or (st.map == "ring" and st.bases) or 4))
end
-- the arena and Map 1 with the lobby's Teams row, 1 to 4 bases on either (Kees 2026-12-09; _mapgen.lua mapForTeams):
-- kept in memory as "<map>_<n>teams" (KHY_OPTION_BASES=n for tests; without a count the map as it is made)
if (LEVEL == "arena" or LEVEL == "map1") and shared.cb.mapForTeams then
  local n = tonumber(khy.option("bases")) or (shared.cb.setup and shared.cb.setup.map == LEVEL and shared.cb.setup.bases)
  local made = n and shared.cb.mapForTeams(LEVEL, n)
  if made then
    LEVEL = LEVEL .. "_" .. math.floor(n) .. "teams"
    blockout.define(LEVEL, made)
  end
end
shared.cb.levelName = LEVEL -- the level built (lobby_room.lua's board)
local ok, lv = pcall(blockout.read, LEVEL)
if not ok then
  print("arena.lua: no level '" .. LEVEL .. "' (" .. tostring(lv) .. "); make it in the editor's Level panel")
  return
end

-- the middle slab (a brush named "platform", centred): navmesh.lua puts jump links up its sides so the rival can climb it
shared.cb.slab = nil
for _, b in ipairs(lv.brushes or {}) do
  if (b.name or ""):lower() == "platform" and not b.cut and math.abs(b.pos.x) < 0.5 and math.abs(b.pos.z) < 0.5 then
    shared.cb.slab = { size = math.min(b.size.x, b.size.z), height = b.size.y }
  end
end

local M = audio and audio.materials() or {}
local COLOUR = {
  grass = Vec(0.34, 0.5, 0.3), dirt = Vec(0.42, 0.38, 0.3), concrete = Vec(0.62, 0.62, 0.6),
  steel = Vec(0.36, 0.4, 0.45), brick = Vec(0.62, 0.32, 0.25), wood = Vec(0.55, 0.4, 0.25),
  stone = Vec(0.5, 0.5, 0.48),
}
local function soundOf(material)
  local name = (material or ""):gsub("^%l", string.upper)
  return M[name] or M.Stone or 0
end
-- The "Walls" collision layer (game.json "collisionLayers"): the camera's see-through hides what is on it between the
-- camera and you (Kees 2026-11-26: walls on their own layer, the camera masks only that layer). nil: no such layer.
local okWalls, WALLS = pcall(physics.layer, "Walls")
if not okWalls or WALLS == 0 then WALLS = nil end
local function block(pos, size, yaw, material, color, hidden)
  -- a block taller than a person can see over is a wall (cover, an outer wall); low ones (the field, pads, desks) are not
  local wall = WALLS and size.y > 1.2
  return physics.box { pos = pos, size = size, yaw = yaw or 0, color = color or COLOUR[material] or Vec(0.5, 0.5, 0.5),
    material = soundOf(material), static = true, layers = wall and WALLS or nil, visible = not hidden }
end

-- Sizes of the frame a wall box is cut into (metres).
local THICK_MIN = 0.1  -- thinner than this, a wall box is skipped (a mistake)
local BEAM = 0.25      -- the steel beam along the top
local SPACING = 4      -- a column at least every 4 m
local FOOT = 0.3       -- the footing under each column: held by the ground, not part of the 90%
local ROOF_STRIP = 2   -- roof strips about 2 m wide
local WIRE = match.barbed_wire or {} -- coils on the outer walls' tops (data/match.json)

-- each team's main colour by the level's team word (red ... teal: the Ring's bases 5 to 8, G506): the engine's teams
-- (data/teams.json, the lobby's picks; _colours.lua)
local TEAM_COLOUR = {}
for _, id in ipairs(teams.ids()) do TEAM_COLOUR[id] = (shared.cb.teamColour(id)) end

-- A box's size in the world: a quarter turn swaps width and depth. Other
-- turns are rounded to the nearest quarter (the breakable parts are upright
-- boxes along x and z).
local function worldSize(b)
  local q = math.floor((b.yaw or 0) / 90 + 0.5) % 2
  if q == 1 then return Vec(b.size.z, b.size.y, b.size.x) end
  return b.size
end
local function bounds(b)
  local h = worldSize(b) * 0.5
  return b.pos - h, b.pos + h
end
local function overlaps(alo, ahi, blo, bhi)
  return alo.x < bhi.x and blo.x < ahi.x and alo.y < bhi.y and blo.y < ahi.y and alo.z < bhi.z and blo.z < ahi.z
end

-- Sort the level's shapes by what their names say.
local teams, order, cuts, starts, plain, drops = {}, {}, {}, {}, {}, {}
for _, b in ipairs(lv.brushes) do
  local words = {}
  for w in (b.name or ""):lower():gmatch("%S+") do words[#words + 1] = w end
  if b.cut then
    cuts[#cuts + 1] = b
  elseif words[1] == "drop" then
    -- a drop zone (crates.lua): a floor patch too. Its radius is half its smaller side.
    local side = false
    for i = 2, #words do side = side or TEAM_COLOUR[words[i]] ~= nil end
    local _, hi = bounds(b)
    local sz = worldSize(b)
    drops[#drops + 1] = { name = b.name, pos = Vec(b.pos.x, hi.y, b.pos.z), radius = math.min(sz.x, sz.z) * 0.5,
                          kind = side and "side" or "centre" }
    plain[#plain + 1] = b
  elseif TEAM_COLOUR[words[1]] and words[2] then
    local id = words[1]
    if not teams[id] then
      teams[id] = { id = id, walls = {}, house = {}, roof = {} }
      order[#order + 1] = id
    end
    local t = teams[id]
    local role = words[2]
    if role == "wall" then t.walls[#t.walls + 1] = b
    elseif role == "house" then
      if (b.name or ""):lower():find("roof") then t.roof[#t.roof + 1] = b else t.house[#t.house + 1] = b end
    elseif role == "gate" or role == "door" or role == "pad" or role == "computer" then t[role] = b
    else plain[#plain + 1] = b end
  else
    plain[#plain + 1] = b
  end
end
for _, e in ipairs(lv.entities) do
  if e.class == "info_player_start" then starts[#starts + 1] = e end
end

-- A base turned by other than a quarter (G506: 8 bases on the Ring, every 45 degrees) is built in its own frame: its
-- shapes (and the cuts named after its team) are turned back about its middle by what is over the nearest quarter, the
-- code below makes its parts square as ever, and turnBack() puts everything it makes there again (parts turned with
-- the base: breakable.structure's rotation, G499). turned[team] = {pivot, deg} for those bases only.
-- the engine's turn (physics.box / models.spawn yaw): +x goes to -z for +90
local function turnAbout(p, pivot, deg)
  local r = math.rad(deg)
  local cs, sn = math.cos(r), math.sin(r)
  local x, z = p.x - pivot.x, p.z - pivot.z
  return Vec(pivot.x + x * cs + z * sn, p.y, pivot.z - x * sn + z * cs)
end
local function turnDir(v, deg)
  local r = math.rad(deg)
  local cs, sn = math.cos(r), math.sin(r)
  return Vec(v.x * cs + v.z * sn, v.y, -v.x * sn + v.z * cs)
end
local turned = {}
for _, id in ipairs(order) do
  local t = teams[id]
  local ref = t.walls[1] or t.house[1]
  local y = ref and (ref.yaw or 0) or 0
  local deg = y - math.floor(y / 90 + 0.5) * 90
  if math.abs(deg) > 0.5 then
    local pivot, n = Vec(0, 0, 0), 0
    for _, b in ipairs(#t.walls > 0 and t.walls or t.house) do pivot = pivot + Vec(b.pos.x, 0, b.pos.z); n = n + 1 end
    pivot = pivot / n
    local function square(b)
      if not b then return nil end
      local c = {}
      for k, v in pairs(b) do c[k] = v end
      c.pos = turnAbout(b.pos, pivot, -deg)
      c.yaw = (b.yaw or 0) - deg
      return c
    end
    for _, list in ipairs({ t.walls, t.house, t.roof }) do
      for i, b in ipairs(list) do list[i] = square(b) end
    end
    t.gate, t.door, t.pad, t.computer = square(t.gate), square(t.door), square(t.pad), square(t.computer)
    for i, c in ipairs(cuts) do
      if (c.name or ""):lower():match("^(%S+)") == id then cuts[i] = square(c) end
    end
    turned[id] = { pivot = pivot, deg = deg }
    print(string.format("arena: %s base turned %.1f degrees off square: built in its own frame about %.1f %.1f", id, deg, pivot.x, pivot.z))
  end
end

-- scenery.lua lays a textured ground (grass, brick pavement, gravel) 1 cm under the field's top: the
-- field and the drop patches still collide here but are not drawn, so that ground shows through.
local TEXTURED_GROUND = terrain ~= nil and terrain.create ~= nil
for _, b in ipairs(plain) do
  local n = (b.name or ""):lower()
  block(b.pos, b.size, b.yaw, b.material, nil, TEXTURED_GROUND and (n == "field" or n:find("^drop") ~= nil))
end

-- A house the level gives no roof gets a flat concrete one on its beams (strips, roofParts below):
-- part of the house, so it comes down with the walls under it.
for _, id in ipairs(order) do
  local t = teams[id]
  if #t.roof == 0 and #t.house > 0 then
    local lo, hi
    for _, b in ipairs(t.house) do
      local a, c = bounds(b)
      lo = lo and Vec(math.min(lo.x, a.x), math.min(lo.y, a.y), math.min(lo.z, a.z)) or a
      hi = hi and Vec(math.max(hi.x, c.x), math.max(hi.y, c.y), math.max(hi.z, c.z)) or c
    end
    local T = 0.2
    t.roof[1] = { name = id .. " house roof", yaw = 0, material = "concrete",
      pos = Vec((lo.x + hi.x) / 2, hi.y + T / 2, (lo.z + hi.z) / 2), size = Vec(hi.x - lo.x + 0.3, T, hi.z - lo.z + 0.3) }
  end
end

-- One wall box as frame parts. cols: the team's columns so far (corners are
-- shared: a column within a thickness of one already there is not doubled).
-- keepAround (the house): a door or window keeps wall under and over it (the two-floor warehouse,
-- 2026-11-28); without it a cut is a gap the wall's whole height, a beam over it (the outer walls' gates).
local function wallParts(b, parts, cols, wire, keepAround)
  local sz = worldSize(b)
  local alongX = sz.x >= sz.z
  local len, thick = alongX and sz.x or sz.z, alongX and sz.z or sz.x
  if thick < THICK_MIN then return end
  local lo3, hi3 = bounds(b)
  local y0, top = lo3.y, hi3.y
  local H = top - y0 - BEAM -- columns and panels under the beam
  local a0 = alongX and lo3.x or lo3.z
  local a1 = a0 + len
  local fixed = alongX and b.pos.z or b.pos.x
  local function at(a, y) return alongX and Vec(a, y, fixed) or Vec(fixed, y, a) end
  local function size(l, h) return alongX and Vec(l, h, thick) or Vec(thick, h, l) end
  local function add(kind, pos, s, material, under)
    parts[#parts + 1] = { kind = kind, pos = pos, size = s, material = material, under = under }
  end
  -- the gaps: cuts that touch this box, as stretches along it
  local gaps = {}
  for _, c in ipairs(cuts) do
    local clo, chi = bounds(c)
    if overlaps(clo, chi, lo3, hi3) then
      gaps[#gaps + 1] = { alongX and clo.x or clo.z, alongX and chi.x or chi.z, lo = clo.y, hi = chi.y }
    end
  end
  local function inGap(a)
    for _, g in ipairs(gaps) do if a > g[1] - 0.01 and a < g[2] + 0.01 then return g end end
    return nil
  end
  -- columns: the two ends, both sides of each gap, then every SPACING m
  local list = { a0 + thick / 2, a1 - thick / 2 }
  for _, g in ipairs(gaps) do
    if g[1] - thick / 2 > a0 then list[#list + 1] = g[1] - thick / 2 end
    if g[2] + thick / 2 < a1 then list[#list + 1] = g[2] + thick / 2 end
  end
  table.sort(list)
  local filled = {}
  for i = 1, #list - 1 do
    filled[#filled + 1] = list[i]
    local a, c = list[i], list[i + 1]
    if not inGap((a + c) / 2) then
      local n = math.floor((c - a) / SPACING + 0.5)
      for k = 1, n - 1 do filled[#filled + 1] = a + (c - a) * k / n end
    end
  end
  filled[#filled + 1] = list[#list]
  local columns = {}
  for _, a in ipairs(filled) do
    if not inGap(a) then
      local p = at(a, 0)
      local shared = false
      for _, q in ipairs(cols) do
        if math.abs(q.x - p.x) < thick and math.abs(q.z - p.z) < thick then shared = true end
      end
      if not shared then
        cols[#cols + 1] = p
        add("footing", at(a, y0 + FOOT / 2), size(thick, FOOT), frameMat)
        add("column", at(a, y0 + FOOT + (H - FOOT) / 2), size(thick, H - FOOT), frameMat)
      end
      columns[#columns + 1] = a
    end
  end
  -- panels between columns, unless the stretch is a gap
  for i = 1, #columns - 1 do
    local a, c = columns[i], columns[i + 1]
    local mid = (a + c) / 2
    local g = inGap(mid)
    if c - a > thick * 1.5 then
      local mat = b.material ~= "" and b.material or "brick"
      if not g then
        add("panel", at(mid, y0 + H / 2), size(c - a - thick, H), mat)
      else
        local roof = y0 + H
        if keepAround and g.lo > y0 + 0.1 then add("panel", at(mid, (y0 + g.lo) / 2), size(c - a - thick, g.lo - y0), mat) end
        -- wall over the gap up to the beam: the outer walls' gates too (2026-11-30: the 1.25 m slot
        -- between the gate's top and the beam was an open gap you could see and climb through)
        if g.hi < roof - 0.1 then add("panel", at(mid, (g.hi + roof) / 2), size(c - a - thick, roof - g.hi), mat) end
      end
    end
  end
  -- the beam along the whole top (over the gaps too: a lintel)
  add("beam", at((a0 + a1) / 2, top - BEAM / 2), size(len, BEAM), frameMat)
  -- barbed wire on the beam, in pieces that fall with the wall under them: a
  -- post at the start of each piece and two bright strands between the posts,
  -- so it reads as wire, not as more wall
  if wire then
    local h = WIRE.height_m or 0.35
    local n = math.max(1, math.floor(len / (WIRE.piece_m or 2) + 0.5))
    local piece = len / n
    local POST, STRAND = 0.06, 0.035
    local metal = WIRE.material or "aluminium"
    local function wsize(l, hh, t) return alongX and Vec(l, hh, t) or Vec(t, hh, l) end
    for k = 1, n do
      local s0 = a0 + piece * (k - 1)
      add("wire", at(s0 + POST / 2, top + h / 2), wsize(POST, h, POST), metal, top - BEAM / 2)
      for _, y in ipairs({ h * 0.4, h - STRAND / 2 }) do
        add("wire", at(s0 + POST + (piece - POST) / 2, top + y), wsize(piece - POST - 0.02, STRAND, STRAND), metal, top - BEAM / 2)
      end
    end
    add("wire", at(a1 - POST / 2, top + h / 2), wsize(POST, h, POST), metal, top - BEAM / 2)
  end
end

-- The steel gate in the gap: two leaves beside the person door and a strip
-- over it (the door itself is door.lua's).
local function gateParts(g, door, parts)
  local sz = worldSize(g)
  local alongX = sz.x >= sz.z
  local glo, ghi = bounds(g)
  local fixed = alongX and g.pos.z or g.pos.x
  local thick = alongX and sz.z or sz.x
  local function at(a, y) return alongX and Vec(a, y, fixed) or Vec(fixed, y, a) end
  local function size(l, h) return alongX and Vec(l, h, thick) or Vec(thick, h, l) end
  local a0, a1 = alongX and glo.x or glo.z, alongX and ghi.x or ghi.z
  local function add(pos, s) parts[#parts + 1] = { kind = "gate", pos = pos, size = s, material = frameMat } end
  if not door then
    add(g.pos, sz)
    return
  end
  local dlo, dhi = bounds(door)
  local d0, d1 = alongX and dlo.x or dlo.z, alongX and dhi.x or dhi.z
  local h = ghi.y - glo.y
  -- the leaf on the low side is the garage door (garage.lua: a Synty shutter that rolls up with a lever): no wall part
  local garage
  -- G788 (BUILD dfa439c21 PARTIAL: with the garage rolled up, the person door stood alone in one wide opening): a post
  -- between the garage door and the person door, so the small door has wall on both sides (arena.gatePost m, 0: none)
  local post = tune.number("arena.gatePost", 0.35, 0, 1, "Gate: post between the garage and the person door (m)",
    "The wall piece between the roll-up garage door and the small person door; 0: none (the garage reaches the door)")
  if d0 - a0 > 0.05 + post then
    if post > 0 then add(at(d0 - post / 2, glo.y + h / 2), size(post, h)) end
    garage = { pos = at((a0 + d0 - post) / 2, glo.y + h / 2), size = size(d0 - post - a0, h), alongX = alongX }
  elseif d0 - a0 > 0.05 then
    garage = { pos = at((a0 + d0) / 2, glo.y + h / 2), size = size(d0 - a0, h), alongX = alongX }
  end
  if a1 - d1 > 0.05 then add(at((d1 + a1) / 2, glo.y + h / 2), size(a1 - d1, h)) end
  if ghi.y - dhi.y > 0.05 then add(at((d0 + d1) / 2, (dhi.y + ghi.y) / 2), size(d1 - d0, ghi.y - dhi.y)) end
  return garage
end

-- Roof strips about 2 m wide across the house, resting on its beams.
local function roofParts(r, parts)
  local sz = worldSize(r)
  local alongX = sz.x >= sz.z
  local len = alongX and sz.x or sz.z
  local n = math.max(1, math.floor(len / ROOF_STRIP + 0.5))
  local lo = bounds(r)
  for i = 1, n do
    local a = (alongX and lo.x or lo.z) + (i - 0.5) * len / n
    local p = alongX and Vec(a, r.pos.y, r.pos.z) or Vec(r.pos.x, r.pos.y, a)
    local s = alongX and Vec(len / n - 0.02, sz.y, sz.z) or Vec(sz.x, sz.y, len / n - 0.02)
    parts[#parts + 1] = { kind = "roof", pos = p, size = s, material = r.material ~= "" and r.material or "brick" }
  end
end

-- Panels break into ~0.3 m pieces, columns into 3 lengths, beams into 2 m
-- lengths, roof strips into 1 m pieces.
-- Panel pieces stay under the walk's step height (0.4 m, khy::Locomotion stepHeight):
-- at 0.45 m a piece on its side was taller than that, so walking into it was a vault
-- (it looked like a jump). At 0.3 m you step over a piece instead (2026-11-28).
local CHUNK = { panel = 0.3, column = 0.9, beam = 2.0, roof = 1.0, gate = 1.0, footing = 0, wire = 1.0 }
-- The slowest touch that wears a base down: slower ones (rubble still settling against a wall) break nothing, only real
-- hits do (Kees 2026-12-09 "real hits only", G480: with every touch over 0.5 m/s counting, settling rubble ground the
-- walls down and one smash ended anywhere between 7% and 48%). Inspector > Game settings > Arena.
local function slowestHit()
  return tune.number("arena.slowestHit", 1.5, 0, 5, "Walls: slowest hit that damages (m/s)",
                     "Touches slower than this break nothing (rubble settling against a wall); only real hits do. 0 = every touch counts.")
end
local built = {} -- the structures build() made, for slowestHit changed in the Inspector
local function build(centre, parts)
  local list = {}
  for _, p in ipairs(parts) do
    p.pos = p.pos - centre -- parts are kept from the base's middle
    list[#list + 1] = { pos = p.pos, size = p.size, material = p.material, chunk = CHUNK[p.kind], anchor = p.kind == "footing",
                        rotation = p.turn and Vec(0, p.turn, 0) or nil }
  end
  -- ground = false: only the footings are held by the world. The panels hang
  -- in the steel frame (as in the collapse recipe), so a wall can come down
  -- all the way; with the whole bottom row held, 15% would always stand.
  -- sturdiness: x the materials' WEIGHT limits only (hits and blasts break it as before). At 1 the blue
  -- house's frame was over its limit (stress 19) and fell in by itself a few seconds into every match;
  -- the red one sat at 0.98. At 4 both stand with room to spare (2026-12: "bases can't just be destroyed").
  local id = assert(breakable.structure { pos = centre, parts = list, ground = false, layers = WALLS, sturdiness = 4,
                                          slowestHit = slowestHit() })
  built[#built + 1] = id
  return id
end
local shownHit, hitCheck = nil, 0
hook.Add("Think", "cb.arena.slowestHit", function()
  if khy.time() < hitCheck then return end
  hitCheck = khy.time() + 1
  local v = slowestHit()
  if v == shownHit then return end
  shownHit = v
  for _, id in ipairs(built) do pcall(breakable.slowestHit, id, v) end
end)

local function middleOf(list)
  local lo, hi
  for _, b in ipairs(list) do
    local a, c = bounds(b)
    lo = lo and Vec(math.min(lo.x, a.x), math.min(lo.y, a.y), math.min(lo.z, a.z)) or a
    hi = hi and Vec(math.max(hi.x, c.x), math.max(hi.y, c.y), math.max(hi.z, c.z)) or c
  end
  if not lo then return nil end
  return Vec((lo.x + hi.x) / 2, 0, (lo.z + hi.z) / 2)
end

local cratesData = shared.cb.file("crates") or {}
local function tryModel(name)
  if not models then return nil end
  return models.load(name)
end

-- Where a base stands and how it is turned, for the scripts that dress it (warehouse.lua, props.lua, bases_dressing.lua,
-- daynight.lua). They are laid out in the arena's red base; every base of every map is that base (levels/base, or the
-- arena's two) moved and turned: the frame comes from the base's middle and its gate (in levels/base the gate stands at
-- x +10, z +7 from the middle, as the arena's red one at x -20, z 7 from x -30). Kees 2026-12-09 (Ring, n143): "why is the
-- base not 2 floors, what is this random stairs and mess in front" -- the stairs and the upstairs things stood at the
-- arena's red coordinates in every map, outside the Ring's bases, and the things meant for the upper floor fell.
local RED_MIDDLE, LOCAL_GATE = Vec(-30, 0, 0), Vec(10, 0, 7)
local function baseFrame(centre, gate)
  local yaw = 0
  if gate then
    local w = gate - centre
    yaw = math.deg(math.atan(LOCAL_GATE.z, LOCAL_GATE.x) - math.atan(w.z, w.x))
    -- bases stand square to the map (quarter turns), or turned by whole degrees (G506: every 45 on the Ring with 8)
    local q = math.floor(yaw / 90 + 0.5) * 90
    yaw = (math.abs(yaw - q) < 0.5 and q or math.floor(yaw + 0.5)) % 360
  end
  return { centre = Vec(centre.x, 0, centre.z), yaw = yaw }
end
-- the engine's turn (models.spawn yaw, physics.box yaw): +x goes to -z for +90
local function yawed(x, z, yaw)
  local r = math.rad(yaw)
  local cs, sn = math.cos(r), math.sin(r)
  return x * cs + z * sn, -x * sn + z * cs
end

shared.cb = shared.cb or {}
shared.cb.bases = {}
-- shared.cb.baseAt(team, x, z) -> X, Z: a spot given in the arena's red base, in that team's base (nil: no such base)
shared.cb.baseAt = function(team, x, z)
  local b = shared.cb.bases[team]
  if not b or not b.frame then return nil end
  local dx, dz = yawed(x - RED_MIDDLE.x, z - RED_MIDDLE.z, b.frame.yaw)
  return b.frame.centre.x + dx, b.frame.centre.z + dz
end
-- shared.cb.baseTurn(team, yaw) -> the yaw a thing turned `yaw` in the arena's red base has in that team's base
shared.cb.baseTurn = function(team, yaw)
  local b = shared.cb.bases[team]
  return (yaw or 0) + (b and b.frame and b.frame.yaw or 0)
end
-- shared.cb.baseOff(team) -> degrees that base stands off square (G506: 45 for every other base of the Ring's 8; 0 for most):
-- a box placed with baseSize's size takes this as its yaw
shared.cb.baseOff = function(team)
  local b = shared.cb.bases[team]
  local y = b and b.frame and b.frame.yaw or 0
  return y - math.floor(y / 90 + 0.5) * 90
end
-- shared.cb.baseSize(team, size) -> a box's size in that team's base (x and z swap on a quarter turn)
shared.cb.baseSize = function(team, size)
  local b = shared.cb.bases[team]
  if b and b.frame and math.floor(b.frame.yaw / 90 + 0.5) % 2 == 1 then return Vec(size.z, size.y, size.x) end
  return size
end
shared.cb.teams = order -- the teams this level has, in level order (hud.lua, rules.lua)
shared.cb.drops = drops
local signs = {}

for _, id in ipairs(order) do
  local t = teams[id]
  local color = TEAM_COLOUR[id]
  local centre = middleOf(t.walls) or middleOf(t.house)
  if not centre then
    print("arena.lua: " .. id .. " has no wall or house shapes in the level; skipped")
  else
    local houseMid = middleOf(t.house) or centre
    -- out: from the middle through the gate (or the door), along the gate's thin side
    local g = t.gate or t.door
    local out = Vec(0, 0, 1)
    if g then
      local d = g.pos - centre
      local gs = worldSize(g)
      if gs.x >= gs.z then out = Vec(0, 0, d.z >= 0 and 1 or -1) else out = Vec(d.x >= 0 and 1 or -1, 0, 0) end
    end

    local cols = {}
    local wall = {}
    for _, b in ipairs(t.walls) do wallParts(b, wall, cols, not (b.name or ""):lower():find("no wire")) end
    local garage
    if t.gate then garage = gateParts(t.gate, t.door, wall) end
    local house = {}
    for _, b in ipairs(t.house) do wallParts(b, house, cols, false, true) end
    -- the house's wall panels in the team's colour (_materials.lua: house_red, house_blue; brick's strength)
    local teamMat = "house_" .. id
    if materials and materials.get and materials.get(teamMat) then
      for _, p in ipairs(house) do if p.kind == "panel" then p.material = teamMat end end
      -- its posts and beams in the team's second colour (Kees 2026-12-05: "secondary colour details")
      if materials.get(teamMat .. "_trim") then
        for _, p in ipairs(house) do if p.kind == "column" or p.kind == "beam" then p.material = teamMat .. "_trim" end end
      end
    end
    for _, r in ipairs(t.roof) do roofParts(r, house) end
    -- 2026-11-30: a panel end with nothing beside it is a see-through slot. A column was left out there
    -- (it fell in another door or window's stretch at another height); put a steel post as tall as
    -- the panel in its place.
    local function occupied(pt)
      for _, list in ipairs({ wall, house }) do
        for _, q in ipairs(list) do
          if q.kind ~= "wire" and q.kind ~= "footing" then
            local h = q.size * 0.5
            if math.abs(pt.x - q.pos.x) <= h.x + 0.01 and math.abs(pt.y - q.pos.y) <= h.y + 0.01
              and math.abs(pt.z - q.pos.z) <= h.z + 0.01 then return true end
          end
        end
      end
      return false
    end
    local slots = 0
    for _, list in ipairs({ wall, house }) do
      local n = #list
      for i = 1, n do
        local p = list[i]
        if p.kind == "panel" then
          local alongX = p.size.x >= p.size.z
          local a = alongX and Vec(1, 0, 0) or Vec(0, 0, 1)
          local L = alongX and p.size.x or p.size.z
          local thick = alongX and p.size.z or p.size.x
          for _, s in ipairs({ -1, 1 }) do
            if not occupied(p.pos + a * (s * (L / 2 + 0.05))) then
              local postSize = alongX and Vec(thick, p.size.y, thick) or Vec(thick, p.size.y, thick)
              list[#list + 1] = { kind = "column", pos = p.pos + a * (s * (L / 2 + thick / 2)), size = postSize, material = frameMat }
              slots = slots + 1
            end
          end
        end
      end
    end
    if slots > 0 then print(string.format("arena: %s: %d open slots beside the wall panels closed with a steel post", id, slots)) end
    -- a turned base (G506): its parts go back where the base stands, turned with it
    local tb = turned[id]
    local function W(p) return tb and turnAbout(p, tb.pivot, tb.deg) or p end
    local function Wd(v) return tb and turnDir(v, tb.deg) or v end
    local TURN = tb and tb.deg or 0
    if tb then
      for _, list in ipairs({ wall, house }) do
        for _, p in ipairs(list) do p.pos = W(p.pos); p.turn = TURN end
      end
      if garage then garage.pos = W(garage.pos); garage.turn = TURN end
    end
    local function blockT(pos, size, yaw, ...) return block(W(pos), size, (yaw or 0) + TURN, ...) end
    local wallId = #wall > 0 and build(W(centre), wall) or nil
    local houseId = #house > 0 and build(W(centre), house) or nil

    -- the build pad: the slab you placed, a team coloured edge under it, the
    -- concrete model on it; the snap zone is the slab (or the model) plus pad_snap_m
    local padCentre, padHalf = centre, 1.5
    if t.pad then
      local p = t.pad
      blockT(p.pos, p.size, p.yaw, p.material ~= "" and p.material or "concrete")
      blockT(p.pos - Vec(0, 0.01, 0), worldSize(p) + Vec(0.2, 0, 0.2), 0, nil, color * 0.6)
      padCentre = Vec(p.pos.x, 0, p.pos.z)
      local s = worldSize(p)
      padHalf = math.max(s.x, s.z) * 0.5
    end
    local padModel = tryModel("POLYGON_BattleRoyale/SM_Env_Concrete_Base_01")
    if padModel and t.pad then
      -- only a model that fits the slab you placed (Kees 2026-11-26 14:11: "one giant white mesh going through the
      -- base", seen above the pad on the PC, where this pack is installed): one much bigger than the slab, or one
      -- that doesn't sit on the ground, is left out and the slab shows on its own
      local lo, hi = models.bounds(padModel)
      local s = worldSize(t.pad)
      local fits = (hi.x - lo.x) <= math.max(s.x, s.z) * 1.5 + 0.5 and (hi.z - lo.z) <= math.max(s.x, s.z) * 1.5 + 0.5
        and lo.y > -0.5 and lo.y < 0.3 and (hi.y - lo.y) < 1.0
      print(string.format("arena: pad model %.1f x %.1f x %.1f m (from y %.2f) on a %.1f x %.1f m slab: %s",
        hi.x - lo.x, hi.y - lo.y, hi.z - lo.z, lo.y, s.x, s.z, fits and "placed" or "left out (does not fit)"))
      if fits then
        -- the model's origin is a corner (x 0..5, z -5..0): put its middle on the pad's middle
        models.spawn(padModel, { pos = W(padCentre) - Wd(Vec((lo.x + hi.x) / 2, 0, (lo.z + hi.z) / 2)), yaw = TURN })
        padHalf = math.max(padHalf, math.min(3.0, math.max(hi.x - lo.x, hi.z - lo.z) * 0.5))
      end
    end
    local zoneHalf = padHalf + (cratesData.pad_snap_m or 1.0)

    -- the computer: POLYGON_Office SM_Prop_Computer_Setup_01 on the desk you
    -- placed, facing the way the desk's Turn says (a screen stands in when the pack isn't installed)
    local compPos = centre
    if t.computer then
      local c = t.computer
      blockT(c.pos, c.size, c.yaw, c.material ~= "" and c.material or "steel", Vec(0.3, 0.3, 0.32))
      local _, hi = bounds(c)
      compPos = Vec(c.pos.x, 0, c.pos.z)
      local comp = tryModel("POLYGON_Office/SM_Prop_Computer_Setup_01")
      if comp then
        local top = worldSize(c)
        local wide = math.max(top.x, top.z, 0.8)
        local sc, lo = shared.cb.fitScale(comp, Vec(wide, 0.9, wide), "computer model (POLYGON_Office SM_Prop_Computer_Setup_01)")
        local lift = lo and type(sc) ~= "number" and -lo.y * sc.y or (lo and -lo.y or 0) -- its foot on the desk
        models.spawn(comp, { pos = W(Vec(c.pos.x, hi.y + math.max(0, lift), c.pos.z)), yaw = (c.yaw or 0) + TURN, scale = sc })
      else
        blockT(Vec(c.pos.x, hi.y + 0.25, c.pos.z), Vec(0.6, 0.45, 0.08), c.yaw, nil, Vec(0.1, 0.12, 0.14))
      end
    end

    -- the player start nearest to this base
    local spawn, best = houseMid + Vec(0, 0.1, 0), 1e9
    for _, e in ipairs(starts) do
      local d = (e.pos - centre):length()
      if d < best then spawn, best = e.pos + Vec(0, 0.1, 0), d end
    end

    local gatePos = g and Vec(g.pos.x, 0, g.pos.z) or centre + out * 8
    local door = nil
    if t.door then
      local s = worldSize(t.door)
      local wide = math.max(s.x, s.z)
      door = { pos = W(t.door.pos), size = s, slide = Wd(s.x >= s.z and Vec(1, 0, 0) or Vec(0, 0, 1)), width = wide + 0.04, turn = TURN }
    end
    -- the pad's zone stays a box square to the map: a turned pad's box is the one round it
    local zoneX = zoneHalf * (math.abs(math.cos(math.rad(TURN))) + math.abs(math.sin(math.rad(TURN))))
    local padW = W(padCentre)

    shared.cb.bases[id] = {
      team = id,
      color = color,
      structure = houseId,  -- the house: the meter and the rival's C4 aim at it
      parts = house,
      wall = { structure = wallId, parts = wall },
      centre = W(centre),
      house = W(houseMid),
      pad = { min = padW + Vec(-zoneX, 0, -zoneX), max = padW + Vec(zoneX, 3.5, zoneX), centre = padW,
              stand = W(padCentre + out * 2.6) }, -- where a carrier stands to put a crate on it (toward the gate)
      computer = W(compPos),
      spawn = spawn,
      gate = { pos = W(gatePos), out = Wd(out) },
      garage = garage,
      door = door,
      frame = baseFrame(W(centre), g and W(g.pos)),
      turn = TURN, -- degrees this base stands off square (G506), 0 for most
    }
    print(string.format("arena: %s base frame: centre %.1f %.1f, turned %d, house middle %.1f %.1f, gate %s", id, centre.x, centre.z,
      shared.cb.bases[id].frame.yaw, houseMid.x, houseMid.z, g and string.format("%.1f %.1f", g.pos.x, g.pos.z) or "none"))
    if sign then
      -- the base badges along the top stay readable: a sign fades out at them (PC 7 Dec: "Red base" over the badges)
      if sign.clearTop then
        sign.clearTop(tune.number("hud.signClearTop", 0.2, 0, 0.5, "Signs: clear band at the top",
          "Share of the screen's height at the top where the base signs fade out (the badges stay readable)."))
      end
      local _, hhi = bounds(t.house[1] or t.walls[1])
      -- (G588, Kees 10 Dec 22:50: "Red base 230 walls and 70 house parts" makes no sense, and said red for a white team): a base
      -- icon and the team's name (its colour's name now: _colours.lua) + "base", nothing else
      if ui and ui.font then pcall(ui.font, "assets/fonts/tabler-icons.ttf") end
      local teamName = shared.cb.teamName and shared.cb.teamName(id) or id:gsub("^%l", string.upper)
      signs[#signs + 1] = sign.add { pos = W(houseMid) + Vec(0, hhi.y + 1.6, 0), title = teamName .. " base",
        icon = "\238\175\163", iconFont = "tabler-icons", reach = 60 } -- (tabler building-warehouse, U+EBE3)
    end
  end
end

-- ---------------------------------------------------------------- a ray at the walls
-- shared.cb.rayParts(from, dir, maxDist [, evenGone]) -> {pos, normal, part, team} or nil
-- (evenGone: also the boxes of parts that cracked or fell, for a camera):
-- the first standing house or wall part a ray meets, from the parts' boxes.
-- The C4 aim and flight use it with physics.raycast (PC batch 27: a thrown
-- C4 aimed at the house went through to the far outer wall). A part counts as
-- gone once a ray across its middle finds nothing there (checked every 2 s).
local standing = {} -- {lo, hi, part, team}
local TALL = { panel = true, column = true, beam = true, gate = true, wire = true }
for team, b in pairs(shared.cb.bases) do
  for _, list in ipairs({ b.parts, b.wall.parts }) do
    for _, part in ipairs(list) do
      if TALL[part.kind] then
        local at, h = b.centre + part.pos, part.size * 0.5
        if part.turn then -- (G506) the box square to the map round a turned part
          local r = math.rad(part.turn)
          local cs, sn = math.abs(math.cos(r)), math.abs(math.sin(r))
          h = Vec(h.x * cs + h.z * sn, h.y, h.x * sn + h.z * cs)
        end
        standing[#standing + 1] = { lo = at - h, hi = at + h, at = at, size = part.size, part = part, team = team }
      end
    end
  end
end
-- shared.cb.addStanding(centre, parts [, turnDeg]): more wall parts the hammer, C4 and these scans know (town.lua's
-- houses, Kees 15 Dec: "destroyable ... with the sledgehammer ... same values as the walls of the base"). Before
-- it only the bases' parts were here, so a hammer on a town house took the ground blow (no hits, no crack).
-- A part 1 m or taller counts (walls, not floors or roofs); team nil. KHY_OPTION_TOWN_HAMMER=0 = before.
shared.cb.addStanding = function(centre, parts, turnDeg)
  if khy.option("town_hammer") == "0" then return 0 end
  local n = 0
  for _, part in ipairs(parts) do
    if part.size.y >= 1.0 then
      local at, h = centre + part.pos, part.size * 0.5
      if turnDeg and turnDeg ~= 0 then
        local r = math.rad(turnDeg)
        local cs, sn = math.abs(math.cos(r)), math.abs(math.sin(r))
        h = Vec(h.x * cs + h.z * sn, h.y, h.x * sn + h.z * cs)
      end
      standing[#standing + 1] = { lo = at - h, hi = at + h, at = at, size = part.size, part = part }
      n = n + 1
    end
  end
  return n
end
-- The barbed wire pieces, for wire.lua: {lo, hi, part, team}, world space.
shared.cb.wires = {}
for _, st in ipairs(standing) do
  if st.part.kind == "wire" then shared.cb.wires[#shared.cb.wires + 1] = st end
end
-- When something last broke (a blast, a hammer burst, a shot, a stone hitting
-- something): the scans below look hard for a while after it and idle between.
shared.cb.breakAt = khy.time()
local function broke() shared.cb.breakAt = khy.time() end
hook.Add("CbBlast", "cb.arena.broke", broke)
hook.Add("CbWallBurst", "cb.arena.broke", broke)
hook.Add("CbShot", "cb.arena.broke", broke)
hook.Add("BreakableHit", "cb.arena.broke", broke)
-- How many to look at this tick out of n: a full pass about every 2 s for 15 s
-- after something broke (falling parts keep going for a while), else every 10 s.
shared.cb.scanShare = function(n)
  local busy = khy.time() - shared.cb.breakAt < 15
  return math.ceil(n / (busy and 120 or 600))
end
-- A slice each tick, a full pass about every 2 s: all of them at once every
-- 2 s was a 2-3 ms frame (cloud KHY_LUA_SLOW_MS, 2026-11-26).
local goneCursor, goneFrom = 0, khy.time() + 2 -- the first look 2 s in, as the timer had it
hook.Add("Think", "cb.arena.gone", function()
  local n = #standing
  if n == 0 or khy.time() < goneFrom then return end
  for _ = 1, shared.cb.scanShare(n) do
    goneCursor = goneCursor % n + 1
    local s = standing[goneCursor]
    if not s.gone then
      local sz = s.size
      local across = sz.x < sz.z and Vec(1, 0, 0) or Vec(0, 0, 1)
      if s.part.turn then across = turnDir(across, s.part.turn) end
      local half = (sz.x < sz.z and sz.x or sz.z) * 0.5 + 0.3
      -- 1 m up, kept 0.1 m inside the part. Wire goes with the beam under it
      -- (part.under): a ray at its own height missed the thin strands, so
      -- the wire counted as gone after 2 s (no more hurt, no coils)
      local y = s.part.under or math.min(s.hi.y - 0.1, math.max(s.lo.y + 0.1, 1.0))
      if not physics.raycast(Vec(s.at.x, y, s.at.z) - across * half, across, half * 2) then s.gone = true end
    end
  end
end)
shared.cb.partGone = function(part)
  for _, s in ipairs(standing) do if s.part == part then return s.gone == true end end
  return false
end
shared.cb.rayParts = function(from, dir, maxDist, evenGone)
  local best, bestT, bestN, bestS = nil, maxDist or 1e9, nil, nil
  for _, s in ipairs(standing) do
    if evenGone or not s.gone then
      -- slab test against the box
      local tmin, tmax, n = 0, bestT, nil
      local ok = true
      for _, ax in ipairs({ "x", "y", "z" }) do
        local o, d, lo, hi = from[ax], dir[ax], s.lo[ax], s.hi[ax]
        if math.abs(d) < 1e-8 then
          if o < lo or o > hi then ok = false break end
        else
          local t1, t2 = (lo - o) / d, (hi - o) / d
          local sign = -1
          if t1 > t2 then t1, t2, sign = t2, t1, 1 end
          if t1 > tmin then
            tmin = t1
            n = Vec(ax == "x" and sign or 0, ax == "y" and sign or 0, ax == "z" and sign or 0)
          end
          if t2 < tmax then tmax = t2 end
          if tmin > tmax then ok = false break end
        end
      end
      if ok and n and tmin < bestT then best, bestT, bestN, bestS = true, tmin, n, s end
      -- starting inside the box (someone in a hole through it): a hit right
      -- away, marked inside (the proof camera put its eye through the wall
      -- round a breach: PC MVP12 at 170 s)
      if ok and not n and bestT > 0 then best, bestT, bestN, bestS = "inside", 0, dir * -1, s end
    end
  end
  if not best then return nil end
  return { pos = from + dir * bestT, normal = bestN, part = bestS.part, team = bestS.team, distance = bestT, inside = best == "inside" }
end

-- The player is on the red team for the MVP (the rival AI is blue, D15); cb_team (G693, tests) picks another for a match
local p1 = shared.cb.people and shared.cb.people.p1
if p1 and not shared.cb.bases[p1.team] then
  print(string.format("arena: no %s base on this map: player 1 plays red", tostring(p1.team)))
  p1.team, shared.cb.testTeam = "red", nil
end
local myBase = shared.cb.bases[p1 and p1.team or "red"] or shared.cb.bases.red
-- Who joined a friend's game plays blue (online.lua): straight to that base. By way of the red one the host could take the
-- first jump and refuse the second (one every 2 s), and draw them back out of their base.
if cbnet and net then
  local role, on = cbnet.state()
  if on and role == "client" then myBase = shared.cb.bases.blue or myBase end
end
if player and player.teleport and myBase then player.teleport(myBase.spawn, myBase.gate.out) end -- facing the gate
if p1 and p1.team ~= "red" then print("arena: player 1 plays the " .. p1.team .. " team (cb_team, a test)") end

print(string.format("arena: level %s, %d bases (%s frame), red house %d parts, red wall %d parts", LEVEL, #order, frameMat, #shared.cb.bases.red.parts, #shared.cb.bases.red.wall.parts))

-- The camera's see-through on the walls' layer only, 80% of the screen (player.seeThrough; every player). G140 (Kees
-- 2026-11-28): a switch of this script, not of the engine: pick arena.lua in the editor's scene tree and tick
-- "See-through walls" in its Inspector (kept in tuning.json; the game follows it at once).
local function seeThroughWanted()
    -- (G849 round 2: KHY_OPTION_PERFOFF=fade, no see-through at all, for the phone's frame A/B; _mapgen.lua)
    if shared.cb.perfOff and shared.cb.perfOff("fade") then return false end
    return tune.flag("arena.seeThrough", true, "See-through walls",
                     "What is between the camera and you (not players) turns semi-transparent.")
end
local seeThroughOn = nil
-- Kees 2026-12-06 (G117): everything between the camera and you that is not a player turns semi-transparent (a real
-- blend, no squares) and the camera only stops at the ground: player.cameraFade. KHY_OPTION_CAMERA_FADE=0 gives the
-- old clear circle on the walls back, to compare.
local FADE = khy.option("camera_fade") ~= "0"
-- Editable in arena.lua's Inspector (tuning.json), the game follows at once (Kees 2026-12-06: everything editable).
local function fadeAmount()
    -- 1: the middle round you clear (Kees 2026-12-07 on the phone: "the center is completely blank")
    local try = khy.option and tonumber(khy.option("fadeamount")) -- developer builds: KHY_OPTION_FADEAMOUNT for an A/B
    if try then return try end
    return tune.number("arena.cameraFade.amount", 1, 0, 1, "Camera fade amount",
                       "How see-through what is between the camera and you gets round you: 0 solid .. 1 gone.")
end
local function fadeWidth()
    -- 3.0: the whole body inside the clear circle (n134 phone film: at 2.4 the wall's veil still lay over the player)
    return tune.number("arena.cameraFade.width", 3.0, 0.3, 6, "Camera fade width",
                       "How wide (m, at you) the area between the camera and you is that fades.")
end
local function fadeEdge()
    -- 1: clear all across the circle, so the wall's layers never veil you there (PC n105 7 Dec: at 0.75 the circle's
    -- rim let 25% of each wall face through, two faces and the 50% outside made a veil over the character, no circle)
    local try = khy.option and tonumber(khy.option("fadeedge")) -- developer builds: KHY_OPTION_FADEEDGE for the film's A/B
    if try then return try end
    return tune.number("arena.cameraFade.edge", 1, 0, 1, "Camera fade edge",
                       "How see-through at the faded circle's rim (the amount is its middle, round you): 0 solid .. 1 gone.")
end
-- the rest of the wall in the way, outside the circle (Kees 2026-12-07: "the remaining area should be the
-- semi-transparent wall with like 50% transparency, so that you can at least see the whole area")
local function fadeOutside()
    -- developer builds: KHY_OPTION_FADEOUTSIDE tries another value in one run (the wall fade film's A/B)
    local try = khy.option and tonumber(khy.option("fadeoutside"))
    -- 0.78 (Kees 9 Dec, the see-through rule: what blocks the view is 75-80% see-through, the character always visible)
    return try or tune.number("arena.cameraFade.outside", 0.78, 0, 1, "Camera fade outside",
                       "How see-through the rest of the wall in the way is, outside the circle round you: 0 solid .. 1 gone.")
end
-- items between the camera and you (a container, crates, props: not walls, characters or what they hold) fade whole
-- (Kees 9 Dec: "the items in front of the character ... 75% transparent ... you can still see their outlines")
local function fadeItems()
    return tune.number("arena.cameraFade.items", 0.75, 0, 1, "Camera fade items",
                       "How see-through items between the camera and you get (not walls, characters or held things): 0 solid .. 1 gone.")
end
local fadeSet = nil
local function applySeeThrough()
    local on = seeThroughWanted()
    local key = FADE and string.format("%s %.3f %.3f %.3f %.3f %.3f", tostring(on), fadeAmount(), fadeWidth(), fadeEdge(), fadeOutside(), fadeItems()) or tostring(on)
    if key ~= fadeSet and player and player.seeThrough then
        fadeSet = key
        seeThroughOn = nil
    end
    if on ~= seeThroughOn and player and player.seeThrough then
        if FADE and player.cameraFade then
            -- the Walls layer clears round you; items in the way fade whole to fadeItems (Kees 9 Dec)
            player.cameraFade(on, fadeAmount(), fadeWidth(), fadeEdge(), WALLS, fadeOutside())
            if player.cameraFadeItems then player.cameraFadeItems(on and fadeItems() or 0) end
        elseif WALLS then
            player.seeThrough(on, 0.8, WALLS)
        end
        seeThroughOn = on
    end
end
applySeeThrough()
hook.Add("Think", "cb.arena.seeThrough", applySeeThrough)

-- Game feel (2026-12-06, "less floaty"): the jump keeps its 1.08 m top (every vault and ledge it reaches) but goes up
-- and comes down faster, so it spends about a fifth less time in the air (0.83 -> 0.67 s). player.jumpFeel, every
-- player. Editable in arena.lua's Inspector (tuning.json), the game follows at once. KHY_OPTION_JUMP_FEEL=0 keeps the
-- walk's own jump, to compare.
local JUMP_FEEL = khy.option("jump_feel") ~= "0"
local jumpSet = nil
-- the game's own leap threshold (ChaosPlayer.h), read once before this script first sets the jump (a reload keeps it)
if not shared.cb.gameLeapSpeed and player and player.jumpFeel then
    local okJ, feel = pcall(player.jumpFeel)
    if okJ and type(feel) == "table" and type(feel.leapSpeed) == "number" and feel.leapSpeed > 0 then
        shared.cb.gameLeapSpeed = feel.leapSpeed
    end
end
local function applyJumpFeel()
    if not (JUMP_FEEL and player and player.jumpFeel) then return end
    local h = tune.number("arena.jump.height", 1.08, 0.3, 2.5, "Jump height",
                          "How high (m) a held jump lifts your feet. Ledges and vaults need about 1 m.")
    local rise = tune.number("arena.jump.rise", 1.6, 0.5, 4, "Jump rise gravity",
                             "Gravity times this going up. Higher: the same height, reached faster (less floaty).")
    local fall = tune.number("arena.jump.fall", 2.4, 0.5, 5, "Jump fall gravity",
                             "Gravity times this past the top. Higher: you drop back down faster.")
    local hop = tune.number("arena.jump.shortHop", 2.6, 0.5, 6, "Short hop gravity",
                            "Gravity times this going up once you let go of jump (a tap hops lower).")
    -- The charged jump (Kees 2026-12-09: "when you hold A, he goes down more and more, just like a charging one ... at
    -- maximum charge he's almost at maximum depth, and then he jumps up higher. And the tap is also like a small jump, and
    -- then running and jumping is like a leap jump"). Standing still: a tap hops, a hold crouches deeper until chargeS and
    -- jumps higher on the let-go. Moving: off at once; at leapSpeed or faster (a run) it is the forward leap.
    local chargeS = tune.number("arena.jump.chargeS", 0.8, 0.2, 2, "Jump charge time",
                                "Seconds held standing still to the deepest crouch (the full charge).")
    local boost = tune.number("arena.jump.chargeBoost", 0.35, 0, 1, "Jump charge boost",
                              "How much faster a full charge takes off (0.35: about 1.8x as high as a plain jump).")
    -- G631 (PC 13 Dec: a run jump 5.73 m, as long as before): 3.0 here overrode the game's own threshold (ChaosPlayer.h
    -- longJumpMinSpeed = run + 0.5, KHY_OPTION_LONG_JUMP_MIN), so every 5 m/s run jump was the leap. 0 keeps the game's:
    -- only a sprint leaps. KHY_OPTION_LEAP_SPEED=3 is the before.
    local leapSpeed = tonumber(khy.option("leap_speed") or "") or tune.number("arena.jump.leapSpeed", 0, 0, 10, "Leap speed",
                                  "Moving at least this fast (m/s), jump is the forward leap. 0: just over the run speed, so only a sprint leaps.")
    if leapSpeed <= 0 then leapSpeed = shared.cb.gameLeapSpeed or 5.5 end
    -- G631 r2 (PC 0640e51d8: the run jump went 1.60 m on and 1.59 m up): held at a 5 m/s run, under the leap, it was the
    -- standing squat, which stops the feet and goes up to 1.8x as high. At squatSpeed or faster it is the moving jump,
    -- the speed kept [theory: about 0.95 m up again, flatter and shorter than the sprint's leap]. KHY_OPTION_SQUAT_SPEED=0
    -- is the before.
    local squatSpeed = tonumber(khy.option("squat_speed") or "") or tune.number("arena.jump.squatSpeed", 3, 0, 10, "Squat speed",
                                   "Held while moving at least this fast (m/s), jump keeps the speed instead of the standing squat. 0: every slower hold squats.")
    local leapUp = tune.number("arena.jump.leapUp", 0.8, 0.3, 1.5, "Leap height",
                               "The leap's take-off up, share of a plain jump's (lower and flatter).")
    local leapFwd = tune.number("arena.jump.leapForward", 1.3, 0.8, 2.5, "Leap length",
                                "The leap carries on at the run's speed times this.")
    -- (Kees 2026-12-09 18:06, again: "even though I try to charge it, it immediately releases"): on the move a jump took off
    -- the frame it was pressed. Now every jump winds up (chargeMoving): a tap skips at once, a hold charges, standing
    -- or walking a deeper squat, running a leap that goes further the longer it is held (leapChargeS).
    local leapChargeS = tune.number("arena.jump.leapChargeS", 0.7, 0.2, 2, "Leap charge time",
                                    "Seconds held while running to the longest leap.")
    local leapChargeFwd = tune.number("arena.jump.leapChargeForward", 0.6, 0, 1.5, "Leap charge length",
                                      "How much further a fully charged leap goes (0.6: 60% more speed on).")
    local leapChargeUp = tune.number("arena.jump.leapChargeUp", 0.25, 0, 1, "Leap charge height",
                                     "How much higher a fully charged leap takes off.")
    local tapS = (shared.cb and shared.cb.tapS and shared.cb.tapS()) or 0.1 -- Controls > Tap time (same as the slap's)
    -- (Kees 10 Dec: "get tap vs hold right, the way other games do"): a tap takes off the moment it is let go, not after
    -- the wind-up's wait (PC check: let go at frame 3, off at frame 6)
    local tapOnRelease = tune.flag("arena.jump.tapOnRelease", true, "Tap jumps on let-go",
                                   "On: a tap jumps the moment you let go. Off: it waits for the tap time first.")
    local key = string.format("%.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %s", h, rise, fall, hop, chargeS, boost,
                              leapSpeed, squatSpeed, leapUp, leapFwd, tapS, leapChargeS, leapChargeFwd, leapChargeUp, tostring(tapOnRelease))
    if key ~= jumpSet then
        jumpSet = key
        player.jumpFeel({ height = h, rise = rise, fall = fall, shortHop = math.max(hop, rise), chargeS = chargeS,
                          chargeBoost = boost, tapS = tapS, leapSpeed = leapSpeed, squatSpeed = squatSpeed, leapUp = leapUp, leapForward = leapFwd,
                          leapChargeS = leapChargeS, leapChargeForward = leapChargeFwd, leapChargeUp = leapChargeUp,
                          skipS = tapS, chargeMoving = true, tapOnRelease = tapOnRelease and true or false })
    end
end
applyJumpFeel()
hook.Add("Think", "cb.arena.jumpFeel", applyJumpFeel)

-- Signs keep off you: one in front of the camera fades where it would cover your body (PC n109 low view: "Build pad"
-- drawn over the player, G418).
hook.Add("Think", "cb.arena.signsOffMe", function()
  if not (sign and sign.clearBody and player and player.position) then return end
  sign.clearBody(player.position(), 1.8, 0.35)
end)

-- Camera check (Kees 9 Dec 19:44: "you cannot manipulate the camera still"). The right stick (look.rate) and the
-- captured mouse turn the camera in PlayerModule; no script locks it. A line every 2 s while the stick is pushed says
-- whether the engine saw the turn (player.looking: seconds since it last turned), so the PC log shows where it stops.
local camLogAt = 0
hook.Add("Think", "cb.arena.cameraCheck", function()
    if not (input and input.value and player and player.looking) then return end
    local stick = input.value("look.rate") or 0
    if stick < 0.2 or khy.time() < camLogAt then return end
    camLogAt = khy.time() + 2
    local captured = player.captureMouse and player.captureMouse() or false
    print(string.format("camera check: right stick %.2f, camera turned %.2f s ago, mouse captured %s", stick,
                        player.looking(), tostring(captured)))
end)

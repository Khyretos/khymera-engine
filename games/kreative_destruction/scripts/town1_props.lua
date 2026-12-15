-- town1_props.lua: town 1's trees, fences, hedges and garden sheds break and stay cheap (G677, on G430 dormancy).
--
-- Every street and park tree (425 of them) and every lot's garden (its fences, hedges and shed) is registered with
-- dormancy.add. Dormant it is what town1.lua always drew: the Synty tree as a plain model instance with an invisible
-- static trunk box, the garden's pieces as static boxes in their colours. When a player comes within the wake distance
-- (dormancy's, shared with the houses: 8 m) or a tool hits near it (ToolHit -> dormancy.touchAt), it is swapped
-- for a breakable.structure that looks the same:
--   - a tree: a trunk part (wood, chunked, anchored on the ground) and a crown part on it, both cut out of the tree's own
--     model at the size it was spawned at (part cut scale), so nothing pops; chop the trunk and the crown comes down.
--   - a garden: one structure of its pieces (fence boards, hedge, shed, shed roof) in materials of the same colours.
-- When every player is past the sleep distance for the settle time (16 m, 2 s), a prop that is still whole goes back to its static form;
-- a broken one keeps its pieces, put to sleep where they lie (breakable.sleep; a sleeping piece costs no physics step).
--
-- town1.lua hands each tree and garden here (shared.town1Props.tree / .garden); without this file, or with
-- KHY_OPTION_TOWN_PROPS=static (the before), it builds them static as it always did.
-- Proof: tests/town1_props.lua (hits a tree, a fence, a hedge and a shed; prints the counts and the ms).
if khy.option and khy.option("town_props") == "static" then return end
if not (dormancy and dormancy.add and breakable and breakable.structure and physics and physics.box) then return end

-- The wake and sleep distances are dormancy's, shared with town 1's houses (one setting for the whole game: engine 8 m wake,
-- 16 m sleep, 2 s settle; town1.lua's DORMANT_WAKE / DORMANT_SLEEP set them when its houses are dormant too).
local P = (tune and tune.table) and tune.table("town1props", {
  CROWN_FROM = 0.35,   -- share of a tree's height where its crown part starts (the trunk part is below it)
  TRUNK_CHUNK = 0.45,  -- m: a trunk breaks into pieces this big (0: one piece)
  CROWN_CHUNK = 0,     -- m: the crown (0: comes down whole)
  -- kg/m3 of the crown's box (its leaves and branches spread over its whole box). G676 (BUILD e9955afe5, town1_look: a
  -- crown lying as a big dark green box by the road): at 120 a big tree's crown box (8 x 5 x 8 m) weighed ~38 t on its
  -- trunk and the stress solver broke it under its own weight, nobody near (as town 1's houses at sturdiness 1). 15: a
  -- big crown ~5 t, a real tree's.
  LEAF_DENSITY = 15,
  CROWN_KG = 5000,     -- at most this much crown (G867 r2: a 2130 m^3 crown box at LEAF_DENSITY was 32 t, and its trunk broke
                       -- under it however wide its join, BUILD 4e75ff296): a bigger box gets a lighter leaves material
  CROWN_JOIN = 0.1,    -- share of the crown's footprint its join to the trunk counts as (G867; the engine's default join
                       -- is 0.004 m^2, a 32 t crown box broke off it under its own weight)
  TREE_STURDY = 3,     -- x the materials' weight limits of a woken tree (breakable.structure sturdiness, as town1.lua's houses)
  FENCE_CHUNK = 0.5,   -- m: fence boards, the hedge and the shed break into pieces this big
  HEDGE_CHUNK = 0.6,
  SHED_CHUNK = 0.6,
  GARDEN_EXACT = 1,    -- 1: gardens cut exactly along the pieces' planes (fast; wood splits along its grain). 0: in voxels (the before; KHY_OPTION_GARDENEXACT=0)
  TOUCH_REACH = 0.6,   -- m: a tool hit wakes the props within this of where it landed
  WAKE_PER_FRAME = 1,  -- woken props made breakable a frame (the nearest first): coming into town woke a street of trees
                       -- and gardens in one frame (BUILD 13 Dec: worst frame 947 ms). A count, not ms: khy.time() is the
                       -- frame's time and stands still inside a frame, so the old 4 ms budget never ran out and built the
                       -- whole queue in one frame (BUILD on 6fd119ca7: 425 ms soucouyant, 260 ms Windows; "wake 0.00 ms")
}, "Town 1 props") or {}

-- The garden's materials: the colours town1.lua's static boxes have (GARDEN there), so a woken garden looks the same.
-- texture "": plain colour as the static boxes. A "like" variant with a colour tints wood's own picture by it, and the
-- brown wood times the brown colour drew the fences and sheds nearly black (BUILD on ce0370951).
local MAT = { fence = "town1_fence", hedge = "town1_hedge", shed = "town1_shed", shed_roof = "town1_shed_roof", leaves = "town1_leaves",
              leaves5 = "town1_leaves5", leaves1 = "town1_leaves1" }
if materials and materials.define then
  local ok, why = materials.define {
    town1_fence = { like = "wood", label = "Garden fence", texture = "", color = { 0.66, 0.48, 0.30 } },
    town1_hedge = { like = "wood", label = "Hedge", texture = "", density = 220, color = { 0.24, 0.42, 0.18 } },
    town1_shed = { like = "wood", label = "Garden shed", texture = "", color = { 0.70, 0.53, 0.35 } },
    town1_shed_roof = { like = "wood", label = "Shed roof", texture = "", color = { 0.38, 0.38, 0.40 } },
    town1_leaves = { like = "wood", label = "Tree crown", texture = "", density = P.LEAF_DENSITY or 120, color = { 0.25, 0.45, 0.2 } },
    -- (G867 r2) the same crown, lighter: for crown boxes too big to weigh LEAF_DENSITY each m^3 (CROWN_KG)
    town1_leaves5 = { like = "wood", label = "Tree crown", texture = "", density = 5, color = { 0.25, 0.45, 0.2 } },
    town1_leaves1 = { like = "wood", label = "Tree crown", texture = "", density = 1.5, color = { 0.25, 0.45, 0.2 } },
  }
  if not ok then
    print("town1_props.lua: materials: " .. tostring(why))
    MAT = { fence = "wood", hedge = "wood", shed = "wood", shed_roof = "wood", leaves = "wood", leaves5 = "wood", leaves1 = "wood" }
  end
  shared.materialFamily = shared.materialFamily or {}
  for _, id in pairs(MAT) do shared.materialFamily[id] = "wood" end -- tools hit them as wood (sound, chips, rules)
end

local Y = Vec(0, 1, 0)
local props = {}  -- by dormancy id: { kind, static = {bodies, inst}, id = breakable id, broken, ... }
local stats = { trees = 0, gardens = 0, woken = 0, slept = 0, wakeMs = 0, worstWakeMs = 0 }

local function now() return khy.time and khy.time() or 0 end
-- q * v * q^-1 for a quat {x, y, z, w}
local function turn(q, v)
  local ux, uy, uz, w = q.x, q.y, q.z, q.w
  local tx, ty, tz = 2 * (uy * v.z - uz * v.y), 2 * (uz * v.x - ux * v.z), 2 * (ux * v.y - uy * v.x)
  return Vec(v.x + w * tx + (uy * tz - uz * ty), v.y + w * ty + (uz * tx - ux * tz), v.z + w * tz + (ux * ty - uy * tx))
end

-- The static forms (what town1.lua drew before G677).
local function treeStatic(p)
  local s = {}
  if p.model then
    s.inst = models.spawn(p.model, { pos = p.origin, yaw = p.yaw, scale = p.scale, group = "Town1/Trees" })
    s.bodies = { physics.box { pos = p.base + Vec(0, p.trunk.y / 2, 0), size = p.trunk, static = true, visible = false } }
  end
  return s
end
local function gardenStatic(p)
  local s = { bodies = {} }
  for _, pc in ipairs(p.pieces) do
    s.bodies[#s.bodies + 1] = physics.box { pos = p.pos + pc.pos, size = pc.size, quat = pc.quat, static = true,
                                            material = pc.physMaterial, color = pc.color }
  end
  return s
end
local function clearStatic(p)
  local s = p.static
  if not s then return end
  if s.inst and models.remove then models.remove(s.inst) end
  if s.bodies and #s.bodies > 0 then physics.remove(s.bodies) end
  p.static = nil
end

-- The breakable forms.
-- The crown's leaves material: the heaviest of 15, 5 and 1.5 kg/m^3 that keeps the crown box under CROWN_KG (G867 r2)
local function crownMaterial(m3)
  local most = P.CROWN_KG or 5000
  if m3 * (P.LEAF_DENSITY or 15) <= most then return MAT.leaves, P.LEAF_DENSITY or 15 end
  if m3 * 5 <= most then return MAT.leaves5, 5 end
  return MAT.leaves1, 1.5
end
local function treeParts(p)
  local lo, hi, k = p.lo, p.hi, p.scale
  local h = (hi.y - lo.y) * k
  local y0 = h * (P.CROWN_FROM or 0.35)
  local crownMat = crownMaterial((hi.x - lo.x) * k * (h - y0) * (hi.z - lo.z) * k)
  local yaw = math.rad(p.yaw)
  local right, fwd = Vec(math.cos(yaw), 0, -math.sin(yaw)), Vec(math.sin(yaw), 0, math.cos(yaw))
  local function world(x, y, z) return right * x + Y * y + fwd * z end -- the tree's own axes, from its base
  local mid = (lo + hi) * 0.5
  -- the model's middle, from the base (the spawn puts its bottom on the ground: origin y = -lo.y * scale)
  local cut = { pos = world(mid.x * k, (mid.y - lo.y) * k, mid.z * k), right = right, up = Y, scale = k }
  return {
    { pos = Vec(0, y0 / 2, 0), size = Vec(p.trunk.x, y0, p.trunk.z), right = right, up = Y, material = "wood", grain = "y",
      chunk = P.TRUNK_CHUNK or 0.45, model = p.model, cut = cut },
    { pos = world(mid.x * k, (y0 + h) / 2, mid.z * k), size = Vec((hi.x - lo.x) * k, h - y0, (hi.z - lo.z) * k), right = right, up = Y,
      material = crownMat, chunk = P.CROWN_CHUNK or 0, model = p.model, cut = cut, joins = { 1 },
      -- G867 (BUILD a00c71acb KHY_BLAST_LOG: 2130 m^3 went "on 1 bond under weight" just after a street of trees woke):
      -- the crown hung on its trunk by one join of the engine's default 0.004 m^2. A crown rests on its whole trunk top
      -- and its branches: CROWN_JOIN x the crown's footprint (at most the engine's 10 m^2).
      joinArea = math.max(0.004, math.min(10, (hi.x - lo.x) * (hi.z - lo.z) * k * k * (P.CROWN_JOIN or 0.1))) },
  }
end
local function gardenParts(p)
  local parts = {}
  for _, pc in ipairs(p.pieces) do
    local q = pc.quat
    local right, up = turn(q, Vec(1, 0, 0)), turn(q, Vec(0, 1, 0))
    -- Square to the world (a board along x or z, standing up): a plain box, its size turned instead. Turned parts are
    -- bonded by the engine's any-angle face search, every piece's faces against every other's: a garden of 30 boards,
    -- hedges and a shed took 172-194 s on the main thread (cloud t13b; BUILD: Kees's "not responding" near town 1).
    -- Square-on boxes take the face grid: milliseconds.
    if up.y > 0.999 and math.abs(right.y) < 0.001 and (math.abs(right.x) > 0.999 or math.abs(right.z) > 0.999) then
      local sz = pc.size
      if math.abs(right.z) > 0.999 then sz = Vec(sz.z, sz.y, sz.x) end
      parts[#parts + 1] = { pos = pc.pos, size = sz, material = pc.material, chunk = pc.chunk,
                            grain = (math.abs(right.z) > 0.999 and pc.grain ~= "y") and (pc.grain == "x" and "z" or "x") or pc.grain }
    else
      parts[#parts + 1] = { pos = pc.pos, size = pc.size, right = right, up = up, material = pc.material, chunk = pc.chunk, grain = pc.grain }
    end
  end
  return parts
end

local queue = {} -- dormancy ids woken but not built yet (wake() only queues them; the Think hook builds them)
local queued = {}

local function build(did)
  local p = props[did]
  if not p or p.id then return end -- broken earlier: its pieces are still there
  local t0 = now()
  local pos = p.kind == "tree" and p.base or p.pos
  -- A garden is cut exactly (along the pieces' planes), as town 1's houses are: cut in voxels at half a thin board's
  -- thickness, one garden of 30 parts into 89 pieces took 413-438 ms on soucouyant at the first start of a build and
  -- 2.3 s on the Windows PC, where 375 exact house parts take 13 ms (KHY_STRUCTURE_KEEP=0). Wood splits along its grain
  -- only in exact cuts. P.GARDEN_EXACT = 0: the voxel cut (the before).
  local exact = p.kind ~= "tree" and (P.GARDEN_EXACT or 1) ~= 0 and not (khy.option and khy.option("gardenexact") == "0")
  if profile and profile.push then profile.push("town1_props build " .. p.kind) end
  local id, why = breakable.structure { pos = pos, parts = p.kind == "tree" and treeParts(p) or gardenParts(p), ground = true, exact = exact,
                                        sturdiness = p.kind == "tree" and (P.TREE_STURDY or 1) or nil }
  if profile and profile.pop then profile.pop() end
  if not id then
    print(("town1_props.lua: %s %d stays static: %s"):format(p.kind, did, tostring(why)))
    return
  end
  clearStatic(p)
  p.id = id
  -- a garden's parts are not all one body when whole (BUILD on 6fd119ca7: fence 12, hedge 7, shed 21 pieces before a hit),
  -- so "whole" is: no more pieces than it had when built (Windows, no tree pack: no prop went back to static)
  p.wholePieces = breakable.pieces(id)
  if p.kind == "tree" then -- (G867: what a woken tree weighs, so a fall under its own weight can be told from the log)
    local sz = (p.hi - p.lo) * p.scale
    local crown = sz.x * sz.y * (1 - (P.CROWN_FROM or 0.35)) * sz.z
    if crown > 300 then
      local _, density = crownMaterial(crown)
      print(("town1_props.lua: tree %d woke with a big crown box: %.0f m^3, %.1f t (%.1f kg/m^3)"):format(did, crown, crown * density / 1000, density))
    end
  end
  local ms = (now() - t0) * 1000
  stats.woken, stats.wakeMs = stats.woken + 1, stats.wakeMs + ms
  if ms > stats.worstWakeMs then stats.worstWakeMs = ms end
end

-- Dormancy wakes every prop a player comes near in the same frame; each is built in the Think hook below, spread over frames.
local function wake(did)
  local p = props[did]
  if not p or p.id or queued[did] then return end
  queued[did] = true
  queue[#queue + 1] = did
end
local function unqueue(did)
  if not queued[did] then return end
  queued[did] = nil
  for i, d in ipairs(queue) do
    if d == did then table.remove(queue, i) break end
  end
end

local function sleep(did)
  unqueue(did) -- asleep again before its turn: it was never built
  local p = props[did]
  if not p or not p.id then return end
  -- (profile zones: HARD's f520 profile on 3a5106556 put 124 ms inside this script with no structure built; a sleep
  -- here, removing a breakable and laying the static boxes, is the other native work it does)
  if breakable.pieces(p.id) <= (p.wholePieces or 1) then -- whole: back to the static form
    if profile and profile.push then profile.push("town1_props sleep: remove " .. p.kind) end
    breakable.remove(p.id)
    if profile and profile.pop then profile.pop() end
    p.id = nil
    if profile and profile.push then profile.push("town1_props sleep: static " .. p.kind) end
    p.static = p.kind == "tree" and treeStatic(p) or gardenStatic(p)
    if profile and profile.pop then profile.pop() end
    stats.slept = stats.slept + 1
    print(("town1_props.lua: %s %d back to static"):format(p.kind, did))
  else
    p.broken = true
    if profile and profile.push then profile.push("town1_props sleep: breakable.sleep " .. p.kind) end
    breakable.sleep(p.id)
    if profile and profile.pop then profile.pop() end
    print(("town1_props.lua: %s %d asleep broken"):format(p.kind, did))
  end
end

local function register(p, radius)
  local did = dormancy.add { pos = p.kind == "tree" and p.base or p.centre, radius = radius, wake = wake, sleep = sleep }
  props[did] = p
  p.radius = radius
  return did
end

local api = {}
-- A tree: model (models.load id, nil without the pack), lo/hi its bounds, origin (where it is spawned), base (on the
-- ground under it), yaw (degrees), scale, trunk (Vec, the invisible box's size). Returns true when it is taken.
function api.tree(t)
  if not t.model then return false end -- no pack: town1.lua's box trees stay as they are
  local p = { kind = "tree", model = t.model, lo = t.lo, hi = t.hi, origin = t.origin, base = t.base, yaw = t.yaw or 0,
              scale = t.scale or 1, trunk = t.trunk }
  p.static = treeStatic(p)
  local r = math.max(t.hi.x - t.lo.x, t.hi.z - t.lo.z) * p.scale * 0.5
  register(p, r)
  stats.trees = stats.trees + 1
  return true
end
-- A lot's garden: pos (the lot), pieces = {{role, material, pos (from the lot), size, quat, color, physMaterial}}.
function api.garden(g)
  if #g.pieces == 0 then return false end
  local lo, hi = Vec(1e9, 0, 1e9), Vec(-1e9, 0, -1e9)
  local pieces = {}
  for _, pc in ipairs(g.pieces) do
    local hedge = pc.role == "fence" and pc.material == "hedge"
    local mat = hedge and MAT.hedge or MAT[pc.role] or MAT.fence
    local chunk = hedge and P.HEDGE_CHUNK or (pc.role == "fence" and P.FENCE_CHUNK) or P.SHED_CHUNK
    -- a board's grain runs along its longest side
    local s = pc.size
    local grain = (s.x >= s.y and s.x >= s.z) and "x" or (s.z >= s.y and "z" or "y")
    pieces[#pieces + 1] = { pos = pc.pos, size = s, quat = pc.quat, color = pc.color, physMaterial = pc.physMaterial,
                            material = mat, chunk = chunk or 0.5, grain = grain,
                            key = hedge and "hedge" or pc.role } -- what it is (tests/town1_props.lua), whatever MAT fell back to
    local w = g.pos + pc.pos
    local r = math.max(s.x, s.z) * 0.5
    lo, hi = Vec(math.min(lo.x, w.x - r), 0, math.min(lo.z, w.z - r)), Vec(math.max(hi.x, w.x + r), 0, math.max(hi.z, w.z + r))
  end
  local p = { kind = "garden", pos = g.pos, pieces = pieces, centre = (lo + hi) * 0.5 }
  p.static = gardenStatic(p)
  register(p, math.max(hi.x - lo.x, hi.z - lo.z) * 0.5)
  stats.gardens = stats.gardens + 1
  return true
end
-- Counts for the log and the tests: trees, gardens, awake now, broken, woken / slept so far, wake ms (average, worst).
function api.report()
  local awake, broken = 0, 0
  for _, p in pairs(props) do
    if p.id then awake = awake + 1 end
    if p.broken then broken = broken + 1 end
  end
  return { trees = stats.trees, gardens = stats.gardens, awake = awake, broken = broken, woken = stats.woken, slept = stats.slept,
           wakeMs = stats.woken > 0 and stats.wakeMs / stats.woken or 0, worstWakeMs = stats.worstWakeMs }
end
-- The props (tests): dormancy id -> { kind, id (breakable, while awake), base / pos, broken }.
function api.props() return props end
shared.town1Props = api

function api.queued() return #queue end -- woken, waiting to be built (tests)

-- The woken props, nearest to the player first, WAKE_PER_FRAME a frame.
hook.Add("Think", "town1_props.wake", function()
  if #queue == 0 then return end
  local me, left = player.position(), math.max(1, P.WAKE_PER_FRAME or 1)
  repeat
    local bi, bd
    for i, did in ipairs(queue) do
      local p = props[did]
      local at = p and (p.kind == "tree" and p.base or p.centre)
      local d = at and (at - me):length() or 0
      if not bd or d < bd then bi, bd = i, d end
    end
    local did = table.remove(queue, bi)
    queued[did] = nil
    build(did)
    left = left - 1
  until #queue == 0 or left <= 0
end)

-- A tool hit near a dormant prop wakes it (a player is nearly always within WAKE already: this is for long reaches),
-- built at once: the blow lands on it this frame.
hook.Add("ToolHit", "town1_props.touch", function(_, hit)
  if not (hit and hit.pos) then return end
  dormancy.touchAt(hit.pos, P.TOUCH_REACH or 0.6)
  for i = #queue, 1, -1 do
    local did = queue[i]
    local p = props[did]
    local at = p and (p.kind == "tree" and p.base or p.centre)
    if at and (at - hit.pos):length() <= (p.radius or 0) + (P.TOUCH_REACH or 0.6) then
      table.remove(queue, i)
      queued[did] = nil
      build(did)
    end
  end
end)

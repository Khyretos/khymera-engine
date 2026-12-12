-- navmesh.lua: the arena's navmesh and its wall obstacles, for everyone who walks it (the rival, the allies).
-- It was in rival.lua, so with no CPU rival (KHY_OPTION_RIVAL=0, a match set up with no CPU, online play) the ally
-- built a coarse mesh of its own (cell 0.25: no lane through the 1.56 m person door) with no walls in it, and paced
-- at its own gate for ever (BUILD's PC check 2026-11-30: "fetch" and never leaves, no rival, 120 s).
-- shared.cb.navBlockers: the wall boxes in the mesh now (read only); shared.cb.navWallsInAt(): when the last went in.
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)
shared.cb = shared.cb or {}
local bases = shared.cb.bases
if not bases then
  print("navmesh.lua: no bases yet (arena.lua failed?)")
  return
end

-- ---------------------------------------------------------------- navmesh
-- radius 0.55 (was 0.4): paths keep a clear half metre round wall ends and
-- house corners, so it rounds them instead of scraping along (Kees
-- 2026-11-24: it hung at its own house corner for the first seconds). The
-- person door (1.56 m) still leaves a lane.
-- 2026-12: 0.45. At 0.55 the 1.56 m person door was too narrow for the mesh (the wall's standing parts are
-- static bodies, so the door frame is baked in): no path ran through any door, and the rival and the allies
-- stood pressed against the inside of their own wall. The 0.45 m margins round the wall obstacles still
-- keep it clear of corners.
local NAV_RADIUS = 0.45
local NAV_MARGIN = 0.45 -- metres kept clear of each wall part (the body is about 0.3 wide each side)
local DOOR_PULL = 0.2   -- metres the leaves' obstacles stop short of a person door, so the eroded mesh keeps a lane
-- cell 0.15 (was the engine's 0.25): the mesh is cut back from every obstacle by the radius in whole cells, 4 x 0.15 =
-- 0.6 m here; at 0.25 it was 3 x 0.25 = 0.75 m a side and no lane was left through the 1.56 m person door (2026-11-28:
-- every path out of its base ended at its own door; 0.2 still shut it). Builds in about 175 ms on the cloud's CPU.
local NAV_CELL = tonumber(khy.option("nav_cell") or "") or 0.15 -- KHY_OPTION_NAV_CELL: a test switch (Scripts time vs cell size)
-- Jump links up the sides of the middle slab (Kees 2026-12-09: the CPU rival stood below it struggling against the edge, the
-- ramps are on some sides only). Three links a side, from the ground 1 m out to the top 1 m in; rival.lua takes the hop.
local links = {}
local slab = shared.cb.slab
if slab then
  local h = slab.size * 0.5
  for _, dir in ipairs({ Vec(1, 0, 0), Vec(-1, 0, 0), Vec(0, 0, 1), Vec(0, 0, -1) }) do
    local side = Vec(-dir.z, 0, dir.x)
    for _, off in ipairs({ -h * 0.5, 0, h * 0.5 }) do
      local base = side * off
      links[#links + 1] = { from = base + dir * (h + 1.0), to = base + dir * (h - 1.0) + Vec(0, slab.height, 0), both = true, radius = 0.6, kind = "jump" }
    end
  end
end
local navOk, navInfo = nav.build { radius = NAV_RADIUS, height = 1.8, dynamic = true, cell = NAV_CELL, links = links }
if navOk and slab then
  local h = slab.size * 0.5
  local pts, partial, via = nav.path(Vec(h + 4, 0, h * 0.5 + 1), Vec(0, slab.height, 0))
  print(string.format("navmesh: slab %.0f x %.1f m, %d links built, path from outside to the top: %s, jumps %s", slab.size, slab.height,
    type(navInfo) == "table" and navInfo.links or 0, pts and (#pts .. " corners") or "none", via and #via or "?"))
end
if not navOk then
  print("navmesh.lua: no navmesh (" .. tostring(navInfo) .. "): the rival and allies stay home")
  return
end
-- The walls and houses are breakable structures, which the navmesh doesn't
-- see (it is built from plain static bodies), so each wall panel, column and
-- gate leaf is a nav obstacle. A ray across the part's middle every 2 s:
-- when nothing is there any more, its obstacle goes and paths run through
-- the hole (cloud check 2026-11-23: paths ran straight through the walls).
-- The engine takes only a few new obstacles a frame ("too many obstacles
-- waiting"), so they queue and go in a few at a time until each is taken
-- (PC batch 26: most were refused and the rival walked through walls).
local blockers, waiting = {}, {}
local MAX_OBSTACLES, capNoted = 256, false -- the engine's limit per script (maxNavObstaclesPerScript): past it nav.obstacle is an error
-- It waits until every wall is in the navmesh (they go in a few a frame):
-- a path made before that runs through walls that appear under its feet,
-- and it scraped along its house for the first seconds (Kees 2026-11-24).
local wallsInAt = nil
local function block(base, parts)
  for _, part in ipairs(parts) do
    local tall = part.kind == "panel" or part.kind == "column" or (part.kind == "gate" and part.size.y > 1.5)
    -- only parts that start near the ground block the way (2026-12): the panel over each gate (2026-11-30, the
    -- slot under the beam, 3 m up) and the wall over the house doors were obstacles from the floor up, so the
    -- gate and its door were shut in the navmesh and the rival never left its yard after that change
    local bottom = base.centre.y + part.pos.y - part.size.y / 2
    if tall and bottom < 1.8 then
      -- at least 0.6 m thick: a thinner box (a 0.12 m gate leaf) falls between the mesh cells
      -- and down to the ground: a column starts on its 0.3 m footing, and a
      -- box that doesn't reach the floor doesn't cut the mesh (a gap per column)
      local sz, at = part.size, base.centre + part.pos
      local top = at.y + sz.y / 2
      -- plus a margin all round: the engine's nav obstacles cut only the box
      -- itself (not widened by the agent radius like baked walls), so paths
      -- ran 5 cm off the house wall and it scraped round the door jamb for
      -- 5 s at the start (Kees 2026-11-24: "up the margin so they can have a
      -- clean turn around the edge of the wall")
      -- (the gate leaves either side of the 1.56 m person door get a thin margin: with the full one the lane
      -- between them was 0.66 m, too narrow for its 0.55 m radius, and the door was shut in the navmesh, 2026-12)
      local margin = part.kind == "gate" and 0.08 or NAV_MARGIN
      local hx, hz = math.max(sz.x, 0.6) / 2 + margin, math.max(sz.z, 0.6) / 2 + margin
      local lo, hi = { x = at.x - hx, z = at.z - hz }, { x = at.x + hx, z = at.z + hz } -- plain tables: indexed by axis below
      -- ...but never into a person door's opening, and the leaves beside it end a little short of it: the
      -- mesh is also cut back from every obstacle by the body's radius (NAV_CELL), and with the margins in
      -- the door no lane was left (PC and cloud 2026-11-28: in Fetch from 20 s to the end)
      for _, b in pairs(bases) do
        local d = b.door
        if d then
          local along = d.slide.x ~= 0 and "x" or "z"
          local across = along == "x" and "z" or "x"
          local half = d.width / 2 + DOOR_PULL
          local thin = math.min(d.size.x, d.size.z) / 2 + 0.6
          local dp = { x = d.pos.x, z = d.pos.z }
          local c = { x = at.x, z = at.z }
          if lo[across] < dp[across] + thin and hi[across] > dp[across] - thin
            and lo[along] < dp[along] + half and hi[along] > dp[along] - half then
            if c[along] < dp[along] then hi[along] = math.min(hi[along], dp[along] - half)
            else lo[along] = math.max(lo[along], dp[along] + half) end
          end
        end
      end
      local nav_size = Vec(hi.x - lo.x, top, hi.z - lo.z)
      waiting[#waiting + 1] = { pos = Vec((lo.x + hi.x) / 2, top / 2, (lo.z + hi.z) / 2), size = nav_size, part = sz, at = at }
    end
  end
end
for _, b in pairs(bases) do -- every base (map1 has four)
  if b.wall then block(b, b.wall.parts) end
  if b.parts then block(b, b.parts) end
end
-- Boxes in a row are one box: the Ring's four 2-floor bases want 306 and the engine takes 256 a script (nav.obstacle
-- is an error past it). Two boxes with the same height and the same width side by side (touching or overlapping
-- along their length) become one longer box; the navmesh gets the same blocked ground with fewer obstacles.
do
  local function merged(p, q)
    local eps = 0.011
    if math.abs(p.pos.y - q.pos.y) > eps or math.abs(p.size.y - q.size.y) > eps then return nil end
    for _, ax in ipairs({ { "x", "z" }, { "z", "x" } }) do
      local along, across = ax[1], ax[2]
      if math.abs(p.pos[across] - q.pos[across]) < eps and math.abs(p.size[across] - q.size[across]) < eps then
        local plo, phi = p.pos[along] - p.size[along] / 2, p.pos[along] + p.size[along] / 2
        local qlo, qhi = q.pos[along] - q.size[along] / 2, q.pos[along] + q.size[along] / 2
        if qlo <= phi + eps and plo <= qhi + eps then
          local lo, hi = math.min(plo, qlo), math.max(phi, qhi)
          local pos = Vec(p.pos.x, p.pos.y, p.pos.z)
          local size = Vec(p.size.x, p.size.y, p.size.z)
          pos[along], size[along] = (lo + hi) / 2, hi - lo
          return { pos = pos, size = size, part = p.part, at = p.at }
        end
      end
    end
    return nil
  end
  -- one pass a box: each box swallows every box it joins (restarting only its own scan), not a restart of everything
  -- after each merge: that was cubic and over the script's 20 M instruction limit on map 1's four bases
  local i = 1
  while i <= #waiting do
    local p = waiting[i]
    local j = i + 1
    while j <= #waiting do
      local m = merged(p, waiting[j])
      if m then p = m; waiting[i] = m; table.remove(waiting, j); j = i + 1 else j = j + 1 end
    end
    i = i + 1
  end
end
local wanted = #waiting
print(string.format("navmesh: %d wall boxes want to go in the navmesh (the engine takes %d a script)", wanted, MAX_OBSTACLES))
-- G610 (Windows HD 4600, 8 bases: "nav.update" 27-29 ms a frame for the first 60 s): 4 boxes a frame kept the navmesh
-- dirty, and each dirty frame rebuilds tiles and lays the ground areas over the whole mesh again; many a frame (the
-- tile cache takes 64 requests an update) makes it a few dirty frames instead [theory]. Inspector > Game settings > Navmesh.
local NB = tune.table("navBlockers", {
  perFrame = 48, -- wall boxes into the navmesh a frame at the start (was 4)
}, "Navmesh")
hook.Add("Think", "cb.nav.blockers", function()
  for _ = 1, math.max(1, math.floor(NB.perFrame)) do
    local b = waiting[1]
    if not b then return end
    if #blockers >= MAX_OBSTACLES then
      if not capNoted then capNoted = true; print(string.format("navmesh: full at %d boxes, %d walls left out", #blockers, #waiting)) end
      return
    end
    local id = nav.obstacle { pos = b.pos, size = b.size }
    if not id then return end -- full this frame: the rest next frame
    b.id = id
    blockers[#blockers + 1] = table.remove(waiting, 1)
    if #waiting == 0 then
      print(string.format("navmesh: %d walls in the navmesh", #blockers))
      wallsInAt = khy.time()
    end
  end
end)
shared.cb.navWalls = function() return #blockers, wanted end

-- A slice each tick, a full pass about every 2 s (all at once was a 3-4 ms
-- frame every 2 s: cloud KHY_LUA_SLOW_MS, 2026-11-26).
local navCursor, navFrom = 0, khy.time() + 2 -- the first look 2 s in, as the timer had it
hook.Add("Think", "cb.nav.scan", function()
  if khy.time() < navFrom then return end
  for _ = 1, (shared.cb.scanShare and shared.cb.scanShare(#blockers) or math.ceil(#blockers / 120)) do
    if #blockers == 0 then return end
    navCursor = navCursor - 1
    if navCursor < 1 or navCursor > #blockers then navCursor = #blockers end
    local i = navCursor
    local b = blockers[i]
    -- across the thin side, at waist height
    local sz = b.part or b.size
    local across = sz.x < sz.z and Vec(1, 0, 0) or Vec(0, 0, 1)
    local half = (sz.x < sz.z and sz.x or sz.z) * 0.5 + 0.3
    local from = Vec(b.pos.x, 1.0, b.pos.z) - across * half
    if not physics.raycast(from, across, half * 2) then
      nav.remove(b.id)
      table.remove(blockers, i)
    end
  end
end)
shared.cb.navBlockers = blockers

-- Rubble at rest in the navmesh (G543): a slab that fell across a door or a path was not in it (the mesh is built from
-- static bodies, the wall boxes above are this script's), so the rival walked into the heap and pushed until it was
-- put through it, and an ally walked through it. The engine puts resting pieces in (nav.debris) and takes them out when
-- they wake, move or go. Inspector > Game settings > Navmesh. KHY_OPTION_NAV_DEBRIS=0: off.
local ND = tune.table("navDebris", {
  on = true,     -- rubble at rest goes into the navmesh
  size = 0.6,    -- m: pieces narrower than this (their wider side) are walked over or pushed
  step = 0.35,   -- m: pieces lower than this are stepped over
  count = 96,    -- at most this many at once (the wall boxes above take the rest of the engine's 256)
  every = 0.5,   -- s between looks
}, "Navmesh")
shared.cb.navDebrisOn = function() return ND.on and khy.option("nav_debris") ~= "0" end
local ndKey = nil
hook.Add("Think", "cb.nav.debris", function()
  local on = shared.cb.navDebrisOn()
  local key = on and string.format("%.2f %.2f %d %.2f", ND.size, ND.step, ND.count, ND.every) or "off"
  if key == ndKey then return end
  ndKey = key
  if on then nav.debris { size = ND.size, step = ND.step, count = ND.count, every = ND.every } else nav.debris(false) end
end)
shared.cb.navWallsInAt = function() return wallsInAt end
shared.cb.navInfo = navInfo

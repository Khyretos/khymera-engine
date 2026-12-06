-- house_walk.lua (test): can you walk round the meteor house (Kees 2026-12-06 10:25: "put a character in it ... can he
-- reach everything in the house?"). KHY_OPTION_METEOR=off. A floor grid (B.cell m) over the house: blocked where a
-- wall, a door frame or a piece of furniture stands between knee and head height, grown by the walker's radius
-- (0.3 m, the player's capsule); filled from the step outside the front door. TEST lines: the floor reached in each
-- room, each piece of furniture you can walk up to (a reached cell within 0.5 m of its side), and the grid itself
-- (GRID lines: # wall, f furniture, . reached, o free but not reached) for the path picture.
local cell, radius, reachTo = 0.1, 0.3, 0.5
local done = false
local out = {}
local function say(t) out[#out + 1] = t end
local function inBox(px, pz, c, size, right, grow)
  local dx, dz = px - c.x, pz - c.z
  local rx, rz = right.x, right.z
  local a = dx * rx + dz * rz          -- along right
  local b = -dx * rz + dz * rx         -- across (level)
  return math.abs(a) <= size.x / 2 + grow and math.abs(b) <= size.z / 2 + grow
end
hook.Add("Think", "zz_house_walk", function()
  local h = shared.meteorHouse
  if done or not h or not h.layout then return end
  done = true
  local W, D = h.size.x, h.size.z
  local x0, z0 = -W / 2 - 1, -D / 2 - 1
  local nx, nz = math.floor((W + 2) / cell), math.floor((D + 2.6) / cell)
  local solid = {}
  for _, p in ipairs(h.layout) do
    local up = p.up or Vec(0, 1, 0)
    local lo, hi = p.pos.y - p.size.y / 2, p.pos.y + p.size.y / 2
    if up.y > 0.99 and hi > 0.15 and lo < 1.7 and p.size.y > 0.3 then solid[#solid + 1] = { c = p.pos, size = p.size, right = p.right or Vec(1, 0, 0) } end
  end
  local furn = {}
  for _, f in ipairs(h.placed) do
    local turned = (f.quarter or 0) % 2 == 1
    local size = turned and Vec(f.size.z, f.size.y, f.size.x) or f.size
    furn[#furn + 1] = { c = f.pos, size = size, right = Vec(1, 0, 0), name = f.name, room = f.room }
  end
  local grid = {}
  for i = 0, nx - 1 do grid[i] = {} for j = 0, nz - 1 do grid[i][j] = { v = 0 } end end
  -- each box drawn into the cells it covers (v: 1 wall, 2 furniture), and grown by the radius (3: too close to walk)
  local function paint(b, v, grow, keep)
    local ex = math.abs(b.right.x) * b.size.x / 2 + math.abs(b.right.z) * b.size.z / 2 + grow
    local ez = math.abs(b.right.z) * b.size.x / 2 + math.abs(b.right.x) * b.size.z / 2 + grow
    for i = math.max(0, math.floor((b.c.x - ex - x0) / cell)), math.min(nx - 1, math.floor((b.c.x + ex - x0) / cell)) do
      for j = math.max(0, math.floor((b.c.z - ez - z0) / cell)), math.min(nz - 1, math.floor((b.c.z + ez - z0) / cell)) do
        local g = grid[i][j]
        if (g.v == 0 or (keep and g.v == 3)) and inBox(x0 + (i + 0.5) * cell, z0 + (j + 0.5) * cell, b.c, b.size, b.right, grow) then g.v = v end
      end
    end
  end
  for _, s in ipairs(solid) do paint(s, 1, 0, true) end
  for _, f in ipairs(furn) do paint(f, 2, 0, true) end
  for _, s in ipairs(solid) do paint(s, 3, radius) end
  for _, f in ipairs(furn) do paint(f, 3, radius) end
  -- fill from outside the front door
  local si, sj = math.floor((h.door - x0) / cell), math.floor((D / 2 + 1.0 - z0) / cell)
  local q, head = { { si, sj } }, 1
  grid[si][sj].r = true
  while q[head] do
    local i, j = q[head][1], q[head][2]
    head = head + 1
    for _, d in ipairs({ { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } }) do
      local a, b = i + d[1], j + d[2]
      local g = grid[a] and grid[a][b]
      if g and g.v == 0 and not g.r then g.r = true q[#q + 1] = { a, b } end
    end
  end
  for _, r in ipairs(h.rooms) do
    local free, got = 0, 0
    for i = 0, nx - 1 do
      for j = 0, nz - 1 do
        local px, pz = x0 + (i + 0.5) * cell, z0 + (j + 0.5) * cell
        if px > r.min.x and px < r.max.x and pz > r.min.z and pz < r.max.z and grid[i][j].v == 0 then
          free = free + 1
          if grid[i][j].r then got = got + 1 end
        end
      end
    end
    say(("TEST room %s: %.1f m2 of floor a walker fits on (0.3 m clear of walls and furniture), %.0f%% of it reached from the front door"):format(r.id, free * cell * cell,
      free > 0 and 100 * got / free or 0))
  end
  local reachable = 0
  for _, f in ipairs(furn) do
    local ok = false
    local e = math.max(f.size.x, f.size.z) / 2 + reachTo + radius
    for i = math.max(0, math.floor((f.c.x - e - x0) / cell)), math.min(nx - 1, math.floor((f.c.x + e - x0) / cell)) do
      for j = math.max(0, math.floor((f.c.z - e - z0) / cell)), math.min(nz - 1, math.floor((f.c.z + e - z0) / cell)) do
        if grid[i][j].r and not ok then
          local px, pz = x0 + (i + 0.5) * cell, z0 + (j + 0.5) * cell
          if inBox(px, pz, f.c, f.size, f.right, reachTo + radius) then ok = true end
        end
      end
    end
    if ok then reachable = reachable + 1 end
    say(("TEST furniture %s (%s): %s"):format(f.name, f.room, ok and "can walk up to it" or "CAN'T reach"))
  end
  say(("TEST house walk: %d of %d pieces of furniture reached, grid %d x %d at %.2f m"):format(reachable, #furn, nx, nz, cell))
  for j = 0, nz - 1 do
    local row = {}
    for i = 0, nx - 1 do
      local g = grid[i][j]
      row[#row + 1] = g.v == 1 and "#" or g.v == 2 and "f" or g.r and "." or "o"
    end
    print("GRID " .. table.concat(row))
  end
  for _, t in ipairs(out) do print(t) end
end)

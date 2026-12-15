-- scenery.lua: the land round the site (Kees 2026-11-30, level life: "trees, grass, road, textures, animated birds";
-- the site sits in a neighbourhood). Trees in the fields behind and beside the plot, a row of street trees across the
-- road, bushes along the outside of the fence and grass clumps on the grass. The ground textures (CC0 grass, dirt,
-- asphalt) are the terrain's layers in B.look.terrain; the birds are scripts/site_birds.lua.
--
-- What you can edit, and where: B.scenery in scripts/00_balance.lua (which models, the areas, how many, how far apart,
-- sizes, the seed). Without the Synty pack nothing is put down. shared.scenery holds what was placed (tests).

local B = shared.balance
local S = B.scenery
local A = shared.assets
if not S or not models or not A then return end

local seed = S.seed or 1
local function rnd() -- a small LCG: the same land every game, whatever else used math.random
  seed = (seed * 1103515245 + 12345) % 2147483648
  return seed / 2147483648
end
local function between(r) return r[1] + rnd() * (r[2] - r[1]) end

local placed = { trees = 0, bushes = 0, grass = 0, missing = {} }
shared.scenery = placed

local loaded = {}
local function model(name)
  if loaded[name] == nil then
    -- (a "Pack/Name" from a pack 00_assets.lua does not list, e.g. the Nature Biomes trees: as it is)
    local path = A.path(name) or (name:find("/", 1, true) and name)
    loaded[name] = path and models.load(path) or false
    if not loaded[name] then placed.missing[#placed.missing + 1] = name end
  end
  return loaded[name] or nil
end

-- Puts a model with its bottom on the ground at pos, any yaw, in the scene tree's `group`.
local function put(name, pos, yaw, scale, group)
  local m = model(name)
  if not m then return nil end
  local lo = models.bounds(m)
  local y = lo and pos.y - lo.y * scale or pos.y
  return models.spawn(m, { pos = Vec(pos.x, y, pos.z), yaw = yaw, scale = scale, group = group })
end

local function inBox(x, z, b) return x >= b[1] and x <= b[3] and z >= b[2] and z <= b[4] end
local function kept(x, z)
  for _, b in ipairs(S.keepOut or {}) do
    if inBox(x, z, b) then return false end
  end
  return true
end
-- A spot in one of the areas, picked by area size.
local function spot(areas)
  local total = 0
  for _, a in ipairs(areas) do total = total + (a[3] - a[1]) * (a[4] - a[2]) end
  local r = rnd() * total
  for _, a in ipairs(areas) do
    local s = (a[3] - a[1]) * (a[4] - a[2])
    if r <= s then return a[1] + rnd() * (a[3] - a[1]), a[2] + rnd() * (a[4] - a[2]) end
    r = r - s
  end
  local a = areas[#areas]
  return a[1], a[2]
end

-- Trees: a spot at least `apart` m from the others; the trunk is a box you bump into.
local trees = {}
local function tree(name, x, z, scale)
  if not put(name, Vec(x, 0, z), rnd() * 360, scale, "Scenery/Trees") then return end
  trees[#trees + 1] = Vec(x, 0, z)
  placed.trees = placed.trees + 1
  local t = S.trees.trunk
  if t and physics and physics.box then
    physics.box { pos = Vec(x, t.y / 2, z), size = t, static = true, visible = false }
  end
end
-- How things are spread (B.scenery.layout): "random" = each spot anywhere in its areas (the first version);
-- "ecology" (Kees 2026-12-05, his papers: Ghost of Tsushima's grass clumps, GDC 2021; how trees stand in a stand) =
-- trees in groves round a few centres, the biggest in the middle; bushes along the groves' edges where the light
-- comes in; grass in Voronoi clumps (each clump one kind and size, as GoT's blades), thin under the crowns.
local ecology = S.layout == "ecology"
local groves = {}
local function treeFree(x, z, apart)
  if not kept(x, z) then return false end
  for _, p in ipairs(trees) do
    if (p.x - x) ^ 2 + (p.z - z) ^ 2 < apart ^ 2 then return false end
  end
  return true
end
local function inAreas(x, z, areas)
  for _, a in ipairs(areas) do
    if inBox(x, z, a) then return true end
  end
  return false
end
if S.trees and ecology then
  local T, E = S.trees, S.ecology or {}
  local nGroves = E.groves or 6
  local spread = E.groveRadius or 9
  for _ = 1, nGroves do
    local x, z = spot(T.areas)
    groves[#groves + 1] = { x = x, z = z, r = spread * (0.7 + rnd() * 0.6) }
  end
  local tries = 0
  while placed.trees < T.count and tries < T.count * 40 do
    tries = tries + 1
    local g = groves[1 + math.floor(rnd() * #groves)]
    -- round the centre, denser in the middle (the square root spreads them out a little)
    local a, d = rnd() * math.pi * 2, math.sqrt(rnd()) * g.r
    local x, z = g.x + math.cos(a) * d, g.z + math.sin(a) * d
    if inAreas(x, z, T.areas) and treeFree(x, z, T.apart * (E.groveApart or 0.75)) then
      -- the oldest, tallest in the middle; the young ones on the edge
      local k = 1 - d / g.r
      local s = T.scale[1] + (T.scale[2] - T.scale[1]) * math.min(1, 0.25 + k * 0.75 + (rnd() - 0.5) * 0.3)
      tree(T.models[1 + math.floor(rnd() * #T.models)], x, z, s)
    end
  end
elseif S.trees then
  local T = S.trees
  local tries = 0
  while placed.trees < T.count and tries < T.count * 30 do
    tries = tries + 1
    local x, z = spot(T.areas)
    if treeFree(x, z, T.apart) then tree(T.models[1 + math.floor(rnd() * #T.models)], x, z, between(T.scale)) end
  end
end
if S.avenue then
  local V = S.avenue
  for x = V.from, V.to, V.step do tree(V.model, x, V.z, V.scale) end
end

-- Bushes along the fence lines, every `every` m with a little jitter, some places left empty.
if S.bushes then
  local U = S.bushes
  for _, line in ipairs(U.lines) do
    local d = line[2] - line[1]
    local n = math.max(1, math.floor(d:length() / U.every))
    for i = 0, n do
      local at = line[1] + d * (i / n)
      if rnd() >= U.skip then
        local x, z = at.x + (rnd() - 0.5) * U.jitter, at.z + (rnd() - 0.5) * U.jitter
        if kept(x, z) and put(U.models[1 + math.floor(rnd() * #U.models)], Vec(x, 0, z), rnd() * 360, between(U.scale), "Scenery/Bushes") then
          placed.bushes = placed.bushes + 1
        end
      end
    end
  end
end

-- Bushes on the groves' edges (ecology): the light comes in there, so the undergrowth does.
if ecology and S.bushes and #groves > 0 then
  local U, E = S.bushes, S.ecology or {}
  for _, g in ipairs(groves) do
    local n = E.edgeBushes or 5
    for i = 1, n do
      local a = (i + rnd() * 0.6) / n * math.pi * 2
      local d = g.r * (0.95 + rnd() * 0.35)
      local x, z = g.x + math.cos(a) * d, g.z + math.sin(a) * d
      if inAreas(x, z, S.trees.areas) and treeFree(x, z, 1.6) and
         put(U.models[1 + math.floor(rnd() * #U.models)], Vec(x, 0, z), rnd() * 360, between(U.scale), "Scenery/Bushes") then
        placed.bushes = placed.bushes + 1
      end
    end
  end
end

-- How much shade a spot has: 1 under a crown's middle, 0 in the open (trees' crowns about `crown` m across).
local function shade(x, z, crown)
  local best = 0
  for _, p in ipairs(trees) do
    local d2 = (p.x - x) ^ 2 + (p.z - z) ^ 2
    if d2 < crown * crown then best = math.max(best, 1 - math.sqrt(d2) / crown) end
  end
  return best
end

-- Grass clumps on the grass (walked through: no collision).
if S.grass and ecology then
  -- Voronoi clumps (GoT): seeds over the areas; a patch takes its nearest seed's kind and size, leans toward the seed
  -- and is put more often near it, so the field reads as tufts of one kind next to tufts of another, not noise.
  local G, E = S.grass, S.ecology or {}
  local seeds = {}
  for _ = 1, E.clumps or 70 do
    local x, z = spot(G.areas)
    seeds[#seeds + 1] = { x = x, z = z, kind = G.models[1 + math.floor(rnd() * #G.models)], scale = between(G.scale) }
  end
  local crown = E.crown or 4.0
  local made, tries = 0, 0
  while made < G.count and tries < G.count * 6 do
    tries = tries + 1
    local x, z = spot(G.areas)
    local near, nd = seeds[1], math.huge
    for _, c in ipairs(seeds) do
      local d2 = (c.x - x) ^ 2 + (c.z - z) ^ 2
      if d2 < nd then near, nd = c, d2 end
    end
    local d = math.sqrt(nd)
    local keep = math.exp(-d / (E.clumpSize or 2.5)) * (1 - 0.8 * shade(x, z, crown))
    if rnd() < keep and kept(x, z) then
      local s = near.scale * (0.8 + rnd() * 0.3) * (1 - 0.3 * math.min(1, d / 4)) -- tallest at the clump's heart
      if put(near.kind, Vec(x, 0, z), rnd() * 360, s, "Scenery/Grass") then
        placed.grass = placed.grass + 1
        made = made + 1
      end
    end
  end
elseif S.grass then
  local G = S.grass
  for _ = 1, G.count do
    local x, z = spot(G.areas)
    if kept(x, z) and put(G.models[1 + math.floor(rnd() * #G.models)], Vec(x, 0, z), rnd() * 360, between(G.scale), "Scenery/Grass") then
      placed.grass = placed.grass + 1
    end
  end
end

print(("scenery (%s): %d trees, %d bushes, %d grass clumps%s"):format(S.layout or "random", placed.trees, placed.bushes, placed.grass,
  #placed.missing > 0 and (" (not on this machine: " .. table.concat(placed.missing, ", ") .. ")") or ""))

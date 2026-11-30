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
    local path = A.path(name)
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
if S.trees then
  local T = S.trees
  local tries = 0
  while placed.trees < T.count and tries < T.count * 30 do
    tries = tries + 1
    local x, z = spot(T.areas)
    local free = kept(x, z)
    for _, p in ipairs(trees) do
      if free and (p.x - x) ^ 2 + (p.z - z) ^ 2 < T.apart ^ 2 then free = false end
    end
    if free then tree(T.models[1 + math.floor(rnd() * #T.models)], x, z, between(T.scale)) end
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

-- Grass clumps on the grass (walked through: no collision).
if S.grass then
  local G = S.grass
  for _ = 1, G.count do
    local x, z = spot(G.areas)
    if kept(x, z) and put(G.models[1 + math.floor(rnd() * #G.models)], Vec(x, 0, z), rnd() * 360, between(G.scale), "Scenery/Grass") then
      placed.grass = placed.grass + 1
    end
  end
end

print(("scenery: %d trees, %d bushes, %d grass clumps%s"):format(placed.trees, placed.bushes, placed.grass,
  #placed.missing > 0 and (" (not on this machine: " .. table.concat(placed.missing, ", ") .. ")") or ""))

-- town.lua: a whole generated town (house.generate, khy/StreetPlan.h, G485) beside the walking tour, every house a
-- static model of the house kit (house.plan bake), so far houses take the engine's levels of detail and impostor cards
-- (docs/LOD.md) like any model. Only with TOWN set, so the tour and its proofs are unchanged:
--
--   TOWN=<n>             builds a town of n buildings (rows, semis and villas, 4:1:1) and holds the camera on it;
--   TOWNSEED=<n>         the generator's seed (default 1): the same seed is the same town;
--   TOWNVIEW=far|near|cards  far (default): the whole town from above its corner; near: at eye height in its first
--                        street; cards: far enough back that the houses draw as their impostor cards (see below);
--   TOWNCARDBACK=<m>     the cards view's distance back from the town's corner (default 450, and as high again / 2);
--   TOWNLODBIAS=<x>      models.lodBias for the run (the cards view's default 0.25; the engine's is 2);
--   TOWNSAVE=<name>      also writes the town as levels/<name>.layout.json (house.layout and the editor read it);
--   TOWNRATIO=<0..1>     how far each baked house is simplified (default 0.5);
--   TOWNSTREET=<m>       the streets' length (default 140).
--
-- Far houses as impostor cards: the houses are baked into models/town/ in the demo's folder on the first run; then
-- `./khy bake walk_demo` makes the cards for them (into impostors/ in the SAME folder: the log's "the game's own models:
-- ... in <folder>/models" line names it), and every later run loads them. The log says how many cards were drawn
-- ("town: ... impostor cards ...") every 5 s. A card only takes over once a house fills under 2% of the view's height
-- (docs/LOD.md) times the detail bias: a 32 m house at the default bias 2 is a card only past ~2.7 km, so the far view
-- (120-300 m) rightly draws 0 (G485 r2). TOWNVIEW=cards stands ~500-700 m off with bias 0.25, where they are cards.
local opt = khy.option or function() return nil end
local count = tonumber(opt("town") or "")
if not count or count < 1 then return end

-- Tunables (options; the walk demo has no settings page for these).
local T = {
  origin = Vec(260, 0, -40),  -- where the town's (0, 0) stands: past the tour's land (180 m), on its own flat ground
  ground = 0.0,               -- the town's floor height (the houses' 0 m)
  seed = tonumber(opt("townseed") or "") or 1,
  ratio = tonumber(opt("townratio") or "") or 0.5,
  streetLength = tonumber(opt("townstreet") or "") or 140,
  view = opt("townview") or "far",
  range = 1200,               -- m the camera draws (camera.range), the whole town from the far view
  streetColour = Vec(0.22, 0.22, 0.24), groundColour = Vec(0.40, 0.48, 0.32),
  near = { up = 1.7, along = 18, look = 40 }, -- the near view: eye height, m into the first street, m it looks along it
  far = { up = 90, back = 70 },               -- the far view: above and behind the town's south-west corner
  cards = { back = tonumber(opt("towncardback") or "") or 450, bias = 0.25 }, -- the cards view (G485 r2)
}
local bias = tonumber(opt("townlodbias") or "") or (T.view == "cards" and T.cards.bias or nil)
if bias then models.lodBias(bias) end

local town = house.generate { count = math.floor(count), seed = T.seed, streetLength = T.streetLength, save = opt("townsave") }
khy.log(string.format("town: %d buildings, %d homes, %d livable, %d overlaps, %d pieces, %d streets (seed %d)",
  town.houses, town.homes, town.livable, town.overlaps, town.pieces, #town.data.streets, T.seed))

local function world(x, z) return T.origin + Vec(x, T.ground, z) end

-- The ground and the streets: flat boxes, the streets 1 cm over the ground.
local minX, minZ, maxX, maxZ = 1e9, 1e9, -1e9, -1e9
for _, lot in ipairs(town.lots) do
  minX, minZ = math.min(minX, lot.plot.min.x), math.min(minZ, lot.plot.min.z)
  maxX, maxZ = math.max(maxX, lot.plot.max.x), math.max(maxZ, lot.plot.max.z)
end
for _, st in ipairs(town.data.streets) do
  for _, p in ipairs(st.points) do
    minX, minZ = math.min(minX, p[1] - st.width), math.min(minZ, p[2] - st.width)
    maxX, maxZ = math.max(maxX, p[1] + st.width), math.max(maxZ, p[2] + st.width)
  end
end
local c = world((minX + maxX) / 2, (minZ + maxZ) / 2)
physics.box { pos = c - Vec(0, 0.5, 0), size = Vec(maxX - minX + 20, 1, maxZ - minZ + 20), static = true, color = T.groundColour }
for _, st in ipairs(town.data.streets) do
  for i = 1, #st.points - 1 do
    local a, b = st.points[i], st.points[i + 1]
    local dx, dz = b[1] - a[1], b[2] - a[2]
    local len = math.sqrt(dx * dx + dz * dz)
    if len > 0.01 then
      local mid = world((a[1] + b[1]) / 2, (a[2] + b[2]) / 2) + Vec(0, 0.005, 0)
      physics.box { pos = mid, size = Vec(len + st.width, 0.02, st.width), yaw = math.deg(math.atan(-dz, dx)), static = true, color = T.streetColour }
    end
  end
end

-- Each house once as a static model (houses with the same building, units and seed share it), then placed per lot.
local loaded, baked, placed = {}, 0, 0
for _, lot in ipairs(town.lots) do
  local key = string.format("%s%d_%d", lot.building, lot.units, lot.seed)
  if loaded[key] == nil then
    local file = "models/town/" .. key
    house.plan { type = lot.building, units = lot.units, seed = lot.seed, bake = { file = file, ratio = T.ratio } }
    baked = baked + 1
    loaded[key] = models.load(file .. ".obj") or false
  end
  if loaded[key] then
    models.spawn(loaded[key], { pos = world(lot.pos.x, lot.pos.z), yaw = lot.yaw, group = "town" })
    placed = placed + 1
  end
end
khy.log(string.format("town: %d houses baked, %d placed", baked, placed))

-- The camera.
camera.range(T.range)
local eye, look
if T.view == "near" then
  local first = town.data.streets[1]
  local z = first and first.points[1][2] or 0
  eye, look = world(T.near.along, z) + Vec(0, T.near.up, 0), world(T.near.along + T.near.look, z) + Vec(0, T.near.up, 0)
elseif T.view == "cards" then
  eye = world(minX - T.cards.back, minZ - T.cards.back) + Vec(0, T.cards.back * 0.5, 0)
  look = c
else
  eye = world(minX - T.far.back, minZ - T.far.back) + Vec(0, T.far.up, 0)
  look = c
end
khy.log(string.format("town: %s view from %.0f m to the town's middle, detail bias %.2f", T.view, (eye - c):length(), models.lodBias()))
local logged = -1
hook.Add("Think", "town.frame", function()
  camera.hold(eye, look, { blend = 0 })
  local now = khy.time()
  if now - logged >= 5 then
    logged = now
    local below, saved, cards = models.lodStats()
    khy.log(string.format("town: %s view, %d instances below full detail, %d triangles saved, %d impostor cards", T.view, below or 0, saved or 0, cards or 0))
  end
end)

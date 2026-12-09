-- town_park.lua: a little park round the Ring map's square (Kees 9 Dec 20:09: "a park in the middle from Synty
-- assets"): in each corner of the square between the roads a tall tree (its trunk blocks), bushes and a park bench that
-- faces the square. The square itself stays paved and open: the crates drop there (centre.lua, "drop centre").
-- Each model is left out with a line in the log when its pack is not installed. Tunables: Inspector > Game settings > Park.
-- Not yet: the park pieces breaking by material (benches and trees stand; town.lua's houses do break).
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet

local LEVEL = khy.option("level") or (shared.cb and shared.cb.setup and shared.cb.setup.map) or "arena"
if LEVEL ~= "ring" then return end

local K = tune.table("park", {
  ON = 1,
  TREE_AT = 5.9,   -- m from the middle along both axes: the tree in each corner
  TREE_SCALE = 1.0,
  BUSHES = 2,      -- bushes per corner
  BENCH = 1,       -- 1: a bench per corner, facing the square
  BENCH_AT = 4.6,  -- m out along the road side
}, "Park")
if K.ON == 0 then return end

local TREES = { "POLYGON_Town/SM_Env_Tree_Tall_01", "POLYGON_Town/SM_Env_Tree_Tall_02", "POLYGON_City/SM_Env_Tree_01" }
local BUSHES = { "POLYGON_Town/SM_Env_Bush_01", "POLYGON_Town/SM_Env_Bush_02", "POLYGON_Town/SM_Env_Bush_03" }
local BENCHES = { "POLYGON_Town/SM_Prop_ParkBench_01", "POLYGON_City/SM_Prop_ParkBench_01" }

local loaded = {}
local function first(names)
  for _, n in ipairs(names) do
    if loaded[n] == nil then loaded[n] = models.load(n) or false end
    if loaded[n] then return loaded[n], n end
  end
  print("town_park: none of " .. table.concat(names, ", ") .. " installed, left out")
  return nil
end
local tree, bush, bench = first(TREES), first(BUSHES), K.BENCH ~= 0 and first(BENCHES) or nil

local placed = 0
for q = 0, 3 do
  local sx = (q == 0 or q == 3) and 1 or -1
  local sz = (q < 2) and 1 or -1
  if tree then
    local at = Vec(sx * K.TREE_AT, 0, sz * K.TREE_AT)
    models.spawn(tree, { pos = at, yaw = q * 90 + 20, scale = K.TREE_SCALE, group = "Town/Park" })
    physics.capsule { pos = at + Vec(0, 2, 0), radius = 0.3 * K.TREE_SCALE, height = 4, static = true, visible = false }
    placed = placed + 1
  end
  if bush then
    for b = 1, math.floor(K.BUSHES) do
      -- along the two kerbs of the corner, either side of the tree
      local along = b % 2 == 1
      local at = along and Vec(sx * (K.TREE_AT + 0.4), 0, sz * (K.TREE_AT - 1.8)) or Vec(sx * (K.TREE_AT - 1.8), 0, sz * (K.TREE_AT + 0.4))
      models.spawn(bush, { pos = at, yaw = q * 90 + b * 40, scale = 1, group = "Town/Park" })
      placed = placed + 1
    end
  end
  if bench then
    -- on the corner's road-side edge, turned to face the middle
    local at = Vec(sx * K.BENCH_AT, 0, sz * (K.TREE_AT + 0.2))
    local face = math.deg(math.atan(-at.x, -at.z))
    models.spawn(bench, { pos = at, yaw = face, scale = 1, group = "Town/Park" })
    physics.box { pos = at + Vec(0, 0.4, 0), size = Vec(1.6, 0.8, 0.6), yaw = face, static = true, visible = false }
    placed = placed + 1
  end
end
print(string.format("town_park: %d trees, bushes and benches round the square", placed))

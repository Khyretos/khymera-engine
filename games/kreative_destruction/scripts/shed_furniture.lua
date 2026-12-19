-- shed_furniture.lua: what stands in the shed (TASKS M2b, D-24: "furniture inside the hut: breakable or carried, pays
-- by material"). A garden shed's things: a work shelf on the side, a bucket, a paint can
-- and a fuel can: few, so there is room to walk in and swing (Kees 2026-12-06: "everything is very tight"). Each its own breakable (its Synty model fitted to its box): break it
-- or carry it whole, and the skip pays for what it is made of.
--
-- They go in by rooms.fit (the engine's shared fitting, as the meteor house's furniture): one room, the floor inside the
-- corner posts (hut.lua shared.hut.inside), the door's gap in the front wall kept clear, nothing ever placed into a
-- wall. Without the Synty packs each is a plain box of its size in its material's look (a stand-in), so the shed is never
-- empty.
--
-- What you can edit, and where: B.shedFurniture below (00_balance.lua can override it): the list (model, where in the
-- shed it should go, from the middle, metres; its material; against a wall), its stand-in size, the gap kept
-- to the walls. KHY_OPTION_SHED_FURNITURE=off leaves the shed empty (tests that need its floor clear).
-- shared.shedFurniture = { ids } once placed; hook "ShedFurnished" (ids).

local B = shared.balance
local hut = shared.hut
if not (hut and hut.inside and breakable and breakable.box) then return end
if khy.option("shed_furniture") == "off" then return end

B.shedFurniture = B.shedFurniture or {
  gap = 0.04,          -- m kept to the walls' inner faces (the boards sit just outside the posts)
  doorClear = 0.7,     -- m in from the door's gap kept clear (you walk in there)
  -- Box materials: most of a cabinet's or a shelf's box is air, so a box of solid wood or steel would weigh 5-10x a
  -- real one (a steel tool cabinet ~40 kg, a workbench ~30 kg). ESTIMATES from catalogue weights.
  materials = {
    shed_wood = { like = "wood", label = "Shed wood", density = 45 },
    shed_steel = { like = "steel", label = "Sheet steel", density = 140 },
    shed_plastic = { like = "plastic", label = "Plastic", density = 40 },
  },
  -- id (UUID), model, x, z (from the shed's middle; -z the back), material, against a wall, stand-in size
  -- G635 (Kees 2026-12-13: the bigger shed "has tools inside of it"): the 4.6 x 3.4 m shed has room again for the
  -- workbench, the tool cabinet and the hose reel (left out of the small shed on 2026-12-06), along the walls.
  items = {
    { "4e432f5a-bc90-4e1f-8455-e51e725adc9a", "POLYGON_Town/SM_Prop_Workbench_01", 0.0, -1.3, "shed_wood", true, Vec(1.3, 0.9, 0.6) },
    { "04c0b974-546c-4fb2-b1ae-59e1de18b7a5", "POLYGON_Town/SM_Prop_ToolCabinet_01", -1.9, -0.6, "shed_steel", true, Vec(0.6, 1.1, 0.45) },
    -- (Kees 16 Dec 00:22: "the rack inside is shed wood: make it metal"; KHY_OPTION_RACK_WOOD=1: shed wood, before)
    { "71282cd8-0a0e-41f3-ab85-3c7e5e34b519", "POLYGON_Town/SM_Prop_WorkShelf_01", 1.9, -0.4,
      khy.option("rack_wood") == "1" and "shed_wood" or "shed_steel", true, Vec(0.9, 1.5, 0.4) },
    { "89758868-25bf-47d8-91f8-27c5536741e8", "POLYGON_Town/SM_Prop_HoseReel_01", 1.7, 0.9, "shed_plastic", false, Vec(0.45, 0.55, 0.35) },
    { "052d4ea3-e25c-4bb1-8ec6-aa0f94308fbf", "POLYGON_Town/SM_Prop_Bucket_01", -1.6, 0.9, "shed_plastic", false, Vec(0.3, 0.32, 0.3) },
    { "6fbf7f3a-53a0-4184-908b-93d074a243c1", "POLYGON_Construction/SM_Prop_Paint_Can_Closed_White_01", 1.0, -1.2, "shed_steel", false, Vec(0.2, 0.24, 0.2) },
    { "a94b8f4d-ea96-40c7-935d-4a3ef96462cd", "POLYGON_Construction/SM_Prop_GasCan_01", -1.0, -1.2, "shed_steel", false, Vec(0.32, 0.34, 0.18) },
  },
}
local F = B.shedFurniture

shared.materialFamily = shared.materialFamily or {}
for name, def in pairs(F.materials) do
  if materials and materials.define then
    local ok, why = materials.define { [name] = def }
    if not ok then print("shed_furniture.lua: " .. name .. ": " .. tostring(why)) end
  end
  shared.materialFamily[name] = shared.materialFamily[name] or def.like
end

local inn = hut.inside
local centre = hut.centre or hut.pos
local room = { id = "shed", min = inn.min, max = inn.max, keepClear = {} }
if inn.door then -- the door's gap in the front (+z) wall, and the floor just inside it
  room.keepClear[1] = { min = Vec(inn.door[1] - 0.1, 0, inn.max.z - F.doorClear), max = Vec(inn.door[2] + 0.1, 0, inn.max.z) }
end

local items, info = {}, {}
for _, it in ipairs(F.items) do
  local m = models and models.load and models.load(it[2]) or nil
  local size = it[7]
  if m then
    local lo, hi = models.bounds(m)
    size = hi - lo
  end
  info[it[1]] = { m = m, size = size, name = it[2]:match("[^/]+$"), material = it[5] }
  items[#items + 1] = { id = it[1], size = size, at = Vec(it[3], 0, it[4]), againstWall = it[6] == true, turns = true }
end

local fitted = rooms and rooms.fit and rooms.fit { rooms = { room }, items = items, gap = F.gap, tight = 0.005, clearance = 0.03 }
if not fitted then print("shed_furniture.lua: no rooms.fit in this build: the shed stays empty") return end
local ids, standIns = {}, 0
for _, p in ipairs(fitted.placed or {}) do
  local it = info[p.id]
  local spec = { pos = Vec(centre.x + p.pos.x, inn.floor + it.size.y / 2 + 0.02, centre.z + p.pos.z), size = it.size, yaw = p.yaw,
                 material = it.material }
  if it.m then spec.model = it.m else standIns = standIns + 1 end -- (a stand-in wears its material's look)
  local id, why = breakable.box(spec)
  if id then ids[#ids + 1] = id else print(("shed_furniture.lua: %s: %s"):format(it.name, tostring(why))) end
  if khy.option("shed_debug") == "1" then
    print(("shed_furniture.lua: %s at (%.2f, %.2f) turned %d, %.2f x %.2f x %.2f m"):format(it.name, p.pos.x, p.pos.z, p.quarter,
      it.size.x, it.size.y, it.size.z))
  end
end
for _, r in ipairs(fitted.rejected or {}) do
  print(("shed_furniture.lua: %s left out: %s"):format(info[r.id] and info[r.id].name or r.id, r.why))
end
shared.shedFurniture = ids
hook.Run("ShedFurnished", ids)
print(("shed_furniture.lua: %d things in the shed%s"):format(#ids, standIns > 0 and (" (" .. standIns .. " stand-in boxes: no Synty pack)") or ""))

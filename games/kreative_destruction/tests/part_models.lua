-- part_models.lua: breakable.structure parts that each wear their own model (engine, KD modular shed 2026-11-30: "what
-- you see is exactly what breaks", no swap to boxes on the first hit). Needs POLYGON_Town SM_Bld_GardenShed_01 (the
-- pack is not in git: KHY_SYNTY_DIR). Three parts of a little test frame wear the shed's model: one square, one stretched
-- long, one turned on its side. TEST lines: it is built with three part models, it stands whole, a blast breaks the
-- modelled parts into pieces. Shots: KHY_SHOTS=60:<whole>.png,240:<broken>.png.
local f, id = 0, nil
local at = Vec(8, 0, 4)
hook.Add("Think", "zz_part_models", function()
  f = f + 1
  if f == 3 then
    if player and player.position then at = player.position() + Vec(0, 0, 5) end
    local m = models.load("POLYGON_Town/SM_Bld_GardenShed_01")
    if not m then print("TEST part models: no shed model (set KHY_SYNTY_DIR)") return end
    local why
    id, why = breakable.structure {
      pos = at, exact = true, fracture = true, cell = 0.05,
      parts = {
        { pos = Vec(0, 0.05, 0), size = Vec(4, 0.1, 2), material = "concrete", anchor = true },
        { pos = Vec(-1.2, 0.85, 0), size = Vec(1.4, 1.5, 1.2), material = "wood", chunk = 0.4, model = m },
        { pos = Vec(0.6, 0.35, 0), size = Vec(2.0, 0.5, 0.5), material = "wood", chunk = 0.4, model = m },
        { pos = Vec(1.4, 1.0, 0), size = Vec(0.8, 0.8, 0.5), material = "wood", chunk = 0.3, model = m,
          right = Vec(0, 1, 0), up = Vec(-1, 0, 0) },
      },
    }
    print(("TEST part models built %s (%s)"):format(tostring(id ~= nil), tostring(why)))
  end
  if id and (f == 4 or f == 50) then camera.hold(at + Vec(0, 2.2, 5.5), at + Vec(0, 0.7, 0), { blend = 0 }) end
  if id and f == 59 then print(("TEST whole pieces %d"):format(breakable.pieces(id))) end
  if id and f == 80 then
    local broke = breakable.blast(at + Vec(-0.6, 1.0, 0.9), 1.6, 90000, 3)
    print(("TEST blast broke %d"):format(broke))
  end
  if id and f == 238 then print(("TEST broken pieces %d"):format(breakable.pieces(id))) end
end)

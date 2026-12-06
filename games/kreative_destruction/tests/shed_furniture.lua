-- shed_furniture.lua (test): what stands in the shed (scripts/shed_furniture.lua, M2b). --frames 400. TEST lines: how
-- many things went in, each loose piece near the shed's floor with its material and mass (what carry sees and the skip
-- pays by), and after a sledge-sized blast into the workbench how many pieces it broke into. Camera: in the door,
-- looking in (--shots 120:in.png,380:after.png).
local f = 0
hook.Add("Think", "zz_shed", function()
  f = f + 1
  local hut = shared.hut
  if not hut then return end
  local c, inn = hut.centre or hut.pos, hut.inside
  if f == 20 then
    camera.hold(Vec(c.x + 0.2, inn.floor + 1.6, c.z + inn.max.z + 1.4), Vec(c.x, inn.floor + 0.6, c.z - 0.4), { blend = 0 })
  end
  if f == 100 then
    local ids = shared.shedFurniture or {}
    print(("TEST furnished: %d things"):format(#ids))
    local list = carry.inside(Vec(c.x + inn.min.x, inn.floor - 0.1, c.z + inn.min.z), Vec(c.x + inn.max.x, inn.floor + 2, c.z + inn.max.z)) or {}
    for _, p in ipairs(list) do
      print(("TEST   loose %s %.1f kg at (%.2f, %.2f, %.2f), %.2f x %.2f x %.2f m"):format(p.material, p.mass, p.pos.x - c.x, p.pos.y - inn.floor,
        p.pos.z - c.z, p.size.x, p.size.y, p.size.z))
    end
  end
  if f == 140 and shared.shedFurniture and shared.shedFurniture[1] then
    local n = breakable.blast(Vec(c.x, inn.floor + 0.8, c.z - 0.8), 0.5, 900, 4, Vec(0, 0, -1))
    print(("TEST blast on the workbench: %d bonds broken"):format(n or 0))
  end
  if f == 360 then
    local n = 0
    for _, id in ipairs(shared.shedFurniture or {}) do n = n + (breakable.pieces(id) or 1) end
    print(("TEST pieces of the shed's things after the blast: %d"):format(n))
  end
end)
